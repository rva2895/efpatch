// serverrelay.cpp - server-relay networking layer, stage 1 (relay).
//
// Seams (docs/server-relay-design.md §4):
//   H1  CommOut GTD-branch send: the 'mov eax, DPInterface' immediate at
//       0x00439873 is repointed to sr_send_hook and the 3-byte call at
//       0x00439884 becomes 'call eax'. sr_send_hook is __stdcall with DP
//       Send's exact signature - divert '>'/'D'/'M' to the server, or call
//       the real DP Send through the DPInterface vtable. The vanilla
//       'mov esi, eax' compensation at 0x00439887 stays intact.
//   H2  hooktramp 0x00433C00 (GetDPLAYMessages, __thiscall): __fastcall
//       wrapper - field bracket + drain shim receive queue, then call the
//       scratch (replays stolen prologue into the original body).
//   H3  hooktramp 0x00447920 (SetActualLatency, __thiscall): __fastcall
//       wrapper - substitute the Msec argument with the server-measured RTT.
//   H4  setHookCall 0x004398AA (the StoreForResend call site): RESENDER trace.
//   H5  hooktramp 0x0043D160 (UpdatePlayer, post): roster change event ->
//       lobby connect / re-home decisions.
//   H6  hooktramp 0x0043B9D0 (InitializePlayers, post): roster reset event
//       (comm init + session close) -> arms the leave debounce.
//   H7  hooktramp 0x004369E0 (DropDeadPlayer, post): roster removal event.
//   H8  hooktramp 0x0043C5C0 (PackPlayersDown, post): match-start roster
//       compaction - absorbed while the countdown lock is armed.
//   H10 hooktramp 0x0051B080 (TribeMPSetupScreen::showCountdown, post):
//       the countdown display - ticks at 10/5/1, 666 = the launch cancelled;
//   R1  hooktramp 0x004340D0 (PreprocessMessages, 10-byte steal): every
//       engine-native frame delivery - hold=0 fresh (DP mesh) vs hold=1
//       hold-ring replay; shim injects are flagged out ('inject' lines name
//       them). The per-frame delivery-path discriminator.
//   R2  setHookCall 0x00435342 (the live 'call TXResendReply' in Preprocess-
//       Messages' RX-'X' branch): a peer's repair pull arrived. The wrapper
//       mirrors network14's store-ring lookup (0x1FFF slots x 16 B, Serial
//       at +4) to name hit vs miss. Since S3 the store holds AUX frames
//       only: a HIT is a real aux repair (always logged); a MISS is the
//       expected steady state for sim serials - the store never holds them
//       and nothing is sent (verbose only).
//   (The vanilla TXAcknowledgeMessage / TXResendRequest / SendStoredMessages
//   / PurgeAcknowledgedStoredMessages entries are disabled or pre-hooked by
//   network.cpp's setNetworkHooks - see the R-seam block in the body.)
//
// All binary patching goes through common.cpp APIs (writeDword/writeData/
// setHook/hooktramp_install). Dormant until the engine enters a DirectPlay
// session (H5/H6/H7 events); every failure path falls back to the
// unmodified DP route per-message.

#include "stdafx.h"
#include "serverrelay.h"
#include "hooktramp.h"
#include "..\server\protocol.h"

#include <crtdbg.h>
#include <deque>
#include <process.h>
#include <stddef.h>
#include <ws2tcpip.h>
#include <mstcpip.h>

// ---------------------------------------------------------------------------
// Handler layout pins (verified in .lst / network.cpp asm - docs Appendix A).
// If idb_types.h drifts from the shipped executable the build fails here
// instead of silently corrupting comm state at runtime.
// ---------------------------------------------------------------------------
static_assert(offsetof(TCommunications_Handler, MaxGamePlayers)                     == 0x12DC, "handler layout drift: MaxGamePlayers");
static_assert(offsetof(TCommunications_Handler, PlayerOptions)                      == 0x1E34, "handler layout drift: PlayerOptions");
static_assert(offsetof(TCommunications_Handler, PlayerOptions.ProgramState)         == 0x1E3C, "PlayerOptions layout drift: ProgramState");
static_assert(offsetof(TCommunications_Handler, PlayerOptions.dcoID)                == 0x1E48, "PlayerOptions layout drift: dcoID");
static_assert(offsetof(TCommunications_Handler, PlayerOptions.CommandTurnIncrement) == 0x1E74, "PlayerOptions layout drift: CommandTurnIncrement");
static_assert(sizeof(TCommunications_Handler) == 0x47D0, "handler total size drift (game allocates 0x47D0)");

// handler offsets without named struct members
static const DWORD SRH_RXPackets       = 0x10FC;   // TODO(pin): verify before use

// CommOut patch sites (verified in .lst)
static const DWORD SR_COMMOUT_EAX_IMM  = 0x00439873;  // imm32 of 'mov eax, DPInterface'
static const DWORD SR_COMMOUT_CALL     = 0x00439884;  // 'call dword ptr [esi+68h]' (3 bytes)
static const DWORD SR_COMMOUT_POSTCALL = 0x00439889;  // loc_439889: test esi,esi ...
static const DWORD SR_COMMOUT_MKILLCOMM = 0x4710;     // handler offset of mKillComm

// Session-lifecycle fields. All are transitively pinned: they sit between
// verified anchors (Me 0x10E0, Multiplayer 0x10E4, MaxGamePlayers 0x12DC,
// GTDSerialNo 0x1DA0, PlayerOptions 0x1E34, sizeof 0x47D0), so any layout
// drift would fail the existing static_asserts first.
// NOTE: SessionGUID stays GUID_NULL through a normal hosted/joined lobby
// (observed 05:29 session) - it is pinned here for layout documentation but
// is NOT the presence signal or the room key. The lobby lifecycle is
// event-driven via the H5/H6/H7 hooks on the player table, and the room key
// is the first roster DPID (session-global, unique per session).
static_assert(offsetof(TCommunications_Handler, SessionGUID)          == 0x1300, "handler layout drift: SessionGUID");
static_assert(offsetof(TCommunications_Handler, ShuttingDown)         == 0x12AC, "handler layout drift: ShuttingDown");
static_assert(offsetof(TCommunications_Handler, CommunicationsStatus) == 0x12D8, "handler layout drift: CommunicationsStatus");
static_assert(offsetof(TCommunications_Handler, Pregame)              == 0x1D9C, "handler layout drift: Pregame");
static_assert(offsetof(TCommunications_Handler, current_turn)         == 0x10C8, "handler layout drift: current_turn");
static_assert(offsetof(TCommunications_Handler, PlayerOptions.dcoID)  == 0x1E48, "handler layout drift: dcoID");
// RESEND machinery fields (verified in .lst: PurgeAcknowledgedStoredMessages
// reads the Resend pointer at [edi+1DDCh] and increments WaitingForAck at
// [edi+1DD8h] - 0x00438D9B/0x00438DAE; SendStoredMessages increments
// ResentToOther at [esi+1330h] on the successful DP-direct re-send path -
// 0x004390A6). NOTE: in the current build network.cpp's setNetworkHooks
// replaces Purge/SendStoredMessages/TXResendReply with ring-buffer
// reimplementations and disables TXAcknowledgeMessage/Purge outright, so
// WaitingForAck stays 0 and ResentToOther never moves at runtime; Resend*
// (0x1DDC) IS live - it is the 0x1FFF-slot ring base the reimplementations
// index by serial&0x1FFF.
static_assert(offsetof(TCommunications_Handler, WaitingForAck)        == 0x1DD8, "handler layout drift: WaitingForAck");
static_assert(offsetof(TCommunications_Handler, Resend)               == 0x1DDC, "handler layout drift: Resend");
static_assert(offsetof(TCommunications_Handler, ResentToOther)        == 0x1330, "handler layout drift: ResentToOther");
// The live build repurposes this vanilla field as the per-origin
// next-expected serial: network.cpp's network4/13 read it at [handler+0x1DE4
// + 4*slot], PreprocessMessages' ==-branch advances it at 0x00435425 (mov
// [ebp+esi*4+1DE4h], ecx). The R1 hook + inject path compare it around the
// processing call to classify each frame executed / parked / duplicate.
static_assert(offsetof(TCommunications_Handler, PlayerHighSerialNumber) == 0x1DE4, "handler layout drift: PlayerHighSerialNumber (live: next-expected per origin)");

#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET 0x9800000F   // _WSAIOW(IOC_VENDOR,12) = IOC_IN|0x18000000|12
#endif

// Per-frame runtime tracing. Enable by adding EFPATCH_SERVERRELAY_VERBOSE to
// the project preprocessor definitions (all configs as needed). At lockstep
// rates this emits roughly 10-40 log lines per second per client while
// in-game - debugging aid only, keep off in shipped builds.
#ifdef EFPATCH_SERVERRELAY_VERBOSE
#define SRVLOG(...) log("serverrelay: " __VA_ARGS__)
#else
#define SRVLOG(...)
#endif

// Message-type formatting shared by every trace: engine message types are
// ASCII ('D', '>', 'M', ...), so all traces write t=X(0xNN) - char first,
// hex companion always present. The hex disambiguates a non-printable's '?'
// from the protocol's real 0x3F '?' type.
static char sr_tchar(uint8_t t)
{
    return (t >= 0x20 && t < 0x7F) ? (char)t : '?';
}

// The GTD type set: every message that carries a per-origin serial (the
// 12-byte GTD header) and therefore collides with the relay lane's
// serial space when sent DP-direct. Stream mode diverts ALL of them -
// chat ('C'), votes ('Q', '8'), kicks ('K'), session/phase transitions
// ('+', 'U', 'P', 'W'), save notifications ('}'), the compat no-op
// ('N') - so the per-origin serial space stays single-lane (the server's
// hole-free restamp) and the receiver's serial gate cannot classify a
// DP-direct frame as a duplicate or park it behind an unfilled gap (the
// in-game chat loss over the internet). Serial-free FastSends ('A', 'X',
// '?', '1'-'4') and the pre-gate lobby types stay on the DP mesh.
static bool sr_is_gtd(uint8_t t)
{
    switch (t) {
    case '>': case 'D': case 'M': case 'S': case 'C': case 'Q': case '8':
    case 'K': case '+': case 'U': case 'P': case 'W': case '}': case 'N':
        return true;
    }
    return false;
}

// Frame-identity CRC for the OOS diff (server/oos_diff.py): FNV-1a 32 over
// the GTD wire frame EXCLUDING the serial field [8..11] AND the seq byte
// [1] - the only bytes that legitimately differ between copies (the shim's
// self-origin serial rewrite, the server's per-origin restamp, each
// origin's own seq counter). With both excluded, two frames of the same
// type at the same turn compare on type+turn+content alone - the lockstep
// validator's exact comparison domain - so cross-origin 'M' checksums at
// the same turn are comparable and same-frame copies match byte-for-byte
// across clients.
static uint32_t sr_frame_crc(const uint8_t* p, uint32_t len)
{
    uint32_t h = 2166136261u;
    uint32_t skip_lo = 8, skip_hi = 12;          // the GTD serial field
    if (len < 12) { skip_lo = len; skip_hi = len; }  // non-GTD: whole frame
    for (uint32_t i = 0; i < len; ++i) {
        if (i == 1 || (i >= skip_lo && i < skip_hi)) continue;
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

// GTD header ExecuteOnTurn ([4..7]) - the turn the frame executes at (for
// 'S' the header mirrors the content ExecTurn; both logged where decoded).
static uint32_t sr_frame_turn(const uint8_t* p, uint32_t len)
{
    uint32_t t = 0;
    if (len >= 8) memcpy(&t, p + 4, 4);
    return t;
}

// engine-wedge threshold (receive pump bails on any queued message >= 0xFA0)
static const DWORD SR_HARD_MAX = 0x0FA0;

#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET 0x9800000F   // _WSAIOW(IOC_VENDOR,12) = IOC_IN|0x18000000|12
#endif

// DPInterface global (verified: .lst data def; network.cpp sub_5D3540 reads it)
// and the SELF DPID global (verified: .data:006A4484 dcoID dd ? - written by
// AddSelfPlayer's DP CreatePlayer and passed as the source DPID in DoCycle's
// DP calls; GetDPLAYMessages/PreprocessMessages read it). NOT 0x6A4484-as-
// array - dcoID[10] at PlayerOptions+0x14 is the per-player table; 0x6A4484
// is the client's own session id. Dereferencing 0x6A376C-as-array caused a
// random-EIP crash in early testing.
#define SR_DPINTERFACE (*(void**)0x006A376C)
#define SR_SELF_DPID   (*(uint32_t*)0x006A4484)

typedef HRESULT (__stdcall* dp_send_t)(void* dp, DPID from, DPID to, DWORD flags,
                                       void* buf, DWORD len);

// ---------------------------------------------------------------------------
// Global state
// ---------------------------------------------------------------------------
volatile LONG g_sr_state = 0;             // 0 = disconnected (no DP session),
                                          // 1 = connecting (HELLO loop),
                                          // 2 = active
volatile LONG g_sr_rtt = 0;               // last server-reported RTT (ms); 0 = unknown
volatile LONG g_sr_slot = 0;              // server-assigned slot (1..8)
volatile LONG g_sr_grant = 2;             // stage-2 lever; constant per game
volatile LONG g_sr_inject_ok = 0;         // H2 installed
volatile LONG g_sr_quit = 0;

// ---------------------------------------------------------------------------
// S4+S5 stream mode (docs §9): server-authoritative turns. Vanilla mode is
// preserved for A/B - the entire layer is flag-gated at runtime.
//   g_sr_streamEnv   the EFPATCH_STREAM_TURNS intent (env var, set at init)
//   g_sr_streamCap   the server build supports stream mode (WELCOME flags
//                    bit0) - mixed-version skew guard: without it the shim
//                    never arms, whatever the env says
//   g_sr_serverTurns stream mode ACTIVE: every engine hook gates on this.
//                    It arms on the FIRST in-game divert - the TURNBASE
//                    datagram enters the out-queue atomically BEFORE that
//                    divert's datagram (both under the out-queue lock), so
//                    the server collects everything after the base and no
//                    '>' can fall between the arming and the suppress - and
//                    it drops on any session departure (vanilla behavior
//                    resumes on DP fallback).
// ---------------------------------------------------------------------------
static volatile LONG g_sr_streamEnv = 0;
volatile LONG g_sr_streamCap = 0;
volatile LONG g_sr_serverTurns = 0;

// H-D diagnostic counters (docs §9 in-engine bring-up): the naked grant
// interpreter increments these directly - stream/vanilla branch entries,
// executed fills, and the A value of the last fill. Read back by the 1 Hz
// world trace so a dead patch link (never fires), a wrong branch (flag
// reads 0 at the case) or a wrong fill (A garbage / acks unmoved) is
// distinguishable in ONE session.
volatile LONG g_sr_gdStream = 0;
volatile LONG g_sr_gdVanilla = 0;
volatile LONG g_sr_gdFills = 0;
volatile LONG g_sr_gdLastA = 0;
volatile LONG g_sr_gdSlot = 0;          // the slot index of the last fill
volatile LONG g_sr_gdHum = 0;           // the Humanity byte that matched it
volatile LONG g_sr_gdReadback = 0;      // the slot's value right after the write
volatile DWORD g_sr_gdEsi = 0;          // the handler pointer the hook used

// S4+S5 catch-up (docs §9): the grant frontier (the latest RELEASEd turn,
// written by the socket thread) vs the engine's current_turn (the game
// thread) - while the frontier is more than one turn ahead, the engine's
// frame metering is bypassed (onBufferTimeToUse) so a grant backlog (a
// recovery burst, the match-start schedule adoption) drains at the loop
// rate and the client re-joins the field's wall clock quickly.
volatile LONG g_sr_catchUp = 0;
static volatile uint32_t g_sr_grantFrontier = 0;

// S4+S5 Form C, FINAL: the playout lead in turns, recomputed per release
// from the release's {BF, G}: lead = ceil(SR_LEAD_MS / (BF*G)). The
// catch-up threshold and the G ladder's raise threshold shift by it.
#define SR_LEAD_MS 300u
static volatile uint32_t g_sr_leadTurns = 8;
// the comm-cycle work per frame: the pump-bracket duration EWMA (the game
// thread's sr_pump_pre -> sr_pump_post) - the pacing-free per-frame machine
// cost (the pacing wait happens outside the bracket), the G ladder's refine
// input (the utilization), relayed to the server in the announce hint
// (Content[9]).
static volatile uint32_t g_sr_cycleMs = 25;
static DWORD g_sr_cycleT0 = 0;

// S4+S5 Form C, FINAL: the schedule rides the RELEASE itself - the shim
// applies it directly, retiring the native 'S' path (emission arm, request
// mailbox, server 'S' collection) entirely. The applied schedule becomes a
// PURE FUNCTION of the server's release stream: no client-local accept/drop
// race (the engine's 1-slot SetFutureSpeedChange mailbox dropped a change
// when a trailing client's slot was still occupied - the host applied what
// the joiner dropped, the schedule histories diverged, WTime mismatched,
// OOS), no dual-exec split (the native 'S' re-anchored ExecTurn to the
// COLLECTION window - up to the frontier lead away from the controller's
// window - while the server's reachability gate measured the controller's
// exec; the gate's premise broke and the cadence led the field again).
// Mechanics: the pump enqueues {BF, G, exec = grant_turn} per release;
// sr_pump_pre (the game thread) drains it IN ORDER, writing the speed
// object's FutureBufferFrames / FutureBufferGranularity /
// NextLatencyChangeTurn - the engine's own verified turn-indexed applier
// (ReloadBufferFrames: current_turn >= ExecTurn applies at the reload)
// does the application. Past-due is structurally impossible: the client's
// turn cannot exceed grant A before consuming grant A's release, which
// carries the schedule for A+1. The server's reachability gate (announce
// change N+1 only when min_announced >= exec_N) guarantees the slot is
// empty before the next write - no overwrite of an unapplied pending.
static volatile LONG g_sr_schedQLock = 0;   // 0 free / 1 held - the pump is
                                            // the only producer, the game
                                            // thread the only consumer
struct SrSchedWrite { uint32_t bf, gran, exec; };
static std::deque<SrSchedWrite> g_sr_schedQ;
static uint32_t g_sr_schedLastBF = 0;   // the last schedule written (release-
static uint32_t g_sr_schedLastG = 0;    // order state; restating releases skip)

static RGE_Communications_Speed* g_sr_speedObj = nullptr; // H3: the pacing object
                                                          // (cached at SetActualLatency;
                                                          // the turn budget lives here)

void* g_sr_tramp_getdplay = nullptr;
void* g_sr_tramp_sal = nullptr;
void* g_sr_tramp_up = nullptr;            // UpdatePlayer (lobby roster event)
void* g_sr_tramp_ip = nullptr;            // InitializePlayers (roster reset)
void* g_sr_tramp_ddp = nullptr;           // DropDeadPlayer (roster removal)

void* g_sr_tramp_sc = nullptr;            // showCountdown (countdown lifecycle)

// R-seam trampolines: the RESEND recovery machinery (docs §2.6). The vanilla
// TXAck/TXReq/TXStore/Purge entries are disabled or pre-hooked by network.cpp
// (see the R-seam block) - only these two live seams exist.
static void* g_sr_tramp_rx = nullptr;      // PreprocessMessages entry (R1)

static SOCKET g_sr_sock = INVALID_SOCKET;
static HANDLE g_sr_thread = NULL;
static HANDLE g_sr_wake = NULL;
static sockaddr_in g_sr_srv = {};
static bool g_sr_wsa = false;
static uint32_t g_sr_token = 0;           // socket thread only
static uint64_t g_sr_lastSrvMs = 0;       // socket thread: last valid datagram
static bool g_sr_fieldWrapped = false;    // game thread only
static DWORD g_sr_lastOverLog = 0;
static DWORD g_sr_lastErrLog = 0;
static DWORD g_sr_lastOverChat = 0;
static DWORD g_sr_lastDropLog = 0;
// R1 discriminator: true while sr_pump_pre drains the shim inject queue on
// the game thread (the sr_rx_hook then stays silent - the inject lines
// already name those frames). Game thread only.
static bool s_sr_inInject = false;

// Delivery-path counters (client view, docs §8.1): how many frames the
// client ACTED on per transport. The engine executes the first copy of a
// serial (the ==-branch advances the per-origin next-expected counter,
// PlayerHighSerialNumber[slot]) and discards later copies, so the hooks
// compare that counter around the processing call and classify:
//   relay_exec  - executed from the shim-injected (relay) copy
//   dp_exec     - executed from an engine-native (DP) copy - the RESEND
//                 repair channel's deliverances show up here
//   replayed    - executed from the hold ring (network4 replay; the original
//                 arrival was parked behind a gap, transport either)
//   *_hold      - arrived ahead of a gap, parked (relay or dp side)
//   *_dup       - arrived behind an already-advanced counter, discarded
//   aux         - non-lockstep types (options sync, control) via DP
//   other       - lockstep type with an unresolvable origin slot (rare)
// Game thread only; accumulate since the last roster reset (H6). Every 30 s
// while lockstep frames still arrive: a detailed line -> log, a short
// one-liner -> chat (chat text budget ~30 chars).
static uint32_t g_cnt_relay_exec, g_cnt_relay_hold, g_cnt_relay_dup;
static uint32_t g_cnt_dp_exec, g_cnt_dp_hold, g_cnt_dp_dup;
static uint32_t g_cnt_replay, g_cnt_aux, g_cnt_other;
static uint32_t g_cnt_relay_in, g_cnt_dp_in;          // raw arrivals
static DWORD g_cnt_any = 0;                           // last lockstep-arrival tick
static DWORD g_cnt_rpt = 0;                           // last report tick
static uint32_t s_prev_rel, s_prev_dp, s_prev_rp;     // report-delta snapshot

static void sr_counters_reset()
{
    g_cnt_relay_exec = g_cnt_relay_hold = g_cnt_relay_dup = 0;
    g_cnt_dp_exec = g_cnt_dp_hold = g_cnt_dp_dup = 0;
    g_cnt_replay = g_cnt_aux = g_cnt_other = 0;
    g_cnt_relay_in = g_cnt_dp_in = 0;
    s_prev_rel = s_prev_dp = s_prev_rp = 0;
    g_cnt_any = g_cnt_rpt = 0;
}
static volatile LONG g_sr_chatPending = 0; // chat bits set by socket thread, drained on game thread
static bool g_sr_wasActive = false;        // socket thread: session was active before loss

// Lobby lifecycle (event-driven via the H5/H6/H7/H8 hooks - see below). The
// hooks run on the game thread (DP message processing); the absent-debounce
// timer is fired by the socket pump's upkeep tick. g_sr_roomKey is written
// by the game thread BEFORE raising g_sr_state to 1 (x86 TSO + the
// Interlocked state store order it for the pump thread, which reads it only
// while state == 1).
static uint8_t g_sr_roomKey[16] = { 0 };
static volatile DWORD g_sr_absentSince = 0;   // 0 = present, else first-absent tick (ms)
// live membership facts, refreshed by the roster events (game thread only)
static uint32_t g_sr_selfDPID;                // dcoID[Me]
static uint16_t g_sr_expectedHumans;          // nonzero-dcoID count (room seat target)
static volatile LONG g_sr_isHost;             // MeHost at last roster event
static volatile LONG g_sr_inGame;             // ProgramState == 5 (published by sr_pump_post)
static volatile LONG g_sr_locked;             // countdown active (showCountdown hook)
static volatile LONG g_sr_seenCompaction;     // PackPlayersDown fired for this countdown
static volatile LONG g_sr_relocating;         // suppress chat on relocation reconnect
// server slot table: {memberId -> DPID}, pushed by the server (SLOTTABLE).
// Injects resolve origin member id -> origin DPID -> PreprocessMessages;
// engine-side slot numbering is never depended upon.
#define SR_MAX_PEERS         8   // fleet relay peers the shim will probe/report
static CRITICAL_SECTION g_sr_tblLock;
static struct { uint8_t id; uint32_t dpid; } g_sr_tbl[SR_MAX_SLOTS];
static volatile LONG g_sr_tblCount;
static volatile LONG g_sr_tblValid;           // a SLOTTABLE has been received
static volatile LONG g_sr_relocEpoch;         // last relocation epoch seen
// fleet peers (learned via FLEET; probed + reported while in the lobby) - all
// socket-thread state
static struct { uint32_t ip; uint16_t port; uint32_t rtt; uint64_t probed; } g_sr_fleet[SR_MAX_PEERS];
static int g_sr_fleetN;
static int g_sr_probeIdx;
static int g_sr_probePending;             // a PING is outstanding
static uint64_t g_sr_probeSent;
static uint64_t g_sr_lastReport;

// chat pending bits (drained by sr_pump_pre on the game thread)
#define SR_CHAT_JOINED       1
#define SR_CHAT_LOST         2
#define SR_CHAT_RECONNECTED  4
#define SR_CHAT_OVERSIZE     8

static void __cdecl sr_chat_or(volatile LONG* target, LONG bits)
{
    LONG oldv, newv;
    do { oldv = *target; newv = oldv | bits; }
    while (InterlockedCompareExchange(target, newv, oldv) != oldv);
}

static CRITICAL_SECTION g_sr_outLock;
static CRITICAL_SECTION g_sr_inLock;
static std::deque<std::string> g_sr_outQ; // game -> socket (full datagrams)
static std::deque<std::string> g_sr_inQ;  // socket -> game (origin-slot byte + wire message)

// ---------------------------------------------------------------------------
// S1 reliable uplink (docs §9 S1): every diverted uplink datagram is stamped
// with a hole-free per-session seq (SR header v2, shared with S2's downlink)
// and retained in a send ring until the server's cumulative ACK - piggybacked
// on HEARTBEAT as "received-through seq" - covers it. The server detects
// uplink gaps (it tracks contiguity in SHIM-SEQ space, never GTD-serial
// space: aux frames interleave the shared GTD serials and never reach the
// server, §2.2/§2.9) and NACKs back (SR_T_NACK); the pump re-transmits the
// requested range from this ring. Ring slots are indexed seq & (size-1) -
// the same ring shape the engine's own RESEND store uses (§2.6); 128 entries
// cover ~40 s of lockstep DATA at 3 tps, far beyond the 5 s loss detector.
// The pump also re-sends the unacked set on a stall timer (SR_TX_STALL_MS):
// the server NACK only sees gaps with later traffic behind them, so a tail
// loss (nothing sent after) needs the sender timer. Entries the server never
// recovers (window overflow, ring wrap after a long blackout) fall back to
// the DP peer-pull until S3 retires it.
// ---------------------------------------------------------------------------
#define SR_RING_SIZE 512               // power of two (seq & mask indexing); the
                                       // stream-mode uplink is denser (announces +
                                       // commands + checksums) and a wrap would
                                       // strand a hole permanently (the efserver
                                       // dl ring enlarged for the same reason)
#define SR_TX_STALL_MS 400              // unacked this long => sender re-sends (S3 finding:
                                        // 2 s turned every tail hole into a field stall;
                                        // healthy acks arrive <= ~300 ms at the 250 ms
                                        // heartbeat cadence, so 400 never false-fires)
#define SR_TX_RESEND_MS 200             // min spacing between stall re-send passes
static CRITICAL_SECTION g_sr_ringLock;
static struct { uint32_t seq; std::string dg; DWORD when; } g_sr_ring[SR_RING_SIZE];
static uint32_t g_sr_seq = 0;           // last stamped uplink seq (ringLock)
// S3.2: the EFFECTIVE uplink RTT window (docs §9) - the WORST divert ->
// server-acked span over a sliding SR_UL_WIN_S-second window, quantization-
// corrected (the heartbeat ack cadence adds 0..250 ms of pure reporting lag
// to every sample; half of it is subtracted per sample). This is the 1->3
// span (first send -> delivered/acked) the server's probe RTT can never
// see - the grant window sizes from it, reported on the keepalive. Only the
// sender knows the first-send time, hence measured here.
#define SR_UL_WIN_S 8                   // window seconds (mirrors efserver)
#define SR_HB_QUANT_MS 250              // heartbeat cadence: the ack rides it - subtract
                                        // the FULL interval per sample (a MAX statistic
                                        // sits at the quantization ceiling; see
                                        // efserver SR_KA_QUANT_MS)
static uint32_t g_sr_ulCur = 0;         // worst sample since the last rotation
static uint32_t g_sr_ulBuck[SR_UL_WIN_S];  // per-second worst samples
static uint32_t g_sr_ulWin = 0;         // window max (reported)
static uint64_t g_sr_ulRot = 0;         // ms of the last window rotation
static uint32_t g_sr_ulAcked = 0;       // last server-acked uplink seq (sampling edge)
static DWORD g_sr_lastNackLog = 0;      // socket thread only (throttled log)
static DWORD g_sr_lastStallLog = 0;     // socket thread only (throttled log)
static DWORD g_sr_lastTxStall = 0;      // socket thread only (stall pass spacing)

// S2 downlink reliability (docs §9 S2) - socket thread only: the server
// stamps each fan-out datagram with a hole-free per-destination seq; the
// pump tracks contiguity, NACKs holes (C->S SR_T_NACK, rate-limited),
// suppresses duplicate re-stream copies before the inject, and abandons a
// hole after 2 s (the DP peer-pull still covers it until S3). Injection is
// NEVER gated on this state - out-of-order frames inject immediately and
// the engine's hold ring replays them in order (§2.6); the tracking exists
// only to drive the NACK requests.
static uint32_t g_sr_dlNext = 1;        // next expected downlink DATA seq
static uint32_t g_sr_dlHigh = 0;        // highest downlink seq seen
static uint64_t g_sr_dlOoo = 0;         // received-beyond-contiguous bitmap
static DWORD g_sr_dlLastNack = 0;       // ms of the last downlink NACK sent
static DWORD g_sr_dlLastNackLog = 0;    // socket thread only (throttled log)
static uint32_t g_sr_trRack = 0;        // v3: highest reverse rack decoded from
                                        // the server's downlink trailers (the
                                        // server's view of OUR uplink)
static uint32_t g_sr_trHmask = 0;       // v3: last decoded hmask (acted-on marker)
static DWORD g_sr_trLastLog = 0;        // v3: throttled trailer re-send log

// ---------------------------------------------------------------------------
// S4+S5 stream-mode receive state (socket thread only, docs §9). The server
// releases each turn's collected '>' set, then the RELEASE {grant_turn, BF,
// G} on the SAME ordered per-member stream. The shim injects the release
// only once DL-contiguous (every datagram of the released set has arrived -
// turn-entry set completeness, §9 invariant 3): a release landing ahead of
// a downlink hole is HELD and flushed in seq order once the hole fills (the
// S2 re-stream lane feeds it). Each processed release is translated into
// the engine's grant 'D' (A = grant_turn) plus an 'S'{BF, G, ExecTurn =
// grant_turn + 1} whenever the schedule changed - the vanilla turn-indexed
// applier applies the new schedule at the same turn everywhere.
// ---------------------------------------------------------------------------
struct SrRelease { uint32_t seq; uint32_t turn; uint32_t bf; uint32_t gran; };
static std::deque<SrRelease> g_sr_relHold;   // releases awaiting dl-contiguity
static uint32_t g_sr_relHi = 0;              // highest RELEASE seq processed (dedup)
static uint32_t g_sr_appliedBF = 0;          // last 'S' schedule synthesized
static uint32_t g_sr_appliedG = 0;
#define SR_PHASE_RELEASE 50

// Socket-pump liveness (docs/server-relay-design.md §2.5). The 03:19 and
// 02:48 sessions both lost the relay mid-match with the out-queue climbing
// monotonically and the socket pump never looping again - the pump stopped
// between two iterations and its in-thread loss detector died with it. The
// pump is now non-blocking everywhere (FIONBIO), a watchdog thread samples
// its phase, and the game thread falls back to DP on its own when the pump
// stops draining.
//
// Phase values are step-granular: the watchdog names the LAST step the pump
// entered, and the pump SRVLOGs every datagram's enter/done trace, so a
// wedge shows up as a trace line without its "done" partner.
#define SR_PHASE_FLUSH    10
#define SR_PHASE_UPKEEP   20
#define SR_PHASE_RECV     30
#define SR_PHASE_PROCESS  40
#define SR_PHASE_WELCOME  41
#define SR_PHASE_HEARTBEAT 42
#define SR_PHASE_PROBE    43
#define SR_PHASE_DATA     44
#define SR_PHASE_DROPPED  45
#define SR_PHASE_SLOTTABLE 46
#define SR_PHASE_FLEET    47
#define SR_PHASE_RELOCATE 48
#define SR_PHASE_NACK     49
static volatile LONG g_sr_phase = 0;       // socket thread sets, watchdog reads
static volatile LONG g_sr_iterStamp = 0;   // socket thread: timeGetTime at pump top
static volatile LONG g_sr_flushSerial = 0; // socket thread: +1 per pump iteration
static HANDLE g_sr_watchdog = NULL;
static DWORD g_sr_sendFails = 0;           // socket thread only
static DWORD g_sr_lastSendFailLog = 0;     // socket thread only
static DWORD g_sr_lastWatchdogLog = 0;     // watchdog thread only
// game thread only (sr_try_divert): out-queue stall tracking
static DWORD g_sr_qHighSince = 0;
static LONG g_sr_qHighSerial = -1;

// ---------------------------------------------------------------------------
// Game-thread helpers (called from the __fastcall/__stdcall hooks)
// ---------------------------------------------------------------------------
static bool session_active()
{
    return InterlockedCompareExchange(&g_sr_state, 0, 0) == 2;
}

// Room-completeness gate: divert only when every lobby human is seated in the
// relay room (server's SLOTTABLE member count == our live roster humans).
// Anti-split-brain guard for relocations and racing joins; with a server that
// never sent a SLOTTABLE (legacy) the gate is pass-through.
static bool sr_room_complete(void)
{
    if (!InterlockedCompareExchange(&g_sr_tblValid, 0, 0)) return true;
    return (uint16_t)InterlockedCompareExchange(&g_sr_tblCount, 0, 0) == g_sr_expectedHumans;
}

static bool sr_try_divert(const void* buf, uint32_t len)
{
    if (!session_active()) return false;
    if (!g_sr_inject_ok) return false;                                    // never divert without inject
    if (len < 1 || len > SR_MAX_PAYLOAD) return false;
    TCommunications_Handler* h = *comm;
    if (!h) return false;
    if (h->PlayerOptions.ProgramState != 5) return false;                 // in-game only

    uint32_t token = (uint32_t)InterlockedCompareExchange(&g_sr_token, 0, 0);
    if (!token) return false;
    uint8_t slot = (uint8_t)InterlockedCompareExchange(&g_sr_slot, 0, 0);
    if (!slot) return false;

    // S1: stamp the hole-free uplink seq and retain the datagram in the send
    // ring until the server's cumulative ACK covers it (NACK re-sends read
    // the ring from the pump thread - hence the same lock).
    // v3: the datagram carries the reverse-state trailer - OUR DOWNLINK view
    // (rack = contiguous received-through, hmask = received-above-frontier
    // bits) - so efserver re-streams confirmed downlink holes at frame
    // cadence. Ring replays embed send-time trailers; efserver takes
    // max(rack). The dl state is pump-thread-owned; this game-thread read is
    // a benign race (aligned u32/u64, worst case a slightly stale trailer).
    std::string dg;
    uint32_t seq;
    // S4+S5: the announce capability hint relay. The native 'D' announce is a
    // 12-byte header with ZERO content, so the vanilla hint transport (the
    // receive side reads Content[8]/[9] into PlayerHighLatencyMsec /
    // PlayerAvgFramesMsec) reads out-of-bounds buffer bytes - the per-player
    // capability arrays are garbage beyond the own slot (verified in the
    // decompile: the emit stores the hints LOCALLY via SetPlayerTurnSpeed(Me,
    // GetAvgFrameRate(), GetHighLatencyCenti() + the worst-turn centi) and
    // ships a 12-byte frame; the receive-side SetPlayerTurnSpeed(fromPlayer,
    // Content[9], Content[8]) maps them back onto those arrays). Relay the OWN
    // measurement in the vanilla hint slots: Content[8] = HighLatencyMsec/10
    // (centi, the emit's own formula), Content[9] = AvgFramesMsec - the G
    // controller's native input (AnalyzeGameSpeed: G = ceil10(max
    // PlayerAvgFramesMsec)). The arrays update every turn entry on this same
    // game thread (Speed+0x1E4 / Speed+0x1BC + 4*Me, .lst 4479F7/44790C).
    uint8_t stage[26];
    const void* send_buf = buf;
    uint32_t send_len = len;
    if (len >= 8 && len <= 16 && ((const uint8_t*)buf)[0] == 'D') {
        RGE_Communications_Speed* sp = g_sr_speedObj;
        uint8_t lat = 0, avg = 0;
        if (sp && h->Me >= 1 && h->Me <= 9) {
            uint32_t hi = *(const uint32_t*)((const uint8_t*)sp + 0x1E4 + 4 * h->Me);
            lat = (uint8_t)((hi + 5) / 10);            // centi: the emit's own shape
        }
        // Content[9] = the comm-cycle work per frame: the pump-bracket
        // duration EWMA (g_sr_cycleMs). PACING-FREE - the pacing wait
        // happens outside the bracket - unlike GetAvgFrameRate's
        // granted-frame interval, which INCLUDES it: over any non-trivial
        // path the want = 1.15 * cadence(G) was a >1-gain loop that pinned
        // G at the clamp. The G ladder's refine reads this as the
        // utilization; the raises are drift-driven and never read it.
        avg = (uint8_t)(g_sr_cycleMs > 255u ? 255u : g_sr_cycleMs);
        memset(stage, 0, sizeof stage);
        memcpy(stage, buf, len);
        stage[len + 8] = lat;                          // Content[8]
        stage[len + 9] = avg;                          // Content[9]
        send_buf = stage;
        send_len = len + 10;
    }
    EnterCriticalSection(&g_sr_ringLock);
    seq = ++g_sr_seq;
    dg.resize((size_t)SR_HEADER_LEN + send_len + SR_TRAILER_LEN);
    uint32_t tlen = sr_build((uint8_t*)&dg[0], (uint32_t)dg.size(), token,
                             SR_T_DATA, slot, seq, (const uint8_t*)send_buf, (uint16_t)send_len);
    sr_trailer_write((uint8_t*)&dg[tlen], (uint32_t)dg.size() - tlen,
                     g_sr_dlNext - 1, (uint32_t)g_sr_dlOoo);
    {
        auto& e = g_sr_ring[seq & (SR_RING_SIZE - 1)];
        e.seq = seq;
        e.dg = dg;
        e.when = timeGetTime();
    }
    LeaveCriticalSection(&g_sr_ringLock);

    EnterCriticalSection(&g_sr_outLock);
    // S4+S5: arm stream mode on the FIRST in-game divert. The TURNBASE
    // enters the out-queue BEFORE this divert's datagram and the hook flag
    // flips under the same lock - the server activates on the base and
    // collects everything after it; no '>' can fall between the arming and
    // the suppression. (A '>' diverted before this point was already
    // queued - the server relays it vanilla-style, origin excluded, and
    // its local add was NOT suppressed: both sides agree it executed once.)
    if (!InterlockedCompareExchange(&g_sr_serverTurns, 0, 0) &&
        InterlockedCompareExchange(&g_sr_streamCap, 0, 0) &&
        InterlockedCompareExchange(&g_sr_streamEnv, 0, 0) && h) {
        uint8_t pl[16];
        uint32_t tb_turn = h->current_turn;
        uint32_t tb_inc = h->PlayerOptions.CommandTurnIncrement;
        uint32_t tb_bf = 10, tb_g = 30;
        RGE_Communications_Speed* sp = h->Speed;
        if (sp) {
            tb_bf = sp->CurrentBufferFrames;
            tb_g = sp->CurrentBufferGranularity;
        }
        memcpy(pl + 0, &tb_turn, 4);
        memcpy(pl + 4, &tb_inc, 4);
        memcpy(pl + 8, &tb_bf, 4);
        memcpy(pl + 12, &tb_g, 4);
        g_sr_schedLastBF = tb_bf;         // the TURNBASE schedule is the
        g_sr_schedLastG = tb_g;           // baseline: restating releases skip
        uint8_t tbd[SR_HEADER_LEN + sizeof pl];
        uint32_t tn = sr_build(tbd, sizeof tbd, token, SR_T_TURNBASE, 0, 0, pl, sizeof pl);
        if (tn) g_sr_outQ.push_back(std::string((const char*)tbd, tn));
        InterlockedExchange(&g_sr_serverTurns, 1);
        log("serverrelay: stream mode armed (TURNBASE turn=%u inc=%u BF=%u G=%u) - "
            "server owns the turn clock",
            tb_turn, tb_inc, tb_bf, tb_g);
    }
    if (g_sr_outQ.size() < 1024)
        g_sr_outQ.push_back(dg);
    else
        log("serverrelay: out queue full, frame dropped");
    LeaveCriticalSection(&g_sr_outLock);
    SetEvent(g_sr_wake);

    // Game-thread stall detector: the socket pump normally swaps this queue
    // every iteration (~100 ms). If the queue keeps growing while the pump's
    // flush serial is frozen, the pump is wedged - its own 5 s loss detector
    // died with it, so the game thread must un-wedge gameplay itself: drop
    // to CONNECTING (divert deactivates -> DP passthrough) immediately.
    {
        LONG q = (LONG)g_sr_outQ.size();
        LONG fs = InterlockedCompareExchange(&g_sr_flushSerial, 0, 0);
        DWORD nowQ = timeGetTime();
        if (q > 8) {
            if (g_sr_qHighSince == 0 || g_sr_qHighSerial != fs) {
                g_sr_qHighSince = nowQ;          // pump advanced: restart the window
                g_sr_qHighSerial = fs;
            } else if (nowQ - g_sr_qHighSince > 2000) {
                if (InterlockedCompareExchange(&g_sr_state, 0, 0) == 2) {
                    InterlockedExchange(&g_sr_state, 1);
                    InterlockedExchange(&g_sr_serverTurns, 0);   // S4+S5: vanilla on the DP mesh
                    sr_chat_or(&g_sr_chatPending, SR_CHAT_LOST);
                    log("serverrelay: out queue stalled (q=%u, pump frozen %u ms) -> DP fallback",
                        (unsigned)q, nowQ - g_sr_qHighSince);
                }
                g_sr_qHighSince = 0;
            }
        } else {
            g_sr_qHighSince = 0;
        }
    }

    // GTD wire header: [0]=type [1]=seq [4]=ExecuteOnTurn [8]=serial - the
    // serial keys this divert against the peer's inject and the RESENDER
    // store entry (H4 fires right after this in CommOut's GTD branch); the
    // SR seq is this datagram's hole-free uplink number (S1 ring/NACK key).
    uint8_t type0 = 0;
    uint32_t serial = 0;
    if (len >= 1) type0 = ((const uint8_t*)buf)[0];
    if (len >= 12) memcpy(&serial, (const uint8_t*)buf + 8, 4);
    SRVLOG("divert t=%c(0x%02X) len=%u serial=%u seq=%u slot=%u q=%u",
           sr_tchar(type0), (unsigned)type0, len, (unsigned)serial, seq,
           slot, (unsigned)g_sr_outQ.size());
    // OOS-diff fields: the turn the engine stamped and the serial-free
    // content identity. 'S' additionally decodes the schedule content
    // {BF u16@12, G u16@14, ExecTurn u16@16} - the emission arm's request as
    // issued, diffable against every client's applied schedule.
    if (type0 == '>' || type0 == 'D' || type0 == 'M' || type0 == 'S') {
        SRVLOG("divert t=%c turn=%u crc=%08X", sr_tchar(type0),
               (unsigned)sr_frame_turn((const uint8_t*)buf, len),
               (unsigned)sr_frame_crc((const uint8_t*)buf, len));
        if (type0 == 'S' && len >= 18) {
            uint16_t bf, g, ex;
            memcpy(&bf, (const uint8_t*)buf + 12, 2);
            memcpy(&g, (const uint8_t*)buf + 14, 2);
            memcpy(&ex, (const uint8_t*)buf + 16, 2);
            SRVLOG("divert S content bf=%u g=%u exec=%u", bf, g, ex);
        }
    }
    return true;
}

static void sr_note_oversize(uint8_t type, uint32_t len)
{
    DWORD now = timeGetTime();
    if (g_sr_lastOverLog && now - g_sr_lastOverLog < 60000) return;
    g_sr_lastOverLog = now;
    log("serverrelay: oversized t=%c(0x%02X) len=%u -> DP passthrough",
        sr_tchar(type), (unsigned)type, len);
    sr_chat_or(&g_sr_chatPending, SR_CHAT_OVERSIZE);   // emitted by sr_pump_pre
}

// A stream-mode outgoing 'S': retired - the schedule rides the release.
// The engine cannot originate one (the emission arm is neutered and the
// shim never calls SetFutureSpeedChange), so this is a stale-path canary;
// dropped silently for the mesh (an 'S' on DP would apply a client-local
// schedule on the peers - the divergence this retirement removes).
static void sr_note_sdrop(uint8_t type, uint32_t len)
{
    DWORD now = timeGetTime();
    static DWORD g_sr_lastSDropLog = 0;
    if (g_sr_lastSDropLog && now - g_sr_lastSDropLog < 60000) return;
    g_sr_lastSDropLog = now;
    log("serverrelay: stream-mode 'S' dropped (t=%c len=%u - the schedule "
        "rides the release)", sr_tchar(type), len);
}

// ---------------------------------------------------------------------------
// H2 pump (pre: field bracket + drain; post: field restore).
// The bracket is a no-op while grant == 2 (i.e. throughout stage 1).
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Lobby lifecycle - EVENT-DRIVEN via engine hooks (H5/H6/H7, game thread).
//
// The comm handler's player-table API is the authoritative DP session
// lifecycle: UpdatePlayer fires after the roster changes ("Rcvd DPID of ..."
// -> "UpdatePlayer: player name" in the engine log), InitializePlayers is
// the roster reset (comm init and session close), DropDeadPlayer removes a
// player. Post-hooks on these three raise roster events; nothing polls
// engine state.
//
// Room key = the DPID of the first nonzero roster slot. DP player IDs are
// session-global (every member sees the same id for a given player) and
// minted per session, so the first member's DPID is shared by the whole
// lobby and unique across concurrent lobbies. Roster sync can arrive in any
// order on a joiner, so a key change while connected re-homes the client.
// ---------------------------------------------------------------------------
static bool sr_roster_key(TCommunications_Handler* h, uint8_t out[16])
{
    for (int i = 1; i <= 8; ++i) {
        uint32_t dp = h->PlayerOptions.dcoID[i];
        if (dp) {
            memset(out, 0, 16);
            memcpy(out, &dp, 4);
            return true;
        }
    }
    return false;
}

static void send_bye(void)
{
    if (!g_sr_token) return;
    uint8_t d[SR_HEADER_LEN];
    uint32_t n = sr_build(d, sizeof d, g_sr_token, SR_T_BYE, 0, 0, NULL, 0);
    for (int i = 0; i < 2 && n; ++i)                // UDP dup: BYE is unconfirmed
        sendto(g_sr_sock, (const char*)d, (int)n, 0,
               (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
}

// Shared by the game-thread hooks and the socket pump's absent timer.
static void sr_disconnect(const char* why)
{
    send_bye();
    InterlockedExchange(&g_sr_state, 0);
    InterlockedExchange(&g_sr_token, 0);
    InterlockedExchange(&g_sr_slot, 0);
    InterlockedExchange(&g_sr_serverTurns, 0);   // S4+S5: vanilla behavior resumes
    g_sr_absentSince = 0;
    log("serverrelay: %s -> disconnected (%s)", why,
        g_sr_wasActive ? "was active" : "was connecting");
    g_sr_wasActive = false;
}

// Roster event (game thread): the connect / re-home / arm-debounce decision.
// Also refreshes the live membership facts (selfDPID, expectedHumans, isHost)
// on every call.
static void sr_on_roster_changed(TCommunications_Handler* h)
{
    if (!h) return;
    // self DPID: the engine global (dcoID @ 0x6A4484) - authoritative at all
    // times. The previous dcoID[Me] read raced the engine's Me reassignment
    // (Me is dynamic: zeroed at level teardowns, reassigned in DoCycle) and
    // could yield 0 - the joiner's HELLO then poisoned the server's slot
    // table {2 -> 0} and the host dropped every joiner frame at inject.
    g_sr_selfDPID = SR_SELF_DPID;
    uint16_t humans = 0;
    for (int i = 1; i <= 8; ++i)
        if (h->PlayerOptions.dcoID[i]) ++humans;
    g_sr_expectedHumans = humans;
    InterlockedExchange(&g_sr_isHost, h->MeHost ? 1 : 0);

    uint8_t key[16] = { 0 };
    bool roster = sr_roster_key(h, key);
    bool present = roster && !h->ShuttingDown && h->Multiplayer;
    LONG st = InterlockedCompareExchange(&g_sr_state, 0, 0);

    if (present) {
        g_sr_absentSince = 0;
        if (st == 0) {
            memcpy(g_sr_roomKey, key, 16);
            log("serverrelay: DP session up (room %08X, %u humans) -> connecting",
                *(const uint32_t*)key, humans);
            InterlockedCompareExchange(&g_sr_state, 1, 0);   // 0 -> connecting
            return;
        }
        // room key changed underneath us: re-home under the new key - UNLESS
        // the countdown lock is armed, in which case the change is the
        // match-start compaction (PackPlayersDown) and the room stays put
        // (the server-side room is keyed by the pre-compaction key; injects
        // resolve by DPID, so the engine renumbering is absorbed)
        if (memcmp(key, g_sr_roomKey, 16) != 0) {
            if (InterlockedCompareExchange(&g_sr_locked, 0, 0)) {
                SRVLOG("roster renumbered while locked - room key frozen");
                return;
            }
            log("serverrelay: room key changed %08X -> %08X -> rejoining",
                *(const uint32_t*)g_sr_roomKey, *(const uint32_t*)key);
            sr_disconnect("room rekeyed");
            memcpy(g_sr_roomKey, key, 16);
            InterlockedExchange(&g_sr_state, 1);             // straight to HELLO
        }
        return;
    }

    if (st != 0 && !g_sr_absentSince)
        g_sr_absentSince = timeGetTime();   // roster gone: arm the debounce
                                            // (fired by the pump upkeep tick)
}

// H10: TribeMPSetupScreen::showCountdown post-hook (__thiscall(this, timeTillStart)).
// The engine's countdown display: ticks at 10/5/1 while counting down, and
// 666 = the launch cancelled (verified: both the not-all-players-ready path
// and the failed startGame path emit 666). Fires on ALL clients (the host
// drives it locally; joiners receive the countdown via the comm), so every
// member tracks the countdown lifecycle: LOCK on the ticks, UNLOCK on the
// cancel marker. cancelScreen is unrelated to the countdown and is not hooked.
static void __fastcall sr_sc_hook(void* thisp, void* edx, int timeTillStart)
{
    ((void(__fastcall*)(void*, void*, int))g_sr_tramp_sc)(thisp, edx, timeTillStart);
    bool active = (timeTillStart != 666);
    LONG prev = InterlockedExchange(&g_sr_locked, active ? 1 : 0);
    LONG cur = active ? 1 : 0;
    if (cur == prev) return;                           // no transition
    log("serverrelay: countdown %s -> room %s",
        active ? "active" : "cancelled (666)",
        active ? "locked" : "unlocked");
    if (InterlockedCompareExchange(&g_sr_state, 0, 0) == 0) return;
    uint32_t k32;
    memcpy(&k32, g_sr_roomKey, 4);
    uint8_t d[SR_HEADER_LEN + 4];
    uint32_t n = sr_build(d, sizeof d, g_sr_token,
                          active ? SR_T_LOCK : SR_T_UNLOCK, 0, 0, (uint8_t*)&k32, 4);
    if (n) sendto(g_sr_sock, (const char*)d, (int)n, 0,
                  (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
}

// H5: UpdatePlayer post-hook (__thiscall(this, PlayerNo, Notify))
static void __fastcall sr_up_hook(TCommunications_Handler* thisp, void* edx,
                                  uint32_t PlayerNo, int Notify)
{
    ((void(__fastcall*)(TCommunications_Handler*, void*, uint32_t, int))
         g_sr_tramp_up)(thisp, edx, PlayerNo, Notify);
    sr_on_roster_changed(thisp);
}

// H6: InitializePlayers post-hook (__thiscall(this)) - roster reset
static void __fastcall sr_ip_hook(TCommunications_Handler* thisp, void* edx)
{
    ((void(__fastcall*)(TCommunications_Handler*, void*))g_sr_tramp_ip)(thisp, edx);
    sr_counters_reset();                     // new roster: delivery stats restart
    sr_on_roster_changed(thisp);
}

// H7: DropDeadPlayer post-hook (__thiscall(this, PlayerNo, PlayerDPID))
static void __fastcall sr_ddp_hook(TCommunications_Handler* thisp, void* edx,
                                   uint32_t PlayerNo, uint32_t PlayerDPID)
{
    ((void(__fastcall*)(TCommunications_Handler*, void*, uint32_t, uint32_t))
         g_sr_tramp_ddp)(thisp, edx, PlayerNo, PlayerDPID);
    sr_on_roster_changed(thisp);
}

static void sr_pump_pre(TCommunications_Handler* h)
{
    g_sr_cycleT0 = timeGetTime();          // the pump-bracket duration stamp:
                                           // sr_pump_post EWMAs it into the
                                           // per-frame machine cost (the hint)
    LONG grant = InterlockedCompareExchange(&g_sr_grant, 0, 0);
    if (grant != 2 && h) {
        BYTE* f = &h->PlayerOptions.CommandTurnIncrement;
        if (*f != 2) *f = 2;
    }

    // S4+S5 catch-up: while the grant frontier runs more than one turn ahead
    // of the engine's clock, bypass the frame-metering wait (the
    // onBufferTimeToUse branch) so a grant backlog - a recovery burst, the
    // match-start schedule adoption - drains at the loop rate. Game thread:
    // h->current_turn is stable here.
    if (h && h->PlayerOptions.ProgramState == 5) {
        uint32_t frontier = g_sr_grantFrontier;
        InterlockedExchange(&g_sr_catchUp,
                            (frontier > h->current_turn + g_sr_leadTurns + 1) ? 1 : 0);
    } else {
        InterlockedExchange(&g_sr_catchUp, 0);
    }

    // drain chat notifications (game thread: safe to touch the chat UI here)
    LONG pending = InterlockedExchange(&g_sr_chatPending, 0);
    if (pending & SR_CHAT_JOINED)
        chat("serverrelay: commands relayed via server (slot %u)", (uint32_t)InterlockedCompareExchange(&g_sr_slot, 0, 0));
    if (pending & SR_CHAT_LOST)
        chat("serverrelay: server lost - playing via direct play");
    if (pending & SR_CHAT_RECONNECTED)
        chat("serverrelay: reconnected to server");
    if (pending & SR_CHAT_OVERSIZE)
        chat("serverrelay: oversized command sent via direct play");

    // S4+S5 Form C FINAL: the schedule-write drain (the game thread - no
    // torn triple against the engine's reload). Each release enqueued
    // {BF, G, exec = grant_turn}; write the speed object's Future{BF,G} +
    // NextLatencyChangeTurn in release order. The engine's
    // ReloadBufferFrames applies Future->Current at the reload where
    // current_turn >= exec - first governing turn exec+1. Idempotent and
    // release-ordered: the applied schedule is a pure function of the
    // server's release stream.
    {
        RGE_Communications_Speed* sp = g_sr_speedObj;
        TCommunications_Handler* hc = *comm;
        bool valid = (sp && hc && sp->Comm == hc);
        for (;;) {
            SrSchedWrite sw;
            bool got = false;
            while (InterlockedCompareExchange(&g_sr_schedQLock, 1, 0) != 0)
                Sleep(0);
            if (!g_sr_schedQ.empty()) {
                sw = g_sr_schedQ.front();
                g_sr_schedQ.pop_front();
                got = true;
            }
            InterlockedExchange(&g_sr_schedQLock, 0);
            if (!got) break;
            if (!valid) {
                SRVLOG("schedule write dropped (no pacing object)");
                continue;
            }
            sp->FutureBufferFrames = sw.bf;
            sp->FutureBufferGranularity = sw.gran;
            sp->NextLatencyChangeTurn = sw.exec;
            SRVLOG("schedule write applied (BF %u x G %u exec %u)",
                   sw.bf, sw.gran, sw.exec);
        }
    }

    if (!h) return;
    if (!session_active()) return;
    WORD maxPlayers = h->MaxGamePlayers;

    EnterCriticalSection(&g_sr_inLock);
    s_sr_inInject = true;
    while (!g_sr_inQ.empty()) {
        std::string frame;
        frame.swap(g_sr_inQ.front());
        g_sr_inQ.pop_front();
        LeaveCriticalSection(&g_sr_inLock);

        do {
            if (frame.size() < 2) break;
            uint8_t origin = (uint8_t)frame[0];
            uint32_t len = (uint32_t)frame.size() - 1;
            const char* payload = frame.data() + 1;
            // GTD wire header is 12 B: [0]=type [1]=seq [4]=ExecuteOnTurn
            // [8]=serial. The serial is the per-frame correlation key between
            // this RELAY-delivery trace and the RESEND machinery traces
            // (txreq-hit / rx hold): a serial present here was delivered
            // by the relay; a serial absent here but named by an rx line was
            // delivered by the engine's DP RESEND recovery instead.
            uint32_t serial = 0;
            if (len >= 12) memcpy(&serial, payload + 8, 4);
            uint8_t type0 = (len >= 1) ? (uint8_t)payload[0] : 0;
            if (len < 1 || len > SR_HARD_MAX) {
                DWORD now = timeGetTime();
                if (g_sr_lastDropLog && now - g_sr_lastDropLog < 60000) break;
                g_sr_lastDropLog = now;
                log("serverrelay: dropped inbound frame origin=%u len=%u", origin, len);
                break;
            }
            // origin member id -> origin DPID (server-pushed table); the
            // engine resolves the DPID itself, so engine-side renumbering
            // (PackPlayersDown, host migration) never affects routing
            uint32_t dcoFrom = 0;
            EnterCriticalSection(&g_sr_tblLock);
            for (uint8_t i = 0; i < (uint8_t)g_sr_tblCount; ++i) {
                if (g_sr_tbl[i].id == origin) { dcoFrom = g_sr_tbl[i].dpid; break; }
            }
            LeaveCriticalSection(&g_sr_tblLock);
            if (!dcoFrom) {
                DWORD now = timeGetTime();
                if (g_sr_lastDropLog && now - g_sr_lastDropLog < 60000) break;
                g_sr_lastDropLog = now;
                log("serverrelay: dropped inbound frame origin=%u (not in slot table)", origin);
                break;
            }
            // engine-truth filter: the origin must still be an active session
            // member (Humanity 2/5 - the same occupancy the lockstep gate
            // checks). Vanilla DP never delivers application frames from a
            // player after their DESTROYPLAYER; the relay path has no such
            // ordering, so frames racing the drop are filtered here - without
            // this, post-drop frames from a quitting player reach
            // PreprocessMessages with a dead DPID and break the handoff.
            bool origin_active = false;
            int origin_slot = 0;
            for (int i = 1; i <= 8; ++i) {
                if (h->PlayerOptions.dcoID[i] == dcoFrom) {
                    uint8_t hum = h->PlayerOptions.Humanity[i];
                    origin_active = (hum == 2 || hum == 5);
                    origin_slot = i;
                    break;
                }
            }
            if (!origin_active) {
                DWORD now = timeGetTime();
                if (g_sr_lastDropLog && now - g_sr_lastDropLog < 60000) break;
                g_sr_lastDropLog = now;
                log("serverrelay: dropped inbound frame origin=%u (member departed)", dcoFrom);
                break;
            }
            // S4+S5: EVERY injected frame is serial-rewritten to
            // counter[origin]+1 in stream mode. The server authors the relayed
            // serial space (its per-origin restamp cannot know the receiver's
            // engine-initialized expected serial - the per-slot launch bases,
            // plus whatever DP-direct aux frames advanced it), so its serials
            // fail the receiver's per-origin gate as dups (observed 2026-12-23:
            // peer '>' restamped from 1 against expected 2001 - every peer
            // command and 'M' discarded, worlds diverged, no OOS because each
            // validator ring only ever saw local checksums). The engine's own
            // per-origin counter IS the ground truth: it starts at the launch
            // base, advances on aux frames and on every executed injection.
            // The per-member downlink stream is ordered and hole-free (S2
            // lanes; re-stream copies are deduped by dl seq before inject),
            // so per-origin injections stay contiguous and the gate's
            // ==-branch executes each. Self-origin is the same mechanism -
            // counter[Me] additionally advances in CommOut when the engine
            // itself sends. Game thread: no race with the engine's own
            // counter writes.
            if (InterlockedCompareExchange(&g_sr_serverTurns, 0, 0) &&
                len >= 12 && origin_slot) {
                /* self-origin injections take the next serial from the client's
                 * own per-origin gate counter. NOTE: CommOut rewinds this
                 * counter to GTDSerialNo on every engine send (004395CE:
                 * PlayerHighSerialNumber[Me] = GTDSerialNo), so serials are
                 * reused across sends; the receive-side gate tolerates it
                 * (seq == counter executes regardless of history), but the
                 * peers' gates dup-drop reused content serials - the clean
                 * fix is intercepting CommOut at ENTRY for stream types so
                 * the engine stops stamping/rewinding entirely. The GTD
                 * write experiment (advancing 0x1DA0 in lockstep) was
                 * reverted: GTDSerialNo has seven engine write sites with
                 * unmapped semantics and fought the shim. */
                uint32_t ns = h->PlayerHighSerialNumber[origin_slot] + 1;
                memcpy(&frame[1 + 8], &ns, 4);
                serial = ns;
                SRVLOG("inject serial rewritten -> %u (origin %u)", ns, origin);
            }
            SRVLOG("inject origin=%u len=%u t=%c(0x%02X) serial=%u", origin, len,
                   sr_tchar(type0), (unsigned)type0, (unsigned)serial);
            // OOS-diff fields: server-stamped turn + serial-free content id.
            // For self-origin frames the crc is computed AFTER the rewrite's
            // serial exclusion, so it still matches the peers' copy byte for
            // byte. 'S' decodes the schedule content (the applied-schedule
            // ledger entry for this client).
            if (type0 == '>' || type0 == 'D' || type0 == 'M' || type0 == 'S') {
                SRVLOG("inject t=%c turn=%u crc=%08X", sr_tchar(type0),
                       (unsigned)sr_frame_turn((const uint8_t*)payload, len),
                       (unsigned)sr_frame_crc((const uint8_t*)payload, len));
                if (type0 == 'S' && len >= 18) {
                    uint16_t bf, g, ex;
                    memcpy(&bf, (const uint8_t*)payload + 12, 2);
                    memcpy(&g, (const uint8_t*)payload + 14, 2);
                    memcpy(&ex, (const uint8_t*)payload + 16, 2);
                    SRVLOG("inject S content bf=%u g=%u exec=%u", bf, g, ex);
                }
            }
            // acted-vs-deferred classification: the engine executes the first
            // copy of a serial (the ==-branch advances the per-origin
            // next-expected counter) and discards later copies, so the
            // counter delta around the call tells whether THIS relay copy is
            // the one that acted (delivery-counters, docs §8.1)
            uint32_t cnt_before = h->PlayerHighSerialNumber[origin_slot];
            ++g_cnt_relay_in;
            g_cnt_any = timeGetTime();
            TCommunications_Handler__PreprocessMessages(h, len, (char*)payload, dcoFrom, 0, 0);
            uint32_t cnt_after = h->PlayerHighSerialNumber[origin_slot];
            if (cnt_after == serial)
                ++g_cnt_relay_exec;                    // this copy acted
            else if (serial <= cnt_before)
                ++g_cnt_relay_dup;                     // repair copy beat it - discarded
            else
                ++g_cnt_relay_hold;                    // parked behind a gap, replay later
        } while (0);

        EnterCriticalSection(&g_sr_inLock);
    }
    s_sr_inInject = false;
    LeaveCriticalSection(&g_sr_inLock);   // loop-exit path: the queue-empty
                                          // return previously leaked the CS -
                                          // the pump then blocked forever at
                                          // the first cross-thread DATA push
}

static void sr_pump_post(TCommunications_Handler* h)
{
    // the pump-bracket duration: the comm-cycle work per frame - the
    // pacing-free machine cost (the pacing wait happens outside the
    // bracket), EWMA'd and relayed in the announce hint Content[9] as the
    // G ladder's refine input (the utilization).
    DWORD cyc = timeGetTime() - g_sr_cycleT0;
    if (cyc < 5000) {
        uint32_t ms = g_sr_cycleMs;
        ms = (ms * 7u + (cyc > 255u ? 255u : cyc)) / 8u;
        if (ms < 1) ms = 1;
        g_sr_cycleMs = ms;
    }
    LONG grant = InterlockedCompareExchange(&g_sr_grant, 0, 0);
    if (grant != 2 && h) {
        BYTE* f = &h->PlayerOptions.CommandTurnIncrement;
        *f = (BYTE)grant;
    }
    // the engine's pump just processed every queued DP system message
    // (EvaluateSystemMessage -> player add/remove): reconcile the relay room
    // state against the resulting roster
    sr_on_roster_changed(h);

    // publish the engine phase for the socket thread (RELOCATE compliance
    // gate: in-game relocations are refused, pregame ones executed)
    InterlockedExchange(&g_sr_inGame,
                        (h && h->PlayerOptions.ProgramState == 5) ? 1 : 0);

    // Periodic accumulated delivery report (docs §8.1): how many frames this
    // client acted on per transport - detailed line -> log, one-liner (<=50
    // chars) -> chat. Fires every 30 s while lockstep frames still arrive.
    // S3.2: the report carries the measured RTT (server probe value), the
    // assigned turn offset (the grant - how deep this client's announces
    // pre-stamp), the EFFECTIVE uplink RTT (first divert -> server-acked,
    // including retransmission waits - the span the probe RTT cannot see),
    // and the CURRENT TURN DURATION from the pacing object
    // (RGE_Communications_Speed: CurrentBufferFrames x CurrentBufferGranularity).
    if (g_cnt_any) {
        DWORD nowC = timeGetTime();
        if (nowC - g_cnt_any < 30000 && nowC - g_cnt_rpt >= 30000) {
            unsigned el = g_cnt_rpt ? (nowC - g_cnt_rpt) / 1000 : 30;
            uint32_t turnMs = 0, bufF = 0, bufG = 0;
            RGE_Communications_Speed* sp = g_sr_speedObj;
            TCommunications_Handler* hcur = *comm;
            if (sp && hcur && sp->Comm == hcur) {
                bufF = sp->CurrentBufferFrames;
                bufG = sp->CurrentBufferGranularity;
                turnMs = bufF * bufG;
            }
            log("serverrelay: frames acted relay=%u dp=%u replayed=%u | "
                "relay hold/dup=%u/%u dp hold/dup=%u/%u aux=%u other=%u | "
                "last %us: relay+=%u dp+=%u rp+=%u | rtt=%u grant=%u ulwin=%u "
                "turn=%ums (buf %ux%ums)",
                g_cnt_relay_exec, g_cnt_dp_exec, g_cnt_replay,
                g_cnt_relay_hold, g_cnt_relay_dup,
                g_cnt_dp_hold, g_cnt_dp_dup, g_cnt_aux, g_cnt_other, el,
                g_cnt_relay_exec - s_prev_rel, g_cnt_dp_exec - s_prev_dp,
                g_cnt_replay - s_prev_rp,
                (uint32_t)InterlockedCompareExchange(&g_sr_rtt, 0, 0),
                (uint32_t)InterlockedCompareExchange(&g_sr_grant, 0, 0),
                g_sr_ulWin, turnMs, bufF, bufG);
            chat("srv: r=%u rp=%u rtt=%u g=%u turn=%ux%u",
                 g_cnt_relay_exec, g_cnt_replay,
                 (uint32_t)InterlockedCompareExchange(&g_sr_rtt, 0, 0),
                 (uint32_t)InterlockedCompareExchange(&g_sr_grant, 0, 0),
                 bufF, bufG);
            s_prev_rel = g_cnt_relay_exec;
            s_prev_dp = g_cnt_dp_exec;
            s_prev_rp = g_cnt_replay;
            g_cnt_rpt = nowC;
        }
    }

    // world-progress trace: world_time freezes exactly when the lockstep
    // stalls; current_turn is the comm-layer turn. 1 Hz, in-game only.
    // The trailing diagnostic group is the S4+S5 in-engine bring-up probe:
    // srv = the stream flag the H-D case hook reads, cu = the catch-up flag,
    // fills/va = the H-D slot-moves / vanilla-branch entries, A = the last
    // grant value the hook saw, ack1..3 = the gate fields the DoCycle scan
    // compares against current_turn (the freeze signature is readable
    // directly: fills>0 with acks stuck = a wrong fill; fills=0 = the hook
    // never fires; acks==A with the turn stuck = the gate is elsewhere).
    static DWORD s_lastWorld = 0;
    DWORD nowW = timeGetTime();
    if (h && h->Multiplayer && base_game && *base_game && (*base_game)->world
        && nowW - s_lastWorld >= 1000) {
        s_lastWorld = nowW;
        // raw = the engine's own offsets (DoCycle gate / H-D hook);
        // comp = the compiled struct fields. A raw-vs-comp mismatch is
        // struct drift; an esi != h mismatch is a second handler object.
        const uint8_t* hb = (const uint8_t*)h;
        uint32_t rawAck1 = *(const uint32_t*)(hb + 0x2040 + 1 * 4);
        uint32_t rawAck2 = *(const uint32_t*)(hb + 0x2040 + 2 * 4);
        uint32_t rawHum1 = *(const uint32_t*)(hb + 0x1FB8 + 1 * 4);
        uint32_t rawHum2 = *(const uint32_t*)(hb + 0x1FB8 + 2 * 4);
        uint32_t scanLo = *(const uint16_t*)(hb + 0x200A);
        uint32_t scanHi = *(const uint16_t*)(hb + 0x2008);
        // The APPLIED schedule + pending 'S' (the applied-state tracking the
        // Form C rework retired - restored here as pure telemetry): this is
        // the field pair the OOS diff diffs per client. A schedule mismatch
        // at the same turn = the world-time divergence that 'M' validates
        // against; pend != 0 = an unapplied schedule change in flight.
        uint32_t schedBF = 0, schedG = 0, pendTurn = 0;
        RGE_Communications_Speed* wsp = g_sr_speedObj;
        if (wsp && (*comm) && wsp->Comm == *comm) {
            schedBF = wsp->CurrentBufferFrames;
            schedG = wsp->CurrentBufferGranularity;
            pendTurn = wsp->NextLatencyChangeTurn;
        }
        SRVLOG("world: time=%u turn=%u state=%d grant=%d | srv=%d cu=%d "
               "fills=%d va=%d A=%d slot=%d hum=%d rb=%d esi=%08X h=%08X "
               "rawack=%u/%u/%u compack=%u/%u/%u rawhum=%u/%u comphum=%u/%u "
               "scan=%u..%u sched=%ux%ums pend=%u gt=%u",
               (*base_game)->world->world_time, h->current_turn,
               h->PlayerOptions.ProgramState,
               (int)h->PlayerOptions.CommandTurnIncrement,
               g_sr_serverTurns, g_sr_catchUp,
               g_sr_gdFills, g_sr_gdVanilla, g_sr_gdLastA,
               g_sr_gdSlot, g_sr_gdHum, g_sr_gdReadback, g_sr_gdEsi,
               (unsigned)(DWORD)h,
               rawAck1, rawAck2, *(const uint32_t*)(hb + 0x2040 + 3 * 4),
               (unsigned)h->LastTurnAck[1], (unsigned)h->LastTurnAck[2],
               (unsigned)h->LastTurnAck[3],
               rawHum1, rawHum2,
               (unsigned)h->PlayerOptions.Humanity[1],
               (unsigned)h->PlayerOptions.Humanity[2],
               scanLo, scanHi, schedBF, schedG, pendTurn,
               (unsigned)h->GTDSerialNo);
    }
}

// ---------------------------------------------------------------------------
// H1: CommOut GTD-branch send hook (__stdcall, DP Send's exact signature).
// The first argument is not the DP interface (we repointed its loader);
// passthrough goes through the DPInterface global instead.
// ---------------------------------------------------------------------------
static HRESULT __stdcall sr_send_hook(void* dpMarker, DPID from, DPID to,
                                      DWORD flags, void* buf, DWORD len)
{
    // Full routing trace: every GTD-branch send is logged with its decision
    // (SERVER = diverted to the relay, DP = left on the DirectPlay mesh).
    uint8_t type = (buf && len >= 1) ? ((const uint8_t*)buf)[0] : 0;
    const char* via = "DP";
    const char* why = "";
    bool drop = false;
    bool stream = InterlockedCompareExchange(&g_sr_serverTurns, 0, 0) != 0;

    if (!buf || len < 1)
        why = "degenerate";
    else if (len > SR_HARD_MAX)
        { sr_note_oversize(type, len); why = "oversize"; }
    else if (!session_active())
        why = "session-inactive";
    else if (!(stream ? sr_is_gtd(type)
                      : (type == '>' || type == 'D' || type == 'M' || type == 'S')))
        why = "aux-type";
    else if (type == 'S' && InterlockedCompareExchange(&g_sr_serverTurns, 0, 0))
        { sr_note_sdrop(type, len); why = "stream-S-dropped"; drop = true; }
    else if (!sr_room_complete())
        why = "room-incomplete";
    else if (!sr_try_divert(buf, len))
        why = "divert-refused";
    else
        via = "SERVER";

    SRVLOG("msg t=%c(0x%02X) len=%u to=%u via=%s%s",
           sr_tchar(type), (unsigned)type, (unsigned)len, (unsigned)to, via,
           why[0] ? why : "");

    if (via[0] == 'S' || drop) return S_OK;            // diverted - or a stream-
                                                       // mode 'S': retired, the
                                                       // schedule rides the release

    void* dp = SR_DPINTERFACE;
    if (!dp) return E_FAIL;
    // vtable slot 0x68/4 = the Send entry the original call used
    dp_send_t send = (dp_send_t)((void**)(*(void***)dp))[0x68 / sizeof(void*)];
    return send(dp, from, to, flags, buf, len);
}

// ---------------------------------------------------------------------------
// H2: GetDPLAYMessages wrapper (__fastcall(this, void*) - identical stack
// layout to the __thiscall original, see rendertiming.cpp).
// ---------------------------------------------------------------------------
static void __fastcall sr_gdm_hook(TCommunications_Handler* thisp, void* /*edx*/)
{
    sr_pump_pre(thisp);
    ((void(__fastcall*)(TCommunications_Handler*, void*))g_sr_tramp_getdplay)(thisp, nullptr);
    sr_pump_post(thisp);
}

// ---------------------------------------------------------------------------
// H3: SetActualLatency wrapper (__fastcall(this, void*, playerNo, msec)).
// Substitutes msec with the server-measured RTT before calling the original.
// ---------------------------------------------------------------------------
static void __fastcall sr_sal_hook(RGE_Communications_Speed* thisp, void* /*edx*/,
                                   uint32_t playerNo, uint32_t msec)
{
    g_sr_speedObj = thisp;    // S3.2: cache the pacing object - the turn budget
                              // (CurrentBufferFrames x CurrentBufferGranularity)
                              // lives here; the periodic report reads it
    LONG rtt = InterlockedCompareExchange(&g_sr_rtt, 0, 0);
    ((void(__fastcall*)(RGE_Communications_Speed*, void*, uint32_t, uint32_t))
         g_sr_tramp_sal)(thisp, nullptr, playerNo, rtt ? (uint32_t)rtt : msec);
}

// ---------------------------------------------------------------------------
// Thread creation. The Release config links /MD: CRT threads MUST come from
// _beginthreadex so the per-thread CRT state (PTD/FLS, heap-lock ownership)
// is established before the proc runs. The raw-CreateThread pump wedge was
// exactly that hole: the pump ran syscalls + stdio for minutes, then hung
// forever (WATCHDOG phase 4) at its first CRT heap allocation - the SR_T_DATA
// inQ push at the first in-match DATA exchange.
// ---------------------------------------------------------------------------
static HANDLE sr_create_thread(unsigned(__stdcall* proc)(void*))
{
    uintptr_t h = _beginthreadex(NULL, 0, proc, NULL, 0, NULL);
    return (HANDLE)h;
}

// ---------------------------------------------------------------------------
// v3: every datagram leaves the shim ONCE. Upstream hole coverage moved into
// the reverse-state trailer (rack/hmask appended to each DATA datagram, both
// directions): a lost uplink datagram is detected by the server's next
// downlink trailer and re-sent from the send ring here; a lost downlink
// datagram is detected by efserver from our uplink trailer. The NACK/stall
// machinery remains the backstop. Socket thread only.
// ---------------------------------------------------------------------------
static void sr_send_dg(const char* dg, int len)
{
    if (sendto(g_sr_sock, dg, len, 0, (sockaddr*)&g_sr_srv, sizeof g_sr_srv) < 0) {
        ++g_sr_sendFails;
        DWORD nowF = timeGetTime();
        if (nowF - g_sr_lastSendFailLog >= 10000) {
            log("serverrelay: sendto failed %d (%u datagrams dropped since last report)",
                WSAGetLastError(), g_sr_sendFails);
            g_sr_lastSendFailLog = nowF;
            g_sr_sendFails = 0;
        }
    }
}

// ---------------------------------------------------------------------------
// Watchdog: samples the socket pump's phase. If the pump stops iterating for
// >3 s, name the phase it wedged in - this is the evidence the next session
// needs to pinpoint the mechanism behind the §2.5 stall.
// ---------------------------------------------------------------------------
static unsigned WINAPI sr_watchdog_proc(void*)
{
    while (!InterlockedCompareExchange(&g_sr_quit, 0, 0)) {
        Sleep(1000);
        LONG stamp = InterlockedCompareExchange(&g_sr_iterStamp, 0, 0);
        LONG ph = InterlockedCompareExchange(&g_sr_phase, 0, 0);
        DWORD now = timeGetTime();
        if (stamp && now - (DWORD)stamp > 3000) {
            if (now - g_sr_lastWatchdogLog >= 5000) {
                g_sr_lastWatchdogLog = now;
                log("serverrelay: WATCHDOG socket pump stalled in phase %u for %u ms",
                    (unsigned)ph, now - (DWORD)stamp);
            }
        } else {
            g_sr_lastWatchdogLog = 0;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// S2: request the server re-stream downlink seqs [from, to] from its per-
// member replay ring (C->S SR_T_NACK). Rate-limited to 250 ms - further
// out-of-order arrivals and the pump upkeep keep re-firing while a hole
// persists, so a lost NACK self-heals. Socket thread only.
// ---------------------------------------------------------------------------
static void sr_dl_nack(uint32_t from, uint32_t to)
{
    if (from == 0 || from > to) return;
    if (to - from + 1 > 32) to = from + 31;        // mirror the server's burst cap
    DWORD now = timeGetTime();
    if (g_sr_dlLastNack && now - g_sr_dlLastNack < 250) return;
    g_sr_dlLastNack = now;
    uint8_t pl[8];
    memcpy(pl, &from, 4);
    memcpy(pl + 4, &to, 4);
    uint8_t d[SR_HEADER_LEN + 8];
    uint32_t n = sr_build(d, sizeof d,
                          (uint32_t)InterlockedCompareExchange(&g_sr_token, 0, 0),
                          SR_T_NACK, 0, 0, pl, 8);
    if (n) sendto(g_sr_sock, (const char*)d, (int)n, 0,
                  (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
    SRVLOG("pump: dl NACK seqs %u..%u", from, to);
    if (now - g_sr_dlLastNackLog >= 1000) {        // rare event: throttled log
        g_sr_dlLastNackLog = now;
        log("serverrelay: downlink NACK seqs %u..%u -> re-stream requested", from, to);
    }
}

// ---------------------------------------------------------------------------
// S4+S5: translate a RELEASE {grant_turn, BF, G} into the engine's frames
// (docs §9). 'S' first (the schedule change applies at the turn entry the
// grant is about to trigger - ReloadBufferFrames applies the pending change
// when current_turn >= ExecTurn), then the grant 'D'. Both are synthesized
// as GTD-shaped wire frames attributed to our own slot; the inject drain
// rewrites their GTD serials (self-origin) so the engine's serial gate
// executes them. The 'D' carries A = grant_turn DIRECTLY - the inc-depth
// subtraction is retired with the ack mesh (the granted turn IS the ack
// value; H-D fills every human's LastTurnAck from it).
// ---------------------------------------------------------------------------
static void sr_release_inject(uint32_t grant_turn, uint32_t bf, uint32_t gran)
{
    if (!session_active() || !g_sr_inject_ok) return;
    LONG slot = InterlockedCompareExchange(&g_sr_slot, 0, 0);
    if (!slot) return;
    g_sr_grantFrontier = grant_turn;   // the catch-up flag's input (game
                                       // thread reads it in sr_pump_pre)

    /* the schedule rides the release: enqueue the write {BF, G,
     * exec = grant_turn} - sr_pump_pre (the game thread) drains it in
     * order into the speed object's Future{BF,G} + NextLatencyChangeTurn,
     * and the engine's turn-indexed reload applies it entering grant+1.
     * Releases RESTATING the last-enqueued schedule are skipped: their
     * exec would push the pending application turn forward on a trailing
     * client (its turn lags the frontier) while a caught-up client
     * applied at the original exec - the divergence the native-'S' path
     * died of. The skip is release-order state - identical on every
     * member. The server's reachability gate (announce change N+1 only
     * when min_announced >= exec_N) keeps the slot empty for a genuine
     * change - no overwrite of an unapplied pending. */
    if (bf == g_sr_schedLastBF && gran == g_sr_schedLastG) {
        SRVLOG("pump: release restates the pending schedule "
               "(BF %u x G %u) - no write", bf, gran);
    } else {
        g_sr_schedLastBF = bf;
        g_sr_schedLastG = gran;
        SrSchedWrite sw;
        sw.bf = bf;
        sw.gran = gran;
        sw.exec = grant_turn;
        while (InterlockedCompareExchange(&g_sr_schedQLock, 1, 0) != 0)
            Sleep(0);                         // producer: brief spin
        if (g_sr_schedQ.size() < 64)
            g_sr_schedQ.push_back(sw);
        else
            log("serverrelay: schedule queue full (BF %u x G %u dropped)",
                bf, gran);
        InterlockedExchange(&g_sr_schedQLock, 0);
        SRVLOG("pump: schedule write queued (BF %u x G %u exec %u)",
               bf, gran, grant_turn);
    }

    // S4+S5 Form C, FINAL: the schedule was enqueued above (the shim
    // applies it via the speed object). This function produces only the
    // grant 'D' fill below - no native 'S', no synthesis.

    std::string d;
    d.resize(12 + 12, 0);
    d[0] = 'D';
    uint32_t a = grant_turn;
    memcpy(&d[4], &a, 4);                     // header ExecuteOnTurn = A
    d[12] = 'D';                              // payload[0] (vanilla announce shape)
    memcpy(&d[16], &a, 4);                    // payload[4..7] = A (H-D reads this)
    std::string entry;
    entry.push_back((char)slot);
    entry.append(d);
    EnterCriticalSection(&g_sr_inLock);
    if (g_sr_inQ.size() < 1024) g_sr_inQ.push_back(entry);
    else log("serverrelay: in queue full, grant 'D' dropped");
    LeaveCriticalSection(&g_sr_inLock);
    SRVLOG("release grant=%u (BF %u x G %u ms) -> grant 'D' injected",
           grant_turn, bf, gran);
}

// Flush held RELEASEs the downlink stream just made contiguous (sorted by
// seq; a filled hole advances dl_next past them). Socket thread only.
static void sr_release_flush()
{
    while (!g_sr_relHold.empty() && g_sr_relHold.front().seq <= g_sr_dlNext) {
        SrRelease r = g_sr_relHold.front();
        g_sr_relHold.pop_front();
        if (r.seq > g_sr_relHi) {
            sr_release_inject(r.turn, r.bf, r.gran);
            g_sr_relHi = r.seq;
        }
    }
}

// ---------------------------------------------------------------------------
// Socket thread
// ---------------------------------------------------------------------------
static unsigned WINAPI sr_thread_proc(void*)
{
    // First CRT heap operation on this thread, deliberately up front (see
    // sr_create_thread): if per-thread CRT state were broken this would
    // wedge HERE at startup - phase 0 in the watchdog - instead of mid-match
    // at the first SR_T_DATA push (phase 4).
    std::string crtWarmup("sr-pump-startup");

    log("serverrelay: pump thread start");
    char rbuf[2048];
    uint64_t lastHello = 0, lastKeepalive = 0;

    while (!InterlockedCompareExchange(&g_sr_quit, 0, 0)) {
        InterlockedExchange(&g_sr_iterStamp, (LONG)timeGetTime());
        InterlockedExchange(&g_sr_phase, SR_PHASE_FLUSH);

        // --- flush outgoing datagrams ---
        EnterCriticalSection(&g_sr_outLock);
        std::deque<std::string> out;
        out.swap(g_sr_outQ);
        LeaveCriticalSection(&g_sr_outLock);
        LONG st = InterlockedCompareExchange(&g_sr_state, 0, 0);
        if (!out.empty())
            SRVLOG("pump: flush n=%u state=%ld", (unsigned)out.size(), st);
        for (auto& dg : out) {
            if (st == 0) break;
            sr_send_dg(dg.data(), (int)dg.size());
        }
        InterlockedIncrement(&g_sr_flushSerial);   // game-thread stall detector

        InterlockedExchange(&g_sr_phase, SR_PHASE_UPKEEP);
        st = InterlockedCompareExchange(&g_sr_state, 0, 0);
        DWORD now = timeGetTime();

        // --- session upkeep ---
        if (st == 1 && now - lastHello >= 500) {           // connecting: HELLO (host, create-or-join)
                                                           // or FIND (joiner, join-or-NOROOM)
            lastHello = now;
            uint8_t pl[16];
            uint32_t k32;
            memcpy(&k32, g_sr_roomKey, 4);
            uint32_t ep = (uint32_t)InterlockedCompareExchange(&g_sr_relocEpoch, 0, 0);
            memcpy(pl + 0, &k32, 4);
            memcpy(pl + 4, &g_sr_selfDPID, 4);
            memcpy(pl + 8, &ep, 4);
            pl[12] = (uint8_t)(g_sr_expectedHumans & 0xFF);
            pl[13] = (uint8_t)(g_sr_expectedHumans >> 8);
            pl[14] = InterlockedCompareExchange(&g_sr_isHost, 0, 0) ? 1 : 0;
            pl[15] = 0;
            uint8_t d[SR_HEADER_LEN + sizeof pl];
            uint32_t type = InterlockedCompareExchange(&g_sr_isHost, 0, 0) ? SR_T_HELLO : SR_T_FIND;
            uint32_t n = sr_build(d, sizeof d, 0, (uint8_t)type, 0, 0, pl, sizeof pl);
            sendto(g_sr_sock, (const char*)d, (int)n, 0, (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
        }
        if (st != 0 && now - lastKeepalive >= 150) {
            lastKeepalive = now;
            // S3.2: rotate the effective-RTT window every second (the worst
            // sample of the past second joins the buckets; a spike holds the
            // window deep for SR_UL_WIN_S, then ages out), and report
            // payload = {received-through downlink seq, uplink window max} -
            // efserver's stall timer re-streams fan-out datagrams the ack
            // lags, and its grant window sizes from the reported worst
            // effective RTT (the 1->3 span: first send -> delivered/acked,
            // including retransmission waits - the probe RTT is a 2->3
            // measurement that never sees loss).
            if (now - g_sr_ulRot >= 1000) {
                // all ul-window state is socket-thread-only - no lock
                for (int i = SR_UL_WIN_S - 1; i > 0; --i)
                    g_sr_ulBuck[i] = g_sr_ulBuck[i - 1];
                g_sr_ulBuck[0] = g_sr_ulCur;
                g_sr_ulCur = 0;
                g_sr_ulWin = 0;
                for (int i = 0; i < SR_UL_WIN_S; ++i)
                    if (g_sr_ulBuck[i] > g_sr_ulWin) g_sr_ulWin = g_sr_ulBuck[i];
                g_sr_ulRot = now;
            }
            uint32_t pl[2];
            pl[0] = g_sr_dlNext - 1;
            pl[1] = g_sr_ulWin;
            uint8_t d[SR_HEADER_LEN + sizeof pl];
            uint32_t n = sr_build(d, sizeof d,
                                  (uint32_t)InterlockedCompareExchange(&g_sr_token, 0, 0),
                                  SR_T_KEEPALIVE, 0, 0, (uint8_t*)pl, sizeof pl);
            sendto(g_sr_sock, (const char*)d, (int)n, 0, (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
        }

        // --- server-loss detection (UDP has no FIN): fall back to probing ---
        if (st == 2 && g_sr_lastSrvMs && now - g_sr_lastSrvMs > 5000) {
            InterlockedExchange(&g_sr_state, 1);           // connecting: DP fallback + auto-reconnect
            InterlockedExchange(&g_sr_serverTurns, 0);     // S4+S5: vanilla behavior on the DP mesh
            sr_chat_or(&g_sr_chatPending, SR_CHAT_LOST);
            g_sr_wasActive = false;
            log("serverrelay: server unresponsive > 5 s -> DP fallback, reconnecting");
            g_sr_lastSrvMs = 0;
        }

        // lobby-left debounce armed by the H6/H7 roster-clear events
        if (st != 0 && g_sr_absentSince && now - g_sr_absentSince > 5000) {
            sr_disconnect("DP session down");
            st = InterlockedCompareExchange(&g_sr_state, 0, 0);
        }

        // --- S1 sender-side tail recovery (docs §9 S1) ---
        // The server NACK can only name gaps it has later traffic behind:
        // the LAST frame before a silence (match pause, end of a 100%-loss
        // window) is invisible to it. Once the oldest unacked datagram has
        // been outstanding > SR_TX_STALL_MS (two missed heartbeats - in the
        // healthy case the cumulative ACK covers everything within ~1 s),
        // re-send the whole unacked set, rate-limited. Duplicate re-sends
        // are idempotent: efserver's seq dedup drops them without relaying.
        if (st == 2 && now - g_sr_lastTxStall >= SR_TX_RESEND_MS) {
            bool stale = false;
            EnterCriticalSection(&g_sr_ringLock);
            for (int i = 0; i < SR_RING_SIZE && !stale; ++i)
                if (g_sr_ring[i].seq && now - g_sr_ring[i].when > SR_TX_STALL_MS)
                    stale = true;
            if (stale) {
                g_sr_lastTxStall = now;
                int n = 0;
                for (int i = 0; i < SR_RING_SIZE; ++i) {
                    if (!g_sr_ring[i].seq || g_sr_ring[i].dg.empty()) continue;
                    sr_send_dg(g_sr_ring[i].dg.data(), (int)g_sr_ring[i].dg.size());
                    ++n;
                }
                SRVLOG("pump: uplink stall re-send n=%u", n);
                if (now - g_sr_lastStallLog >= 1000) {
                    g_sr_lastStallLog = now;
                    log("serverrelay: uplink unacked > %u ms -> re-sent %d datagram(s) from send ring",
                        (unsigned)SR_TX_STALL_MS, n);
                }
            }
            LeaveCriticalSection(&g_sr_ringLock);
        }

        // --- S2 downlink: keep NACKing an open hole until it fills ---
        // NO abandonment: a skipped datagram is server-authored turn content
        // (stamped commands, grants, schedule changes) - resuming past it
        // diverges the world (OOS death). The clock holds instead (the
        // vanilla waiting state); the server's loss-unrecoverable drop is
        // the only exit for a genuinely unrecoverable member, and the replay
        // ring (512 slots) + the recovery cadence are engineered to outpace
        // sustained loss.
        if (st == 2 && g_sr_dlOoo) {
            sr_dl_nack(g_sr_dlNext, g_sr_dlHigh - 1);      // rate-limited internally
        }

        // --- fleet probing + RTT reporting (only while seated and unlocked;
        //     inert in the single-server deployment: no peers to probe) ---
        if (st == 2 && g_sr_fleetN > 0) {
            int idx = g_sr_probeIdx % g_sr_fleetN;
            if (g_sr_probeSent && now - g_sr_probeSent > 1000) {
                g_sr_probePending = 0;                 // probe timed out
            }
            if (!g_sr_probePending) {
                uint32_t t = now;
                uint8_t d[SR_HEADER_LEN + 4];
                uint32_t n = sr_build(d, sizeof d, 0, SR_T_PING, 0, 0, (uint8_t*)&t, 4);
                sockaddr_in peer = {};
                peer.sin_family = AF_INET;
                peer.sin_addr.s_addr = g_sr_fleet[idx].ip;
                peer.sin_port = htons(g_sr_fleet[idx].port);
                sendto(g_sr_sock, (const char*)d, (int)n, 0, (sockaddr*)&peer, sizeof peer);
                g_sr_probeSent = now;
                g_sr_probePending = 1;
                g_sr_probeIdx++;
            }
            if (now - g_sr_lastReport >= 2000) {
                g_sr_lastReport = now;
                uint32_t k32;
                memcpy(&k32, g_sr_roomKey, 4);
                uint8_t pl[SR_HEADER_LEN + 5 + SR_MAX_PEERS * 10];
                uint32_t n = sr_build(pl, sizeof pl, g_sr_token, SR_T_REPORT, 0, 0, (uint8_t*)&k32, 4);
                if (n) {
                    uint32_t off = n;
                    uint8_t cnt = 0;
                    pl[off++] = 0;
                    for (int i = 0; i < g_sr_fleetN; ++i) {
                        if (!g_sr_fleet[i].probed) continue;
                        memcpy(pl + off, &g_sr_fleet[i].ip, 4);
                        pl[off + 4] = (uint8_t)(g_sr_fleet[i].port & 0xFF);
                        pl[off + 5] = (uint8_t)(g_sr_fleet[i].port >> 8);
                        memcpy(pl + off + 6, &g_sr_fleet[i].rtt, 4);
                        off += 10;
                        ++cnt;
                    }
                    pl[n] = cnt;
                    if (cnt) sendto(g_sr_sock, (const char*)pl, (int)off, 0,
                                    (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
                }
            }
        }

        // --- receive ---
        InterlockedExchange(&g_sr_phase, SR_PHASE_RECV);
        sockaddr_in from; int flen = sizeof from;
        int r = recvfrom(g_sr_sock, rbuf, sizeof rbuf, 0, (sockaddr*)&from, &flen);
        if (r <= 0) {
            if (r < 0) {
                int err = WSAGetLastError();
                if (err != WSAEWOULDBLOCK && err != WSAETIMEDOUT && err != WSAEINTR) {
                    DWORD now2 = timeGetTime();
                    if (now2 - g_sr_lastErrLog >= 60000) {
                        g_sr_lastErrLog = now2;
                        log("serverrelay: recv error %d (continuing)", err);
                    }
                }
                Sleep(50);
            }
            WaitForSingleObject(g_sr_wake, 20);            // wake on out-queue work
            continue;
        }
        SRVLOG("pump: recv r=%d", r);

        uint32_t token = 0; uint8_t type = 0, aux = 0; uint32_t seq = 0;
        const uint8_t* payload = NULL;
        uint16_t plen = sr_parse((uint8_t*)rbuf, (uint32_t)r, &token, &type, &aux, &seq, &payload);
        if (!plen && type == 0) {
            SRVLOG("pump: recv parse rejected r=%d", r);
            continue;
        }
        g_sr_lastSrvMs = timeGetTime();
        InterlockedExchange(&g_sr_phase, SR_PHASE_PROCESS);
        SRVLOG("pump: process type=%u aux=%u seq=%u plen=%u token=%08X",
               (unsigned)type, (unsigned)aux, seq, (unsigned)plen, token);

        switch (type) {
        case SR_T_WELCOME: {
            InterlockedExchange(&g_sr_phase, SR_PHASE_WELCOME);
            SRVLOG("pump: WELCOME enter plen=%u", (unsigned)plen);
            if (plen < 12) break;
            uint32_t wtoken, wgrant, wrtt;
            memcpy(&wtoken, payload, 4);
            memcpy(&wgrant, payload + 4, 4);
            memcpy(&wrtt, payload + 8, 4);
            // v2: the server tells us where to resume the uplink seq space -
            // 1 on a fresh seat, the retained counter on a re-ack after a
            // reconnect blackout (docs §9 S1). Adopt it ONLY on a genuine
            // (re)join: a duplicate/re-ack WELCOME while already active
            // (an in-flight HELLO answering after the session came up) must
            // not reset g_sr_seq backward mid-match - that collides seqs
            // and efserver's dedup would drop a real diverted frame.
            uint32_t wexp = 1;
            if (plen >= 16) memcpy(&wexp, payload + 12, 4);
            if (!wexp) wexp = 1;
            // v3.1 (S4+S5): WELCOME flags - bit0 = the server build supports
            // stream mode. Without it the shim stays vanilla whatever the
            // env says (mixed-version skew guard: an old server would drop
            // the TURNBASE and never echo, and the suppressed local adds
            // would lose commands).
            if (plen >= 20) {
                uint32_t wflags = 0;
                memcpy(&wflags, payload + 16, 4);
                InterlockedExchange(&g_sr_streamCap, (wflags & 1) ? 1 : 0);
            } else {
                InterlockedExchange(&g_sr_streamCap, 0);
            }
            bool was_active = (InterlockedCompareExchange(&g_sr_state, 0, 0) == 2);
            g_sr_token = wtoken;
            InterlockedExchange(&g_sr_slot, aux);
            InterlockedExchange(&g_sr_grant, wgrant ? wgrant : 2);
            if (wrtt) InterlockedExchange(&g_sr_rtt, wrtt);
            if (!was_active) {
                EnterCriticalSection(&g_sr_ringLock);
                g_sr_seq = wexp - 1;
                for (int i = 0; i < SR_RING_SIZE; ++i) {
                    if (g_sr_ring[i].seq && g_sr_ring[i].seq < wexp) {
                        g_sr_ring[i].seq = 0;
                        g_sr_ring[i].dg.clear();
                    }
                }
                LeaveCriticalSection(&g_sr_ringLock);
                // S2: fresh downlink seq space on a genuine (re)join; on a
                // re-ack the server's per-destination counter is retained
                // and both sides keep counting
                g_sr_dlNext = 1;
                g_sr_dlHigh = 0;
                g_sr_dlOoo = 0;
                // v3: fresh reverse-state decode window too - the seat's
                // uplink/downlink counters restart, so old trailers would
                // be stale noise (on a re-ack the seat persists and so does
                // the trailer continuity)
                g_sr_trRack = 0;
                g_sr_trHmask = 0;
                // S4+S5: the dl seq space restarts - held releases and the
                // dedup watermark belong to the old stream
                g_sr_relHold.clear();
                g_sr_relHi = 0;
            }
            bool first = !was_active;
            InterlockedExchange(&g_sr_state, 2);
            if (!InterlockedCompareExchange(&g_sr_relocating, 0, 0))
                sr_chat_or(&g_sr_chatPending, first ? SR_CHAT_JOINED : SR_CHAT_RECONNECTED);
            else
                InterlockedExchange(&g_sr_relocating, 0);   // relocation done
            g_sr_wasActive = true;
            log("serverrelay: joined as slot %u (grant=%u, rtt=%u, uplink seq resumes at %u)",
                aux, wgrant, wrtt, wexp);
            SRVLOG("pump: WELCOME done slot=%u", (unsigned)aux);
            break;
        }
        case SR_T_HEARTBEAT: {
            InterlockedExchange(&g_sr_phase, SR_PHASE_HEARTBEAT);
            if (plen < 8) break;
            uint32_t hrtt, hgrant;
            memcpy(&hrtt, payload, 4);
            memcpy(&hgrant, payload + 4, 4);
            if (hrtt) InterlockedExchange(&g_sr_rtt, hrtt);
            if (hgrant) {
                uint32_t prev = (uint32_t)InterlockedExchange(&g_sr_grant, (LONG)hgrant);
                if (hgrant != prev)
                    log("serverrelay: grant %u -> %u (server-scheduled pipeline depth)",
                        prev, hgrant);
            }
            // v2: payload +4 B cumulative received-through seq - measure the
            // EFFECTIVE uplink RTT of the worst newly-acked frame (the
            // recovered hole), quantization-corrected, into the window; then
            // trim the send ring of everything covered
            uint32_t hack = 0;
            if (plen >= 12) {
                memcpy(&hack, payload + 8, 4);
                if (hack) {
                    DWORD nowA = timeGetTime();
                    EnterCriticalSection(&g_sr_ringLock);
                    {
                        uint32_t prev = g_sr_ulAcked;
                        auto& e = g_sr_ring[hack & (SR_RING_SIZE - 1)];
                        if (hack > prev && e.seq == hack && e.when && nowA >= e.when) {
                            uint32_t sample = nowA - e.when;
                            sample = (sample > SR_HB_QUANT_MS) ? sample - SR_HB_QUANT_MS : 0;
                            if (sample > g_sr_ulCur) g_sr_ulCur = sample;
                        }
                        g_sr_ulAcked = hack;
                    }
                    for (int i = 0; i < SR_RING_SIZE; ++i) {
                        if (g_sr_ring[i].seq && g_sr_ring[i].seq <= hack) {
                            g_sr_ring[i].seq = 0;
                            g_sr_ring[i].dg.clear();
                        }
                    }
                    LeaveCriticalSection(&g_sr_ringLock);
                }
            }
            SRVLOG("pump: HEARTBEAT rtt=%u grant=%u ack=%u ulwin=%u",
                   hrtt, hgrant, hack, g_sr_ulWin);
            break;
        }
        case SR_T_NACK: {
            // S1: the server found a hole in our uplink seq stream - re-send
            // the requested range from the send ring (entries are keyed by
            // their original seq, so a repeat NACK re-sends the same bytes
            // and the server's dedup makes it idempotent)
            InterlockedExchange(&g_sr_phase, SR_PHASE_NACK);
            if (plen < 8) break;
            uint32_t nfrom, nto;
            memcpy(&nfrom, payload, 4);
            memcpy(&nto, payload + 4, 4);
            int resent = 0;
            if (nfrom && nto >= nfrom) {
                uint32_t hi = nto;
                if (hi - nfrom + 1 > 32) hi = nfrom + 31;   // mirror the server's burst cap
                EnterCriticalSection(&g_sr_ringLock);
                for (uint32_t s = nfrom; s <= hi; ++s) {
                    auto& e = g_sr_ring[s & (SR_RING_SIZE - 1)];
                    if (e.seq == s && !e.dg.empty()) {
                        sr_send_dg(e.dg.data(), (int)e.dg.size());
                        ++resent;
                    }
                }
                LeaveCriticalSection(&g_sr_ringLock);
            }
            SRVLOG("pump: NACK seqs %u..%u resent=%u", nfrom, nto, resent);
            DWORD nowN = timeGetTime();          // rare event: always log, throttled
            if (nowN - g_sr_lastNackLog >= 1000) {
                g_sr_lastNackLog = nowN;
                log("serverrelay: uplink NACK seqs %u..%u -> %u re-sent from send ring",
                    nfrom, nto, resent);
            }
            break;
        }
        case SR_T_PROBE: {
            InterlockedExchange(&g_sr_phase, SR_PHASE_PROBE);
            SRVLOG("pump: PROBE enter");
            if (plen < 4) break;
            uint32_t n = sr_build((uint8_t*)rbuf, sizeof rbuf,
                                  (uint32_t)InterlockedCompareExchange(&g_sr_token, 0, 0),
                                  SR_T_PONG, 0, 0, payload, 4);
            if (n) sendto(g_sr_sock, (const char*)rbuf, (int)n, 0, (sockaddr*)&g_sr_srv, sizeof g_sr_srv);
            SRVLOG("pump: PROBE pong sent n=%u", n);
            break;
        }
        case SR_T_DATA:
        case SR_T_RELEASE: {
            // S4+S5: RELEASE datagrams SHARE the per-destination dl seq space
            // with DATA (hole-free fan-out order across both types) - they
            // MUST feed the same tracker: a tracker that sees only DATA
            // sticks behind the interleaved release seqs, the keepalive ack
            // freezes, and the server's stall timer floods the lane with
            // re-streams (the first stream-suite run's cadence collapse).
            InterlockedExchange(&g_sr_phase, SR_PHASE_DATA);
            SRVLOG("pump: DATA enter slot=%u dseq=%u plen=%u type=%u",
                   (unsigned)aux, seq, (unsigned)plen, (unsigned)type);
            if (!session_active() || !g_sr_inject_ok) {
                SRVLOG("pump: DATA skip (state/inject gate)");
                break;
            }
            if (type == SR_T_RELEASE &&
                !InterlockedCompareExchange(&g_sr_serverTurns, 0, 0)) {
                SRVLOG("pump: RELEASE ignored (vanilla mode)");
                break;
            }
            // S2 downlink tracking (socket thread only): duplicate re-stream
            // copies are dropped BEFORE the inject (the original was already
            // handed to the engine); holes NACK back. Injection itself is
            // never gated - ordering is the engine's hold-ring job.
            if (seq) {
                if (seq < g_sr_dlNext ||
                    (seq - g_sr_dlNext < 64 &&
                     ((g_sr_dlOoo >> (seq - g_sr_dlNext)) & 1ull))) {
                    SRVLOG("pump: DATA dseq %u duplicate (dl_next %u) - not injected",
                           seq, g_sr_dlNext);
                    break;
                }
                if (seq - g_sr_dlNext >= 64) {
                    // way ahead of the contiguous edge: the buried seqs are
                    // unrecoverable here - NACK the first chunk and resume
                    log("serverrelay: downlink seq %u beyond window (dl_next %u) - resuming",
                        seq, g_sr_dlNext);
                    sr_dl_nack(g_sr_dlNext, g_sr_dlNext + 31);
                    g_sr_dlNext = seq + 1;
                    g_sr_dlOoo = 0;
                } else {
                    if (seq > g_sr_dlNext) {
                        sr_dl_nack(g_sr_dlNext, seq - 1);
                    }
                    g_sr_dlOoo |= 1ull << (seq - g_sr_dlNext);
                    while (g_sr_dlOoo & 1ull) { g_sr_dlOoo >>= 1; ++g_sr_dlNext; }
                                                  // abandonment timer measures the
                                                  // CURRENT oldest hole's age
                }
                if (seq > g_sr_dlHigh) g_sr_dlHigh = seq;
                // S4+S5: the filled hole may have held turn releases - the
                // released set's completeness just arrived, flush anything
                // now DL-contiguous (in seq order)
                if (InterlockedCompareExchange(&g_sr_serverTurns, 0, 0))
                    sr_release_flush();
            }

            // v3 reverse-state trailer (docs §9 S3.2): the server's UPLINK
            // view of THIS member rides every downlink DATA datagram.
            // Confirmed holes = uplink seqs in (rack, g_sr_seq] the server
            // has NOT received - re-send them from the send ring at frame
            // cadence (one attempt per trailer change; the next trailer
            // still showing the hole re-arms an attempt). Stale trailers in
            // re-sent copies are ignored by the monotonic rack guard.
            {
                uint32_t tr_rack = 0, tr_hmask = 0;
                if (sr_trailer_read((const uint8_t*)rbuf, (uint32_t)r,
                                    SR_HEADER_LEN, plen, &tr_rack, &tr_hmask)
                    && tr_rack <= g_sr_seq
                    && (tr_rack > g_sr_trRack || tr_hmask != g_sr_trHmask)) {
                    if (tr_rack + 1 <= g_sr_seq) {
                        uint32_t from = tr_rack + 1, to = g_sr_seq, sent = 0;
                        if (to - from + 1 > 32) to = from + 31;   /* mask depth */
                        /* RTT-aware age gate: a send younger than the
                         * measured round trip is IN FLIGHT, not lost - re-
                         * sending it would triple uplink traffic under pure
                         * delay. True losses re-send once their age exceeds
                         * the gate (each later trailer re-arms). */
                        uint32_t min_age = (uint32_t)InterlockedCompareExchange(&g_sr_rtt, 0, 0) + 50u;
                        DWORD nowT = timeGetTime();
                        EnterCriticalSection(&g_sr_ringLock);
                        for (uint32_t s = from; s <= to; ++s) {
                            if ((tr_hmask >> (s - from)) & 1u) continue;  // received
                            auto& e = g_sr_ring[s & (SR_RING_SIZE - 1)];
                            if (e.seq == s && !e.dg.empty()
                                && (!e.when || nowT - e.when >= min_age)) {
                                sr_send_dg(e.dg.data(), (int)e.dg.size());
                                ++sent;
                            }
                        }
                        LeaveCriticalSection(&g_sr_ringLock);
                        if (sent) {
                            SRVLOG("pump: trailer rack=%u -> %u uplink re-sent",
                                   tr_rack, sent);
                            DWORD nowT = timeGetTime();
                            if (nowT - g_sr_trLastLog >= 1000) {
                                g_sr_trLastLog = nowT;
                                log("serverrelay: uplink trailer rack=%u -> %u re-sent from send ring",
                                    tr_rack, sent);
                            }
                        }
                    }
                    g_sr_trRack = tr_rack;
                    g_sr_trHmask = tr_hmask;
                }
            }
            if (type == SR_T_RELEASE) {
                // S4+S5: the stream-mode turn release {grant_turn, BF, G} -
                // the window's released '>' set precedes it on this ordered
                // stream: inject only once DL-contiguous (turn-entry set
                // completeness), translate into the grant 'D' (+ 'S' on
                // schedule change). The tracker above already dropped
                // re-stream duplicates; g_sr_relHi guards the flush path.
                if (plen < 12) break;
                SrRelease rel;
                rel.seq = seq;
                memcpy(&rel.turn, payload, 4);
                memcpy(&rel.bf, payload + 4, 4);
                memcpy(&rel.gran, payload + 8, 4);
                /* the playout lead in turns, from this release's schedule:
                 * lead = ceil(SR_LEAD_MS / (BF*G)) - the catch-up threshold
                 * shifts by it (the field's runway depth) */
                {
                    uint32_t win = rel.bf * rel.gran;
                    InterlockedExchange(&g_sr_leadTurns,
                                        win ? (SR_LEAD_MS + win - 1) / win : 1);
                }
                if (rel.seq && rel.seq <= g_sr_relHi) {
                    SRVLOG("pump: RELEASE seq %u duplicate (hi %u) - not injected",
                           rel.seq, g_sr_relHi);
                    break;
                }
                if (rel.seq && rel.seq > g_sr_dlNext) {
                    // hole below: hold - the released set has not fully
                    // arrived (the tracker ooo-marked it; the flush runs on
                    // the advance that fills the hole)
                    bool inserted = false;
                    for (auto it = g_sr_relHold.begin(); it != g_sr_relHold.end(); ++it) {
                        if (it->seq > rel.seq) {
                            g_sr_relHold.insert(it, rel);
                            inserted = true;
                            break;
                        }
                    }
                    if (!inserted) g_sr_relHold.push_back(rel);
                    SRVLOG("pump: RELEASE turn %u held (seq %u > dl_next %u)",
                           rel.turn, rel.seq, g_sr_dlNext);
                    break;
                }
                sr_release_inject(rel.turn, rel.bf, rel.gran);
                if (rel.seq > g_sr_relHi) g_sr_relHi = rel.seq;
                sr_release_flush();
                break;
            }

            std::string frame;
            frame.reserve(1 + plen);
            frame.push_back((char)aux);                    // origin slot
            frame.append((const char*)payload, plen);
            SRVLOG("pump: DATA frame built len=%u", (unsigned)frame.size());
            EnterCriticalSection(&g_sr_inLock);
            SRVLOG("pump: DATA locked");
            if (g_sr_inQ.size() < 1024) g_sr_inQ.push_back(frame);
            else log("serverrelay: in queue full, frame dropped");
            LeaveCriticalSection(&g_sr_inLock);
            SRVLOG("pump: DATA pushed");
            break;
        }
        case SR_T_SLOTTABLE: {
            // payload: u8 n, n x {u8 memberId, u32 dpid} - the room's live
            // membership; drives the DPID-direct inject resolution
            InterlockedExchange(&g_sr_phase, SR_PHASE_SLOTTABLE);
            if (plen < 1 || plen < (uint32_t)(1 + payload[0] * 5)) break;
            uint8_t n = payload[0];
            if (n > SR_MAX_SLOTS) break;
            EnterCriticalSection(&g_sr_tblLock);
            for (uint8_t i = 0; i < n; ++i) {
                const uint8_t* e = payload + 1 + i * 5;
                g_sr_tbl[i].id = e[0];
                memcpy(&g_sr_tbl[i].dpid, e + 1, 4);
            }
            g_sr_tblCount = n;
            LeaveCriticalSection(&g_sr_tblLock);
            InterlockedExchange(&g_sr_tblValid, 1);
            SRVLOG("pump: SLOTTABLE n=%u", (unsigned)n);
            break;
        }
        case SR_T_NOROOM:
            // joiner raced the host's create (or the room moved): keep FINDing
            SRVLOG("pump: NOROOM - keep FINDing");
            break;
        case SR_T_FLEET: {
            // payload: u8 n, n x {u32 ip, u16 port}
            InterlockedExchange(&g_sr_phase, SR_PHASE_FLEET);
            if (plen < 1 || plen < (uint32_t)(1 + payload[0] * 6)) break;
            uint8_t n = payload[0];
            if (n > SR_MAX_PEERS) break;
            g_sr_fleetN = 0;
            for (uint8_t i = 0; i < n; ++i) {
                const uint8_t* e = payload + 1 + i * 6;
                uint32_t ip; uint16_t port;
                memcpy(&ip, e, 4);
                port = (uint16_t)(e[4] | (e[5] << 8));
                if (!ip || !port) continue;
                g_sr_fleet[g_sr_fleetN].ip = ip;
                g_sr_fleet[g_sr_fleetN].port = port;
                g_sr_fleet[g_sr_fleetN].rtt = 0;
                g_sr_fleet[g_sr_fleetN].probed = 0;
                g_sr_fleetN++;
            }
            g_sr_probeIdx = 0;
            g_sr_probePending = 0;
            SRVLOG("pump: FLEET n=%u", (unsigned)g_sr_fleetN);
            break;
        }
        case SR_T_RELOCATE:
        case SR_T_REDIRECT: {
            // payload: u32 roomKey, u32 ip, u16 port, u32 epoch
            InterlockedExchange(&g_sr_phase, SR_PHASE_RELOCATE);
            if (plen < 14) break;
            uint32_t k32, ip, ep; uint16_t port;
            memcpy(&k32, payload, 4);
            memcpy(&ip, payload + 4, 4);
            port = (uint16_t)(payload[8] | (payload[9] << 8));
            memcpy(&ep, payload + 10, 4);
            uint32_t curEp = (uint32_t)InterlockedCompareExchange(&g_sr_relocEpoch, 0, 0);
            bool in_game = InterlockedCompareExchange(&g_sr_inGame, 0, 0) != 0;
            bool key_ok = (memcmp(&k32, g_sr_roomKey, 4) == 0);
            bool src_ok = (from.sin_addr.s_addr == g_sr_srv.sin_addr.s_addr &&
                           from.sin_port == g_sr_srv.sin_port);
            bool same = (ip == g_sr_srv.sin_addr.s_addr && htons(port) == g_sr_srv.sin_port);
            if (!key_ok || !src_ok || ep < curEp || in_game || !ip || !port || same) {
                SRVLOG("pump: %s ignored (key=%d src=%d ep=%u/%u in_game=%d same=%d)",
                       type == SR_T_RELOCATE ? "RELOCATE" : "REDIRECT",
                       key_ok, src_ok, ep, curEp, in_game, same);
                break;
            }
            InterlockedExchange(&g_sr_relocEpoch, (LONG)ep);
            in_addr tgt; tgt.s_addr = ip;
            log("serverrelay: %s -> relocating room %08X to %s:%u (epoch %u)",
                type == SR_T_RELOCATE ? "server decision" : "redirected",
                k32, inet_ntoa(tgt), port, ep);
            // relocate: clean BYE to the old server, then re-target
            send_bye();
            g_sr_srv.sin_addr.s_addr = ip;
            g_sr_srv.sin_port = htons(port);
            InterlockedExchange(&g_sr_state, 1);           // HELLO/FIND loop re-targets
            InterlockedExchange(&g_sr_token, 0);
            InterlockedExchange(&g_sr_slot, 0);
            InterlockedExchange(&g_sr_serverTurns, 0);     // S4+S5: re-arms on the target
            InterlockedExchange(&g_sr_relocating, 1);      // suppress reconnect chat
            InterlockedExchange(&g_sr_tblValid, 0);        // new server: table pending
            InterlockedExchange(&g_sr_tblCount, 0);
            break;
        }
        case SR_T_ROOM_CLOSED:
            // host left the lobby; the room dissolved on the server. The local
            // DP roster-clear (H6) will follow; tear the relay state down now.
            log("serverrelay: room closed by server -> disconnected");
            InterlockedExchange(&g_sr_state, 0);
            InterlockedExchange(&g_sr_token, 0);
            InterlockedExchange(&g_sr_slot, 0);
            InterlockedExchange(&g_sr_serverTurns, 0);     // S4+S5
            break;
        case SR_T_PONG: {
            // fleet-probe reply (from a peer we PINGed) - distinct from the
            // server's PROBE/PONG pair, matched by source address
            if (!g_sr_probePending || plen < 4) break;
            int idx = (g_sr_probeIdx - 1) % g_sr_fleetN;
            if (idx < 0) idx += g_sr_fleetN;
            if (from.sin_addr.s_addr != g_sr_fleet[idx].ip ||
                htons(g_sr_fleet[idx].port) != from.sin_port)
                break;
            uint32_t tSent;
            memcpy(&tSent, payload, 4);
            uint64_t sent = tSent;
            uint32_t rtt = (now >= sent && now - sent < 60000) ? (uint32_t)(now - sent) : 60000;
            g_sr_fleet[idx].rtt = rtt;
            g_sr_fleet[idx].probed = now;
            g_sr_probePending = 0;
            SRVLOG("pump: fleet probe rtt=%u", rtt);
            break;
        }
        default:
            SRVLOG("pump: unhandled type=%u", (unsigned)type);
            break;
        }
        SRVLOG("pump: process done type=%u", (unsigned)type);
    }
    log("serverrelay: pump thread exit");
    return 0;
}

DWORD sr_send_hook_addr = (DWORD)&sr_send_hook;

// ---------------------------------------------------------------------------
// RESENDER store hook (StoreForResend, __thiscall: ecx = handler,
// stack: serial, buf, size, destmap). Logs every frame stored for repair.
// ---------------------------------------------------------------------------
// network.cpp's StoreForResend reimplementation (the naked hook body). Its
// entry ABI matches the original __thiscall(this, serial, buf, size, destmap):
// ECX = handler, [esp+4] = serial, [esp+8] = buf, [esp+0Ch] = size.
// sr_sfr_hook (the setHook entry wrapper) calls it with that layout, cast to
// __fastcall so the compiler passes ECX/EDX + the stack args in network12's
// expected order (the naked body reads the stack itself).
void network12();
#define SR_NETWORK12(thisp, serial, buf, size, destmap) \
    ((int(__fastcall*)(TCommunications_Handler*, void*, uint32_t, char*, \
                       uint32_t, uint32_t*))network12)\
        ((thisp), nullptr, (serial), (buf), (size), (destmap))

// H4: the StoreForResend entry hook (setHook at 0x00438B00 - the address
// network.cpp's own network12 hook occupied). S3 (docs §2.9/§9): SIM types
// ('>'/'D'/'M' - exactly the H1 divert set) SKIP the store entirely - the
// engine's repair store never holds sim frames, so no reply path can ever
// serve a pre-authority copy of one (the intro hazard is structurally
// absent); their repair lane is the shim<->server S1/S2 machinery. AUX
// types keep the full lane (options/kick/vote integrity on non-guaranteed
// DP). StoreForResend returns int in the IDB - network12's naked body
// leaves a ring pointer or 0 in EAX and the engine caller at 0x004398AA
// does not consume it; the skip returns a fixed success value so EAX is
// never garbage, the aux path passes network12's EAX through unchanged.
static int __fastcall sr_sfr_hook(TCommunications_Handler* thisp, void* edx,
                                  uint32_t serial, char* buf,
                                  uint32_t size, uint32_t* destmap)
{
    uint8_t t0 = (buf && size >= 1) ? (uint8_t)buf[0] : 0;
    if (InterlockedCompareExchange(&g_sr_serverTurns, 0, 0)) {
        /* S4+S5 stream mode: NOTHING enters the GTD store. The relay lane
         * (S1/S2) is the sole GTD delivery path - hole-free per origin,
         * proven over 16-minute internet runs - so the store has no repair
         * job. Leaving it live for the aux types ('C' chats etc.) re-armed
         * the DP-direct store/'X' retransmission lane: network13's per-peer
         * poll walked the store forward, network14 re-delivered each stored
         * frame with its ENGINE-serial stamp into the receiver's
         * relay-counter serial space, and the collision re-executed chats
         * (repeated on-screen), parked others, and flooded ~10 DP frames/s
         * (this run: txrpl 10224, aux 10263, one chat re-delivered at 10 Hz
         * as serial 4520 x3). Vanilla mode keeps the full store lane. */
        SRVLOG("RESEND store SKIP t=%c(0x%02X) serial=%u (stream mode - the relay lane owns recovery)",
               sr_tchar(t0), (unsigned)t0, serial);
        return 1;
    }
    if (t0 == '>' || t0 == 'D' || t0 == 'M') {
        SRVLOG("RESEND store SKIP t=%c(0x%02X) serial=%u (sim type - server lane owns recovery)",
               sr_tchar(t0), (unsigned)t0, serial);
        return 1;
    }
    SRVLOG("RESENDER store serial=%u size=%u t=%c(0x%02X)",
           serial, size, sr_tchar(t0), (unsigned)t0);
    return SR_NETWORK12(thisp, serial, buf, size, destmap);
}

// ---------------------------------------------------------------------------
// S4+S5 engine hooks (docs §9). H-1 suppresses CommOut's local '>' add (the
// echo executes); H-D reinterprets the received 'D' case as the grant
// interpreter; H-S (in rge_communications_speed.cpp) neuters the host pacer.
// All are gated on the runtime flag g_sr_serverTurns - vanilla mode is
// preserved bit-for-bit for A/B.
// ---------------------------------------------------------------------------

// H-1: CommOut's GTD-tail local '>' AddItem (0x004399C3 - the one multiplayer
// local InQ insertion; verified: the originator does not self-add on the wire,
// its execution IS this local add). Stream mode: SKIP it - the server stamps
// the command into its collection window and fans it out to ALL members
// including the originator, and that echo inserts the exact same InQ entry
// (player/seq preserved, turn server-assigned): one execution per command
// (§9 invariant 4). Vanilla mode: call the real AddItem unchanged. The
// wrapper's __fastcall(thisp, edx, +7 stack args) matches the original call
// site's stack layout exactly (ecx = InQ, 7 dwords pushed).
// The H-1/H-D seam addresses (verified in .lst; #defines so the inline-asm
// block can use them as immediates).
#define SR_CMDADD_CALL   0x004399C3  // CommOut's local '>' AddItem call site
#define SR_CMDADD_TARGET 0x00446970  // RGE_Communications_Queue::AddItem
#define SR_DCASE_ENTRY   0x00435781  // EvaluatePlayerMessage case 'D' entry
#define SR_DCASE_NEXT    0x00435787  // the instruction after the stolen 6 bytes
#define SR_DCASE_EXIT    0x00435C35  // the case's return-1 exit (mov eax,1)

static int __fastcall sr_h1_hook(RGE_Communications_Queue* inq, void* edx,
                                 uint32_t execTurn, void* cmd, uint32_t nBytes,
                                 uint32_t pFrom, uint32_t inSeq,
                                 uint32_t ctrlCmd, int issuer)
{
    if (InterlockedCompareExchange(&g_sr_serverTurns, 0, 0)) {
        SRVLOG("H-1 suppress local '>' add (turn=%u seq=%u from=%u len=%u "
               "crc=%08X - the echo executes)",
               execTurn, inSeq, pFrom, nBytes,
               (unsigned)sr_frame_crc((const uint8_t*)cmd, nBytes));
        return 1;                          // AddItem's int return is unused by CommOut
    }
    return ((int(__fastcall*)(RGE_Communications_Queue*, void*, uint32_t, void*,
                              uint32_t, uint32_t, uint32_t, uint32_t, int))
            SR_CMDADD_TARGET)(inq, edx, execTurn, cmd, nBytes, pFrom, inSeq,
                              ctrlCmd, issuer);
}

// H-D: EvaluatePlayerMessage's 'D' case entry (0x00435781, a 6-byte steal:
// 'mov eax, [esi+20F8h]' - the StartedSavingTurn load). Stream mode: the
// GRANT INTERPRETER - every received 'D' is the server's window release
// (peer announces never reach the client in stream mode; the upstream 'D'
// stream is telemetry-only). Fill LastTurnAck[q] = A for every live human q
// (Humanity 2/5 - the same occupancy the DoCycle gate scans): the vanilla
// advance gate passes and the client's turn rate = the release rate. The
// vanilla SetPlayerTurnSpeed hints are buffer telemetry (retired) and the
// per-origin monotonic clamp is superseded (the grant IS shared - all acks
// move together; the max() guard below still protects against a stale
// re-delivery). The inc-depth subtraction is retired: A = grant_turn IS the
// ack value (the shim synthesizes the grant without the depth, so no
// receiver-side field can skew it). Vanilla mode: replay the stolen
// instruction and continue the original case. Pure asm - preserves every
// register the interrupted switch case still holds (the stream path only
// touches eax/ecx/edx and exits via the case's own return-1 label).
__declspec(naked) void sr_grant_hook() // 0x00435781
{
    __asm
    {
        cmp     dword ptr [g_sr_serverTurns], 0
        je      sr_gd_vanilla
        inc     dword ptr [g_sr_gdStream]
        mov     g_sr_gdEsi, esi             // diagnostic: the handler the hook sees
        mov     edx, [esp + 1Ch + 18h]      // Content (the frame payload)
        mov     eax, [edx + 4]              // A = the granted turn (payload +4)
        mov     g_sr_gdLastA, eax           // diagnostic: the A the hook saw
        xor     ecx, ecx
sr_gd_loop:
        inc     ecx
        cmp     ecx, 8
        ja      sr_gd_done
        mov     edx, [esi + ecx * 4 + 1FB8h]        // Humanity[q] - DWORD stride
        cmp     edx, 2                              // (PLAYERHUMANITY is an enum;
        je      sr_gd_set                           // the gate itself indexes
        cmp     edx, 5                              // ebp+q*4+1FB8h - .lst 432EA1;
        jne     sr_gd_loop                          // a byte-stride read here lands
sr_gd_set:                                          // inside the wrong dwords and
        mov     g_sr_gdHum, edx             // diagnostic: the matched byte
        mov     edx, [esi + ecx * 4 + 2040h]        // LastTurnAck[q]
        cmp     eax, edx
        jbe     sr_gd_loop                          // monotonic: keep the max
        mov     [esi + ecx * 4 + 2040h], eax
        inc     dword ptr [g_sr_gdFills]            // diagnostic: a slot moved
        mov     g_sr_gdSlot, ecx                    // diagnostic: which slot
        mov     edx, [esi + ecx * 4 + 2040h]        // diagnostic: read-back
        mov     g_sr_gdReadback, edx
        jmp     sr_gd_loop
sr_gd_done:
        push    SR_DCASE_EXIT                       // the case's return-1 exit
        ret
sr_gd_vanilla:
        inc     dword ptr [g_sr_gdVanilla]
        mov     eax, [esi + 20F8h]                  // replay the stolen 6 bytes
        push    SR_DCASE_NEXT
        ret
    }
}

// ---------------------------------------------------------------------------
// R-seams: the RESEND recovery machinery. GROUND TRUTH CORRECTION (§2.6 of
// the design doc): the vanilla GTD recovery functions are REPLACED at runtime
// by network.cpp's reimplementations (setNetworkHooks) - the store and the
// hold queue are serial&0x1FFF ring buffers (network11/12/14), ACKs are
// disabled outright (TXAcknowledgeMessage 0x00438C10 = 'ret 8',
// PurgeAcknowledgedStoredMessages 0x00438CE0 = 'ret', so WaitingForAck never
// moves), the receiver's SendStoredMessages slot is network13 = a per-peer
// timer that sends 8-byte 'X' resend REQUESTS (DP-direct via sub_5D3540,
// 256 ms dedupe), and the RX 'X' branch calls TXResendReply -> network14,
// which re-sends the stored wire copy DP-direct. The vanilla dup/gap tail
// behind 0x4353D5 is dead (network3's stub ring-stores and returns; the
// vanilla TXAck/TXResendRequest bytes at 0x4353E4..0x435408 never execute).
// The engine-level contract survives the replacement: lost relayed frame =>
// receiver gaps on the serial => per-peer 'X' request => sender re-sends the
// stored copy over the DP mesh => receiver gets it natively. None of it
// passes through CommOut, so none of it re-enters the relay (H1 is a
// CommOut-only seam).
//
// Two seams make delivery paths observable per frame:
//   R1  hooktramp 0x004340D0 (PreprocessMessages, 10-B steal: 'mov eax,
//       [esp+0Ch]' + 'sub esp,3A4h') - every engine-native frame delivery,
//       fresh (hold=0: DP mesh) or hold-ring replay (hold=1: network4);
//       shim injects are flagged out (they already trace 'inject ... serial=').
//       => inject line = RELAY-delivered; rx line = DP/RESEND-delivered.
//   R2  setHookCall 0x00435342 (the live 'call TXResendReply' in the RX 'X'
//       branch - network2's stub jumps into 0x43533B, so this call site is
//       executed verbatim) - a peer asked us to re-send: the loss marker on
//       the wire. The wrapper tail-calls the IDB pointer, whose entry is
//       network14's E9 - the reimplementation answers with the stored copy.
//       Always logged (fires only on real loss).
// The vanilla TXAcknowledgeMessage / TXResendRequest / SendStoredMessages /
// PurgeAcknowledgedStoredMessages entries are NOT hookable (disabled or
// pre-hooked by network.cpp's seams) and would trace dead code anyway.
// ---------------------------------------------------------------------------

// R1: PreprocessMessages wrapper. __fastcall(thisp, edx, dwSize, CommBuff,
// dcoFromID, dcoReceiveID, fromHold) - identical stack layout to the
// __thiscall original (the edx slot eats the register the original never
// reads at entry). Game thread in every calling path (H2 pump drain, DP
// receive inside GetDPLAYMessages, network4 hold replay).
static int __fastcall sr_rx_hook(TCommunications_Handler* thisp, void* edx,
                                 uint32_t size, char* buf, uint32_t dcoFrom,
                                 uint32_t dcoRecv, int fromHold)
{
    if (!s_sr_inInject && buf && size >= 1) {
        uint8_t t0 = (uint8_t)buf[0];
        uint32_t serial = 0;
        if (size >= 12 && thisp->RGE_Guaranteed_Delivery)
            memcpy(&serial, buf + 8, 4);    // GTD wire header: [8]=serial
        SRVLOG("rx t=%c(0x%02X) len=%u from=%08X recv=%08X hold=%d serial=%u",
               sr_tchar(t0), (unsigned)t0, size, dcoFrom, dcoRecv, fromHold,
               (unsigned)serial);
        // OOS-diff fields on the DP-delivered copies: a turn/crc here that
        // differs from the relay lane's (or arrives at a different turn) is
        // a divergence the inject-only view cannot see.
        if (!fromHold && (t0 == '>' || t0 == 'D' || t0 == 'M' || t0 == 'S')) {
            SRVLOG("rx t=%c turn=%u crc=%08X", sr_tchar(t0),
                   (unsigned)sr_frame_turn((const uint8_t*)buf, size),
                   (unsigned)sr_frame_crc((const uint8_t*)buf, size));
            if (t0 == 'S' && size >= 18) {
                uint16_t bf, g, ex;
                memcpy(&bf, (const uint8_t*)buf + 12, 2);
                memcpy(&g, (const uint8_t*)buf + 14, 2);
                memcpy(&ex, (const uint8_t*)buf + 16, 2);
                SRVLOG("rx S content bf=%u g=%u exec=%u", bf, g, ex);
            }
        }
        // delivery-path counters (docs §8.1)
        if (fromHold) {
            ++g_cnt_replay;                 // hold-ring replay: acted now
            g_cnt_any = timeGetTime();
        } else if (t0 == '>' || t0 == 'D' || t0 == 'M') {
            int slot = 0;
            for (int i = 1; i <= 8; ++i)
                if (thisp->PlayerOptions.dcoID[i] == dcoFrom) { slot = i; break; }
            uint32_t cnt_before = slot ? thisp->PlayerHighSerialNumber[slot] : 0;
            int ret = ((int(__fastcall*)(TCommunications_Handler*, void*,
                                         uint32_t, char*, uint32_t, uint32_t,
                                         int))g_sr_tramp_rx)
                (thisp, edx, size, buf, dcoFrom, dcoRecv, fromHold);
            uint32_t cnt_after = slot ? thisp->PlayerHighSerialNumber[slot] : 0;
            ++g_cnt_dp_in;
            g_cnt_any = timeGetTime();
            if (!slot)
                ++g_cnt_other;
            else if (serial && cnt_after == serial)
                ++g_cnt_dp_exec;            // this DP copy acted (repair channel)
            else if (serial <= cnt_before)
                ++g_cnt_dp_dup;             // relay copy beat it - discarded
            else
                ++g_cnt_dp_hold;            // parked behind a gap, replay later
            return ret;
        } else {
            ++g_cnt_aux;                    // options sync / control via DP
        }
    }
    return ((int(__fastcall*)(TCommunications_Handler*, void*, uint32_t, char*,
                              uint32_t, uint32_t, int))g_sr_tramp_rx)
        (thisp, edx, size, buf, dcoFrom, dcoRecv, fromHold);
}

// R2: the RX-'X' resend-reply trigger (__thiscall(this, serial, toPlayer) at
// the call site). Fires on the SENDER when a peer's recovery request arrives.
// NOTE: the request can point AHEAD of the send pointer (the requester's
// counter+1 is a serial this client has not diverted yet - the counter
// outruns the store after burst deliveries), in which case network14's ring
// lookup misses and no copy goes out. The wrapper reads the store ring the
// same way network14 does (0x1FFF slots x 16 B, Serial at +4, indexed
// serial & 0x1FFF) to name hit vs miss per event.
static int __fastcall sr_txrpl_hook(TCommunications_Handler* thisp, void* edx,
                                    uint32_t serial, uint32_t toPlayer)
{
    bool hit = false;
    if (thisp->Resend) {
        uint32_t stored;
        memcpy(&stored, (const uint8_t*)thisp->Resend + 16u * (serial & 0x1FFFu) + 4, 4);
        hit = (stored == serial);
    }
    if (hit) {
        // a HIT is a real aux-frame repair (sim serials are unstored since
        // S3) - rare, always logged
        log("serverrelay: RESEND txrpl serial=%u to=%u: store hit - copy re-sent DP-direct (aux)",
            serial, toPlayer);
    } else {
        // S3 steady state: a peer's 'X' pull for a SIM serial finds nothing
        // (the store never holds sim frames) and sends nothing - expected,
        // verbose only. Same line still names pulls ahead of the send
        // pointer (docs §8.3).
        SRVLOG("RESEND txrpl serial=%u to=%u: store miss (no stored copy: sim serial unstored since S3 / pull ahead of the send pointer)",
               serial, toPlayer);
    }
    return TCommunications_Handler__TXResendReply(thisp, serial, toPlayer);
}

// network.cpp's StoreForResend reimplementation (the naked hook body). Its
// entry ABI matches the original __thiscall(this, serial, buf, size, destmap):
// ECX = handler, [esp+4] = serial, [esp+8] = buf, [esp+0Ch] = size.
// sr_sfr_hook (the setHook entry wrapper) calls it with that layout, cast to
// __fastcall so the compiler passes ECX/EDX + the stack args in network12's
// expected order (the naked body reads the stack itself).
// ---------------------------------------------------------------------------
// Installation
// ---------------------------------------------------------------------------
void setServerRelayHooks()
{
    // TEMPORARY dev configuration: hardcoded relay endpoint (docs §10 moves
    // this to config/registry once the layer leaves development).
    // 127.0.0.1:4380 is served by server/udp_relay.py on the host (Win10 +
    // WSL2 NAT cannot forward loopback UDP; the relay forwards to efserver
    // inside WSL2 and auto-tracks the WSL IP).
    const char* host = "***REDACTED***";  /* session toggle: WSL relay (armed testing) */
    const int port = 4380;
    // S4+S5 stream-mode intent (docs §9): the runtime A/B lever. The engine
    // hooks only arm when the server's WELCOME also carries the capability
    // bit - against an old server the layer stays vanilla whatever this says.
    g_sr_streamEnv = 1; // GetEnvironmentVariableA("EFPATCH_STREAM_TURNS", NULL, 0) ? 1 : 0;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { log("serverrelay: WSAStartup failed"); return; }

    g_sr_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_sr_sock == INVALID_SOCKET) { log("serverrelay: socket failed (%d)", WSAGetLastError()); return; }

    // bind to an ephemeral port up front: the pump thread recvfrom's before
    // the first HELLO goes out (connect-on-lobby-entry), and recvfrom on an
    // unbound socket returns WSAEINVAL once per report window
    {
        sockaddr_in local = {};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = INADDR_ANY;
        local.sin_port = 0;
        if (bind(g_sr_sock, (sockaddr*)&local, sizeof local) != 0)
            log("serverrelay: bind failed (%d)", WSAGetLastError());
    }

    DWORD rcvTO = 50;                                  // ms; pump keeps servicing the out queue
    setsockopt(g_sr_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&rcvTO, sizeof rcvTO);

    // The pump must never block inside a WinSock call: make the socket
    // non-blocking so a stalled peer/relay can wedge recvfrom/sendto into
    // returning WSAEWOULDBLOCK instead of hanging the pump forever (the
    // §2.5 stall leaves the out queue growing and the loss detector dead).
    {
        u_long nonBlocking = 1;
        ioctlsocket(g_sr_sock, FIONBIO, &nonBlocking);
    }

    // Windows surfaces stale ICMP port-unreachable as WSAECONNRESET on the
    // next recvfrom, which would wedge the pump in 50 ms sleeps. Disable that
    // reporting entirely (docs: the shim's own state machine handles loss).
    {
        DWORD disable = 0, unused = 0;
        WSAIoctl(g_sr_sock, SIO_UDP_CONNRESET, &disable, sizeof disable,
                 NULL, 0, &unused, NULL, NULL);
    }

    memset(&g_sr_srv, 0, sizeof g_sr_srv);
    g_sr_srv.sin_family = AF_INET;
    g_sr_srv.sin_port = htons((u_short)port);
    g_sr_srv.sin_addr.s_addr = inet_addr(host);
    if (g_sr_srv.sin_addr.s_addr == INADDR_NONE && _stricmp(host, "255.255.255.255") != 0) {
        hostent* he = gethostbyname(host);
        if (!he || !he->h_addr_list[0]) { log("serverrelay: cannot resolve '%s'", host); return; }
        memcpy(&g_sr_srv.sin_addr, he->h_addr_list[0], 4);
    }

    InitializeCriticalSection(&g_sr_outLock);
    InitializeCriticalSection(&g_sr_inLock);
    InitializeCriticalSection(&g_sr_tblLock);
    InitializeCriticalSection(&g_sr_ringLock);   // S1 send ring (docs §9 S1)
    g_sr_wake = CreateEvent(NULL, FALSE, FALSE, NULL);

    // hooktramp patches the entry itself (5-byte jmp) and returns the scratch
    // that replays the stolen prologue. A refused prologue means that seam
    // stays off.
    g_sr_tramp_getdplay = hooktramp_install(0x00433C00, sr_gdm_hook, 5);
    if (!g_sr_tramp_getdplay) { log("serverrelay: GetDPLAYMessages trampoline refused"); return; }
    InterlockedExchange(&g_sr_inject_ok, 1);

    g_sr_tramp_sal = hooktramp_install(0x00447920, sr_sal_hook, 6);
    if (!g_sr_tramp_sal) log("serverrelay: SetActualLatency trampoline refused (RTT substitution off)");

    // H4: the StoreForResend ENTRY (the address network.cpp's own network12
    // hook occupied - now commented out in network.cpp). S3: the wrapper
    // skips network12 for sim types - the store keeps aux frames only.
    setHook((void*)0x00438B00, sr_sfr_hook);
    // NOTE: StoreForResend returns int - the wrapper is int and returns
    // network12's EAX on the aux path, a fixed success value on the sim
    // skip (void-over-int was the same latent bug class as startGame's).

    // H5/H6/H7: comm-handler player-table events -> lobby lifecycle.
    // Addresses from the verified IDB function table (idb_functions.h).
    g_sr_tramp_up = hooktramp_install(0x0043D160, sr_up_hook, 5);
    if (!g_sr_tramp_up) log("serverrelay: UpdatePlayer trampoline refused (lobby add events off)");
    g_sr_tramp_ip = hooktramp_install(0x0043B9D0, sr_ip_hook, 5);
    if (!g_sr_tramp_ip) log("serverrelay: InitializePlayers trampoline refused (roster reset events off)");
    g_sr_tramp_ddp = hooktramp_install(0x004369E0, sr_ddp_hook, 5);
    if (!g_sr_tramp_ddp) log("serverrelay: DropDeadPlayer trampoline refused (roster removal events off)");
    g_sr_tramp_sc = hooktramp_install(0x0051B080, sr_sc_hook, 5);
    if (!g_sr_tramp_sc) log("serverrelay: showCountdown trampoline refused (countdown tracking off)");

    // R-seams: the RESEND recovery machinery observability (see the R-seam
    // block above for the ground truth - network.cpp replaces the vanilla
    // GTD recovery functions, so these two live seams are what exists).
    // R1 steals 10 bytes: 'mov eax,[esp+0Ch]' (4) + 'sub esp,3A4h' (6) - the
    // only complete-instruction boundary at >=5 bytes; both opcodes are in
    // hooktramp's verified set. Pure pass-through trace - a refusal only
    // costs the trace lines, never behavior.
    g_sr_tramp_rx = hooktramp_install(0x004340D0, sr_rx_hook, 10);
    if (!g_sr_tramp_rx)
        log("serverrelay: PreprocessMessages trampoline refused (rx delivery traces off)");
    // R2: the RX-'X' resend-reply call site (H4-style setHookCall; vanilla
    // E8 bytes verified in .lst, executed via network2's stub jump). The
    // entry itself (0x004391F0) stays network14's - the wrapper calls the
    // IDB pointer, which routes into the reimplementation.
    setHookCall((void*)0x00435342, sr_txrpl_hook);

    // H10: countdown lifecycle via showCountdown - LOCK on the ticks
    // (10/5/1), UNLOCK on the 666 cancel marker. The startGame hook was
    // abandoned: its trampoline corrupted the stack (see git history).
    //
    //
    // NOTE: PackPlayersDown is deliberately NOT hooked. Its renumbering is
    // fully absorbed by the design: the room key (first roster DPID) only
    // changes if the host leaves (which destroys the lobby), expectedHumans
    // is invariant under packing (entries move down, the nonzero-DPID count
    // doesn't), server member ids are frozen, and injects resolve by DPID
    // which the engine re-resolves after packing. Verified in-engine: pregame
    // quit triggering packing, match launched and ran (2026-12-20 09:4x).

    // H1: repoint the 'mov eax, DPInterface' immediate at our __stdcall hook
    // (opcode A1 at 0x00439872 stays), then turn the 3-byte vtable call into
    // 'call eax; nop'. network.cpp's writeByte at 0x00439880 (flags=1) and its
    // hooks at 0x004398A8/0x00439986 don't overlap either patch.
    writeDword(SR_COMMOUT_EAX_IMM, (DWORD)&sr_send_hook_addr);
    const uint8_t callEax[3] = { 0xFF, 0xD0, 0x90 };
    writeData(SR_COMMOUT_CALL, callEax, sizeof callEax);

    // S4+S5 H-1 (docs §9): CommOut's local '>' AddItem call site - suppressed
    // in stream mode (the server's echo is the originator's only execution);
    // passes through to the real AddItem in vanilla mode. setHookCall swaps
    // the 5-byte call; the wrapper's __fastcall(thisp, edx, +7 stack args)
    // matches the original call's stack layout exactly.
    setHookCall((void*)SR_CMDADD_CALL, sr_h1_hook);

    // S4+S5 H-D (docs §9): EvaluatePlayerMessage's 'D' case entry - the grant
    // interpreter in stream mode, the vanilla announce handler otherwise.
    // writeData lays 'jmp rel32; nop' over the 6-byte StartedSavingTurn load
    // (0x00435781..86); the naked hook replays it on the vanilla path and
    // exits via the case's own return-1 label in stream mode. No overlap with
    // setRGECommunicationsSpeedHooks (0x0043589E+) or the DoCycle seams.
    {
        uint8_t jmpPatch[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
        DWORD rel = (DWORD)((uint8_t*)&sr_grant_hook) - SR_DCASE_ENTRY - 5;
        memcpy(jmpPatch + 1, &rel, 4);
        writeData(SR_DCASE_ENTRY, jmpPatch, sizeof jmpPatch);
        // bring-up probe: verify the steal actually landed (a silent
        // writeData failure here leaves the vanilla 'D' case live - in
        // stream mode that parks the gate forever with zero diagnostics)
        uint8_t verify[6];
        memcpy(verify, (const void*)SR_DCASE_ENTRY, sizeof verify);
        log("serverrelay: H-D patch @ 00435781: %02X %02X %02X %02X %02X %02X "
            "(hook @ %08X, expect E9 rel32 90)",
            verify[0], verify[1], verify[2], verify[3], verify[4], verify[5],
            (unsigned)(DWORD)(uint8_t*)&sr_grant_hook);
    }

    log("serverrelay: stream mode intent %s (EFPATCH_STREAM_TURNS; arms only on "
        "a stream-capable server + first in-game divert)",
        g_sr_streamEnv ? "ON" : "off (vanilla A/B)");

    g_sr_thread = sr_create_thread(sr_thread_proc);
    g_sr_watchdog = sr_create_thread(sr_watchdog_proc);
    log("serverrelay: installed (server %s:%d; connects on lobby entry)", host, port);
}
