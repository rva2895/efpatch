#pragma once

#ifndef WINDOWS_IGNORE_PACKING_MISMATCH
#define WINDOWS_IGNORE_PACKING_MISMATCH
#endif

#include <Windows.h>

void initializeGameplayZoom(HMODULE module);

// Maps a client-space point through the active zoom crop to unscaled world space.
// Returns false when zoom is inactive or the point lies outside the game view.
bool remapZoomPoint(LONG* x, LONG* y);
