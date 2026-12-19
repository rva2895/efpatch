// presentasync.cpp - the game-screen async present feature (see
// presentasync.h). Extracted from the rendertiming module: this is a
// performance FEATURE, not instrumentation - it stays in production builds
// while the rendertiming measurement layer compiles out behind
// EFPATCH_RENDER_TIMING. The module also owns gb-render-timing.log (the
// shared log file rendertiming's report writes through) and the deadlock-
// hunt trace brackets, which are gated by the same define plus the /rttrace
// runtime switch.
//
// The hook rows below carry the listing-verified stolen byte counts and the
// mouse-trio ABI conventions documented in docs/rendering-mt-analysis.md:
// draw takes dMode as a stack argument (thiscall callee-clean ret 4) and
// the trampoline is called WITH it; erase/poll take no stack args.

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <process.h>

#include "presentasync.h"
#include "hooktramp.h"
#include "mousepointer.h"
#ifdef EFPATCH_RENDER_TIMING
#include "rendertiming.h"
#endif

CRITICAL_SECTION g_ddraw_cs;

namespace {

// --- addresses (listing-verified; stolen byte counts from the listing's
// address deltas, re-checked at install time by the shared decoder) ---
constexpr std::uintptr_t kGameWmPaint = 0x00429830;      // RGE_Base_Game::handle_paint - the WM_PAINT handler wall
constexpr std::uintptr_t kDrawSystemPaint = 0x00471CB0;  // TDrawSystem::Paint - the present (DDraw Blt backbuffer -> primary, DDBLT_WAIT)
// The TMousePointer hooks (draw/erase/Poll/dtor/setup/Restore) live in
// mousepointer.cpp - the owned cursor implementation.

// --- log (the module owns the file; rendertiming's report and this
// feature's state lines both write through presentasync_log) ---
char g_logPath[MAX_PATH]{};
HANDLE g_logFile = nullptr;

// Serial log writer: every log call ENQUEUES a length-framed message into a
// byte ring; one writer thread drains the ring and issues the WriteFile
// calls. Producers (main/render thread, present worker, chat handler) never
// touch the file and never block on disk I/O; the single consumer
// serializes all writes by construction, so lines cannot interleave or tear.
// FIFO order matches enqueue order, which keeps the deadlock-tail property:
// a hung main thread doesn't stall the writer, so the log tail still names
// the call that never returned. Overflow (ring full - disk slower than
// production) DROPS the request and counts it: logging must never stall the
// frame.
constexpr std::size_t kRingSize = 256 * 1024;    // pending bytes cap
constexpr std::size_t kMaxMessage = 16384 + 8;   // the report batch block is the largest request
CRITICAL_SECTION g_qCs;                          // guards the ring + counters
HANDLE g_qEvent = nullptr;                       // auto-reset: bytes pending
HANDLE g_logThread = nullptr;
char g_ring[kRingSize];
std::size_t g_ringHead = 0;                      // writer read position
std::size_t g_ringTail = 0;                      // producer write position
std::size_t g_ringUsed = 0;                      // bytes pending
char g_stage[kMaxMessage];                       // dequeue staging buffer
std::uint64_t g_ringDropped = 0;                 // dropped requests (ring full)
std::uint64_t g_dropReported = 0;

// --- deadlock-hunt trace: compiled out of production; runtime-switched
// (/rttrace) when the timing instrumentation is compiled in ---
#ifdef EFPATCH_RENDER_TIMING
bool g_trace = false;

void tracef(const char* fmt, ...) {
    if (!g_trace) return;
    char line[128];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    presentasync_log(line);
}
#endif

// --- QPC (counts; every duration math is integer - counts -> microseconds
// is (delta * 1000000 / qpc_freq()), computed at the read sites; float
// remains only in report formatting; qpc_now() and the frequency are
// centralized in common.cpp) ---

// --- trampoline typedefs (thiscall member functions; the engine is 32-bit
// so every original is reached through a trampoline entry pointer) ---
using Fn_WmPaint = int (__thiscall*)(RGE_Base_Game*, HWND, unsigned, unsigned, int);
using Fn_DrawSystemPaint = void (__thiscall*)(TDrawSystem*, tagRECT*);

// trampoline entries, filled by installHooks in table order
void* g_tr_wmPaint;
void* g_tr_drawSystemPaint;

// --- feature state ---
HANDLE g_presentKick = nullptr;      // auto-reset: one blit per signal
HANDLE g_presentDone = nullptr;      // auto-reset: blit complete
HANDLE g_presentThread = nullptr;
TDrawSystem* g_presentSystem = nullptr;
tagRECT g_presentRectVal = {};       // rect VALUE copied at nudge (callers pass
bool g_presentRectNull = false;      // stack addresses that dangle); null = full
volatile LONG g_presentQueued = 0;   // 1 = at least one blit pending/running
bool g_presentAsync = true;          // default ON (A/B measured +31.9 fps; /present off reverts)
#ifdef EFPATCH_RENDER_TIMING
volatile LONG g_presentLastUs = 0;   // worker's last blit wall (us)
#endif

#ifdef EFPATCH_RENDER_TIMING
// [DDRAW-LOCK] acquire-wait telemetry for the worker's blocking lock at the
// present job (written by the worker only; readers race benignly, matching
// the g_presentLastUs convention): "how long did the claim wait to ENTER".
volatile LONG g_ddrawLockWaits = 0;           // acquisitions
volatile LONG g_ddrawLockWaitLastUs = 0;      // last acquire wait (us)
volatile std::uint64_t g_ddrawLockWaitTotalUs = 0;
volatile std::uint64_t g_ddrawLockWaitMaxUs = 0;
volatile std::uint64_t g_ddrawLockWaitOver1ms = 0;
volatile LONG g_ddrawLockWaitLogs = 0;        // bounded anomaly log lines
#endif

// [PRESENT-FENCE] the worker's blit window: raised when the worker claims a
// kick, dropped when the blit completes - the fence waits on
// (queued || in-flight) so it can never return while a blit is executing.
volatile LONG g_presentInFlight = 0;

// [PRESENT-AUTO] the on/off A/B rotation: flips the async gate every N
// rendertiming windows (frame-aligned at the boundary). State lives here;
// the tick driver is rendertiming's report tick (measurement-gated).
int g_presentAutoWindows = 0;        // 0 = off; N >= 2 = flip every N windows
bool g_presentAutoOn = true;         // rotation starts ON
int g_presentAutoCount = 0;

// [PRESENT-FENCE-LIVENESS] bounded fence: the worker's payload is the
// engine's own PrimarySurface->Blt(backbuffer, DDBLT_WAIT) (no timeout) -
// past this cap the fence disowns the pending blit instead of hanging the
// main thread (mirrors the engine's own mouse_blit_sync GetBltStatus spin,
// capped at 100 ms in the WM_PAINT handler).
constexpr std::uint64_t kFenceGiveupMs = 100;
std::uint64_t g_fenceGiveups = 0;    // lifetime events (read by /present stats)
int g_fenceGiveupStreak = 0;         // consecutive (reset by a clean drain)
#ifdef EFPATCH_RENDER_TIMING
int g_fenceGiveupLogs = 0;           // bounded GAVE-UP log lines (report rate limiter)
volatile std::uint64_t g_nudgeQpc = 0;  // the last present request timestamp (the wake measurement)
volatile LONG g_wakeLastUs = 0;         // the last nudge->claim wall (us; an upper bound - it
                                        // includes any cursor-pass work running at the wake)
#endif

bool present_gate() {
    return g_presentAutoWindows > 0 ? g_presentAutoOn : g_presentAsync;
}

// Fence: called at RT_WmPaint entry (and by the cursor wrappers before
// their own Blts). The worker clears queued at the CLAIM (all pending
// nudges coalesce into the blit it is about to run) and in-flight at
// completion, so draining the loop guarantees every pending blit has
// completed before the writer proceeds.
//
// The join's wait wall is TIMING INSTRUMENTATION (EFPATCH_RENDER_TIMING):
// with the measurement layer out the fence runs silently - the bounded
// wait, the give-up disown and the 3-strike AUTO-DISABLE event line stay
// (functional safety), the per-join "waited X ms" reports do not.
void join_present(const char* what) {
    if (!g_presentQueued && !(g_presentInFlight && present_gate())) return;
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
    const std::uint64_t deadline =
        start + kFenceGiveupMs * qpc_freq() / 1000;
#else
    const std::uint64_t deadline =
        qpc_now() + kFenceGiveupMs * qpc_freq() / 1000;
#endif
    bool gave_up = false;
    while (g_presentQueued || (g_presentInFlight && present_gate())) {
        const std::uint64_t now = qpc_now();
        if (now >= deadline) { gave_up = true; break; }
        const DWORD remain_ms =
            static_cast<DWORD>((deadline - now) * 1000 / qpc_freq() + 1);
        WaitForSingleObject(g_presentDone, remain_ms);
    }
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t waited_counts = qpc_now() - start;
    const std::uint64_t waited_us = waited_counts * 1000000 / qpc_freq();
#endif
    if (gave_up) {
        InterlockedExchange(&g_presentQueued, 0);   // disown: the worker's blit
                                                    // completes (or errors) on
                                                    // its own; nobody waits on it
        ++g_fenceGiveups;
        ++g_fenceGiveupStreak;
#ifdef EFPATCH_RENDER_TIMING
        if (g_fenceGiveupLogs < 8) {
            ++g_fenceGiveupLogs;
            char line[192]{};
            std::snprintf(line, sizeof(line),
                          "[RT] present fence GAVE UP after %.1f ms (%s) - worker blit "
                          "stalled (occlusion/mode change/driver); blit disowned, "
                          "lifetime giveups %llu\r\n",
                          static_cast<double>(waited_us) / 1000.0, what,
                          static_cast<unsigned long long>(g_fenceGiveups));
            presentasync_log(line);
        }
#endif
        if (g_fenceGiveupStreak >= 3 && g_presentAsync
            && g_presentAutoWindows == 0) {
            g_presentAsync = false;   // A/B rotations keep running clean; manual
            g_fenceGiveupStreak = 0;
            char line[192]{};
            std::snprintf(line, sizeof(line),
                          "[RT] present async AUTO-DISABLED after 3 consecutive "
                          "stalled fences (vanilla inline present; /present on "
                          "re-arms)\r\n");
            presentasync_log(line);
        }
    } else {
        g_fenceGiveupStreak = 0;
#ifdef EFPATCH_RENDER_TIMING
        char line[128]{};
        std::snprintf(line, sizeof(line),
                      "[PA] fence join %s: waited %.3f ms (queued %ld, inflight %ld)\r\n",
                      what, static_cast<double>(waited_us) / 1000.0,
                      static_cast<long>(g_presentQueued),
                      static_cast<long>(g_presentInFlight));
        presentasync_log(line);
        rendertiming_cm_add(rendertiming::kBucketPresentFence,
                            waited_counts, 1);
#endif
    }
}

static unsigned __stdcall present_thread(void*) {
    for (;;) {
        // Present job (the cursor is baked into the frame by main's owned draw
        // pass in the handler, engine slots - the blit carries it), plus OUR
        // polling: the worker's 12 ms movement-deadline tick runs the owned
        // Poll cycle on the primary between presents (supersedes the engine's
        // Poll redraw; movement-gated, in-game).
        const DWORD timeout = mousepointer_wait_timeout();
        const DWORD w = WaitForSingleObject(g_presentKick, timeout);

        if (w == WAIT_OBJECT_0) {
            // claim: everything pending at this moment coalesces into this blit.
            // in-flight raised BEFORE queued drops so the fence's
            // (queued || in-flight) condition never shows a gap.
            InterlockedExchange(&g_presentInFlight, 1);
            InterlockedExchange(&g_presentQueued, 0);

            // contention telemetry: the acquire wait for the blocking lock
#ifdef EFPATCH_RENDER_TIMING
            const std::uint64_t lockWaitStart = qpc_now();
#endif
            {
                DDrawLockGuard ddraw_guard(DDrawLockMode::Blocking);
#ifdef EFPATCH_RENDER_TIMING
                const std::uint64_t lockWaitUs =
                    (qpc_now() - lockWaitStart) * 1000000 / qpc_freq();
                ++g_ddrawLockWaits;
                g_ddrawLockWaitLastUs = static_cast<LONG>(lockWaitUs);
                g_ddrawLockWaitTotalUs += lockWaitUs;
                if (lockWaitUs > static_cast<std::uint64_t>(g_ddrawLockWaitMaxUs))
                    g_ddrawLockWaitMaxUs = lockWaitUs;
                if (lockWaitUs > 1000) {
                    ++g_ddrawLockWaitOver1ms;
                    if (g_ddrawLockWaitLogs < 8) {
                        ++g_ddrawLockWaitLogs;
                        char line[128]{};
                        std::snprintf(line, sizeof(line),
                                      "[PA] ddraw lock acquire waited %llu us "
                                      "(over-1ms waits %llu)\r\n",
                                      static_cast<unsigned long long>(lockWaitUs),
                                      static_cast<unsigned long long>(g_ddrawLockWaitOver1ms));
                        presentasync_log(line);
                    }
                }
#endif

                // the wake measurement: the nudge -> the claim
#ifdef EFPATCH_RENDER_TIMING
                g_wakeLastUs = static_cast<LONG>(
                    (qpc_now() - g_nudgeQpc) * 1000000 / qpc_freq());
#endif
#ifdef EFPATCH_RENDER_TIMING
                tracef("[RTT] wrk blit enter\r\n");
                const std::uint64_t start = qpc_now();
#endif
                reinterpret_cast<Fn_DrawSystemPaint>(g_tr_drawSystemPaint)(
                    g_presentSystem, g_presentRectNull ? nullptr : &g_presentRectVal);
                // counts -> MICROSECONDS: (counts * 1000000) / qpc_freq() - the
                // integer form of counts * (1e6 / QPC freq). The old "/ 1000"
                // assumed 1 ns counts; QPC runs at 10 MHz on this machine
                // (100 ns/count), so the reported blit wall was 100x too small -
                // "blit last 0.03 ms" was really ~3 ms (the fence-join waits match).
#ifdef EFPATCH_RENDER_TIMING
                g_presentLastUs = static_cast<LONG>(
                    (qpc_now() - start) * 1000000 / qpc_freq());
#endif
            }
#ifdef EFPATCH_RENDER_TIMING
            tracef("[RTT] wrk blit exit %.3f ms\r\n", g_presentLastUs * 0.001);
#endif
            // idle BEFORE the final signal: a fence waking on done must observe
            // the idle pair (queued == 0, in-flight == 0) or keep waiting
            InterlockedExchange(&g_presentInFlight, 0);
            SetEvent(g_presentDone);
        } else if (w == WAIT_TIMEOUT) {
            // OUR polling: the owned Poll cycle (restore/save/draw on the
            // primary, movement-gated, 12 ms cadence) - the between-frames
            // cursor redraw. Supersedes the engine's Poll redraw branch.
            mousepointer_poll_tick();
        }
    }
}

void ensure_present_thread() {
    if (g_presentThread) return;
    g_presentKick = CreateEvent(nullptr, FALSE, FALSE, nullptr);   // auto-reset
    g_presentDone = CreateEvent(nullptr, FALSE, FALSE, nullptr);   // auto-reset
    if (!g_presentKick || !g_presentDone) return;
    unsigned tid = 0;
    g_presentThread = reinterpret_cast<HANDLE>(_beginthreadex(
        nullptr, 0, present_thread, nullptr, 0, &tid));
}

#ifdef EFPATCH_RENDER_TIMING
// [PRESENT-AUTO] stamp the COMPLETED window with the gate it ran under,
// then flip at the boundary (frame-aligned - the rendertiming report tick
// fires between frames).
const char* auto_tick() {
    if (g_presentAutoWindows <= 0)
        return g_presentAsync ? "on" : "off";
    const char* stamp = g_presentAutoOn ? "on" : "off";
    if (++g_presentAutoCount >= g_presentAutoWindows) {
        g_presentAutoCount = 0;
        g_presentAutoOn = !g_presentAutoOn;
        char line[96]{};
        std::snprintf(line, sizeof(line), "[RT] present auto: -> %s\r\n",
                      g_presentAutoOn ? "on" : "off");
        presentasync_log(line);
    }
    return stamp;
}
#endif

// [FRAME-PHASE] the WM_PAINT handler wall: check_paint + the GetBltStatus
// spin + sound + mouse erase/draw + the panel-tree paint + the present.
// The fence runs at ENTRY, before anything in the handler writes a surface.
int __fastcall RT_WmPaint(RGE_Base_Game* game, void*, HWND wnd, unsigned msg,
                          unsigned wparam, int lparam) {
    join_present("wm paint");
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
    tracef("[RTT] main wm paint enter\r\n");
#endif
    const int result = reinterpret_cast<Fn_WmPaint>(g_tr_wmPaint)(
        game, wnd, msg, wparam, lparam);
#ifdef EFPATCH_RENDER_TIMING
    tracef("[RTT] main wm paint exit %.2f ms\r\n",
           static_cast<double>((qpc_now() - start) * 1000 / qpc_freq()) / 1000.0);
    rendertiming_cm_add(rendertiming::kBucketWmPaint, qpc_now() - start, 1);
#endif
    return result;
}

// [PRESENT-ASYNC] every call to TDrawSystem::Paint is a NUDGE when async is
// on; with async off the vanilla inline blit runs (and is timed). The cursor
// is baked INTO THE FRAME by main (mousepointer.cpp's owned draw pass at the
// handler tail, engine slot) BEFORE the nudge - the blit carries it.
void __fastcall RT_DrawSystemPaint(TDrawSystem* system, void*, tagRECT* rect) {
    if (!present_gate()) {
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t start = qpc_now();
        tracef("[RTT] main present inline enter\r\n");
#endif
        reinterpret_cast<Fn_DrawSystemPaint>(g_tr_drawSystemPaint)(system, rect);
#ifdef EFPATCH_RENDER_TIMING
        tracef("[RTT] main present inline exit %.3f ms\r\n",
               static_cast<double>((qpc_now() - start) * 1000 / qpc_freq()) / 1000.0);
        rendertiming_cm_add(rendertiming::kBucketPresent, qpc_now() - start, 1);
#endif
        return;
    }
    // nudge: copy the rect by value (callers pass stack addresses that
    // dangle), mark queued, signal the worker, return.
    ensure_present_thread();
    if (!g_presentThread)
        return reinterpret_cast<Fn_DrawSystemPaint>(g_tr_drawSystemPaint)(system, rect);
    if (rect) { g_presentRectVal = *rect; g_presentRectNull = false; }
    else      { g_presentRectNull = true; }
    g_presentSystem = system;
#ifdef EFPATCH_RENDER_TIMING
    g_nudgeQpc = qpc_now();
#endif
    InterlockedExchange(&g_presentQueued, 1);
    SetEvent(g_presentKick);
}

// [CURSOR-OWNED] TMousePointer is owned and replaced by mousepointer.cpp:
// every method runs that module's implementations, in the ENGINE'S SLOTS on
// main (erase at handler start, draw at handler tail + on mouse moves in
// menus, Poll's primary cycle on mouse moves in-game). The present worker is
// present-only - the baked cursor rides the blit.

// --- installer ---
bool installHooks() {
    struct HookRow {
        std::uintptr_t target;
        std::size_t stolen;
        void** trampoline_out;
        void* hook;
    };
    const HookRow rows[] = {
        // handle_paint (WM_PAINT handler): sub esp,14h(3) push ebx ebp esi edi(4)
        //                 mov edi,ds:timeGetTime(6) mov esi,ecx(2)
        { kGameWmPaint, 15, &g_tr_wmPaint, reinterpret_cast<void*>(&RT_WmPaint) },
        // TDrawSystem::Paint: sub esp,20h(3) push ebp(1) push esi(1) mov esi,ecx(2) push edi(1)
        { kDrawSystemPaint, 8, &g_tr_drawSystemPaint, reinterpret_cast<void*>(&RT_DrawSystemPaint) },
    };
    constexpr int kHookEntryCount = sizeof(rows) / sizeof(rows[0]);

    int installed = 0;
    for (const HookRow& r : rows) {
        *r.trampoline_out = hooktramp_install(r.target, r.hook, r.stolen);
        if (*r.trampoline_out) ++installed;
    }
    // The cursor overlay hooks (draw/erase/Poll/dtor/setup/Restore) install
    // through mousepointer's own module.
    mousepointer_install_hooks();
    char line[160]{};
    std::snprintf(line, sizeof(line),
                  "[PA] present-async hooks installed: %d/%d (+ mousepointer)\r\n",
                  installed, kHookEntryCount);
    presentasync_log(line);
    return installed == kHookEntryCount;
}

} // namespace

// --- public API ---

// --- writer thread: drains the ring serially, one WriteFile per queued
// message. Independent of the game threads - a hung main thread doesn't
// stall the drain, so the log tail stays usable for deadlock diagnosis.
static unsigned __stdcall log_writer_thread(void*) {
    for (;;) {
        WaitForSingleObject(g_qEvent, INFINITE);
        for (;;) {
            std::size_t len = 0;
            EnterCriticalSection(&g_qCs);
            if (g_ringUsed) {
                std::uint32_t msgLen = 0;
                for (std::size_t i = 0; i < 4; ++i)
                    reinterpret_cast<char*>(&msgLen)[i] = g_ring[(g_ringHead + i) % kRingSize];
                for (std::size_t i = 0; i < msgLen; ++i)
                    g_stage[i] = g_ring[(g_ringHead + 4 + i) % kRingSize];
                g_ringHead = (g_ringHead + 4 + msgLen) % kRingSize;
                g_ringUsed -= 4 + msgLen;
                len = msgLen;
            }
            LeaveCriticalSection(&g_qCs);
            if (!len) break;
            DWORD written = 0;
            WriteFile(g_logFile, g_stage, static_cast<DWORD>(len), &written, nullptr);
            if (g_ringUsed == 0) break;
        }
        if (g_ringDropped != g_dropReported) {
            g_dropReported = g_ringDropped;
            char line[128]{};
            std::snprintf(line, sizeof(line),
                          "[PA] log queue overflow: %llu requests dropped "
                          "(disk slower than production)\r\n",
                          static_cast<unsigned long long>(g_ringDropped));
            DWORD written = 0;
            WriteFile(g_logFile, line, static_cast<DWORD>(std::strlen(line)),
                      &written, nullptr);
        }
    }
}

// Producer side: ODS stays real-time on the calling thread; the file write
// becomes a queued request. Never blocks on disk I/O; overflow drops.
void log_enqueue(const char* message, std::size_t length) {
    OutputDebugStringA(message);
    if (!g_logThread) {   // writer never started: synchronous fallback
        if (g_logFile) {
            DWORD written = 0;
            WriteFile(g_logFile, message, static_cast<DWORD>(length), &written, nullptr);
        }
        return;
    }
    const std::size_t need = length + 4;
    bool queued = false;
    EnterCriticalSection(&g_qCs);
    if (length <= kMaxMessage && g_ringUsed + need <= kRingSize) {
        const std::uint32_t l32 = static_cast<std::uint32_t>(length);
        for (std::size_t i = 0; i < 4; ++i)
            g_ring[(g_ringTail + i) % kRingSize] = reinterpret_cast<const char*>(&l32)[i];
        for (std::size_t i = 0; i < length; ++i)
            g_ring[(g_ringTail + 4 + i) % kRingSize] = message[i];
        g_ringTail = (g_ringTail + need) % kRingSize;
        g_ringUsed += need;
        queued = true;
    } else {
        ++g_ringDropped;
    }
    LeaveCriticalSection(&g_qCs);
    if (queued) SetEvent(g_qEvent);
}

void presentasync_log_open(HMODULE module) {
    InitializeCriticalSectionAndSpinCount(&g_qCs, 400);
    g_qEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);   // auto-reset
    const DWORD length = GetModuleFileNameA(module, g_logPath, MAX_PATH);
    if (!length || length >= MAX_PATH) { g_logPath[0] = '\0'; return; }
    char* name = g_logPath + length;
    while (name != g_logPath && name[-1] != '\\' && name[-1] != '/') --name;
    lstrcpyA(name, "gb-render-timing.log");
    g_logFile = CreateFileA(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_logFile == INVALID_HANDLE_VALUE) g_logFile = nullptr;
    unsigned tid = 0;
    g_logThread = reinterpret_cast<HANDLE>(_beginthreadex(
        nullptr, 0, log_writer_thread, nullptr, 0, &tid));
}

void presentasync_log(const char* message) {
    log_enqueue(message, std::strlen(message));
}

void presentasync_log_ex(const char* message, std::size_t length) {
    log_enqueue(message, length);
}

void init_ddraw_sync() {
    InitializeCriticalSectionAndSpinCount(&g_ddraw_cs, 4000);
}

HDC __fastcall TDrawArea__GetDc_new(TDrawArea* this_, void*, char* caller_name)
{
    HDC result; // eax

    if (this_->DrawSystem && this_->DrawSystem->DrawType == 1)
        return this_->DrawDc;
    if (!this_->DrawSurface)
        return 0;
    result = this_->DrawDc;
    if (!result)
    {
        if (this_->Bits)
        {
            result = 0;
        }
        else
        {
            EnterCriticalSection(&g_ddraw_cs);
            this_->DrawSurface->GetDC(&this_->DrawDc);
            result = this_->DrawDc;
            if (!result)
            {
                LeaveCriticalSection(&g_ddraw_cs);
            }
        }
    }
    return result;
}

void __fastcall TDrawArea__ReleaseDc_new(TDrawArea* this_, void*, char* caller_name)
{
    if (!this_->DrawSystem || this_->DrawSystem->DrawType != 1)
    {
        if (this_->DrawSurface)
        {
            if (this_->DrawDc)
            {
                this_->DrawSurface->ReleaseDC(this_->DrawDc);
                this_->DrawDc = 0;
                LeaveCriticalSection(&g_ddraw_cs);
            }
        }
    }
}

void presentasync_init(HMODULE module) {
    presentasync_log_open(module);

    init_ddraw_sync();

    setHook((void*)0x00472B60, TDrawArea__GetDc_new);
    setHook((void*)0x00472BB0, TDrawArea__ReleaseDc_new);

    char env[16] = {};
    size_t len = 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_PRESENT_ASYNC") && len > 0
        && (_stricmp(env, "1") == 0 || _stricmp(env, "on") == 0)) {
        ensure_present_thread();
        g_presentAsync = true;
    }
    if (installHooks())
        presentasync_log("[PA] present async ready - fence at WM_PAINT entry, "
                         "cursor blits joined\r\n");
    if (g_presentAsync)
        presentasync_log("[PA] present async: on (game-screen present kicked to "
                         "the dedicated thread; fence at WM_PAINT entry; cursor "
                         "blits joined)\r\n");
}

void presentasync_set_present_async(bool on) {
    if (on) ensure_present_thread();
    join_present("present toggle");          // drain before the flip (either direction)
    g_presentAsync = on;
    char line[128]{};
    std::snprintf(line, sizeof(line),
                  "[PA] present async: %s (game-screen full-surface present runs on "
                  "the dedicated thread; fence at WM_PAINT entry; cursor blits "
                  "joined)\r\n", on ? "on" : "off");
    presentasync_log(line);
}

bool presentasync_present_async() { return g_presentAsync; }

int presentasync_write_stats(char* out, int cap) {
    if (!out || cap <= 0) return 0;
    int written = std::snprintf(out, static_cast<size_t>(cap),
                         "present: async %s, queued %ld, in-flight %ld, fence giveups %llu",
                         present_gate() ? "on" : "off",
                         static_cast<long>(g_presentQueued),
                         static_cast<long>(g_presentInFlight),
                         static_cast<unsigned long long>(g_fenceGiveups));
#ifdef EFPATCH_RENDER_TIMING
    if (written > 0 && written < cap) {
        written += std::snprintf(out + written, static_cast<size_t>(cap - written),
                         ", last blit %.3f ms, blit wake %.3f ms",
                         g_presentLastUs * 0.001,
                         g_wakeLastUs * 0.001);
    }
    if (written > 0 && written < cap) {
        const unsigned long waits = static_cast<unsigned long>(g_ddrawLockWaits);
        const std::uint64_t avgUs = waits ? g_ddrawLockWaitTotalUs / waits : 0;
        written += std::snprintf(out + written, static_cast<size_t>(cap - written),
                         ", ddraw lock: waits %lu, last %ld us, avg %llu us, max %llu us, >1ms %llu",
                         waits,
                         static_cast<long>(g_ddrawLockWaitLastUs),
                         static_cast<unsigned long long>(avgUs),
                         static_cast<unsigned long long>(g_ddrawLockWaitMaxUs),
                         static_cast<unsigned long long>(g_ddrawLockWaitOver1ms));
    }
#endif
    return written;
}

int presentasync_write_fence_line(char* out, int cap) {
    if (!out || cap <= 0) return 0;
    int written = std::snprintf(out, static_cast<size_t>(cap),
                         "async %s, queued %ld, in-flight %ld, "
                         "giveups %llu",
                         present_gate() ? "on" : "off",
                         static_cast<long>(g_presentQueued),
                         static_cast<long>(g_presentInFlight),
                         static_cast<unsigned long long>(g_fenceGiveups));
#ifdef EFPATCH_RENDER_TIMING
    if (written > 0 && written < cap) {
        written += std::snprintf(out + written, static_cast<size_t>(cap - written),
                         ", blit last %.3f ms, wake %.3f ms",
                         g_presentLastUs * 0.001,
                         g_wakeLastUs * 0.001);
    }
#endif
    return written;
}

#ifdef EFPATCH_RENDER_TIMING
void presentasync_set_present_auto(int windows_per_phase) {
    g_presentAutoWindows = windows_per_phase < 0 ? 0 : windows_per_phase;
    g_presentAutoCount = 0;
    if (g_presentAutoWindows >= 2)
        g_presentAutoOn = true;   // rotation starts ON
    char line[128]{};
    std::snprintf(line, sizeof(line), "[PA] present auto: %s (%d windows/phase)\r\n",
                  g_presentAutoWindows >= 2 ? "armed" : "off", g_presentAutoWindows);
    presentasync_log(line);
}

int presentasync_present_auto_windows() { return g_presentAutoWindows; }

const char* presentasync_auto_tick() { return auto_tick(); }

void presentasync_set_trace(bool on) {
    g_trace = on;
    char line[96]{};
    std::snprintf(line, sizeof(line), "[PA] rttrace: %s\r\n", on ? "on" : "off");
    presentasync_log(line);
}
#endif
