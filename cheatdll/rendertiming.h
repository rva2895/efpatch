#pragma once

// Stage-level timing instrumentation for the world renderer (see
// docs/rendering-mt-analysis.md). Installs prologue-replay trampolines on the
// render pipeline functions and call-site wrappers inside
// RGE_View::view_function_terrain, accumulating per-stage QPC cycles and call
// counts and reporting a per-stage breakdown through gb-render-timing.log
// (next to the DLL) every report window while a game or editor view draws.
void initializeRenderTiming(HMODULE module);
