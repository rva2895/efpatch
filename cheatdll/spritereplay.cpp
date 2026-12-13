// spritereplay.cpp — [P1] band-parallel stage-8 sprite replay. See
// spritereplay.h for the mechanism and docs/rendering-mt-analysis.md §5.1 /
// §7.6.1 (P1-VERIFY) for the analysis and the validated node-level-skip
// design. Built on bandpool (the zoom present's fork-join, shared pool).
//
// Frame flow (stage-8 window, MT capture armed):
//   vft stage-8 loop (render thread, vanilla walk — draws suppressed at the
//     hooked call sites, each draw journaled with its frozen blitter state)
//   -> vft tail Unlock site 0x0060F515 -> stage8_end():
//        bandpool::run_parallel(worker_count + 1 bands): each band walks the
//          journal in painter order, node-level skipping out-of-span draws,
//          caller-side pre-clipping straddling draws to its own rows (every
//          row single-writer; never touches Min_Line — the y:=0 quirk is
//          structurally unable to fire). Sprites AND spec draws (the
//          occluded-unit selection-ring pass) share this walk — the spec
//          sub-pass is LEVEL-ORDERED CONTENT, not an overlay: deferring it
//          put rings on top of units that should occlude them (13.12 live
//          session regression, now fixed by painting it in-chain here)
//        main-list replay in walk order: the deferred GDI nodes only
//          (selection boxes / drag rect / panel rects — UI overlays where
//          on-top is the intended semantics)
//        [A/B] sequential journal replay into a scratch surface (render
//          stride, sprites+spec) + full-row diff vs the production result
//          and an external-writer race probe (gb-p1replay.log)
//   -> vanilla Unlock proceeds (frame still inside the render lock)
//
// Why journal replay instead of re-walking Draw_Level_Head[6..40] per band:
// the walk itself is cheap (the pixel work is the stage), and letting the
// vanilla loop produce the per-node state means every journaled draw carries
// the EXACT blitter state the vanilla dispatch would have consumed — no
// ASMSet_Color_Xform/Shadowing/Special_Colors transcription on the worker
// side, no way to diverge from the sequential frame. The band worker walks
// the journal (the frozen walk, materialized) in painter order and applies
// the validated node-level skipping against the PlanRows spans computed at
// journal time by slpblit::draw_row_span (single copy of the y:=0 quirk
// logic). A chain re-walk per band would need the setter semantics
// re-transcribed and re-validated for zero measurable gain; the journal is
// also cache-friendly (contiguous entries vs B cold chain walks).

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "spritereplay.h"
#include "bandpool.h"
#include "slpblit.h"

namespace {

    // ---------------------------------------------------------------------------
    // Log (same pattern as rendertiming.cpp / slpblit.cpp) -> gb-p1replay.log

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
        lstrcpyA(name, "gb-p1replay.log");
    }

    std::uint64_t QpcNow() {
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        return static_cast<std::uint64_t>(c.QuadPart);
    }

    // ---------------------------------------------------------------------------
    // Config.

    bool g_enabled = false;   // /p1 on|off (env EFPATCH_P1_MT=1 seeds it); default OFF
    int  g_abMode = 0;        // /p1 ab N (env EFPATCH_P1_AB): 0 off, 1 same-impl, 2 cross-impl

    // ---------------------------------------------------------------------------
    // The journal.

    enum EntryKind : int {
        K_Sprite = 0,   // band-split (ASMDraw_Sprite replay site 0x0060F3AF)
        K_Spec = 1,     // main-after-join (ASMSpecialDraw_Sprite site 0x0060F4B3)
        K_Gdi = 2,      // main-after-join (Draw_GDI_Object site 0x0060F4E7)
    };

    struct Entry {
        int kind;
        int impl;                // slpblit impl selection at capture (sprite/spec)
        int rows_y0, rows_y1;    // visible span [y0, y1) under the ctx clip
                                 // (slpblit::draw_row_span — PlanRows semantics
                                 // incl. the y:=0 quirk); y1 <= y0 = paints nothing
        slpblit::BlitContext ctx;         // frozen blitter state at the dispatch point
        // sprite/spec args (the __cdecl draw-site ABI verbatim)
        const void* slp;
        int x, y, w, h, data_off, outline_off, fog;
        // gdi args
        RGE_View* view;
        DClipInfo_Node* node;
        TDrawArea* area;
    };

    std::vector<Entry> g_journal;
    bool g_capturing = false;

    // counters (render thread only; read by write_stats)
    std::uint64_t g_framesJoined = 0;
    std::uint64_t g_spritesJournaled = 0;
    std::uint64_t g_specJournaled = 0;
    std::uint64_t g_gdiJournaled = 0;
    // per-band node-skip counts (each band writes its own slot — no cross-
    // worker sharing; summed on the render thread after the join)
    std::uint64_t g_bandSkips[bandpool::kMaxWorkers + 1] = {};
    std::uint64_t g_bandCycles = 0;       // fork-join wall (QPC)
    std::uint64_t g_mainCycles = 0;       // main-list replay wall (QPC)

    void begin_capture() {
        g_journal.clear();
        g_capturing = true;
    }

    // ---------------------------------------------------------------------------
    // Band worker (bandpool contract: band_fn(user, band); bands handed out in
    // reverse grab order — the journal walk is order-irrelevant per band, the
    // painter order is preserved INSIDE each band's sequential walk).

    struct BandArgs {
        const Entry* entries;
        int count;
        int bands;
        int rows;                 // view rows (ctx.Max_Line + 1)
    };

    void p1_band_fn(void* user, int band) {
        const BandArgs& a = *static_cast<const BandArgs*>(user);
        const int base = a.rows / a.bands;
        const int rem = a.rows % a.bands;
        const int y0 = band * base + (band < rem ? band : rem);
        const int y1 = y0 + base + (band < rem ? 1 : 0);
        std::uint64_t skipped = 0;
        for (int i = 0; i < a.count; ++i) {
            const Entry& e = a.entries[i];
            if (e.kind == K_Gdi) continue;                    // main-list stays on main
            if (e.rows_y1 <= e.rows_y0) { ++skipped; continue; }   // dead draw
            if (e.rows_y1 <= y0 || e.rows_y0 >= y1) {          // node-level skip:
                ++skipped;                                     // entirely outside
                continue;                                      // this band's rows
            }
            // Caller-side pre-clip to this band's rows: start the draw at its
            // first in-band row with the header tables advanced (skip * 4
            // bytes — the same adjustment the interpreter's own PlanRows
            // applies for the y<0 top-clamp; the spec path clamps identically
            // at 0x653280/0x65328D). The ctx call starts INSIDE the band with
            // full mask bounds (Min_Line = 0 live), so the y:=0 quirk can
            // never fire and every row stays single-writer.
            //
            // Sprites AND spec draws (the occluded-unit ring pass) share this
            // path: the spec sub-pass is LEVEL-ORDERED CONTENT, not an
            // overlay — deferring it to main-after-join put selection rings
            // on top of units that should occlude them (the 13.12 live
            // session's "rings always on top" regression). Walking the
            // journal in painter order with pre-clip restores the exact
            // vanilla layering per row and parallelizes the pass.
            //
            // This deliberately replaces the earlier "straddling draws are
            // drawn by both adjacent bands with untouched bounds" scheme:
            // a concurrent duplicate paint is byte-identical only for
            // stream-derived ops (draw/fill/xform) — dst-reading XLATE runs
            // would double-translate depending on which band lands first
            // (nondeterministic). Pre-clipping keeps the validated clip
            // precision (the P1-VERIFY in-band clip was exact) at zero
            // duplicated pixel work.
            const int y_c = e.rows_y0 > y0 ? e.rows_y0 : y0;   // max(span_top, band_top)
            const int y_end = e.rows_y1 < y1 ? e.rows_y1 : y1; // min(span_bottom, band_bottom)
            const int h_c = y_end - y_c;
            if (h_c <= 0) { ++skipped; continue; }             // (redundant with the span check)
            const int skip = y_c - e.y;                        // >= 0: span top = max(y, 0)
            const int data_off_c = e.data_off + skip * 4;
            const int outline_off_c = e.outline_off + skip * 4;
            if (e.kind == K_Spec) {
                if (e.impl)
                    slpblit::CtxSpecialDraw_SpriteOpt(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                                      data_off_c, outline_off_c, e.fog);
                else
                    slpblit::CtxSpecialDraw_SpriteRef(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                                      data_off_c, outline_off_c, e.fog);
            } else if (e.impl) {
                slpblit::CtxDraw_SpriteOpt(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                           data_off_c, outline_off_c, e.fog);
            } else {
                slpblit::CtxDraw_SpriteRef(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                           data_off_c, outline_off_c, e.fog);
            }
        }
        g_bandSkips[band < bandpool::kMaxWorkers + 1 ? band : bandpool::kMaxWorkers] = skipped;
    }

    // ---------------------------------------------------------------------------
    // [A/B] Frame diff tool: sequential journal replay into a scratch surface,
    // full-row memcmp against the band-split production result.

    struct AbState {
        std::vector<std::uint8_t> base;        // production rows before the band replay
        std::vector<std::uint8_t> banded;      // production rows after it, before the main-list
        std::vector<std::uint8_t> banded2;     // immediate re-copy — race probe
        std::vector<std::uint8_t> scratch;     // sequential replay surface
        std::vector<std::uint8_t*> scratch_rows;
        int rows = 0;
        int width = 0;
        int stride = 0;                        // scratch row stride = the RENDER row stride:
                                               // unguarded streams may overrun the row extent
                                               // by a few bytes (BUG-2, vanilla does it too —
                                               // those writes land in the render pitch padding);
                                               // a packed scratch would make them VISIBLE bytes
                                               // of the next row and false-positive the diff.
                                               // Matching the stride keeps overrun bytes in
                                               // padding on both surfaces.
        // window stats
        std::uint64_t frames = 0;
        std::uint64_t diffFrames = 0;
        std::uint64_t diffPixels = 0;
        std::uint64_t raceFrames = 0;
        std::uint32_t lastChecksum = 0;
        std::uint64_t windowStart = 0;
    };

    AbState g_ab;

    void ab_ensure(int rows, int width, int stride) {
        if (stride < width) stride = width;
        // reallocate whenever the dims CHANGE (not only when growing): a
        // stale-large buffer would index past the view's RenderOffsets table
        // (garbage row pointers -> arbitrary byte reads -> phantom diffs)
        if (g_ab.rows == rows && g_ab.width == width && g_ab.stride == stride) return;
        g_ab.rows = rows;
        g_ab.width = width;
        g_ab.stride = stride;
        const size_t n = static_cast<size_t>(rows) * static_cast<size_t>(stride);
        g_ab.base.assign(n, 0);
        g_ab.banded.assign(n, 0);
        g_ab.banded2.assign(n, 0);
        g_ab.scratch.assign(n, 0);
        g_ab.scratch_rows.resize(rows);
        for (int r = 0; r < rows; ++r)
            g_ab.scratch_rows[r] = &g_ab.scratch[static_cast<size_t>(r) * stride];
    }

    void ab_copy_rows(std::vector<std::uint8_t>& dst, const slpblit::BlitContext& c) {
        for (int r = 0; r < g_ab.rows; ++r)
            memcpy(&dst[static_cast<size_t>(r) * g_ab.stride],
                   c.Buffer_Line_Ptrs[r], g_ab.width);
    }

    std::uint32_t fnv1a(const std::uint8_t* p, size_t n) {
        std::uint32_t h = 2166136261u;
        for (size_t i = 0; i < n; ++i) {
            h ^= p[i];
            h *= 16777619u;
        }
        return h;
    }

    void ab_diff(const Entry* entries, int count, double msPerCount) {
        // seed the scratch surface with the base state, then sequential-replay
        // the sprites AND spec draws (bands = 1 semantics: no skips, painter
        // order, FULL draws with raw args). Cross mode flips the impl per
        // entry — the refab semantics at frame level; same mode replays the
        // production impl so any diff is band math.
        memcpy(g_ab.scratch.data(), g_ab.base.data(),
               static_cast<size_t>(g_ab.rows) * static_cast<size_t>(g_ab.stride));
        for (int i = 0; i < count; ++i) {
            const Entry& e = entries[i];
            if (e.kind == K_Gdi) continue;
            if (e.rows_y1 <= e.rows_y0) continue;
            slpblit::BlitContext rc = e.ctx;
            rc.Buffer_Line_Ptrs = g_ab.scratch_rows.data();
            const int impl = (g_abMode == 2) ? (e.impl ^ 1) : e.impl;
            if (e.kind == K_Spec) {
                if (impl)
                    slpblit::CtxSpecialDraw_SpriteOpt(rc, e.slp, e.x, e.y, e.w, e.h,
                                                      e.data_off, e.outline_off, e.fog);
                else
                    slpblit::CtxSpecialDraw_SpriteRef(rc, e.slp, e.x, e.y, e.w, e.h,
                                                      e.data_off, e.outline_off, e.fog);
            } else if (impl) {
                slpblit::CtxDraw_SpriteOpt(rc, e.slp, e.x, e.y, e.w, e.h,
                                           e.data_off, e.outline_off, e.fog);
            } else {
                slpblit::CtxDraw_SpriteRef(rc, e.slp, e.x, e.y, e.w, e.h,
                                           e.data_off, e.outline_off, e.fog);
            }
        }

        // diff the band-split production result (captured after the band
        // replay, before the GDI main-list) against the sequential scratch
        std::uint64_t diffs = 0;
        int first_row = -1, first_col = -1;
        std::uint8_t first_prod = 0, first_seq = 0;
        for (int r = 0; r < g_ab.rows; ++r) {
            const std::uint8_t* p = &g_ab.banded[static_cast<size_t>(r) * g_ab.stride];
            const std::uint8_t* q = &g_ab.scratch[static_cast<size_t>(r) * g_ab.stride];
            if (memcmp(p, q, static_cast<size_t>(g_ab.width)) == 0) continue;
            for (int c = 0; c < g_ab.width; ++c) {
                if (p[c] != q[c]) {
                    ++diffs;
                    if (first_row < 0) {
                        first_row = r; first_col = c;
                        first_prod = p[c]; first_seq = q[c];
                    }
                }
            }
        }
        g_ab.lastChecksum = fnv1a(g_ab.banded.data(),
                                  static_cast<size_t>(g_ab.rows) * g_ab.stride);
        ++g_ab.frames;
        g_ab.diffFrames += diffs ? 1 : 0;
        g_ab.diffPixels += diffs;
        if (diffs) {
            char line[192];
            std::snprintf(line, sizeof(line),
                          "[P1AB] DIFF frame: %llu px, first (row %d, col %d) prod %02X seq %02X "
                          "(checksum %08X, %s)\r\n",
                          static_cast<unsigned long long>(diffs),
                          first_row, first_col, first_prod, first_seq,
                          g_ab.lastChecksum,
                          g_abMode == 2 ? "cross ref/opt" : "same-impl band math");
            Log(line);
        }

        // race probe: banded vs its immediate re-copy. Nothing wrote the rows
        // between the two copies (the GDI main-list runs later), so any
        // difference here is an EXTERNAL writer touching the render rows
        // during the band window — reported separately from band-math diffs.
        std::uint64_t races = 0;
        for (int r = 0; r < g_ab.rows; ++r) {
            const std::uint8_t* p = &g_ab.banded[static_cast<size_t>(r) * g_ab.stride];
            const std::uint8_t* q = &g_ab.banded2[static_cast<size_t>(r) * g_ab.stride];
            if (memcmp(p, q, static_cast<size_t>(g_ab.width)) == 0) continue;
            for (int c = 0; c < g_ab.width; ++c)
                if (p[c] != q[c]) ++races;
        }
        g_ab.raceFrames += races ? 1 : 0;
        if (races) {
            char line[128];
            std::snprintf(line, sizeof(line),
                          "[P1AB] RACE probe: %llu px changed between the two banded copies "
                          "(external writer on the render rows)\r\n",
                          static_cast<unsigned long long>(races));
            Log(line);
        }

        // window summary (~500 ms of frames). QPC deltas are counts; the
        // threshold in counts = 500 ms * counts-per-ms = 500 / ms-per-count.
        if (!g_ab.windowStart) g_ab.windowStart = QpcNow();
        const std::uint64_t now = QpcNow();
        const std::uint64_t window_counts = msPerCount > 0.0
            ? static_cast<std::uint64_t>(500.0 / msPerCount) : 0;
        if (window_counts && now - g_ab.windowStart >= window_counts) {
            char line[224];
            std::snprintf(line, sizeof(line),
                          "[P1AB] window: %llu frames, %llu diff frames, %llu px total, "
                          "%llu race frames, checksum %08X (%s)\r\n",
                          static_cast<unsigned long long>(g_ab.frames),
                          static_cast<unsigned long long>(g_ab.diffFrames),
                          static_cast<unsigned long long>(g_ab.diffPixels),
                          static_cast<unsigned long long>(g_ab.raceFrames),
                          g_ab.lastChecksum,
                          g_abMode == 2 ? "cross ref/opt" : "same-impl band math");
            Log(line);
            g_ab.frames = 0;
            g_ab.diffFrames = 0;
            g_ab.diffPixels = 0;
            g_ab.raceFrames = 0;
            g_ab.windowStart = now;
        }
    }

} // namespace

namespace spritereplay {

// ---------------------------------------------------------------------------
// Config.

bool mt_ready() {
    if (!g_enabled) return false;
    // the ASM blitter is not reentrant — captures only arm in ctx mode
    if (slpblit::get_mode() != slpblit::BLIT_MODE_CTX) return false;
    if (bandpool::worker_count() < 2) return false;   // cores >= 4 (zoom gating)
    return true;
}

void set_enabled(bool on) { g_enabled = on; }
bool enabled() { return g_enabled; }
void set_ab_mode(int mode) { g_abMode = mode < 0 ? 0 : (mode > 2 ? 0 : mode); }
int ab_mode() { return g_abMode; }

// ---------------------------------------------------------------------------
// Journal hooks (called from rendertiming's stage-8 wrappers, render thread).

bool journal_sprite(const void* slp, int x, int y, int width, int height,
                    int data_offset, int outline_offset, int fog) {
    if (!g_capturing) {
        if (!mt_ready()) return false;
        begin_capture();
    }
    Entry& e = g_journal.emplace_back();
    e.kind = K_Sprite;
    e.impl = slpblit::get_impl();
    slpblit::SnapshotGlobals(e.ctx);
    slpblit::draw_row_span(e.ctx, y, height, &e.rows_y0, &e.rows_y1);
    e.slp = slp;
    e.x = x; e.y = y; e.w = width; e.h = height;
    e.data_off = data_offset; e.outline_off = outline_offset; e.fog = fog;
    e.view = nullptr; e.node = nullptr; e.area = nullptr;
    ++g_spritesJournaled;
    return true;   // handled — the wrapper must NOT run the vanilla draw
}

bool journal_special(const void* slp, int x, int y, int width, int height,
                     int data_offset, int outline_offset, int fog) {
    if (!g_capturing) return false;   // before the first sprite: vanilla inline
    Entry& e = g_journal.emplace_back();
    e.kind = K_Spec;
    e.impl = slpblit::get_impl();
    // snapshot AFTER the walk's ASMSetStaticClipMask/special-colour calls for
    // this node (the wrapper runs at the draw site — the state of record)
    slpblit::SnapshotGlobals(e.ctx);
    // visible span like sprites, intersected with the clip-mask extent:
    // SpecDrawRows only paints rows in [ctx.Draw_Y, ctx.static_clip_mask]
    // (0x6532CB/0x6532D7) on top of the PlanRows clamp
    slpblit::draw_row_span(e.ctx, y, height, &e.rows_y0, &e.rows_y1);
    if (e.rows_y0 < e.ctx.Draw_Y) e.rows_y0 = e.ctx.Draw_Y;
    const int mask_end = e.ctx.static_clip_mask + 1;
    if (e.rows_y1 > mask_end) e.rows_y1 = mask_end;
    e.slp = slp;
    e.x = x; e.y = y; e.w = width; e.h = height;
    e.data_off = data_offset; e.outline_off = outline_offset; e.fog = fog;
    e.view = nullptr; e.node = nullptr; e.area = nullptr;
    ++g_specJournaled;
    return true;
}

bool journal_gdi(RGE_View* view, DClipInfo_Node* node, TDrawArea* area) {
    if (!g_capturing) return false;   // before the first sprite: vanilla inline
    Entry& e = g_journal.emplace_back();
    e.kind = K_Gdi;
    e.impl = 0;
    e.rows_y0 = e.rows_y1 = 0;
    e.slp = nullptr;
    e.x = e.y = e.w = e.h = e.data_off = e.outline_off = e.fog = 0;
    e.ctx.clear();
    e.view = view; e.node = node; e.area = area;
    ++g_gdiJournaled;
    return true;
}

// ---------------------------------------------------------------------------
// The join: band replay + main-list replay (+ A/B). Runs on the render thread
// at the vft tail Unlock site, still inside the render lock.

bool stage8_end() {
    if (!g_capturing) return false;
    g_capturing = false;
    LARGE_INTEGER f;
    static double msPerCount = 0.0;
    if (!msPerCount) {
        if (QueryPerformanceFrequency(&f) && f.QuadPart > 0)
            msPerCount = 1000.0 / static_cast<double>(f.QuadPart);
    }

    const int count = static_cast<int>(g_journal.size());
    const Entry* entries = g_journal.data();

    // band replay — worker_count + 1 bands, the caller participates via the
    // pool (the zoom present shape). bands partition [0, ctx.Max_Line + 1).
    const Entry* e0 = nullptr;
    for (int i = 0; i < count; ++i)
        if (entries[i].kind == K_Sprite) { e0 = &entries[i]; break; }
    if (!e0) { g_journal.clear(); return true; }   // capture with no sprites: nothing to replay
    const int rows = e0->ctx.Max_Line + 1;
    const int width = e0->ctx.Max_Span_Px + 1;
    // scratch stride = the render row stride (see AbState::stride)
    int stride = width;
    if (rows > 1 && e0->ctx.Buffer_Line_Ptrs[1] > e0->ctx.Buffer_Line_Ptrs[0]
        && e0->ctx.Buffer_Line_Ptrs[1] - e0->ctx.Buffer_Line_Ptrs[0] >= width)
        stride = static_cast<int>(e0->ctx.Buffer_Line_Ptrs[1] - e0->ctx.Buffer_Line_Ptrs[0]);

    // [A/B] base state: the rows before the band replay (terrain + compose +
    // any pre-capture inline spec/GDI — the scratch replays sprites+spec only)
    if (g_abMode) {
        ab_ensure(rows, width, stride);
        ab_copy_rows(g_ab.base, e0->ctx);
    }

    const std::uint64_t t0 = QpcNow();
    BandArgs args{ entries, count, bandpool::worker_count() + 1, rows };
    bandpool::run_parallel({ &p1_band_fn, &args, args.bands });
    const std::uint64_t t1 = QpcNow();

    // [A/B] banded state: the rows after the band replay, BEFORE the GDI
    // main-list (the scratch covers the sprite+spec layer only — the diff
    // must not see deferred-GDI pixels), plus an immediate re-copy as the
    // external-writer race probe.
    if (g_abMode) {
        ab_copy_rows(g_ab.banded, e0->ctx);
        ab_copy_rows(g_ab.banded2, e0->ctx);
    }

    // main-list replay: the deferred GDI nodes, walk order (engine drawer;
    // selection boxes / drag rect / panel rects — UI overlays where on-top is
    // the intended semantics). Spec draws no longer defer: they are
    // level-ordered content and run inside the band walk (ring layering).
    for (int i = 0; i < count; ++i) {
        const Entry& e = entries[i];
        if (e.kind == K_Gdi)
            RGE_View__Draw_GDI_Object(e.view, e.node, e.area);
    }
    const std::uint64_t t2 = QpcNow();

    ++g_framesJoined;
    g_bandCycles += t1 - t0;
    g_mainCycles += t2 - t1;

    if (g_abMode)
        ab_diff(entries, count, msPerCount);

    g_journal.clear();
    return true;
}

void frame_reset() {
    if (!g_capturing) return;
    // a capture leaked out of its frame (the Unlock join site never ran):
    // drop it so a journal can never straddle frames — the frame's sprite
    // layer is simply missing (same failure shape as a dropped frame), and
    // the next capture starts clean.
    g_capturing = false;
    g_journal.clear();
    char line[128];
    std::snprintf(line, sizeof(line), "[P1] dropped a leaked capture at frame start\r\n");
    Log(line);
}

// ---------------------------------------------------------------------------
// Stats (chat /p1 stats).

int write_stats(char* out, int cap) {
    if (!out || cap <= 0) return 0;
    double msPerCount = 0.0;
    LARGE_INTEGER f;
    if (QueryPerformanceFrequency(&f) && f.QuadPart > 0)
        msPerCount = 1000.0 / static_cast<double>(f.QuadPart);
    const double bandMs = g_framesJoined
        ? static_cast<double>(g_bandCycles) * msPerCount / static_cast<double>(g_framesJoined)
        : 0.0;
    const double mainMs = g_framesJoined
        ? static_cast<double>(g_mainCycles) * msPerCount / static_cast<double>(g_framesJoined)
        : 0.0;
    std::uint64_t skips = 0;
    for (int i = 0; i < bandpool::kMaxWorkers + 1; ++i)
        skips += g_bandSkips[i];   // the last joined frame's per-band counts
    return std::snprintf(out, static_cast<size_t>(cap),
                         "P1 stage8: %s, pool %d worker(s), AB %d | frames %llu, sprites %llu, "
                         "spec %llu, gdi %llu, skips/last-frame %llu | band %.3f ms, main-list %.3f ms "
                         "(avg/frame)\n",
                         g_enabled ? "armed" : "off",
                         bandpool::worker_count(), g_abMode,
                         static_cast<unsigned long long>(g_framesJoined),
                         static_cast<unsigned long long>(g_spritesJournaled),
                         static_cast<unsigned long long>(g_specJournaled),
                         static_cast<unsigned long long>(g_gdiJournaled),
                         skips,
                         bandMs, mainMs);
}

// ---------------------------------------------------------------------------
// Init.

void initializeSpritereplay(HMODULE module) {
    SetLogPath(module);

    char env[16] = {};
    size_t len = 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_P1_MT") && len > 0)
        g_enabled = _stricmp(env, "1") == 0 || _stricmp(env, "on") == 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_P1_AB") && len > 0) {
        const int v = atoi(env);
        g_abMode = (v >= 1 && v <= 2) ? v : 0;
    }

    char line[160];
    std::snprintf(line, sizeof(line),
                  "[P1] spritereplay ready: mt %d (gate: ctx mode + pool >= 2 workers), "
                  "ab %d\r\n", g_enabled ? 1 : 0, g_abMode);
    Log(line);
}

} // namespace spritereplay
