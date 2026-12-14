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

    // ---------------------------------------------------------------------------
    // The span walk.

    // TSpan_List_Manager offsets — VERIFIED against the engine, not idb_types.h
    // (whose TSpan_List_Manager layout is wrong for this struct):
    //   AddSpan       0x00547880: heads=[+3Ch][Line], Line range-checked
    //                 against [+60h..+64h]; tails [+40h], LeftMost [+44h],
    //                 RightMost [+48h], Span_Count [+4Ch] — all [Line*4]
    //   SetSpanRegions 0x00547770: clamps MinL into [0, [+50h]), MaxL into
    //                 [.., [+50h]-1) before storing [+60h]/[+64h] — so the
    //                 region is always inside the array of [+50h] lines
    //   ResetAll      0x005477E0: zeroes [+50h] entries of heads/tails/
    //                 LeftMost/RightMost/Span_Count every frame, rewinds the
    //                 node pool (+38h is a reset epoch, not a count)
    constexpr int kMaskOffHeadPtrs = 0x3C;
    constexpr int kMaskOffLineCount = 0x50;
    constexpr int kMaskOffMinLine = 0x60;
    constexpr int kMaskOffMaxLine = 0x64;

    const std::uint8_t* mask_bytes(const TSpan_List_Manager* m) {
        return reinterpret_cast<const std::uint8_t*>(m);
    }
    int mask_field(const TSpan_List_Manager* m, int offset) {
        return *reinterpret_cast<const int*>(mask_bytes(m) + offset);
    }

    // VSpan_Node (idb_types.h "455", the master-mask span the engine walks):
    // Next [+0], Prev [+4], StartPx [+8], EndPx [+0xC] — verified directly
    // against the vanilla walk (0x004739F2 mov eax,[ebx+8] / 0x004739F9
    // mov ecx,[ebx+0Ch] / 0x00473A1E mov ebx,[ebx]). Own copy so the band
    // body stays pointer-arithmetic like the listing.
    struct MaskSpanNode {
        MaskSpanNode* next;
        MaskSpanNode* prev;
        int start_px;
        int end_px;
    };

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

    // The vanilla validity block (0x00473900..0x0047397C), instruction-exact.
    // Returns false exactly when the vanilla returns without copying, and
    // also when the mask bounds cannot be established safely (caller must
    // run the vanilla compose).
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

        // Mask-region bound. Without the manager we cannot prove heads[row]
        // is maintained for the rect's rows — refuse (caller runs vanilla).
        int span_y0 = src_rect->top;
        int span_rows = rows;
        if (!mask_mgr) return false;
        {
            const unsigned __int8* mb = mask_bytes(mask_mgr);
            // the +3Ch field HOLDS the heads array (type: unsigned __int8**)
            unsigned __int8** const* heads_slot =
                reinterpret_cast<unsigned __int8** const*>(mb + kMaskOffHeadPtrs);
            if (*heads_slot != spans)
                return false;   // not the array of the manager we bounded by
        }
        const int count = mask_field(mask_mgr, kMaskOffLineCount);
        int min_line = mask_field(mask_mgr, kMaskOffMinLine);
        int max_line = mask_field(mask_mgr, kMaskOffMaxLine);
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
            // diagnostics: this fires exactly on the frames where the rect
            // and the mask extent disagree (the zoom-transition crash case)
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
                 n; n = n->next) {
                // EndPx INCLUSIVE (0x004739F9: sub/inc); memcpy covers the
                // listing's align/movsd/tail rep-movs sequence.
                memcpy(d + n->start_px, s + n->start_px,
                       static_cast<size_t>(n->end_px - n->start_px) + 1);
            }
        }
    }

    // ---------------------------------------------------------------------------
    // [COMPOSE-VERIFY] — GDIV pattern: snapshot the touched render_area rows,
    // run the VANILLA compose (caller), save the result, unwind, run the OWN
    // banded copy, full-row diff. Full rows, not just masked spans — an
    // unmasked write (the "only copy what the mask says" hazard) shows up.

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

} // namespace

namespace compose {

bool mt_active() {
    return g_mtOn && spritereplay::mt_ready();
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

int write_stats(char* out, int cap) {
    if (!out || cap <= 0) return 0;
    return std::snprintf(out, static_cast<size_t>(cap),
                         "compose: mt %s (gate %s), verify %s, armed %d/%d, "
                         "diff frames %llu/%llu, px %llu, region-clamped frames %llu",
                         g_mtOn ? "on" : "off",
                         spritereplay::mt_ready() ? "ready" : "not-ready",
                         g_verifyArmed ? "armed" : "off",
                         g_verifyCount, kVerifyCap,
                         static_cast<unsigned long long>(g_verifyDiffFrames),
                         static_cast<unsigned long long>(g_verifyFrames),
                         static_cast<unsigned long long>(g_verifyMismatches),
                         static_cast<unsigned long long>(g_clampFrames));
}

void initializeCompose(HMODULE module) {
    SetLogPath(module);

    char env[16] = {};
    size_t len = 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_COMPOSE_MT") && len > 0)
        g_mtOn = !(_stricmp(env, "0") == 0 || _stricmp(env, "off") == 0);
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_COMPOSE_VERIFY") && len > 0)
        g_verifyArmed = _stricmp(env, "1") == 0;

    char line[160];
    std::snprintf(line, sizeof(line),
                  "[COMPOSE] ready: mt %s (gate: P1 MT ready + kill switch), "
                  "verify %d\r\n",
                  g_mtOn ? "on" : "off", g_verifyArmed ? 1 : 0);
    Log(line);
}

} // namespace compose
