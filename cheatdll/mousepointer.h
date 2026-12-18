#pragma once

// [CURSOR-OWNED] TMousePointer is a thread-safe rewrite: EVERY method of the
// class is hooked and replaced with owned code (mousepointer.cpp) — not a
// single byte of any original method executes. The engine object survives as
// the state container the rest of the game reads (active/custom_draw/
// GameMode/GameEnabled/facets/game_window); all behavior lives in the owned
// implementations.
//
// SCHEDULING (the engine's in-frame path + OUR polling):
// - draw: MAIN, engine slots — the handler tail (dMode=1, throttle = the MP
//   patch's 12 ms) and menu mouse moves (dMode=0, movement-gated). The cursor
//   is baked INTO THE FRAME before the nudge, so the present blit carries it
//   atomically (one primary write per frame — no cursorless intermediate for
//   the DWM).
// - OUR POLLING: the present worker's 12 ms movement-deadline tick runs the
//   owned Poll cycle (restore/save/draw on the primary, game-mode,
//   movement-gated). This SUPERSEDES the engine's Poll cursor-redraw branch:
//   the Poll hook on main replicates ONLY the comm-poll (network receive,
//   50 ms throttle). The tick try-locks the ddraw sync (skips when main holds
//   a DC) and takes the cursor lock, so its writes land between main's.
// - Main-side lifecycle writers (setup/Restore/Shutdown/destructor/
//   LoadCursors/off/on/setters) hold g_cursorCs.
//
// PATCHED CONSTANTS carried into the owned bodies (palette.cpp setPaletteHooks):
// the cursor transparent index is 252 on EF — the LoadCursors Clear/FillRect
// fills (0x49F08F/0x49F0C0) AND the draw/Poll SetTrans color key asserts
// (0x49F824/0x49FE02) all use it; the draw throttle is the MP patch's 12 ms
// (draw+56, 34->12).
//
// DEVIATIONS (deliberate): (1) cursors[] are rasterized in BOTH mouse modes
// (the owned draw/poll use mode-0 mechanics exclusively — mode-1's
// Lock+shape_draw stays main-only since its dispatch snapshots the live ASM
// globals, which two concurrent callers could tear; the shape_draw call is
// owned-blitter-backed and the pixels are identical); (2) Poll's redraw
// branch is superseded by our polling rather than run in the hook.

void mousepointer_install_hooks();      // hooks+replaces every TMousePointer method (owned bodies; no trampoline calls)
DWORD mousepointer_wait_timeout();      // the present loop's wait timeout (our 12 ms poll deadline; INFINITE = presents only)
void mousepointer_poll_tick();          // OUR polling: the owned Poll cycle on the worker (movement-gated, 12 ms)
