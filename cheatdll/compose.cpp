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

    // ---------------------------------------------------------------------------
    // The span walk.

    // VSpan_Node (idb_types.h "455", the master-mask span the engine walks):
    // Next [+0], Prev [+4], StartPx [+8], EndPx [+0xC]. Own copy so the band
    // body stays pointer-arithmetic like the listing (no struct-pack
    // assumptions beyond the verified offsets).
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
        int bands;
    };

    // The vanilla validity block (0x00473900..0x0047397C), instruction-exact.
    // Returns false exactly when the vanilla returns without copying.
    bool capture(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                 tagRECT* src_rect, unsigned __int8** spans, ComposeJob& j) {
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
        j.src_rows = src->CurDisplayOffsets;
        j.dst_rows = dest->CurDisplayOffsets;
        j.spans = spans;
        j.left = src_rect->left;
        j.src_y0 = src_rect->top;
        j.dest_x = dest_x;
        j.dest_y = dest_y;
        j.rows = rows;
        return true;
    }

    // One band: a disjoint row range. Band b takes rows
    // [b*base + min(b,rem), ... + base + (b < rem)) — the same split shape as
    // the P1 stage-8 bands. Src and dst rows advance in lockstep, so a row
    // range is disjoint on BOTH surfaces (and the span chains are per-row,
    // so no shared nodes between bands).
    void compose_band_fn(void* user, int band) {
        const ComposeJob& j = *static_cast<const ComposeJob*>(user);
        const int base = j.rows / j.bands;
        const int rem = j.rows % j.bands;
        const int y0 = band * base + (band < rem ? band : rem);
        const int y1 = y0 + base + (band < rem ? 1 : 0);
        for (int r = y0; r < y1; ++r) {
            const unsigned __int8* s =
                static_cast<const unsigned __int8*>(j.src_rows[j.src_y0 + r]) + j.left;
            unsigned __int8* d =
                static_cast<unsigned __int8*>(j.dst_rows[j.dest_y + r]) + j.dest_x;
            for (MaskSpanNode* n = reinterpret_cast<MaskSpanNode*>(j.spans[j.src_y0 + r]);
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

void run(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
         tagRECT* src_rect, unsigned __int8** span_ptrs) {
    ComposeJob j{};
    if (!capture(src, dest, dest_x, dest_y, src_rect, span_ptrs, j)) return;
    // B = workers + 1, the calling thread participates (the P1 band split).
    // Tiny rects stay single-band — run_parallel(bands=1) is a direct call.
    j.bands = bandpool::worker_count() >= 2 && j.rows >= 32
        ? bandpool::worker_count() + 1 : 1;
    bandpool::run_parallel({ &compose_band_fn, &j, j.bands });
}

bool verify_armed() { return g_verifyArmed; }
void arm_verify(bool on) { g_verifyArmed = on; }

bool verify_begin(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                  tagRECT* src_rect, unsigned __int8** span_ptrs) {
    if (!g_verifyArmed || g_verifyCount >= kVerifyCap) return false;
    ComposeJob j{};
    if (!capture(src, dest, dest_x, dest_y, src_rect, span_ptrs, j))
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
                tagRECT* src_rect, unsigned __int8** span_ptrs) {
    ComposeJob j{};
    if (!capture(src, dest, dest_x, dest_y, src_rect, span_ptrs, j))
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
    run(src, dest, dest_x, dest_y, src_rect, span_ptrs);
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
                         "diff frames %llu/%llu, px %llu",
                         g_mtOn ? "on" : "off",
                         spritereplay::mt_ready() ? "ready" : "not-ready",
                         g_verifyArmed ? "armed" : "off",
                         g_verifyCount, kVerifyCap,
                         static_cast<unsigned long long>(g_verifyDiffFrames),
                         static_cast<unsigned long long>(g_verifyFrames),
                         static_cast<unsigned long long>(g_verifyMismatches));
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
