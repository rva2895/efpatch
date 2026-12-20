/* server/protocol.h - shim<->server wire protocol (shared client/server).
 *
 * Datagram: [u32 magic][u32 token][u8 type][u8 aux][u16 len][payload..]
 *   token      : per-client session secret issued in WELCOME; 0 only for HELLO.
 *   aux        : originSlot for DATA; slot for DROPPED; version for HEARTBEAT.
 *   len        : payload length in bytes; payload must not exceed SR_MAX_PAYLOAD.
 *
 * Both ends are little-endian (game client is x86, server x86-64); all fields
 * are read/written byte-wise, no struct mapping over the wire.
 */
#ifndef SR_PROTOCOL_H
#define SR_PROTOCOL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SR_PROTO_VERSION 1
#define SR_MAGIC         0x53524742u   /* 'SRGB' */
#define SR_MAX_SLOTS     8
#define SR_MAX_PAYLOAD   1100          /* divert guard: see docs §9 (survey max 852) */
#define SR_HEADER_LEN    12

enum {
    SR_T_HELLO     = 1,  /* C->S  host only: create-or-join. payload: u32 roomKey, u32 selfDPID,
                               u16 expectedHumans, u8 flags(bit0=host), u8 pad                    */
    SR_T_WELCOME   = 2,  /* S->C  aux=memberId                payload: token,grant,rtt (u32x3)    */
    SR_T_DATA      = 3,  /* both  aux=originMemberId          payload: game wire message          */
    SR_T_HEARTBEAT = 4,  /* S->C  aux=proto version           payload: rtt,grant (u32x2)          */
    SR_T_KEEPALIVE = 5,  /* C->S  aux=0                       len=0                               */
    SR_T_PROBE     = 6,  /* S->C  aux=0                       payload: tSent (u32)                */
    SR_T_PONG      = 7,  /* C->S  aux=0                       payload: tSent (u32)                */
    SR_T_DROPPED   = 8,  /* S->C  aux=memberId                len=0                               */
    SR_T_BYE       = 9,  /* C->S  aux=memberId                len=0; client left the DP lobby     */
    SR_T_FIND      = 10, /* C->S  joiner only: join existing room, never create. payload: as HELLO */
    SR_T_NOROOM    = 11, /* S->C  len=0: requested room does not exist here (keep FINDing)        */
    SR_T_REDIRECT  = 12, /* S->C  payload: u32 roomKey, u32 ip, u16 port, u32 epoch (tombstone)   */
    SR_T_RELOCATE  = 13, /* S->C  payload: u32 roomKey, u32 ip, u16 port, u32 epoch               */
    SR_T_ROOM_CLOSED = 14,/* S->C  len=0: host left the lobby; room dissolved                     */
    SR_T_LOCK      = 15, /* C->S  payload: u32 roomKey (countdown started; decisions frozen)      */
    SR_T_UNLOCK    = 16, /* C->S  payload: u32 roomKey (countdown cancelled)                      */
    SR_T_SLOTTABLE = 17, /* S->C  payload: u8 n, n x {u8 memberId, u32 dpid} (membership change)  */
    SR_T_FLEET     = 18, /* S->C  payload: u8 n, n x {u32 ip, u16 port} (relay peers)             */
    SR_T_PING      = 19, /* C->S  payload: u32 tSent (stateless fleet probe; peer replies PONG)   */
    SR_T_REPORT    = 20  /* C->S  payload: u32 roomKey, u8 n, n x {u32 ip, u16 port, u32 rtt}     */
};

static inline uint16_t sr_le16(uint16_t v) { return v; }              /* LE host: identity */
static inline uint32_t sr_le32(uint32_t v) { return v; }

/* Build a datagram into out[]. Returns total datagram length, or 0 if it
 * does not fit. payload may be NULL when len == 0. */
static inline uint32_t sr_build(uint8_t* out, uint32_t cap, uint32_t token,
                                uint8_t type, uint8_t aux,
                                const uint8_t* payload, uint16_t len)
{
    uint32_t total = SR_HEADER_LEN + len;
    if (len > SR_MAX_PAYLOAD || total > cap) return 0;
    out[0] = (uint8_t)(SR_MAGIC & 0xFF);        out[1] = (uint8_t)((SR_MAGIC >> 8) & 0xFF);
    out[2] = (uint8_t)((SR_MAGIC >> 16) & 0xFF); out[3] = (uint8_t)((SR_MAGIC >> 24) & 0xFF);
    out[4] = (uint8_t)(token & 0xFF);           out[5] = (uint8_t)((token >> 8) & 0xFF);
    out[6] = (uint8_t)((token >> 16) & 0xFF);   out[7] = (uint8_t)((token >> 24) & 0xFF);
    out[8] = type;
    out[9] = aux;
    out[10] = (uint8_t)(len & 0xFF);
    out[11] = (uint8_t)((len >> 8) & 0xFF);
    if (len && payload) for (uint16_t i = 0; i < len; ++i) out[SR_HEADER_LEN + i] = payload[i];
    return total;
}

/* Parse a datagram. Returns 0 on failure; otherwise fills the out-params and
 * returns the payload length (payload points into the datagram buffer). */
static inline uint16_t sr_parse(const uint8_t* d, uint32_t dlen, uint32_t* token,
                                uint8_t* type, uint8_t* aux, const uint8_t** payload)
{
    if (dlen < SR_HEADER_LEN) return 0;
    uint32_t magic = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
    if (magic != SR_MAGIC) return 0;
    uint16_t len = (uint16_t)(d[10] | ((uint16_t)d[11] << 8));
    if (SR_HEADER_LEN + (uint32_t)len > dlen) return 0;
    *token = (uint32_t)d[4] | ((uint32_t)d[5] << 8) | ((uint32_t)d[6] << 16) | ((uint32_t)d[7] << 24);
    *type = d[8];
    *aux = d[9];
    *payload = d + SR_HEADER_LEN;
    return len;
}

#ifdef __cplusplus
}
#endif
#endif /* SR_PROTOCOL_H */
