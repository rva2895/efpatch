/* efserver - standalone UDP relay/scheduler for the SW:GB server-relay layer.
 *
 * Stage 1 scope (docs/server-relay-design.md §5, §6):
 *   - concurrent lobby rooms (key = 4-byte room key from HELLO: the first
 *     roster DPID), up to SR_MAX_SLOTS human members each; room creation is
 *     host-only (HELLO with bit0 set), joiners FIND/join existing rooms
 *   - member ids are server-internal, frozen at join, never renumbered; the
 *     {memberId -> DPID} table is broadcast on every membership change so
 *     clients inject frames with dcoFrom = origin DPID (engine-authoritative
 *     slot numbering is never depended upon)
 *   - WELCOME on HELLO/FIND (member id + session token + grant)
 *   - DATA fan-out to the room's other members (origin excluded)
 *   - RTT probing (PROBE/PONG) + HEARTBEAT carry (rtt, grant)
 *   - keepalive timeout -> room DROPPED broadcast; empty rooms freed after
 *     SR_ROOM_IDLE_MS; creator BYE -> ROOM_CLOSED broadcast + room freed
 *   - LOCK/UNLOCK: client countdown boundary; relocation decisions are
 *     frozen for locked rooms
 *   - fleet peers (argv[3]): members probe peers (PING/PONG), report vectors
 *     (REPORT); the server evaluates RMS-of-RTT per room and RELOCATEs the
 *     room to a better peer (hysteresis + dwell), tombstoning the old key so
 *     stragglers are REDIRECTed
 *
 * S1 reliable uplink (docs §9 S1): each diverted uplink DATA datagram carries
 * the shim's hole-free seq (SR header v2); this server tracks per-member
 * contiguity in that seq space, NACKs gaps (SR_T_NACK, rate-limited),
 * suppresses duplicates instead of relaying them twice, and piggybacks the
 * cumulative received-through seq on every HEARTBEAT. Contiguity is
 * deliberately NOT tracked in GTD-serial space: aux frames interleave the
 * shared GTD serials and never reach the server (docs §2.2/§2.9).
 *
 * S2 downlink replay (docs §9 S2): every fan-out datagram is built into a
 * per-member replay ring (byte-identical, indexed by the downlink seq);
 * a shim NACK (C->S SR_T_NACK) re-streams the requested range. The shim
 * tracks the downlink seq, NACKs holes, dedups re-stream copies and
 * abandons a hole after 2 s (the DP peer-pull covers it until S3).
 *
 * Stage 3 additions (scheduler) are layered on this same loop; see docs §9.
 * S4+S5 stream mode (docs §9) arms per room on the first TURNBASE: the room
 * runs server-authoritative collection windows (stamped '>' echo fan-out,
 * 'D' telemetry consumption, per-close RELEASE grants, the lag controller).
 * Rooms without TURNBASE keep the stage-3 relay behavior byte-identical.
 *
 * Build: make   (Linux, no dependencies beyond libc)
 * Run:   ./efserver [port] [verbose] ["ip:port,ip:port"] [grant] [w_desired]
 *        (default 4380/udp; grant absent/0 = AUTO per member from measured
 *         RTT vs the room's turn period, docs §6; nonzero = fixed depth;
 *         w_desired = the stream-mode target turn duration, default 250 ms)
 */

#define _GNU_SOURCE
#include "protocol.h"

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SR_KEEPALIVE_TIMEOUT_MS 10000u
#define SR_HEARTBEAT_MS         250u    /* uplink ACK cadence: the shim's stall timer
                                         * compares against this - tail-hole recovery
                                         * latency scales with it (S3 finding: 1 s
                                         * heartbeats made every tail hole a ~2 s
                                         * field stall; grant anti-flap now evaluates
                                         * 4x/s, still +-1 step per heartbeat) */
#define SR_PROBE_MS             2000u
#define SR_TICK_MS              15u      /* the room-processing cadence: the window
                                          * closes are quantized by this - the
                                          * grant cadence inherits the quantization
                                          * as a permanent game-time rate tax
                                          * (tick/W: 30/125 = 24% stutter; 15/125 =
                                          * 12%); the room loop is trivial per tick */
#define SR_MAX_ROOMS            16u
#define SR_ROOM_IDLE_MS         20000u   /* empty-room GC (timeout flushes first) */
#define SR_MAX_PEERS            8u
#define SR_TOMBSTONE_MS         (1800u * 1000u)  /* 30 min: covers lobby lifetimes */
#define SR_RELOCATE_MARGIN_PCT  20u      /* peer must beat local RMS by this much */
#define SR_RELOCATE_DWELL_MS    30000u   /* min time between relocations of one room */
#define SR_PROBE_STALE_MS       10000u   /* member report older than this imputes penalty */
#define SR_RELOC_EVAL_MS        1000u
#define SR_RELOC_INGAME_GUARD_MS 15000u  /* rooms carrying DATA are in-game: frozen */
#define SR_RELOC_IMPUTE_RTT     500u     /* pessimistic imputation for missing samples */
#define SR_GRANT_MAX            10u      /* pipeline-depth ceiling (turns ahead) */
#define SR_TURN_MS_DEFAULT      250u     /* room turn-period estimate before DATA is seen */
#define SR_GRANT_EVAL_MS        1000u    /* grant evaluation window (docs §9 S3.2): the
                                         * candidate is recomputed + the anti-flap
                                         * applied on THIS cadence, not per heartbeat -
                                         * a 250 ms evaluation churned the grant on a
                                         * clean lane (sweep finding: baseline 2..5) */
#define SR_GRANT_RELEASE_N      3u       /* grant release damper: the down-band must hold
                                         * this many evaluations before the grant
                                         * shallows (a brief quiet gap inside a lossy
                                         * episode must not re-shallow it) */
#define SR_GRANT_WIN_S          8u       /* grant window: the WORST effective delivery
                                         * delay over this many seconds sizes the
                                         * pipeline - the gate stalls on the tail, not
                                         * the mean (EWMA measured ~400 ms while the
                                         * stalls ran 1-2.5 s) */
#define SR_KA_QUANT_MS          75u      /* keepalive cadence (the shim and the harness
                                         * report their downlink ack on this cadence;
                                         * halved with W - the delivered-frontier
                                         * quantization must stay well under a turn):
                                         * the sample correction - the FULL interval
                                         * is reporting lag, a MAX statistic sits at
                                         * the ceiling, so the FULL cadence is
                                         * subtracted */
#define SR_HB_QUANT_MS          250u     /* heartbeat cadence: same correction on the
                                         * shim's uplink samples */
#define SR_GRANT_DROP_MS        80u      /* DATA gaps below this are intra-batch, not turns */

/* S1 reliable uplink (docs §9 S1): contiguity is tracked per member in the
 * SHIM-SEQ space carried by the v2 SR header (never GTD-serial space - aux
 * frames interleave that shared counter and never reach the server,
 * §2.2/§2.9). Gaps NACK back to the sender, which re-transmits from its send
 * ring; duplicates (behind the contiguous edge or already marked) are
 * dropped instead of relayed twice; each HEARTBEAT piggybacks the cumulative
 * received-through seq so the sender can trim its ring. */
#define SR_RX_WINDOW            64u      /* out-of-order tracking window (bitmap) */
#define SR_NACK_MS              250u     /* min spacing between NACKs to one member */
#define SR_NACK_MAX             32u      /* seqs requested per NACK (burst cap) */
#define SR_DL_STALL_MS          150u     /* downlink unacked this long => re-stream: the
                                         * pass cadence must outpace the sustained-
                                         * loss hole rate (at W=125 the downlink is
                                         * ~30 dg/s per member; 30% loss = 9 holes/s;
                                         * the 400 ms pass recovered only ~6/s and the
                                         * holes accumulated into a sacrifice) - the
                                         * per-pass volume cap bounds the burst */

/* S4+S5 stream mode (docs §9): the server owns the turn clock. Collection
 * windows close on the shared schedule (BF x G ms per turn, steered toward
 * W_desired); each close releases the stamped '>' set and then the
 * per-member RELEASE {grant_turn, BF, G}. The lag controller adapts G from
 * the upstream 'D' telemetry (announced[m] = A - inc[m]): lag >= HIGH for
 * PERSIST consecutive windows coarsens the step (a machine can't keep up
 * the sim), lag <= LOW for PERSIST windows refines it. Loss NEVER triggers
 * the controller - under the v3 lanes every granted turn is delivered
 * eventually-once, a lossy client executes turns at real-time pace and its
 * announce tracks the grant frontier, so lag stays flat. A member silent
 * past SR_STREAM_FRESH_MS is excluded from the measurement (a stale
 * announce is a death, not slowness) and pauses the stream for the §9 S2
 * grace before the vanilla wait-timeout flow takes over. */
#define SR_STREAM_W_MS          125u     /* W_desired: target turn duration (argv[5]);
                                          * the responsiveness lever - the input
                                          * latency scales with it, the game-time
                                          * rate stays 1:1 at any value (the buffer
                                          * model); the room tick (SR_TICK_MS) must
                                          * stay well under it */
#define SR_STREAM_G_MIN         17u      /* granularity floor (the patched engine clamp) */
#define SR_STREAM_G_MAX         200u     /* vanilla 2000 ms turn cap territory */
#define SR_STREAM_TURN_MAX      2000u    /* vanilla cap: BF x G <= this */
#define SR_STREAM_LAG_HIGH      3u       /* lag >= this: the field waits on a member */
#define SR_STREAM_LAG_LOW       1u       /* lag <= this: headroom for finer steps */
#define SR_STREAM_PERSIST       2u       /* consecutive windows required (anti-flap) */
#define SR_STREAM_SILENCE_MS    1200u    /* member silence that pauses the stream (the
                                          * 150 ms keepalive cadence makes any real gap
                                          * far shorter; 30% loss cannot silence it) */
#define SR_STREAM_HOLD_MS       5000u    /* silence grace (docs §9 S2 amendment): hold
                                          * the turn stream, then stop covering - the
                                          * vanilla wait-timeout flow takes over */
#define SR_STREAM_FRESH_MS      3000u    /* a member's in-game telemetry ('D' announce)
                                          * this stale excludes it from the schedule
                                          * gates' member sets (a HELLO-only seat is a
                                          * phantom, not a field member) */
#define SR_STREAM_MAX_TRAIL     16u      /* the delivered frontier lagging the release
                                          * frontier by this many turns for
                                          * SR_STREAM_TRAIL_DROP_MS drops the member:
                                          * its recovery is failing and its client's
                                          * hole-abandonment would sacrifice datagrams
                                          * and diverge the world (the OOS halt) - the
                                          * vanilla-faithful wait-timeout semantics:
                                          * the game continues without the member */
#define SR_STREAM_TRAIL_DROP_MS 3000u    /* the lag must sustain this long before the
                                          * drop (a recovery burst is not a death) */
#define SR_WIN_MAX              128u     /* '>' frames collected per window (burst cap;
                                          * overflow is logged - the echo IS the
                                          * execution, so an overflow drop is a lost
                                          * command) */
/* The schedule-change protocol (docs §9, 'S' synthesis): the shim stamps
 * ExecTurn = grant_turn + SR_SCHED_MARGIN (the turn-indexed applier applies
 * the change at the same reload everywhere), and the controller changes the
 * schedule at most once per SR_SCHED_COOLDOWN windows and ONLY while every
 * fresh member's delivery is caught up (sr_delivered == the release
 * frontier). The deferral is sound by the contiguous-ack property: when the
 * debt is zero, the member's ack covers every earlier datagram INCLUDING the
 * previous 'S', so the new 'S' always arrives (promptly, on all clients)
 * well before its ExecTurn - the engine's single-pending SetFutureSpeedChange
 * guard can never drop a change on one client and apply it on another (the
 * non-deterministic schedule divergence the mock-engine game exposed). */
#define SR_SCHED_MARGIN         6u       /* turns between the release and ExecTurn:
                                          * 750 ms at W=125 - the 'S' must arrive
                                          * before its ExecTurn on every client
                                          * (the recovery envelope is ~150-350 ms) */
#define SR_SCHED_COOLDOWN       5u       /* windows between schedule changes - the native
                                          * AnalyzeGameSpeed limiter (LastAdjusted: at most
                                          * one change per 5 turn-entry calls); the
                                          * reachability gate already proves the previous
                                          * 'S' applied everywhere before the next fires */
#define SR_DL_RING              512u     /* downlink replay ring depth (per member):
                                          * the stream-mode fan-out is denser than
                                          * the stage-3 relay's (the released set +
                                          * the release per window, per member) -
                                          * at 128 a hole not recovered within
                                          * ~128 newer datagrams wrapped the ring
                                          * and became permanently unrecoverable
                                          * (the 30% mock-engine game abandoned a
                                          * 3-turn hole); 512 gives the S2 lanes
                                          * ~4x the recovery headroom */

typedef struct {
    int used;
    uint8_t slot;
    uint32_t token;
    uint32_t dpid;         /* member's DPID (from HELLO) */
    struct sockaddr_in addr;
    uint64_t last_seen;    /* ms, monotonic */
    uint64_t last_telem;   /* ms of the last in-game upstream telemetry ('D'
                            * announce / TURNBASE): the IN-GAME participation
                            * signal. A HELLO-only seat (a fallback shim's
                            * reconnect loop keeps last_seen fresh forever) is
                            * a phantom, not a field member, and must not gate
                            * the controller's debt/target/reachability sets
                            * or the progress-paced release - its delivered
                            * frontier is frozen and its debt would stall the
                            * schedule ladder forever (observed 2026-12-23:
                            * the ladder frozen at 5x36 for 1000+ turns after
                            * the host left with the shim reconnecting). */
    uint64_t last_heartbeat;
    uint64_t last_probe;
    uint32_t rtt;          /* last measured RTT to THIS server (ms) */
    int have_rtt;
    uint32_t rtt_ewma;     /* smoothed RTT (stage-2 grant input) */
    uint32_t jitter;       /* smoothed |sample - prev| (stage-2 grant input) */
    uint32_t grant;        /* last grant sent to this member (0 = none yet) */
    uint32_t grant_cand;   /* computed grant awaiting persistence (anti-flap) */
    uint32_t grant_cand_n; /* consecutive heartbeats computing grant_cand */
    uint32_t rx_next;      /* S1: next expected uplink DATA seq (highest contiguous + 1) */
    uint32_t rx_high;      /* S1: highest uplink seq seen */
    uint64_t rx_ooo;       /* S1: received-beyond-contiguous bitmap, [rx_next..rx_next+63] */
    uint64_t last_nack;    /* S1: ms of the last NACK sent (rate limit) */
    uint32_t dl_seq;       /* S1/S2: downlink DATA seq stamped on fan-out (shim NACKs it) */
    uint32_t dl_ack;       /* S2: member's received-through downlink seq (keepalive) */
    uint64_t dl_unack_since; /* S2: ms dl_seq first seen beyond dl_ack (0 = none) */
    uint32_t tr_rack;      /* v3: highest reverse-state rack decoded from this
                            * member's uplink DATA (monotonic - stale trailers
                            * in replayed ring copies are ignored) */
    uint32_t tr_hmask;     /* v3: last decoded hmask (acted-on marker) */
    /* S2 downlink replay ring: fan-out datagrams retained byte-identical for
     * this member, indexed dl_seq & (SR_DL_RING-1) - a shim NACK re-streams from here
     * (docs §9 S2). ~144 KB per member; stale slots are harmless (the
     * stored seq must match the requested one). `when` feeds the per-member
     * delivery-delay measurement (fan-out -> ack), the loss-aware grant's
     * input (docs §9 S3.2). */
    struct DlRing {
        uint32_t seq;                                  /* 0 = empty slot */
        uint32_t len;
        uint64_t when;                                 /* fan-out ms */
        /* v3: retained datagram INCLUDES the reverse-state trailer
         * (send-time view; stale on replay - receivers take max(rack)) */
        uint8_t dg[SR_HEADER_LEN + SR_MAX_PAYLOAD + SR_TRAILER_LEN];
    } dl_ring[SR_DL_RING];
    /* S3.2 grant window (docs §9): the grant sizes from the WORST effective
     * delivery delay over a sliding window (SR_GRANT_WIN_S x 1 s buckets) -
     * the ack-lockstep gate stalls on the worst delivery, not the mean, so
     * the pipeline must cover the tail (the EWMA measured ~400 ms while the
     * stalls ran 1-2.5 s). Samples are corrected for the ack-cadence
     * quantization (half the reporting interval - pure reporting lag, not
     * delivery delay). The uplink leg arrives shim-reported (the sender
     * knows the first-send time; only it can measure the 1->3 span). */
    uint32_t dl_cur_max;    /* worst dl sample since the last rotation */
    uint32_t dl_buck[SR_GRANT_WIN_S];  /* per-second worst dl samples */
    uint32_t dl_win_max;    /* window max (recomputed at each rotation) */
    uint32_t ul_win_max;    /* shim-reported window max (uplink leg) */
    uint64_t last_data_when;/* S3.2: ms of this origin's last DATA - per-origin frame
                               gaps measure the TURN cadence for the grant (robust to
                               N-client interleaving and to the proactive duplicates;
                               the room-level last_data cannot do both) */
    uint64_t last_grant_eval;/* ms of the last grant evaluation (1 s window) */
    /* S4+S5 stream mode (docs §9): per-member announce decoding. The
     * upstream 'D' telemetry carries A = the member's current_turn + its
     * own inc (CommOut stamps ExecuteOnTurn = CommandTurnIncrement +
     * current_turn); announced = A - inc[m] is the member's progress turn -
     * the lag controller's input. inc is frozen at the member's TURNBASE
     * (the stage-2 grant is retired with the ack mesh; a stable inc keeps
     * the decode stable). */
    uint32_t sr_inc;       /* the member's announce grant depth (TURNBASE) */
    uint32_t sr_announced; /* last decoded progress turn (A - inc) */
    uint32_t sr_need;      /* S4+S5: the member's SELF-REPORTED per-frame cost
                            * (the engine's GetAvgFrameRate 50-frame mean x 1.15
                            * headroom, riding the announce hint byte) - the G
                            * controller's input; the machine capability signal,
                            * connection-contamination-free by construction */
    uint64_t sr_lag_since; /* the delivered-lag onset (0 = none): the member's
                            * delivered frontier lagging the release frontier
                            * by more than SR_STREAM_MAX_TRAIL turns - the
                            * loss-unrecoverable drop's timer */
    /* S4+S5: the lag controller's DELIVERED frontier - the grant_turn of the
     * last RELEASE datagram this member has ACKED (its dl_ack covers the
     * interleaved DATA+RELEASE seq space; sr_relw maps the seqs back to
     * grants). lag = delivered - announced measures the member's ENGINE
     * trail against what it actually HAS: under loss the ack stalls (the
     * delivered frontier stalls with it, the announced catches up - lag
     * stays flat, loss never triggers the controller); a genuinely slow
     * machine consumes turns slower than its clean downlink delivers them
     * (lag grows - G coarsens). The clean split, docs §9. */
    uint32_t sr_delivered;
    uint32_t sr_relw[SR_DL_RING]; /* RELEASE dl seq -> grant_turn (parallel to the dl ring) */
    struct {               /* member's measured RTT to fleet peers (REPORT) */
        uint32_t ip;
        uint16_t port;
        uint32_t rtt;
        uint64_t when;
    } probe[SR_MAX_PEERS];
} Member;

/* One concurrent lobby. Key = the 4-byte room key from HELLO (the first
 * roster DPID). Created by the host only; joiners FIND/join. Empty rooms are
 * freed after SR_ROOM_IDLE_MS; a relocated room leaves a tombstone. */
typedef struct {
    int used;
    uint8_t key[16];       /* first 4 bytes = room key (LE DPID), rest zero */
    int locked;            /* client countdown started: relocation frozen */
    uint32_t creator_token;
    uint64_t last_activity;
    uint64_t last_data;    /* last relayed game frame: recent = in-game (frozen) */
    uint64_t last_eval;
    uint64_t last_reloc;
    uint32_t turn_ms;      /* turn-period estimate: EWMA of relayed-DATA gaps */
    /* S4+S5 stream mode (docs §9): the server-authoritative turn clock.
     * Armed by the first TURNBASE; rooms without it keep the stage-3 relay
     * behavior byte-identical (vanilla mode preserved for A/B). */
    int stream;            /* TURNBASE received: server-owned turns */
    uint32_t sr_bf;        /* shared schedule: sim steps per turn (BF) - the
                            * ANNOUNCED pair: what the releases carry and the
                            * clients adopt at ExecTurn */
    uint32_t sr_gran;      /* shared schedule: game-ms per step (G) */
    uint32_t sr_pace_bf;   /* the WINDOW-PACING pair - lags the announced pair
                            * until the field's announced progress reaches the
                            * schedule's ExecTurn (the reachability-gated
                            * cadence adoption; adopting at 'S' collection ran
                            * the grant frontier ~2.5x the field's pace for the
                            * whole margin window: the trailing client crawled
                            * 70 turns behind, its pending-'S' slot stayed
                            * occupied, the next change was guard-dropped on
                            * it alone, and the diverged schedule histories
                            * mismatched the 'M' WTime checksums -> OOS) */
    uint32_t sr_pace_gran;
    uint32_t sr_pend_bf;   /* pending pacing adoption (sr_pend_exec == 0: none) */
    uint32_t sr_pend_g;
    uint32_t sr_pend_exec;
    uint32_t sr_grant;     /* last released (granted) turn */
    uint32_t sr_window;    /* the turn being collected */
    uint64_t sr_window_open; /* ms the current window opened */
    uint64_t sr_hold_since;/* stream-hold onset (silence grace; 0 = none) */
    int sr_high_run;       /* controller: consecutive HIGH-lag windows */
    int sr_low_run;        /* controller: consecutive LOW-lag windows */
    uint32_t sr_sched_win; /* the window of the last schedule change (the
                            * SR_SCHED_COOLDOWN gate) */
    uint32_t sr_last_exec; /* the ExecTurn of the last sent 'S' (the episode
                            * reachability gate: the next episode fires only
                            * when every fresh member's engine turn has passed
                            * it - the previous 'S' applied everywhere - or
                            * the single-pending SetFutureSpeedChange guard
                            * would drop it on the lagging clients and their
                            * schedules would diverge) */
    uint32_t sr_serial[SR_MAX_SLOTS + 1];  /* per-origin relay serial: in stream
                            * mode the server CONSUMES 'D' telemetry, so the
                            * senders' original GTD serial space has permanent
                            * gaps at the receivers - the engine's serial gate
                            * would park every later frame from that origin
                            * behind the missing 'D' serial (the mock-engine
                            * game caught exactly this). The relayed stream is
                            * server-authored (stamps too): each relayed frame
                            * carries this hole-free per-origin counter. */
    /* the open window's collected '>' frames: stamped with sr_window at
     * close and fanned out to ALL members (the originator's echo IS its
     * execution - H-1 suppressed its local InQ add, docs §9 invariant 4) */
    struct { uint8_t slot; uint16_t len; uint8_t frame[SR_MAX_PAYLOAD]; } sr_win[SR_WIN_MAX];
    unsigned sr_win_n;
    Member members[SR_MAX_SLOTS + 1];   /* index 1..SR_MAX_SLOTS */
} Room;

typedef struct {
    int used;
    uint32_t key;
    uint32_t ip;           /* relocation target, network byte order */
    uint16_t port;         /* host byte order */
    uint32_t epoch;
    uint64_t when;
} Tomb;

static Room g_rooms[SR_MAX_ROOMS];
static Tomb g_tombs[SR_MAX_ROOMS];
static int g_sock = -1;
static volatile sig_atomic_t g_stop = 0;
static uint16_t g_port = 4380;
static int g_verbose = 1;                    /* 0 quiet, 1 session events, 2 + per-frame,
                                              * 3 + raw UDP hex dump */
static uint32_t g_grant = 0;                 /* stage 2: 0 = AUTO per-member grant (docs §6);
                                              * nonzero = fixed override (argv[4]) */
static uint32_t g_stream_w = SR_STREAM_W_MS; /* S4+S5: W_desired, the target turn duration
                                              * the lag controller steers BF x G toward
                                              * (argv[5]; default 250 ms) */
static uint32_t g_data_relayed = 0;
static int g_room_count = 0;                 /* rooms with at least one member */
static int g_member_count = 0;               /* members across all rooms */

static struct { uint32_t ip; uint16_t port; } g_peers[SR_MAX_PEERS];
static int g_peer_count = 0;
static uint32_t g_reloc_epoch = 0;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void logf_ts(const char* fmt, ...)
{
    if (!g_verbose) return;
    FILE* fp = stdout;
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    char stamp[32];
    strftime(stamp, sizeof stamp, "%H:%M:%S", &tmv);
    fputs("[", fp);
    fputs(stamp, fp);
    fputs("] ", fp);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(fp, fmt, ap);
    va_end(ap);
    fputc('\n', fp);
    fflush(fp);
}

static const char* room_id(const Room* r)
{
    /* full 16-byte key as hex - unique per room, for logs */
    static char id[33];
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 16; ++i) {
        id[2 * i] = hex[r->key[i] >> 4];
        id[2 * i + 1] = hex[r->key[i] & 0xF];
    }
    id[32] = 0;
    return id;
}

static void send_raw(const struct sockaddr_in* to, const uint8_t* buf, uint32_t n)
{
    ssize_t rc = sendto(g_sock, buf, n, 0, (const struct sockaddr*)to, sizeof *to);
    if (rc < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
        logf_ts("sendto failed: %s", strerror(errno));
    /* S3.2 diagnostics: the raw TX hex (verbose 3) - pairs with the RX dump:
     * the token the server SENDS (WELCOME) vs the token the client USES
     * (keepalives) is visible at both ends */
    if (g_verbose >= 3) {
        printf("[%010u] UDP %u B -> %s:%u | ", (uint32_t)now_ms(), n,
               inet_ntoa(to->sin_addr), ntohs(to->sin_port));
        {
            const uint8_t* p = (const uint8_t*)buf;
            for (uint32_t i = 0; i < n; ++i) printf("%02x", p[i]);
        }
        printf("\n");
        fflush(stdout);
    }
}

static void send_to(Room* r, Member* m, uint8_t type, uint8_t aux,
                    const uint8_t* payload, uint16_t len)
{
    (void)r;
    uint8_t buf[SR_HEADER_LEN + SR_MAX_PAYLOAD];
    if (type == SR_T_DATA || type == SR_T_RELEASE) {
        /* S1/S2: downlink DATA (and the S4+S5 RELEASE, which is sequenced
         * identically - a lost release is a lost turn advance and must be
         * re-streamed by the same lanes) carries a per-destination stream
         * seq (hole-free fan-out order) and is built straight into the
         * member's replay ring slot - retained byte-identical for shim NACK
         * re-streams. The seq commits only after a successful build.
         * v3: the datagram gains the reverse-state trailer - THIS member's
         * uplink view (rack = contiguous received-through, hmask = the
         * received-above-frontier bits) - so the shim re-sends confirmed
         * uplink holes from its send ring at frame cadence. DUP-SEND is
         * retired: a single lost uplink datagram is repaired by the shim
         * reading the hole from this trailer; a lost downlink datagram is
         * repaired by efserver reading the hole from the shim's next
         * uplink trailer. */
        struct DlRing* e;
        uint32_t n, seq = m->dl_seq + 1;
        e = &m->dl_ring[seq & (SR_DL_RING - 1u)];
        n = sr_build(e->dg, sizeof e->dg, m->token, type, aux, seq, payload, len);
        if (!n) return;
        n += sr_trailer_write(e->dg + n, (uint32_t)sizeof e->dg - n,
                              m->rx_next - 1, (uint32_t)m->rx_ooo);
        e->seq = seq;
        e->len = n;
        e->when = now_ms();
        m->dl_seq = seq;
        send_raw(&m->addr, e->dg, n);
        return;
    }
    uint32_t n = sr_build(buf, sizeof buf, m->token, type, aux, 0, payload, len);
    if (!n) return;
    send_raw(&m->addr, buf, n);
}

static void broadcast(Room* r, uint8_t type, uint8_t aux,
                      const uint8_t* payload, uint16_t len, uint8_t except_slot)
{
    for (int i = 1; i <= SR_MAX_SLOTS; ++i)
        if (r->members[i].used && r->members[i].slot != except_slot)
            send_to(r, &r->members[i], type, aux, payload, len);
}

/* S1: request re-transmit of uplink seqs [from..to] from the member's send
 * ring. Rate-limited (SR_NACK_MS): a persisting gap re-fires from the tick
 * re-NACK and from every further out-of-order DATA, so a lost NACK self-
 * heals; the range cap keeps a burst from flooding the sender. */
static void nack_range(Room* r, Member* m, uint32_t from, uint32_t to)
{
    if (from == 0 || from > to) return;
    if (to - from + 1 > SR_NACK_MAX) to = from + SR_NACK_MAX - 1;
    uint64_t now = now_ms();
    if (m->last_nack && now - m->last_nack < SR_NACK_MS) return;
    m->last_nack = now;
    uint8_t pl[8];
    memcpy(pl, &from, 4);
    memcpy(pl + 4, &to, 4);
    send_to(r, m, SR_T_NACK, 0, pl, 8);
    if (g_verbose >= 1)
        logf_ts("NACK slot %u seqs %u..%u (uplink gap)", m->slot, from, to);
}

static Member* member_by_token(uint32_t token, Room** room_out)
{
    for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri) {
        if (!g_rooms[ri].used) continue;
        for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
            if (g_rooms[ri].members[i].used && g_rooms[ri].members[i].token == token) {
                if (room_out) *room_out = &g_rooms[ri];
                return &g_rooms[ri].members[i];
            }
        }
    }
    return NULL;
}

static Room* room_by_key(const uint8_t* key, int* created, int create)
{
    Room* free_room = NULL;
    for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri) {
        Room* r = &g_rooms[ri];
        if (!r->used) { if (!free_room) free_room = r; continue; }
        if (memcmp(r->key, key, 16) == 0) { if (created) *created = 0; return r; }
    }
    if (!create || !free_room) return NULL;
    memset(free_room, 0, sizeof *free_room);
    free_room->used = 1;
    memcpy(free_room->key, key, 16);
    free_room->last_activity = now_ms();
    free_room->turn_ms = SR_TURN_MS_DEFAULT;
    if (created) *created = 1;
    return free_room;
}

static Tomb* tomb_by_key(uint32_t key)
{
    for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri)
        if (g_tombs[ri].used && g_tombs[ri].key == key)
            return &g_tombs[ri];
    return NULL;
}

static Tomb* tomb_add(uint32_t key, uint32_t ip, uint16_t port, uint32_t epoch)
{
    Tomb* t = tomb_by_key(key);
    if (!t) {
        for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri)
            if (!g_tombs[ri].used) { t = &g_tombs[ri]; break; }
        if (!t) t = &g_tombs[0];                    /* overwrite oldest slot */
    }
    memset(t, 0, sizeof *t);
    t->used = 1;
    t->key = key;
    t->ip = ip;
    t->port = port;
    t->epoch = epoch;
    t->when = now_ms();
    return t;
}

static uint8_t free_slot(const Room* r)
{
    for (int i = 1; i <= SR_MAX_SLOTS; ++i)
        if (!r->members[i].used) return (uint8_t)i;
    return 0;
}

static void send_slottable(Room* r)
{
    uint8_t pl[1 + SR_MAX_SLOTS * 5];
    int members = 0;
    for (int i = 1; i <= SR_MAX_SLOTS; ++i)
        if (r->members[i].used) ++members;
    int n = 0;
    pl[n++] = (uint8_t)members;                 /* MEMBER count, not byte count */
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        if (!r->members[i].used) continue;
        pl[n++] = r->members[i].slot;
        memcpy(pl + n, &r->members[i].dpid, 4);
        n += 4;
    }
    broadcast(r, SR_T_SLOTTABLE, 0, pl, (uint16_t)n, 0);
}

static void send_fleet(const Member* m)
{
    uint8_t pl[1 + SR_MAX_PEERS * 6];
    int n = 0;
    pl[n++] = (uint8_t)g_peer_count;
    for (int i = 0; i < g_peer_count; ++i) {
        memcpy(pl + n, &g_peers[i].ip, 4);
        n += 4;
        pl[n++] = (uint8_t)(g_peers[i].port & 0xFF);
        pl[n++] = (uint8_t)(g_peers[i].port >> 8);
    }
    uint8_t buf[SR_HEADER_LEN + sizeof pl];
    uint32_t total = sr_build(buf, sizeof buf, m->token, SR_T_FLEET, 0, 0, pl, (uint16_t)n);
    if (total) send_raw(&m->addr, buf, total);
}

static void drop_member(Room* r, Member* m, const char* reason, int close_if_creator)
{
    int was_creator = (m->token == r->creator_token);
    logf_ts("slot %u dropped (%s) [room %s]", m->slot, reason, room_id(r));
    broadcast(r, SR_T_DROPPED, m->slot, NULL, 0, m->slot);
    if (was_creator && close_if_creator) {
        /* a DELIBERATE creator BYE dissolves the room (the host left the
         * lobby - docs §5). A creator TIMEOUT only drops the seat: the room
         * survives for the live members (a stale creator seat timing out
         * used to close the whole room and evict a next run's members
         * mid-drive); an emptied room is freed by the idle GC. */
        broadcast(r, SR_T_ROOM_CLOSED, 0, NULL, 0, m->slot);
        logf_ts("room %s closed (host left)", room_id(r));
        r->used = 0;
        return;
    }
    if (was_creator)
        logf_ts("room %s: creator seat dropped (%s) - room kept for live members",
                room_id(r), reason);
    m->used = 0;
    m->token = 0;
    m->rtt = 0;
    m->have_rtt = 0;
    m->rtt_ewma = 0;
    m->jitter = 0;
    m->grant = 0;
    m->grant_cand = 0;
    m->grant_cand_n = 0;
    m->rx_next = 1;        /* S1: seq tracking restarts at the next seat */
    m->rx_high = 0;
    m->rx_ooo = 0;
    m->last_nack = 0;
    m->dl_seq = 0;
    m->dl_ack = 0;
    m->dl_unack_since = 0;
    m->dl_cur_max = 0;
    memset(m->dl_buck, 0, sizeof m->dl_buck);
    m->dl_win_max = 0;
    m->ul_win_max = 0;
    m->last_data_when = 0;
    m->last_grant_eval = 0;
    m->sr_inc = 0;         /* S4+S5: announce decode state resets with the seat */
    m->sr_announced = 0;
    m->sr_need = 0;
    m->last_telem = 0;     /* 0 = never participated: excluded from the
                            * controller sets until the first telemetry */
    m->sr_delivered = 0;
    m->sr_lag_since = 0;
    memset(m->sr_relw, 0, sizeof m->sr_relw);
    send_slottable(r);
}

static uint32_t rand32(void)
{
    static int seeded = 0;
    if (!seeded) { srand((unsigned)(time(NULL) ^ getpid())); seeded = 1; }
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ (uint32_t)now_ms();
}

/* S3.2 grant hysteresis (docs §9): the grant moves only when the measured
 * window-max delay clearly outgrows the current pipeline (up: > 125% of the
 * depth the current grant covers) or clearly fits the next-shallower one
 * (down: < 75%); between the bands: HOLD. The asymmetric bands + sticky-
 * deep bias give a constant, predictable command delay - a client hovering
 * at a boundary never flips (the ceil() knife-edge flapped adjacent levels
 * on random RTT variation; the sweep's baseline churned 2..5 on a clean
 * lane). The deepen direction carries no extra damper (the window max is
 * the worst sample over SR_GRANT_WIN_S - sustained by construction); the
 * release direction requires SR_GRANT_RELEASE_N consecutive evaluations. */
static uint32_t grant_eval(const Member* m, uint32_t turn_ms)
{
    uint32_t g = m->grant ? m->grant : 2;
    uint32_t eff = m->ul_win_max + m->dl_win_max;
    uint32_t probe = m->rtt_ewma + m->jitter;
    uint32_t need = (eff > probe) ? eff : probe;
    uint32_t covered = g * turn_ms;
    if (need > covered + covered / 4)               /* > 125%: deepen */
        return g + 1;
    if (g > 2) {
        uint32_t shallower = (g - 1) * turn_ms;
        if (need + shallower / 4 < shallower)       /* < 75%: shallow */
            return g - 1;
    }
    return g;                                        /* hold */
}

/* Stage 2 (docs §6) + S3.2: the grant deepens the member's own command
 * pipeline so its delivery delay stops gating the whole field's turn
 * advance. The window is sized from the WORST effective round trip over a
 * sliding SR_GRANT_WIN_S window - the ack-lockstep gate stalls on the tail,
 * not the mean, so the pipeline must cover the worst recovery episode seen
 * recently (the EWMA measured the mean and the field crawled whenever a
 * sample exceeded it):
 *   grant = 1 + ceil((ul_win_max + dl_win_max) / turn_ms)
 * ul_win_max is the shim-reported worst divert->ack (the sender knows the
 * first-send time - the 1->3 span the probe RTT can never see); dl_win_max
 * the server-measured worst fan-out->ack; the legs chain (late data -> late
 * announce -> late transit) so the SUM is the trail budget. Both samples
 * are corrected for the ack-cadence quantization (half the reporting
 * interval). The denominator stays a MEAN: the per-origin turn cadence -
 * the numerator is already the tail, max there would double-count. Fallback
 * to the probe RTT while no DATA has flowed. g_grant (argv[4]) overrides. */
static uint32_t grant_for(const Member* m, uint32_t turn_ms)
{
    if (g_grant) return g_grant;
    if (!m->have_rtt || !turn_ms) return 2;
    uint32_t eff = m->ul_win_max + m->dl_win_max;
    uint32_t probe = m->rtt_ewma + m->jitter;
    uint32_t need = (eff > probe) ? eff : probe;
    uint32_t g = 1 + (need + turn_ms - 1) / turn_ms;
    if (g < 2) g = 2;
    if (g > SR_GRANT_MAX) g = SR_GRANT_MAX;
    return g;
}

/* S4+S5 report-driven G controller (docs §9) - runs at every window close,
 * BEFORE the release (the release carries the schedule that applies from the
 * NEXT turn: the shim synthesizes 'S'{BF, G, ExecTurn = grant_turn + margin}
 * when it changed, and the vanilla turn-indexed applier applies it identically
 * on every client at the same turn).
 *
 * G's input is the clients' SELF-REPORTED machine capability: the engine's
 * own per-frame cost measurement (GetAvgFrameRate = the 50-frame mean of the
 * FrameTSLC intervals - the wall duration of each granted frame's full loop
 * iteration, pacing waits excluded by the Set/Skip recording) rides the
 * announce hint bytes. The report carries 1.15 headroom and is
 * connection-contamination-free by construction: a lost packet can delay
 * its arrival but never change its value. The principle (fast client does
 * not pay for slow client connection) is enforced at the source - the
 * shared schedule reacts to machine capability only. The lag inference
 * (delivered - announced) is RETIRED; the delivered frontier keeps its
 * remaining roles: the schedule-change debt gate and the recovery lanes.
 *
 * The bands, in utilization terms (report = 1.15 x the machine's cost;
 * utilization = cost / G):
 *   RAISE  report > G          - the highest reporter's utilization is above
 *                                ~87%; the schedule must coarsen
 *   HOLD   0.75G <= report <= G
 *   REFINE report < 0.75G      - sustained headroom; the schedule refines
 * The client headroom (1.15) is deliberately SMALLER than the raise step
 * (x 1.25): the fixed point G = 1.15 x max(cost) lands INSIDE the hold band
 * (a client that just barely keeps up is pushed to comfort in one episode -
 * the report is stationary there, since the cost is G-independent - no
 * oscillation). A stale member is excluded (a silent announce is a death,
 * not slowness). Anti-flap: the deepen damper 2 / the release damper 3,
 * one step per episode, the cooldown + the delivery-debt gate on every
 * change. */
/* the field's announced progress: the minimum engine turn over FRESH
 * members' telemetry ((uint32_t)-1 = nobody fresh - no evidence). */
static uint32_t sr_min_announced(const Room* r, uint64_t now)
{
    uint32_t lo = (uint32_t)-1;
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        const Member* m = &r->members[i];
        if (!m->used) continue;
        if (now - m->last_telem > SR_STREAM_FRESH_MS) continue;
        if (m->sr_announced < lo) lo = m->sr_announced;
    }
    return lo;
}

/* ANNOUNCE a schedule: the releases carry it immediately (the clients
 * adopt it at its ExecTurn - margin turns out), while the window-PACING
 * pair switches only at reachability (sr_pacing_adoption below). The
 * announcement itself never touches the pacing pair. */
static void sr_announce_schedule(Room* r, uint32_t bf, uint32_t g, uint32_t exec)
{
    r->sr_bf = bf;
    r->sr_gran = g;
    r->sr_pend_bf = bf;
    r->sr_pend_g = g;
    r->sr_pend_exec = exec;
}

/* the reachability-gated pacing adoption - runs each tick before the
 * window-close cadence is evaluated: the grant cadence must never lead
 * the field's applied schedule. */
static void sr_pacing_adoption(Room* r, uint64_t now)
{
    if (!r->sr_pend_exec) return;
    uint32_t lo = sr_min_announced(r, now);
    if (lo == (uint32_t)-1 || lo < r->sr_pend_exec) return;
    r->sr_pace_bf = r->sr_pend_bf;
    r->sr_pace_gran = r->sr_pend_g;
    logf_ts("stream room %s: pacing cadence adopted BF %u x G %u ms "
            "(field reached exec %u)", room_id(r), r->sr_pace_bf,
            r->sr_pace_gran, r->sr_pend_exec);
    r->sr_pend_exec = 0;
}

static void stream_controller(Room* r, uint64_t now)
{
    uint32_t target = SR_STREAM_G_MIN;   /* the floor: the room's G never
                                          * refines below the engine clamp */
    uint32_t debt_max = 0;
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        Member* m = &r->members[i];
        if (!m->used) continue;
        if (now - m->last_telem > SR_STREAM_FRESH_MS) continue;   /* death, not slowness:
                                                                   * a HELLO-only seat is a
                                                                   * phantom, not a member */
        if (m->sr_need > target) target = m->sr_need;    /* the highest report wins:
                                                          * the world's step schedule must
                                                          * fit the slowest machine */
        /* the delivery debt (the release frontier this member has NOT yet
         * acked) - nonzero means a recovery is in flight on its lane */
        uint32_t debt = (r->sr_grant > m->sr_delivered)
                            ? (r->sr_grant - m->sr_delivered) : 0;
        if (debt > debt_max) debt_max = debt;
        /* the loss-unrecoverable drop timer: the member's delivered frontier
         * lagging unrecoverably - the drop precedes its client's hole
         * abandonment (which would sacrifice datagrams and diverge the
         * world); vanilla wait-timeout semantics */
        if (debt > SR_STREAM_MAX_TRAIL) {
            if (!m->sr_lag_since) m->sr_lag_since = now;
        } else {
            m->sr_lag_since = 0;
        }
    }

    /* the loss-unrecoverable drop: the member's recovery is failing (the
     * delivered lag sustained past the bound) - drop it before its client's
     * hole abandonment sacrifices datagrams and diverges the world; the
     * vanilla wait-timeout flow continues on the survivors */
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        Member* m = &r->members[i];
        if (!m->used) continue;
        if (m->sr_lag_since && now - m->sr_lag_since > SR_STREAM_TRAIL_DROP_MS) {
            logf_ts("stream room %s: slot %u loss-unrecoverable (delivered lag > "
                    "%u turns for %u ms) - dropping",
                    room_id(r), m->slot, (unsigned)SR_STREAM_MAX_TRAIL,
                    (unsigned)SR_STREAM_TRAIL_DROP_MS);
            drop_member(r, m, "loss-unrecoverable", 0);
        }
    }

    /* the schedule-change gates (see SR_SCHED_MARGIN): the cooldown since
     * the last change; NO change while any fresh member's delivery is
     * behind the release frontier (a recovery in flight - the new 'S' could
     * arrive after a client already applied the previous one and the
     * engine's single-pending SetFutureSpeedChange guard would drop it
     * non-deterministically); and NO change until every fresh member's
     * ENGINE TURN has passed the previous episode's ExecTurn (the previous
     * 'S' applied everywhere - the reachability gate: a lagging client
     * applies the last 'S' trail+margin turns after its release, and an
     * un-gated ladder would drop steps on the lagging clients and DIVERGE
     * their schedules - the slow-machine OOS the mock game caught) */
    /* the schedule-change evidence gate: EVERY seated member's telemetry
     * must be fresh. The schedule is SHARED - changing it while a member's
     * report is missing (a hitch, a recovery burst, a scheduler stall -
     * NOT a death; the drop machinery removes real deaths and unblocks
     * the gate) flips it on partial evidence: the fresh-but-fast members'
     * reports sit below the G_MIN floor and the target falls to it. The
     * mockgame-slow suite caught exactly that: across the harness settle
     * gap the slow machine's announce aged out for one evaluation, the
     * target fell 52 -> 17 (the floor) and the schedule flipped
     * 3x50 -> 4x30 -> 3x50 within two seconds - two extra 'S' emissions
     * racing the clients' single-pending guard. */
    int all_fresh = 1;
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        Member* m = &r->members[i];
        if (!m->used) continue;
        if (now - m->last_telem > SR_STREAM_FRESH_MS) { all_fresh = 0; break; }
    }
    uint32_t min_ann = sr_min_announced(r, now);
    int sched_allowed = ((uint32_t)(r->sr_window - r->sr_sched_win) >= SR_SCHED_COOLDOWN)
                        && debt_max == 0
                        && all_fresh
                        && min_ann != (uint32_t)-1
                        && min_ann >= r->sr_last_exec;

    /* S4+S5 Form C (docs §9): G is the clients' wanted-G request, granted
     * directly. Each client's shim reports its engine's own measured average
     * frame interval (GetAvgFrameRate in the announce hint, relayed in the
     * hint byte 21 = m->sr_need); the server grants the maximum over
     * telemetry-fresh members (the slowest machine's want), rounded with the
     * native ceil10 shape and clamped to the engine's granularity range.
     * No raise/refine bands, no dampers, no inference ladder: the client's
     * engine owns the measurement, and the HOST's native emission arm owns
     * the schedule emission (Form C: the host shim relays the granted
     * schedule through the native SendSpeedChange, whose CommOut performs
     * the native serial stamping - the engine's own bookkeeping, untouched
     * by the shim). The per-client latency machinery (probes, EWMAs) is
     * untouched and keeps its other roles. */
    uint32_t g = 10u * ((target + 9u) / 10u);                /* ceil10 - the native rounding shape:
                                                                * the grant must COVER the request
                                                                * (round-half-up landed BELOW it:
                                                                * need 52 -> G 50, the machine at 90%
                                                                * utilization, the ladder pinned
                                                                * under its own report) */
    if (g > SR_STREAM_G_MAX) g = SR_STREAM_G_MAX;
    if (g < 30u) g = 30u;                                    /* the native granularity floor (004481xx) */

    /* BF = W_desired / G, clamped to [1, TURN_MAX/G] - BufferFrames' ping
     * absorber role is retired; it now just slices the target turn into
     * granularity-sized steps. The turn exceeds the target only when a
     * machine's granularity demands it (G > W forces BF=1). */
    uint32_t bf = (g) ? (g_stream_w + g / 2u) / g : 1u;
    if (!bf) bf = 1;
    uint32_t bf_max = SR_STREAM_TURN_MAX / g;
    if (!bf_max) bf_max = 1;
    if (bf > bf_max) bf = bf_max;

    if (sched_allowed && (g != r->sr_gran || bf != r->sr_bf)) {
        logf_ts("stream room %s: schedule %ux%u -> %ux%u ms (want %u, W %u)",
                room_id(r), r->sr_bf, r->sr_gran, bf, g, target, g_stream_w);
        /* announce + reachability-gated pacing: the releases carry the new
         * pair immediately (ExecTurn = window + margin), but the window
         * cadence keeps the OLD pair until the field's announced progress
         * reaches the ExecTurn - the grant cadence must never lead the
         * applied schedule (the cadence-lead OOS). */
        sr_announce_schedule(r, bf, g, r->sr_window + SR_SCHED_MARGIN);
        r->sr_sched_win = r->sr_window;
        r->sr_last_exec = r->sr_window + SR_SCHED_MARGIN;   /* the reachability gate */
    }
}

static int dl_restream(Member* m, uint32_t from, uint32_t to);   /* fwd: the dup-RELEASE twin */

/* Frame-identity CRC for the OOS diff (server/oos_diff.py): FNV-1a 32 over
 * the GTD frame EXCLUDING the serial field [8..11] AND the seq byte [1] -
 * the only fields that legitimately differ between copies (the server's
 * per-origin serial restamp, each origin's own seq counter). With both
 * excluded, two frames of the same type at the same turn compare on
 * type+turn+content alone - the lockstep validator's exact comparison
 * domain - so cross-origin 'M' checksums at the same turn are comparable
 * and same-frame copies match byte-for-byte across clients. */
static uint32_t sr_frame_crc(const uint8_t* p, uint32_t len)
{
    uint32_t h = 2166136261u;
    uint32_t skip_lo = 8, skip_hi = 12;
    if (len < 12) { skip_lo = len; skip_hi = len; }
    for (uint32_t i = 0; i < len; ++i) {
        if (i == 1 || (i >= skip_lo && i < skip_hi)) continue;
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* S4+S5 window close (docs §9): release the collected set stamped with the
 * window turn - fanned out to ALL members including each command's
 * originator (the echo is the originator's only execution; its local InQ
 * add was suppressed, H-1) - then the per-member RELEASE {grant_turn, BF,
 * G}. Per-destination send order guarantees the set precedes the release on
 * the member's ordered stream, which the shim's dl-contiguity hold turns
 * into turn-entry set completeness. The lag controller runs FIRST so the
 * release carries the schedule that applies from grant_turn + 1. */
static void stream_close_window(Room* r, uint64_t now)
{
    stream_controller(r, now);

    for (unsigned f = 0; f < r->sr_win_n; ++f) {
        uint8_t* fr = r->sr_win[f].frame;
        /* THE TURN ALIGNMENT: the set collected in window W is stamped W+1 -
         * the turn the accompanying grant A=W opens. The receivers' turn-W
         * sim ran at the START of window W (entered on the grant A=W-1 at
         * the close of W-1); a W-stamped set released at the close of W
         * would land below their turn and strand forever. Stamped W+1, the
         * set arrives during the receivers' turn W and executes the moment
         * they enter W+1 (the grant's acks ungate it) - the one-turn
         * pipeline the server's collection adds IS the latency absorber
         * ("late -> next window"). */
        uint32_t t;
        if (fr[0] == 'S')
            /* THE SCHEDULE RUNWAY (docs §9): the 'S' ExecTurn must be
             * grant_turn + SR_SCHED_MARGIN - NOT the '>' alignment stamp
             * win+1. SetFutureSpeedChange applies the pending change at the
             * reload entering ExecTurn; stamped win+1 the frame lands ON
             * the application boundary, and per-client arrival-vs-reload
             * skew flips the application turn: the slow-machine mock game
             * OOS'd exactly there (identical 'S' streams, engine 1 applied
             * at turn 6, engines 2/3 at turn 7, game_time diverged, 'M'
             * WTime mismatch). The margin puts ExecTurn beyond every
             * client's reach at arrival, so the change applies at the SAME
             * reload everywhere; SR_SCHED_COOLDOWN keeps the next change
             * clear of this one's single-pending slot. */
            t = r->sr_window + SR_SCHED_MARGIN;
        else
            /* THE TURN ALIGNMENT: the set collected in window W is stamped
             * W+1 - the turn the accompanying grant A=W opens. The
             * receivers' turn-W sim ran at the START of window W (entered
             * on the grant A=W-1 at the close of W-1); a W-stamped set
             * released at the close of W would land below their turn and
             * strand forever. Stamped W+1, the set arrives during the
             * receivers' turn W and executes the moment they enter W+1
             * (the grant's acks ungate it) - the one-turn pipeline the
             * server's collection adds IS the latency absorber ("late ->
             * next window"). */
            t = r->sr_window + 1;
        uint32_t as_collected = 0;
        memcpy(&as_collected, fr + 4, 4);     /* the sender's as-issued turn */
        memcpy(fr + 4, &t, 4);                    /* the authoritative stamp */
        if (fr[0] == 'S') {
            /* the SCHEDULE field: SetFutureSpeedChange consumes the
             * CONTENT ExecTurn (frame[16..17], u16) - the header stamp at
             * [4..7] is inert for 'S'. Leaving the content as-issued made
             * the whole re-stamp a no-op for the applier: the engines
             * applied at the HOST's turn + inc, and the arrival-vs-reload
             * skew split the application turn across clients (the
             * slow-machine mock OOS: engine 1 at turn 6, engines 2/3 at
             * 7, game_time diverged, 'M' WTime mismatch). */
            uint16_t t16 = (uint16_t)(t & 0xFFFFu);
            memcpy(fr + 16, &t16, 2);
        }
        uint32_t srl = ++r->sr_serial[r->sr_win[f].slot];
        memcpy(fr + 8, &srl, 4);                  /* the authoritative serial:
                                                     hole-free per origin (the
                                                     senders' own space has 'D'
                                                     gaps the receivers never
                                                     see) */
        if (g_verbose >= 2)
            logf_ts("stream room %s: release slot %u t %c(0x%02X) turn %u->%u "
                    "serial %u len %u crc %08X",
                    room_id(r), r->sr_win[f].slot,
                    (fr[0] >= 32 && fr[0] < 127) ? (char)fr[0] : '?',
                    (unsigned)fr[0], as_collected, t, srl,
                    (unsigned)r->sr_win[f].len,
                    sr_frame_crc(fr, r->sr_win[f].len));
        for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
            Member* m = &r->members[i];
            if (!m->used) continue;
            send_to(r, m, SR_T_DATA, r->sr_win[f].slot, fr, r->sr_win[f].len);
        }
    }
    uint8_t pl[12];
    memcpy(pl + 0, &r->sr_window, 4);
    memcpy(pl + 4, &r->sr_bf, 4);
    memcpy(pl + 8, &r->sr_gran, 4);
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        Member* m = &r->members[i];
        if (!m->used) continue;
        send_to(r, m, SR_T_RELEASE, 0, pl, 12);
        /* the delivered-frontier map: this member's ack of the release's dl
         * seq (keepalive) will advance sr_delivered to this grant. NO dup
         * twin: at W=125 the per-member datagram rate is the path's
         * bottleneck (the WSL NAT test path congests at ~60 dg/s) and the
         * S2 lanes cover a lost release in ~one recovery cycle */
        m->sr_relw[m->dl_seq & (SR_DL_RING - 1u)] = r->sr_window;
    }
    if (g_verbose >= 2)
        logf_ts("stream room %s: window %u released (%u cmds, BF %u x G %u ms) "
                "[pace %ux%u pend %ux%u exec %u]",
                room_id(r), r->sr_window, r->sr_win_n, r->sr_bf, r->sr_gran,
                r->sr_pace_bf, r->sr_pace_gran, r->sr_pend_bf, r->sr_pend_g,
                r->sr_pend_exec);
    r->sr_grant = r->sr_window;
    r->sr_window++;
    r->sr_window_open = now;
    r->sr_win_n = 0;
}

/* HELLO/FIND payload: u32 roomKey, u32 selfDPID, u32 epoch, u16 expectedHumans,
 * u8 flags(bit0=host), u8 pad = 16 bytes. */
static void handle_hello(uint8_t type, const uint8_t* payload, uint16_t len,
                         const struct sockaddr_in* from)
{
    (void)type;
    uint32_t key32 = 0, self_dpid = 0, epoch = 0;
    uint16_t expected = 0;
    uint8_t flags = 0;
    if (len >= 16) {
        memcpy(&key32, payload, 4);
        memcpy(&self_dpid, payload + 4, 4);
        memcpy(&epoch, payload + 8, 4);
        memcpy(&expected, payload + 12, 2);
        flags = payload[14];
    }
    int is_host = (flags & 1) != 0;

    if (!self_dpid) {
        /* selfDPID=0: the client's engine hadn't assigned its player id yet
         * (Me/dcoID race at session entry) - seating it would poison the
         * slot table with a zero DPID; the client re-HELLOs once it has one */
        uint8_t buf[SR_HEADER_LEN];
        uint32_t total = sr_build(buf, sizeof buf, 0, SR_T_NOROOM, 0, 0, NULL, 0);
        if (total) send_raw(from, buf, total);
        if (g_verbose >= 1)
            logf_ts("HELLO from %s:%u refused: selfDPID 0 (client will retry)",
                    inet_ntoa(from->sin_addr), ntohs(from->sin_port));
        return;
    }

    /* relocated room: tombstone wins unless the client carries a newer epoch */
    Tomb* tb = tomb_by_key(key32);
    if (tb && tb->epoch >= epoch) {
        uint8_t pl[14];
        memcpy(pl, &key32, 4);
        memcpy(pl + 4, &tb->ip, 4);
        pl[8] = (uint8_t)(tb->port & 0xFF);
        pl[9] = (uint8_t)(tb->port >> 8);
        memcpy(pl + 10, &tb->epoch, 4);
        uint8_t buf[SR_HEADER_LEN + sizeof pl];
        uint32_t total = sr_build(buf, sizeof buf, 0, SR_T_REDIRECT, 0, 0, pl, sizeof pl);
        if (total) send_raw(from, buf, total);
        if (g_verbose >= 1)
            logf_ts("redirected %s:%u to peer for key %08X (epoch %u)",
                    inet_ntoa(from->sin_addr), ntohs(from->sin_port), key32, tb->epoch);
        return;
    }

    uint8_t key[16] = { 0 };
    memcpy(key, &key32, 4);
    int created = 0;
    Room* r = room_by_key(key, &created, is_host);
    if (created && g_verbose >= 1)
        logf_ts("room %s created", room_id(r));
    if (!r) {
        /* joiner (or FIND) raced ahead of the host's create: keep FINDing */
        if (g_verbose >= 1)
            logf_ts("FIND from %s:%u: no room for key %08X yet (NOROOM)",
                    inet_ntoa(from->sin_addr), ntohs(from->sin_port), key32);
        uint8_t buf[SR_HEADER_LEN];
        uint32_t total = sr_build(buf, sizeof buf, 0, SR_T_NOROOM, 0, 0, NULL, 0);
        if (total) send_raw(from, buf, total);
        return;
    }
    r->last_activity = now_ms();

    /* re-ack: same address already seated */
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        Member* m = &r->members[i];
        if (m->used &&
            m->addr.sin_addr.s_addr == from->sin_addr.s_addr &&
            m->addr.sin_port == from->sin_port)
        {
            m->last_seen = now_ms();
            m->dpid = self_dpid;
            if (g_verbose >= 1)
                logf_ts("re-HELLO slot %u room %s (re-ack, uplink resumes at seq %u)",
                        m->slot, room_id(r), m->rx_next);
            /* S1: the uplink seq space is RETAINED across a re-ack (the
             * member never left the room) - WELCOME tells the client where
             * to resume so both sides agree after the reconnect blackout */
            uint8_t pl[20];
            uint32_t t = m->token;
            uint32_t gr = grant_for(m, r->turn_ms);
            uint32_t wexp = m->rx_next;
            uint32_t wflags = 1;               /* v3.1 bit0: stream-capable (S4+S5) */
            memcpy(pl + 0, &t, 4); memcpy(pl + 4, &gr, 4);
            memcpy(pl + 8, &m->rtt, 4); memcpy(pl + 12, &wexp, 4);
            memcpy(pl + 16, &wflags, 4);
            send_to(r, m, SR_T_WELCOME, m->slot, pl, 20);
            return;
        }
    }

    /* S3.2: DPID re-claim - a client re-HELLOing with a DPID that matches a
     * seated member re-ACKs that seat in place (a crashed/restarted client,
     * or a relay uplink change): the seat is refreshed instead of leaking a
     * duplicate seat and a zombie member.
     * The seat's TOKEN is PRESERVED: a racing join retry may have already
     * delivered a WELCOME carrying it, and re-tokening here would leave the
     * client holding a stale token (every keepalive/probe answer/report
     * then hits "unknown token" - last_seen freezes, the members time out,
     * the room dissolves: the intermittent full-run join failures).
     * Without the guard this also converts the racing-HELLO duplicate-seat
     * class into a harmless re-ack. Seat claiming is unauthenticated by
     * design (the join phase has no pre-shared secret; the token gates the
     * DATA streams) - documented in docs §5. */
    for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
        Member* om = &r->members[i];
        if (om->used && om->dpid == self_dpid) {
            uint32_t keep_token = om->token;
            memset(om, 0, sizeof *om);
            om->used = 1;
            om->slot = (uint8_t)i;
            om->token = keep_token;
            om->dpid = self_dpid;
            om->addr = *from;
            om->last_seen = om->last_heartbeat = om->last_probe = now_ms();
            om->rx_next = 1;
            om->grant = grant_for(om, r->turn_ms);
            uint8_t pl[20];
            uint32_t t = om->token;
            uint32_t wexp = om->rx_next;
            uint32_t wflags = 1;               /* v3.1 bit0: stream-capable (S4+S5) */
            memcpy(pl + 0, &t, 4);
            memcpy(pl + 4, &om->grant, 4);
            memcpy(pl + 8, &om->rtt, 4);
            memcpy(pl + 12, &wexp, 4);
            memcpy(pl + 16, &wflags, 4);
            send_to(r, om, SR_T_WELCOME, i, pl, 20);
            logf_ts("slot %u re-acked (DPID %08X re-claim, token kept) [room %s]",
                    i, self_dpid, room_id(r));
            return;
        }
    }

    uint8_t slot = free_slot(r);
    if (!slot) {
        logf_ts("HELLO from %s:%u refused: room %s full",
                inet_ntoa(from->sin_addr), ntohs(from->sin_port), room_id(r));
        uint8_t buf[SR_HEADER_LEN];
        uint32_t total = sr_build(buf, sizeof buf, 0, SR_T_NOROOM, 0, 0, NULL, 0);
        if (total) send_raw(from, buf, total);
        return;
    }

    /* joiners never create; reaching here means the room exists -> join */

    Member* m = &r->members[slot];
    memset(m, 0, sizeof *m);
    m->used = 1;
    m->slot = slot;
    m->token = rand32();
    m->dpid = self_dpid;
    m->addr = *from;
    m->last_seen = m->last_heartbeat = m->last_probe = now_ms();
    m->rx_next = 1;                        /* S1: fresh uplink seq space */
    m->grant = grant_for(m, r->turn_ms);   /* fresh member: floor grant (2) */
    if (created)
        r->creator_token = m->token;   /* creator == host; pregame only */
    uint8_t pl[20];
    uint32_t t = m->token;
    uint32_t wexp = m->rx_next;
    uint32_t wflags = 1;                   /* v3.1 bit0: stream-capable (S4+S5) */
    memcpy(pl + 0, &t, 4); memcpy(pl + 4, &m->grant, 4);
    memcpy(pl + 8, &m->rtt, 4); memcpy(pl + 12, &wexp, 4);
    memcpy(pl + 16, &wflags, 4);
    send_to(r, m, SR_T_WELCOME, slot, pl, 20);
    send_slottable(r);
    if (g_peer_count) send_fleet(m);
    logf_ts("slot %u joined room %s as %s (%s:%u) token=%08X",
            slot, room_id(r), created ? "host" : "joiner",
            inet_ntoa(from->sin_addr), ntohs(from->sin_port), t);
}

/* S2: re-stream the retained fan-out datagrams [from, to] to the member,
 * byte-identical from its replay ring. Ring slots whose seq moved on (wrap
 * / late request) miss cleanly and are skipped. Returns the count sent.
 * v3: single send (DUP-SEND retired); retained datagrams embed a send-time
 * reverse-state trailer - the shim takes max(rack) per peer. */
static int dl_restream(Member* m, uint32_t from, uint32_t to)
{
    if (from == 0 || to < from) return 0;
    if (to - from + 1 > SR_NACK_MAX) to = from + SR_NACK_MAX - 1;
    int n = 0;
    for (uint32_t s = from; s <= to; ++s) {
        struct DlRing* e = &m->dl_ring[s & (SR_DL_RING - 1u)];
        if (e->seq == s && e->len) {
            /* v3: single send - the retained datagram's embedded trailer
             * is send-time (stale); the shim takes max(rack) per peer. */
            send_raw(&m->addr, e->dg, e->len);
            ++n;
        }
    }
    return n;
}

static void handle(uint8_t* d, uint32_t dlen, const struct sockaddr_in* from)
{
    uint32_t token = 0, seq = 0; uint8_t type = 0, aux = 0; const uint8_t* payload = NULL;
    uint16_t len = sr_parse(d, dlen, &token, &type, &aux, &seq, &payload);
    if (len == 0 && type == 0) {
        /* S3.2: malformed datagram (bad magic/length) - logged so nothing
         * disappears between "arrived at the socket" and "processed" */
        if (g_verbose >= 2)
            logf_ts("DROP malformed (%u bytes) from %s:%u", dlen,
                    inet_ntoa(from->sin_addr), ntohs(from->sin_port));
        return;
    }

    switch (type)
    {
    case SR_T_HELLO:
    case SR_T_FIND:
        handle_hello(type, payload, len, from);
        return;

    case SR_T_DATA: {
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m) {
            if (g_verbose >= 1)
                logf_ts("DATA from unknown token %08X (len %u)", token, len);
            return;
        }
        if (aux != m->slot || len == 0) return;
        if (seq == 0) return;   /* v2 DATA always carries the shim's uplink seq */
        m->last_seen = now_ms();
        r->last_activity = now_ms();

        /* S1 uplink reliability (docs §9 S1): contiguity lives in SHIM-SEQ
         * space. A duplicate - behind the contiguous edge or already marked
         * in the window - is dropped WITHOUT a second relay (the receiving
         * engines dedup by GTD serial natively, but the relay must not fan
         * a re-send out twice either). A hole NACKs back, rate-limited. */
        if (seq < m->rx_next ||
            (seq - m->rx_next < SR_RX_WINDOW &&
             ((m->rx_ooo >> (seq - m->rx_next)) & 1u)))
        {
            if (g_verbose >= 2)
                logf_ts("DATA slot %u seq %u duplicate (rx_next %u) - not relayed",
                        m->slot, seq, m->rx_next);
            return;
        }
        if (seq - m->rx_next >= SR_RX_WINDOW) {
            /* window overflow: the sender outran the tracker by more than
             * SR_RX_WINDOW - the buried seqs are unrecoverable here (the DP
             * peer-pull still covers them until S3); NACK the first chunk,
             * then resume past the jump so the stream is not stuck */
            logf_ts("DATA slot %u seq %u beyond window (rx_next %u): "
                    "NACKing %u..%u, resuming past the jump",
                    m->slot, seq, m->rx_next, m->rx_next,
                    m->rx_next + SR_NACK_MAX - 1);
            nack_range(r, m, m->rx_next, m->rx_next + SR_NACK_MAX - 1);
            m->rx_next = seq + 1;
            m->rx_ooo = 0;
        } else {
            if (seq > m->rx_next)
                nack_range(r, m, m->rx_next, seq - 1);
            m->rx_ooo |= 1ull << (seq - m->rx_next);
            while (m->rx_ooo & 1ull) { m->rx_ooo >>= 1; ++m->rx_next; }
        }
        if (seq > m->rx_high) m->rx_high = seq;

        /* v3 reverse-state trailer (docs §9 S3.2): the shim's DOWNLINK view
         * rides every uplink DATA datagram. Confirmed holes = fan-out seqs
         * in (rack, dl_seq] the shim has NOT received - re-stream them at
         * frame cadence (one attempt per trailer change; the next trailer
         * still showing the hole re-arms an attempt). Stale trailers in
         * replayed ring copies are ignored by the monotonic rack guard. */
        {
            uint32_t tr_rack = 0, tr_hmask = 0;
            if (sr_trailer_read(d, dlen, SR_HEADER_LEN, len, &tr_rack, &tr_hmask)
                && tr_rack <= m->dl_seq
                && (tr_rack > m->tr_rack || tr_hmask != m->tr_hmask)) {
                if (tr_rack + 1 <= m->dl_seq) {
                    /* RTT-aware age gate: a fan-out younger than the measured
                     * round trip is IN FLIGHT, not lost - re-streaming it
                     * would triple downlink traffic under pure delay. True
                     * losses re-stream once their age exceeds the gate
                     * (each later trailer still showing them re-arms). The
                     * rtt is SANITIZED (capped at 1 s): under a re-stream
                     * flood the probe RTT inflates absurdly, which would
                     * disable the gate and sustain the flood. The volume is
                     * capped per trailer event: a burst loss is re-streamed
                     * across consecutive trailers (the frame-cadence retry)
                     * instead of one unbounded burst - the flood cycle the
                     * W=125 WSL-NAT path produced is bounded by design. */
                    uint32_t min_age = (m->rtt > 1000u ? 1000u : m->rtt) + 50u;
                    uint64_t nowT = now_ms();
                    uint32_t from = tr_rack + 1, to = m->dl_seq, sent = 0;
                    if (to - from + 1 > 32) to = from + 31;   /* mask depth */
                    for (uint32_t s = from; s <= to && sent < 4; ++s) {
                        if ((tr_hmask >> (s - from)) & 1u) continue;   /* received */
                        struct DlRing* e = &m->dl_ring[s & (SR_DL_RING - 1u)];
                        if (e->seq == s && e->when && nowT - e->when < min_age)
                            continue;                              /* in flight */
                        sent += dl_restream(m, s, s);
                    }
                    if (sent && g_verbose >= 2)
                        logf_ts("trailer slot %u rack %u -> %u downlink re-streamed",
                                m->slot, tr_rack, sent);
                }
                m->tr_rack = tr_rack;
                m->tr_hmask = tr_hmask;
            }
        }

        /* S3.2 grant cadence: the turn period is measured PER ORIGIN - this
         * origin's own frame-to-frame gaps are its turn cadence, robust to
         * N-client interleaving (a room-level gap EWMA measures the combined
         * frame cadence, ~tau/N, and halves the ms->turns conversion) and to
         * the proactive duplicates (intra-pair gaps fall under the 80 ms
         * filter). Room.last_data stays for the relocation guard. */
        uint64_t nowD = now_ms();
        if (m->last_data_when) {
            uint64_t gap = nowD - m->last_data_when;
            if (gap >= SR_GRANT_DROP_MS && gap <= 5000u) {
                uint32_t sample = gap > 2000u ? 2000u : (uint32_t)gap;
                /* 1/8 EWMA: the estimate must not chase burst noise */
                r->turn_ms = (r->turn_ms * 7u + sample) / 8u;
            }
        }
        m->last_data_when = nowD;
        r->last_data = nowD;
        if (g_verbose >= 2)
            logf_ts("DATA slot %u seq %u -> room %s (len %u, t %c(0x%02X))",
                    m->slot, seq, room_id(r), len,
                    (payload[0] >= 32 && payload[0] < 127) ? (char)payload[0] : '?',
                    (unsigned)payload[0] & 0xFF);
        ++g_data_relayed;
        /* S4+S5 per-type semantics (docs §9): in stream mode '>' commands
         * are COLLECTED into the open window (stamped with the window turn
         * at close, fanned out to all members - the originator's echo IS
         * its execution), 'D' announces are upstream telemetry only (the
         * controller's input; never relayed peer-to-peer), and everything
         * else ('M' checksums - unrestamped, origin excluded, byte-
         * identical to the stage-3 relay - and any unexpected type) relays
         * exactly as before. */
        if (r->stream) {
            uint8_t t0 = payload[0];
            if (t0 == '>') {
                if (r->sr_win_n < SR_WIN_MAX) {
                    r->sr_win[r->sr_win_n].slot = m->slot;
                    r->sr_win[r->sr_win_n].len = (uint16_t)len;
                    memcpy(r->sr_win[r->sr_win_n].frame, payload, len);
                    if (g_verbose >= 2)
                        logf_ts("stream room %s: collect slot %u '>' turn %u "
                                "serial %u len %u crc %08X (win %u)",
                                room_id(r), m->slot,
                                len >= 8 ? (unsigned)(payload[4] |
                                    (payload[5] << 8) | (payload[6] << 16) |
                                    ((uint32_t)payload[7] << 24)) : 0,
                                len >= 12 ? (unsigned)(payload[8] |
                                    (payload[9] << 8) | (payload[10] << 16) |
                                    ((uint32_t)payload[11] << 24)) : 0,
                                (unsigned)len, sr_frame_crc(payload, len),
                                r->sr_window);
                    r->sr_win_n++;
                } else if (g_verbose >= 1)
                    logf_ts("stream room %s: window overflow (%u '>' cap) - command dropped",
                            room_id(r), (unsigned)SR_WIN_MAX);
                return;
            }
            if (t0 == 'S') {
                /* S4+S5 Form C (docs §9): the HOST ENGINE's native 'S' - the
                 * schedule change emitted through the native
                 * SendSpeedChange/CommOut with the native serial stamping
                 * (the host's own GTDSerialNo++ and PlayerHighSerialNumber[Me]).
                 * Collected into the window like a '>' command - released with
                 * the window's set, the turn-indexed ExecTurn preserved as
                 * issued (the same treatment as every other command; the
                 * clients' receive-side rewrite re-normalizes the serial at
                 * inject). The window cadence adopts the relayed schedule
                 * (the pacing tracker, not the policy - the host's native
                 * loop owns the values). */
                if (r->sr_win_n < SR_WIN_MAX) {
                    r->sr_win[r->sr_win_n].slot = m->slot;
                    r->sr_win[r->sr_win_n].len = (uint16_t)len;
                    memcpy(r->sr_win[r->sr_win_n].frame, payload, len);
                    if (g_verbose >= 2)
                        logf_ts("stream room %s: collect slot %u 'S' turn %u "
                                "{bf %u g %u exec %u} serial %u len %u "
                                "crc %08X (win %u) - ExecTurn re-stamped "
                                "win+1 at close",
                                room_id(r), m->slot,
                                len >= 8 ? (unsigned)(payload[4] |
                                    (payload[5] << 8) | (payload[6] << 16) |
                                    ((uint32_t)payload[7] << 24)) : 0,
                                len >= 14 ? (unsigned)(payload[12] |
                                    (payload[13] << 8)) : 0,
                                len >= 16 ? (unsigned)(payload[14] |
                                    (payload[15] << 8)) : 0,
                                len >= 18 ? (unsigned)(payload[16] |
                                    (payload[17] << 8)) : 0,
                                len >= 12 ? (unsigned)(payload[8] |
                                    (payload[9] << 8) | (payload[10] << 16) |
                                    ((uint32_t)payload[11] << 24)) : 0,
                                (unsigned)len, sr_frame_crc(payload, len),
                                r->sr_window);
                    r->sr_win_n++;
                } else if (g_verbose >= 1)
                    logf_ts("stream room %s: window overflow (%u cap) - schedule 'S' dropped",
                            room_id(r), (unsigned)SR_WIN_MAX);
                if (len >= 14) {
                    uint16_t nbf, ng;
                    memcpy(&nbf, payload + 12, 2);
                    memcpy(&ng, payload + 14, 2);
                    /* Form C adoption: the host's requested schedule. The
                     * releases ALREADY carry it (the host requested it FROM
                     * a release) - adopt only when it differs from the
                     * announced pair (a mid-flight emission of an older
                     * request), through the reachability-gated announcement.
                     * NEVER straight into the pacing pair - adopting the
                     * cadence at collection ran the grant frontier ~2.5x the
                     * field's pace for the whole margin window (the in-
                     * engine OOS: the trailing client crawled 70 turns
                     * behind, its pending-'S' slot stayed occupied, the
                     * next change was guard-dropped on it alone, and the
                     * diverged schedule histories mismatched the 'M'
                     * WTime checksums). */
                    if (nbf && ng && (nbf != r->sr_bf || ng != r->sr_gran))
                        sr_announce_schedule(r, nbf, ng,
                                             r->sr_window + SR_SCHED_MARGIN);
                }
                return;
            }
            if (t0 == 'D') {
                m->last_telem = now_ms();   /* the in-game participation signal */
                if (len >= 8) {
                    uint32_t a;
                    memcpy(&a, payload + 4, 4);
                    if (m->sr_inc)
                        m->sr_announced = a - m->sr_inc;
                    else
                        m->sr_announced = a;    /* no TURNBASE yet: best effort */
                }
                /* the machine-capability report: the announce's hint byte 9
                 * (the frame's byte 21) = GetAvgFrameRate's 50-frame mean of
                 * the per-frame loop cost, x the client's 1.15 headroom - the
                 * G controller's sole input (the vanilla hint field, already
                 * flowing; 0 = no report yet). The vanilla hint[8] (the
                 * latency-mixed one) is ignored. */
                if (len >= 22 && payload[21])
                    m->sr_need = payload[21];
                if (g_verbose >= 2)
                    logf_ts("stream room %s: telemetry slot %u announced %u (A %u, inc %u, need %u)",
                            room_id(r), m->slot, m->sr_announced, len >= 8 ?
                            (uint32_t)(payload[4] | (payload[5] << 8) |
                                       (payload[6] << 16) | ((uint32_t)payload[7] << 24)) : 0,
                            m->sr_inc, m->sr_need);
                return;
            }
            /* 'M' and anything else: relayed unrestamped EXCEPT the serial -
             * restamped with the origin's hole-free server counter (the 'D'
             * consumption punched gaps into the senders' serial space; the
             * receivers' serial gate would park the whole stream behind the
             * first missing 'D' serial) */
            {
                uint8_t tmp[SR_MAX_PAYLOAD];
                uint32_t srl = ++r->sr_serial[m->slot];
                memcpy(tmp, payload, len);
                memcpy(tmp + 8, &srl, 4);
                broadcast(r, SR_T_DATA, m->slot, tmp, len, m->slot);
            }
            return;
        }
        broadcast(r, SR_T_DATA, m->slot, payload, len, m->slot);
        return;
    }

    case SR_T_TURNBASE: {
        /* S4+S5 (docs §9): match-start stream base {current_turn, inc, BF,
         * G}. The shim emits it on the FIRST in-game divert, ordered before
         * any turn-traffic datagram already queued - the room arms stream
         * mode here and opens the first collection window at the reported
         * base. Members re-HELLOing mid-match (reconnect) re-report: their
         * inc/announced refresh, the running clock is untouched (mid-match
         * join alignment remains an open item, docs §9). */
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m || len < 16) return;
        uint32_t cturn, inc, bf, gran;
        memcpy(&cturn, payload, 4);
        memcpy(&inc, payload + 4, 4);
        memcpy(&bf, payload + 8, 4);
        memcpy(&gran, payload + 12, 4);
        m->sr_inc = inc;
        m->sr_announced = cturn;
        m->last_telem = now_ms();     /* the TURNBASE is the member's first
                                       * in-game participation signal */
        m->grant = inc ? inc : 2;         /* the heartbeat's grant field: the
                                           * stable depth (stage-2 grant retired
                                           * with the ack mesh) */
        uint64_t nowT = now_ms();
        if (!r->stream) {
            r->stream = 1;
            r->sr_window = cturn;
            r->sr_grant = 0;
            /* the release cadence STARTS at the clients' own schedule (the
             * TURNBASE pair = their engine-native budget): they keep up from
             * the first window, no adoption trail. The controller then walks
             * BF (and G) toward the W target one step per cooldown episode -
             * each step's 'S' is applied by the clients before the next one
             * fires (the smooth schedule adoption; an immediate jump to W
             * would put ExecTurn beyond a lagging client's reach forever and
             * the cadence would outrun the field). */
            r->sr_bf = bf ? bf : 10u;
            r->sr_gran = gran ? gran : 30u;
            if (r->sr_gran < SR_STREAM_G_MIN) r->sr_gran = SR_STREAM_G_MIN;
            if (r->sr_gran > SR_STREAM_G_MAX) r->sr_gran = SR_STREAM_G_MAX;
            /* the pacing pair starts at the clients' own base schedule */
            r->sr_pace_bf = r->sr_bf;
            r->sr_pace_gran = r->sr_gran;
            r->sr_pend_exec = 0;
            r->sr_window_open = nowT;
            r->sr_high_run = r->sr_low_run = 0;
            r->sr_hold_since = 0;
            r->sr_win_n = 0;
            r->sr_sched_win = r->sr_window;   /* the change cooldown starts here */
            logf_ts("room %s: STREAM MODE armed (base turn %u, inc %u, BF %u x G %u ms)",
                    room_id(r), cturn, inc, r->sr_bf, r->sr_gran);
        } else {
            /* a later TURNBASE (another member's first divert, or a
             * reconnect): widen the base while the first window is still
             * open, keep the clock otherwise */
            if (!r->sr_grant && cturn > r->sr_window) {
                logf_ts("room %s: base widened %u -> %u (TURNBASE from slot %u)",
                        room_id(r), r->sr_window, cturn, m->slot);
                r->sr_window = cturn;
            }
            if (g_verbose >= 1)
                logf_ts("room %s: TURNBASE slot %u (turn %u, inc %u, BF %u, G %u) [streaming]",
                        room_id(r), m->slot, cturn, inc, bf, gran);
        }
        return;
    }

    case SR_T_KEEPALIVE: {
        Member* m = member_by_token(token, NULL);
        if (!m) {
            /* S3.2: unknown-token keepalives are the stale-seat signature
             * (a client holding a token from a re-tokened seat) - log at
             * most 1/s so a stale client cannot flood the verbose log */
            static uint32_t unk_last = 0;
            uint32_t nowU = (uint32_t)now_ms();
            if (g_verbose >= 2 && nowU - unk_last >= 1000) {
                unk_last = nowU;
                logf_ts("KEEPALIVE unknown token %08X (stale seat signature)", token);
            }
            return;
        }
        m->last_seen = now_ms();
        if (g_verbose >= 2)
            logf_ts("KEEPALIVE slot %u (ack %u, dl_seq %u)", m->slot, m->dl_ack, m->dl_seq);
        /* S2: +4 B payload = received-through downlink seq. The stall timer
         * in tick() re-streams anything unacked beyond SR_DL_STALL_MS - the
         * downlink mirror of the shim's uplink stall timer (a fan-out
         * dropped with nothing behind it is invisible to NACK). */
        if (len >= 4) {
            uint32_t ack;
            memcpy(&ack, payload, 4);
            if (ack > m->dl_ack) {
                /* S3.2 grant window: delivery delay of the worst
                 * newly-acked frame (the recovered hole - the OLDEST of the
                 * range), corrected for the ack-cadence quantization (the
                 * ack rides the 150 ms keepalive; the FULL interval is
                 * reporting lag - a MAX statistic sits at the ceiling), into
                 * the member's window max */
                uint32_t old = m->dl_ack;
                struct DlRing* e = &m->dl_ring[(old + 1) & (SR_DL_RING - 1u)];
                if (e->seq == old + 1 && e->when) {
                    uint64_t nowA = now_ms();
                    uint32_t sample = (uint32_t)(nowA > e->when ? nowA - e->when : 0);
                    sample = (sample > SR_KA_QUANT_MS) ? sample - SR_KA_QUANT_MS : 0;
                    if (sample > m->dl_cur_max) m->dl_cur_max = sample;
                }
                m->dl_ack = ack;
                /* S4+S5: the delivered grant frontier - the largest
                 * grant_turn among the RELEASE datagrams the new ack covers
                 * (the ring depth caps the scan; stale slots are harmless -
                 * an acked seq must have been built) */
                uint32_t hi = ack;
                if (hi - old > SR_DL_RING) hi = old + SR_DL_RING;
                for (uint32_t s = old + 1; s <= hi; ++s) {
                    uint32_t w = m->sr_relw[s & (SR_DL_RING - 1u)];
                    if (w > m->sr_delivered) m->sr_delivered = w;
                }
            }
            /* S3.2: the stall-timer arm - maintained on EVERY keepalive, not
             * only on ack advances: the tail-loss case (a fan-out dropped
             * with nothing behind it) never produces an ack advance, and
             * arming only on advances made the stall timer blind to exactly
             * the case it exists for (the post-drain fan-out failure) */
            if (m->dl_ack >= m->dl_seq) m->dl_unack_since = 0;
            else if (!m->dl_unack_since) m->dl_unack_since = now_ms();
            if (len >= 8) {
                /* S3.2: the shim's EFFECTIVE uplink RTT window max (first
                 * divert -> server-acked, including retransmission waits,
                 * quantization-corrected) - the probe RTT is a 2->3
                 * measurement that never sees the 1->2 loss segment (the
                 * stage-2 finding: grant=2 through a 25% loss session) */
                uint32_t ulrtt;
                memcpy(&ulrtt, payload + 4, 4);
                if (ulrtt <= 60000u) m->ul_win_max = ulrtt;
            }
        }
        return;
    }

    case SR_T_PONG: {
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m || len != 4) {
            if (g_verbose >= 2)
                logf_ts("PONG rejected (token %08X, len %u)", token, len);
            return;
        }
        uint32_t tSent;
        memcpy(&tSent, payload, 4);
        uint64_t now = now_ms();
        uint64_t sent = tSent;
        uint64_t diff = (now > sent) ? (now - sent) : 0;
        if (diff > 60000) diff = 60000;
        m->rtt = (uint32_t)diff;
        /* smoothed RTT + jitter feed the stage-2 grant; single samples are
         * clamped so one lost-probe spike cannot deepen the pipeline */
        uint32_t sample = diff > 3000u ? 3000u : (uint32_t)diff;
        if (m->have_rtt) {
            uint32_t prev = m->rtt_ewma;
            uint32_t delta = sample > prev ? sample - prev : prev - sample;
            m->jitter = (m->jitter * 3u + delta) / 4u;
            m->rtt_ewma = (m->rtt_ewma * 3u + sample) / 4u;
        } else {
            m->rtt_ewma = sample;
        }
        m->have_rtt = 1;
        m->last_seen = now;
        r->last_activity = now;
        if (g_verbose >= 2)
            logf_ts("PONG slot %u rtt %u ms", m->slot, m->rtt);
        return;
    }

    case SR_T_NACK: {
        /* S2: the shim found a hole in its DOWNLINK seq stream - re-stream
         * the retained fan-out datagrams byte-identical from its replay
         * ring. (The same type flows the other way in S1: efserver -> shim
         * re-send requests for the shim's uplink send ring.) The shim
         * rate-limits its requests; honoring each is bounded by the cap. */
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m || len < 8) return;
        uint32_t from, to;
        memcpy(&from, payload, 4);
        memcpy(&to, payload + 4, 4);
        if (from == 0 || to < from) return;
        m->last_seen = now_ms();
        int n = dl_restream(m, from, to);
        if (g_verbose >= 1)
            logf_ts("REPLAY slot %u seqs %u..%u: %u re-streamed (downlink gap)",
                    m->slot, from, to, n);
        return;
    }

    case SR_T_BYE: {
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (m) drop_member(r, m, "BYE", 1);
        return;
    }

    case SR_T_PING: {
        /* stateless fleet probe: echo, no room/token involved */
        if (len != 4) return;
        uint8_t buf[SR_HEADER_LEN + 4];
        uint32_t total = sr_build(buf, sizeof buf, 0, SR_T_PONG, 0, 0, payload, 4);
        if (total) send_raw(from, buf, total);
        return;
    }

    case SR_T_LOCK:
    case SR_T_UNLOCK: {
        uint32_t key32 = 0;
        if (len >= 4) memcpy(&key32, payload, 4);
        uint8_t key[16] = { 0 };
        memcpy(key, &key32, 4);
        Room* r = room_by_key(key, NULL, 0);
        if (!r) return;
        r->locked = (type == SR_T_LOCK);
        logf_ts("room %s %s", room_id(r), r->locked ? "LOCKED (countdown)" : "unlocked");
        return;
    }

    case SR_T_REPORT: {
        /* payload: u32 roomKey, u8 n, n x {u32 ip, u16 port, u32 rtt} */
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m || len < 5) return;
        uint8_t n = payload[4];
        if (len < (uint32_t)(5 + n * 10) || n > SR_MAX_PEERS) return;
        r->last_activity = now_ms();
        m->last_seen = now_ms();
        uint64_t now = now_ms();
        const uint8_t* p = payload + 5;
        for (int i = 0; i < n; ++i, p += 10) {
            uint32_t ip; uint16_t port; uint32_t rtt;
            memcpy(&ip, p, 4);
            port = (uint16_t)(p[4] | (p[5] << 8));
            memcpy(&rtt, p + 6, 4);
            for (int pi = 0; pi < g_peer_count; ++pi) {
                if (g_peers[pi].ip == ip && g_peers[pi].port == port) {
                    m->probe[pi].ip = ip;
                    m->probe[pi].port = port;
                    m->probe[pi].rtt = rtt;
                    m->probe[pi].when = now;
                    break;
                }
            }
        }
        return;
    }

    default:
        return;
    }
}

static void relocate_room(Room* r, int peer_idx)
{
    uint32_t key32;
    memcpy(&key32, r->key, 4);
    uint32_t epoch = ++g_reloc_epoch;
    tomb_add(key32, g_peers[peer_idx].ip, g_peers[peer_idx].port, epoch);
    uint8_t pl[14];
    memcpy(pl, &key32, 4);
    memcpy(pl + 4, &g_peers[peer_idx].ip, 4);
    pl[8] = (uint8_t)(g_peers[peer_idx].port & 0xFF);
    pl[9] = (uint8_t)(g_peers[peer_idx].port >> 8);
    memcpy(pl + 10, &epoch, 4);
    for (int round = 0; round < 3; ++round)
        broadcast(r, SR_T_RELOCATE, 0, pl, sizeof pl, 0);
    logf_ts("room %s relocating to peer %s:%u (epoch %u)",
            room_id(r), inet_ntoa((struct in_addr){ g_peers[peer_idx].ip }),
            g_peers[peer_idx].port, epoch);
    r->used = 0;    /* tombstone covers stragglers; members re-form on the peer */
}

static void tick(void)
{
    uint64_t now = now_ms();
    int members = 0, rooms = 0;

    for (unsigned ti = 0; ti < SR_MAX_ROOMS; ++ti) {
        if (g_tombs[ti].used && now - g_tombs[ti].when > SR_TOMBSTONE_MS)
            g_tombs[ti].used = 0;
    }

    for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri) {
        Room* r = &g_rooms[ri];
        if (!r->used) continue;
        int room_members = 0;
        for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
            Member* m = &r->members[i];
            if (!m->used) continue;
            room_members++;
            if (now - m->last_seen > SR_KEEPALIVE_TIMEOUT_MS) { drop_member(r, m, "timeout", 0); continue; }
            /* S1: a still-open uplink gap re-fires even when no further
             * out-of-order DATA arrives (the NACK datagram itself may have
             * been lost); nack_range applies the rate limit */
            if (m->rx_ooo && m->rx_high > m->rx_next)
                nack_range(r, m, m->rx_next, m->rx_high - 1);
            /* S2: downlink stall timer - the mirror of the shim's uplink
             * timer. A fan-out dropped with nothing behind it never
             * triggers a NACK (no out-of-order follower); once the member's
             * keepalive ack has lagged the fan-out seq for SR_DL_STALL_MS,
             * re-stream the unacked range (dedup makes it idempotent). The
             * per-pass volume is capped: under a burst-loss episode the
             * unacked range can span dozens of datagrams and an unbounded
             * re-stream burst would amplify the very loss it is repairing
             * (the W=125 flood cycle) - the range resumes on the next
             * stall pass. */
            if (m->dl_seq > m->dl_ack && m->dl_unack_since &&
                now - m->dl_unack_since > SR_DL_STALL_MS) {
                uint32_t hi = m->dl_ack + 8u;
                if (hi > m->dl_seq) hi = m->dl_seq;
                int n = dl_restream(m, m->dl_ack + 1, hi);
                m->dl_unack_since = now;         // retry on the next stall pass
                if (n && g_verbose >= 1)
                    logf_ts("REPLAY slot %u seqs %u..%u: %u re-streamed (stall timer)",
                            m->slot, m->dl_ack + 1, m->dl_seq, n);
            }
            if (now - m->last_heartbeat >= SR_HEARTBEAT_MS) {
                m->last_heartbeat = now;
                uint32_t gr = m->grant ? m->grant : 2;
                uint32_t ack = m->rx_next - 1;  /* S1: cumulative received-through */
                uint8_t pl[12];
                memcpy(pl + 0, &m->rtt, 4);
                memcpy(pl + 4, &gr, 4);
                memcpy(pl + 8, &ack, 4);
                send_to(r, m, SR_T_HEARTBEAT, SR_PROTO_VERSION, pl, 12);
                if (g_verbose >= 2)
                    logf_ts("HEARTBEAT slot %u (rtt %u, grant %u, ack %u)",
                            m->slot, m->rtt, gr, ack);
            }
            /* S3.2 grant evaluation on its own 1 s window (docs §9): the
             * heartbeat still rides every 250 ms; the DECISION is what is
             * slow - a 250 ms evaluation churned the grant on a clean lane
             * (the sweep's baseline measured 2..5). S4+S5: SKIPPED for
             * streaming rooms - the stage-2 grant retires with the ack
             * mesh; a member's inc must stay at its TURNBASE value or the
             * announce decode (A - inc) drifts. */
            if (!r->stream && now - m->last_grant_eval >= SR_GRANT_EVAL_MS) {
                m->last_grant_eval = now;
                /* rotate the downlink window: this second's worst sample
                 * joins the buckets and the window max is recomputed - a
                 * spike holds the grant for SR_GRANT_WIN_S, then ages out */
                for (int bi = SR_GRANT_WIN_S - 1; bi > 0; --bi)
                    m->dl_buck[bi] = m->dl_buck[bi - 1];
                m->dl_buck[0] = m->dl_cur_max;
                m->dl_cur_max = 0;
                m->dl_win_max = 0;
                for (unsigned bi = 0; bi < SR_GRANT_WIN_S; ++bi)
                    if (m->dl_buck[bi] > m->dl_win_max) m->dl_win_max = m->dl_buck[bi];
                /* S3.2 hysteresis adoption: the band evaluator returns g, g+1
                 * or g-1; the target accumulates across evaluations - the
                 * DEEPEN direction adopts after 2 (the window max is
                 * sustained by construction), the RELEASE direction after
                 * SR_GRANT_RELEASE_N (the damper: a brief quiet gap inside a
                 * lossy episode must not shallow the grant right before the
                 * next burst). Movement is inherently +-1 step per
                 * evaluation - the band evaluator cannot skip levels. */
                uint32_t c = grant_eval(m, r->turn_ms);
                if (c == m->grant) {
                    m->grant_cand_n = 0;
                } else {
                    uint32_t need_n = (c > m->grant) ? 2u : SR_GRANT_RELEASE_N;
                    if (c == m->grant_cand && ++m->grant_cand_n >= need_n) {
                        logf_ts("grant slot %u -> %u (probe rtt %u ms, ul win %u ms, "
                                "dl win %u ms, turn ~%u ms)",
                                m->slot, c, m->rtt_ewma, m->ul_win_max,
                                m->dl_win_max, r->turn_ms);
                        m->grant = c;
                        m->grant_cand_n = 0;
                    } else if (c != m->grant_cand) {
                        m->grant_cand = c;
                        m->grant_cand_n = 1;
                    }
                }
            }
            if (now - m->last_probe >= SR_PROBE_MS) {
                m->last_probe = now;
                uint32_t t = (uint32_t)now;
                send_to(r, m, SR_T_PROBE, 0, (uint8_t*)&t, 4);
                if (g_verbose >= 2)
                    logf_ts("PROBE slot %u (tSent %u)", m->slot, t);
            }
        }
        members += room_members;
        if (room_members) rooms++;

        /* S4+S5: the collection-window cadence. The window closes when the
         * shared schedule (BF x G) has elapsed - the server paces the field
         * to its schedule, never to acknowledgments (the §9 ground rule;
         * this is what removes the §6.2 downlink coupling). A silent member
         * pauses the stream for the §9 S2 grace first: the field waits in
         * the vanilla "waiting" state (natively driven - the clients'
         * DoCycle stream gate finds no next-turn data), recovery inside the
         * grace is seamless (the held turns release and the client burst-
         * catches up), and past the grace the server stops covering - the
         * vanilla wait-timeout/drop flow takes over while the clock
         * resumes. */
        /* the reachability-gated pacing adoption first: the window-close
         * cadence must never lead the field's applied schedule (the
         * cadence-lead OOS - see sr_pacing_adoption). */
        if (r->stream && room_members)
            sr_pacing_adoption(r, now);
        if (r->stream && room_members &&
            now - r->sr_window_open >= r->sr_pace_bf * r->sr_pace_gran) {
            Member* silent = NULL;
            for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
                Member* mm = &r->members[i];
                if (mm->used && now - mm->last_seen > SR_STREAM_SILENCE_MS) {
                    silent = mm;
                    break;
                }
            }
            if (silent) {
                if (!r->sr_hold_since) {
                    r->sr_hold_since = now;
                    logf_ts("stream room %s: slot %u silent - holding the turn stream "
                            "(grace %u ms)",
                            room_id(r), silent->slot, (unsigned)SR_STREAM_HOLD_MS);
                }
                if (now - r->sr_hold_since < SR_STREAM_HOLD_MS) {
                    if (g_verbose >= 2)
                        logf_ts("stream room %s: window %u close deferred (silence hold)",
                                room_id(r), r->sr_window);
                } else {
                    /* grace expired: stop covering (the member stays seated -
                     * the vanilla machinery removes it); resume the clock */
                    logf_ts("stream room %s: silence grace expired (slot %u) - "
                            "turn stream resumes",
                            room_id(r), silent->slot);
                    r->sr_hold_since = 0;
                    stream_close_window(r, now);
                }
            } else {
                r->sr_hold_since = 0;
                stream_close_window(r, now);
            }
        }

        /* relocation evaluation: pregame rooms only - a room carrying recent
         * DATA is in-game and frozen (the two-stage server model); the room
         * unlocks after the guard once the DATA stops (back in the lobby).
         * RMS comparison is done on squared values (monotonic under sqrt). */
        if (room_members && g_peer_count && !r->locked &&
            now - r->last_eval >= SR_RELOC_EVAL_MS &&
            now - r->last_reloc >= SR_RELOCATE_DWELL_MS &&
            (!r->last_data || now - r->last_data >= SR_RELOC_INGAME_GUARD_MS))
        {
            r->last_eval = now;
            double local_sqavg = 0.0;
            for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
                if (!r->members[i].used) continue;
                uint32_t rtt = r->members[i].have_rtt ? r->members[i].rtt : SR_RELOC_IMPUTE_RTT;
                local_sqavg += (double)rtt * rtt;
            }
            local_sqavg /= room_members;

            int best = -1;
            double best_sqavg = 0.0;
            for (int pi = 0; pi < g_peer_count; ++pi) {
                double sq = 0.0;
                for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
                    if (!r->members[i].used) continue;
                    uint32_t rtt = SR_RELOC_IMPUTE_RTT;
                    if (r->members[i].probe[pi].when &&
                        now - r->members[i].probe[pi].when <= SR_PROBE_STALE_MS &&
                        g_peers[pi].ip == r->members[i].probe[pi].ip &&
                        g_peers[pi].port == r->members[i].probe[pi].port)
                        rtt = r->members[i].probe[pi].rtt;
                    sq += (double)rtt * rtt;
                }
                double sqavg = sq / room_members;
                if (best < 0 || sqavg < best_sqavg) { best = pi; best_sqavg = sqavg; }
            }

            /* <= (not <) so the all-loopback degenerate case (both rms 0)
             * still exercises relocation; real RTTs are strictly positive */
            if (best >= 0 && best_sqavg * 100.0 <= local_sqavg * (100.0 - SR_RELOCATE_MARGIN_PCT)) {
                logf_ts("room %s: relocating to peer %s:%u (sq-avg %.0f -> %.0f)",
                        room_id(r), inet_ntoa((struct in_addr){ g_peers[best].ip }),
                        g_peers[best].port, local_sqavg, best_sqavg);
                relocate_room(r, best);
                continue;
            }
        }

        if (!r->used) continue;
        if (!room_members && now - r->last_activity > SR_ROOM_IDLE_MS) {
            logf_ts("room %s idle, freeing", room_id(r));
            r->used = 0;
        }
    }
    g_member_count = members;
    g_room_count = rooms;
}

static void on_stop(int sig) { (void)sig; g_stop = 1; }

int main(int argc, char** argv)
{
    if (argc > 1) g_port = (uint16_t)atoi(argv[1]);
    if (argc > 2) g_verbose = (unsigned)atoi(argv[2]);
    if (argc > 4) {
        /* fixed pipeline grant override (0/absent = AUTO per member, docs §6) */
        g_grant = (uint32_t)atoi(argv[4]);
    }
    if (argc > 5) {
        /* S4+W_desired override (docs §9): the turn duration the stream-mode
         * lag controller steers BF x G toward (default 250 ms) */
        g_stream_w = (uint32_t)atoi(argv[5]);
        if (!g_stream_w) g_stream_w = SR_STREAM_W_MS;
    }
    if (argc > 3) {
        /* peers: "ip:port,ip:port" */
        char tmp[512];
        snprintf(tmp, sizeof tmp, "%s", argv[3]);
        for (char* tok = strtok(tmp, ","); tok && g_peer_count < (int)SR_MAX_PEERS;
             tok = strtok(NULL, ","))
        {
            char* colon = strchr(tok, ':');
            if (!colon) continue;
            *colon = 0;
            uint32_t ip = inet_addr(tok);
            uint16_t port = (uint16_t)atoi(colon + 1);
            if (ip == INADDR_NONE || !port) continue;
            g_peers[g_peer_count].ip = ip;
            g_peers[g_peer_count].port = port;
            g_peer_count++;
        }
    }

    signal(SIGINT, on_stop);
    signal(SIGTERM, on_stop);

    g_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_sock < 0) { perror("socket"); return 1; }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(g_port);
    if (bind(g_sock, (struct sockaddr*)&addr, sizeof addr) < 0) { perror("bind"); return 1; }

    struct timeval tv;
    tv.tv_sec = 0; tv.tv_usec = SR_TICK_MS * 1000u;
    setsockopt(g_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    /* S4+S5 hardening (the server-side mirror of the §10 relay fix): the
     * recovery lanes (stall-timer re-streams, trailer-driven re-sends) and
     * the stream-mode window releases fan out in bursts; the default UDP
     * buffers swallow burst tails under load and the loss looks like a
     * pace problem. 256 KB both ways, same as udp_relay.py. */
    {
        int buf = 256 * 1024;
        setsockopt(g_sock, SOL_SOCKET, SO_SNDBUF, &buf, sizeof buf);
        setsockopt(g_sock, SOL_SOCKET, SO_RCVBUF, &buf, sizeof buf);
    }

    uint64_t last_tick = 0;
    uint64_t last_stats = 0;
    logf_ts("efserver listening on udp/%u (grant=%s, verbose=%d, peers=%d, "
            "stream W=%u ms)",
            g_port, g_grant ? "fixed" : "auto (2..10 by rtt/turn)", g_verbose,
            g_peer_count, g_stream_w);

    uint8_t buf[SR_HEADER_LEN + SR_MAX_PAYLOAD + 16];
    while (!g_stop) {
        struct sockaddr_in from;
        socklen_t flen = sizeof from;
        ssize_t r = recvfrom(g_sock, buf, sizeof buf, 0, (struct sockaddr*)&from, &flen);
        if (r >= 0) {
            /* S3.2 diagnostics: raw hex dump of EVERY datagram before any
             * processing - the complete datagram-level trace (arrival bytes,
             * then what the handlers did with them; no holes). Verbose 3. */
            if (g_verbose >= 3) {
                printf("[%010u] UDP %u B <- %s:%u | ",
                       (uint32_t)now_ms(), (unsigned)r,
                       inet_ntoa(from.sin_addr), ntohs(from.sin_port));
                {
                    const uint8_t* p = (const uint8_t*)buf;
                    for (ssize_t i = 0; i < r; ++i) printf("%02x", p[i]);
                }
                printf("\n");
                fflush(stdout);
            }
            handle(buf, (uint32_t)r, &from);
        }
        else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { perror("recvfrom"); }
        uint64_t now = now_ms();
        if (now - last_tick >= SR_TICK_MS) { last_tick = now; tick(); }
        if (g_verbose >= 1 && now - last_stats >= 10000) {
            last_stats = now;
            logf_ts("stats: members %d, DATA relayed %u, rooms %d",
                    g_member_count, g_data_relayed, g_room_count);
        }
    }

    logf_ts("efserver stopping");
    close(g_sock);
    return 0;
}
