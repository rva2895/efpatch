/* efserver - standalone UDP relay/scheduler for the SW:GB server-relay layer.
 *
 * Stage 1 scope (docs/server-relay-design.md §5, §6):
 *   - concurrent lobby rooms (key = 16-byte room key from HELLO, the DP
 *     session instance GUID), up to SR_MAX_SLOTS human members each
 *   - WELCOME on HELLO (slot + session token + grant, scoped to the room)
 *   - DATA fan-out to the room's other members (origin excluded)
 *   - RTT probing (PROBE/PONG) + HEARTBEAT carry (rtt, grant)
 *   - keepalive timeout -> room DROPPED broadcast; empty rooms freed after
 *     SR_ROOM_IDLE_MS
 *   - BYE: client-driven leave (lobby exited)
 *
 * Stage 3 additions (scheduler, NACK + replay window) are layered on this
 * same loop; see docs §8.
 *
 * Build: make   (Linux, no dependencies beyond libc)
 * Run:   ./efserver [port]     (default 4380/udp)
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
#define SR_HEARTBEAT_MS         1000u
#define SR_PROBE_MS             2000u
#define SR_TICK_MS              100u
#define SR_MAX_ROOMS            16u
#define SR_ROOM_IDLE_MS         20000u   /* empty-room GC (timeout flushes first) */

typedef struct {
    int used;
    uint8_t slot;
    uint32_t token;
    struct sockaddr_in addr;
    uint64_t last_seen;    /* ms, monotonic */
    uint64_t last_heartbeat;
    uint64_t last_probe;
    uint32_t rtt;          /* last measured RTT (ms) */
    int have_rtt;
} Member;

/* One concurrent lobby. Key = the 16-byte room key from HELLO (the DP
 * session instance GUID the engine stores in the comm handler), so every
 * member of one lobby lands in the same room and concurrent lobbies never
 * mix. Empty rooms are freed after SR_ROOM_IDLE_MS. */
typedef struct {
    int used;
    uint8_t key[16];
    Member members[SR_MAX_SLOTS + 1];   /* index 1..SR_MAX_SLOTS */
    uint64_t last_activity;
} Room;

static Room g_rooms[SR_MAX_ROOMS];
static int g_sock = -1;
static volatile sig_atomic_t g_stop = 0;
static uint16_t g_port = 4380;
static int g_verbose = 1;                    /* 0 quiet, 1 session events, 2 + per-frame */
static uint32_t g_grant = 2;                 /* stage-2 lever: per-client pipeline grant */
static uint32_t g_data_relayed = 0;
static int g_room_count = 0;                 /* rooms with at least one member */
static int g_member_count = 0;               /* members across all rooms */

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

static void send_to(const Room* r, const Member* m, uint8_t type, uint8_t aux,
                    const uint8_t* payload, uint16_t len)
{
    (void)r;
    uint8_t buf[SR_HEADER_LEN + SR_MAX_PAYLOAD];
    uint32_t n = sr_build(buf, sizeof buf, m->token, type, aux, payload, len);
    if (!n) return;
    ssize_t rc = sendto(g_sock, buf, n, 0, (const struct sockaddr*)&m->addr, sizeof m->addr);
    if (rc < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
        logf_ts("sendto slot %u failed: %s", m->slot, strerror(errno));
}

static void broadcast(const Room* r, uint8_t type, uint8_t aux,
                      const uint8_t* payload, uint16_t len, uint8_t except_slot)
{
    for (int i = 1; i <= SR_MAX_SLOTS; ++i)
        if (r->members[i].used && r->members[i].slot != except_slot)
            send_to(r, &r->members[i], type, aux, payload, len);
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

static Room* room_by_key(const uint8_t* key, int* created)
{
    Room* free_room = NULL;
    for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri) {
        Room* r = &g_rooms[ri];
        if (!r->used) { if (!free_room) free_room = r; continue; }
        if (memcmp(r->key, key, 16) == 0) { if (created) *created = 0; return r; }
    }
    if (!free_room) return NULL;
    memset(free_room, 0, sizeof *free_room);
    free_room->used = 1;
    memcpy(free_room->key, key, 16);
    free_room->last_activity = now_ms();
    if (created) *created = 1;
    return free_room;
}

static uint8_t free_slot(const Room* r)
{
    for (int i = 1; i <= SR_MAX_SLOTS; ++i)
        if (!r->members[i].used) return (uint8_t)i;
    return 0;
}

static void drop_member(Room* r, Member* m, const char* reason)
{
    logf_ts("slot %u dropped (%s) [room %s]", m->slot, reason, room_id(r));
    broadcast(r, SR_T_DROPPED, m->slot, NULL, 0, 0);
    m->used = 0;
    m->token = 0;
    m->rtt = 0;
    m->have_rtt = 0;
}

static uint32_t rand32(void)
{
    static int seeded = 0;
    if (!seeded) { srand((unsigned)(time(NULL) ^ getpid())); seeded = 1; }
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ (uint32_t)now_ms();
}

static void handle(uint8_t* d, uint32_t dlen, const struct sockaddr_in* from)
{
    uint32_t token = 0; uint8_t type = 0, aux = 0; const uint8_t* payload = NULL;
    uint16_t len = sr_parse(d, dlen, &token, &type, &aux, &payload);

    switch (type)
    {
    case SR_T_HELLO: {
        if (token != 0) return;        /* re-HELLO from a known address: re-issue WELCOME (re-ack) */
        /* room key = first 16 payload bytes (all-zero payload = legacy default room) */
        uint8_t key[16] = { 0 };
        if (len >= 16) memcpy(key, payload, 16);
        int created = 0;
        Room* r = room_by_key(key, &created);
        if (!r) { logf_ts("HELLO from %s:%u refused: room table full", inet_ntoa(from->sin_addr), ntohs(from->sin_port)); return; }
        r->last_activity = now_ms();
        if (created && g_verbose >= 1)
            logf_ts("room %s created", room_id(r));
        for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
            Member* m = &r->members[i];
            if (m->used &&
                m->addr.sin_addr.s_addr == from->sin_addr.s_addr &&
                m->addr.sin_port == from->sin_port)
            {
                m->last_seen = now_ms();
                if (g_verbose >= 2)
                    logf_ts("re-HELLO slot %u room %s (re-ack)", m->slot, room_id(r));
                uint8_t pl[12];
                uint32_t t = m->token;
                memcpy(pl + 0, &t, 4); memcpy(pl + 4, &g_grant, 4); memcpy(pl + 8, &m->rtt, 4);
                send_to(r, m, SR_T_WELCOME, m->slot, pl, 12);
                return;
            }
        }
        uint8_t slot = free_slot(r);
        if (!slot) { logf_ts("HELLO from %s:%u refused: room %s full", inet_ntoa(from->sin_addr), ntohs(from->sin_port), room_id(r)); return; }
        Member* m = &r->members[slot];
        memset(m, 0, sizeof *m);
        m->used = 1;
        m->slot = slot;
        m->token = rand32();
        m->addr = *from;
        m->last_seen = m->last_heartbeat = m->last_probe = now_ms();
        uint8_t pl[12];
        uint32_t t = m->token;
        memcpy(pl + 0, &t, 4); memcpy(pl + 4, &g_grant, 4); memcpy(pl + 8, &m->rtt, 4);
        send_to(r, m, SR_T_WELCOME, slot, pl, 12);
        logf_ts("slot %u joined room %s (%s:%u) token=%08X",
                slot, room_id(r), inet_ntoa(from->sin_addr), ntohs(from->sin_port), t);
        return;
    }

    case SR_T_DATA: {
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m) {
            if (g_verbose >= 1)
                logf_ts("DATA from unknown token %08X (len %u)", token, len);
            return;
        }
        if (aux != m->slot || len == 0) return;
        m->last_seen = now_ms();
        r->last_activity = now_ms();
        if (g_verbose >= 2)
            logf_ts("DATA slot %u -> room %s (len %u, type0 %02X)",
                    m->slot, room_id(r), len, (unsigned)payload[0] & 0xFF);
        ++g_data_relayed;
        broadcast(r, SR_T_DATA, m->slot, payload, len, m->slot);
        return;
    }

    case SR_T_KEEPALIVE: {
        Member* m = member_by_token(token, NULL);
        if (m) m->last_seen = now_ms();
        return;
    }

    case SR_T_PONG: {
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (!m || len != 4) return;
        uint32_t tSent;
        memcpy(&tSent, payload, 4);
        uint64_t now = now_ms();
        uint64_t sent = tSent;
        uint64_t diff = (now > sent) ? (now - sent) : 0;
        if (diff > 60000) diff = 60000;
        m->rtt = (uint32_t)diff;
        m->have_rtt = 1;
        m->last_seen = now;
        r->last_activity = now;
        if (g_verbose >= 2)
            logf_ts("PONG slot %u rtt %u ms", m->slot, m->rtt);
        return;
    }

    case SR_T_BYE: {
        Room* r = NULL;
        Member* m = member_by_token(token, &r);
        if (m) drop_member(r, m, "BYE");
        return;
    }

    default:
        return;
    }
}

static void tick(void)
{
    uint64_t now = now_ms();
    int members = 0, rooms = 0;
    for (unsigned ri = 0; ri < SR_MAX_ROOMS; ++ri) {
        Room* r = &g_rooms[ri];
        if (!r->used) continue;
        int room_members = 0;
        for (int i = 1; i <= SR_MAX_SLOTS; ++i) {
            Member* m = &r->members[i];
            if (!m->used) continue;
            room_members++;
            if (now - m->last_seen > SR_KEEPALIVE_TIMEOUT_MS) { drop_member(r, m, "timeout"); continue; }
            if (now - m->last_heartbeat >= SR_HEARTBEAT_MS) {
                m->last_heartbeat = now;
                uint8_t pl[8];
                memcpy(pl + 0, &m->rtt, 4);
                memcpy(pl + 4, &g_grant, 4);
                send_to(r, m, SR_T_HEARTBEAT, SR_PROTO_VERSION, pl, 8);
                if (g_verbose >= 2)
                    logf_ts("HEARTBEAT slot %u (rtt %u, grant %u)", m->slot, m->rtt, g_grant);
            }
            if (now - m->last_probe >= SR_PROBE_MS) {
                m->last_probe = now;
                uint32_t t = (uint32_t)now;
                send_to(r, m, SR_T_PROBE, 0, (uint8_t*)&t, 4);
            }
        }
        members += room_members;
        if (room_members) rooms++;
        else if (now - r->last_activity > SR_ROOM_IDLE_MS) {
            logf_ts("room %s idle, freeing", room_id(r));
            r->used = 0;
        }
    }
    g_room_count = rooms;
    g_member_count = members;
}

static void on_stop(int sig) { (void)sig; g_stop = 1; }

int main(int argc, char** argv)
{
    if (argc > 1) g_port = (uint16_t)atoi(argv[1]);
    if (argc > 2) g_verbose = (unsigned)atoi(argv[2]);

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

    uint64_t last_tick = 0;
    uint64_t last_stats = 0;
    logf_ts("efserver listening on udp/%u (grant=%u, verbose=%d)", g_port, g_grant, g_verbose);

    uint8_t buf[SR_HEADER_LEN + SR_MAX_PAYLOAD + 16];
    while (!g_stop) {
        struct sockaddr_in from;
        socklen_t flen = sizeof from;
        ssize_t r = recvfrom(g_sock, buf, sizeof buf, 0, (struct sockaddr*)&from, &flen);
        if (r >= 0) handle(buf, (uint32_t)r, &from);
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
