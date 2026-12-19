#pragma once

// [P4] Stage-5 region — the occlusion-compare + master-mask-build block of
// RGE_View::view_function_terrain, lifted out of the inline vft code by the
// project's first flow-redirect detour, then re-implemented serially
// (validation gate) and band-parallel (the payoff).
//
// Region ground truth (battlegrounds_x2.lst 882764.., decompile .c:443560):
//   bracket = Merge_n_Align return 0x0060EFF3 -> compose prep 0x0060F1EF.
//   1. Render_Rect1/Render_Rect2 per-line AddSpan fills into the master mask
//      (0x0060F01B/0x0060F030 and 0x0060F064/0x0060F079).
//   2. Per y-line double loop (top 0x0060F0A2):
//      loop 1 walks futur_objs->Draw_Clip_Nodes[y]; Draw_Level >= 6 nodes
//      scan the prior chain of the SAME line for a 33-word match over
//      [node+0Ch] (`repe cmpsw`, ecx=0x21); match -> prior->Node_Type = 0xFF
//      (byte write, offset 0x2C); no match -> AddShape_Align (0x0060F108,
//      when Node_Type == 0) or RGE_View::Add_GDI_Clip_Mask (0x0060F11F);
//      loop 2 (0x0060F12A..0x60F1C7) walks the prior chain skipping marked
//      nodes, scans the futur chain, and adds on no-match
//      (0x0060F1A7 / 0x0060F1B8).
//   3. Tail: esi/edi reloaded from [esp+0xC8]/[esp+0xCC]
//      (save_render_rect.left/top) before the compose prep.
//
// Why this is the project's first flow-redirect: the region is INLINE vft
// code with no call boundary. The detour is a 5-byte E9 at 0x0060EFF3 into
// an own thunk that (a) runs the whole region from C, (b) restores the
// register contract (esi/edi = rect left/top; ebp = the view — the
// continuation reads [ebp+...] everywhere), and (c) jumps to 0x0060F1EF.
// eax/ecx/edx are dead at the patch point (immediately after a call
// return); ebx is rewritten by the continuation before use. The vanilla
// bytes are saved so [CM-VERIFY] can run the ORIGINAL region in place
// (unpatch head + a temporary tail patch at 0x0060F1EF) for the mask A/B.
//
// Parallel design (docs §5.6, inverted by the 2026-12-14 split counters):
// the mask BUILD dominates ~3:1 over the compares (0.5x: region 1.58-1.61 =
// maskadd 1.11-1.24 + compare 0.37-0.47), so both halves parallelize:
//   phase 1 (bands over y-lines): both compare loops. Per-line state is
//     disjoint: the marks write prior nodes of the same line's chain only,
//     and re-marking is idempotent (0xFF over 0xFF). Shape/GDI adds are
//     DEFERRED as items — no mask mutation here.
//   phase 2 (main): rect fills + shape items expand to per-row spans
//     (AddShape_Align's own unit of work is the per-row AddSpan); counting
//     sort by master-mask row.
//   phase 3 (bands over mask rows): rows are disjoint per band; each band
//     runs a transcribed AddSpan (union = order-independent canonical set,
//     heads/tails/LeftMost/RightMost/Span_Count are row-local) against a
//     BAND-LOCAL node arena — the shared TSpan_Node_List pool is never
//     touched concurrently. Nodes freed by coalescing return to the band's
//     own arena; all pools reset per frame exactly like the engine's
//     (zones persist, books reset — ResetAll semantics).
//   tail (main): GDI items via the ORIGINAL Add_GDI_Clip_Mask (rare —
//     selection boxes/ghosts; keeps the line-Bresenham transcription out).
// The master mask's final interval SET (and every per-row int) is
// order-independent; consumers (compose, stage-8 clip) read interval sets
// only, so node addresses may differ from vanilla.
//
// Gates:
//   [CM-VERIFY]  in-place GDIV mask A/B: snapshot (mask interval sets +
//                per-row ints + prior Node_Type bytes) -> own run -> unwind
//                -> VANILLA region run in place (head bytes restored, a
//                temporary tail patch catches the region end) -> diff ->
//                unwind to the own result. EFPATCH_CLIPMASK_VERIFY=1 or
//                /clipmask verify; logs to gb-clipmask.log; capped frames.
//   [CM-AUTO]    the MT on/off A/B with P1 fixed (like [COMPOSE-AUTO]):
//                /clipmask auto N; rendertiming stamps "[RT]   cm phase: on|off"
//                and p1_phase_report.ps1 -Group cm aggregates.
//   perf: B_Stage5Region (bracket) + B_CmPhase1/Apply/Gdi rows; the
//   build share still lands in B_Stage5MaskAdd so the derived
//   "s5 compare / maskadd" line stays continuous across the detour.

struct RGE_View;

namespace clipmask {

// Config + patch install. Call once from dllmain after
// compose::initializeCompose (the gates read spritereplay state).
// Refuses (logs, stays vanilla) when the bytes at the patch points do not
// match the verified listing, or when EFPATCH_CLIPMASK_DISABLE=1.
void initializeClipmask(HMODULE module);

// Production gate: the MT path (phases on bandpool) — requires
// spritereplay::mt_ready() (P1 MT active) like the compose gate. The SERIAL
// reimplementation is always live once the detour is installed.
bool mt_active();
void set_mt(bool on);        // kill switch (EFPATCH_CLIPMASK_MT / chat /clipmask on|off)
bool mt_enabled();

// [CM-VERIFY] mask A/B (vanilla in place vs own run).
#ifdef EFPATCH_RENDER_VERIFY
bool verify_armed();
void arm_verify(bool on);
#endif

// [CM-AUTO] MT on/off rotation, one stamp per rendertiming window.
#ifdef EFPATCH_RENDER_TIMING
void set_auto(int windows_per_phase);   // 0 = off; N >= 2 arms the rotation
int auto_windows_per_phase();
const char* auto_window_tick();
#endif

// One-line status for chat /clipmask stats.
int write_stats(char* out, int cap);

} // namespace clipmask
