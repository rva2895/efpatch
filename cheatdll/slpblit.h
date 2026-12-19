#pragma once

// Context-based reimplementation of the "This is Cool" ASM SLP sprite blitter
// (THIS_COD 0x648000-0x652xxx) — the prerequisite for band-parallel sprite
// replay (docs/rendering-mt-analysis.md §7).
//
// The ASM interpreter keeps its entire working set in module globals (~1.9k
// ds: references), which makes it impossible to run two blits concurrently.
// This module implements the same interpreter against a BlitContext, verified
// A/B against the ASM original at every call (see BLIT_MODE_AB below).
//
// The transcription source of truth is the IDA listing (battlegrounds_x2.lst);
// the module is hand-written assembly and was never compiled from C, so no
// decompiler output was trusted for its semantics. Everything below — command
// dispatch tables (0x650400/0x650440/0x650480/0x6504C0 and the mirror sets at
// 0x650500-0x6505FC), the row-header decode (0x651D22-0x651D92), the pixel op
// families (copy/fill/xform/xlate loops in the function chunks), the special
// colors and the fog/shadow mask computation — was transcribed handler by
// handler from that listing (see the .cpp for the annotated map).

#include <stdint.h>

struct VSpan_Node;

namespace slpblit {

// Blitter selection.
enum BlitMode {
    BLIT_MODE_ASM = 0,   // vanilla ASM blitter (fallback; NOT the default —
                         // the compiled default is CTX + impl OPT since
                         // 2026-12-14; env/chat still select any mode)
    BLIT_MODE_CTX = 1,   // context-based C++ blitter
    BLIT_MODE_AB = 2,    // verification: run BOTH on every call over the same
                         // state, diff the touched pixels, keep the ASM result
                         // so the frame stays vanilla. 3x sprite-pass cost —
                         // for verification, not timing.
    BLIT_MODE_REFAB = 3, // optimization verification: the REFERENCE ctx
                         // implementation (validated bit-exact against the
                         // ASM) vs the OPTIMIZED implementation, same state,
                         // diff every touched pixel, keep the REF result.
                         // Full A/B on every call — optimization work only.
};

// Per-call working set (docs/rendering-mt-analysis.md §7.3). Persistent state
// only; the per-call/per-row scratch of the ASM module (dword_7A400C..7A4054
// and color_and/or/xform_and) lives in locals inside the draw functions, which
// is equivalent because none of it survives a call.
struct BlitContext
{
    // destination surface + clip (from ASMSet_Surface_Info / the mask's
    // TSpan_List_Manager)
    uint8_t** Buffer_Line_Ptrs;         // dest row-pointer table (row 0 = view top)
    VSpan_Node** Span_List_Head_Ptrs;   // per-row clip span chains (forward walk)
    VSpan_Node** Span_List_Tail_Ptrs;   // per-row clip span chains (mirror walk)
    int Min_Line;
    int Max_Line;
    int Min_Span_Px;
    int Max_Span_Px;

    // colour state (from ASMSet_Color_Xform / sub_6518A0)
    uint32_t Xlate_Table;               // pointer to a 256-byte table
    uint32_t color_xform;               // replicated player-colour base byte
    uint32_t primary_color_xform;
    uint32_t alternate_color_xform;

    // shadow/HUD ops (from ASMSet_Shadowing / sub_6517C0)
    uint32_t shadowing_and[4];
    uint32_t shadowing_or[4];

    // occluder replay (from ASMSet/Enable_Special_Colors + ASMSetStaticClipMask)
    uint32_t special_color1;            // dword_7A4094
    uint32_t special_color2;            // dword_7A4098
    int special_colors_enabled;         // bit0 = color1, bit1 = color2
    uint32_t Clip_Mask;                 // Shape_Clip_Mask* (spec pass)
    int Draw_X;                         // spec pass anchor
    int Draw_Y;
    int static_clip_mask;
    uint32_t Line_List;                 // spec pass row table

    // Graceful bounds guard (see "original memory-safety bugs" in slpblit.cpp).
    // 0 = bit-faithful to the original, overruns included. 1 = clamp stream
    // walks and destination writes so a hostile/degenerate stream cannot read
    // or write outside the sprite blob / surface row. Identical output on
    // well-formed data (every guard predicate is a tautology there).
    int bounds_guard;

    void clear();
};

// Snapshot of the live ASM globals into a context. Used (a) at every dispatch
// so the ctx blitter always runs against byte-identical state, and (b) later
// to initialize per-worker contexts for the band-parallel step.
void SnapshotGlobals(BlitContext& ctx);

// The interpreters. Same signatures/semantics as the ASM entry points; `fog`
// carries Draw_Flag bits: bit0 = fog/shadow masks, bit1 = mirror. The context
// is read-only during a draw (all per-call scratch lives in locals), so one
// context can safely back a whole band of blits.
//
// CtxDraw_Sprite dispatches to the selected implementation (impl: 0 = REF,
// the reference validated bit-exact against the ASM; 1 = OPT, the evolving
// optimized copy — kept byte-identical by the refab mode). The explicit
// Ref/Opt entry points exist for the refab harness and the slpdiff bench;
// both implementations must stay byte-identical forever after.
int CtxDraw_Sprite(const BlitContext& ctx, const void* slp, int x, int y, int width, int height,
                   int data_offset, int outline_offset, int fog);
int CtxSpecialDraw_Sprite(const BlitContext& ctx, const void* slp, int x, int y, int width,
                          int height, int data_offset, int outline_offset, int fog);
int CtxDraw_SpriteRef(const BlitContext& ctx, const void* slp, int x, int y, int width, int height,
                      int data_offset, int outline_offset, int fog);
int CtxDraw_SpriteOpt(const BlitContext& ctx, const void* slp, int x, int y, int width, int height,
                      int data_offset, int outline_offset, int fog);
int CtxSpecialDraw_SpriteRef(const BlitContext& ctx, const void* slp, int x, int y, int width,
                             int height, int data_offset, int outline_offset, int fog);
int CtxSpecialDraw_SpriteOpt(const BlitContext& ctx, const void* slp, int x, int y, int width,
                             int height, int data_offset, int outline_offset, int fog);

// __cdecl call-site dispatchers (same ABI as ASMDraw_Sprite 0x651BC0 /
// ASMSpecialDraw_Sprite 0x6531E0). Wired at every call site of both functions:
// TShape::shape_draw internal 0x00543238, shape_mirror internal 0x005433F4,
// and the rendertiming stage wrappers for view_function_terrain's replay
// sites (0x0060EB83 / 0x0060EBDD / 0x0060F3AF / 0x0060F4B3).
int __cdecl DispatchDraw_Sprite(void* slp, int x, int y, int width, int height,
                                int data_offset, int outline_offset, int fog);
int __cdecl DispatchSpecialDraw_Sprite(void* slp, int x, int y, int width, int height,
                                       int data_offset, int outline_offset, int fog);

// Visible-row span of a draw under the ctx's clip: [*y0, *y1), using the
// exact PlanRows semantics including the y:=0 top-clamp quirk (a draw
// starting above Min_Line repositions to row 0 with its header tables
// skipped). *y1 <= *y0 means the draw paints nothing. This is the span the
// P1 band workers test for node-level skipping (the Min_Line/Max_Line
// band-clip mechanism is dead — docs §7.6.1 P1-VERIFY); it lives here so the
// quirk logic exists in exactly one place.
void draw_row_span(const BlitContext& ctx, int y, int height, int* y0, int* y1);

// [P1-FAST] compact snapshot of ONLY the ASM state the spec interpreter
// reads (CtxSpecialDraw_SpriteImpl + SpecDrawRows/SpecFindPair/SpecFillRun:
// Min/Max_Line, Min/Max_Span_Px, Buffer_Line_Ptrs, Draw_X/Y,
// static_clip_mask, Line_List, special colors + enabled flags — nothing
// else; verified against every c. field read in those functions). The spec
// sub-pass journals thousands of entries per frame; the full BlitContext
// snapshot costs ~4x this struct's copy. Apply by copying the fields back
// into a BlitContext (the unread fields stay zeroed at the caller).
struct SpecCompactCtx
{
    uint8_t** Buffer_Line_Ptrs;       // row-pointer table (the blitter's
                                      // Buffer_Line_Ptrs type)
    uint32_t Line_List;
    int Min_Line;
    int Max_Line;
    int Min_Span_Px;
    int Max_Span_Px;
    int Draw_X;
    int Draw_Y;
    int static_clip_mask;
    uint32_t special_color1;
    uint32_t special_color2;
    int special_colors_enabled;
};

void snapshot_spec_compact(SpecCompactCtx& out);
// compact-span variant of draw_row_span (reads Min/Max_Line of the compact)
void draw_row_span_compact(const SpecCompactCtx& c, int y, int height, int* y0, int* y1);

// [P1-RING] spec sub-pass state setters transcribed from the listing
// (ASMSet_Special_Colors 0x651940 / ASMEnable_Special_Colors 0x651980) —
// see slpblit.cpp for the byte-exact semantics. The inputs are the packed
// colour dwords the walk stores in the node's OccludingShape/
// OccludingShapeNum fields (colour values, not shape pointers). Used by the
// ring-level journal replay to derive per-occluded-draw state at replay
// time.
void set_special_colors(unsigned int packed1, unsigned int packed2, BlitContext& c);
void enable_special_colors(int enable1, int enable2, BlitContext& c);

void set_mode(int mode);
int get_mode();

// Implementation selection inside CTX mode: 0 = REF (reference, validated
// against the ASM), 1 = OPT (the optimized copy). EFPATCH_SLPBLIT_IMPL /
// /slpblit impl ref|opt.
void set_impl(int impl);
int get_impl();

// [P1-VERIFY] arms the band-replay verifier: the next kVerifyWindow draw
// calls are journaled, then replayed per-band vs sequential and compared
// (results in gb-slpblit.log). /slpblit verify.
#ifdef EFPATCH_RENDER_VERIFY
void arm_verify();
#endif

// Graceful bounds guard (BlitContext::bounds_guard). Default 0 = bit-faithful.
void set_bounds_guard(int on);
int bounds_guard();

// A/B counters (read by the periodic report / chat status).
#ifdef EFPATCH_RENDER_VERIFY
uint64_t ab_calls();
uint64_t ab_mismatches();
uint64_t ab_last_mismatch_row();
uint64_t ab_last_mismatch_col();

// refab counters (reference-vs-optimized verification).
uint64_t refab_calls();
uint64_t refab_mismatches();
#endif

// Multi-line stats report into the caller buffer: per-path timing
// (calls / total ms / max ms, QPC-based), the pixel-mix counters, and the
// refab opt/ref cycle ratio distribution (median / p95 from a ring of the
// last samples). Returns the number of chars written (excluding NUL).
int write_stats(char* out, int cap);

// Hook installation + log setup. Call once from setHooksCC, after
// initializeRenderTiming (no shared hook targets, order not load-bearing).
void initializeSlpBlit(HMODULE module);

} // namespace slpblit
