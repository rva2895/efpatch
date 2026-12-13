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
//          structurally unable to fire). Sprites, spec draws AND GDI nodes
//          share this walk: all three are LEVEL-ORDERED CONTENT, not
//          overlays. The GDI nodes ARE the selection rings/footprints (the
//          RGE_Static_Object::*frame* capture functions add them; they render
//          as TDrawArea::DrawLine primitives via the transcribed
//          ctx_gdi_draw below) — deferring them drew every ring on top of
//          the world; in-chain restores vanilla layering
//        nothing defers to main-after-join any more (every journaled kind is
//          band-replayed in painter order)
//        [A/B] sequential journal replay into a scratch surface (render
//          stride, sprites+spec+GDI via the transcribed primitives) +
//          full-row diff vs the production result and an external-writer
//          race probe (gb-p1replay.log)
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
    bool g_fastPath = true;   // [P1-FAST] the optimization package: compact spec snapshots +
                              // per-band pre-partitioned journal lists. Default ON;
                              // EFPATCH_P1_FAST=0 / /p1 fast off restores the pre-fast
                              // behavior for the A/B (auto mode rotates it automatically).
    int  g_autoWindows = 0;   // /p1 auto N (env EFPATCH_P1_AUTO): 3-phase rotation
                              // seq -> MT -> MTF (MT + fast package), N windows each;
                              // 0 = off. rendertiming stamps every window with its phase.
    int  g_autoPhase = 0;     // 0 seq / 1 MT / 2 MTF
    int  g_autoCount = 0;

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
                                          // (sprites; spec draws only on the full-snapshot
                                          // [P1-FAST=off] baseline path)
        // [P1-RING] fast spec path: the draw derives ALL state at replay from
        // the occluded node pointer + the ring header (g_specRings[ring]) —
        // args, colours, mask table. Nothing else is stored for these entries.
        DClipInfo_Node* node;             // occluded node (fast spec) / GDI node
        int ring;                         // index into g_specRings (fast spec)
        // sprite/spec args (the __cdecl draw-site ABI verbatim) — sprites and
        // the [P1-FAST=off] spec baseline path only (ring spec derives them)
        const void* slp;
        int x, y, w, h, data_off, outline_off, fog;
        // gdi args
        RGE_View* view;
        TDrawArea* area;
    };

    std::vector<Entry> g_journal;
    bool g_capturing = false;
    // [P1-RING] ring headers: the ring-constant blitter state (mask table +
    // anchor + clip extents), snapshotted once per distinct
    // ASMSetStaticClipMask parameter set; cleared per capture
    std::vector<slpblit::SpecCompactCtx> g_specRings;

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
    // [P1-FAST] per-band entry index lists (painter order; rebuilt every
    // joined frame; cleared per frame — capacity retained)
    std::vector<int> g_bandLists[bandpool::kMaxWorkers + 1];

    void begin_capture() {
        g_journal.clear();
        g_specRings.clear();
        g_capturing = true;
    }

    // ---------------------------------------------------------------------------
    // Band worker (bandpool contract: band_fn(user, band); bands handed out in
    // reverse grab order — the journal walk is order-irrelevant per band, the
    // painter order is preserved INSIDE each band's sequential walk).

    struct BandArgs {
        const Entry* entries;
        int count;              // total journal entries (full-scan path)
        int bands;
        int rows;               // view rows (ctx.Max_Line + 1)
        bool use_lists;         // [P1-FAST] pre-partitioned per-band index lists
        const int* const* lists;// lists[b] -> entry indices for band b (painter order)
        const int* counts;      // lists[b] length
    };

    // (defined below — the GDI transcription block follows the band worker)
    static void ctx_gdi_draw(const DClipInfo_Node* node, const slpblit::BlitContext& c,
                             const int band_y0, const int band_y1);

    // [P1-RING] copy the ring-constant fields of a ring header into a
    // (pre-zeroed) context — the per-draw special colours derive from the
    // occluded node via the transcribed setters; the unread fields stay zero
    // from the caller's clear
    static void fill_ring_ctx(const slpblit::SpecCompactCtx& s, slpblit::BlitContext& sc) {
        sc.Buffer_Line_Ptrs = s.Buffer_Line_Ptrs;
        sc.Min_Line = s.Min_Line;
        sc.Max_Line = s.Max_Line;
        sc.Min_Span_Px = s.Min_Span_Px;
        sc.Max_Span_Px = s.Max_Span_Px;
        sc.Draw_X = s.Draw_X;
        sc.Draw_Y = s.Draw_Y;
        sc.static_clip_mask = s.static_clip_mask;
        sc.Line_List = s.Line_List;
    }

    // pre-clip + dispatch one entry to the band rows [y0, y1). Caller-side
    // pre-clip: sprites/spec start the draw at its first in-band row with the
    // header tables advanced (skip * 4 bytes — the same adjustment the
    // interpreter's own PlanRows applies for the y<0 top-clamp; the spec path
    // clamps identically at 0x653280/0x65328D). GDI nodes clip inside the
    // transcribed primitives (ctx_hline's band check — the line run
    // decomposition is row-local, so clipping is exact). The ctx calls start
    // INSIDE the band with full mask bounds (Min_Line = 0 live), so the y:=0
    // quirk can never fire and every row stays single-writer.
    //
    // Sprites, spec draws AND GDI nodes share this walk in painter order:
    // all three are LEVEL-ORDERED CONTENT, not overlays — deferring any of
    // them to main-after-join drew them on top of the world. Pre-clipping
    // also deliberately replaces the "straddling draws redrawn by both
    // adjacent bands" scheme: concurrent duplicate paints are byte-identical
    // only for stream-derived ops — dst-reading XLATE runs would
    // double-translate nondeterministically.
    static void p1_paint_entry(const Entry& e, const int y0, const int y1,
                               slpblit::BlitContext& scratch) {
        const int y_c = e.rows_y0 > y0 ? e.rows_y0 : y0;   // max(span_top, band_top)
        const int y_end = e.rows_y1 < y1 ? e.rows_y1 : y1; // min(span_bottom, band_bottom)
        const int h_c = y_end - y_c;
        if (h_c <= 0) return;
        if (e.kind == K_Gdi) {
            ctx_gdi_draw(e.node, e.ctx, y_c, y_end);
            return;
        }
        const int skip = y_c - e.y;                        // >= 0: span top = max(y, 0)
        const int data_off_c = e.data_off + skip * 4;
        const int outline_off_c = e.outline_off + skip * 4;
        if (e.kind == K_Spec) {
            if (e.node) {
                // [P1-RING] everything derives from the occluded node + the
                // ring header (the journal stored only the node pointer):
                //   args: node->Shape_Base/Draw_X/Draw_Y/Shape->{W,H,Data,Outline}/Draw_Flag&3
                //   colours: the transcribed setters over OcclusionColor1/2
                //   mask state: the ring-constant fields of the ring header
                const DClipInfo_Node* occ = e.node;
                fill_ring_ctx(g_specRings[e.ring], scratch);
                slpblit::set_special_colors(static_cast<unsigned int>(occ->OcclusionColor1),
                                            static_cast<unsigned int>(occ->OcclusionColor2), scratch);
                slpblit::enable_special_colors(-1, occ->OcclusionColor2 <= 0 ? 0 : -1, scratch);
                const int* si = reinterpret_cast<const int*>(occ->Shape);
                const void* base = occ->Shape_Base;
                const int xc = occ->Draw_X;
                const int fog = occ->Draw_Flag & 3;
                // skip is relative to the OCCLUDED NODE's Draw_Y (the vanilla
                // draw argument), not the zeroed stored args — an absolute
                // skip walks the row-header tables into unrelated memory
                const int skip = y_c - occ->Draw_Y;
                if (e.impl)
                    slpblit::CtxSpecialDraw_SpriteOpt(scratch, base, xc, y_c, si[4], h_c,
                                                      si[0] + skip * 4, si[1] + skip * 4, fog);
                else
                    slpblit::CtxSpecialDraw_SpriteRef(scratch, base, xc, y_c, si[4], h_c,
                                                      si[0] + skip * 4, si[1] + skip * 4, fog);
                return;
            }
            if (e.impl)
                slpblit::CtxSpecialDraw_SpriteOpt(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                                  data_off_c, outline_off_c, e.fog);
            else
                slpblit::CtxSpecialDraw_SpriteRef(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                                  data_off_c, outline_off_c, e.fog);
            return;
        }
        if (e.impl) {
            slpblit::CtxDraw_SpriteOpt(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                       data_off_c, outline_off_c, e.fog);
        } else {
            slpblit::CtxDraw_SpriteRef(e.ctx, e.slp, e.x, y_c, e.w, h_c,
                                       data_off_c, outline_off_c, e.fog);
        }
    }

    void p1_band_fn(void* user, int band) {
        const BandArgs& a = *static_cast<const BandArgs*>(user);
        const int base = a.rows / a.bands;
        const int rem = a.rows % a.bands;
        const int y0 = band * base + (band < rem ? band : rem);
        const int y1 = y0 + base + (band < rem ? 1 : 0);
        // one zeroed scratch context per band call — the compact spec path
        // fills its 12 read fields per entry (the spec interpreter reads
        // nothing else), so no per-entry zeroing
        slpblit::BlitContext scratch;
        scratch.clear();
        std::uint64_t skipped = 0;
        if (a.use_lists) {
            // [P1-FAST] the band walks only its own entries in painter order
            // (indices appended in journal order; dead/out-of-band entries
            // were never added) — the B x N skip scan disappears
            const int n = a.counts[band];
            const int* idx = a.lists[band];
            for (int k = 0; k < n; ++k)
                p1_paint_entry(a.entries[idx[k]], y0, y1, scratch);
        } else {
            // full-scan path (fast package off — the A/B baseline): every band
            // walks the whole journal in painter order and skips out-of-band
            // entries
            for (int i = 0; i < a.count; ++i) {
                const Entry& e = a.entries[i];
                if (e.rows_y1 <= e.rows_y0) { ++skipped; continue; }   // dead draw
                if (e.rows_y1 <= y0 || e.rows_y0 >= y1) { ++skipped; continue; }
                p1_paint_entry(e, y0, y1, scratch);
            }
        }
        g_bandSkips[band < bandpool::kMaxWorkers + 1 ? band : bandpool::kMaxWorkers] = skipped;
    }

    // ---------------------------------------------------------------------------
    // [P1] GDI node primitives — transcription of RGE_View::Draw_GDI_Object
    // (0x60F930) + TDrawArea::DrawLine (0x473C90) + ASMDraw_HLine (0x651A00),
    // row-clipped for the band walk. THE SELECTION RINGS ARE GDI NODES: the
    // capture walk (RGE_Map::OL_Draw -> RGE_Static_Object::draw ->
    // capture_frame_3d_square) adds the selected object's footprint/ring as
    // GDI nodes (types 1/6/7/8 point lists), and Draw_GDI_Object renders them
    // as TDrawArea::DrawLine primitives — NOT sprite draws (the earlier
    // theory that the spec pass drew them was wrong). Deferring GDI nodes to
    // main-after-join drew every ring on top of the world; running them
    // IN-CHAIN here restores vanilla layering per row.
    //
    // Exactness: ASMDraw_HLine (the listing, 0x651A00) clips y to
    // [Min_Line, Max_Line], x to [Min_Span_Px, Max_Span_Px], walks
    // Span_List_Head_Ptrs[y] and fills the FLAT colour over every
    // span-intersected pixel of the run through the fill-lane dispatch — no
    // and/or/xform masks, no dst-reading. The lane machinery is
    // output-irrelevant for a constant fill: memset over the clipped run is
    // byte-exact by construction. DrawLine's run decomposition is
    // transcribed verbatim so the pixel SET matches the engine's.

    static void ctx_hline(const slpblit::BlitContext& c, int x1, int x2, const int y,
                          const std::uint8_t color, const int band_y0, const int band_y1) {
        if (y < c.Min_Line || y > c.Max_Line) return;
        if (y < band_y0 || y >= band_y1) return;      // [P1] caller-side band clip
        if (x1 > x2) { const int t = x1; x1 = x2; x2 = t; }
        if (x2 < c.Min_Span_Px || x1 > c.Max_Span_Px) return;
        if (x1 < c.Min_Span_Px) x1 = c.Min_Span_Px;
        if (x2 > c.Max_Span_Px) x2 = c.Max_Span_Px;
        const VSpan_Node* span = c.Span_List_Head_Ptrs[y];
        if (!span) return;
        std::uint8_t* row = c.Buffer_Line_Ptrs[y];
        while (span && x1 > span->EndPx) span = span->Next;   // spans left of the run
        while (span) {
            if (x2 < span->StartPx) return;                   // run left of this span -> done
            const int s = x1 > span->StartPx ? x1 : span->StartPx;
            const int e = x2 < span->EndPx ? x2 : span->EndPx;
            if (e >= s) memset(row + s, color, static_cast<size_t>(e - s + 1));
            if (x2 <= span->EndPx) return;                    // run fully painted
            span = span->Next;                                // the asm resume machine:
            if (!span) return;                                // continue against the next
            x1 = span->StartPx;                               // span; gaps contribute none
        }
    }

    static void ctx_draw_line(const slpblit::BlitContext& c, int x1, int y1, int x2, int y2,
                              const std::uint8_t color, const int band_y0, const int band_y1) {
        // TDrawArea::DrawLine — the HLine-run decomposition verbatim
        if (x1 == x2) {
            int ya = y1, yb = y2;
            if (y1 > y2) { ya = y2; yb = y1; }
            for (int y = ya; y <= yb; ++y)
                ctx_hline(c, x1, x2, y, color, band_y0, band_y1);
            return;
        }
        if (y1 == y2) {
            ctx_hline(c, x1, x2, y1, color, band_y0, band_y1);
            return;
        }
        int xa = x1, xb = x2, ya = y1, yb = y2;
        if (x2 < x1) { xa = x2; xb = x1; ya = y2; yb = y1; }
        int y = ya;
        const int ydir = ya >= yb ? -1 : 1;
        int ycount = ya >= yb ? ya - yb + 1 : yb - ya + 1;
        const int xcount = xb - xa + 1;
        if (xcount < ycount) {
            // steep: one-pixel runs per row
            int err = 0;
            for (;;) {
                ctx_hline(c, xa, xa, y, color, band_y0, band_y1);
                if (y == yb) break;
                const int t = xcount + err;
                err += xcount;
                if (err >= ycount) { ++xa; err = t - ycount; }
                y += ydir;
            }
        } else {
            // shallow: per-row x runs
            int run_start = xa;
            int err = 0;
            for (int x = xa; x < xb; ++x) {
                err += ycount;
                if (err >= xcount) {
                    ctx_hline(c, run_start, x, y, color, band_y0, band_y1);
                    y += ydir;
                    err -= xcount;
                    run_start = x + 1;
                }
            }
            ctx_hline(c, run_start, xb, y, color, band_y0, band_y1);
        }
    }

    static void ctx_gdi_draw(const DClipInfo_Node* node, const slpblit::BlitContext& c,
                             const int band_y0, const int band_y1) {
        // Draw_GDI_Object's segment list verbatim (types 1-9; other types draw
        // nothing there either)
        const std::uint8_t color = static_cast<std::uint8_t>(node->Draw_Flag);
        switch (node->Node_Type) {
        case 1:
            ctx_draw_line(c, node->xpt[0], node->xpt[1], node->xpt[2], node->xpt[3], color, band_y0, band_y1);
            ctx_draw_line(c, node->xpt[2], node->xpt[3], node->xpt[4], node->xpt[5], color, band_y0, band_y1);
            ctx_draw_line(c, node->xpt[4], node->xpt[5], node->xpt[6], node->xpt[7], color, band_y0, band_y1);
            ctx_draw_line(c, node->xpt[6], node->xpt[7], node->xpt[0], node->xpt[1], color, band_y0, band_y1);
            break;
        case 2:
        case 9: {
            // hatched rect: rows [xpt[1], xpt[3]], first edge when xpt[5],
            // red edge (global color_red @0x69B553) when xpt[7]. Clamp the
            // row loop to the band (rows outside paint nothing either way).
            const std::uint8_t red = *reinterpret_cast<const std::uint8_t*>(0x69B553);
            int ya = node->xpt[1], yb = node->xpt[3];
            if (ya < band_y0) ya = band_y0;
            if (yb > band_y1 - 1) yb = band_y1 - 1;
            for (int yrow = ya; yrow <= yb; ++yrow) {
                if (node->xpt[5])
                    ctx_draw_line(c, node->xpt[0], yrow, node->xpt[4], yrow, color, band_y0, band_y1);
                if (node->xpt[7])
                    ctx_draw_line(c, node->xpt[6], yrow, node->xpt[2], yrow, red, band_y0, band_y1);
            }
            break;
        }
        case 4:
            ctx_draw_line(c, node->xpt[0], node->xpt[1], node->xpt[2], node->xpt[1], color, band_y0, band_y1);
            ctx_draw_line(c, node->xpt[0], node->xpt[3], node->xpt[2], node->xpt[3], color, band_y0, band_y1);
            ctx_draw_line(c, node->xpt[0], node->xpt[1], node->xpt[0], node->xpt[3], color, band_y0, band_y1);
            ctx_draw_line(c, node->xpt[2], node->xpt[1], node->xpt[2], node->xpt[3], color, band_y0, band_y1);
            break;
        case 5:
            ctx_draw_line(c, node->xpt[0], node->xpt[1], node->xpt[2], node->xpt[3], color, band_y0, band_y1);
            break;
        case 6: {
            // closed 8-point polygon (the unit selection octagon): points as
            // int16 pairs (xpt[0..7], ypt[0..7])
            const int px[8] = { node->xpt[0], node->xpt[2], node->xpt[4], node->xpt[6],
                                node->ypt[0], node->ypt[2], node->ypt[4], node->ypt[6] };
            const int py[8] = { node->xpt[1], node->xpt[3], node->xpt[5], node->xpt[7],
                                node->ypt[1], node->ypt[3], node->ypt[5], node->ypt[7] };
            for (int k = 0; k < 7; ++k)
                ctx_draw_line(c, px[k], py[k], px[k + 1], py[k + 1], color, band_y0, band_y1);
            ctx_draw_line(c, px[7], py[7], px[0], py[0], color, band_y0, band_y1);
            break;
        }
        case 7:
        case 8: {
            // open/closed point list: point k = (xpt[k], ypt[k]), k = 0..Point_Count
            int pc = node->Point_Count;
            if (pc > 7) pc = 7;
            for (int k = 0; k < pc; ++k)
                ctx_draw_line(c, node->xpt[k], node->ypt[k], node->xpt[k + 1], node->ypt[k + 1],
                              color, band_y0, band_y1);
            if (node->Node_Type == 8)
                ctx_draw_line(c, node->xpt[pc], node->ypt[pc], node->xpt[0], node->ypt[0],
                              color, band_y0, band_y1);
            break;
        }
        default:
            break;
        }
    }

    // Visible row span of a GDI node (raw endpoint rows per type; the hline
    // clip handles out-of-view rows). false = type Draw_GDI_Object renders
    // nothing for.
    static bool gdi_row_span(const DClipInfo_Node* node, int& y0, int& y1) {
        int lo = 0, hi = -1;
        switch (node->Node_Type) {
        case 1:
        case 6:
            lo = hi = node->xpt[1];
            for (const int yy : { node->xpt[3], node->xpt[5], node->xpt[7],
                                  node->ypt[1], node->ypt[3], node->ypt[5], node->ypt[7] }) {
                if (yy < lo) lo = yy;
                if (yy > hi) hi = yy;
            }
            break;
        case 2:
        case 9:
            lo = node->xpt[1];
            hi = node->xpt[3];
            break;
        case 4:
        case 5:
            lo = node->xpt[1] < node->xpt[3] ? node->xpt[1] : node->xpt[3];
            hi = node->xpt[1] < node->xpt[3] ? node->xpt[3] : node->xpt[1];
            break;
        case 7:
        case 8: {
            int pc = node->Point_Count;
            if (pc > 7) pc = 7;
            lo = hi = node->ypt[0];
            for (int k = 1; k <= pc; ++k) {
                if (node->ypt[k] < lo) lo = node->ypt[k];
                if (node->ypt[k] > hi) hi = node->ypt[k];
            }
            break;
        }
        default:
            return false;
        }
        y0 = lo;
        y1 = hi + 1;
        return true;
    }

    // ---------------------------------------------------------------------------
    // [SPEC-VERIFY] ground-truth check of the RING journal path on vanilla
    // frames (the analogue of [GDI-VERIFY]): snapshot the spec draw's rows,
    // let the engine's spec dispatch draw, restore the frame, then replay the
    // single draw through the ring derivation (ring header + node args +
    // transcribed colour setters) into a scratch surface and diff. Validates:
    // the ring-header fields, the node->arg derivation and the colour-setter
    // transcription — everything the ring journal path adds over the plain
    // spec draw. Run on /p1 OFF frames (the engine path must execute).
    constexpr int kSverCap = 300;
    bool g_sverArmed = false;
    int g_sverCount = 0;
    std::uint64_t g_sverChecked = 0;
    std::uint64_t g_sverMismatches = 0;
    int g_sverRows = 0, g_sverWidth = 0;
    std::vector<std::uint8_t> g_sverPre, g_sverPost, g_sverScratch;
    std::vector<std::uint8_t*> g_sverScratchRows;
    slpblit::SpecCompactCtx g_sverSnap;
    int g_sverY0 = 0, g_sverY1 = 0;

    void sver_ensure(const slpblit::SpecCompactCtx& c) {
        const int rows = c.Max_Line + 1;
        const int width = c.Max_Span_Px + 1;
        if (g_sverRows == rows && g_sverWidth == width) return;
        g_sverRows = rows;
        g_sverWidth = width;
        const size_t n = static_cast<size_t>(rows) * static_cast<size_t>(width);
        g_sverPre.assign(n, 0);
        g_sverPost.assign(n, 0);
        g_sverScratch.assign(n, 0);
        g_sverScratchRows.resize(rows);
        for (int r = 0; r < rows; ++r)
            g_sverScratchRows[r] = &g_sverScratch[static_cast<size_t>(r) * width];
    }

    void sver_copy_rows(std::vector<std::uint8_t>& dst, const slpblit::SpecCompactCtx& c,
                        const int y0, const int y1) {
        for (int r = y0; r < y1; ++r)
            memcpy(&dst[static_cast<size_t>(r) * g_sverWidth],
                   c.Buffer_Line_Ptrs[r], g_sverWidth);
    }

    void sver_restore_rows(const std::vector<std::uint8_t>& src, const slpblit::SpecCompactCtx& c,
                           const int y0, const int y1) {
        for (int r = y0; r < y1; ++r)
            memcpy(c.Buffer_Line_Ptrs[r],
                   &src[static_cast<size_t>(r) * g_sverWidth], g_sverWidth);
    }

    // ---------------------------------------------------------------------------
    // [GDI-VERIFY] engine-vs-transcription check on vanilla frames: snapshot
    // the node's rows, let the engine Draw_GDI_Object draw, restore the frame,
    // replay the node through ctx_gdi_draw into a scratch surface and diff.
    // The A/B cannot validate the GDI transcription (both of its sides run
    // it), so this is the transcription's ground-truth gate — run it on a
    // /p1-off (vanilla dispatch) session before trusting MT rings.

    constexpr int kGdivCap = 300;
    bool g_gdivArmed = false;
    int g_gdivCount = 0;
    std::uint64_t g_gdivChecked = 0;
    std::uint64_t g_gdivMismatches = 0;
    int g_gdivRows = 0, g_gdivWidth = 0;
    std::vector<std::uint8_t> g_gdivPre, g_gdivPost, g_gdivScratch;
    std::vector<std::uint8_t*> g_gdivScratchRows;
    slpblit::BlitContext g_gdivCtx;
    int g_gdivY0 = 0, g_gdivY1 = 0;

    void gdiv_ensure(const slpblit::BlitContext& c) {
        const int rows = c.Max_Line + 1;
        const int width = c.Max_Span_Px + 1;
        if (g_gdivRows == rows && g_gdivWidth == width) return;
        g_gdivRows = rows;
        g_gdivWidth = width;
        const size_t n = static_cast<size_t>(rows) * static_cast<size_t>(width);
        g_gdivPre.assign(n, 0);
        g_gdivPost.assign(n, 0);
        g_gdivScratch.assign(n, 0);
        g_gdivScratchRows.resize(rows);
        for (int r = 0; r < rows; ++r)
            g_gdivScratchRows[r] = &g_gdivScratch[static_cast<size_t>(r) * width];
    }

    void gdiv_copy_rows(std::vector<std::uint8_t>& dst, const slpblit::BlitContext& c,
                        const int y0, const int y1) {
        for (int r = y0; r < y1; ++r)
            memcpy(&dst[static_cast<size_t>(r) * g_gdivWidth],
                   c.Buffer_Line_Ptrs[r], g_gdivWidth);
    }

    void gdiv_restore_rows(const std::vector<std::uint8_t>& src, const slpblit::BlitContext& c,
                           const int y0, const int y1) {
        for (int r = y0; r < y1; ++r)
            memcpy(c.Buffer_Line_Ptrs[r],
                   &src[static_cast<size_t>(r) * g_gdivWidth], g_gdivWidth);
    }

    // ---------------------------------------------------------------------------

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
            if (e.rows_y1 <= e.rows_y0) continue;
            slpblit::BlitContext rc;
            rc.clear();
            const int impl = (g_abMode == 2) ? (e.impl ^ 1) : e.impl;
            if (e.kind == K_Gdi) {
                rc = e.ctx;
                rc.Buffer_Line_Ptrs = g_ab.scratch_rows.data();
                ctx_gdi_draw(e.node, rc, 0, g_ab.rows);
            } else if (e.kind == K_Spec) {
                if (e.node) {
                    // [P1-RING] derive from the occluded node + ring header;
                    // raw draw args (bands = 1 semantics: no pre-clip)
                    fill_ring_ctx(g_specRings[e.ring], rc);
                    rc.Buffer_Line_Ptrs = g_ab.scratch_rows.data();
                    slpblit::set_special_colors(static_cast<unsigned int>(e.node->OcclusionColor1),
                                                static_cast<unsigned int>(e.node->OcclusionColor2), rc);
                    slpblit::enable_special_colors(-1, e.node->OcclusionColor2 <= 0 ? 0 : -1, rc);
                    const int* si = reinterpret_cast<const int*>(e.node->Shape);
                    const void* base = e.node->Shape_Base;
                    const int xc = e.node->Draw_X;
                    const int yc = e.node->Draw_Y;
                    const int fog = e.node->Draw_Flag & 3;
                    if (impl)
                        slpblit::CtxSpecialDraw_SpriteOpt(rc, base, xc, yc, si[4], si[5],
                                                          si[0], si[1], fog);
                    else
                        slpblit::CtxSpecialDraw_SpriteRef(rc, base, xc, yc, si[4], si[5],
                                                          si[0], si[1], fog);
                } else {
                    rc = e.ctx;
                    rc.Buffer_Line_Ptrs = g_ab.scratch_rows.data();
                    if (impl)
                        slpblit::CtxSpecialDraw_SpriteOpt(rc, e.slp, e.x, e.y, e.w, e.h,
                                                          e.data_off, e.outline_off, e.fog);
                    else
                        slpblit::CtxSpecialDraw_SpriteRef(rc, e.slp, e.x, e.y, e.w, e.h,
                                                          e.data_off, e.outline_off, e.fog);
                }
            } else {
                rc = e.ctx;
                rc.Buffer_Line_Ptrs = g_ab.scratch_rows.data();
                if (impl)
                    slpblit::CtxDraw_SpriteOpt(rc, e.slp, e.x, e.y, e.w, e.h,
                                               e.data_off, e.outline_off, e.fog);
                else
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
void set_fast(bool on) { g_fastPath = on; }
bool fast() { return g_fastPath; }

void set_auto(int windows_per_phase) {
    g_autoWindows = windows_per_phase < 0 ? 0 : windows_per_phase;
    g_autoCount = 0;
    if (g_autoWindows >= 2) { g_autoPhase = 0; g_enabled = false; }   // rotation starts at seq
}
int auto_windows_per_phase() { return g_autoWindows; }

// [P1-AUTO] called by rendertiming at each report-window rollover. Returns
// the phase stamp for the COMPLETED window and advances the 3-phase rotation
// (seq -> MT -> MTF) at the window boundary — frame-aligned, so every window
// is a pure-phase sample. With auto off, the stamp is the current manual
// phase.
const char* auto_window_tick() {
    if (g_autoWindows <= 0)
        return g_enabled ? "MT" : "seq";
    const char* stamp = (g_autoPhase == 0) ? "seq" : ((g_autoPhase == 1) ? "MT" : "MTF");
    if (++g_autoCount >= g_autoWindows) {
        g_autoCount = 0;
        g_autoPhase = (g_autoPhase + 1) % 3;
        switch (g_autoPhase) {
        case 0: g_enabled = false; break;
        case 1: g_enabled = true; g_fastPath = false; break;   // current P1 MT
        case 2: g_enabled = true; g_fastPath = true; break;    // [P1-FAST] package
        }
        char line[96];
        std::snprintf(line, sizeof(line), "[P1-AUTO] phase %d/3 -> %s\r\n",
                      g_autoPhase, g_enabled ? (g_fastPath ? "MT+fast" : "MT") : "sequential");
        Log(line);
    }
    return stamp;
}
void arm_gdi_verify(bool on) { g_gdivArmed = on; }
bool gdi_verify_armed() { return g_gdivArmed; }

// [SPEC-VERIFY] ring-path ground truth (see the anon-namespace block):
// spec_verify_begin before the vanilla dispatch of a spec draw; when it
// returns true, call spec_verify_end after — the frame is restored to
// vanilla and the ring-derived replay is diffed against the engine's pixels
// (gb-p1replay.log, capped at 300 draws per arm).
void arm_spec_verify(bool on) { g_sverArmed = on; }
bool spec_verify_armed() { return g_sverArmed; }
bool spec_verify_begin(DClipInfo_Node* node, const void* slp, int x, int y, int width, int height,
                       int data_offset, int outline_offset, int fog) {
    if (!g_sverArmed || g_sverCount >= kSverCap) return false;
    slpblit::snapshot_spec_compact(g_sverSnap);
    slpblit::draw_row_span_compact(g_sverSnap, y, height, &g_sverY0, &g_sverY1);
    if (g_sverY0 < g_sverSnap.Draw_Y) g_sverY0 = g_sverSnap.Draw_Y;
    const int mask_end = g_sverSnap.static_clip_mask + 1;
    if (g_sverY1 > mask_end) g_sverY1 = mask_end;
    if (g_sverY1 <= g_sverY0) return false;           // paints nothing
    sver_ensure(g_sverSnap);
    sver_copy_rows(g_sverPre, g_sverSnap, g_sverY0, g_sverY1);
    return true;
}

void spec_verify_end(DClipInfo_Node* node, const void* slp, int x, int y, int width, int height,
                     int data_offset, int outline_offset, int fog) {
    sver_copy_rows(g_sverPost, g_sverSnap, g_sverY0, g_sverY1);
    // restore the vanilla frame (the engine's draw is unwound)
    sver_restore_rows(g_sverPre, g_sverSnap, g_sverY0, g_sverY1);
    // replay via the ring derivation into the scratch surface: ring header
    // + node args + transcribed colour setters, FULL raw draw (no band clip)
    memcpy(&g_sverScratch[static_cast<size_t>(g_sverY0) * g_sverWidth],
           &g_sverPre[static_cast<size_t>(g_sverY0) * g_sverWidth],
           static_cast<size_t>(g_sverY1 - g_sverY0) * g_sverWidth);
    slpblit::BlitContext rc;
    rc.clear();
    rc.Buffer_Line_Ptrs = g_sverScratchRows.data();
    rc.Min_Line = g_sverSnap.Min_Line;
    rc.Max_Line = g_sverSnap.Max_Line;
    rc.Min_Span_Px = g_sverSnap.Min_Span_Px;
    rc.Max_Span_Px = g_sverSnap.Max_Span_Px;
    rc.Draw_X = g_sverSnap.Draw_X;
    rc.Draw_Y = g_sverSnap.Draw_Y;
    rc.static_clip_mask = g_sverSnap.static_clip_mask;
    rc.Line_List = g_sverSnap.Line_List;
    slpblit::set_special_colors(static_cast<unsigned int>(node->OcclusionColor1),
                                static_cast<unsigned int>(node->OcclusionColor2), rc);
    slpblit::enable_special_colors(-1, node->OcclusionColor2 <= 0 ? 0 : -1, rc);
    const int* si = reinterpret_cast<const int*>(node->Shape);
    slpblit::CtxSpecialDraw_SpriteOpt(rc, node->Shape_Base, node->Draw_X, node->Draw_Y,
                                      si[4], si[5], si[0], si[1], node->Draw_Flag & 3);
    // diff
    std::uint64_t diffs = 0;
    int first_row = -1, first_col = -1;
    std::uint8_t first_eng = 0, first_mine = 0;
    for (int r = g_sverY0; r < g_sverY1; ++r) {
        const std::uint8_t* p = &g_sverPost[static_cast<size_t>(r) * g_sverWidth];
        const std::uint8_t* q = &g_sverScratch[static_cast<size_t>(r) * g_sverWidth];
        if (memcmp(p, q, static_cast<size_t>(g_sverWidth)) == 0) continue;
        for (int c = 0; c < g_sverWidth; ++c) {
            if (p[c] != q[c]) {
                ++diffs;
                if (first_row < 0) {
                    first_row = r; first_col = c;
                    first_eng = p[c]; first_mine = q[c];
                }
            }
        }
    }
    ++g_sverChecked;
    g_sverMismatches += diffs;
    ++g_sverCount;
    if (diffs) {
        char line[192];
        std::snprintf(line, sizeof(line),
                      "[SVER] DIFF spec draw: %llu px, first (row %d, col %d) eng %02X mine %02X\r\n",
                      static_cast<unsigned long long>(diffs),
                      first_row, first_col, first_eng, first_mine);
        Log(line);
    }
    if (g_sverCount >= kSverCap) {
        char line[160];
        std::snprintf(line, sizeof(line),
                      "[SVER] done: %d draws, %llu px-diffs total\r\n",
                      g_sverCount, static_cast<unsigned long long>(g_sverMismatches));
        Log(line);
        g_sverArmed = false;
    }
}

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

bool journal_special(DClipInfo_Node* node, const void* slp, int x, int y, int width, int height,
                     int data_offset, int outline_offset, int fog) {
    if (!g_capturing) return false;   // before the first sprite: vanilla inline
    Entry& e = g_journal.emplace_back();
    e.kind = K_Spec;
    e.impl = slpblit::get_impl();
    // snapshot AFTER the walk's ASMSetStaticClipMask/special-colour calls for
    // this node (the wrapper runs at the draw site — the state of record)
    if (g_fastPath && node) {
        // [P1-RING] node-pointer journaling: the draw args and the special
        // colours are all derivable from the occluded node at replay time; only
        // the RING-CONSTANT state is snapshotted, once per distinct
        // ASMSetStaticClipMask parameter set (detected by the mask-set fields
        // moving — a new ring). Ring-constant snapshot = ~48 bytes per ring
        // instead of ~130+ bytes per draw.
        slpblit::SpecCompactCtx snap;
        slpblit::snapshot_spec_compact(snap);
        if (g_specRings.empty()
            || g_specRings.back().Line_List != snap.Line_List
            || g_specRings.back().Draw_X != snap.Draw_X
            || g_specRings.back().Draw_Y != snap.Draw_Y
            || g_specRings.back().static_clip_mask != snap.static_clip_mask
            || g_specRings.back().Buffer_Line_Ptrs != snap.Buffer_Line_Ptrs)
            g_specRings.push_back(snap);
        e.node = node;                                   // the occluded node
        e.ring = static_cast<int>(g_specRings.size()) - 1;
        // visible span (PlanRows clamp x mask extent) — computed at journal
        slpblit::draw_row_span_compact(snap, y, height, &e.rows_y0, &e.rows_y1);
        if (e.rows_y0 < snap.Draw_Y) e.rows_y0 = snap.Draw_Y;
        const int mask_end = snap.static_clip_mask + 1;
        if (e.rows_y1 > mask_end) e.rows_y1 = mask_end;
        e.slp = nullptr;   // args derive from the node at replay
        e.x = e.y = e.w = e.h = e.data_off = e.outline_off = e.fog = 0;
    } else {
        // full-snapshot baseline path (fast package off — the A/B baseline)
        slpblit::SnapshotGlobals(e.ctx);
        e.node = nullptr;
        slpblit::draw_row_span(e.ctx, y, height, &e.rows_y0, &e.rows_y1);
        if (e.rows_y0 < e.ctx.Draw_Y) e.rows_y0 = e.ctx.Draw_Y;
        const int mask_end = e.ctx.static_clip_mask + 1;
        if (e.rows_y1 > mask_end) e.rows_y1 = mask_end;
        e.slp = slp;
        e.x = x; e.y = y; e.w = width; e.h = height;
        e.data_off = data_offset; e.outline_off = outline_offset; e.fog = fog;
    }
    e.view = nullptr; e.area = nullptr;
    ++g_specJournaled;
    return true;
}

bool journal_gdi(RGE_View* view, DClipInfo_Node* node, TDrawArea* area) {
    if (!g_capturing) return false;   // before the first sprite: vanilla inline
    Entry& e = g_journal.emplace_back();
    e.kind = K_Gdi;
    e.impl = 0;
    // the surface/mask state of record (Buffer_Line_Ptrs, span chains,
    // Min/Max_Line, Min/Max_Span_Px) for the transcribed line primitives
    slpblit::SnapshotGlobals(e.ctx);
    // visible row span from the node's geometry (per type); unknown types are
    // dead entries — vanilla Draw_GDI_Object renders nothing for them either
    e.rows_y0 = e.rows_y1 = 0;
    int y0 = 0, y1 = 0;
    if (gdi_row_span(node, y0, y1)) {
        // clamp to the view rows; dead when entirely outside
        if (y0 < e.ctx.Min_Line) y0 = e.ctx.Min_Line;
        const int end = e.ctx.Max_Line + 1;
        if (y1 > end) y1 = end;
        if (y0 < 0) y0 = 0;
        if (y1 < y0) y1 = y0;
        e.rows_y0 = y0;
        e.rows_y1 = y1;
    }
    e.slp = nullptr;
    e.x = e.y = e.w = e.h = e.data_off = e.outline_off = e.fog = 0;
    e.view = view; e.node = node; e.area = area;
    ++g_gdiJournaled;
    return true;
}

// ---------------------------------------------------------------------------
// The join: band replay of the whole journal (+ A/B). Runs on the render thread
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
    const int bands = bandpool::worker_count() + 1;

    // [P1-FAST] per-band entry lists: O(N) partition (dead entries excluded,
    // multi-band straddlers added to every band they touch, journal order
    // preserved per band), so each band skips the B x N cross-band scan.
    // band_of inverts the band layout arithmetic exactly (base/rem split).
    bool use_lists = false;
    const int* listsPtrs[bandpool::kMaxWorkers + 1] = {};
    int listsCounts[bandpool::kMaxWorkers + 1] = {};
    if (g_fastPath) {
        use_lists = true;
        const int base = rows / bands;
        const int rem = rows % bands;
        const int splitEnd = rem * (base + 1);
        auto band_of = [&](int y) {
            if (y < splitEnd) return y / (base + 1);
            return rem + (y - splitEnd) / base;
        };
        for (int b = 0; b < bands; ++b) g_bandLists[b].clear();
        for (int i = 0; i < count; ++i) {
            const Entry& e = entries[i];
            if (e.rows_y1 <= e.rows_y0) continue;              // dead: never painted
            const int blo = band_of(e.rows_y0);
            const int bhi = band_of(e.rows_y1 - 1);
            for (int b = blo; b <= bhi; ++b) g_bandLists[b].push_back(i);
        }
        for (int b = 0; b < bands; ++b) {
            listsPtrs[b] = g_bandLists[b].data();
            listsCounts[b] = static_cast<int>(g_bandLists[b].size());
        }
    }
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
    BandArgs args{ entries, count, bands, rows, use_lists,
                   use_lists ? listsPtrs : nullptr,
                   use_lists ? listsCounts : nullptr };
    bandpool::run_parallel({ &p1_band_fn, &args, args.bands });
    const std::uint64_t t1 = QpcNow();

    // [A/B] banded state: the rows after the band replay (sprites + spec +
    // GDI all painted in-chain; the scratch replays the same three kinds).
    // The GDI main-list no longer exists.
    if (g_abMode) {
        ab_copy_rows(g_ab.banded, e0->ctx);
        ab_copy_rows(g_ab.banded2, e0->ctx);
    }

    // No main-list remains: sprites, spec draws AND GDI nodes (the selection
    // rings/footprints — the RGE_Static_Object::*frame* capture functions add
    // them as GDI nodes; Draw_GDI_Object renders them as TDrawArea::DrawLine
    // primitives) all replay IN-CHAIN inside the band walk, so painter order
    // holds per band exactly as vanilla. RGE_View__Draw_GDI_Object /
    // TDrawArea__DrawLine are no longer invoked in MT frames.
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

// ---------------------------------------------------------------------------
// [GDI-VERIFY] engine-vs-transcription check (see the anon-namespace block).
// gdi_verify_begin snapshots the node's row slice; then the caller runs the
// VANILLA engine draw; gdi_verify_end restores the frame and diffs the
// transcription against it. Returns false when not armed / nothing to check.

bool gdi_verify_begin(DClipInfo_Node* node) {
    if (!g_gdivArmed || g_gdivCount >= kGdivCap) return false;
    int y0 = 0, y1 = 0;
    if (!gdi_row_span(node, y0, y1)) return false;    // unknown type: nothing drawn
    slpblit::SnapshotGlobals(g_gdivCtx);
    if (y0 < g_gdivCtx.Min_Line) y0 = g_gdivCtx.Min_Line;
    int end = g_gdivCtx.Max_Line + 1;
    if (y1 > end) y1 = end;
    if (y0 < 0) y0 = 0;
    if (y1 <= y0) return false;
    gdiv_ensure(g_gdivCtx);
    g_gdivY0 = y0;
    g_gdivY1 = y1;
    gdiv_copy_rows(g_gdivPre, g_gdivCtx, y0, y1);
    return true;
}

void gdi_verify_end(DClipInfo_Node* node) {
    gdiv_copy_rows(g_gdivPost, g_gdivCtx, g_gdivY0, g_gdivY1);
    // restore the vanilla frame (the engine's draw is unwound; the frame the
    // player sees stays exactly vanilla)
    gdiv_restore_rows(g_gdivPre, g_gdivCtx, g_gdivY0, g_gdivY1);
    // transcription into the scratch surface (seeded with the pre state),
    // full rows — the primitive clipping is the transcription's own
    memcpy(&g_gdivScratch[static_cast<size_t>(g_gdivY0) * g_gdivWidth],
           &g_gdivPre[static_cast<size_t>(g_gdivY0) * g_gdivWidth],
           static_cast<size_t>(g_gdivY1 - g_gdivY0) * g_gdivWidth);
    slpblit::BlitContext rc = g_gdivCtx;
    rc.Buffer_Line_Ptrs = g_gdivScratchRows.data();
    ctx_gdi_draw(node, rc, 0, g_gdivRows);
    // diff
    std::uint64_t diffs = 0;
    int first_row = -1, first_col = -1;
    std::uint8_t first_eng = 0, first_mine = 0;
    for (int r = g_gdivY0; r < g_gdivY1; ++r) {
        const std::uint8_t* p = &g_gdivPost[static_cast<size_t>(r) * g_gdivWidth];
        const std::uint8_t* q = &g_gdivScratch[static_cast<size_t>(r) * g_gdivWidth];
        if (memcmp(p, q, static_cast<size_t>(g_gdivWidth)) == 0) continue;
        for (int ccol = 0; ccol < g_gdivWidth; ++ccol) {
            if (p[ccol] != q[ccol]) {
                ++diffs;
                if (first_row < 0) {
                    first_row = r; first_col = ccol;
                    first_eng = p[ccol]; first_mine = q[ccol];
                }
            }
        }
    }
    ++g_gdivChecked;
    g_gdivMismatches += diffs;
    ++g_gdivCount;
    if (diffs) {
        char line[192];
        std::snprintf(line, sizeof(line),
                      "[GDIV] DIFF node type %d: %llu px, first (row %d, col %d) eng %02X mine %02X\r\n",
                      static_cast<int>(node->Node_Type),
                      static_cast<unsigned long long>(diffs),
                      first_row, first_col, first_eng, first_mine);
        Log(line);
    }
    if (g_gdivCount >= kGdivCap) {
        char line[160];
        std::snprintf(line, sizeof(line),
                      "[GDIV] done: %d nodes, %llu checked px-diffs total\r\n",
                      g_gdivCount, static_cast<unsigned long long>(g_gdivMismatches));
        Log(line);
        g_gdivArmed = false;
    }
}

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
                         "P1 stage8: %s, pool %d worker(s), AB %d, fast %d, auto %d win/phase | "
                         "frames %llu, sprites %llu, spec %llu, gdi %llu, skips/last-frame %llu | "
                         "band %.3f ms, main-list %.3f ms (avg/frame)\n",
                         g_enabled ? "armed" : "off",
                         bandpool::worker_count(), g_abMode, g_fastPath ? 1 : 0, g_autoWindows,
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
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_P1_GDIV") && len > 0)
        g_gdivArmed = _stricmp(env, "1") == 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_P1_SVER") && len > 0)
        g_sverArmed = _stricmp(env, "1") == 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_P1_FAST") && len > 0)
        g_fastPath = _stricmp(env, "1") == 0 || _stricmp(env, "on") == 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_P1_AUTO") && len > 0) {
        const int v = atoi(env);
        g_autoWindows = v >= 2 ? v : 0;
    }

    char line[160];
    std::snprintf(line, sizeof(line),
                  "[P1] spritereplay ready: mt %d (gate: ctx mode + pool >= 2 workers), "
                  "ab %d\r\n", g_enabled ? 1 : 0, g_abMode);
    Log(line);
}

} // namespace spritereplay
