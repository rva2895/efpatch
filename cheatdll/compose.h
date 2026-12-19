#pragma once

// [P3-RETRY] Stage-6 compose — the own span-walk replacement for
// TDrawArea::PtrSpanCopy (0x004738F0), docs/rendering-mt-analysis.md §5.3.
// The vanilla compose copies save_area1 -> render_area through the master
// mask (per-row span-walk memcpy — "refresh terrain only where content
// changed"); measured 0.19-0.28 ms/frame at 1x and 1.45 ms in 0.5x MT
// windows (4x supersampled area). The 2026-12-13 P3 rejection was about
// calling the ORIGINAL concurrently (internal TDrawArea::Lock never
// releases + Bits/Pitch/SetAccessOffsets rebasing mid-frame); the retry
// never calls the original per band:
//
// 1. RT_PtrSpanCopy (rendertiming) runs on the render thread inside the
//    already-held render lock (draw_view mode 0xA locks render_area across
//    view_function_terrain — verified 0x0060C001..0x0060C054). It captures
//    the geometry ONCE from the call arguments + TDrawArea state: both
//    CurDisplayOffsets row tables (+0xC0; the compose uses these, NOT
//    Bits/Pitch), src_rect (which is &save_area1->ClipRect at the engine
//    call site 0x0060F240) and the mask chains (Master_Clip_Mask ->
//    Line_Head_Ptrs, the same VSpan chains stage 8 clips against).
// 2. bandpool bands over DISJOINT row ranges; each band transcribes the
//    vanilla span walk instruction-exactly: per row,
//    src base = src->CurDisplayOffsets[src_row] + src_rect->left,
//    dst base = dest->CurDisplayOffsets[dst_row] + dest_x,
//    span chain indexed by the SOURCE row, per span
//    memcpy(dst + StartPx, src + StartPx, EndPx - StartPx + 1) — the end
//    pixel is INCLUSIVE (v12 = bottom - top + 1; same for the row count).
//    No engine calls from the BANDS, no shared mutable state beyond the
//    captured struct; the one engine call (vanilla's dest Lock) runs ONCE
//    on the main thread before the fork — see "THE VANILLA DEST LOCK IS
//    KEPT" below.
// 3. The vanilla path stays for MT-off frames; EFPATCH_COMPOSE_MT=0 (chat
//    /compose off) is the kill switch.
//
// THE VANILLA DEST LOCK IS KEPT (the zoom crash fix): vanilla guards the
// walk with TDrawArea::Lock(dest) when the source area's DrawSystem runs
// DrawType 2 (0x0047397C..0x004739A1). For render_area at 1x that is a
// no-op (draw_view mode 0xA locks render_area across view_function_terrain,
// 0x0060C001..0x0060C054 — Bits already set). For the gameplay-zoom ALT
// surface it is ESSENTIAL: Unlock clears Bits after every present
// (0x00472B47), so the alt sits unlocked during the render frame, and the
// Lock performs the real DDraw lock + SetAccessOffsets (when the surface
// moved, 0x00472B00) which REBUILDS CurDisplayOffsets. Skipping it made the
// bands copy through the stale row table of a re-created surface — writes
// landing on freed heap smashed the mask node pool ("valid pointer, garbage
// contents" chain nodes in other bands). The lock runs ONCE on the main
// thread before capture/fork — no per-band engine calls (the P3 hazard was
// concurrent per-band locks); a failed lock refuses the MT path (caller
// falls back to vanilla), exactly vanilla's early-out.
//
// MASK-REGION BOUND (engine-contract hardening): the engine only maintains
// chain heads for lines inside the mask's active region. TSpan_List_Manager
// in idb_types.h is CORRECT (verified field-by-field against AddSpan
// 0x00547880, SetSpanRegions 0x00547770, ResetAll 0x005477E0 and the ctor
// 0x00547550 — Line_Head_Ptrs +0x3C, Num_Lines +0x50 = the heads-array
// count that SetSpanRegions clamps Max_Line into, Min_Line +0x60 /
// Max_Line +0x64 = the range AddSpan refuses to build outside): heads[row]
// is engine-defined exactly for row in [Min_Line..Max_Line]. The vanilla
// compose bounds rows by the SOURCE ClipRect only — that always held in
// the vanilla game (areas and managers re-created together), but the zoom
// mod's relocated extents re-create areas and managers at different
// moments, so a transition frame can hand the compose ClipRect rows beyond
// the mask array. The own walk therefore intersects the row range with
// [Min_Line..Max_Line] (captured from the master mask on the render
// thread; RT_MergeAlign stashes it — its this IS view+0x194, the only
// Merge_n_Align call site). Rows outside the region have NULL chains
// within the array (ResetAll), so vanilla copies nothing there — skipping
// them is byte-identical; the clamp can never drop a live chain. Region
// clamps are counted + logged (gb-compose.log) to measure the disagreement.
//
// [COMPOSE-VERIFY] — the ground-truth gate (the only one that compares
// against the engine), GDIV pattern: verify_begin snapshots the touched
// render_area rows, the caller runs the VANILLA PtrSpanCopy, verify_end
// saves the result, unwinds to the snapshot, runs the OWN banded copy and
// full-row diffs (catches transcription errors AND band-math errors, and
// any write outside the masked ranges). Arms: EFPATCH_COMPOSE_VERIFY=1 or
// chat /compose verify; logs to gb-compose.log, capped frames per arm.

struct TDrawArea;
struct TSpan_List_Manager;
struct tagRECT;

namespace compose {

// Config + log setup. Call once from setHooksCC, after
// spritereplay::initializeSpritereplay (the gate reads its state).
void initializeCompose(HMODULE module);

// Production gate: P1 MT active (spritereplay::mt_ready — the /p1 switch +
// ctx blitter + pool >= 2 workers) AND the kill switch not set.
bool mt_active();
void set_mt(bool on);   // kill switch (EFPATCH_COMPOSE_MT / chat /compose on|off)
bool mt_enabled();

// The own compose. Captures on the calling thread, forks bandpool bands over
// disjoint row ranges, joins. Requires the render lock held (the compose
// call site satisfies this; nothing inside calls the engine).
// mask_mgr = the master mask manager (rendertiming stashes it from
// RT_MergeAlign — the only Merge_n_Align call site, this = view+0x194).
// Returns false when the mask bounds cannot be established safely (the
// caller must run the vanilla compose instead).
bool run(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
         tagRECT* src_rect, unsigned __int8** span_ptrs,
         const TSpan_List_Manager* mask_mgr);

// [COMPOSE-VERIFY] — begin returns true when the caller must run the
// VANILLA PtrSpanCopy and then call verify_end with the same arguments.
bool verify_armed();
void arm_verify(bool on);
bool verify_begin(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                  tagRECT* src_rect, unsigned __int8** span_ptrs,
                  const TSpan_List_Manager* mask_mgr);
void verify_end(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                tagRECT* src_rect, unsigned __int8** span_ptrs,
                const TSpan_List_Manager* mask_mgr);

// [COMPOSE-VERIFY] — begin returns true when the caller must run the
// VANILLA PtrSpanCopy and then call verify_end with the same arguments.
bool verify_armed();
void arm_verify(bool on);
bool verify_begin(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                  tagRECT* src_rect, unsigned __int8** span_ptrs);
void verify_end(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
                tagRECT* src_rect, unsigned __int8** span_ptrs);

// One-line status for chat /compose stats.
int write_stats(char* out, int cap);

// [COMPOSE-AUTO] the compose on/off A/B with P1 MT FIXED: flips only the
// compose gate every N rendertiming windows (~N s each) and stamps each
// completed window via auto_window_tick — rendertiming logs
// "[RT]   compose phase: on|off", and p1_phase_report.ps1 -Group compose
// aggregates the two populations (frame-avg delta = the compose saving;
// stage-8 costs identical across both since P1 stays MT the whole run).
// Overrides the manual kill switch while armed; /p1 auto must stay OFF
// (it rotates P1 phases and would confound stage8 across compose windows).
#ifdef EFPATCH_RENDER_TIMING
void set_auto(int windows_per_phase);   // 0 = off; N >= 2 arms the rotation
int auto_windows_per_phase();
const char* auto_window_tick();         // stamp of the COMPLETED window, then flips
#endif

} // namespace compose
