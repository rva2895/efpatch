#pragma once

// [CURSOR-OVERLAY] the owned thread-safe cursor implementation, replacing
// the engine's TMousePointer surface paths entirely.
//
// The engine drew the cursor on two surfaces with two mechanisms: draw()
// wrote it INTO THE BACKBUFFER at the handler tail (in-frame), and Poll()
// redrew it ON THE PRIMARY between frames (throttled 34 ms, movement-gated -
// the engine's own "keep the interface responsive at low FPS" mechanism).
// Both raced the async present's blit on the worker, and the old design
// fenced them: the main thread stalled ~2-3 ms (the blit's true duration,
// measured after the unit fix) behind every cursor write.
//
// This module moves ALL cursor surface work onto the present worker:
// - main's draw/erase hooks return immediately (the engine's surface paths
//   are dead; the TMousePointer bookkeeping goes dormant - its own guards
//   (drawn=0) make the engine's erase a no-op anyway);
// - the worker renders the cursor as an overlay ON THE PRIMARY after each
//   present blit and on a 34 ms movement cadence, using the exact ddraw
//   sequence of the engine's Poll mode-0 path (save background -> BltFast
//   sprite with the color key -> restore on movement) - pure ddraw, safe on
//   the worker (the mode-1 shape_draw path uses the render-thread-owned
//   span lists and the engine blitter, and cannot move);
// - the TMousePointer::Poll comm-poll branch (network receive, throttled
//   50 ms) is replicated in the Poll hook on main - game-critical, runs
//   every time;
// - the sprite surfaces (cursors[]/Cursor_Shape) are created by setup and
//   destroyed by the destructor on main: the suspend handshake in those
//   hooks keeps the worker's overlay out of the create/destroy windows
//   (a ddraw call on a freed surface would be a use-after-free crash);
// - the TMousePointer state setters (set_facet/set_game_facet/set_game_mode/
//   set_game_enable) run via their trampolines untouched - the overlay reads
//   the selected sprite per pass (single ints, benign races: worst case a
//   1-frame-old sprite).
//
// Main-thread cursor surface work: zero. Fence joins in the cursor path:
// zero. The only main-side wait left is the WM_PAINT entry fence.

void mousepointer_install_hooks();           // the TMousePointer hooks (draw/erase/Poll/dtor/setup/Restore)
DWORD mousepointer_wait_timeout();           // the present loop's wait timeout (ms; INFINITE = presents only)
void mousepointer_tick(bool blitRan);        // the worker's cursor pass (forced = after a present blit)
