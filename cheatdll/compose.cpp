// compose.cpp — [P3-RETRY] the stage-6 compose, docs/rendering-mt-analysis.md
// §5.3 (retry design). See compose.h for the design summary.
//
// Ground truth transcribed here (instruction-exact):
//   TDrawArea::PtrSpanCopy 0x004738F0 (battlegrounds_x2.lst 195815..,
//   decompile .c:136792):
//   - validity block 0x00473900..0x0047397C: src rect inside
//     [0, src->Width) x [0, src->Height), left<=right, top<=bottom;
//     dest_x in [0, dest->Width), dest_y in [0, dest->Height);
//     rows = bottom - top + 1 (INCLUSIVE bottom), clipped down to
//     dest->Height - dest_y when dest_y + rows overflows.
//   - TDrawArea::Lock(dest) guard: only when DrawSystem->DrawType == 2
//     (byte +0x3C). SKIPPED here by design: the compose call site runs with
//     render_area already locked by draw_view (0x0060C001, mode 0xA holds
//     it across view_function_terrain), the pixel copy reads neither Bits
//     nor Pitch, and per-band engine calls were the exact P3 failure.
//   - row loop 0x004739CE: src row starts at src_rect->top, dst row at
//     dest_y, both advance in lockstep; row bases from the two areas'
//     CurDisplayOffsets tables ([+0xC0]) + src_rect->left / dest_x.
//   - span walk 0x004739F0: chain = SpanListPtrs[SRC row] ([ebx+eax*4]);
//     node fields Next [+0], StartPx [+8], EndPx [+0xC]; copy length =
//     EndPx - StartPx + 1 (INCLUSIVE end, `inc ecx`). The alignment-split
//     rep movsb/movsd/rep movsb body is memcpy's job here.
//
// Hazards (do not rediscover — docs §5.3 / P3 post-mortem):
//   never call the original PtrSpanCopy from a band (Lock/rebase race);
//   inclusive bottom / inclusive span end; the mask rows are the only
//   definition of what to copy (no unmasked ranges); compose stays between
//   Merge_n_Align/mask build and stage 8 (the existing call site enforces
//   this — it IS the engine's call site).

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "compose.h"
#include "bandpool.h"
#include "spritereplay.h"

namespace {

    // Log (same pattern as rendertiming.cpp / spritereplay.cpp) -> gb-compose.log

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
        lstrcpyA(name, "gb-compose.log");
    }

    // ---------------------------------------------------------------------------
    // Config.

    bool g_mtOn = true;   // kill switch (EFPATCH_COMPOSE_MT=0 / /compose off);
                          // default ON — the gate is spritereplay::mt_ready()

    // Mask-region clamp diagnostics (see capture): frames where the rect's
    // rows exceeded the mask's maintained region — the zoom-transition crash
    // case, now skipped instead of walked.
    std::uint64_t g_clampFrames = 0;
    int g_clampLogCount = 0;

    // [COMPOSE-AUTO] state (see compose.h). While armed the rotating gate
    // overrides the manual kill switch in mt_active().
    int  g_autoWindows = 0;   // 0 = off; N >= 2 = flip every N windows
    bool g_autoCompOn = true; // rotation starts ON
    int  g_autoCount = 0;

    // ---------------------------------------------------------------------------
    // The span walk.

    // Typed access throughout: TSpan_List_Manager / VSpan_Node from
    // idb_types.h are VERIFIED against the engine (the offsets derived from
    // the struct definitions match every access in the listing):
    //   AddSpan        0x00547880: heads = Line_Head_Ptrs[Line] read/written;
    //                  Line_Tail_Ptrs / LeftMostPx / RightMostPx / Span_Count
    //                  same row indexing; Line range-checked against
    //                  [Min_Line..Max_Line]; px clamped to
    //                  [Min_Span_Px..Max_Span_Px]
    //   SetSpanRegions 0x00547770: clamps MinL/MaxL into [0, Num_Lines) and
    //                  MinS/MaxS into [0, Num_Pixels) before storing
    //                  Min_Line / Max_Line / Min_Span_Px / Max_Span_Px
    //   ResetAll       0x005477E0: zeroes Num_Lines entries of the four row
    //                  arrays every frame, bumps Reset_Count (0x0047477E6)
    //   compose site   0x0060F233: passes [mask+3Ch] = Line_Head_Ptrs
    //   TSpan_Node_List is a 15-field zone allocator (0x3C bytes:
    //   Zone_Ptrs..Reset_Count), so Line_Head_Ptrs lands at +0x3C; the ctor
    //   stores match by name (Max_Zones = 8, Element_Size = 16 = the
    //   16-byte VSpan_Node, Default_Grow_Size = Height*16).

    // VSpan_Node (idb_types.h "455"): Next [+0], Prev [+4], StartPx [+8],
    // EndPx [+0xC] — verified directly against the vanilla walk (0x004739F2
    // mov eax,[ebx+8] / 0x004739F9 mov ecx,[ebx+0Ch] / 0x00473A1E mov
    // ebx,[ebx]). The idb struct has exactly this layout; alias it so the
    // band body stays readable.
    using MaskSpanNode = VSpan_Node;

    // Per-frame geometry, captured once on the render thread inside the
    // render lock (draw_view mode 0xA). Workers touch nothing else: the row
    // TABLES are stable for the whole compose window (only Merge_n_Align /
    // Update_Render_Pointers rewrite them, both outside this window and
    // under the same lock).
    struct ComposeJob {
        void** src_rows;             // src ->CurDisplayOffsets  (TDrawArea +0xC0)
        void** dst_rows;             // dest->CurDisplayOffsets
        unsigned __int8** spans;     // Master_Clip_Mask->Line_Head_Ptrs —
                                     // indexed by the SOURCE row (0x004739E9)
        int left;                    // src_rect->left
        int src_y0;                  // src_rect->top
        int dest_x;
        int dest_y;
        int rows;                    // bottom - top + 1, pre-clipped (>= 1)
        int span_y0;                 // walk window INTERSECTED with the mask
        int span_rows;               // region [Min_Line..Max_Line] — the only
                                     // rows whose heads the engine maintains
        int bands;
    };

    // The vanilla validity block (0x00473900..0x004739A1), instruction-exact
    // INCLUDING the DrawType-2 dest lock (see that comment). Returns false
    // exactly when the vanilla returns without copying, and also when the
    // mask bounds cannot be established safely (caller runs vanilla instead).
    bool capture(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                 tagRECT* src_rect, unsigned __int8** spans,
                 const TSpan_List_Manager* mask_mgr, ComposeJob& j) {
        if (src_rect->left < 0) return false;
        if (src_rect->left > src_rect->right || src_rect->right >= src->Width) return false;
        if (src_rect->top < 0) return false;
        if (src_rect->top > src_rect->bottom || src_rect->bottom >= src->Height) return false;
        // INCLUSIVE bottom (0x00473941: sub eax, ecx / inc eax)
        int rows = src_rect->bottom - src_rect->top + 1;
        if (dest_x < 0 || dest_x >= dest->Width) return false;
        if (dest_y < 0 || dest_y >= dest->Height) return false;
        if (dest_y + rows > dest->Height)               // 0x00473971..0x00473979
            rows = dest->Height - dest_y;

        // vanilla 0x0047397C..0x004739A1: when the source area's DrawSystem
        // runs DrawType 2 (DDraw), Lock the DEST before the walk. For
        // render_area at 1x this is a no-op (draw_view holds the lock, Bits
        // already set -> Lock returns without touching anything). For the
        // gameplay-zoom ALT surface it is ESSENTIAL: TDrawArea::Unlock
        // clears Bits after every present (0x00472B47: mov [esi+8], 0), so
        // the alt sits UNLOCKED during the render frame, and this Lock
        // performs the real DDraw lock plus — when the surface moved since
        // the last lock (Bits != LastBits, 0x00472B00) — SetAccessOffsets,
        // REBUILDING CurDisplayOffsets. Skipping it made the bands copy
        // through the stale row table of a re-created/moved surface: the
        // writes landed on freed heap (smashing the mask node pool ->
        // "valid pointer, garbage contents" chain nodes in other bands).
        // ONE call on the main thread BEFORE capture/fork: no per-band
        // engine calls (the P3 hazard was concurrent per-band locks); the
        // lock stays held exactly as long as vanilla keeps it.
        if (src->DrawSystem && src->DrawSystem->DrawType == 2) {
            if (!TDrawArea__Lock(dest, "PtrSpanCopy", 1))
                return false;   // vanilla early-outs here too (0x0047399B)
        }

        // Mask-region bound. Without the manager we cannot prove heads[row]
        // is maintained for the rect's rows — refuse (caller runs vanilla).
        int span_y0 = src_rect->top;
        int span_rows = rows;
        if (!mask_mgr) return false;
        if (reinterpret_cast<unsigned __int8**>(mask_mgr->Line_Head_Ptrs) != spans)
            return false;   // not the array of the manager we bounded by
        const int count = mask_mgr->Num_Lines;
        int min_line = mask_mgr->Min_Line;
        int max_line = mask_mgr->Max_Line;
        if (count <= 0) return false;
        if (min_line < 0) min_line = 0;
        if (min_line > count - 1) min_line = count - 1;
        if (max_line < min_line) max_line = min_line;
        if (max_line > count - 1) max_line = count - 1;
        // Intersect [src_y0, src_y0+rows) with [min_line, max_line]. Outside
        // the region AddSpan never builds chains and ResetAll zeroes the
        // heads, so vanilla copies nothing there — skipping is identical;
        // beyond the array vanilla's read is the latent UB the zoom
        // transition exposes.
        if (span_y0 < min_line) span_y0 = min_line;
        const int span_end = src_rect->top + rows < max_line + 1
            ? src_rect->top + rows : max_line + 1;
        span_rows = span_end - span_y0;
        if (span_rows < rows) {
            // diagnostics: fires on frames where the rect and the mask
            // extent disagree (hardening — the observed zoom crash was the
            // stale-table case above, which produced NO clamps)
            ++g_clampFrames;
            if (g_clampLogCount < 12) {
                ++g_clampLogCount;
                char line[192];
                std::snprintf(line, sizeof(line),
                              "[COMPOSE] region clamp: rect rows %d -> %d "
                              "(src_y0 %d, mask lines [%d..%d] of %d)\r\n",
                              rows, span_rows > 0 ? span_rows : 0,
                              src_rect->top, min_line, max_line, count);
                Log(line);
            }
        }

        j.src_rows = src->CurDisplayOffsets;
        j.dst_rows = dest->CurDisplayOffsets;
        j.spans = spans;
        j.left = src_rect->left;
        j.src_y0 = src_rect->top;
        j.dest_x = dest_x;
        j.dest_y = dest_y;
        j.rows = rows;
        j.span_y0 = span_y0;
        j.span_rows = span_rows > 0 ? span_rows : 0;
        return true;
    }

    // One band: a disjoint row range. Band b takes rows
    // [b*base + min(b,rem), ... + base + (b < rem)) — the same split shape as
    // the P1 stage-8 bands. Src and dst rows advance in lockstep, so a row
    // range is disjoint on BOTH surfaces (and the span chains are per-row,
    // so no shared nodes between bands).
    void compose_band_fn(void* user, int band) {
        const ComposeJob& j = *static_cast<const ComposeJob*>(user);
        const int base = j.span_rows / j.bands;
        const int rem = j.span_rows % j.bands;
        const int y0 = band * base + (band < rem ? band : rem);
        const int y1 = y0 + base + (band < rem ? 1 : 0);
        // the walk window starts at span_y0 in BOTH coordinate spaces: the
        // rows dropped from the top of the rect shift the dst rows equally
        const int dst_y0 = j.dest_y + (j.span_y0 - j.src_y0);
        for (int r = y0; r < y1; ++r) {
            const unsigned __int8* s =
                static_cast<const unsigned __int8*>(j.src_rows[j.span_y0 + r]) + j.left;
            unsigned __int8* d =
                static_cast<unsigned __int8*>(j.dst_rows[dst_y0 + r]) + j.dest_x;
            for (MaskSpanNode* n = reinterpret_cast<MaskSpanNode*>(j.spans[j.span_y0 + r]);
                 n; n = n->Next) {
                // EndPx INCLUSIVE (0x004739F9: sub/inc); memcpy covers the
                // listing's align/movsd/tail rep-movs sequence.
                memcpy(d + n->StartPx, s + n->StartPx,
                       static_cast<size_t>(n->EndPx - n->StartPx) + 1);
            }
        }
    }

    // ---------------------------------------------------------------------------
    // [COMPOSE-VERIFY] — GDIV pattern: snapshot the touched render_area rows,
    // run the VANILLA compose (caller), save the result, unwind, run the OWN
    // banded copy, full-row diff. Full rows, not just masked spans — an
    // unmasked write (the "only copy what the mask says" hazard) shows up.
    // (EFPATCH_RENDER_VERIFY layer — compiles out of production builds.)

#ifdef EFPATCH_RENDER_VERIFY
    constexpr int kVerifyCap = 120;          // composes per arm
    bool g_verifyArmed = false;              // EFPATCH_COMPOSE_VERIFY=1 / /compose verify
    int g_verifyCount = 0;
    std::uint64_t g_verifyFrames = 0;        // lifetime armed frames
    std::uint64_t g_verifyDiffFrames = 0;    // frames with >= 1 diff px
    std::uint64_t g_verifyMismatches = 0;    // lifetime diff pixels
    int g_vRows = 0, g_vWidth = 0;
    std::vector<std::uint8_t> g_vPre, g_vPost;

    void vensure(TDrawArea* dest, int rows) {
        const int width = dest->Width;
        if (g_vRows == rows && g_vWidth == width) return;
        g_vRows = rows;
        g_vWidth = width;
        const size_t n = static_cast<size_t>(rows) * static_cast<size_t>(width);
        g_vPre.assign(n, 0);
        g_vPost.assign(n, 0);
    }
#endif   // EFPATCH_RENDER_VERIFY

} // namespace

namespace compose {

bool mt_active() {
    const bool gate = g_autoWindows > 0 ? g_autoCompOn : g_mtOn;
    return gate && spritereplay::mt_ready();
}

void set_mt(bool on) { g_mtOn = on; }
bool mt_enabled() { return g_mtOn; }

bool run(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
         tagRECT* src_rect, unsigned __int8** span_ptrs,
         const TSpan_List_Manager* mask_mgr) {
    ComposeJob j{};
    if (!capture(src, dest, dest_x, dest_y, src_rect, span_ptrs, mask_mgr, j))
        return false;
    if (j.span_rows <= 0)
        return true;   // walk window outside the mask region: vanilla walks
                       // NULL heads here and copies nothing — identical noop
    // B = workers + 1, the calling thread participates (the P1 band split).
    // Tiny rects stay single-band — run_parallel(bands=1) is a direct call.
    j.bands = bandpool::worker_count() >= 2 && j.span_rows >= 32
        ? bandpool::worker_count() + 1 : 1;
    bandpool::run_parallel({ &compose_band_fn, &j, j.bands });
    return true;
}

#ifdef EFPATCH_RENDER_VERIFY
bool verify_armed() { return g_verifyArmed; }
void arm_verify(bool on) { g_verifyArmed = on; }

bool verify_begin(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                  tagRECT* src_rect, unsigned __int8** span_ptrs,
                  const TSpan_List_Manager* mask_mgr) {
    if (!g_verifyArmed || g_verifyCount >= kVerifyCap) return false;
    ComposeJob j{};
    if (!capture(src, dest, dest_x, dest_y, src_rect, span_ptrs, mask_mgr, j))
        return false;   // vanilla bails too — nothing to verify
    vensure(dest, j.rows);
    void** dst = dest->CurDisplayOffsets;
    for (int r = 0; r < j.rows; ++r) {
        memcpy(&g_vPre[static_cast<size_t>(r) * g_vWidth],
               static_cast<const void*>(dst[j.dest_y + r]), g_vWidth);
    }
    return true;
}

void verify_end(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                tagRECT* src_rect, unsigned __int8** span_ptrs,
                const TSpan_List_Manager* mask_mgr) {
    ComposeJob j{};
    if (!capture(src, dest, dest_x, dest_y, src_rect, span_ptrs, mask_mgr, j))
        return;   // unreachable: verify_begin passed with the same args/frame
    void** dst = dest->CurDisplayOffsets;
    // vanilla result
    for (int r = 0; r < j.rows; ++r) {
        memcpy(&g_vPost[static_cast<size_t>(r) * g_vWidth],
               static_cast<const void*>(dst[j.dest_y + r]), g_vWidth);
    }
    // unwind to the pre state, then the OWN banded copy (the production
    // path — validates band math on top of the transcription)
    for (int r = 0; r < j.rows; ++r) {
        memcpy(static_cast<void*>(dst[j.dest_y + r]),
               &g_vPre[static_cast<size_t>(r) * g_vWidth], g_vWidth);
    }
    run(src, dest, dest_x, dest_y, src_rect, span_ptrs, mask_mgr);
    // diff full rows (masked + unmasked — overwrites must not exist)
    std::uint64_t diffs = 0;
    int first_row = -1, first_col = -1;
    std::uint8_t first_eng = 0, first_mine = 0;
    for (int r = 0; r < j.rows; ++r) {
        const std::uint8_t* p = &g_vPost[static_cast<size_t>(r) * g_vWidth];
        // the own copy wrote INTO render_area — diff against the live rows
        const std::uint8_t* live = static_cast<const std::uint8_t*>(dst[j.dest_y + r]);
        if (memcmp(p, live, static_cast<size_t>(g_vWidth)) == 0) continue;
        for (int c = 0; c < g_vWidth; ++c) {
            if (p[c] != live[c]) {
                ++diffs;
                if (first_row < 0) {
                    first_row = r; first_col = c;
                    first_eng = p[c]; first_mine = live[c];
                }
            }
        }
    }
    ++g_verifyCount;
    ++g_verifyFrames;
    g_verifyMismatches += diffs;
    if (diffs) {
        ++g_verifyDiffFrames;
        char line[192];
        std::snprintf(line, sizeof(line),
                      "[COMPOSE-VERIFY] DIFF: %llu px this frame, first (row %d, col %d) "
                      "eng %02X own %02X (rows=%d w=%d)\r\n",
                      static_cast<unsigned long long>(diffs),
                      first_row, first_col, first_eng, first_mine,
                      j.rows, g_vWidth);
        Log(line);
    }
    if (g_verifyCount >= kVerifyCap) {
        char line[192];
        std::snprintf(line, sizeof(line),
                      "[COMPOSE-VERIFY] done: %d composes, %llu/%llu frames with diffs, "
                      "%llu px total\r\n",
                      g_verifyCount,
                      static_cast<unsigned long long>(g_verifyDiffFrames),
                      static_cast<unsigned long long>(g_verifyFrames),
                      static_cast<unsigned long long>(g_verifyMismatches));
        Log(line);
        g_verifyArmed = false;
    }
}
#else
// [COMPOSE-VERIFY] compiled out (EFPATCH_RENDER_VERIFY undefined): no-op
// bridges so the rendertiming call site keeps its single code path — the
// chain falls through to MT routing / vanilla exactly as an unarmed run does.
bool verify_begin(TDrawArea*, TDrawArea*, int, int, tagRECT*, unsigned __int8**,
                  const TSpan_List_Manager*) {
    return false;
}
void verify_end(TDrawArea*, TDrawArea*, int, int, tagRECT*, unsigned __int8**,
                const TSpan_List_Manager*) {}
#endif   // EFPATCH_RENDER_VERIFY

int write_stats(char* out, int cap) {
    if (!out || cap <= 0) return 0;
    int off = std::snprintf(out, static_cast<size_t>(cap),
                            "compose: mt %s (gate %s)",
                            (g_autoWindows > 0 ? g_autoCompOn : g_mtOn) ? "on" : "off",
                            spritereplay::mt_ready() ? "ready" : "not-ready");
#ifdef EFPATCH_RENDER_TIMING
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             ", auto %d win/phase", g_autoWindows);
#endif
#ifdef EFPATCH_RENDER_VERIFY
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             ", verify %s, armed %d/%d, diff frames %llu/%llu, px %llu",
                             g_verifyArmed ? "armed" : "off",
                             g_verifyCount, kVerifyCap,
                             static_cast<unsigned long long>(g_verifyDiffFrames),
                             static_cast<unsigned long long>(g_verifyFrames),
                             static_cast<unsigned long long>(g_verifyMismatches));
#endif
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             ", region-clamped frames %llu",
                             static_cast<unsigned long long>(g_clampFrames));
    if (off < 0) off = 0;
    if (off > cap - 1) off = cap - 1;
    return off;
}

// [COMPOSE-AUTO] called by rendertiming at each report-window rollover.
// Stamps the COMPLETED window with the gate it ran under, then flips at the
// boundary — frame-aligned, so every window is a pure sample (the same
// contract as spritereplay::auto_window_tick). With auto off, the stamp is
// the current manual gate state.
#ifdef EFPATCH_RENDER_TIMING
void set_auto(int windows_per_phase) {
    g_autoWindows = windows_per_phase < 0 ? 0 : windows_per_phase;
    g_autoCount = 0;
    if (g_autoWindows >= 2)
        g_autoCompOn = true;   // rotation starts ON
}

int auto_windows_per_phase() { return g_autoWindows; }

const char* auto_window_tick() {
    if (g_autoWindows <= 0)
        return g_mtOn ? "on" : "off";
    const char* stamp = g_autoCompOn ? "on" : "off";
    if (++g_autoCount >= g_autoWindows) {
        g_autoCount = 0;
        g_autoCompOn = !g_autoCompOn;
        char line[96];
        std::snprintf(line, sizeof(line), "[COMPOSE-AUTO] -> %s\r\n",
                      g_autoCompOn ? "on" : "off");
        Log(line);
    }
    return stamp;
}
#endif

void initializeCompose(HMODULE module) {
    SetLogPath(module);

    char env[16] = {};
    size_t len = 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_COMPOSE_MT") && len > 0)
        g_mtOn = !(_stricmp(env, "0") == 0 || _stricmp(env, "off") == 0);
#ifdef EFPATCH_RENDER_VERIFY
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_COMPOSE_VERIFY") && len > 0)
        g_verifyArmed = _stricmp(env, "1") == 0;
#endif
#ifdef EFPATCH_RENDER_TIMING
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_COMPOSE_AUTO") && len > 0) {
        const int v = atoi(env);
        set_auto(v >= 2 ? v : 0);
    }
#endif

    char line[160];
#ifdef EFPATCH_RENDER_VERIFY
    std::snprintf(line, sizeof(line),
                  "[COMPOSE] ready: mt %s (gate: P1 MT ready + kill switch), "
                  "auto %d win/phase, verify %d\r\n",
                  g_mtOn ? "on" : "off", g_autoWindows, g_verifyArmed ? 1 : 0);
#else
    std::snprintf(line, sizeof(line),
                  "[COMPOSE] ready: mt %s (gate: P1 MT ready + kill switch), "
                  "auto %d win/phase\r\n",
                  g_mtOn ? "on" : "off", g_autoWindows);
#endif
    Log(line);
}

} // namespace compose
