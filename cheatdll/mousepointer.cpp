// mousepointer.cpp — the owned thread-safe cursor implementation, replacing
// the engine's TMousePointer surface paths entirely (see mousepointer.h).
//
// The hooks are the interface: the engine's cursor calls are translated into
// this module's state at the boundary, and the present worker renders the
// cursor as an overlay on the primary. The engine's cursor surface paths
// never execute; the engine's pure-logic helper (update_mouse_position —
// the position mapping incl. the multi-monitor fix and the facet selection)
// runs on the worker, single-writer (main's cursor paths are bypassed).
//
// What each hook does:
//   draw(dMode) / erase()  -> capture mp, return (the overlay owns the
//                             cursor; the engine's erase_mouse bookkeeping
//                             churns harmlessly — its erase self-guards on
//                             drawn=0 anyway)
//   Poll()                 -> the comm-poll branch replicated verbatim (the
//                             network receive, throttled 50 ms) —
//                             game-critical, runs on main exactly where the
//                             engine ran it
//   setup(...)             -> the suspend handshake + the trampoline (the
//                             cursor art/surfaces are created) + capture
//   Restore_Mouse(area)    -> the suspend handshake + the trampoline (the
//                             re-wire + the art reload) + re-capture
//   Shutdown_Mouse()       -> not hooked: it only nulls members/flags (no
//                             surface deletion — that is the destructor's
//                             delete_surfaces) — the tick's gates and
//                             null-checks handle it benignly
//   destructor()           -> the suspend handshake + dead + the trampoline
//                             (the surfaces die; the worker is quiesced)

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <mmsystem.h>

#include "mousepointer.h"
#include "presentasync.h"
#include "hooktramp.h"

namespace {

// --- QPC (the overlay deadlines need a ms-per-count; initialized by
// mousepointer_install_hooks before the worker loop starts) ---
double g_msPerCount = 0.0;
std::uint64_t qpcNow() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<std::uint64_t>(c.QuadPart);
}

// --- addresses (listing-verified prologues; the runtime decoder re-checks) ---
constexpr std::uintptr_t kMPDraw = 0x0049F630;     // TMousePointer::draw(this, dMode) - the in-frame cursor (render surface)
constexpr std::uintptr_t kMPErase = 0x0049F930;    // TMousePointer::erase(this) - the render-surface restore
constexpr std::uintptr_t kMPPoll = 0x0049FBE0;     // TMousePointer::Poll(this) - the comm poll + the PRIMARY overlay cycle
constexpr std::uintptr_t kMPDtor = 0x0049EAC0;     // TMousePointer::destructor(this) - the art/surface teardown
constexpr std::uintptr_t kMPSetup = 0x0049EBE0;    // TMousePointer::setup(...) - the art/surface creation
constexpr std::uintptr_t kMPRestore = 0x0049EB60;  // TMousePointer::Restore_Mouse(area) - the re-wire + the reload

// --- the engine's comm handler global (the listing data label `comm` @ .data:006A35E0) ---
TCommunications_Handler* comm_handler() {
    return *reinterpret_cast<TCommunications_Handler**>(0x006A35E0);
}

// --- state ---
TMousePointer* g_mp = nullptr;     // captured at the first hook hit
volatile LONG g_dead = 0;          // the destructor ran: the overlay never touches mp again

// --- the overlay bookkeeping (worker-private: this worker is the single writer) ---
static bool g_ovAlive = false;     // the overlay pixels are on the primary
static RECT g_ovRect = {};         // where the cursor was last drawn
static RECT g_ovSaveRect = {};     // the saved-background rect in save_area
static std::uint64_t g_nextTick = 0;        // the next periodic refresh (QPC)
constexpr unsigned kCursorRedrawMs = 12;    // the MP mouse-lag patch's draw throttle
                                            // (miscbugfix: draw+56, 34 ms -> 12 ms) - the
                                            // overlay's movement cadence matches it

// --- the lifecycle suspend handshake (see the hooks below) ---
volatile LONG g_reconfig = 0;
volatile LONG g_ovInFlight = 0;

void cursor_reconfig_begin() {
    InterlockedExchange(&g_reconfig, 1);
    while (g_ovInFlight) SwitchToThread();   // bounded: one overlay job (~0.1-0.3 ms)
}
void cursor_reconfig_end() {
    InterlockedExchange(&g_reconfig, 0);
}

// --- the overlay erase: paint the saved background over the drawn cursor ---
void overlay_erase(TMousePointer* mp) {
    if (!g_ovAlive) return;
    if (mp->PrimarySurface && mp->save_area && mp->save_area->DrawSurface)
        mp->PrimarySurface->Blt(&g_ovRect, mp->save_area->DrawSurface, &g_ovSaveRect,
                                DDBLT_WAIT, 0);
    g_ovAlive = false;
}

// --- the overlay draw: the engine's Poll mode-0 primary sequence (pure ddraw;
// thread-agnostic, serialized on this worker after the present blits) ---
void overlay_draw(TMousePointer* mp) {
    if (!mp->PrimarySurface || !mp->save_area || !mp->save_area->DrawSurface) return;
    if (mp->next_facet < 0 || mp->next_facet >= mp->Num_Cursors) return;
    if (!mp->cursors[mp->next_facet] || !mp->cursors[mp->next_facet]->DrawSurface) return;
    if (g_ovAlive)   // erase the previous overlay before saving/drawing anew
        mp->PrimarySurface->Blt(&g_ovRect, mp->save_area->DrawSurface, &g_ovSaveRect,
                                DDBLT_WAIT, 0);
    mp->save_area->DrawSurface->Blt(&mp->new_save_rect, mp->PrimarySurface,
                                    &mp->mouse_rect, DDBLT_WAIT, 0);
    // The palette fix (setPaletteHooks, EF): the cursor's transparent palette
    // index is 252, not 0 - mirror the patched draw/Poll, which re-assert the
    // surface color key before every BltFast.
    TDrawArea__SetTrans(mp->cursors[mp->next_facet], 1,
                        cd.gameVersion == VER_EF ? 252 : 0);
    mp->PrimarySurface->BltFast(mp->mouse_rect.left, mp->mouse_rect.top,
                                mp->cursors[mp->next_facet]->DrawSurface, &mp->cursor_rect,
                                DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT);
    g_ovRect = mp->mouse_rect;
    g_ovSaveRect = mp->new_save_rect;
    g_ovAlive = true;
}

// --- the trampoline typedefs ---
using Fn_MPSetup = int (__thiscall*)(TMousePointer*, int, TDrawArea*, char*, int, int);
using Fn_MPRestore = int (__thiscall*)(TMousePointer*, TDrawArea*);
using Fn_MPDTor = void (__thiscall*)(TMousePointer*);
using Fn_MPDraw = void (__thiscall*)(TMousePointer*, int);
using Fn_MPErase = void (__thiscall*)(TMousePointer*);
using Fn_MPPoll = void (__thiscall*)(TMousePointer*);

// --- the trampoline entries ---
void* g_tr_mpDraw;
void* g_tr_mpErase;
void* g_tr_mpPoll;
void* g_tr_mpDTor;
void* g_tr_mpSetup;
void* g_tr_mpRestore;

// --- the hooks (the interface: the engine's cursor calls -> this module) ---

// draw(this, dMode): the in-frame cursor (the handler tail, forced dMode=1)
// and the mouse-move draws. Replaced by the worker's overlay: nothing to do.
// The hook remains to capture mp and keep the call site patched (a no-op).
void __fastcall MP_Draw(TMousePointer* mp, void*, int dMode) {
    if (!g_mp) g_mp = mp;
    (void)dMode;
}

// erase(this): the render-surface restore. Dormant: drawn stays 0 (draw never
// ran), so the engine's own guard makes it a no-op anyway - the hook just
// captures mp.
void __fastcall MP_Erase(TMousePointer* mp, void*) {
    if (!g_mp) g_mp = mp;
}

// Poll(this): the comm-poll branch replicated verbatim (the network receive,
// throttled 50 ms) - game-critical, runs on main exactly where the engine ran
// it. The cursor-redraw branch is the worker's overlay (never on main).
void __fastcall MP_Poll(TMousePointer* mp, void*) {
    if (!g_mp) g_mp = mp;
    if (mp->do_comm_poll_receive) {
        const unsigned now = timeGetTime();
        if (now - mp->last_poll_receive_time > 0x32) {
            mp->last_poll_receive_time = now;
            TCommunications_Handler__pollReceieve(comm_handler());
        }
    }
}

// setup(this, ...): the cursor art/surfaces are created. The suspend
// handshake keeps the worker's overlay out of the creation window.
void __fastcall MP_Setup(TMousePointer* mp, void*, int custom_draw_in,
                         TDrawArea* render_area_in, char* cursor_file_name,
                         int cursor_resId, int maxCursors_in) {
    cursor_reconfig_begin();
    reinterpret_cast<Fn_MPSetup>(g_tr_mpSetup)(
        mp, custom_draw_in, render_area_in, cursor_file_name, cursor_resId, maxCursors_in);
    cursor_reconfig_end();
}

// Restore_Mouse(area): the re-wire + the art reload (the mode switches).
void __fastcall MP_Restore(TMousePointer* mp, void*, TDrawArea* render_area_in) {
    cursor_reconfig_begin();
    reinterpret_cast<Fn_MPRestore>(g_tr_mpRestore)(mp, render_area_in);
    cursor_reconfig_end();
}

// destructor(this): the art/surface teardown. The dead flag is set first so
// the worker's overlay never touches the dying object; the handshake drains
// the in-flight job before the engine destructor proceeds.
void __fastcall MP_DTor(TMousePointer* mp, void*) {
    cursor_reconfig_begin();
    g_dead = 1;
    reinterpret_cast<Fn_MPDTor>(g_tr_mpDTor)(mp);
    cursor_reconfig_end();
}

} // namespace

// --- public API ---

void mousepointer_install_hooks() {
    if (!g_msPerCount) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_msPerCount = 1000.0 / static_cast<double>(f.QuadPart);
    }
    struct HookRow {
        std::uintptr_t target;
        std::size_t stolen;
        void** trampoline_out;
        void* hook;
    };
    const HookRow rows[] = {
        // draw: push ecx ebx ebp esi(4) mov esi,ecx(2) push edi(1)
        //       - dMode rides the stack (ret 4 convention)
        { kMPDraw, 7, &g_tr_mpDraw, reinterpret_cast<void*>(&MP_Draw) },
        // erase: push esi(1) mov esi,ecx(2) push edi(1) mov eax,[esi+134h](6)
        { kMPErase, 10, &g_tr_mpErase, reinterpret_cast<void*>(&MP_Erase) },
        // poll: push ecx ebx esi edi(4) mov esi,ecx(2) mov [esp+0Ch],0(8)
        { kMPPoll, 14, &g_tr_mpPoll, reinterpret_cast<void*>(&MP_Poll) },
        // destructor: push esi(1) push edi(1) mov edi,ecx(2) mov esi,[edi+64h](6) test esi,esi(2)
        //       - the suspend handshake quiesces the overlay before the teardown
        { kMPDtor, 12, &g_tr_mpDTor, reinterpret_cast<void*>(&MP_DTor) },
        // setup: the SEH prologue (the same verified shape as kGameIdle's stolen 21)
        //       - creates/reloads the cursor art/surfaces
        { kMPSetup, 21, &g_tr_mpSetup, reinterpret_cast<void*>(&MP_Setup) },
        // Restore_Mouse: push esi(1) mov esi,ecx(2) mov eax,[esi+13Ch](6) test eax,eax(2)
        //       - the re-wire + the art reload after the display changes
        { kMPRestore, 11, &g_tr_mpRestore, reinterpret_cast<void*>(&MP_Restore) },
    };
    constexpr int kHookEntryCount = sizeof(rows) / sizeof(rows[0]);

    int installed = 0;
    for (const HookRow& r : rows) {
        *r.trampoline_out = hooktramp_install(r.target, r.hook, r.stolen);
        if (*r.trampoline_out) ++installed;
    }
    char line[160]{};
    std::snprintf(line, sizeof(line),
                  "[MP] cursor overlay hooks installed: %d/%d\r\n",
                  installed, kHookEntryCount);
    presentasync_log(line);
}

DWORD mousepointer_wait_timeout() {
    TMousePointer* mp = g_mp;
    if (!mp || g_dead || mp->Shutdown || !mp->active || !mp->custom_draw) return INFINITE;
    const double remain_ms = (g_nextTick - qpcNow()) * g_msPerCount;
    return remain_ms > 0 ? static_cast<DWORD>(remain_ms + 1.0) : 0;
}

void mousepointer_tick(bool blitRan) {
    TMousePointer* mp = g_mp;
    const std::uint64_t now = qpcNow();
    const bool deadline = (now >= g_nextTick);
    if (!blitRan && !deadline) return;
    if (!mp || g_dead || mp->Shutdown || !mp->active || !mp->custom_draw) {
        overlay_erase(mp);
        g_nextTick = now + static_cast<std::uint64_t>(kCursorRedrawMs / g_msPerCount);
        return;
    }
    if (g_reconfig) { g_nextTick = now + static_cast<std::uint64_t>(kCursorRedrawMs / g_msPerCount); return; }
    const bool moved = TMousePointer__update_mouse_position(mp) != 0;
    if (blitRan || moved) overlay_draw(mp);   // forced after a blit: the blit wiped the overlay
    g_nextTick = now + static_cast<std::uint64_t>(kCursorRedrawMs / g_msPerCount);
}
