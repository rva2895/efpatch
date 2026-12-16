#pragma once

// Stage-level timing instrumentation for the world renderer (see
// docs/rendering-mt-analysis.md). Installs prologue-replay trampolines on the
// render pipeline functions and call-site wrappers inside
// RGE_View::view_function_terrain, accumulating per-stage QPC cycles and call
// counts and reporting a per-stage breakdown through gb-render-timing.log
// (next to the DLL) every report window while a game or editor view draws.
void initializeRenderTiming(HMODULE module);

// [PRESENT-ASYNC] runtime toggle for the async present: the game-screen
// full-surface present (TDrawSystem::Paint from the WM_PAINT handler) is
// kicked onto a dedicated thread instead of running inline, overlapping the
// blit with the following update/pump; the next WM_PAINT handler entry joins
// (fence) before any surface write. Mouse-cursor surface blits are deferred
// while a blit is queued (staleness <= one present). Default off.
void rendertiming_set_present_async(bool on);
bool rendertiming_present_async();
// one-line status: async state, queue depth, last blit wall, deferral counts
int rendertiming_write_present_stats(char* out, int cap);
// [PRESENT-AUTO] arm/disarm the async on/off A/B rotation (N >= 2 windows
// per phase; 0 disarms). Stamp: "[RT]   present phase: on|off" per window.
void rendertiming_set_present_auto(int windows_per_phase);
int rendertiming_present_auto_windows();
