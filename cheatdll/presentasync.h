#pragma once

// [PRESENT-ASYNC] the game-screen present feature, in its own module.
//
// Every TDrawSystem::Paint call (eleven listing-verified call sites) is a
// NUDGE: the rect is copied by value into a shared slot, the call is queued
// to a dedicated present thread and the caller returns immediately. The
// worker executes the blit - reading the backbuffer at execution time, so
// nudges arriving while queued are coalesced content-correctly. The main
// thread never executes a present blit in async mode.
//
// FENCE: backbuffer writers order themselves against the in-flight blit by
// draining the queue first - the WM_PAINT handler at entry (RT_WmPaint) and
// the custom-cursor wrappers before their own Blts (draw/erase; the merged
// Poll hook covers the primary-surface redraw path). The fence wait is
// BOUNDED (100 ms, mirroring the engine's own mouse_blit_sync GetBltStatus
// cap): past the cap the pending blit is disowned and the writer proceeds -
// one frame of content race beats a frozen game (the worker's payload is
// the engine's PrimarySurface->Blt(backbuffer, DDBLT_WAIT), which has no
// timeout and can stall unboundedly while the window is occluded). Three
// fences giving up in a row auto-disengage async (vanilla inline present;
// /present on re-arms).
//
// Toggle: chat /present on|off|stats (+ EFPATCH_PRESENT_ASYNC), default ON.
// The deadlock-hunt trace ([RTT] brackets around every blocking call) is
// compiled out of production builds and runtime-switched (/rttrace on|off)
// when EFPATCH_RENDER_TIMING is defined.

void presentasync_init(HMODULE module);
void presentasync_set_present_async(bool on);
bool presentasync_present_async();
int  presentasync_write_stats(char* out, int cap);       // "present: async ..." (chat)
int  presentasync_write_fence_line(char* out, int cap);  // report row inner text
void presentasync_log_open(HMODULE module);              // open gb-render-timing.log
void presentasync_log(const char* message);              // ODS + one append WriteFile
void presentasync_log_ex(const char* message, std::size_t length); // length-explicit write

#ifdef EFPATCH_RENDER_TIMING
void presentasync_set_present_auto(int windows_per_phase);  // [PRESENT-AUTO] A/B rotation
int  presentasync_present_auto_windows();
const char* presentasync_auto_tick();                       // per-window stamp + flip (rendertiming tick)
void presentasync_set_trace(bool on);                       // /rttrace runtime switch
#endif

extern CRITICAL_SECTION g_ddraw_cs;

void init_ddraw_sync();

enum class DDrawLockMode {
    Blocking, // Uses EnterCriticalSection
    Try       // Uses TryEnterCriticalSection
};

struct DDrawLockGuard {
    bool locked;

    explicit DDrawLockGuard(DDrawLockMode mode = DDrawLockMode::Blocking) {
        if (mode == DDrawLockMode::Try) {
            locked = (TryEnterCriticalSection(&g_ddraw_cs) != FALSE);
        }
        else {
            EnterCriticalSection(&g_ddraw_cs);
            locked = true;
        }
    }

    ~DDrawLockGuard() {
        if (locked) {
            LeaveCriticalSection(&g_ddraw_cs);
        }
    }

    DDrawLockGuard(const DDrawLockGuard&) = delete;
    DDrawLockGuard& operator=(const DDrawLockGuard&) = delete;
};
