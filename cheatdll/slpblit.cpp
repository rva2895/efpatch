// slpblit.cpp — context-based reimplementation of the "This is Cool" ASM SLP
// sprite blitter (THIS_COD 0x648000-0x6539D0). The ASM module is hand-written
// assembly and its entire working set lives in module globals (THIS_DAT
// 0x7A4000..0x7A40B8, ~1.9k ds: references), which blocks every
// multithreading plan. This file transcribes the interpreter against a
// BlitContext so two contexts can later blit disjoint row bands
// concurrently (docs/rendering-mt-analysis.md §7).
//
// The transcription source of truth is the IDA listing (battlegrounds_x2.lst);
// every handler below was checked against its listing range. Map:
//
//   ASMDraw_Sprite 0x651BC0          prologue/clamps 0x651BC6-0x651CB7
//     forward row walk + span pick   0x651CC0-0x651DD3
//     fast interpreter entry         0x6523C0 (dispatch off_650440)
//     clipped interpreter entry      0x651E40 slp_command_0x0E (dispatch 0x650400)
//     clipped commands               0x00/04/08/0C -> 0x651EA0 (draw, count=cmd>>2)
//                                    0x01/05/09/0D -> 0x651F40 (skip)
//                                    0x02 -> 0x651EA5 (draw, 12-bit count)
//                                    0x03 -> 0x651F51 (skip, 12-bit count)
//                                    0x06 -> 0x651F80 (player-colour OR)
//                                    0x07 -> 0x652020 (fill, (c&and)|or)
//                                    0x0A -> 0x6520C0 (fill, (c&and)|xform_and)
//                                    0x0B -> 0x652160 (xlate dst pixels)
//                                    0x0E -> 0x651E80 ext -> table 0x650480:
//                                       0x?0 -> continue, 0x?1 -> sub_653100 skip
//                                       0x?2/3 -> primary/alternate xform switch
//                                       0x?4-7 -> special-colour fills
//                                    0x0F -> 0x6526C0 terminator
//     fast commands                  0x652400..0x6526A0 (no span logic)
//     mirror row walk + span pick    0x6526E0-0x6527F1 (Tail Ptrs, Prev links;
//                                    header words swap roles: start=x_end-w1,
//                                    end=x+w2; 0x0E/0x1E roles swap too —
//                                    tables 0x650500/0x650540/0x650580/0x6505C0)
//     mirror clipped commands        0x652C00..0x6530E0
//   sub_653100                       extended skip-extent decoder (+off_651600,
//                                    off_651640)
//   ASMSpecialDraw_Sprite 0x6531E0   occluded-unit replay over a Shape_Clip_Mask
//                                    (ASMSetStaticClipMask 0x6531A0): flat
//                                    {left,right} pair arrays per row, only
//                                    special-colour fills draw, everything else
//                                    skips (sub_653100)
//   Pixel op families (per-byte lanes of 32-bit ops):
//     copy   (0x00..)  dst = (src & color_and) | color_or
//                      non-fog masks are identity => raw copy (loc_648006..)
//     xform  (0x06)    dst = ((src | xform_byte) & and) | or
//                      non-fog => src | xform (loc_6493FD..)
//     fill   (0x07)    value baked by the handler: (c & and) | or (0x652088)
//     fill-x (0x0A)    (c & and) | color_xform_and (0x652525)
//     xlate  (0x0B)    dst = ((Xlate[dst] | or) & and) (loc_64A1BF/64AA3F —
//                      note or-then-and order)
//   Fog/shadow: Draw_Flag bit0 resets the masks per row from
//   shadowing_and/or[row&3] (0x651CF7) with
//   color_xform_and = (color_xform & and) | or; non-fog rows set identity
//   masks once (0x651C75). color_xform = primary per row (0x651CE2); cmds
//   0x2E/0x3E switch it to primary/alternate mid-row.
//
// Known intentional divergences (everything else is bit-faithful):
//   1. The ASM's int3 traps on unreachable extended encodings (nested skips
//      0x?E with high nibble 0/1 or 8..15 inside sub_653100, and ext high
//      nibble 8..15) are implemented as benign no-ops / extent 0.
//   2. Clipped 0x2E/0x3E keep the current interpreter mode. The shipped ASM
//      has int3 in the clipped forward/mirror variants and the mirror ones
//      jump into the *fast* interpreter with a coordinate in the pointer
//      register — corrupting memory if ever executed. Real SLP data never
//      carries these (the A/B harness proves it on live data).
//   3. Nothing else. BLIT_MODE_AB diffs every blit against the ASM original
//      live; any other divergence would show up there.
//
// ---------------------------------------------------------------------------
// ORIGINAL MEMORY-SAFETY BUGS (enumerated; verified against the listing and
// by differential harness experiments — see tests/slpdiff + docs §7.7).
//
// BUG 1 — clipped 0x1E handler corrupts the destination base for the rest of
//         the row.  slp_command_0x1E (THIS_COD 0x652300) runs
//         `call sub_653100; add edi, ecx; jmp slp_command_0x0E`. At that
//         point edi is a *stream-relative offset* (the loop head
//         slp_command_0x0E 0x651E40 does `sub edi, ds:dword_7A4020` on every
//         command read), so `add edi, ecx` is fine — but the jump lands on
//         the loop head, which stores that OFFSET into dword_7A4054 (0x651E48)
//         — the variable every other clipped handler loads as the dst
//         *pointer* (`mov edi, ds:dword_7A4054`). Forward 0x0E does it too
//         (slp_draw_extended_commands[0] IS the loop head, entered with the
//         offset), and the mirror clipped interpreter is equally broken with
//         the roles swapped: 0x0E via loc_653060 (`call sub_653100;
//         sub edi, ecx; jmp loc_652BA0`) and 0x1E via off_650580[1] = the
//         mirror loop head itself. From the trigger onward the row's
//         destination math is garbage:
//           - draws compare a garbage run_end against the span and take the
//             skip-rest path => the rest of the row silently draws nothing
//             (the vanilla game's visible symptom: rows with long skips lose
//             their tail whenever the sprite is rendered clipped, e.g. behind
//             fog/occluder spans);
//           - if garbage edi ever passes the span test, the left-clip
//             computes eax = span_left - garbage_edi (~+2GB) and does
//             `add esi, eax` => esi lands megabytes past the stream => wild
//             reads, C0000005 at 0x651E4E (reproduced);
//           - dst-side writes through the same garbage base would land
//             outside the surface row (heap corruption).
//         The FAST 0x1E handlers (forward 0x652640, mirror loc_652A80) are
//         correct: there edi is a pointer.
//         Triggered by perfectly valid streams: any row containing the long-
//         skip command 0x1E that renders clipped. NOTE (corpus analyzer,
//         tests/slpdiff/analyze_bug1.ps1): the shipped archives carry NO
//         0x0E/0x1E rows at all (73 files / 2542 frames / 130,567 drawn
//         rows, 100% exact extent coverage), so this is latent for shipped
//         data and fires on custom/EP art only. The ctx keeps the
//         transcribed *intent* (advance dst by the skip extent, continue
//         drawing), i.e. it renders what the sprite author encoded — an
//         intentional divergence from the original's broken behavior.
//
// BUG 2 — no destination bounds anywhere. Neither the fast nor the clipped
//         interpreter clamps writes to the surface row: command counts are
//         trusted and the mirror walk starts at end_x going left, so a
//         cleanly-decoding stream with a run that exceeds the row extent
//         (or any 12-bit count blow-up) writes past the row block — forwards
//         into the next heap block, mirror-wise *before* the row base
//         (reproduced: a single mis-decoded draw-45 corrupted the heap and
//         crashed the process at the next allocation). Valid game data stays
//         inside the extent, so this fires only on geometry-violating or
//         mis-decoded streams — exactly when it hurts most.
//
// BUG 3 — the stream walk has no end bound. Rows terminate only on the 0x0F
//         command; a stream that undershoots its terminator (malformed, or
//         desynced by BUG 1/2) is walked past the sprite blob into adjacent
//         heap, decoding arbitrary bytes as commands (incl. int3 traps and
//         12-bit counts up to 4095 that throw the walk thousands of bytes
//         further). Reproduced: interpreter faults at 0x651E4E (`mov al,[esi]`)
//         reading unmapped memory.
//
// BUG 4 — the spec-pass pair walkers stop only on their sentinels (negative
//         left for the find walks, the 0x4C4B400 marker for the fill walks);
//         a Shape_Clip_Mask missing its marker walks the fill into adjacent
//         heap. Not guarded (the real mask format always carries the marker;
//         bounding it would need the mask's NodeCount semantics verified).
//
// Graceful workaround option (bounds_guard): clamps all destination writes to
// [Min_Span_Px, Max_Span_Px] and bounds each row's stream walk at the next
// row's stream offset (last row: an extent-derived slack). On well-formed
// data every guard predicate is a tautology, so output is bit-identical to
// the unguarded ctx and to the original; on degenerate data the row simply
// stops instead of corrupting the heap. Enable via EFPATCH_SLPBLIT_GUARD=1 or
// /slpblit guard on. Band-parallel workers should always run guarded.

#include "stdafx.h"

#include <Windows.h>
#include <intrin.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <algorithm>
#include <vector>

#include "slpblit.h"
#include "bandpool.h"

namespace slpblit {

namespace {

// ---------------------------------------------------------------------------
// ASM blitter globals (THIS_DAT) — the snapshot source for the context.

constexpr std::uintptr_t kGBufferLinePtrs = 0x7A4000;
constexpr std::uintptr_t kGSpanHead = 0x7A4004;
constexpr std::uintptr_t kGSpanTail = 0x7A4008;
constexpr std::uintptr_t kGXlateTable = 0x7A401C;
constexpr std::uintptr_t kGColorXform = 0x7A4040;
constexpr std::uintptr_t kGPrimaryXform = 0x7A4058;
constexpr std::uintptr_t kGAlternateXform = 0x7A405C;
constexpr std::uintptr_t kGShadowingAnd = 0x7A4060;   // [4]
constexpr std::uintptr_t kGShadowingOr = 0x7A4070;    // [4]
constexpr std::uintptr_t kGMinLine = 0x7A4080;
constexpr std::uintptr_t kGMaxLine = 0x7A4084;
constexpr std::uintptr_t kGMinSpanPx = 0x7A4088;
constexpr std::uintptr_t kGMaxSpanPx = 0x7A408C;
constexpr std::uintptr_t kGSpecial1 = 0x7A4094;
constexpr std::uintptr_t kGSpecial2 = 0x7A4098;
constexpr std::uintptr_t kGSpecialEnabled = 0x7A409C;
constexpr std::uintptr_t kGClipMask = 0x7A40A0;
constexpr std::uintptr_t kGDrawX = 0x7A40A4;
constexpr std::uintptr_t kGDrawY = 0x7A40A8;
constexpr std::uintptr_t kGStaticClipMask = 0x7A40AC;
constexpr std::uintptr_t kGLineList = 0x7A40B0;

template <typename T>
T ReadGlobal(const std::uintptr_t address) {
    return *reinterpret_cast<const T*>(address);
}

// --- logging (same pattern as rendertiming.cpp) ---
char g_logPath[MAX_PATH] = {};

void Log(const char* message) {
    OutputDebugStringA(message);
    if (!g_logPath[0]) return;
    HANDLE file = CreateFileA(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, message, static_cast<DWORD>(strlen(message)), &written, nullptr);
    CloseHandle(file);
}

void SetLogPath(HMODULE module) {
    const DWORD length = GetModuleFileNameA(module, g_logPath, MAX_PATH);
    if (!length || length >= MAX_PATH) { g_logPath[0] = '\0'; return; }
    char* name = g_logPath + length;
    while (name != g_logPath && name[-1] != '\\' && name[-1] != '/') --name;
    lstrcpyA(name, "gb-slpblit.log");
}

// --- mode & counters (all access on the render thread) ---
// DEFAULTS since 2026-12-14: the ctx blitter through the OPT implementation —
// validated bit-exact against the ASM (corpus truth matrix + CLIP + live
// A/B/refab/SVER gates) and measured faster (opt/ref ~0.85 in the bench).
// EFPATCH_SLPBLIT=asm|ab|refab and EFPATCH_SLPBLIT_IMPL=ref still override;
// /slpblit toggles at runtime.
BlitMode g_mode = BLIT_MODE_CTX;

// Implementation selection inside CTX mode: 0 = REF (the reference validated
// bit-exact against the ASM), 1 = OPT (the optimized copy; byte-identical by
// construction until an optimization lands, enforced by refab mode).
int g_impl = 1;   // opt (the shipped default)

// Graceful bounds guard (see "original memory-safety bugs" in the header).
int g_bounds_guard = 0;

#ifdef EFPATCH_RENDER_TIMING
// Periodic-report tickers (render thread): draw-call counts per report
// window. TIMING INSTRUMENTATION - gates out with the measurement layer
// (MaybePeriodicReport and its draw-count rows below).
uint64_t g_drawCalls = 0;
uint64_t g_specCalls = 0;
// worker-side counters of the same tickers (rendertiming-style per-slot rows;
// merged by the report on the render thread)
uint64_t g_slotDrawCalls[bandpool::kMaxWorkers] = {};
uint64_t g_slotSpecCalls[bandpool::kMaxWorkers] = {};
#endif

#ifdef EFPATCH_RENDER_VERIFY
uint64_t g_abCalls = 0;
uint64_t g_abMismatches = 0;
int g_abLastRow = -1;
int g_abLastCol = -1;
int g_abDumps = 0;            // cap on before/asm/ctx tile dumps

uint64_t g_refabCalls = 0;
uint64_t g_refabMismatches = 0;
int g_refabLastRow = -1;
int g_refabLastCol = -1;
int g_refabDumps = 0;         // cap on before/ref/opt tile dumps

// ---------------------------------------------------------------------------
// [P1-VERIFY] per-draw band-replay verification — the exact P1 band-worker
// semantics applied to each real draw call of the live frame:
//   1. pre-snapshot the draw's dst row slice
//   2. execute the vanilla path
//   3. post-snapshot
//   4. replay the draw through CtxDraw_SpriteOpt with the journaled context
//      (full rows): must equal the vanilla post-slice — per-draw ctx-vs-asm
//   5. replay again with Min_Line/Max_Line clipped to each band (the P1
//      band-worker shape: every band replays the whole sequence drawing only
//      its rows): each band's rows must equal the vanilla post-slice rows
// The frame is left in the vanilla state. Works regardless of dst-surface
// switches between calls (each draw is verified against its own slices).
struct VerifyEntry {
    BlitContext ctx;              // the globals snapshot at call time
    const void* slp;
    int x, y, w, h, data_off, outline_off, fog;
    int slice_rows, slice_xw;
    std::vector<uint8_t> pre, post;
};
constexpr int kVerifyDraws = 300;
bool g_verifyArmed = false;
int g_verifyCount = 0;
int g_verifyFullDiffs = 0, g_verifyBandDiffs = 0, g_verifyBandChecked = 0;
int g_verifyDrawsDone = 0;
VerifyEntry g_vEntry;
#endif   // EFPATCH_RENDER_VERIFY - the verification subsystem compiles out

// ---------------------------------------------------------------------------
// Timing (QPC — the same source as rendertiming.cpp; raw rdtsc is not
// reliable under frequency scaling / core migration). Per-call accumulators
// per timed path; in refab the REF and OPT blits are timed separately within
// the same call (paired samples: same sprite, same masks, same cache state),
// and a ring of opt/ref cycle ratios feeds the median/p95 in the stats dump.
//
// NOTE: the per-run pixel-mix counters (PixStats/g_pix) were REMOVED
// 2026-12-13: the codegen audit showed they cost ~18-22 memory RMWs per run
// (uint64 counters = add+adc pairs; the opaque memcpy/memset calls force the
// compiler to commit the global increments per run — no register hoisting)
// ≈ 2/3 of the short-run per-run cost. They served their purpose (the pixel
// mix and run-length distribution that drove opt-1/opt-2 are recorded in
// docs §7.6.1); re-add behind a diagnostic knob if profiling is ever needed
// again — the bench harness measures timing without them.
#ifdef EFPATCH_RENDER_TIMING
double g_countsPerMs = 0.0;

enum TimeSlot {
    T_ASM = 0,        // vanilla blit (AB mode's asm call + asm mode)
    T_CTXREF,         // CTX mode through the reference implementation
    T_CTXOPT,         // CTX mode through the optimized implementation
    T_AB_ASM,         // AB mode's asm call
    T_AB_CTX,         // AB mode's ctx call
    T_REFAB_REF,      // refab's reference call
    T_REFAB_OPT,      // refab's optimized call
    T_AB_COPIES,      // AB mode's region copies + restore + diff
    T_REFAB_COPIES,   // refab's region copies + restore + diff
    T_SLOTS
};

struct TimeAcc {
    std::uint64_t counts = 0;     // QPC counts accumulated
    std::uint64_t calls = 0;
    std::uint64_t max_counts = 0;
};
TimeAcc g_time[T_SLOTS];

// Per-pool-worker timing rows (see bandpool::this_thread_slot). Band workers
// that route through the dispatchers accumulate into their own row; the
// consumer (write_stats, render thread — every worker is parked behind the
// frame's join barrier at that point) merges the rows into g_time. Without
// this, the first MT path that dispatches from a worker races the plain
// uint64 accumulators (torn 64-bit RMWs on a 32-bit process included).
TimeAcc g_slotTime[bandpool::kMaxWorkers][T_SLOTS];

TimeAcc& time_acc(const int which) {
    const int slot = bandpool::this_thread_slot();
    return slot >= 0 ? g_slotTime[slot][which] : g_time[which];
}

void merge_slot_time() {
    for (int s = 0; s < bandpool::kMaxWorkers; ++s) {
        for (int i = 0; i < T_SLOTS; ++i) {
            TimeAcc& w = g_slotTime[s][i];
            if (!w.calls) continue;
            TimeAcc& d = g_time[i];
            d.counts += w.counts;
            d.calls += w.calls;
            if (w.max_counts > d.max_counts) d.max_counts = w.max_counts;
            w = TimeAcc{};
        }
    }
}

// opt/ref ratio ring: ratio * 64, saturating (64 = 1.00x). 4096 samples ≈
// the last ~4096 refab calls; median/p95 computed on demand.
constexpr int kRatioRing = 4096;
std::uint16_t g_refabRatio[kRatioRing] = {};
std::uint32_t g_refabRatioIdx = 0;
std::uint64_t g_refabRatioSamples = 0;
#endif   // EFPATCH_RENDER_TIMING - the timing subsystem compiles out

// --- ASM entry points (fallback path) ---
using AsmDrawFn = int(__cdecl*)(const void*, int, int, int, int, int, int, int);
AsmDrawFn const asmdraw_sprite = reinterpret_cast<AsmDrawFn>(0x00651BC0);
AsmDrawFn const asmspecial_draw_sprite = reinterpret_cast<AsmDrawFn>(0x006531E0);

// ---------------------------------------------------------------------------
// Command decode helpers (transcribed from the handlers).

// cmds 0x00/0x04/0x08/0x0C and skip twins: count = bits 7:2 of the byte.
inline int CountShift2(const uint8_t cmd) { return cmd >> 2; }

// cmds 0x02/0x03: 12-bit count = (high nibble << 8) | next byte.
inline int CountLong12(const uint8_t cmd, const uint8_t*& src) {
    return ((cmd >> 4) << 8) | *src++;
}

// cmds 0x06/0x07/0x0A/0x0B: count = high nibble, or the next byte when 0.
inline int CountNibbleOrByte(const uint8_t cmd, const uint8_t*& src) {
    int n = cmd >> 4;
    if (!n) n = *src++;
    return n;
}

// sub_653100 (0x653100): the extent encoded by the byte at src, advancing src
// past the byte and any stream data the encoding references. Used by the
// 0x1E-class skips and by the special pass' skip-everything handler. The ASM's
// int3 tails (nested 0x0E/0x1E and high nibbles 8..15) return extent 0 here —
// documented divergence, the ASM traps there.
int SkipExtent(const uint8_t*& src) {
    const uint8_t c = *src++;
    switch (c & 0xF) {
    case 0x0: case 0x4: case 0x8: case 0xC: {
        const int n = c >> 2;
        src += n;                                   // pixel data is skipped
        return n;
    }
    case 0x1: case 0x5: case 0x9: case 0xD:
        return c >> 2;                              // no stream data
    case 0x2: {
        const int n = ((c >> 4) << 8) | *src++;
        src += n;
        return n;
    }
    case 0x3:
        return ((c >> 4) << 8) | *src++;
    case 0x6: {
        int n = c >> 4;
        if (!n) n = *src++;
        src += n;
        return n;
    }
    case 0x7: case 0xA: {                           // fill: count + colour byte
        int n = c >> 4;
        if (!n) n = *src++;
        ++src;
        return n;
    }
    case 0xB: {
        int n = c >> 4;
        if (!n) n = *src++;
        return n;                                   // xlate has no stream data
    }
    case 0xE:
        switch (c >> 4) {
        case 0x2: case 0x3:                         // loc_653162
            return 0;
        case 0x4: case 0x6:                         // loc_653168
            return 1;
        case 0x5: case 0x7:                         // loc_65316E
            return *src++;
        case 0x8: {                                 // loc_653172
            const int n = *src++;
            src += n;
            return 2 * n - 1;
        }
        default:                                    // int3 tails (byte_65315B/17B)
            return 0;
        }
    case 0xF:                                       // loc_653155
        return 0;
    default:                                        // unreachable
        return 0;
    }
}

// ---------------------------------------------------------------------------
// Pixel operations. `len` pixels; forward writes x..x+len-1, mirror writes the
// run's right edge at x going left with src[0] landing on the rightmost pixel
// (loc_64B792: [edi]=al, [edi-1]=ah, edi -= 2). Values are per-byte lanes of
// the ASM's 32-bit mask ops.
//
// `Opt` selects the implementation instance: Opt == 0 is the REFERENCE
// (validated bit-exact against the ASM 2026-12-13 — do not edit without
// re-running the full slpdiff battery + a refab gameplay session); Opt == 1
// is the optimized copy. OPT OPTIMIZATIONS GO HERE, guarded by
// `if (Opt)` — the refab mode (BLIT_MODE_REFAB) proves byte-identity against
// the reference on every call. Start state: identical to the reference.

enum PixOp {
    OP_COPY = 0,        // dst = (src & and) | or
    OP_XFORM,           // dst = ((src | xform) & and) | or
    OP_FILL,            // dst = (c & and) | or
    OP_FILLX,           // dst = (c & and) | xform_and
    OP_XLATE,           // dst = ((Xlate[dst] | or) & and)
};

struct Masks {
    uint32_t color_and;
    uint32_t color_or;
    uint32_t color_xform_and;
    const uint8_t* xlate;
    // fog mode (Draw_Flag bit 0): selects the ASM's separate mirror chunk
    // families (off_650600/650E00 table halves 0x80+) in Emit
    bool fog;
    // bounds guard: destination clamp (nullptr = unguarded); pointers into
    // the current row, derived from Min/Max_Span_Px
    const uint8_t* dst_lo;
    const uint8_t* dst_hi;
};

// Mirror fog-mode chunk lane tables (measured from the ASM via the slpdiff
// TRUTH matrix — see the note in the Mirror+fog block inside Emit below).
// Index [0] = run length 1, ..., [48] = run length 49?? no: [n-1] = run
// length n; rows are k-order (align 1,2,3,0) — Emit maps with (align+3)&3.
#include "slpdiff_fog_lanes_xform.inc"
#include "slpdiff_fog_lanes_draw.inc"
#include "slpdiff_fog_lanes_xlate.inc"
#include "slpdiff_fog_lanes_fill.inc"
#include "slpdiff_fog_lanes_fillx.inc"

// FORWARD fog-mode chunk lane tables (clean TRUTH capture 2026-12-13,
// analyze_truth_fog_full.py). Rows are TRUE-ALIGN order: [len-1][align][j]
// with align = (dst & 3) at the run start. [len-1] valid for len 1..92;
// the _ext_* tables reconstruct longer runs (same body class = len mod 16,
// head stub + stretched dword loop + tail stub). OP_XLATE reuses the DRAW
// tables (shape-clone bodies, see the forward+fog block in Emit).
#include "slpdiff_fwd_fog_lanes_xform.inc"
#include "slpdiff_fwd_fog_lanes_draw.inc"
#include "slpdiff_fwd_fog_lanes_fill.inc"
#include "slpdiff_fwd_fog_lanes_fillx.inc"

// ---------------------------------------------------------------------------
// OPT fast-path try (Opt only, never compiled into the reference path):
// handles the overwhelming majority of runs — non-fog copy/fill/fillx —
// INLINE at the interpreter call sites, so short runs (76% are 1-7 px)
// skip the Emit call, the fog table machinery and the generic loop's
// per-pixel mask arithmetic entirely. Non-fog masks are identity:
//   copy  = raw copy          (loc_648006..)
//   fill  = constant byte     ((c & FF) | 0)
//   fillx = constant byte when the xform dword's bytes are uniform
//           ((c & FF) | xa_byte; live cxform 10101010 always uniform)
// Guarded runs (m.dst_lo) and everything else fall through to Emit.
// Inner loops step by dword where the value allows; memcpy/memset for
// long runs. Mirror descends (src[0] = rightmost pixel).
template <bool Mirror>
__forceinline bool EmitTryFast(uint8_t* const row_base, const int x,
                               const uint8_t* src, const int len,
                               const PixOp op, const uint32_t fill, const Masks& m)
{
    if (m.fog || m.dst_lo) return false;
    uint8_t* const q = row_base + x;
    if (op == OP_COPY)
    {
        if (!Mirror)
        {
            // [2] short forward copies: dword loop (the asm's loc_648006
            // shape) — beats the reference generic loop's per-byte lane
            // arithmetic; memcpy stays for the long runs
            int j = 0;
            for (; j + 4 <= len; j += 4)
                *reinterpret_cast<uint32_t*>(q + j) =
                    *reinterpret_cast<const uint32_t*>(src + j);
            for (; j < len; ++j) q[j] = src[j];
            return true;
        }
        for (int j = 0; j < len; ++j) q[-j] = src[j];
        return true;
    }
    if (op == OP_XLATE)
    {
        // non-fog xlate through identity masks = pure table lookup on dst
        // (loc_64A1BF: (xlate[dst] | or) & and with or=0, and=FF). The
        // miscbugfix mirror len-3 dst≡2 skip (see Emit) applies here too.
        if (Mirror && len == 3 &&
            (reinterpret_cast<uintptr_t>(q) & 3) == 2)
            return true;                    // patched-out handler: no paint
        for (int j = 0; j < len; ++j)
        {
            const int j2 = Mirror ? -j : j;
            q[j2] = m.xlate[q[j2]];
        }
        return true;
    }
    if (op == OP_FILL || op == OP_FILLX)
    {
        uint32_t xa = 0;
        if (op == OP_FILLX)
        {
            xa = m.color_xform_and;
            const uint8_t b0 = static_cast<uint8_t>(xa);
            if (((xa >> 8) & 0xFF) != b0 || ((xa >> 16) & 0xFF) != b0 ||
                ((xa >> 24) & 0xFF) != b0)
                return false;
        }
        const uint8_t v = static_cast<uint8_t>(fill | xa);
        if (!Mirror) { memset(q, v, static_cast<size_t>(len)); return true; }
        for (int j = 0; j < len; ++j) q[-j] = v;
        return true;
    }
    return false;
}



// [opt-4] the inline copy shape shared by the interpreter's draw handler and
// the fused decode loop: memcpy for long forward runs, dword loop + byte
// tail below, descending byte loop for mirror (the bswap-dword variant was
// measured slower on the short mirror runs that dominate)
template <bool Mirror>
__forceinline void CopyInline(uint8_t* q, const uint8_t* src, const int n)
{
    if (!Mirror)
    {
        if (n >= 16) { memcpy(q, src, static_cast<size_t>(n)); return; }
        int j = 0;
        for (; j + 4 <= n; j += 4)
            *reinterpret_cast<uint32_t*>(q + j) =
                *reinterpret_cast<const uint32_t*>(src + j);
        for (; j < n; ++j) q[j] = src[j];
        return;
    }
    for (int j = 0; j < n; ++j) q[-j] = src[j];
}

template <bool Mirror, int Opt>
void Emit(uint8_t* const row_base, const int x, const uint8_t* src, const int len,
          const PixOp op, const uint32_t fill, const Masks& m) {

    // The miscbugfix "renderer fix" (writeNops(0x0064DC8D, 25)) NOPs out the
    // body of loc_64DC8D, the MIRROR XLATE lane handler for window size 3 at
    // dst ≡ 2 (mod 4) — the patched handler only does `edi -= 3` and returns,
    // so those three pixels are never shroud-translated. efpatch runs with
    // this patch applied, so the ctx must reproduce the skip. NOTE: 64DC8D
    // is the NON-FOG chunk (off_651200 entry 0x0E); the fog half's len-3
    // dst≡2 chunk (loc_64E5CE, entry 0x8E) is a different handler and is
    // NOT patched — measured 2026-12-13 (the fog truth matrix paints it).
    if (Mirror && !m.fog && op == OP_XLATE && len == 3 &&
        (reinterpret_cast<uintptr_t>(row_base + x) & 3) == 2)
        return;
    // ===================== OPT fast paths (Opt == 1) =====================
    // The pixel-mix counters (2026-12-13 session): copy 82.4%, fill 11.8%,
    // xlate 3.9%, xform 0.9%, fillx 0.9% — and the reference loop costs
    // ~3x the ASM per pixel (per-byte mask arithmetic vs the ASM's dword
    // writes). The reference computes the same trivial identities through
    // the generic loop; OPT replaces them wholesale:
    //   non-fog copy  = raw copy  (masks are identity; loc_648006..)
    //   non-fog fill  = constant byte      (v = (c & FF) | 0)
    //   non-fog fillx = constant byte when the xform dword's four bytes are
    //                   equal (v = (c & FF) | xa_byte); live cxform is
    //                   uniform (10101010) so this always fires live
    // Bounds-guarded runs keep the reference loop (guard is a validation
    // mode; production runs unguarded). Everything else — fog runs, xlate,
    // xform — stays on the reference loop until measured.
    if (Opt && !m.dst_lo && !m.fog)
    {
        if (op == OP_COPY)
        {
            if (!Mirror)
            {
                if (len >= 16) { memcpy(row_base + x, src, static_cast<size_t>(len)); return; }
            }
            else
            {
                uint8_t* q = row_base + x;
                for (int j = 0; j < len; ++j) q[-j] = src[j];
                return;
            }
        }
        else if (op == OP_FILL)
        {
            const uint8_t b = static_cast<uint8_t>(fill);
            if (!Mirror) { memset(row_base + x, b, static_cast<size_t>(len)); return; }
            uint8_t* q = row_base + x;
            for (int j = 0; j < len; ++j) q[-j] = b;
            return;
        }
        else if (op == OP_FILLX)
        {
            const uint32_t xa = m.color_xform_and;
            const uint8_t b0 = static_cast<uint8_t>(xa);
            if (((xa >> 8) & 0xFF) == b0 && ((xa >> 16) & 0xFF) == b0 &&
                ((xa >> 24) & 0xFF) == b0)
            {
                const uint8_t v = static_cast<uint8_t>(fill | b0);
                if (!Mirror) { memset(row_base + x, v, static_cast<size_t>(len)); return; }
                uint8_t* q = row_base + x;
                for (int j = 0; j < len; ++j) q[-j] = v;
                return;
            }
        }
    }
    // ======================================================================
    // The ASM applies its 32-bit masks/transforms per 4-byte chunk read at
    // esi and write at edi; the per-count dispatch tables (4 entries per
    // family, selected by edi&3) select the rotated mask variant, so the
    // effective mask/transform byte for a pixel is its ABSOLUTE ADDRESS
    // lane (p & 3). Validated empirically on real-corpus sweeps with
    // lane-varying transforms: absolute lanes = 0 diffs over 1972+ cases;
    // run-relative or source-aligned lanes fail thousands. The hand-crafted
    // synthetic cases that fail with lane-varying masks coincide with runs
    // where the unguarded ASM's own layout-dependent wild writes corrupt
    // its output (slpblit.cpp header, specimen 5) — clean-layout dumps show
    // ctx == asm exactly.
    // MIRROR + FOG row: the ASM dispatches into a completely separate chunk
    // family (off_650600 / off_650E00 entries 0x80+, handlers 0x64BC19.. /
    // 0x64CB32..) whose per-chunk byte juggling differs from the non-fog
    // chunks. Transcribed from the slpdiff TRUTH matrix (one command per
    // case, all counts 1..92 x 4 dst alignments, measured 2026-12-13): the
    // mask lane consumed per pixel is table-driven and the src order is
    // always straight. Counts 93+ wrap to the measured classes with more
    // loop blocks — Emit falls back to the descending-cycle approximation
    // there (documented in docs/rendering-mt-analysis.md §7.6.1).
    if (Mirror && m.fog && len >= 1 &&
        (op == OP_COPY || op == OP_XFORM || op == OP_XLATE ||
         op == OP_FILL || op == OP_FILLX))
    {
        const int align = (int)((uintptr_t)(row_base + x) & 3);
        const uint8_t* tbl = nullptr;
        const uint8_t* eht = nullptr;
        const uint8_t* ehead = nullptr;
        const uint8_t* ecyc = nullptr;
        const uint8_t* etail = nullptr;
        if (len <= 92) {
            switch (op) {
            case OP_COPY:  tbl = s_fog_draw_lanes[len - 1][(align + 3) & 3]; break;
            case OP_XFORM: tbl = s_fog_xform_lanes[len - 1][(align + 3) & 3]; break;
            case OP_XLATE: tbl = s_fog_xlate_lanes[len - 1][(align + 3) & 3]; break;
            case OP_FILL:  tbl = s_fog_fill_lanes[len - 1][(align + 3) & 3]; break;
            case OP_FILLX: tbl = s_fog_fillx_lanes[len - 1][(align + 3) & 3]; break;
            default: break;
            }
        } else {
            // len > 92: the SAME chunk body (dispatch class = len mod 16 via
            // byte_650300, mirror dispatchers included) with the dword loop
            // stretched — head stub + period-4 cycle + tail stub, extracted
            // from the measured n = 16..31 rows (the live 13.12 ~04:52 class:
            // mirror fog xlate runs of 107/135/156/218 px hit the old
            // descending-cycle approximation and diverged at a few pixels
            // per run). The live sprites wrap these long xlate runs between
            // 0x4E/0x5E/0x6E/0x7E player-colour commands.
            const int npr = 16 + (len & 15);
            const int r = (align + 3) & 3;
            switch (op) {
            case OP_COPY:
                eht = s_fog_draw_ext_ht[npr - 16][r];
                ehead = s_fog_draw_ext_head[npr - 16][r];
                ecyc = s_fog_draw_ext_cyc[npr - 16][r];
                etail = s_fog_draw_ext_tail[npr - 16][r];
                break;
            case OP_XLATE:
                // the mirror xlate HAS its own measured table (unlike the
                // forward fog xlate, whose lane is unobservable and reuses
                // the draw tables — do not copy that mapping here)
                eht = s_fog_xlate_ext_ht[npr - 16][r];
                ehead = s_fog_xlate_ext_head[npr - 16][r];
                ecyc = s_fog_xlate_ext_cyc[npr - 16][r];
                etail = s_fog_xlate_ext_tail[npr - 16][r];
                break;
            case OP_XFORM:
                eht = s_fog_xform_ext_ht[npr - 16][r];
                ehead = s_fog_xform_ext_head[npr - 16][r];
                ecyc = s_fog_xform_ext_cyc[npr - 16][r];
                etail = s_fog_xform_ext_tail[npr - 16][r];
                break;
            case OP_FILL:
                eht = s_fog_fill_ext_ht[npr - 16][r];
                ehead = s_fog_fill_ext_head[npr - 16][r];
                ecyc = s_fog_fill_ext_cyc[npr - 16][r];
                etail = s_fog_fill_ext_tail[npr - 16][r];
                break;
            case OP_FILLX:
                eht = s_fog_fillx_ext_ht[npr - 16][r];
                ehead = s_fog_fillx_ext_head[npr - 16][r];
                ecyc = s_fog_fillx_ext_cyc[npr - 16][r];
                etail = s_fog_fillx_ext_tail[npr - 16][r];
                break;
            default: break;
            }
        }
        for (int j = 0; j < len; ++j)
        {
            uint8_t* p = row_base + x - j;
            if (m.dst_lo && (p < m.dst_lo || p > m.dst_hi)) continue;   // bounds guard
            uint8_t ln;
            if (tbl && tbl[j] != 0xFF) {
                ln = tbl[j];
            } else if (eht) {
                const int H = eht[0], T = eht[1];
                ln = (j < H) ? ehead[j]
                   : (j >= len - T) ? etail[j - (len - T)]
                   : ecyc[(j - H) & 3];
            } else {
                ln = static_cast<uint8_t>((uintptr_t)p & 3);   // defensive
            }
            const uint8_t a = (uint8_t)((m.color_and >> (8 * ln)) & 0xFF);
            const uint8_t xa = (uint8_t)((m.color_xform_and >> (8 * ln)) & 0xFF);
            const uint8_t o = (uint8_t)((m.color_or >> (8 * ln)) & 0xFF);
            uint8_t v;
            switch (op)
            {
            case OP_COPY:  v = static_cast<uint8_t>((src[j] & a) | o); break;
            case OP_XFORM: v = static_cast<uint8_t>((src[j] & a) | xa); break;
            case OP_FILL:  v = static_cast<uint8_t>((fill & a) | o); break;
            case OP_FILLX: v = static_cast<uint8_t>((fill & a) | xa); break;
            case OP_XLATE:
                // the fog mirror xlate chunks are AND-then-OR (measured),
                // unlike the forward handler's or-then-and
                v = static_cast<uint8_t>((m.xlate[*p] & a) | o);
                break;
            default:       v = *p; break;
            }
            *p = v;
        }
        return;
    }
    // FORWARD + FOG row: measured from the clean 2026-12-13 TRUTH capture
    // (the earlier "dst - 8 darkening, whole-row scope" model was an
    // artifact of the corrupted -Dispatch capture; the 652400 dispatch
    // tracer perturbed that run — clean run = 964 fails / 0 faults vs
    // 1339 / 168 perturbed). The ASM dispatches (edi&3) | byte_650300[count]
    // | mode(0x80) into per-(count-class, align) chunk bodies whose write
    // instructions pick the mask byte by EAX BYTE POSITION: painted =
    // (value & and_lane) | or_lane per the tables. Skips never paint
    // (loc_652460 = `edi += count` only) and paint is exactly the run
    // pixels — no overshoot, no slab. Family value forms (listing):
    //   draw  648933.. : (src & color_and) | color_or
    //   xform 649D52.. : (src & color_and) | color_xform_and
    //   fill  off_64F700 dispatcher precomputes (fill4 & and) | or
    //   fillx off_64F700 dispatcher precomputes (fill4 & and) | xform_and
    //   xlate 64B0A9.. : (xlate[dst] | color_or) & color_and  (dst-based,
    //                    or-then-and) with draw-clone write shapes
    // Runs > 92 px use the SAME body (class = len mod 16) with the dword
    // loop stretched: head stub + period-4 cycle + tail stub (the _ext_*
    // tables, decomposition validated exact on all measured rows).
    if (!Mirror && m.fog && len >= 1 &&
        (op == OP_COPY || op == OP_XFORM || op == OP_XLATE ||
         op == OP_FILL || op == OP_FILLX))
    {
        const int align = (int)((uintptr_t)(row_base + x) & 3);
        const uint8_t* tbl = nullptr;
        const uint8_t* eht = nullptr;
        const uint8_t* ehead = nullptr;
        const uint8_t* ecyc = nullptr;
        const uint8_t* etail = nullptr;
        if (len <= 92) {
            switch (op) {
            case OP_COPY:  tbl = s_fwd_fog_draw_lanes[len - 1][align]; break;
            case OP_XFORM: tbl = s_fwd_fog_xform_lanes[len - 1][align]; break;
            case OP_XLATE: tbl = s_fwd_fog_draw_lanes[len - 1][align]; break;
            case OP_FILL:  tbl = s_fwd_fog_fill_lanes[len - 1][align]; break;
            case OP_FILLX: tbl = s_fwd_fog_fillx_lanes[len - 1][align]; break;
            default: break;
            }
        } else {
            const int npr = 16 + (len & 15);      // the shared body class
            switch (op) {
            case OP_COPY: case OP_XLATE:
                eht = s_fwd_fog_draw_ext_ht[npr - 16][align];
                ehead = s_fwd_fog_draw_ext_head[npr - 16][align];
                ecyc = s_fwd_fog_draw_ext_cyc[npr - 16][align];
                etail = s_fwd_fog_draw_ext_tail[npr - 16][align];
                break;
            case OP_XFORM:
                eht = s_fwd_fog_xform_ext_ht[npr - 16][align];
                ehead = s_fwd_fog_xform_ext_head[npr - 16][align];
                ecyc = s_fwd_fog_xform_ext_cyc[npr - 16][align];
                etail = s_fwd_fog_xform_ext_tail[npr - 16][align];
                break;
            case OP_FILL:
                eht = s_fwd_fog_fill_ext_ht[npr - 16][align];
                ehead = s_fwd_fog_fill_ext_head[npr - 16][align];
                ecyc = s_fwd_fog_fill_ext_cyc[npr - 16][align];
                etail = s_fwd_fog_fill_ext_tail[npr - 16][align];
                break;
            case OP_FILLX:
                eht = s_fwd_fog_fillx_ext_ht[npr - 16][align];
                ehead = s_fwd_fog_fillx_ext_head[npr - 16][align];
                ecyc = s_fwd_fog_fillx_ext_cyc[npr - 16][align];
                etail = s_fwd_fog_fillx_ext_tail[npr - 16][align];
                break;
            default: break;
            }
        }
        for (int j = 0; j < len; ++j)
        {
            uint8_t* p = row_base + x + j;
            if (m.dst_lo && (p < m.dst_lo || p > m.dst_hi)) continue;   // bounds guard
            uint8_t ln;
            if (tbl) {
                ln = tbl[j];
            } else {
                const int H = eht[0], T = eht[1];
                ln = (j < H) ? ehead[j]
                   : (j >= len - T) ? etail[j - (len - T)]
                   : ecyc[(j - H) & 3];
            }
            if (ln == 0xFF) {
                ln = static_cast<uint8_t>((uintptr_t)p & 3);   // defensive
            }
            const uint8_t a = (uint8_t)((m.color_and >> (8 * ln)) & 0xFF);
            const uint8_t xa = (uint8_t)((m.color_xform_and >> (8 * ln)) & 0xFF);
            const uint8_t o = (uint8_t)((m.color_or >> (8 * ln)) & 0xFF);
            uint8_t v;
            switch (op)
            {
            case OP_COPY:  v = static_cast<uint8_t>((src[j] & a) | o); break;
            case OP_XFORM: v = static_cast<uint8_t>((src[j] & a) | xa); break;
            case OP_FILL:  v = static_cast<uint8_t>((fill & a) | o); break;
            case OP_FILLX: v = static_cast<uint8_t>((fill & a) | xa); break;
            case OP_XLATE:
                // forward fog xlate reads the DST, or-then-and (loc_64B0A9)
                v = static_cast<uint8_t>((m.xlate[*p] | o) & a);
                break;
            default:       v = *p; break;
            }
            *p = v;
        }
        return;
    }
        // The vanilla mirror xform count-7 handlers (loc_64C7E2/64C7BB/
        // 64C796/64C770, selected by off_650E00 entries 0x1C-0x1F = dst
        // alignment) all paint px_j ← src[j] STRAIGHT except the dst≡3
        // chunk, which reuses the stale dl (src[4]) for px6 after
        // `shr ebx,16` instead of reloading src[6] (the earlier "dst≡0
        // paints px1..4 reversed" note was a transcription miss: the
        // bswap before `mov [edi-4], eax` un-reverses the dword lanes —
        // the live A/B npix=2/4 fog=2 class traced to exactly this row,
        // fixed 2026-12-12).
        //
        // The transform byte (ebx = ds:color_xform, OR'd raw — the xform
        // family applies NO color_and/color_or) is juggled per chunk; the
        // tables below are the ebx byte lane consumed per pixel, straight
        // from the listing (dword lanes after each chunk's bswap dance).
        if (Mirror && op == OP_XFORM && len == 7)
        {
            static const uint8_t src_idx[4][7] = {
                { 0, 1, 2, 3, 4, 5, 6 },   // dst ≡ 0 (loc_64C7E2)
                { 0, 1, 2, 3, 4, 5, 6 },   // dst ≡ 1 (loc_64C7BB)
                { 0, 1, 2, 3, 4, 5, 6 },   // dst ≡ 2 (loc_64C796)
                { 0, 1, 2, 3, 4, 5, 4 },   // dst ≡ 3 (loc_64C770, px6 botch)
            };
            static const uint8_t xf_lane[4][7] = {
                { 0, 0, 1, 2, 3, 0, 1 },   // dst ≡ 0
                { 0, 1, 0, 1, 2, 3, 0 },   // dst ≡ 1
                { 0, 1, 2, 0, 1, 2, 3 },   // dst ≡ 2
                { 0, 1, 2, 3, 0, 1, 0 },   // dst ≡ 3
            };
            const int align = (int)((uintptr_t)(row_base + x) & 3);
            for (int j = 0; j < 7; ++j)
            {
                uint8_t* p = row_base + x - j;
                if (m.dst_lo && (p < m.dst_lo || p > m.dst_hi)) continue;
                const int ln = xf_lane[align][j];
                const uint8_t a = (uint8_t)((m.color_and >> (8 * ln)) & 0xFF);
                const uint8_t xa = (uint8_t)((m.color_xform_and >> (8 * ln)) & 0xFF);
                *p = static_cast<uint8_t>((src[src_idx[align][j]] & a) | xa);
            }
            return;
        }
        for (int j = 0; j < len; ++j)
    {
        uint8_t* p = row_base + x + (Mirror ? -j : j);
        if (m.dst_lo && (p < m.dst_lo || p > m.dst_hi)) continue;   // bounds guard
        const int lane = (int)((uintptr_t)p & 3);
        const uint8_t a = (uint8_t)((m.color_and >> (8 * lane)) & 0xFF);
        const uint8_t o = (uint8_t)((m.color_or >> (8 * lane)) & 0xFF);
        const uint8_t xa = (uint8_t)((m.color_xform_and >> (8 * lane)) & 0xFF);
        uint8_t v;
        switch (op)
        {
        case OP_COPY:
            v = static_cast<uint8_t>((src[j] & a) | o);
            break;
        case OP_XFORM:
            // The ASM's xform lane (fog loc_649D73, non-fog loc_6493FD) is
            // (src & color_and) | color_xform_and — the transform enters
            // ONLY through color_xform_and (precomputed per row from the
            // player-colour transform, which is lane-varying live). There
            // is NO separate `src | xform_byte` term; OR-ing one diverges
            // the moment the transform lanes differ.
            v = static_cast<uint8_t>((src[j] & a) | xa);
            break;
        case OP_FILL:
            v = static_cast<uint8_t>((fill & a) | o);
            break;
        case OP_FILLX:
            v = static_cast<uint8_t>((fill & a) | xa);
            break;
        case OP_XLATE:
            // fog order matters: or-then-and (loc_64AA3F), not and-then-or
            v = static_cast<uint8_t>((m.xlate[*p] | o) & a);
            break;
        default:
            v = *p;
            break;
        }
        *p = v;
    }
}

// The Emit dispatch (OPT only tries the inline fast path; REF and everything
// unhandled go to Emit; the fast/clipped dimension counts either way).
template <bool Mirror, int Opt>
__forceinline void EmitDispatch(uint8_t* const row_base, const int x,
                                const uint8_t* src, const int len,
                                const PixOp op, const uint32_t fill, const Masks& m)
{
    if (Opt && EmitTryFast<Mirror>(row_base, x, src, len, op, fill, m))
        return;
    Emit<Mirror, Opt>(row_base, x, src, len, op, fill, m);
}

// ---------------------------------------------------------------------------
// ASMDraw_Sprite row prologue (0x651BC6-0x651C14).

struct Prologue {
    int y;          // first surface row written (0 when top-clamped — the ASM
                    // zeroes the stack slot verbatim; live masks always have
                    // Min_Line == 0 so this equals the clamp row)
    int h;          // clamped row count
    int skip4;      // byte offset into the row-header tables (dropped rows * 4)
};

Prologue PlanRows(const int y, const int height, const BlitContext& c) {
    Prologue p;
    int yy = y;
    int h = height;
    int skip4 = 0;
    const int last = y + height - 1;
    if (last < c.Min_Line || yy > c.Max_Line) { p.y = 0; p.h = 0; p.skip4 = 0; return p; }
    if (yy < c.Min_Line) {
        const int drop = c.Min_Line - yy;
        yy = 0;                                     // mov [ebp+y], 0 (0x651C01)
        h -= drop;
        skip4 = drop * 4;
    }
    if (last > c.Max_Line) h -= last - c.Max_Line;  // 0x651C0C
    p.y = yy;
    p.h = h;
    p.skip4 = skip4;
    return p;
}

template <bool Mirror, int Opt>
int DrawRows(const BlitContext& c, const uint8_t* slp, const int x, const int width,
             const int y, const int h, const uint8_t* data_hdr, const uint8_t* outl_hdr,
             const bool fog_mode) {
    const int x_end = x + width - 1;
    const uint8_t* const xlate = reinterpret_cast<const uint8_t*>(c.Xlate_Table);
    const uint32_t special1 = c.special_color1;
    const uint32_t special2 = c.special_color2;
    const int special_enabled = c.special_colors_enabled;

    for (int i = 0; i < h; ++i) {
        const int row = y + i;
        VSpan_Node* span = Mirror ? c.Span_List_Tail_Ptrs[row]
                                  : c.Span_List_Head_Ptrs[row];
        if (!span) continue;                        // jz slp_command_0x0F

        // Per-row state (0x651CE2-0x651D1D): color_xform resets to primary
        // every row; fog rows recompute the masks from shadowing_[row&3].
        uint32_t xform = c.primary_color_xform;
        Masks m;
        m.xlate = xlate;
        m.fog = fog_mode;

        if (fog_mode) {
            m.color_and = c.shadowing_and[row & 3];
            m.color_or = c.shadowing_or[row & 3];
            m.color_xform_and = (xform & m.color_and) | m.color_or;
        } else {
            m.color_and = 0xFFFFFFFFu;
            m.color_or = 0u;
            m.color_xform_and = xform;
        }

        // Row header decode (0x651D22 forward / 0x652742 mirror). The mirror
        // swaps the header words: the LEFT extent edge = x + w2 (compared
        // against span EndPx), the RIGHT edge = x_end - w1 (vs StartPx), and
        // the dst pointer starts at the RIGHT edge moving left.
        const uint16_t w1 = *reinterpret_cast<const uint16_t*>(outl_hdr + i * 4);
        const uint16_t w2 = *reinterpret_cast<const uint16_t*>(outl_hdr + i * 4 + 2);
        int start_x;
        int end_x;
        if (!Mirror) {
            if (w1 & 0x8000) continue;
            start_x = x + (w1 & 0x7FFF);            // left edge (draw start)
            end_x = x_end - (w2 & 0x7FFF);          // right edge
        } else {
            if (w2 & 0x8000) continue;
            // w2 was skip-tested; w1 is used as the FULL 16-bit value with no
            // mask (the asm mirror path never tests w1's skip bit — a skip
            // row's w1 = 0x8000 drives B far negative and the row self-skips)
            start_x = x + (w2 & 0x7FFF);            // left edge (asm edx)
            end_x = x_end - (uint32_t)w1;           // right edge (asm ecx) — dst start
        }

        uint8_t* row_base = c.Buffer_Line_Ptrs[row];
        const uint8_t* src0 = slp + *reinterpret_cast<const uint32_t*>(data_hdr + i * 4);

        // Bounds guard (see "original memory-safety bugs" in the header):
        // destination clamp per row + the stream walk bound. On well-formed
        // data every predicate below is a tautology, so output is unchanged.
        if (c.bounds_guard) {
            const int lo = c.Min_Span_Px > 0 ? c.Min_Span_Px : 0;
            m.dst_lo = row_base + lo;
            m.dst_hi = row_base + c.Max_Span_Px;
        } else {
            m.dst_lo = nullptr;
            m.dst_hi = nullptr;
        }
        const uint8_t* stream_end = nullptr;
        if (c.bounds_guard) {
            const uint32_t self_off =
                *reinterpret_cast<const uint32_t*>(data_hdr + i * 4);
            uint32_t end_off = self_off;
            if (i + 1 < h) {
                end_off = *reinterpret_cast<const uint32_t*>(data_hdr + (i + 1) * 4);
            } else {
                // last processed row: no next entry to trust — use a slack
                // bound (any valid encoding is < 8 bytes/pixel + terminator)
                end_off = self_off + 8u * (uint32_t)width + 64u;
            }
            if (end_off > self_off) stream_end = slp + end_off;
        }

        // --- span selection (0x651D79 forward / 0x652799 mirror) ---
        bool fast;
        if (!Mirror) {
            for (;;) {
                if (end_x < span->StartPx) goto next_row;
                if (start_x <= span->EndPx) break;
                span = span->Next;
                if (!span) goto next_row;
            }
            fast = start_x >= span->StartPx && end_x <= span->EndPx;
        } else {
            for (;;) {
                if (start_x > span->EndPx) goto next_row;
                if (end_x >= span->StartPx) break;
                span = span->Prev;
                if (!span) goto next_row;
            }
            fast = start_x >= span->StartPx && end_x <= span->EndPx;
        }

        {   // scoped so the row-done gotos never cross initializations
            const uint8_t* src = src0;
            int xc = Mirror ? end_x : start_x;   // forward: left edge; mirror: right edge

            if (fast) {
                // Fast interpreter (0x6523C0 forward / 0x652800 mirror): the
                // whole visible row extent sits inside one span — no span
                // logic, handlers loop back to the entry via off_7A4044.
                for (;;) {
                    if (stream_end && src >= stream_end) goto next_row;   // bounds guard
                    const uint8_t cmd = *src++;
                    switch (cmd & 0xF) {
                    case 0x0: case 0x4: case 0x8: case 0xC: {
                        int n = cmd >> 2;
                        if (stream_end && src + n > stream_end) n = (int)(stream_end - src);
                        if (n > 0) {
                            if (Opt && !fog_mode && !c.bounds_guard) {
                                // [opt-2 structural] the dominant run (copy =
                                // 82% of pixels; 76% of runs are 1-7 px) —
                                // handled inline, the asm's loc_648006 shape:
                                // no Emit call, no mask arithmetic (non-fog
                                // masks are identity). Byte-identical to the
                                // reference's identity-mask generic loop.
                                CopyInline<Mirror>(row_base + xc, src, n);
                                src += n;
                                xc = Mirror ? xc - n : xc + n;
                                // [opt-4 fused decode] consecutive 0x0-class
                                // draws and 0x1-class skips stay in this tight
                                // loop — no interpreter-switch round trip (the
                                // asm handler jumps back to its own entry the
                                // same way). Anything else breaks out and the
                                // outer switch handles it.
                                for (;;) {
                                    if (stream_end && src >= stream_end) goto next_row;
                                    const uint8_t nc = *src;
                                    const int cc = nc & 3;
                                    if (cc == 0) {
                                        ++src;
                                        int m2 = nc >> 2;
                                        if (stream_end && src + m2 > stream_end)
                                            m2 = static_cast<int>(stream_end - src);
                                        if (m2 <= 0) continue;   // src at end → row done
                                        CopyInline<Mirror>(row_base + xc, src, m2);
                                        src += m2;
                                        xc = Mirror ? xc - m2 : xc + m2;
                                        continue;
                                    }
                                    if (cc == 1) {
                                        ++src;
                                        const int m2 = nc >> 2;
                                        xc = Mirror ? xc - m2 : xc + m2;
                                        continue;
                                    }
                                    break;   // not draw/skip: the outer switch handles it
                                }
                                break;   // the fused loop consumed up to a non-draw byte
                            } else {
                                EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_COPY, 0, m);
                            }
                        }
                        src += n;
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0x1: case 0x5: case 0x9: case 0xD: {
                        const int n = cmd >> 2;
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0x2: {
                        int n = CountLong12(cmd, src);
                        if (stream_end && src + n > stream_end) n = (int)(stream_end - src);
                        if (n > 0) {
                            if (Opt && !fog_mode && !c.bounds_guard) {
                                // [opt-2 structural] see case 0x0 above
                                uint8_t* q = row_base + xc;
                                if (!Mirror) {
                                    if (n >= 16) memcpy(q, src, static_cast<size_t>(n));
                                    else for (int j = 0; j < n; ++j) q[j] = src[j];
                                } else {
                                    for (int j = 0; j < n; ++j) q[-j] = src[j];
                                }

                            } else {
                                EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_COPY, 0, m);
                            }
                        }
                        src += n;
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0x3: {
                        const int n = CountLong12(cmd, src);
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0x6: {
                        int n = CountNibbleOrByte(cmd, src);
                        if (stream_end && src + n > stream_end) n = (int)(stream_end - src);
                        if (n > 0) EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_XFORM, 0, m);
                        src += n;
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0x7: {
                        const int n = CountNibbleOrByte(cmd, src);
                        const uint32_t col = *src++;
                        if (Opt && !fog_mode && !c.bounds_guard) {
                            // [opt-5] inline fill (the asm 0x652088 shape):
                            // non-fog = constant byte, no mask arithmetic
                            const uint8_t v = static_cast<uint8_t>(col);
                            uint8_t* q = row_base + xc;
                            if (!Mirror) memset(q, v, static_cast<size_t>(n));
                            else for (int j = 0; j < n; ++j) q[-j] = v;
                        } else {
                            EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_FILL, col, m);
                        }
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0xA: {
                        const int n = CountNibbleOrByte(cmd, src);
                        const uint32_t col = *src++;
                        if (Opt && !fog_mode && !c.bounds_guard) {
                            // [opt-5] inline fillx: constant byte when the
                            // xform dword's bytes are uniform (live cxform
                            // 10101010 always is); non-uniform falls back
                            uint32_t xa = m.color_xform_and;
                            const uint8_t b0 = static_cast<uint8_t>(xa);
                            if (((xa >> 8) & 0xFF) == b0 && ((xa >> 16) & 0xFF) == b0 &&
                                ((xa >> 24) & 0xFF) == b0)
                            {
                                const uint8_t v = static_cast<uint8_t>(col | b0);
                                uint8_t* q = row_base + xc;
                                if (!Mirror) memset(q, v, static_cast<size_t>(n));
                                else for (int j = 0; j < n; ++j) q[-j] = v;
                            } else {
                                EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_FILLX, col, m);
                            }
                        } else {
                            EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_FILLX, col, m);
                        }
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0xB: {
                        const int n = CountNibbleOrByte(cmd, src);
                        EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_XLATE, 0, m);
                        xc = Mirror ? xc - n : xc + n;
                        break;
                    }
                    case 0xE:
                        switch (cmd >> 4) {
                        case 0x0:
                            // forward: continue (off_6504C0[0]); mirror: skip
                            // (off_6505C0[0] — roles swapped, transcribed verbatim)
                            if (Mirror) {
                                const int n = SkipExtent(src);
                                xc = xc - n;
                            }
                            break;
                        case 0x1:
                            // forward: SkipExtent skip (off_6504C0[1] = 0x652640);
                            // mirror: continue (off_6505C0[1] = 0x652800)
                            if (!Mirror) {
                                const int n = SkipExtent(src);
                                xc = xc + n;
                            }
                            break;
                        case 0x2:
                            xform = c.primary_color_xform;
                    
                            m.color_xform_and = xform & m.color_and;   // ASM: or goes to EDX (dead)
                            break;
                        case 0x3:
                            xform = c.alternate_color_xform;
                    
                            m.color_xform_and = xform & m.color_and;
                            break;
                        case 0x4: case 0x5: case 0x6: case 0x7: {
                            const int sbit = ((cmd >> 4) & 2) ? 2 : 1;
                            const uint32_t scolor = ((cmd >> 4) & 2) ? special2 : special1;
                            int n = 1;
                            if (cmd & 0x10) n = *src++;   // 0x5E/0x7E count byte
                            if (special_enabled & sbit)
                                EmitDispatch<Mirror, Opt>(row_base, xc, src, n, OP_FILL, scolor, m);
                            xc = Mirror ? xc - n : xc + n;
                            break;
                        }
                        default:
                            break;                      // int3 in ASM — benign no-op
                        }
                        break;
                    case 0xF:
                        goto next_row;                  // terminator
                    default:
                        goto next_row;                  // unreachable
                    }
                }
            }

            // --------------------------------------------------------------
            // Clipped interpreter (0x651E40 forward / 0x652BA0 mirror). The
            // vanilla keeps the chain position in the GLOBAL dword_7A403C
            // (= the row's first intersecting span) and the per-command walk
            // advances a LOCAL pointer that is never stored back. When a run
            // right-clips, the command ARMs off_7A4044 = 651DE0 and the
            // chunk tail jumps there immediately: the resume restores
            // (esi, edi) from the command's entry state, advances
            // dword_7A403C by ONE node (cur -> cur->Next) and re-runs the
            // ENTIRE command against that span. Consequence (measured with
            // the dispatch tracer, 2026-12-13): when the walk advanced
            // locally past cur before intersecting, the resume re-intersects
            // the SAME span and the segment is PAINTED TWICE — for xlate
            // that is a DOUBLE TRANSLATION (X[X[v]]), the live fog=0
            // mismatch class. Each resume also re-arms on another right-clip,
            // so the paints per span = (its index - cur's index + 1) until
            // cur->Next hits NULL = row done (the rest of the row is
            // dropped). The mirror interpreter shares the structure but its
            // live exposure is clean, so Mirror keeps the plain model.
            VSpan_Node* cur = span;          // the vanilla's dword_7A403C
            for (;;) {
                if (stream_end && src >= stream_end) goto next_row;   // bounds guard
                const uint8_t* const cmd_ptr = src;     // dword_7A4050
                const uint8_t cmd = *src++;
                const int cmd_x0 = xc;

                PixOp op = OP_COPY;
                int count = 0;
                int tail = 0;                            // data bytes after the decode position
                uint32_t fill = 0;
                int sbit = 0;                           // special-colour gate bit
                bool span_walk = true;                  // run the span loop

                switch (cmd & 0xF) {
                case 0x0: case 0x4: case 0x8: case 0xC:
                    op = OP_COPY; count = CountShift2(cmd); tail = count;
                    break;
                case 0x2:
                    op = OP_COPY; count = CountLong12(cmd, src); tail = count + 1;
                    break;
                case 0x6:
                    op = OP_XFORM; count = CountNibbleOrByte(cmd, src);
                    tail = count + ((cmd >> 4) != 0 ? 0 : 1);
                    break;
                case 0x7:
                    op = OP_FILL; count = CountNibbleOrByte(cmd, src);
                    fill = src[0];
                    tail = 1 + ((cmd >> 4) != 0 ? 0 : 1);
                    break;
                case 0xA:
                    op = OP_FILLX; count = CountNibbleOrByte(cmd, src);
                    fill = src[0];
                    tail = 1 + ((cmd >> 4) != 0 ? 0 : 1);
                    break;
                case 0xB:
                    // xlate carries no stream data; the count byte itself is
                    // consumed only when the hi nibble is 0 (0x652160:
                    // shr ecx,4 / jnz / mov cl,[esi] / inc esi; the mirror
                    // variant 0x652980 decodes identically)
                    op = OP_XLATE; count = CountNibbleOrByte(cmd, src); tail = ((cmd >> 4) != 0) ? 0 : 1;
                    break;
                case 0x1: case 0x5: case 0x9: case 0xD:
                    // skips carry no stream data and never touch spans (0x651F40)
                    span_walk = false;
                    count = CountShift2(cmd);
                    break;
                case 0x3:
                    span_walk = false;
                    count = CountLong12(cmd, src);
                    break;
                case 0xE:
                    switch (cmd >> 4) {
                    case 0x0:
                        // forward: continue (slp_draw_extended_commands[0]);
                        // mirror: SkipExtent skip (off_650580[0], roles swapped)
                        span_walk = false;
                        if (Mirror) {
                            const int n = SkipExtent(src);
                            xc = xc - n;
                        }
                        break;
                    case 0x1:
                        // forward: SkipExtent skip (slp_command_0x1E = 0x652300);
                        // mirror: continue (off_650580[1] = 0x652BA0)
                        span_walk = false;
                        if (!Mirror) {
                            const int n = SkipExtent(src);
                            xc = xc + n;
                        }
                        break;
                    case 0x2:
                        span_walk = false;
                        xform = c.primary_color_xform;

                        // the ASM handlers do `and eax, color_and; or edx,
                        // color_or; mov color_xform_and, eax` — the or targets
                        // EDX (dead), so color_xform_and = (xform & and)
                        // WITHOUT the | or (byte-verified at 0x652660/0x652320)
                        m.color_xform_and = xform & m.color_and;
                        break;
                    case 0x3:
                        span_walk = false;
                        xform = c.alternate_color_xform;

                        m.color_xform_and = xform & m.color_and;
                        break;
                    case 0x4:
                        op = OP_FILL; count = 1;
                        fill = ((cmd >> 4) & 2) ? special2 : special1;
                        sbit = ((cmd >> 4) & 2) ? 2 : 1;
                        break;
                    case 0x5:
                        op = OP_FILL; count = *src++; fill = special1; sbit = 1;
                        tail = 1;                  // count byte consumed
                        break;
                    case 0x6:
                        op = OP_FILL; count = 1; fill = special2; sbit = 2;
                        break;
                    case 0x7:
                        op = OP_FILL; count = *src++; fill = special2; sbit = 2;
                        tail = 1;                  // count byte consumed
                        break;
                    default:
                        span_walk = false;              // int3 in ASM — benign no-op
                        break;
                    }
                    break;
                case 0xF:
                    goto next_row;
                default:
                    goto next_row;                      // unreachable
                }

                // disabled special colours: unconditional skip before any span
                // walk (0x65226A test ... jz 0x6522DF)
                if (op == OP_FILL && sbit && !(special_enabled & sbit))
                    span_walk = false;

                // bounds guard: clamp emitting runs that READ stream pixels
                // (copy/xform) so their source reads stay inside this row's
                // stream bound. Fills/xlate carry no stream data and are
                // bounded by the destination clamp in Emit instead. Never
                // fires on valid data.
                if (stream_end && span_walk && count > 0 &&
                    (op == OP_COPY || op == OP_XFORM)) {
                    const int avail = (int)(stream_end - src);
                    if (count > avail) count = avail;
                }

                if (!span_walk) {
                    xc = Mirror ? xc - count : xc + count;
                    continue;                           // src already positioned
                }

                if (Mirror) {
                    // --- mirror clipped loop (0x652EC0 xlate / 0x652C0B
                    // draw / resume 0x652B40): the SAME resume machine as
                    // the forward path, mirrored. dword_7A403C = the global
                    // chain position (the found span); the walk advances a
                    // LOCAL Prev pointer; a run crossing the span's StartPx
                    // (the mirror's clip side) ARMS off_7A4044 = 652B40 and
                    // the chunk tail resumes there: cur -> cur->Prev, the
                    // whole command re-run. Same double-paint semantics
                    // (measured live 2026-12-13, the sprite 97x50 mirror
                    // class: asm=0B = the double-translated X[X[dst]],
                    // ctx=CE = the single translation). ---
                    for (;;) {
                        const int run_start = cmd_x0 - count + 1;
                        VSpan_Node* w = cur;            // local walk pointer

                        while (true) {
                            if (run_start > w->EndPx) {
                                // run entirely beyond this span (0x652F2C /
                                // 0x652C72): dst -= count, cur is UNCHANGED
                                xc = cmd_x0 - count;
                                src = cmd_ptr + 1 + tail;
                                goto next_command;
                            }
                            if (cmd_x0 < w->StartPx) {
                                w = w->Prev;            // LOCAL advance
                                if (!w) goto next_row;
                                continue;
                            }
                            break;
                        }

                        const int right = cmd_x0 < w->EndPx ? cmd_x0 : w->EndPx;
                        const int left = run_start > w->StartPx ? run_start : w->StartPx;
                        // mirror: src[0] is the run's rightmost pixel, so a
                        // right-side clip consumes the first source bytes
                        // (0x652C26) while a left-side clip only shrinks the
                        // count (0x652C39)
                        EmitDispatch<Mirror, Opt>(row_base, right, src + (cmd_x0 - right),
                                     right - left + 1, op, fill, m);

                        if (left > run_start) {
                            // LEFT-clipped (the mirror's arm case, 0x652EF6 /
                            // 0x652C3B): ARM + the chunk tail jumps straight
                            // to the resume (0x652B40)
                            VSpan_Node* nxt = cur->Prev;
                            if (!nxt) goto next_row;    // jz → row done
                            cur = nxt;                  // dword_7A403C advances
                            continue;                   // re-run the command
                        }
                        // consumed (or right-only clip): the chunk tail finds
                        // off_7A4044 = entry; cur is unchanged
                        xc = cmd_x0 - count;
                        src = cmd_ptr + 1 + tail;
                        break;
                    }
                } else {
                    // --- forward clipped loop: the exact vanilla resume
                    // machine (see the block comment above). ---
                    for (;;) {
                        const int run_end = cmd_x0 + count - 1;
                        VSpan_Node* w = cur;            // local walk pointer

                        while (true) {
                            if (run_end < w->StartPx) {
                                // run entirely before this span (0x651F12):
                                // esi/edi advance by the full count, the
                                // chain position cur is UNCHANGED
                                xc = cmd_x0 + count;
                                src = cmd_ptr + 1 + tail;
                                goto next_command;
                            }
                            if (cmd_x0 > w->EndPx) {
                                w = w->Next;            // LOCAL advance
                                if (!w) goto next_row;
                                continue;
                            }
                            break;
                        }

                        const int left = cmd_x0 > w->StartPx ? cmd_x0 : w->StartPx;
                        const int right = run_end < w->EndPx ? run_end : w->EndPx;
                        EmitDispatch<false, Opt>(row_base, left, src + (left - cmd_x0),
                                    right - left + 1, op, fill, m);

                        if (right < run_end) {
                            // right-clipped: ARM + the chunk tail jumps
                            // straight to the resume (0x651DE0)
                            VSpan_Node* nxt = cur->Next;
                            if (!nxt) goto next_row;    // jz slp_command_0x0F
                            cur = nxt;                  // dword_7A403C advances
                            continue;                   // re-run the command
                        }
                        // consumed (or left-only clip): the chunk tail finds
                        // off_7A4044 = entry; cur is unchanged
                        xc = cmd_x0 + count;
                        src = cmd_ptr + 1 + tail;
                        break;
                    }
                }
                next_command:;
            }
        }
    next_row:;
    }
    return 0;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API

void BlitContext::clear() {
    memset(this, 0, sizeof(*this));
}

void draw_row_span(const BlitContext& ctx, int y, int height, int* y0, int* y1) {
    const Prologue p = PlanRows(y, height, ctx);
    *y0 = p.y;
    *y1 = p.y + p.h;      // exclusive; *y1 <= *y0 = paints nothing
}

void snapshot_spec_compact(SpecCompactCtx& out) {    out.Buffer_Line_Ptrs = *reinterpret_cast<uint8_t***>(kGBufferLinePtrs);
    out.Line_List = ReadGlobal<uint32_t>(kGLineList);
    out.Min_Line = ReadGlobal<int32_t>(kGMinLine);
    out.Max_Line = ReadGlobal<int32_t>(kGMaxLine);
    out.Min_Span_Px = ReadGlobal<int32_t>(kGMinSpanPx);
    out.Max_Span_Px = ReadGlobal<int32_t>(kGMaxSpanPx);
    out.Draw_X = ReadGlobal<int32_t>(kGDrawX);
    out.Draw_Y = ReadGlobal<int32_t>(kGDrawY);
    out.static_clip_mask = ReadGlobal<int32_t>(kGStaticClipMask);
    out.special_color1 = ReadGlobal<uint32_t>(kGSpecial1);
    out.special_color2 = ReadGlobal<uint32_t>(kGSpecial2);
    out.special_colors_enabled = ReadGlobal<int32_t>(kGSpecialEnabled);
}

void draw_row_span_compact(const SpecCompactCtx& c, int y, int height, int* y0, int* y1) {
    BlitContext tmp;
    tmp.Min_Line = c.Min_Line;
    tmp.Max_Line = c.Max_Line;
    draw_row_span(tmp, y, height, y0, y1);   // reads Min/Max_Line only
}

// ---------------------------------------------------------------------------
// [P1-RING] spec sub-pass state setters, transcribed from the listing for
// the ring-level journal replay (deriving per-occluded-draw state at replay
// time instead of snapshotting it per draw).
//
// ASMSet_Special_Colors (0x651940): the inputs are PACKED COLOR DWORDS
// (the DClipInfo_Node "OccludingShape"/"OccludingShapeNum" fields — the
// names are IDA guesses; they carry colors, not shapes):
//   dword_7A4094 = (a1 & 0xFFFF0000) | ((a1 & 0xFF) * 0x0101)
//   dword_7A4098 = (a2 & 0xFFFF0000) | ((a2 & 0xFF) * 0x0101)
// i.e. the low byte is replicated into bytes 0-1 (the colour index the spec
// fills paint) while bytes 2-3 pass through from the input — the dword-lane
// pattern for the fill handlers.
//
// ASMEnable_Special_Colors (0x651980): ASSIGNMENT, not OR —
//   special_colors_enabled = (a1 ? 1 : 0) | (a2 ? 2 : 0)
// (the vanilla sub-pass pattern per occluded draw: Enable(-1, -1 or 0)
// before, Enable(0, 0) after — the replay derives per draw and skips the
// trailing reset).
void set_special_colors(unsigned int packed1, unsigned int packed2, BlitContext& c) {
    c.special_color1 = (packed1 & 0xFFFF0000u) | ((packed1 & 0xFFu) * 0x0101u);
    c.special_color2 = (packed2 & 0xFFFF0000u) | ((packed2 & 0xFFu) * 0x0101u);
}

void enable_special_colors(int enable1, int enable2, BlitContext& c) {
    c.special_colors_enabled = (enable1 ? 1 : 0) | (enable2 ? 2 : 0);
}

void SnapshotGlobals(BlitContext& c) {
    c.Buffer_Line_Ptrs = *reinterpret_cast<uint8_t***>(kGBufferLinePtrs);
    c.Span_List_Head_Ptrs = *reinterpret_cast<VSpan_Node***>(kGSpanHead);
    c.Span_List_Tail_Ptrs = *reinterpret_cast<VSpan_Node***>(kGSpanTail);
    c.Xlate_Table = ReadGlobal<uint32_t>(kGXlateTable);
    c.color_xform = ReadGlobal<uint32_t>(kGColorXform);
    c.primary_color_xform = ReadGlobal<uint32_t>(kGPrimaryXform);
    c.alternate_color_xform = ReadGlobal<uint32_t>(kGAlternateXform);
    for (int i = 0; i < 4; ++i) {
        c.shadowing_and[i] = ReadGlobal<uint32_t>(kGShadowingAnd + 4 * i);
        c.shadowing_or[i] = ReadGlobal<uint32_t>(kGShadowingOr + 4 * i);
    }
    c.Min_Line = ReadGlobal<int32_t>(kGMinLine);
    c.Max_Line = ReadGlobal<int32_t>(kGMaxLine);
    c.Min_Span_Px = ReadGlobal<int32_t>(kGMinSpanPx);
    c.Max_Span_Px = ReadGlobal<int32_t>(kGMaxSpanPx);
    c.special_color1 = ReadGlobal<uint32_t>(kGSpecial1);
    c.special_color2 = ReadGlobal<uint32_t>(kGSpecial2);
    c.special_colors_enabled = ReadGlobal<int32_t>(kGSpecialEnabled);
    c.Clip_Mask = ReadGlobal<uint32_t>(kGClipMask);
    c.Draw_X = ReadGlobal<int32_t>(kGDrawX);
    c.Draw_Y = ReadGlobal<int32_t>(kGDrawY);
    c.static_clip_mask = ReadGlobal<int32_t>(kGStaticClipMask);
    c.Line_List = ReadGlobal<uint32_t>(kGLineList);
    c.bounds_guard = g_bounds_guard;
}

// The dispatchers draw through the impl-selected DrawRows. Both instances are
// compiled from the same body — Opt only (may) change the loop internals.
template <int Opt>
int CtxDraw_SpriteImpl(const BlitContext& c, const void* slp, const int x, const int y,
                       const int width, const int height, const int data_offset,
                       const int outline_offset, const int fog) {
    const Prologue p = PlanRows(y, height, c);
    if (p.h <= 0) return 0;                          // 0x651BD2/0x651BDE/0x651C14
    if (x > c.Max_Span_Px) return 0;                 // 0x651C27
    if (x + width - 1 < c.Min_Span_Px) return 0;     // 0x651C3C
    const uint8_t* base = static_cast<const uint8_t*>(slp);
    const uint8_t* data_hdr = base + data_offset + p.skip4;     // 0x651C48
    const uint8_t* outl_hdr = base + outline_offset + p.skip4;  // 0x651C55
    const bool fog_mode = (fog & 1) != 0;            // 0x651C67
    const bool mirror = (fog & 2) != 0;              // 0x651C97 -> 0x6526E0
    return mirror
        ? DrawRows<true, Opt>(c, base, x, width, p.y, p.h, data_hdr, outl_hdr, fog_mode)
        : DrawRows<false, Opt>(c, base, x, width, p.y, p.h, data_hdr, outl_hdr, fog_mode);
}

int CtxDraw_SpriteRef(const BlitContext& c, const void* slp, const int x, const int y,
                      const int width, const int height, const int data_offset,
                      const int outline_offset, const int fog) {
    return CtxDraw_SpriteImpl<0>(c, slp, x, y, width, height, data_offset, outline_offset, fog);
}
int CtxDraw_SpriteOpt(const BlitContext& c, const void* slp, const int x, const int y,
                      const int width, const int height, const int data_offset,
                      const int outline_offset, const int fog) {
    return CtxDraw_SpriteImpl<1>(c, slp, x, y, width, height, data_offset, outline_offset, fog);
}
int CtxDraw_Sprite(const BlitContext& c, const void* slp, const int x, const int y,
                   const int width, const int height, const int data_offset,
                   const int outline_offset, const int fog) {
    return g_impl ? CtxDraw_SpriteOpt(c, slp, x, y, width, height, data_offset, outline_offset, fog)
                  : CtxDraw_SpriteRef(c, slp, x, y, width, height, data_offset, outline_offset, fog);
}

// ---------------------------------------------------------------------------
// ASMSpecialDraw_Sprite (0x6531E0) — the occluded-unit "spec" pass. Draws the
// sprite clipped to a Shape_Clip_Mask (set via ASMSetStaticClipMask), painting
// only the special-colour fill commands; every other command just skips its
// stream extent. Row spans are flat {left,right} int pairs: the row table holds
// one pointer per row — normal pairs start at ptr+8 walking up, mirror pairs
// at (ptr+4)-8 walking down. Terminators transcribed exactly: the row walk
// stops at a negative left, the fill walk at a value matching 0x4C4B400.

namespace {

// Finds the first pair overlapping the row extent; false = row done.
// 0x653352 normal / 0x6536CC mirror — conditions differ per direction.
template <bool Mirror>
bool SpecFindPair(const int32_t*& pair, const int start_x, const int end_x,
                  const BlitContext& c) {
    for (;;) {
        const int32_t l = pair[0];
        if (l < 0) return false;                     // negative sentinel → row done
        int left = l + c.Draw_X;
        if (left < c.Min_Span_Px) left = c.Min_Span_Px;
        int right = pair[1] + c.Draw_X;
        if (!Mirror) {
            if (right < c.Min_Span_Px) { pair += 2; continue; }   // next pair
            if (left > c.Max_Span_Px) return false;               // row done
            if (right > c.Max_Span_Px) right = c.Max_Span_Px;
            if (end_x < left) return false;                       // row done
            if (start_x <= right) return true;
            pair += 2;                                            // next pair
        } else {
            if (right < c.Min_Span_Px) return false;              // row done
            if (left > c.Max_Span_Px) { pair -= 2; continue; }    // next pair
            if (right > c.Max_Span_Px) right = c.Max_Span_Px;
            if (start_x > right) return false;                    // row done
            if (end_x >= left) return true;
            pair -= 2;                                            // next pair
        }
    }
}

// The clipped special fill against the pair array (0x65352A / 0x6538AA).
// false = row done, true = run consumed (xc advanced past it).
template <bool Mirror>
bool SpecFillRun(const int32_t*& pair, uint8_t* const row_base, int& xc, const int count,
                 const uint32_t scolor, const BlitContext& c) {
    int remaining = count;
    int edge = xc;      // forward: run's left edge; mirror: run's right edge
    for (;;) {
        const int32_t l = pair[0];
        if (l < 0 || (l & 0x04C4B400) != 0) return false;   // sentinels → row done
        int left = l + c.Draw_X;
        if (left < c.Min_Span_Px) left = c.Min_Span_Px;
        if (left > c.Max_Span_Px) {
            // forward: later pairs are larger → row done (0x653561);
            // mirror: earlier pairs are smaller → next pair (0x653987)
            if (!Mirror) return false;
            pair += Mirror ? -2 : 2;
            continue;
        }
        int right = pair[1] + c.Draw_X;
        if (right < c.Min_Span_Px) {
            if (Mirror) return false;                       // 0x6538FB
            pair += 2;                                      // 0x653607
            continue;
        }
        if (right > c.Max_Span_Px) right = c.Max_Span_Px;

        const int run_start = Mirror ? edge - remaining + 1 : edge;
        const int run_end = Mirror ? edge : edge + remaining - 1;
        if (Mirror ? run_start > right : run_end < left) {
            // run entirely beyond the mask → skip the rest of the command
            // (0x6535FA / 0x65397A)
            xc = Mirror ? edge - remaining : edge + remaining;
            return true;
        }
        if (Mirror ? xc < left : xc > right) {
            pair += Mirror ? -2 : 2;                        // next pair (0x653607/653987)
            continue;
        }

        int draw_x;
        int draw_len;
        if (!Mirror) {
            const int lo = xc > left ? xc : left;
            const int hi = run_end < right ? run_end : right;
            draw_x = lo;
            draw_len = hi - lo + 1;
        } else {
            const int hi = xc < right ? xc : right;
            const int lo = run_start > left ? run_start : left;
            draw_x = hi;
            draw_len = hi - lo + 1;
        }
        if (draw_len > 0) {
            // the spec fill is RAW — no mask bake (0x6535D7: eax = 7A4090 only)
            uint8_t* d = row_base + draw_x;
            if (Mirror) {
                for (int j = 0; j < draw_len; ++j) d[-j] = static_cast<uint8_t>(scolor);
            } else {
                memset(d, static_cast<uint8_t>(scolor), static_cast<size_t>(draw_len));
            }
        }

        const int run_right = Mirror ? edge : edge + remaining - 1;
        const int run_left = Mirror ? edge - remaining + 1 : edge;
        const bool consumed = Mirror
            ? draw_x - draw_len + 1 <= run_left
            : draw_x + draw_len - 1 >= run_right;
        if (consumed) {
            xc = Mirror ? edge - remaining : edge + remaining;
            return true;
        }
        // partial: continue against the next pair with the undrawn remainder
        // (the ASM resume 0x6533E0/0x653760 re-derives the full run from the
        // command byte and re-clips — equivalent window arithmetic).
        // The undrawn window's edge is the pixel just beyond the drawn range
        // (mirror descends: last drawn = draw_x - draw_len + 1, so the next
        // is draw_x - draw_len). An earlier -1 here dropped one pixel at
        // every pair boundary on partially-continued mirror fills (the live
        // A/B "mirror occlusion mask" mismatches).
        const int new_edge = Mirror ? draw_x - draw_len : draw_x + draw_len;
        remaining = Mirror ? new_edge - run_left + 1 : run_right - new_edge + 1;
        edge = new_edge;
        pair += Mirror ? -2 : 2;
    }
}

template <bool Mirror, int Opt>
int SpecDrawRows(const BlitContext& c, const uint8_t* slp, const int x, const int width,
                 const int y, const int h, const uint8_t* data_hdr, const uint8_t* outl_hdr) {
    const int x_end = x + width - 1;
    const uint32_t special1 = c.special_color1;
    const uint32_t special2 = c.special_color2;

    for (int i = 0; i < h; ++i) {
        const int row = y + i;
        if (row < c.Draw_Y) continue;                   // 0x6532CB → next row
        if (row > c.static_clip_mask) return 0;         // 0x6532D7 → END

        // row pair pointer (0x6532E3 normal / 0x65365C mirror): one dword per
        // row; mirror reads the dword at +4 and walks the pairs downward.
        const uintptr_t entry_addr = c.Line_List + 4u * static_cast<unsigned>(row - c.Draw_Y)
                                     + (Mirror ? 4u : 0u);
        const uint32_t pair_base = *reinterpret_cast<const uint32_t*>(entry_addr);
        const int32_t* pairs = reinterpret_cast<const int32_t*>(
            Mirror ? pair_base - 8u : pair_base + 8u);

        const uint16_t w1 = *reinterpret_cast<const uint16_t*>(outl_hdr + i * 4);
        const uint16_t w2 = *reinterpret_cast<const uint16_t*>(outl_hdr + i * 4 + 2);
        int start_x;
        int end_x;
        if (!Mirror) {
            if (w1 & 0x8000) continue;
            start_x = x + (w1 & 0x7FFF);
            end_x = x_end - (w2 & 0x7FFF);
        } else {
            if (w2 & 0x8000) continue;
            // mirror swaps the words and uses full 16-bit w1 (no mask — the
            // asm mirror path never tests w1's skip bit)
            start_x = x + (w2 & 0x7FFF);
            end_x = x_end - (uint32_t)w1;
        }

        if (!SpecFindPair<Mirror>(pairs, start_x, end_x, c)) continue;

        uint8_t* row_base = c.Buffer_Line_Ptrs[row];
        const uint8_t* src = slp + *reinterpret_cast<const uint32_t*>(data_hdr + i * 4);
        // the spec walk's dst cursor starts at the row extent's draw edge:
        // left edge forward (7A4014 = row_base + x + w1), right edge mirror
        // (7A4014 = row_base + x_end - w1, descending). The ASM loads
        // dword_7A4014 at 0x653372/0x653738.
        int xc = Mirror ? end_x : start_x;

        // spec interpreter (0x653440 / 0x6537C0): every command class except
        // the special fills just skips its stream extent via sub_653100.
        for (;;) {
            const uint8_t cmd = *src++;
            switch (cmd & 0xF) {
            case 0x0: case 0x1: case 0x2: case 0x3:
            case 0x4: case 0x5: case 0x6: case 0x7:
            case 0x8: case 0x9: case 0xA: case 0xB:
            case 0xC: case 0xD: {
                // loc_653480 (normal) / loc_653800 (mirror): re-decode the
                // command byte with sub_653100 and skip the run
                const uint8_t* p = src - 1;
                const int n = SkipExtent(p);
                src = p;
                xc = Mirror ? xc - n : xc + n;
                break;
            }
            case 0xE:
                switch (cmd >> 4) {
                case 0x0:
                    // normal spec: continue (off_6516C0[0] = 0x653440);
                    // mirror spec: skip (off_651740[0] = 0x653810, roles swapped)
                    if (Mirror) {
                        const int n = SkipExtent(src);
                        xc = Mirror ? xc - n : xc + n;
                    }
                    break;
                case 0x1:
                    // normal spec: skip (off_6516C0[1] = 0x653490);
                    // mirror spec: continue (off_651740[1] = 0x6537C0)
                    if (!Mirror) {
                        const int n = SkipExtent(src);
                        xc = xc + n;
                    }
                    break;
                case 0x2: case 0x3:
                    // 0x2E/0x3E route to the same skip handler in both
                    // directions (off_6516C0[2]/[3], off_651740[2]/[3])
                    {
                        const uint8_t* p = src - 1;
                        const int n = SkipExtent(p);
                        src = p;
                        xc = Mirror ? xc - n : xc + n;
                    }
                    break;
                case 0x4: case 0x5: case 0x6: case 0x7: {
                    const int sbit = ((cmd >> 4) & 2) ? 2 : 1;
                    const uint32_t scolor = ((cmd >> 4) & 2) ? special2 : special1;
                    int n = 1;
                    if (cmd & 0x10) n = *src++;
                    if (c.special_colors_enabled & sbit) {
                        if (!SpecFillRun<Mirror>(pairs, row_base, xc, n, scolor, c))
                            goto next_row;
                    } else {
                        xc = Mirror ? xc - n : xc + n;
                    }
                    break;
                }
                default:
                    break;                              // int3 — benign
                }
                break;
            case 0xF:
                goto next_row;
            default:
                goto next_row;                          // unreachable
            }
        }
    next_row:;
    }
    return 0;
}

} // namespace

template <int Opt>
int CtxSpecialDraw_SpriteImpl(const BlitContext& c, const void* slp, const int x, const int y,
                              const int width, const int height, const int data_offset,
                              const int outline_offset, const int fog) {
    const int last = y + height - 1;
    if (last < c.Min_Line || y > c.Max_Line) return 0;          // 0x6531F2/0x6531FE
    if (last < c.Draw_Y || y > c.static_clip_mask) return 0;    // 0x65320A/0x653216
    const Prologue p = PlanRows(y, height, c);
    if (p.h <= 0) return 0;
    if (x > c.Max_Span_Px) return 0;                            // 0x65325F
    if (x + width - 1 < c.Min_Span_Px) return 0;                // 0x653274
    const uint8_t* base = static_cast<const uint8_t*>(slp);
    const uint8_t* data_hdr = base + data_offset + p.skip4;     // 0x653280
    const uint8_t* outl_hdr = base + outline_offset + p.skip4;  // 0x65328D
    const bool mirror = (fog & 2) != 0;                         // 0x65329D (bit0 unused)
    return mirror
        ? SpecDrawRows<true, Opt>(c, base, x, width, p.y, p.h, data_hdr, outl_hdr)
        : SpecDrawRows<false, Opt>(c, base, x, width, p.y, p.h, data_hdr, outl_hdr);
}

int CtxSpecialDraw_SpriteRef(const BlitContext& c, const void* slp, const int x, const int y,
                             const int width, const int height, const int data_offset,
                             const int outline_offset, const int fog) {
    return CtxSpecialDraw_SpriteImpl<0>(c, slp, x, y, width, height, data_offset, outline_offset, fog);
}
int CtxSpecialDraw_SpriteOpt(const BlitContext& c, const void* slp, const int x, const int y,
                             const int width, const int height, const int data_offset,
                             const int outline_offset, const int fog) {
    return CtxSpecialDraw_SpriteImpl<1>(c, slp, x, y, width, height, data_offset, outline_offset, fog);
}
int CtxSpecialDraw_Sprite(const BlitContext& c, const void* slp, const int x, const int y,
                          const int width, const int height, const int data_offset,
                          const int outline_offset, const int fog) {
    return g_impl ? CtxSpecialDraw_SpriteOpt(c, slp, x, y, width, height, data_offset, outline_offset, fog)
                  : CtxSpecialDraw_SpriteRef(c, slp, x, y, width, height, data_offset, outline_offset, fog);
}

// ---------------------------------------------------------------------------
// A/B verification harness. Runs the ASM blitter and the ctx blitter against
// identical starting state, diffs every touched pixel, and keeps the ASM
// result so the frame stays vanilla. Mismatches are logged with coordinates
// and (capped) dumped as before/asm/ctx BMP tiles.

namespace {

#ifdef EFPATCH_RENDER_VERIFY
struct BackupBox {
    int r0;
    int r1;          // inclusive surface rows
    int c0;
    int c1;          // inclusive columns
    bool valid;
};

BackupBox BackupBoxFor(const BlitContext& c, const int x, const int width, const Prologue& p,
                       const bool spec) {
    BackupBox b;
    b.r0 = p.y;
    b.r1 = p.y + p.h - 1;
    b.c0 = x;
    b.c1 = x + width - 1;
    b.valid = false;
    if (p.h <= 0) return b;
    if (spec && c.Clip_Mask) {
        // the spec pass writes inside the static clip mask's extents
        const int mask_w = *reinterpret_cast<const int32_t*>(c.Clip_Mask);   // Width
        if (c.Draw_Y > b.r0) b.r0 = c.Draw_Y;
        if (c.static_clip_mask < b.r1) b.r1 = c.static_clip_mask;
        if (c.Draw_X < b.c0) b.c0 = c.Draw_X;
        if (c.Draw_X + mask_w - 1 > b.c1) b.c1 = c.Draw_X + mask_w - 1;
    }
    if (b.c0 < c.Min_Span_Px) b.c0 = c.Min_Span_Px;
    if (b.c1 > c.Max_Span_Px) b.c1 = c.Max_Span_Px;
    if (b.r0 < 0) b.r0 = 0;
    if (b.c0 > b.c1 || b.r0 > b.r1) return b;
    b.valid = true;
    return b;
}

std::vector<uint8_t> g_before;
std::vector<uint8_t> g_afterA;
std::vector<uint8_t> g_afterB;

void CopyRegion(const BackupBox& b, const BlitContext& c, std::vector<uint8_t>& out) {
    const int w = b.c1 - b.c0 + 1;
    const int hgt = b.r1 - b.r0 + 1;
    out.resize(static_cast<size_t>(w) * static_cast<size_t>(hgt));
    for (int r = 0; r < hgt; ++r) {
        memcpy(&out[static_cast<size_t>(r) * static_cast<size_t>(w)],
               c.Buffer_Line_Ptrs[b.r0 + r] + b.c0, static_cast<size_t>(w));
    }
}

void RestoreRegion(const BackupBox& b, const BlitContext& c, const std::vector<uint8_t>& src) {
    const int w = b.c1 - b.c0 + 1;
    const int hgt = b.r1 - b.r0 + 1;
    for (int r = 0; r < hgt; ++r) {
        memcpy(c.Buffer_Line_Ptrs[b.r0 + r] + b.c0,
               &src[static_cast<size_t>(r) * static_cast<size_t>(w)], static_cast<size_t>(w));
    }
}

// minimal 8-bit grayscale BMP for mismatch tiles
void DumpBmp(const char* name, const uint8_t* pixels, const int w, const int h) {
    FILE* f = nullptr;
    if (fopen_s(&f, name, "wb") != 0 || !f) return;
    const int stride = (w + 3) & ~3;
    const int palette_entries = 256;
    const int data_size = stride * h;
    const uint32_t bits_offset = 14 + 40 + 4 * palette_entries;
    const uint32_t file_size = bits_offset + static_cast<uint32_t>(data_size);
    uint8_t header[14] = {};
    header[0] = 'B';
    header[1] = 'M';
    *reinterpret_cast<uint32_t*>(header + 2) = file_size;
    *reinterpret_cast<uint32_t*>(header + 10) = bits_offset;
    fwrite(header, 1, sizeof(header), f);
    uint8_t info[40] = {};
    *reinterpret_cast<uint32_t*>(info + 0) = 40;
    *reinterpret_cast<int32_t*>(info + 4) = w;
    *reinterpret_cast<int32_t*>(info + 8) = h;
    *reinterpret_cast<uint16_t*>(info + 12) = 1;
    *reinterpret_cast<uint16_t*>(info + 14) = 8;
    *reinterpret_cast<uint32_t*>(info + 20) = static_cast<uint32_t>(data_size);
    fwrite(info, 1, sizeof(info), f);
    for (int i = 0; i < palette_entries; ++i) {
        const uint8_t entry[4] = { static_cast<uint8_t>(i), static_cast<uint8_t>(i),
                                   static_cast<uint8_t>(i), 0 };
        fwrite(entry, 1, 4, f);
    }
    const uint8_t pad[3] = {};
    const int padding = stride - w;
    for (int r = h - 1; r >= 0; --r) {
        fwrite(pixels + static_cast<size_t>(r) * static_cast<size_t>(w), 1,
               static_cast<size_t>(w), f);
        if (padding > 0) fwrite(pad, 1, static_cast<size_t>(padding), f);
    }
    fclose(f);
}

void DumpTiles(const BackupBox& b, const unsigned long long index,
               const char* name_a = "asm", const char* name_b = "ctx") {
    char dir[MAX_PATH];
    strcpy_s(dir, g_logPath[0] ? g_logPath : "gb-slpblit.log");
    char* slash = strrchr(dir, '\\');
    if (slash) slash[1] = '\0';
    else dir[0] = '\0';
    char name[MAX_PATH];
    const int w = b.c1 - b.c0 + 1;
    const int hgt = b.r1 - b.r0 + 1;
    snprintf(name, sizeof(name), "%sgb-slpab-%02llu-before.bmp", dir, index);
    DumpBmp(name, &g_before[0], w, hgt);
    snprintf(name, sizeof(name), "%sgb-slpab-%02llu-%s.bmp", dir, index, name_a);
    DumpBmp(name, &g_afterA[0], w, hgt);
    snprintf(name, sizeof(name), "%sgb-slpab-%02llu-%s.bmp", dir, index, name_b);
    DumpBmp(name, &g_afterB[0], w, hgt);
}

// Runs asm_fn and the ctx implementation over identical state, diffs, and
// restores the ASM result. Returns the ASM result.
int ABDraw(AsmDrawFn asm_fn, int (*ctx_fn)(const BlitContext&, const void*, int, int, int,
                                          int, int, int, int),
           const void* slp, const int x, const int y, const int width, const int height,
           const int data_offset, const int outline_offset, const int fog,
           const char* site, const bool spec) {
    ++g_abCalls;
    BlitContext c;
    SnapshotGlobals(c);
    const Prologue p = PlanRows(y, height, c);
    const BackupBox box = BackupBoxFor(c, x, width, p, spec);
    if (!box.valid) return asm_fn(slp, x, y, width, height, data_offset, outline_offset, fog);

    const int w = box.c1 - box.c0 + 1;
    const int hgt = box.r1 - box.r0 + 1;

#ifdef EFPATCH_RENDER_TIMING
    std::uint64_t tc0 = qpc_now();
#endif
    CopyRegion(box, c, g_before);                                   // before
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t ta0 = qpc_now();
#endif
    const int result = asm_fn(slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t ta1 = qpc_now();
#endif
    CopyRegion(box, c, g_afterA);                                   // ASM result
    RestoreRegion(box, c, g_before);                                // rewind
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t tb0 = qpc_now();
#endif
    ctx_fn(c, slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t tb1 = qpc_now();
#endif
    CopyRegion(box, c, g_afterB);                                   // ctx result
    RestoreRegion(box, c, g_afterA);                                // continue with the ASM result
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t tc1 = qpc_now();

    g_time[T_AB_ASM].counts += ta1 - ta0; ++g_time[T_AB_ASM].calls;
    if (ta1 - ta0 > g_time[T_AB_ASM].max_counts) g_time[T_AB_ASM].max_counts = ta1 - ta0;
    g_time[T_AB_CTX].counts += tb1 - tb0; ++g_time[T_AB_CTX].calls;
    if (tb1 - tb0 > g_time[T_AB_CTX].max_counts) g_time[T_AB_CTX].max_counts = tb1 - tb0;
    g_time[T_AB_COPIES].counts += (ta0 - tc0) + (tb0 - ta1) + (tc1 - tb1);
    ++g_time[T_AB_COPIES].calls;
    if (tc1 - tc0 > g_time[T_AB_COPIES].max_counts) g_time[T_AB_COPIES].max_counts = tc1 - tc0;
#endif

    // the 99.99% clean case: one memcmp instead of the full byte walk
    if (memcmp(&g_afterA[0], &g_afterB[0], static_cast<size_t>(w) * static_cast<size_t>(hgt)) == 0)
        return result;

    int diff_r = -1;
    int diff_c = -1;
    int diff_a = 0;
    int diff_b = 0;
    int diff_pixels = 0;
    for (int r = 0; r < hgt; ++r) {
        for (int col = 0; col < w; ++col) {
            const uint8_t av = g_afterA[static_cast<size_t>(r) * static_cast<size_t>(w) + col];
            const uint8_t bv = g_afterB[static_cast<size_t>(r) * static_cast<size_t>(w) + col];
            if (av != bv) {
                ++diff_pixels;
                if (diff_r < 0) {
                    diff_r = r;
                    diff_c = col;
                    diff_a = av;
                    diff_b = bv;
                }
            }
        }
    }
    if (diff_r >= 0) {
        ++g_abMismatches;
        g_abLastRow = box.r0 + diff_r;
        g_abLastCol = box.c0 + diff_c;
        if (g_abMismatches <= 32) {
            // sprite-local pixel + the mismatching row's outline words (the
            // outline row index follows the y := 0 clamp: p.y is 0 there)
            const int sprite_x = g_abLastCol - x;
            const int sprite_y = g_abLastRow - p.y;
            const int outl_row = g_abLastRow - p.y;
            uint16_t w1 = 0;
            uint16_t w2 = 0;
            if (outl_row >= 0 && outl_row < height) {
                const uint8_t* outl = static_cast<const uint8_t*>(slp) + outline_offset;
                w1 = *reinterpret_cast<const uint16_t*>(outl + static_cast<size_t>(outl_row) * 4);
                w2 = *reinterpret_cast<const uint16_t*>(outl + static_cast<size_t>(outl_row) * 4 + 2);
            }
            char line[256];
            snprintf(line, sizeof(line),
                     "[SLP] MISMATCH #%llu %s slp=%p xy=(%d,%d) wh=(%dx%d) fog=%X: "
                     "surface (%d,%d) sprite (%d,%d) row w1=%04X w2=%04X npix=%d "
                     "asm=%02X ctx=%02X\r\n",
                     static_cast<unsigned long long>(g_abMismatches), site, slp,
                     x, y, width, height, fog, g_abLastRow, g_abLastCol,
                     sprite_x, sprite_y, w1, w2, diff_pixels, diff_a, diff_b);
            Log(line);
            if (g_abMismatches <= 4) {
                // full replication dump: outline table, the failing row's
                // stream, the live span chain for that row, and the colour
                // state — enough to rebuild the case in the slpdiff harness
                static char big[6144];
                const uint8_t* base = static_cast<const uint8_t*>(slp);
                const int outl_row = g_abLastRow - p.y;
                snprintf(big, sizeof(big), "[SLP] dump: outl_row=%d data_off=%d outl_off=%d\r\n",
                         outl_row, data_offset, outline_offset);
                Log(big);
                size_t off = 0;
                for (int r = 0; r < height && off < sizeof(big) - 16; ++r) {
                    const uint16_t a1 = *reinterpret_cast<const uint16_t*>(
                        base + outline_offset + static_cast<size_t>(r) * 4);
                    const uint16_t a2 = *reinterpret_cast<const uint16_t*>(
                        base + outline_offset + static_cast<size_t>(r) * 4 + 2);
                    off += static_cast<size_t>(snprintf(big + off, sizeof(big) - off,
                                                        "%04X %04X%s", a1, a2,
                                                        (r % 8 == 7 || r == height - 1) ? "\r\n" : "; "));
                }
                Log(big);
                if (outl_row >= 0 && outl_row < height) {
                    const uint32_t row_off = *reinterpret_cast<const uint32_t*>(
                        base + data_offset + static_cast<size_t>(outl_row) * 4);
                    snprintf(big, sizeof(big), "[SLP] row stream @%u:", static_cast<unsigned>(row_off));
                    Log(big);
                    off = 0;
                    const uint8_t* st = base + row_off;
                    for (int k = 0; k < 96 && off < sizeof(big) - 8; ++k) {
                        off += static_cast<size_t>(snprintf(big + off, sizeof(big) - off,
                                                            " %02X", st[k]));
                        if (st[k] == 0x0F) break;
                    }
                    snprintf(big + off, sizeof(big) - off, "\r\n");
                    Log(big);
                    // live span chain for the failing row
                    const int sr = g_abLastRow;
                    if (sr >= c.Min_Line && sr <= c.Max_Line) {
                        off = 0;
                        off += static_cast<size_t>(snprintf(big + off, sizeof(big) - off, "[SLP] spans:"));
                        for (VSpan_Node* n = c.Span_List_Head_Ptrs[sr];
                             n && off < sizeof(big) - 32; n = n->Next) {
                            off += static_cast<size_t>(snprintf(big + off, sizeof(big) - off,
                                                                " [%d..%d]", n->StartPx, n->EndPx));
                        }
                        snprintf(big + off, sizeof(big) - off, "\r\n");
                        Log(big);
                    }
                    snprintf(big, sizeof(big),
                             "[SLP] state: cxform=%08X prim=%08X alt=%08X and0=%08X or0=%08X "
                             "minspan=%d maxspan=%d spec_en=%d\r\n",
                             c.color_xform, c.primary_color_xform, c.alternate_color_xform,
                             c.shadowing_and[0], c.shadowing_or[0],
                             c.Min_Span_Px, c.Max_Span_Px, c.special_colors_enabled);
                    Log(big);
                    off = 0;
                    const uint8_t* xl = reinterpret_cast<const uint8_t*>(c.Xlate_Table);
                    off += static_cast<size_t>(snprintf(big + off, sizeof(big) - off, "[SLP] xlate:"));
                    for (int k = 0; k < 256 && off < sizeof(big) - 16; ++k) {
                        if (xl[k] != static_cast<uint8_t>(k)) {
                            off += static_cast<size_t>(snprintf(big + off, sizeof(big) - off,
                                                                " %02X>%02X", k, xl[k]));
                        }
                    }
                    snprintf(big + off, sizeof(big) - off, "\r\n");
                    Log(big);
                }
            }
            if (g_abDumps < 8) {
                DumpTiles(box, static_cast<unsigned long long>(g_abDumps));
                ++g_abDumps;
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// refab: REFERENCE vs OPTIMIZED ctx verification + the paired-sample timing
// harness. Same structure as ABDraw, but both sides are ctx implementations
// and ZERO divergence is tolerated (the reference already encodes every
// intentional ASM divergence — any ref/opt byte difference is a bug in opt).
// The reference result stays as the frame output. The ref and opt calls are
// QPC-timed within the same call (same sprite, masks, cache state), feeding
// per-path accumulators and the opt/ref ratio ring.

int RefABDraw(int (*ref_fn)(const BlitContext&, const void*, int, int, int,
                            int, int, int, int),
              int (*opt_fn)(const BlitContext&, const void*, int, int, int,
                            int, int, int, int),
              const void* slp, const int x, const int y, const int width, const int height,
              const int data_offset, const int outline_offset, const int fog,
              const char* site, const bool spec) {
    ++g_refabCalls;
    BlitContext c;
    SnapshotGlobals(c);
    const Prologue p = PlanRows(y, height, c);
    const BackupBox box = BackupBoxFor(c, x, width, p, spec);
    if (!box.valid) return ref_fn(c, slp, x, y, width, height, data_offset, outline_offset, fog);

    const int w = box.c1 - box.c0 + 1;
    const int hgt = box.r1 - box.r0 + 1;

#ifdef EFPATCH_RENDER_TIMING
    std::uint64_t tc0 = qpc_now();
#endif
    CopyRegion(box, c, g_before);                                   // before
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t tr0 = qpc_now();
#endif
    const int result = ref_fn(c, slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t tr1 = qpc_now();
#endif
    CopyRegion(box, c, g_afterA);                                   // REF result
    RestoreRegion(box, c, g_before);                                // rewind
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t to0 = qpc_now();
#endif
    opt_fn(c, slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t to1 = qpc_now();
#endif
    CopyRegion(box, c, g_afterB);                                   // OPT result
    RestoreRegion(box, c, g_afterA);                                // continue with REF
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t tc1 = qpc_now();

    g_time[T_REFAB_REF].counts += tr1 - tr0; ++g_time[T_REFAB_REF].calls;
    if (tr1 - tr0 > g_time[T_REFAB_REF].max_counts) g_time[T_REFAB_REF].max_counts = tr1 - tr0;
    g_time[T_REFAB_OPT].counts += to1 - to0; ++g_time[T_REFAB_OPT].calls;
    if (to1 - to0 > g_time[T_REFAB_OPT].max_counts) g_time[T_REFAB_OPT].max_counts = to1 - to0;
    g_time[T_REFAB_COPIES].counts += (tr0 - tc0) + (to0 - tr1) + (tc1 - to1);
    ++g_time[T_REFAB_COPIES].calls;
    if (tc1 - tc0 > g_time[T_REFAB_COPIES].max_counts) g_time[T_REFAB_COPIES].max_counts = tc1 - tc0;

    // paired opt/ref ratio (64 = 1.00x), saturating
    const std::uint64_t ref_counts = tr1 - tr0 ? (tr1 - tr0) : 1;
    std::uint64_t ratio = ((to1 - to0) * 64) / ref_counts;
    if (ratio > 0xFFFF) ratio = 0xFFFF;
    g_refabRatio[g_refabRatioIdx & (kRatioRing - 1)] = static_cast<std::uint16_t>(ratio);
    ++g_refabRatioIdx;
    ++g_refabRatioSamples;
#endif

    // the clean case: one memcmp
    if (memcmp(&g_afterA[0], &g_afterB[0], static_cast<size_t>(w) * static_cast<size_t>(hgt)) == 0)
        return result;

    int diff_r = -1;
    int diff_c = -1;
    int diff_a = 0;
    int diff_b = 0;
    int diff_pixels = 0;
    for (int r = 0; r < hgt; ++r) {
        for (int col = 0; col < w; ++col) {
            const uint8_t av = g_afterA[static_cast<size_t>(r) * static_cast<size_t>(w) + col];
            const uint8_t bv = g_afterB[static_cast<size_t>(r) * static_cast<size_t>(w) + col];
            if (av != bv) {
                ++diff_pixels;
                if (diff_r < 0) {
                    diff_r = r;
                    diff_c = col;
                    diff_a = av;
                    diff_b = bv;
                }
            }
        }
    }
    if (diff_r >= 0) {
        ++g_refabMismatches;
        g_refabLastRow = box.r0 + diff_r;
        g_refabLastCol = box.c0 + diff_c;
        if (g_refabMismatches <= 32) {
            const int sprite_x = g_refabLastCol - x;
            const int sprite_y = g_refabLastRow - p.y;
            uint16_t w1 = 0;
            uint16_t w2 = 0;
            if (sprite_y >= 0 && sprite_y < height) {
                const uint8_t* outl = static_cast<const uint8_t*>(slp) + outline_offset;
                w1 = *reinterpret_cast<const uint16_t*>(outl + static_cast<size_t>(sprite_y) * 4);
                w2 = *reinterpret_cast<const uint16_t*>(outl + static_cast<size_t>(sprite_y) * 4 + 2);
            }
            char line[256];
            snprintf(line, sizeof(line),
                     "[SLP] REFAB MISMATCH #%llu %s slp=%p xy=(%d,%d) wh=(%dx%d) fog=%X: "
                     "surface (%d,%d) sprite (%d,%d) row w1=%04X w2=%04X npix=%d "
                     "ref=%02X opt=%02X\r\n",
                     static_cast<unsigned long long>(g_refabMismatches), site, slp,
                     x, y, width, height, fog, g_refabLastRow, g_refabLastCol,
                     sprite_x, sprite_y, w1, w2, diff_pixels, diff_a, diff_b);
            Log(line);
            if (g_refabDumps < 8) {
                DumpTiles(box, static_cast<unsigned long long>(g_refabDumps), "ref", "opt");
                ++g_refabDumps;
            }
        }
    }
    return result;
}

// [P1-VERIFY] verifies the pending draw: full-row ctx replay vs the vanilla
// post-slice, then per-band clipped replays vs the vanilla post-slice rows.
static void VerifyPendingDraw()
{
    VerifyEntry& e = g_vEntry;
    uint8_t** rows = const_cast<uint8_t**>(e.ctx.Buffer_Line_Ptrs);
    const int xw = e.slice_xw;
    int full_diffs = 0, fr = -1, fc = -1;
    uint8_t fa = 0, fb = 0;
    // full-draw ctx replay vs the vanilla post-slice
    for (int r = e.y; r < e.y + e.slice_rows; ++r)
        memcpy(rows[r], &e.pre[(size_t)(r - e.y) * xw], xw);
    CtxDraw_SpriteOpt(e.ctx, e.slp, e.x, e.y, e.w, e.h, e.data_off, e.outline_off, e.fog);
    for (int r = e.y; r < e.y + e.slice_rows; ++r) {
        for (int x = 0; x < xw; ++x) {
            const uint8_t cv = rows[r][x];
            const uint8_t vv = e.post[(size_t)(r - e.y) * xw + x];
            if (cv != vv) {
                ++full_diffs;
                if (fr < 0) { fr = r; fc = x; fa = cv; fb = vv; }
            }
        }
    }
    // per-band clipped replays: bands = workers + 1 over [Min_Line, Max_Line]
    int band_diff_total = 0, band_checked_rows = 0;
    const int total_rows = e.ctx.Max_Line + 1 - e.ctx.Min_Line;
    const int nb = bandpool::worker_count() + 1;
    const int base = total_rows / nb, rem = total_rows % nb;
    for (int bd = 0; bd < nb; ++bd) {
        const int blo = e.ctx.Min_Line + bd * base + (bd < rem ? bd : rem);
        const int bhi = blo + base + (bd < rem ? 1 : 0);
        for (int r = e.y; r < e.y + e.slice_rows; ++r)
            memcpy(rows[r], &e.pre[(size_t)(r - e.y) * xw], xw);
        BlitContext bc = e.ctx;
        bc.Min_Line = blo;
        bc.Max_Line = bhi - 1;
        CtxDraw_SpriteOpt(bc, e.slp, e.x, e.y, e.w, e.h, e.data_off, e.outline_off, e.fog);
        const int clo = blo > e.y ? blo : e.y;
        const int chi = bhi < e.y + e.slice_rows ? bhi : e.y + e.slice_rows;
        int draw_lo = -1, draw_hi = -1;   // rows the clipped replay actually wrote
        for (int r = clo; r < chi; ++r) {
            // classify the row: pre-state (drew nothing) / post-state (drew
            // like vanilla) / other (wrote something different)
            int cls = -1;
            if (memcmp(rows[r], &e.post[(size_t)(r - e.y) * xw], xw) == 0) cls = 0;
            else if (memcmp(rows[r], &e.pre[(size_t)(r - e.y) * xw], xw) == 0) cls = 1;
            if (cls >= 0) {
                if (draw_lo < 0) draw_lo = r;
                draw_hi = r + 1;
                if (cls == 1) ++band_diff_total;
                ++band_checked_rows;
            } else {
                ++band_diff_total;
                if (band_diff_total <= 3) {
                    char dline[256];
                    snprintf(dline, sizeof(dline),
                             "[SLP] verify band %d: row %d wrote UNKNOWN data "
                             "(neither pre nor vanilla post) clip=[%d,%d)\r\n",
                             bd, r, blo, bhi);
                    Log(dline);
                }
                ++band_checked_rows;
            }
        }
        if (bd == 0 || band_diff_total) {
            BlitContext pc = e.ctx;
            pc.Min_Line = blo;
            pc.Max_Line = bhi - 1;
            const Prologue pp = PlanRows(e.y, e.h, pc);
            char dline[256];
            snprintf(dline, sizeof(dline),
                     "[SLP] verify band %d clip=[%d,%d): drew rows [%d,%d), "
                     "band-diff %d / %d checked, draw y=%d h=%d "
                     "PlanRows y=%d h=%d\r\n",
                     bd, blo, bhi,
                     draw_lo < 0 ? -1 : draw_lo, draw_hi,
                     band_diff_total, band_checked_rows,
                     e.y, e.h, pp.y, pp.h);
            Log(dline);
        }
    }
    char line[256];
    snprintf(line, sizeof(line),
             "[SLP] verify draw %d: rows [%d,%d) full-diff %d band-diff %d / %d checked\r\n",
             g_verifyDrawsDone + 1, e.y, e.y + e.slice_rows,
             full_diffs, band_diff_total, band_checked_rows);
    Log(line);
    if (full_diffs && g_verifyDrawsDone < 4) {
        snprintf(line, sizeof(line),
                 "[SLP] verify first full diff: row %d col %d ctx=%02X asm=%02X\r\n",
                 fr, fc, fa, fb);
        Log(line);
    }
    g_verifyFullDiffs += full_diffs;
    g_verifyBandDiffs += band_diff_total;
    g_verifyBandChecked += band_checked_rows;
    ++g_verifyDrawsDone;
    // restore the vanilla post state
    for (int r = e.y; r < e.y + e.slice_rows; ++r)
        memcpy(rows[r], &e.post[(size_t)(r - e.y) * xw], xw);
}
#endif   // EFPATCH_RENDER_VERIFY

#ifdef EFPATCH_RENDER_TIMING
// Periodic count report (every 64K draw calls, render thread). TIMING
// INSTRUMENTATION - the whole mechanism (tickers, windows, output) gates
// out with the measurement layer; the A/B/refab rows inside additionally
// require EFPATCH_RENDER_VERIFY.
void MaybePeriodicReport() {
    if ((g_drawCalls & 0xFFFF) != 0) return;    char line[160];
#ifdef EFPATCH_RENDER_VERIFY
    if (g_mode == BLIT_MODE_AB) {
        snprintf(line, sizeof(line),
                 "[SLP] A/B: %llu calls, %llu mismatches (last %d,%d)\r\n",
                 static_cast<unsigned long long>(g_abCalls),
                 static_cast<unsigned long long>(g_abMismatches),
                 g_abLastRow, g_abLastCol);
    } else if (g_mode == BLIT_MODE_REFAB) {
        snprintf(line, sizeof(line),
                 "[SLP] refab: %llu calls, %llu mismatches (last %d,%d, impl %s)\r\n",
                 static_cast<unsigned long long>(g_refabCalls),
                 static_cast<unsigned long long>(g_refabMismatches),
                 g_refabLastRow, g_refabLastCol, g_impl ? "opt" : "ref");
    } else
#endif   // EFPATCH_RENDER_VERIFY
    {
        uint64_t draws = g_drawCalls, specs = g_specCalls;
        for (int s = 0; s < bandpool::kMaxWorkers; ++s) {
            draws += g_slotDrawCalls[s];
            specs += g_slotSpecCalls[s];
        }
        snprintf(line, sizeof(line), "[SLP] mode %d impl %d: %llu draws, %llu spec draws\r\n",
                 static_cast<int>(g_mode), g_impl,
                 static_cast<unsigned long long>(draws),
                 static_cast<unsigned long long>(specs));
    }
    Log(line);
}
#endif   // EFPATCH_RENDER_TIMING - the periodic count report is timing instrumentation

} // namespace

int __cdecl DispatchDraw_Sprite(void* slp, int x, int y, int width, int height,
                                int data_offset, int outline_offset, int fog) {
    // The periodic-report tickers + the count report are timing
    // instrumentation (EFPATCH_RENDER_TIMING) - gated with the counters
    // they feed.
#ifdef EFPATCH_RENDER_TIMING
    {
        const int slot = bandpool::this_thread_slot();
        if (slot >= 0) ++g_slotDrawCalls[slot];
        else { ++g_drawCalls; MaybePeriodicReport(); }
    }
#endif
    // [P1-VERIFY] per-draw band-replay verification: pre-snapshot, run the
    // vanilla path, then verify the ctx full-draw replay AND per-band clipped
    // replays against the vanilla result. The frame stays vanilla; the band
    // replay never spills outside the draw's own rows.
#ifdef EFPATCH_RENDER_VERIFY
    if (g_verifyArmed && g_verifyCount < kVerifyDraws) {
        BlitContext vc;
        SnapshotGlobals(vc);
        const int rowcap = vc.Max_Line + 1;
        int slice_rows = 0;
        const int xw = vc.Max_Span_Px + 1;
        if (y >= 0 && y < rowcap) {
            slice_rows = (y + height <= rowcap) ? height : rowcap - y;
            g_vEntry.ctx = vc;
            g_vEntry.slp = slp;
            g_vEntry.x = x; g_vEntry.y = y; g_vEntry.w = width; g_vEntry.h = height;
            g_vEntry.data_off = data_offset; g_vEntry.outline_off = outline_offset;
            g_vEntry.fog = fog;
            g_vEntry.slice_rows = slice_rows;
            g_vEntry.slice_xw = xw;
            g_vEntry.pre.resize((size_t)slice_rows * xw);
            g_vEntry.post.resize((size_t)slice_rows * xw);
            for (int r = 0; r < slice_rows; ++r)
                memcpy(&g_vEntry.pre[(size_t)r * xw], vc.Buffer_Line_Ptrs[y + r], xw);
            ++g_verifyCount;
            const int r = asmdraw_sprite(slp, x, y, width, height, data_offset,
                                         outline_offset, fog);
            for (int rr = 0; rr < slice_rows; ++rr)
                memcpy(&g_vEntry.post[(size_t)rr * xw], vc.Buffer_Line_Ptrs[y + rr], xw);
            VerifyPendingDraw();
            ++g_verifyDrawsDone;
            if (g_verifyCount >= kVerifyDraws) {
                g_verifyArmed = false;
                char line[192];
                snprintf(line, sizeof(line),
                         "[SLP] verify done: %d draws, full-diff %d, band-diff %d / %d checked rows\r\n",
                         g_verifyDrawsDone, g_verifyFullDiffs, g_verifyBandDiffs,
                         g_verifyBandChecked);
                Log(line);
            }
            return r;
        }
    }
#endif   // EFPATCH_RENDER_VERIFY
    switch (g_mode) {
    case BLIT_MODE_CTX: {
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t0 = qpc_now();
#endif
        BlitContext c;
        SnapshotGlobals(c);
        const int r = g_impl ? CtxDraw_SpriteOpt(c, slp, x, y, width, height, data_offset, outline_offset, fog)
                             : CtxDraw_SpriteRef(c, slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t1 = qpc_now();
        TimeAcc& a = time_acc(g_impl ? T_CTXOPT : T_CTXREF);
        a.counts += t1 - t0; ++a.calls;
        if (t1 - t0 > a.max_counts) a.max_counts = t1 - t0;
#endif
        return r;
    }
#ifdef EFPATCH_RENDER_VERIFY
    case BLIT_MODE_REFAB:
        return RefABDraw(CtxDraw_SpriteRef, CtxDraw_SpriteOpt, slp, x, y, width, height,
                         data_offset, outline_offset, fog, "draw", false);
    case BLIT_MODE_AB:
        return ABDraw(asmdraw_sprite, &CtxDraw_Sprite, slp, x, y, width, height,
                      data_offset, outline_offset, fog, "draw", false);
#endif
    default: {
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t0 = qpc_now();
#endif
        const int r = asmdraw_sprite(slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t1 = qpc_now();
        TimeAcc& a = time_acc(T_ASM);
        a.counts += t1 - t0; ++a.calls;
        if (t1 - t0 > a.max_counts) a.max_counts = t1 - t0;
#endif
        return r;
    }
    }
}

int __cdecl DispatchSpecialDraw_Sprite(void* slp, int x, int y, int width, int height,
                                       int data_offset, int outline_offset, int fog) {
#ifdef EFPATCH_RENDER_TIMING
    {
        const int slot = bandpool::this_thread_slot();
        if (slot >= 0) ++g_slotSpecCalls[slot];
        else ++g_specCalls;
    }
#endif
    switch (g_mode) {
    case BLIT_MODE_CTX: {
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t0 = qpc_now();
#endif
        BlitContext c;
        SnapshotGlobals(c);
        const int r = g_impl ? CtxSpecialDraw_SpriteOpt(c, slp, x, y, width, height, data_offset, outline_offset, fog)
                             : CtxSpecialDraw_SpriteRef(c, slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t1 = qpc_now();
        TimeAcc& a = time_acc(g_impl ? T_CTXOPT : T_CTXREF);
        a.counts += t1 - t0; ++a.calls;
        if (t1 - t0 > a.max_counts) a.max_counts = t1 - t0;
#endif
        return r;
    }
#ifdef EFPATCH_RENDER_VERIFY
    case BLIT_MODE_REFAB:
        return RefABDraw(CtxSpecialDraw_SpriteRef, CtxSpecialDraw_SpriteOpt, slp, x, y, width,
                         height, data_offset, outline_offset, fog, "spec", true);
    case BLIT_MODE_AB:
        return ABDraw(asmspecial_draw_sprite, &CtxSpecialDraw_Sprite, slp, x, y, width,
                      height, data_offset, outline_offset, fog, "spec", true);
#endif
    default: {
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t0 = qpc_now();
#endif
        const int r = asmspecial_draw_sprite(slp, x, y, width, height, data_offset,
                                             outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t1 = qpc_now();
        TimeAcc& a = time_acc(T_ASM);
        a.counts += t1 - t0; ++a.calls;
        if (t1 - t0 > a.max_counts) a.max_counts = t1 - t0;
#endif
        return r;
    }
    }
}

void set_mode(const int mode) { g_mode = static_cast<BlitMode>(mode); }
int get_mode() { return static_cast<int>(g_mode); }
void set_impl(const int impl) { g_impl = impl ? 1 : 0; }
int get_impl() { return g_impl; }
#ifdef EFPATCH_RENDER_VERIFY
void arm_verify() { g_verifyArmed = true; g_verifyCount = 0; }
#endif
void set_bounds_guard(const int on) { g_bounds_guard = on ? 1 : 0; }
int bounds_guard() { return g_bounds_guard; }
#ifdef EFPATCH_RENDER_VERIFY
uint64_t ab_calls() { return g_abCalls; }
uint64_t ab_mismatches() { return g_abMismatches; }
uint64_t ab_last_mismatch_row() { return static_cast<uint64_t>(g_abLastRow); }
uint64_t ab_last_mismatch_col() { return static_cast<uint64_t>(g_abLastCol); }
uint64_t refab_calls() { return g_refabCalls; }
uint64_t refab_mismatches() { return g_refabMismatches; }
#endif

int write_stats(char* out, int cap) {
#if !defined(EFPATCH_RENDER_TIMING) && !defined(EFPATCH_RENDER_VERIFY)
    (void)out; (void)cap;
    return 0;
#else
    if (!out || cap <= 0) return 0;
    int off = 0;
    auto app = [&](const char* fmt, ...) {
        if (off >= cap - 1) return;
        va_list ap;
        va_start(ap, fmt);
        off += _vsnprintf_s(out + off, static_cast<size_t>(cap - off), _TRUNCATE, fmt, ap);
        va_end(ap);
        if (off < 0 || off > cap - 1) off = cap - 1;
    };
#ifdef EFPATCH_RENDER_TIMING
    // merge the pool-worker timing rows first (chat commands run on the render
    // thread between frames — every worker is parked behind the join barrier)
    merge_slot_time();

    static const char* const slot_names[T_SLOTS] = {
        "asm (vanilla)", "ctx ref (prod)", "ctx opt (prod)",
        "ab: asm", "ab: ctx", "refab: ref", "refab: opt",
        "ab: copies+diff", "refab: copies+diff",
    };
    app("path, calls, total_ms, avg_us, max_ms\n");
    for (int s = 0; s < T_SLOTS; ++s) {
        const TimeAcc& a = g_time[s];
        if (!a.calls) continue;
        const double ms = static_cast<double>(a.counts) / g_countsPerMs;
        const double avg_us = ms * 1000.0 / static_cast<double>(a.calls);
        const double mx = static_cast<double>(a.max_counts) / g_countsPerMs;
        app("%-16s %9llu %9.2f %9.2f %7.3f\n", slot_names[s],
            static_cast<unsigned long long>(a.calls), ms, avg_us, mx);
    }

    // refab ratio distribution from the ring (oldest first)
    const std::uint64_t samples = g_refabRatioSamples < kRatioRing
        ? g_refabRatioSamples : kRatioRing;
    if (samples) {
        static std::vector<std::uint32_t> sorted;
        sorted.clear();
        for (std::uint64_t i = 0; i < samples; ++i)
            sorted.push_back(g_refabRatio[(g_refabRatioIdx - samples + i) & (kRatioRing - 1)]);
        std::sort(sorted.begin(), sorted.end());
        const auto pct = [&](double p) {
            const size_t idx = static_cast<size_t>(p * (sorted.size() - 1));
            return sorted[idx];
        };
        app("refab opt/ref (64=1.00x): med %.2f p90 %.2f p99 %.2f max %.2f\n",
            pct(0.50) / 64.0, pct(0.90) / 64.0, pct(0.99) / 64.0,
            sorted.back() / 64.0);
#ifdef EFPATCH_RENDER_VERIFY
        app("samples %llu | refab %llu calls %llu mism\n", static_cast<unsigned long long>(samples),
            static_cast<unsigned long long>(g_refabCalls),
            static_cast<unsigned long long>(g_refabMismatches));
#else
        app("samples %llu\n", static_cast<unsigned long long>(samples));
#endif
    }
#endif   // EFPATCH_RENDER_TIMING
#ifdef EFPATCH_RENDER_VERIFY
    app("ab: %llu calls, %llu mismatches\n",
        static_cast<unsigned long long>(g_abCalls),
        static_cast<unsigned long long>(g_abMismatches));
    app("refab: %llu calls, %llu mismatches\n",
        static_cast<unsigned long long>(g_refabCalls),
        static_cast<unsigned long long>(g_refabMismatches));
#endif   // EFPATCH_RENDER_VERIFY
    return off;
#endif
}

void initializeSlpBlit(HMODULE module) {
    SetLogPath(module);

    // env override so the mode can be forced without UI plumbing; the chat
    // command /slpblit [asm|ctx|ab|refab] toggles at runtime. The compiled
    // default is CTX + impl OPT (2026-12-14); an explicit env value selects
    // that mode, an unrecognized value leaves the default untouched.
    char env[16] = {};
    size_t len = 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_SLPBLIT") && len > 0) {
        if (!_stricmp(env, "ctx")) g_mode = BLIT_MODE_CTX;
#ifdef EFPATCH_RENDER_VERIFY
        else if (!_stricmp(env, "ab")) g_mode = BLIT_MODE_AB;
        else if (!_stricmp(env, "refab")) g_mode = BLIT_MODE_REFAB;
#endif
        else if (!_stricmp(env, "asm")) g_mode = BLIT_MODE_ASM;
    }

    // implementation selection inside CTX/REFAB: EFPATCH_SLPBLIT_IMPL=ref|opt
    // (default opt = the shipped optimization; "ref" selects the reference).
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_SLPBLIT_IMPL") && len > 0) {
        if (!_stricmp(env, "opt")) g_impl = 1;
        else if (!_stricmp(env, "ref")) g_impl = 0;
    }
    // graceful bounds guard: EFPATCH_SLPBLIT_GUARD=1 (default off = bit-
    // faithful to the original, overruns included); /slpblit guard toggles.
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_SLPBLIT_GUARD") && len > 0) {
        g_bounds_guard = (!_stricmp(env, "1") || !_stricmp(env, "on")) ? 1 : 0;
    }

    // timing base (QPC — the rendertiming.cpp source). g_countsPerMs holds
    // COUNTS per millisecond (divide QPC deltas by it to get ms).
#ifdef EFPATCH_RENDER_TIMING
    g_countsPerMs = static_cast<double>(qpc_freq()) / 1000.0;
#endif

    // collision check: refuse if another patch already redirected these calls
    // (rendertiming hooks the shape_draw/mirror ENTRIES — the internal call
    // sites stay untouched, so the trampoline and these redirects coexist)
    constexpr std::uintptr_t kShapeDrawSite = 0x00543238;    // TShape::shape_draw
    constexpr std::uintptr_t kShapeMirrorSite = 0x005433F4;  // TShape::shape_mirror
    bool ok = true;
    if (*reinterpret_cast<const uint8_t*>(kShapeDrawSite) == 0xE9
        || *reinterpret_cast<const uint8_t*>(kShapeMirrorSite) == 0xE9) {
        Log("[SLP] refusing call-site redirect: shape_draw/mirror sites pre-hooked\r\n");
        ok = false;
    }
    if (ok) {
        setHookCall(reinterpret_cast<void*>(kShapeDrawSite),
                    reinterpret_cast<void*>(&DispatchDraw_Sprite));
        setHookCall(reinterpret_cast<void*>(kShapeMirrorSite),
                    reinterpret_cast<void*>(&DispatchDraw_Sprite));
        Log("[SLP] ctx blitter wired: TShape::shape_draw 0x543238, shape_mirror 0x54333F4; "
            "the replay sites route through rendertiming's stage wrappers\r\n");
    }

    static const char* const kModeNames[] = { "asm (fallback)", "ctx", "A/B verify", "REFAB verify" };
    char line[128];
    snprintf(line, sizeof(line), "[SLP] mode: %s, impl: %s\r\n",
             kModeNames[static_cast<int>(g_mode)], g_impl ? "opt" : "ref");
    Log(line);
}

} // namespace slpblit
