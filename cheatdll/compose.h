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
//    No engine calls, no locks, no shared state beyond the captured struct.
// 3. The vanilla path stays for MT-off frames; EFPATCH_COMPOSE_MT=0 (chat
//    /compose off) is the kill switch.
//
// [COMPOSE-VERIFY] — the ground-truth gate (the only one that compares
// against the engine), GDIV pattern: verify_begin snapshots the touched
// render_area rows, the caller runs the VANILLA PtrSpanCopy, verify_end
// saves the result, unwinds to the snapshot, runs the OWN banded copy and
// full-row diffs (catches transcription errors AND band-math errors, and
// any write outside the masked ranges). Arms: EFPATCH_COMPOSE_VERIFY=1 or
// chat /compose verify; logs to gb-compose.log, capped frames per arm.

struct TDrawArea;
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
void run(TDrawArea* src, TDrawArea* dest, int dest_x, int dest_y,
         tagRECT* src_rect, unsigned __int8** span_ptrs);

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

} // namespace compose
