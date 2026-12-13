// bandpool — see bandpool.h. The pool is the zoom.cpp present-threading
// machinery (semaphore-kick, atomic band grab, main-as-last-worker join)
// extracted verbatim and generalized with a job callback. Lives for the
// process lifetime (the DLL is never unloaded); teardown is process exit.

#include "stdafx.h"

#include <Windows.h>
#include <process.h>

#include "bandpool.h"

namespace bandpool {

struct Pool {
    HANDLE kick_sem = NULL;      // one count releases one parked worker
    HANDLE done_event = NULL;    // auto-reset join barrier
    HANDLE handles[kMaxWorkers] = {};
    int count = 0;
    bool started = false;
    // the current job (published by run_parallel; frame consumers are
    // sequential within a frame, so one current job is safe)
    Job job = {};
    volatile LONG next_band = 0; // atomic band grab, counts down from bands
    volatile LONG remaining = 0; // join barrier: one decrement per participant
};

Pool g_pool;

// Pool-worker slot identity (see this_thread_slot in bandpool.h).
thread_local int t_slot = -1;

int this_thread_slot()
{
    return t_slot;
}

static unsigned int __stdcall worker_thread(void* arg)
{
    t_slot = static_cast<int>(reinterpret_cast<uintptr_t>(arg));
    for (;;) {
        if (WaitForSingleObject(g_pool.kick_sem, INFINITE) != WAIT_OBJECT_0)
            return 0;
        for (;;) {
            const LONG b = InterlockedDecrement(&g_pool.next_band) - 1;
            if (b < 0) break;
            g_pool.job.band_fn(g_pool.job.user, static_cast<int>(b));
        }
        if (InterlockedDecrement(&g_pool.remaining) == 0)
            SetEvent(g_pool.done_event);
    }
}

int ensure_workers(int target)
{
    if (g_pool.started) return g_pool.count;
    g_pool.started = true;
    g_pool.kick_sem = CreateSemaphore(NULL, 0, kMaxWorkers, NULL);
    g_pool.done_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!g_pool.kick_sem || !g_pool.done_event) return 0;
    while (g_pool.count < target && g_pool.count < kMaxWorkers) {
        HANDLE h = reinterpret_cast<HANDLE>(_beginthreadex(
            NULL, 0, worker_thread,
            reinterpret_cast<void*>(static_cast<uintptr_t>(g_pool.count)),
            0, nullptr));
        if (!h) break;
        g_pool.handles[g_pool.count++] = h;
    }
    return g_pool.count;
}

int worker_count()
{
    return g_pool.count;
}

void run_parallel(const Job& job)
{
    if (job.bands <= 0) return;
    if (job.bands == 1 || g_pool.count == 0) {
        for (int b = 0; b < job.bands; ++b)
            job.band_fn(job.user, b);
        return;
    }
    g_pool.job = job;
    // counts down THROUGH the terminating empty grab (band indices run
    // bands-1 .. 0, then one decrement returns 0 -> b = -1 ends the loop)
    // — the zoom original's nextBand = bands + 1; setting it to bands here
    // silently dropped band 0 / cut rows (the 13.12 zoom regression)
    g_pool.next_band = job.bands + 1;
    g_pool.remaining = job.bands;      // one decrement per participant
    ResetEvent(g_pool.done_event);
    ReleaseSemaphore(g_pool.kick_sem, g_pool.count, NULL);
    for (;;) {
        const LONG b = InterlockedDecrement(&g_pool.next_band) - 1;
        if (b < 0) break;
        job.band_fn(job.user, static_cast<int>(b));
    }
    if (InterlockedDecrement(&g_pool.remaining) == 0)
        SetEvent(g_pool.done_event);
    WaitForSingleObject(g_pool.done_event, INFINITE);
}

} // namespace bandpool
