#pragma once

// [P1] Band-parallel stage-8 sprite replay (docs/rendering-mt-analysis.md §5.1)
// — the largest pixel-pushing stage of the frame (every unit/building/
// projectile replay of the frozen Draw_Level_Head[6..40] chains).
//
// Mechanism (docs/rendering-mt-analysis.md §5.1, refined by the live P1
// session): each band worker walks the walk's draw sequence in painter order
// and SKIPS draws whose visible row span lies entirely outside its band; a
// draw straddling a band edge is pre-clipped by the CALLER to the band's rows
// (start row = the first in-band row, row count reduced, both header-table
// offsets advanced by the dropped rows * 4 — the exact adjustment the
// interpreter's PlanRows applies for the y<0 top-clamp). The blitter call
// then starts INSIDE the band with the untouched full-screen mask bounds
// (Min_Line = 0 live), so the ASM y:=0 top-clamp quirk can never fire and
// every pixel row has exactly one writer. Band clipping through
// Min_Line/Max_Line itself is DEAD (falsified live: the quirk repositions
// every draw starting above the band to row 0); caller-side pre-clipping is
// the corrected form of the same evidence — the P1-VERIFY in-band clip was
// bit-exact whenever the draw started inside the band.
//
// Note: the earlier "straddling draws are drawn by both adjacent bands with
// untouched bounds" scheme is intentionally NOT used — a concurrent
// duplicate paint is byte-identical only for stream-derived ops
// (draw/fill/xform); dst-reading XLATE runs double-translate depending on
// which band lands first (nondeterministic corruption). Pre-clipping also
// removes the straddle pixel-work duplication entirely.
//
// How the worker gets the walk: JOURNAL REPLAY, not a chain re-walk. The
// vanilla stage-8 loop keeps running on the render thread exactly as today
// (its per-node ASMSet_* state setting is the state of record), but the draw
// call sites route into this module while a capture is armed: each entry
// freezes the blitter state (SnapshotGlobals at the exact dispatch point —
// bit-exact by construction, no setter transcription risk), the draw args,
// the impl selection and the draw's visible row span. The band workers then
// replay the journal through the ctx blitter (reentrant; the ASM blitter is
// NOT — captures only arm in ctx mode). The per-band ctx fields come from
// the journal, never from the ASM globals.
//
// Fork-join uses the shared bandpool (worker_count + 1 bands, the caller
// participates), kicked from the view_function_terrain tail Unlock call site
// (0x0060F515 — the point where the stage-8 loop is complete and the frame
// is still inside the render lock). NOTHING defers to main-after-join: the
// GDI nodes — which ARE the selection rings/footprints (the
// RGE_Static_Object::*frame* capture functions add them as point-list /
// quad GDI nodes; Draw_GDI_Object renders them as TDrawArea::DrawLine
// primitives) — are band-replayed in-chain through the transcribed
// primitives below. Deferring them drew every ring on top of the world
// (live-confirmed regression); the spec sub-pass had the same defect.
//
// Verification: EFPATCH_P1_AB=1 (or /p1 ab) replays the journal sequentially
// into a scratch surface every frame and diffs it against the band-split
// production result (full-row memcmp, first mismatch coords + a per-frame
// checksum in gb-p1replay.log). EFPATCH_P1_AB=2 runs the sequential replay
// through the OTHER impl (ref vs opt) — the refab semantics at frame level
// under MT. BLIT_MODE_AB (the asm A/B) can NOT run under MT (the asm is not
// reentrant) and stays sequential-only.

struct RGE_View;
struct DClipInfo_Node;
struct TDrawArea;

namespace spritereplay {

// Config + log setup. Call once from setHooksCC, after initializeSlpBlit.
void initializeSpritereplay(HMODULE module);

// Gate: user switch (EFPATCH_P1_MT / /p1) AND slpblit mode == ctx (the ASM
// blitter is not reentrant) AND pool >= 2 workers (cores >= 4 per the zoom
// gating — the pool spawns at startup).
bool mt_ready();

// Stage-8 call-site hooks (rendertiming's wrappers call these BEFORE the
// vanilla dispatch; true = handled — the caller must NOT run the vanilla
// draw). While no capture is armed these are pass-throughs returning false,
// so a not-yet-capturing frame behaves vanilla down to the first sprite.
bool journal_sprite(const void* slp, int x, int y, int width, int height,
                    int data_offset, int outline_offset, int fog);
bool journal_special(DClipInfo_Node* node, const void* slp, int x, int y, int width, int height,
                     int data_offset, int outline_offset, int fog);
bool journal_gdi(RGE_View* view, DClipInfo_Node* node, TDrawArea* area);

// The vft tail Unlock site (rendertiming's RT_Stage8Unlock). Runs the band
// replay + the deferred main-list (spec/GDI, in walk order) + the A/B frame
// diff when armed, then clears the journal. No-op unless a capture is armed.
// Returns true when a capture was joined (for timing attribution).
bool stage8_end();

// Frame-start hygiene (rendertiming's RT_ViewDraw): drop a leaked capture
// (a frame whose Unlock site was never reached) so a journal can never
// straddle frames.
void frame_reset();

// User config (chat /p1). on/off = the MT gate; fast = the optimization
// package knob; stats = a one-line status. ab 0|1|2 = the frame A/B mode
// (EFPATCH_RENDER_VERIFY only); auto N = the 3-phase rotation (seq -> MT ->
// MTF, N windows each).
void set_enabled(bool on);
bool enabled();
#ifdef EFPATCH_RENDER_VERIFY
void set_ab_mode(int mode);   // 0 off / 1 same-impl / 2 cross-impl
int ab_mode();
#endif
#ifdef EFPATCH_RENDER_TIMING
void set_auto(int windows_per_phase);   // 0 = off; N >= 2 rotates seq/MT/MTF
                                        // every N rendertiming windows (~N s each)
int auto_windows_per_phase();
#endif
void set_fast(bool on);       // [P1-FAST] compact spec snapshots + per-band
                              // partitioned journal lists (default on)
bool fast();
int write_stats(char* out, int cap);

// [GDI-VERIFY] ground-truth check of the GDI transcription: call
// gdi_verify_begin before the vanilla engine draw of a GDI node; when it
// returns true, call gdi_verify_end afterwards — the frame is restored to
// vanilla and the transcription is diffed against the engine's pixels
// (gb-p1replay.log, capped at 300 nodes per arm).
// The begin/end pairs are defined in BOTH configurations (no-op bridges when
// EFPATCH_RENDER_VERIFY is off, like rendertiming_cm_add) so rendertiming's
// stage-8 wrappers keep their single code path; the arming API compiles out.
bool gdi_verify_begin(DClipInfo_Node* node);
void gdi_verify_end(DClipInfo_Node* node);

// [SPEC-VERIFY] ground-truth check of the ring-derived spec replay: call
// spec_verify_begin before the vanilla dispatch of a spec draw; when it
// returns true, call spec_verify_end afterwards — the frame is restored to
// vanilla and the ring-derived replay (ring header + node args + transcribed
// colour setters) is diffed against the engine's pixels (gb-p1replay.log,
// capped at 300 draws per arm).
bool spec_verify_begin(DClipInfo_Node* node, const void* slp, int x, int y, int width, int height,
                       int data_offset, int outline_offset, int fog);
void spec_verify_end(DClipInfo_Node* node, const void* slp, int x, int y, int width, int height,
                     int data_offset, int outline_offset, int fog);
#ifdef EFPATCH_RENDER_VERIFY
void arm_gdi_verify(bool on);
bool gdi_verify_armed();
void arm_spec_verify(bool on);
bool spec_verify_armed();
#endif

// [P1-AUTO] window rollover hook (rendertiming calls it once per report
// window): stamps the completed window and advances the seq -> MT -> MTF
// rotation. See set_auto.
#ifdef EFPATCH_RENDER_TIMING
const char* auto_window_tick();
#endif

} // namespace spritereplay
