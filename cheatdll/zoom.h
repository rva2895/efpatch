#pragma once

void initializeGameplayZoom(HMODULE module);

// Maps a client-space point through the active zoom crop to unscaled world space.
// Returns false when zoom is inactive or the point lies outside the game view.
bool remapZoomPoint(LONG* x, LONG* y);

void zoom_in();
void zoom_out();
void zoom_default();
