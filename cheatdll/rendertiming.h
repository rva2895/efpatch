#pragma once

#include <cstdint>

// [MEASUREMENT] stage-level timing instrumentation for the world renderer
// (see docs/rendering-mt-analysis.md). Installs prologue-replay trampolines
// on the render pipeline functions and call-site wrappers inside
// RGE_View::view_function_terrain, accumulating per-stage QPC cycles and
// call counts and reporting a per-stage breakdown through gb-render-timing.log
// (next to the DLL) every report window while a game or editor view draws.
//
// GATED BY EFPATCH_RENDER_TIMING (stdafx.h): production builds compile the
// measurement layer out - the async present feature (presentasync.cpp) and
// the MT enhancements (P1/compose/clipmask/bandpool) stay. The MT-routing
// hooks this module also hosts (frame_reset, compose span-walk routing,
// Merge_n_Align mask bounds, stage-8 journaling) stay unconditional.

void initializeRenderTiming(HMODULE module);

// Accumulates into the rendertiming buckets (no-op when the measurement
// layer is compiled out). The bridges other modules report through:
// clipmask's cm phase1/apply/gdi rows and presentasync's wm paint/present/
// present-fence/mouse-poll rows.
void rendertiming_cm_add(int bucket, std::uint64_t cycles, unsigned calls);

namespace rendertiming {
// bucket ids for the presentasync/clipmask bridges (validated against the
// rendertiming enum; extern consts so the definitions get external linkage)
extern const int kCmMaskAdd;            // B_Stage5MaskAdd (build share)
extern const int kCmPhase1;             // B_CmPhase1
extern const int kCmApply;              // B_CmApply
extern const int kCmGdi;                // B_CmGdi
extern const int kBucketWmPaint;        // B_WmPaint
extern const int kBucketPresent;        // B_Present
extern const int kBucketPresentFence;   // B_PresentFence
extern const int kBucketMousePoll;      // B_MousePoll
}
