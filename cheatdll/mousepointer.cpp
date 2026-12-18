// mousepointer.cpp — TMousePointer IS OWNED. Every method of the class is
// hooked and REPLACED with this module's implementation; not a single byte
// of any original TMousePointer method executes under any circumstance.
// There are no trampoline calls: the hook IS the method. The engine object
// survives as the state container (the fields the rest of the game reads:
// active/custom_draw/GameMode/GameEnabled/facets), and all behavior is the
// reimplementation below.
//
// THE ENGINE'S OWN CURSOR PATH, RECREATED IN OWNED CODE:
//
//   draw(dMode)    — MAIN, engine slots: the handler tail (dMode=1, every
//                    frame: update_mouse_position -> save the render-surface
//                    region -> SetTrans + BltFast the cursor INTO THE FRAME —
//                    the present blit then carries the cursor atomically) and
//                    menu mouse moves (dMode=0, movement-gated; the menu path
//                    ends in InvalidateRect, the engine's redraw loop).
//                    Throttle: the MP mouse-lag patch (draw+56, 34 -> 12).
//   OUR polling    — the WORKER's 12 ms movement-deadline tick runs Poll's
//                    primary cycle (restore the last save into restoreSurface
//                    AND into the primary when the last save targeted the
//                    render surface — the present-baked cursor must come off
//                    the primary before the fresh save — then save the
//                    PRIMARY region and draw the cursor ON THE PRIMARY).
//                    This SUPERSEDES the engine's Poll cursor-redraw branch:
//                    the Poll hook on main replicates ONLY the comm-poll
//                    (network receive, 50 ms throttle — game-critical,
//                    engine placement).
//   bookkeeping    — save_area/restore_rect/save_rect/restoreSurface/
//                    save_area_valid/drawn/last_facet are SHARED by both
//                    sequences, exactly as the engine shared them.
//   lifecycle      — ctor/setup/LoadCursors/create_surfaces/delete_surfaces/
//                    Shutdown/Restore/destructor: full reimplementations
//                    (art load, surface create/destroy, state transitions).
//   setters        — set_facet/set_game_facet/set_game_mode/set_game_enable/
//                    set_game_window/on/off/center: full reimplementations.
//   queries        — get_game_enable/in_game_mode/GetDDBltError/
//                    update_mouse_position: full reimplementations.
//
// THREADING: the draw pass is main-only (the engine's ordering with the
// render is what keeps save/restore correct — the presenter-claim placement
// raced the world render through the fence gap and corrupted save_area while
// scrolling); our poll tick is worker-only, gated off when async present is
// off, serialized against main's writes by g_cursorCs (lifecycle writers hold
// it too). The present worker is present-only.
//
// SERVICES (other engine classes — NOT TMousePointer code, used from the
// owned bodies exactly as the engine used them): TShape (SLP loading),
// slpblit via TShape::shape_draw (the rasterization runs the OWNED context
// blitter — initializeSlpBlit wires shape_draw's internal interpreter entry
// into CtxDraw_Sprite, CTX is the compiled default; it stays MAIN-ONLY
// because the dispatch snapshots the live ASM globals and two concurrent
// shape_draw callers could tear that snapshot), TDrawArea (surface holder),
// TDrawSystem::Paint (the present — itself hooked: nudge/inline), ddraw, and
// TCommunications_Handler::pollReceieve.
//
// DEVIATIONS (deliberate, listed):
//   1. cursors[] are rasterized in BOTH mouse modes. The engine skipped the
//      sprite rasterization in Mouse_Mode 1 and drew from Cursor_Shape with
//      Lock+shape_draw at draw time; the owned worker paths use the mode-0
//      mechanics (SetTrans + BltFast of cursors[facet]) exclusively, so the
//      sprites carry the art in both modes. The shape_draw call is
//      OWNED-BLITTER-BACKED (the dispatch wires its internal entry into the
//      context blitter) — pixels identical either way.
//   2. Poll's cursor-redraw branch is superseded by OUR polling (the worker's
//      12 ms tick) rather than run in the hook — see OUR POLLING above.

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mmsystem.h>

#include "mousepointer.h"
#include "presentasync.h"
#include "hooktramp.h"

namespace {

// --- the TMousePointer* global the engine kept in .data:006ACCF0 ---
TMousePointer** const g_mouseSystem = reinterpret_cast<TMousePointer**>(0x006ACCF0);

// --- the cursor's transparent palette index (the setPaletteHooks EF fix:
// the patched draw/Poll re-asserted this key before every BltFast) ---
inline unsigned char cursor_trans_color() {
    return cd.gameVersion == VER_EF ? 252 : 0;
}

// --- state ---
TMousePointer* g_mp = nullptr;     // captured at the first hook hit
volatile LONG g_dead = 0;          // set under the lock before the destructor frees
CRITICAL_SECTION g_cursorCs;       // main-side writers vs worker cursor jobs

// --- the throttles: DRAW's gate keeps the MP mouse-lag patch's value
// (miscbugfix draw+56, 34 -> 12); POLL's own compare is the ENGINE's
// untouched 0x22 = 34 (the patch never touched Poll) ---
constexpr unsigned kDrawThrottleMs = 12;
constexpr unsigned kPollThrottleMs = 34;
constexpr unsigned kPollTickMs = 12;

// --- QPC (the worker's deadline needs a ms-per-count; initialized by
// mousepointer_install_hooks before the worker loop starts) ---
double g_msPerCount = 0.0;
std::uint64_t qpcNow() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<std::uint64_t>(c.QuadPart);
}
std::uint64_t msToCounts(double ms) {
    return static_cast<std::uint64_t>(ms / g_msPerCount);
}

// --- the worker's next poll deadline ---
std::uint64_t g_nextTick = 0;
void arm_next_tick(std::uint64_t now) {
    g_nextTick = now + msToCounts(kPollTickMs);
}

void cursor_lock_begin() {
    EnterCriticalSection(&g_cursorCs);
}
void cursor_lock_end() {
    LeaveCriticalSection(&g_cursorCs);
}

// =====================================================================
// OWNED IMPLEMENTATIONS — every TMousePointer method, ported from the
// decompiles (addresses noted per function). Engine services only.
// =====================================================================

// --- TMousePointer::TMousePointer (0x0049E900) ---
TMousePointer* owned_ctor(TMousePointer* mp, int MouseModeIn) {
    RECT* sr = &mp->save_rect;
    sr->left = 0; sr->top = 0; sr->right = 0; sr->bottom = 0;
    RECT* mr = &mp->mouse_rect;
    *mr = *sr;
    RECT* cr = &mp->cursor_rect;
    *cr = *sr;
    RECT* nsr = &mp->new_save_rect;
    *nsr = *sr;
    RECT* rr = &mp->restore_rect;
    *rr = *sr;
    mp->custom_draw = 0;
    mp->render_area = 0;
    mp->save_area = 0;
    mp->primary_area = 0;
    mp->Cursor_Shape = 0;
    mp->Max_CX = 0;
    mp->Max_CY = 0;
    mp->cWidth = 0;
    mp->cHeight = 0;
    mp->gWidth = 0;
    mp->gHeight = 0;
    mp->mouse_x = 0;
    mp->mouse_y = 0;
    mp->facet = 0;
    mp->game_facet = 0;
    mp->next_facet = 0;
    mp->last_facet = 0;
    mp->d_top = 0;
    mp->d_left = 0;
    mp->d_bottom = 0;
    mp->d_right = 0;
    mp->g_top = 0;
    mp->g_left = 0;
    mp->g_bottom = 0;
    mp->g_right = 0;
    mp->active = 0;
    mp->drawn = 0;
    mp->Shutdown = 0;
    mp->Setup = 0;
    mp->save_x = -32767;
    mp->save_y = -32767;
    mp->Mouse_Mode = MouseModeIn;
    mp->restoreSurface = 0;
    mp->renderSurface = 0;
    mp->GameMode = 0;
    mp->GameEnabled = 0;
    mp->MouseOnScreen = 0;
    mp->Num_Cursors = 0;
    mp->Max_Cursors = 0;
    mp->cursor_file_id = -1;
    mp->cursor_file[0] = 0;
    memset(mp->cursors, 0, sizeof(mp->cursors));
    mp->save_area_valid = 0;
    mp->LastDrawTime = timeGetTime() - 36;
    mp->LastddError = 0;
    mp->do_comm_poll_receive = 1;
    mp->last_poll_receive_time = 0;

    return mp;
}

// --- TMousePointer::delete_surfaces (0x0049F130) ---
void owned_delete_surfaces(TMousePointer* mp) {
    if (!mp->custom_draw) return;
    if (mp->save_area) {
        TDrawArea__destructor(mp->save_area);
        operator_delete_internal(mp->save_area);
        mp->save_area = 0;
    }
    for (int i = 0; i < mp->Max_Cursors; ++i) {
        if (mp->cursors[i]) {
            TDrawArea__destructor(mp->cursors[i]);
            operator_delete_internal(mp->cursors[i]);
            mp->cursors[i] = 0;
        }
    }
    mp->Num_Cursors = 0;
    mp->save_area_valid = 0;
    mp->drawn = 0;
}

// --- TMousePointer::create_surfaces (0x0049F1B0) ---
int owned_create_surfaces(TMousePointer* mp) {
    int index = 0;
    if (!mp->custom_draw) return 1;
    if (!mp->save_area && mp->Max_CX > 0 && mp->Max_CY > 0) {
        auto* mem = static_cast<TDrawArea*>(operator_new_internal(sizeof(TDrawArea)));
        TDrawArea* area = mem ? TDrawArea__TDrawArea(mem, "Mouse save area", 0) : 0;
        mp->save_area = area;
        if (!area) return 0;
        if (!TDrawArea__Init(area, mp->render_area->DrawSystem, mp->Max_CX, mp->Max_CY, 0, 0))
            return 0;
    }
    if (!mp->Mouse_Mode && mp->Max_Cursors > 0) {
        for (TDrawArea** slot = mp->cursors;; ++slot) {
            if (!*slot) {
                char name[32];
                std::snprintf(name, sizeof(name), "Mouse Cursor #%d", index);
                auto* mem = static_cast<TDrawArea*>(operator_new_internal(sizeof(TDrawArea)));
                TDrawArea* area = mem ? TDrawArea__TDrawArea(mem, name, 0) : 0;
                *slot = area;
                if (!area || !TDrawArea__Init(area, mp->render_area->DrawSystem,
                                              mp->Max_CX, mp->Max_CY, 0, 0))
                    return 0;
            }
            if (++index >= mp->Max_Cursors) return 1;
        }
    }
    return 1;
}

// --- TMousePointer::LoadCursors (0x0049EE50). Deviation 1: cursors[] are
// rasterized in both mouse modes (the owned draw/poll use mode-0 mechanics
// only). The per-frame fit gate (every shape <= 64x64) is kept verbatim. ---
int owned_load_cursors(TMousePointer* mp, char* cursor_file_name, int resId, int Reload) {
    int result = 1;
    bool raster_ok = true;
    if (Reload || !mp->Cursor_Shape || resId == -1 || resId != mp->cursor_file_id) {
        if (mp->Cursor_Shape) {
            TShape__destructor(mp->Cursor_Shape);
            operator_delete_internal(mp->Cursor_Shape);
            mp->Cursor_Shape = 0;
        }
        if (!Reload) {
            mp->cursor_file_id = resId;
            std::snprintf(mp->cursor_file, sizeof(mp->cursor_file), "%s.slp", cursor_file_name);
        }
        auto* mem = static_cast<TShape*>(operator_new_internal(sizeof(TShape)));
        TShape* shape = mem
            ? static_cast<TShape*>(TShape__TShape(mem, mp->cursor_file, mp->cursor_file_id))
            : 0;
        mp->Cursor_Shape = shape;
        if (shape && shape->Is_Loaded) {
            mp->Num_Cursors = shape->Num_Shapes;
            int max_cx = 0, max_cy = 0;
            for (int i = 0; i < mp->Num_Cursors; ++i) {
                const Shape_Info& si = shape->shape_info[i];
                if (si.Width > max_cx) max_cx = si.Width;
                if (si.Height > max_cy) max_cy = si.Height;
            }
            if (max_cx && max_cy) {
                mp->Max_CX = 64;
                mp->Max_CY = 64;
                if (mp->save_area || owned_create_surfaces(mp)) {
                    if (mp->facet >= 0 && mp->facet < mp->Num_Cursors) {
                        const Shape_Info& si = shape->shape_info[mp->facet];
                        mp->cWidth = si.Width;
                        mp->cHeight = si.Height;
                        mp->d_top = si.Hotspot_Y;
                        mp->d_left = si.Hotspot_X;
                        mp->d_right = mp->cWidth - si.Hotspot_X;
                        mp->d_bottom = mp->cHeight - si.Hotspot_Y;
                    }
                    if (mp->game_facet >= 0 && mp->game_facet < mp->Num_Cursors) {
                        const Shape_Info& si = shape->shape_info[mp->game_facet];
                        mp->gWidth = si.Width;
                        mp->gHeight = si.Height;
                        mp->g_top = si.Hotspot_Y;
                        mp->g_left = si.Hotspot_X;
                        mp->g_right = mp->gWidth - si.Hotspot_X;
                        mp->g_bottom = mp->gHeight - si.Hotspot_Y;
                    }
                    // the engine returned here in Mouse_Mode 1 — deviation 1
                    if (mp->Num_Cursors <= mp->Max_Cursors) {
                        bool all_fit = true;
                        for (int i = 0; i < mp->Num_Cursors; ++i) {
                            if (shape->shape_info[i].Width > mp->Max_CX
                                || shape->shape_info[i].Height > mp->Max_CY) {
                                all_fit = false;
                                break;
                            }
                        }
                        if (all_fit) {
                            // the palette patch writes 252 over BOTH fill
                            // colors (0x0049F08F Clear, 0x0049F0C0 FillRect):
                            // the sprite background must MATCH the color key
                            // the patched draw/Poll assert, or nothing is
                            // transparent and the full rect blits opaque
                            const unsigned char fill = cursor_trans_color();
                            for (int i = 0; i < mp->Max_Cursors; ++i) {
                                TDrawArea* area = mp->cursors[i];
                                TDrawArea__Clear(area, nullptr, fill);
                                TDrawArea__SetTrans(area, 1, 0);   // site unpatched - engine verbatim
                                if (i < mp->Num_Cursors) {
                                    if (TDrawArea__Lock(area, "MousePtrLoadCur", 1)) {
                                        TDrawArea__FillRect(area, 0, 0, mp->Max_CX, mp->Max_CY, fill);
                                        TShape__shape_draw(shape, area,
                                                           shape->shape_info[i].Hotspot_X,
                                                           shape->shape_info[i].Hotspot_Y, i, 0);
                                        TDrawArea__Unlock(area, "MousePtrLoadCur");
                                    } else {
                                        raster_ok = false;
                                    }
                                }
                            }
                            return raster_ok ? 1 : 0;
                        }
                    }
                }
            }
        }
        result = 0;
    }
    return result;
}

// --- TMousePointer::setup (0x0049EBE0) ---
int owned_setup(TMousePointer* mp, int custom_draw_in, TDrawArea* render_area_in,
                char* cursor_file_name, int cursor_resId, int maxCursors_in) {
    *g_mouseSystem = mp;
    mp->custom_draw = custom_draw_in;
    mp->render_area = render_area_in;
    if (!custom_draw_in) return 1;
    if (render_area_in->DrawSystem->DrawType == 1) return 0;
    mp->renderSurface = render_area_in->DrawSurface;
    mp->PrimarySurface = render_area_in->DrawSystem->PrimarySurface;
    mp->primary_area = render_area_in->DrawSystem->PrimaryArea;
    SetCursor(0);
    // the engine created Cursor_Shape here AND inside LoadCursors (the
    // cursor_file_id == -1 gate forces the rebuild) — the double load is
    // kept verbatim
    char dest[260];
    std::snprintf(dest, sizeof(dest), "%s.slp", cursor_file_name);
    TShape* shape = (TShape*)operator_new_internal(sizeof(TShape));
    mp->Cursor_Shape = shape
        ? (TShape*)(TShape__TShape(shape, dest, cursor_resId))
        : 0;
    if (!mp->Cursor_Shape) return 0;
    if (!mp->Cursor_Shape->Is_Loaded) return 0;
    mp->Max_Cursors = maxCursors_in;
    if (maxCursors_in < 1) return 0;
    if (maxCursors_in > 19) return 0;
    mp->Num_Cursors = mp->Cursor_Shape->Num_Shapes;
    if (mp->Num_Cursors > maxCursors_in
        || !owned_load_cursors(mp, cursor_file_name, cursor_resId, 0))
        return 0;
    if (mp->Num_Cursors > 0) {
        const Shape_Info& si = mp->Cursor_Shape->shape_info[0];
        mp->facet = 0;
        mp->cWidth = si.Width;
        mp->cHeight = si.Height;
        mp->d_top = si.Hotspot_Y;
        mp->d_left = si.Hotspot_X;
        mp->d_right = mp->cWidth - si.Hotspot_X;
        mp->d_bottom = mp->cHeight - si.Hotspot_Y;
        if (mp->Num_Cursors > 0) {
            const Shape_Info& gi = mp->Cursor_Shape->shape_info[0];
            mp->game_facet = 0;
            mp->gWidth = gi.Width;
            mp->gHeight = gi.Height;
            mp->g_top = gi.Hotspot_Y;
            mp->g_left = gi.Hotspot_X;
            mp->g_right = mp->gWidth - gi.Hotspot_X;
            mp->g_bottom = mp->gHeight - gi.Hotspot_Y;
        }
    }
    mp->Setup = 1;
    return 1;
}

// --- TMousePointer::Shutdown_Mouse (0x0049EB00) ---
int owned_shutdown(TMousePointer* mp) {
    if (mp->Shutdown) return 0;
    if (!mp->custom_draw) return 0;
    if (!mp->Setup) return 0;
    mp->save_area_valid = 0;
    mp->drawn = 0;
    mp->render_area = 0;
    mp->restoreSurface = 0;
    mp->renderSurface = 0;
    mp->PrimarySurface = 0;
    mp->primary_area = 0;
    mp->Shutdown = 1;
    mp->active = 0;
    return 1;
}

// --- TMousePointer::Restore_Mouse (0x0049EB60) ---
int owned_restore(TMousePointer* mp, TDrawArea* render_area_in) {
    if (!mp->Shutdown) return 0;
    if (!mp->custom_draw) return 1;
    if (!mp->Setup) return 0;
    mp->render_area = render_area_in;
    mp->renderSurface = render_area_in->DrawSurface;
    mp->PrimarySurface = render_area_in->DrawSystem->PrimarySurface;
    mp->primary_area = render_area_in->DrawSystem->PrimaryArea;
    if (owned_load_cursors(mp, 0, -1, 1)) {
        mp->Shutdown = 0;
        return 1;
    }
    return 0;
}

// --- TMousePointer::destructor (0x0049EAC0) ---
void owned_destructor(TMousePointer* mp) {
    if (mp->Cursor_Shape) {
        TShape__destructor(mp->Cursor_Shape);
        operator_delete_internal(mp->Cursor_Shape);
        mp->Cursor_Shape = 0;
    }
    owned_delete_surfaces(mp);
    *g_mouseSystem = 0;
}

// --- TMousePointer::set_facet (0x0049F9F0) ---
void owned_set_facet(TMousePointer* mp, int facet_in) {
    if (facet_in >= 0 && facet_in < mp->Num_Cursors) {
        const Shape_Info& si = mp->Cursor_Shape->shape_info[facet_in];
        mp->facet = facet_in;
        mp->cWidth = si.Width;
        mp->cHeight = si.Height;
        mp->d_top = si.Hotspot_Y;
        mp->d_left = si.Hotspot_X;
        mp->d_right = mp->cWidth - si.Hotspot_X;
        mp->d_bottom = mp->cHeight - si.Hotspot_Y;
    }
}

// --- TMousePointer::set_game_facet (0x0049FA50) ---
void owned_set_game_facet(TMousePointer* mp, int facet_in) {
    if (facet_in >= 0 && facet_in < mp->Num_Cursors) {
        const Shape_Info& si = mp->Cursor_Shape->shape_info[facet_in];
        mp->game_facet = facet_in;
        mp->gWidth = si.Width;
        mp->gHeight = si.Height;
        mp->g_top = si.Hotspot_Y;
        mp->g_left = si.Hotspot_X;
        mp->g_right = mp->gWidth - si.Hotspot_X;
        mp->g_bottom = mp->gHeight - si.Hotspot_Y;
    }
}

// --- forward: the presenter-pass erase (defined below) ---
void owned_erase(TMousePointer* mp);

// --- TMousePointer::off (0x0049FAC0) ---
void owned_off(TMousePointer* mp) {
    if (mp->Shutdown) return;
    if (mp->custom_draw && mp->drawn && mp->save_area_valid) {
        owned_erase(mp);
        TDrawSystem__Paint(mp->render_area->DrawSystem, &mp->restore_rect);
    }
    SetCursor(0);
    mp->active = 0;
    mp->save_area_valid = 0;
    mp->drawn = 0;
}

// --- TMousePointer::on (0x0049FB30) ---
void owned_on(TMousePointer* mp) {
    if (mp->Shutdown) return;
    if (!mp->custom_draw) {
        HCURSOR arrow = LoadCursorA(0, reinterpret_cast<LPCSTR>(0x7F00));
        SetCursor(arrow);
    }
    mp->active = 1;
}

// --- TMousePointer::center (0x0049FB70) ---
void owned_center(TMousePointer* mp) {
    TDrawArea* area = mp->render_area;
    TDrawSystem* sys = area->DrawSystem;
    RECT rect;
    if (sys->ScreenMode == 1) {
        GetWindowRect(sys->Wnd, &rect);
        SetCursorPos(rect.left + (rect.right - rect.left) / 2,
                     rect.top + (rect.bottom - rect.top) / 2);
    } else {
        SetCursorPos(sys->ScreenWidth / 2, sys->ScreenHeight / 2);
    }
}

// --- TMousePointer::update_mouse_position (0x0049F320) ---
int owned_update_mouse_position(TMousePointer* mp) {
    if (!mp->custom_draw) return 0;
    POINT point;
    GetCursorPos(&point);
    int x = point.x;
    int y = point.y;
    if (mp->render_area->DrawSystem->ScreenMode == 1) {
        ScreenToClient(mp->render_area->Wnd, &point);
        x = point.x;
        if (point.x > 0x8000) {
            x = point.x - 0x10000;
            point.x -= 0x10000;
        }
        y = point.y;
        if (point.y > 0x8000) {
            y = point.y - 0x10000;
            point.y -= 0x10000;
        }
    }
    mp->mouse_x = x;
    mp->mouse_y = y;
    const bool in_game = mp->GameMode && mp->GameEnabled
        && x >= mp->game_window.left && x < mp->game_window.right
        && y >= mp->game_window.top && y < mp->game_window.bottom;
    mp->next_facet = in_game ? mp->game_facet : mp->facet;
    if (mp->save_area_valid && x == mp->save_x && y == mp->save_y
        && mp->next_facet == mp->last_facet)
        return 0;
    mp->save_x = x;
    mp->save_y = y;
    mp->new_save_rect.left = 0;
    mp->new_save_rect.top = 0;
    int right, bottom;
    if (in_game) {
        mp->new_save_rect.bottom = mp->gHeight;
        mp->new_save_rect.right = mp->gWidth;
        mp->mouse_rect.left = x - mp->g_left;
        mp->mouse_rect.top = y - mp->g_top;
        right = x + mp->g_right;
        bottom = y + mp->g_bottom;
    } else {
        mp->new_save_rect.right = mp->cWidth;
        mp->new_save_rect.bottom = mp->cHeight;
        mp->mouse_rect.left = x - mp->d_left;
        mp->mouse_rect.top = y - mp->d_top;
        right = x + mp->d_right;
        bottom = y + mp->d_bottom;
    }
    mp->mouse_rect.right = right;
    mp->mouse_rect.bottom = bottom;
    mp->cursor_rect.left = mp->new_save_rect.left;
    mp->cursor_rect.top = mp->new_save_rect.top;
    mp->cursor_rect.right = mp->new_save_rect.right;
    mp->cursor_rect.bottom = mp->new_save_rect.bottom;
    TDrawArea* area = mp->render_area;
    if (mp->mouse_rect.right < 0 || mp->mouse_rect.bottom < 0
        || mp->mouse_rect.left > area->Width || mp->mouse_rect.top > area->Height) {
        mp->MouseOnScreen = 0;
        return 1;
    }
    if (mp->mouse_rect.left < 0) {
        const int off = -mp->mouse_rect.left;
        mp->cursor_rect.left = off;
        mp->new_save_rect.right -= off;
        mp->mouse_rect.left = 0;
    }
    if (mp->mouse_rect.right > area->Width) {
        const int off = mp->mouse_rect.right - area->Width;
        mp->cursor_rect.right -= off;
        mp->new_save_rect.right -= off;
        mp->mouse_rect.right = area->Width;
    }
    if (mp->mouse_rect.top < 0) {
        const int off = -mp->mouse_rect.top;
        mp->mouse_rect.top = 0;
        mp->cursor_rect.top = off;
        mp->new_save_rect.bottom -= off;
    }
    if (mp->mouse_rect.bottom > area->Height) {
        const int off = mp->mouse_rect.bottom - area->Height;
        mp->cursor_rect.bottom -= off;
        mp->new_save_rect.bottom -= off;
        mp->mouse_rect.bottom = area->Height;
    }
    mp->MouseOnScreen = 1;
    return 1;
}

// --- TMousePointer::erase (0x0049F930) — runs in the presenter pass ---
void owned_erase(TMousePointer* mp) {
    if (!mp->active) return;
    if (!mp->custom_draw) return;
    if (!mp->drawn) return;
    if (!mp->save_area_valid) return;
    IDirectDrawSurface* restoreSurface = mp->restoreSurface;
    if (restoreSurface == mp->PrimarySurface) return;   // game mode: bookkeeping already flipped
    const HRESULT hr = restoreSurface->Blt(&mp->restore_rect, mp->save_area->DrawSurface,
                                           &mp->save_rect, DDBLT_WAIT, 0);
    if (FAILED(hr)) {
        mp->LastddError = hr;
        return;
    }
    if (mp->GameMode && mp->GameEnabled) {
        mp->save_area_valid = 1;
        mp->restoreSurface = mp->PrimarySurface;
    } else {
        InvalidateRect(mp->render_area->Wnd, &mp->restore_rect, 0);
        mp->save_area_valid = 0;
    }
}

// --- TMousePointer::draw (0x0049F630), FULL port with the real dMode
// semantics: gate 1 is (!GameMode || !GameEnabled || dMode || throttle>=12)
// (12 = the MP mouse-lag patch at miscbugfix draw+56, cmp 34->12), gate 2 is
// (update_mouse_position() || dMode); dMode=0 runs on menu mouse moves,
// dMode=1 at the handler tail. Engine slot: MAIN. ---
void owned_draw(TMousePointer* mp, int dMode) {
    if (!mp->active) return;
    if (!mp->custom_draw) return;
    const unsigned now = timeGetTime();
    if (!(!mp->GameMode || !mp->GameEnabled || dMode
          || now - mp->LastDrawTime >= kDrawThrottleMs))
        return;
    const int moved = owned_update_mouse_position(mp);
    if (!moved && !dMode) return;
    mp->LastDrawTime = now;
    if (mp->save_area_valid) {
        IDirectDrawSurface* restoreSurface = mp->restoreSurface;
        if (restoreSurface != mp->PrimarySurface) {
            const HRESULT hr = restoreSurface->Blt(&mp->restore_rect, mp->save_area->DrawSurface,
                                                   &mp->save_rect, DDBLT_WAIT, 0);
            if (FAILED(hr)) {
                mp->LastddError = hr;
                return;
            }
        }
    }
    if (!mp->MouseOnScreen) {
        mp->save_area_valid = 0;
    } else {
        RECT* mouse_rect = &mp->mouse_rect;
        HRESULT hr = mp->save_area->DrawSurface->Blt(&mp->new_save_rect, mp->renderSurface,
                                                     mouse_rect, DDBLT_WAIT, 0);
        if (FAILED(hr)) {
            mp->LastddError = hr;
            return;
        }
        mp->restoreSurface = mp->renderSurface;
        mp->restore_rect = *mouse_rect;
        mp->save_rect = mp->new_save_rect;
        mp->save_area_valid = 1;
        // the clipper dance (engine verbatim): BltFast fails on a clipped
        // surface — detach, draw, reattach
        IDirectDrawClipper* clipper = nullptr;
        hr = mp->renderSurface->GetClipper(&clipper);
        if (hr == DDERR_NOCLIPPERATTACHED) {
            clipper = nullptr;
        } else if (FAILED(hr)) {
            mp->LastddError = hr;
            return;
        } else if (clipper) {
            mp->renderSurface->SetClipper(nullptr);
        }
        const int facet = mp->next_facet;
        if (facet >= 0 && facet < mp->Num_Cursors && mp->cursors[facet]
            && mp->cursors[facet]->DrawSurface) {
            TDrawArea__SetTrans(mp->cursors[facet], 1, cursor_trans_color());
            hr = mp->renderSurface->BltFast(mouse_rect->left, mouse_rect->top,
                                            mp->cursors[facet]->DrawSurface, &mp->cursor_rect,
                                            DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT);
            mp->last_facet = mp->next_facet;
            if (FAILED(hr)) {
                mp->LastddError = hr;
                return;   // engine verbatim: leaves the clipper detached on this path
            }
        }
        if (clipper) mp->renderSurface->SetClipper(clipper);
    }
    if (!mp->GameMode || !mp->GameEnabled)
        InvalidateRect(mp->render_area->Wnd, &mp->mouse_rect, 0);
    mp->drawn = 1;
}

// --- TMousePointer::Poll's cursor cycle (0x0049FBE0) — runs in the Poll hook
// on main (engine slot: game-mode mouse moves); throttle = the ENGINE's own
// 0x22 = 34 ms (the MP patch never touched Poll's compare) ---
void owned_poll_body(TMousePointer* mp) {
    const unsigned now = timeGetTime();
    if (!(mp->GameMode && mp->GameEnabled)) return;
    if (now - mp->LastDrawTime < kPollThrottleMs) return;
    if (!owned_update_mouse_position(mp)) return;

    // Non-blocking try-lock: skip this tick if the main thread holds a DC
    DDrawLockGuard ddraw_guard(DDrawLockMode::Try);
    if (!ddraw_guard.locked) return;

    mp->LastDrawTime = now;
    IDirectDrawClipper* clipper = nullptr;
    HRESULT hr = mp->PrimarySurface->GetClipper(&clipper);
    if (hr == DDERR_NOCLIPPERATTACHED) {
        clipper = nullptr;
    } else if (FAILED(hr)) {
        mp->LastddError = hr;
        return;
    } else if (clipper) {
        mp->PrimarySurface->SetClipper(nullptr);
    }
    if (mp->save_area_valid) {
        hr = mp->restoreSurface->Blt(&mp->restore_rect, mp->save_area->DrawSurface,
                                     &mp->save_rect, DDBLT_WAIT, 0);
        if (FAILED(hr)) {
            mp->LastddError = hr;
            if (clipper) mp->PrimarySurface->SetClipper(clipper);
            return;
        }
        if (mp->restoreSurface != mp->PrimarySurface) {
            hr = mp->PrimarySurface->Blt(&mp->restore_rect, mp->save_area->DrawSurface,
                                         &mp->save_rect, DDBLT_WAIT, 0);
            if (FAILED(hr)) {
                mp->LastddError = hr;
                if (clipper) mp->PrimarySurface->SetClipper(clipper);
                return;
            }
        }
    }
    if (mp->MouseOnScreen) {
        RECT* mouse_rect = &mp->mouse_rect;
        hr = mp->save_area->DrawSurface->Blt(&mp->new_save_rect, mp->PrimarySurface,
                                             mouse_rect, DDBLT_WAIT, 0);
        if (FAILED(hr)) {
            mp->LastddError = hr;
            if (clipper) mp->PrimarySurface->SetClipper(clipper);
            return;
        }
        mp->restoreSurface = mp->PrimarySurface;
        mp->restore_rect = *mouse_rect;
        mp->save_rect = mp->new_save_rect;
        mp->save_area_valid = 1;
        const int facet = mp->next_facet;
        if (facet >= 0 && facet < mp->Num_Cursors && mp->cursors[facet]
            && mp->cursors[facet]->DrawSurface) {
            TDrawArea__SetTrans(mp->cursors[facet], 1, cursor_trans_color());
            hr = mp->PrimarySurface->BltFast(mouse_rect->left, mouse_rect->top,
                                             mp->cursors[facet]->DrawSurface, &mp->cursor_rect,
                                             DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT);
            mp->last_facet = mp->next_facet;
            if (FAILED(hr)) mp->LastddError = hr;
        }
    } else {
        mp->save_area_valid = 0;
    }
    if (clipper) mp->PrimarySurface->SetClipper(clipper);
    mp->drawn = 1;
}

// =====================================================================
// THE HOOKS - each IS the method (owned body; no trampoline is ever
// called). Listing-verified prologue shapes drive the installer.
// =====================================================================

TMousePointer* __fastcall MP_Ctor(TMousePointer* mp, void*, int mouseModeIn) {
    owned_ctor(mp, mouseModeIn);
    if (!g_mp) g_mp = mp;

    return mp;
}

void __fastcall MP_Draw(TMousePointer* mp, void*, int dMode) {
    if (!g_mp) g_mp = mp;
    cursor_lock_begin();
    owned_draw(mp, dMode);   // engine slot: handler tail (dMode=1) + menu mouse moves (dMode=0)
    cursor_lock_end();
}

void __fastcall MP_Erase(TMousePointer* mp, void*) {
    if (!g_mp) g_mp = mp;
    cursor_lock_begin();
    owned_erase(mp);   // engine slot: handler start (the erase_mouse flag drives the engine call site)
    cursor_lock_end();
}

void __fastcall MP_Poll(TMousePointer* mp, void*) {
    if (!g_mp) g_mp = mp;
    // comm-poll ONLY. The engine's Poll cursor-redraw branch is deliberately
    // superseded by OUR polling: the worker's 12 ms movement-deadline tick
    // (mousepointer_poll_tick) redraws between frames - no engine polling here.
    if (mp->do_comm_poll_receive) {
        const unsigned now = timeGetTime();
        if (now - mp->last_poll_receive_time > 0x32) {
            mp->last_poll_receive_time = now;
            TCommunications_Handler__pollReceieve(*comm);
        }
    }
}

int __fastcall MP_Setup(TMousePointer* mp, void*, int custom_draw_in,
                        TDrawArea* render_area_in, char* cursor_file_name,
                        int cursor_resId, int maxCursors_in) {
    cursor_lock_begin();
    const int result = owned_setup(mp, custom_draw_in, render_area_in, cursor_file_name,
                                   cursor_resId, maxCursors_in);
    cursor_lock_end();
    return result;
}

int __fastcall MP_Restore(TMousePointer* mp, void*, TDrawArea* render_area_in) {
    cursor_lock_begin();
    const int result = owned_restore(mp, render_area_in);
    cursor_lock_end();
    return result;
}

int __fastcall MP_Shutdown(TMousePointer* mp, void*) {
    cursor_lock_begin();
    const int result = owned_shutdown(mp);
    cursor_lock_end();
    return result;
}

void __fastcall MP_DTor(TMousePointer* mp, void*) {
    cursor_lock_begin();
    g_dead = 1;
    owned_destructor(mp);
    cursor_lock_end();
}

void __fastcall MP_Off(TMousePointer* mp, void*) {
    cursor_lock_begin();
    owned_off(mp);
    cursor_lock_end();
}

void __fastcall MP_On(TMousePointer* mp, void*) {
    cursor_lock_begin();
    owned_on(mp);
    cursor_lock_end();
}

void __fastcall MP_Center(TMousePointer* mp, void*) {
    cursor_lock_begin();
    owned_center(mp);
    cursor_lock_end();
}

void __fastcall MP_SetFacet(TMousePointer* mp, void*, int facet_in) {
    cursor_lock_begin();
    owned_set_facet(mp, facet_in);
    cursor_lock_end();
}

void __fastcall MP_SetGameFacet(TMousePointer* mp, void*, int facet_in) {
    cursor_lock_begin();
    owned_set_game_facet(mp, facet_in);
    cursor_lock_end();
}

void __fastcall MP_SetGameMode(TMousePointer* mp, void*, int mode) {
    cursor_lock_begin();
    mp->GameMode = mode;
    cursor_lock_end();
}

void __fastcall MP_SetGameEnable(TMousePointer* mp, void*, int enable) {
    cursor_lock_begin();
    mp->GameEnabled = enable;
    cursor_lock_end();
}

void __fastcall MP_SetGameWindow(TMousePointer* mp, void*, int left, int top,
                                 int right, int bottom) {
    cursor_lock_begin();
    mp->game_window.left = left;
    mp->game_window.top = top;
    mp->game_window.right = right;
    mp->game_window.bottom = bottom;
    cursor_lock_end();
}

int __fastcall MP_LoadCursors(TMousePointer* mp, void*, char* cursor_file_name,
                              int cursor_resId, int reload) {
    cursor_lock_begin();
    const int result = owned_load_cursors(mp, cursor_file_name, cursor_resId, reload);
    cursor_lock_end();
    return result;
}

void __fastcall MP_DeleteSurfaces(TMousePointer* mp, void*) {
    cursor_lock_begin();
    owned_delete_surfaces(mp);
    cursor_lock_end();
}

int __fastcall MP_CreateSurfaces(TMousePointer* mp, void*) {
    cursor_lock_begin();
    const int result = owned_create_surfaces(mp);
    cursor_lock_end();
    return result;
}

int __fastcall MP_UpdateMousePosition(TMousePointer* mp, void*) {
    cursor_lock_begin();
    const int result = owned_update_mouse_position(mp);
    cursor_lock_end();
    return result;
}

int __fastcall MP_GetGameEnable(TMousePointer* mp, void*) {
    if (!g_mp) g_mp = mp;
    return mp->GameEnabled;   // owned: a pure load
}

int __fastcall MP_InGameMode(TMousePointer* mp, void*) {
    if (!g_mp) g_mp = mp;
    return mp->GameMode && mp->GameEnabled;   // owned: a pure load
}

int __fastcall MP_GetDDBltError(TMousePointer* mp, void*, int theError) {
    if (!g_mp) g_mp = mp;
    switch (theError) {
        case -2005532096: return 9;
        case -2005532222: return 16;
        case -2005532097: return 7;
        case 0:           return 0;
        case -2005532242: return 15;
        case -2005532392: return 11;
        case -2005532382: return 12;
        case -2005532362: return 13;
        case -2005532332: return 14;
        case -2005532422: return 10;
        case -2005532562: return 2;
        case -2005532617: return 18;
        case -2147024809: return 4;
        case -2147467263: return 17;
        case -2147467259: return 1;
        case -2005532542: return 3;
        case -2005532522: return 5;
        case -2005532492: return 6;
        case -2005532467: return 8;
        default:          return -1;
    }
}

} // namespace

// --- public API ---

void mousepointer_install_hooks() {
    if (!g_msPerCount) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_msPerCount = 1000.0 / static_cast<double>(f.QuadPart);
    }
    InitializeCriticalSectionAndSpinCount(&g_cursorCs, 400);
    struct HookRow {
        std::uintptr_t target;
        std::size_t stolen;
        void* hook;
    };
    const HookRow rows[] = {
        // EVERY TMousePointer method — each hook IS the method (owned body);
        // the trampolines hooktramp builds are never called. Stolen counts
        // are listing-verified whole instructions (the decoder re-checks).
        // ctor: push ebx(1) push esi(1) mov esi,ecx(2) xor ebx,ebx(2)
        { 0x0049E900,  6, reinterpret_cast<void*>(&MP_Ctor) },
        // destructor: 56(1) 57(1) 8B F9(2) 8B 77 64(3) 85 F6(2) - jz short at +9
        { 0x0049EAC0,  9, reinterpret_cast<void*>(&MP_DTor) },
        // Shutdown_Mouse: mov edx,[ecx+13Ch](6) xor eax,eax(2) cmp edx,eax(2)
        { 0x0049EB00, 10, reinterpret_cast<void*>(&MP_Shutdown) },
        // Restore_Mouse: push esi(1) mov esi,ecx(2) mov eax,[esi+13Ch](6) test eax,eax(2)
        { 0x0049EB60, 11, reinterpret_cast<void*>(&MP_Restore) },
        // setup: SEH prologue push -1(5) push handler(5) mov eax,fs:0(6) push eax(1) ...
        { 0x0049EBE0, 21, reinterpret_cast<void*>(&MP_Setup) },
        // set_game_mode: mov eax,[esp+mode](4) mov [ecx+144h],eax(6)
        { 0x0049EDE0, 10, reinterpret_cast<void*>(&MP_SetGameMode) },
        // get_game_enable: mov eax,[ecx+148h](6)
        { 0x0049EDF0,  6, reinterpret_cast<void*>(&MP_GetGameEnable) },
        // in_game_mode: mov eax,[ecx+144h](6) test eax,eax(2)
        { 0x0049EE00,  8, reinterpret_cast<void*>(&MP_InGameMode) },
        // set_game_window: mov eax,[esp+Left](4) mov edx,[esp+Top](4) mov [ecx+118h],eax(6)
        { 0x0049EE20, 14, reinterpret_cast<void*>(&MP_SetGameWindow) },
        // LoadCursors: SEH 6A FF(2) 68 imm32(5) 64 A1 moffs(6) 50(1) - fs store at +14
        { 0x0049EE50, 14, reinterpret_cast<void*>(&MP_LoadCursors) },
        // delete_surfaces: 57(1) 8B F9(2) 83 3F 00(3) - jz short at +6
        { 0x0049F130,  6, reinterpret_cast<void*>(&MP_DeleteSurfaces) },
        // create_surfaces: SEH 64 A1 moffs(6) 6A FF(2) 68 imm32(5) 50(1) - fs store at +14
        { 0x0049F1B0, 14, reinterpret_cast<void*>(&MP_CreateSurfaces) },
        // update_mouse_position: sub esp,8(3) push ebx ebp esi(3) mov esi,ecx(2)
        { 0x0049F320,  8, reinterpret_cast<void*>(&MP_UpdateMousePosition) },
        // draw: push ecx ebx ebp esi(4) mov esi,ecx(2) push edi(1) - dMode rides the stack (ret 4)
        { 0x0049F630,  7, reinterpret_cast<void*>(&MP_Draw) },
        // erase: push esi(1) mov esi,ecx(2) push edi(1) mov eax,[esi+134h](6)
        { 0x0049F930, 10, reinterpret_cast<void*>(&MP_Erase) },
        // set_facet: mov edx,[esp+facet](4) test edx,edx(2)
        { 0x0049F9F0,  6, reinterpret_cast<void*>(&MP_SetFacet) },
        // set_game_facet: same shape as set_facet
        { 0x0049FA50,  6, reinterpret_cast<void*>(&MP_SetGameFacet) },
        // off: push esi(1) mov esi,ecx(2) mov eax,[esi+13Ch](6)
        { 0x0049FAC0,  9, reinterpret_cast<void*>(&MP_Off) },
        // on: same shape as off
        { 0x0049FB30,  9, reinterpret_cast<void*>(&MP_On) },
        // center: mov eax,[ecx+4](3) sub esp,10h(3)
        { 0x0049FB70,  6, reinterpret_cast<void*>(&MP_Center) },
        // poll: push ecx ebx esi edi(4) mov esi,ecx(2) mov [esp+0Ch],0(8)
        { 0x0049FBE0, 14, reinterpret_cast<void*>(&MP_Poll) },
        // GetDDBltError: mov eax,[esp+theError](4) cmp eax,887600FAh(5)
        { 0x0049FF00,  9, reinterpret_cast<void*>(&MP_GetDDBltError) },
        // set_game_enable: mov eax,[esp+enable](4) mov [ecx+148h],eax(6)
        { 0x004C4B80, 10, reinterpret_cast<void*>(&MP_SetGameEnable) },
    };
    constexpr int kHookEntryCount = sizeof(rows) / sizeof(rows[0]);

    int installed = 0;
    for (const HookRow& r : rows) {
        // the returned trampoline is deliberately discarded: nothing jumps to
        // original TMousePointer code — each hook IS the method
        if (hooktramp_install(r.target, r.hook, r.stolen)) ++installed;
    }
    char line[160]{};
    std::snprintf(line, sizeof(line),
                  "[MP] cursor owned methods installed: %d/%d (no trampoline calls)\r\n",
                  installed, kHookEntryCount);
    presentasync_log(line);
}

DWORD mousepointer_wait_timeout() {
    TMousePointer* mp = g_mp;
    if (!mp || g_dead || mp->Shutdown || !mp->active || !mp->custom_draw
        || !presentasync_present_async())
        return INFINITE;
    const double remain_ms = (g_nextTick - qpcNow()) * g_msPerCount;
    return remain_ms > 0 ? static_cast<DWORD>(remain_ms + 1.0) : 0;
}

void mousepointer_poll_tick() {
    // our polling: the gates + the shared bookkeeping under the cursor lock
    // (main's owned draw hook takes the same lock; writes land between)
    if (!g_mp || g_dead) { arm_next_tick(qpcNow()); return; }
    if (g_mp->Shutdown || !g_mp->active || !g_mp->custom_draw) {
        arm_next_tick(qpcNow());
        return;
    }
    EnterCriticalSection(&g_cursorCs);
    if (g_dead || g_mp->Shutdown || !g_mp->active || !g_mp->custom_draw) {
        LeaveCriticalSection(&g_cursorCs);
        arm_next_tick(qpcNow());
        return;
    }
    owned_poll_body(g_mp);
    arm_next_tick(qpcNow());
    LeaveCriticalSection(&g_cursorCs);
}
