// bandpool — see bandpool.h. The pool is the zoom.cpp present-threading
// machinery (semaphore-kick, atomic band grab, main-as-last-worker join)
// extracted verbatim and generalized with a job callback. Lives for the
// process lifetime (the DLL is never unloaded); teardown is process exit.

#include "stdafx.h"

#include <Windows.h>
#include <cstdio>
#include <process.h>

#include "bandpool.h"

namespace bandpool {

struct Pool {
    HANDLE kick_sem = NULL;      // one count releases one parked worker
    HANDLE done_event = NULL;    // auto-reset join barrier
    HANDLE handles[kMaxWorkers] = {};
    int count = 0;
    int active = 0;              // [POOL-AUTO] gate: workers released per job
                                 // (= worker_count(); <= count). Set to count
                                 // by ensure_workers when unmanaged.
    __declspec(align(64)) volatile LONG wakes_last = 0; // [POOL-AUTO] workers actually woken by the
                                  // last job (observability: released vs woken)
    int released_last = 0;       // counts released for the last job
    bool started = false;
    // the current job (published by run_parallel; frame consumers are
    // sequential within a frame, so one current job is safe)
    Job job = {};
    // hot lines: every participant hits next_band on every band grab and
    // remaining on every join decrement (and wakes_last at kick) — each owns
    // a full cache line so none of them false-share each other or the
    // per-frame job write above
    __declspec(align(64)) volatile LONG next_band = 0; // atomic band grab, counts down from bands
    __declspec(align(64)) volatile LONG remaining = 0; // join barrier: one decrement per participant
};

Pool g_pool;

// [POOL-AUTO] sweep state: flips the active worker count to a random pick
// from [2..count] every N rendertiming windows (see bandpool.h). While armed,
// the rotating count overrides the manual gate; the pool is force-grown to
// kMaxWorkers at arm time so the whole range is covered even if the startup
// target was lower.
int  g_sweepWindows = 0;
int  g_sweepCount = 0;
int  g_sweepN = 2;
// per-session sweep PRNG (xorshift32): rand()/srand() would reseed the CRT's
// process-wide state under /MD and is not thread-safe
static unsigned long g_sweepRng = 0;

// Pool-worker slot identity (see this_thread_slot in bandpool.h). A classic
// TlsAlloc index instead of thread_local: native TLS (__declspec(thread)) is
// unreliable for load-late injected DLLs on XP. The DLL is never unloaded, so
// the index lives for the process lifetime and is never freed.
static DWORD g_slotTls = TLS_OUT_OF_INDEXES;

// race-safe single allocation: this_thread_slot may be hit from any thread
static DWORD slot_tls_index()
{
    if (g_slotTls != TLS_OUT_OF_INDEXES) return g_slotTls;
    const DWORD idx = TlsAlloc();
    if (idx == TLS_OUT_OF_INDEXES) return TLS_OUT_OF_INDEXES;
    const DWORD existing = static_cast<DWORD>(InterlockedCompareExchange(
        reinterpret_cast<volatile LONG*>(&g_slotTls), static_cast<LONG>(idx),
        static_cast<LONG>(TLS_OUT_OF_INDEXES)));
    if (existing != TLS_OUT_OF_INDEXES) {
        TlsFree(idx);                  // lost the race; keep the winner
        return existing;
    }
    return idx;
}

int this_thread_slot()
{
    if (g_slotTls == TLS_OUT_OF_INDEXES) return -1;
    // stored as slot+1 so NULL (never-set) stays unambiguous; reads as -1 on
    // the main thread and every foreign thread
    return static_cast<int>(reinterpret_cast<intptr_t>(TlsGetValue(g_slotTls))) - 1;
}

// one shared copy of the zoom-present grab loop (the worker and caller used
// to carry verbatim copies that once diverged — the band-0 / 13.12 zoom
// regression — so they must not exist separately): atomically grab the next
// band until exhausted. Indices run bands-1 .. 0, then one decrement returns
// 0 -> b = -1 ends the loop.
static void grab_bands(const Job& j)
{
    for (;;) {
        const LONG b = InterlockedDecrement(&g_pool.next_band) - 1;
        if (b < 0) break;
        j.band_fn(j.user, static_cast<int>(b));
    }
}

// join barrier: one decrement per participant; the last one releases the
// caller's wait (the caller skips its own wait when it is last — run_parallel)
static void join_decrement()
{
    if (InterlockedDecrement(&g_pool.remaining) == 0)
        SetEvent(g_pool.done_event);
}

static unsigned int __stdcall worker_thread(void* arg)
{
    const int slot = static_cast<int>(reinterpret_cast<uintptr_t>(arg));
    const DWORD tls = slot_tls_index();
    if (tls != TLS_OUT_OF_INDEXES)
        TlsSetValue(tls, reinterpret_cast<LPVOID>(static_cast<intptr_t>(slot) + 1));
    for (;;) {
        if (WaitForSingleObject(g_pool.kick_sem, INFINITE) != WAIT_OBJECT_0) {
            // a valid handle's infinite wait does not fail; retry slowly
            // rather than exit — a silently vanished worker strands released
            // semaphore counts and skews the join
            Sleep(1000);
            continue;
        }
        InterlockedIncrement(&g_pool.wakes_last);   // [POOL-AUTO] observability
        // snapshot the job: band_fn could legally scribble globals, so reading
        // g_pool.job inside the loop would re-load it (off the contended
        // lines) after every band
        const Job j = g_pool.job;
        grab_bands(j);
        join_decrement();
    }
}

int ensure_workers(int target)
{
    if (target < 1) target = 1;
    if (target > kMaxWorkers) target = kMaxWorkers;
    if (!g_pool.started) {
        // all-or-nothing: this used to set started before validating, so a
        // partial Create failure leaked the surviving handle and locked out
        // every retry; later calls then spawned workers against the NULL
        // semaphore, which died instantly on WAIT_FAILED
        HANDLE sem = CreateSemaphore(NULL, 0, kMaxWorkers, NULL);
        HANDLE ev = CreateEvent(NULL, FALSE, FALSE, NULL);
        if (!sem || !ev) {
            if (sem) CloseHandle(sem);
            if (ev) CloseHandle(ev);
            return 0;
        }
        g_pool.kick_sem = sem;
        g_pool.done_event = ev;
        g_pool.started = true;
    }
    // grow an already-started pool on demand ([POOL-AUTO] sweeps need the
    // full 2..kMaxWorkers range even if the startup target was lower)
    while (g_pool.count < target && g_pool.count < kMaxWorkers) {
        HANDLE h = reinterpret_cast<HANDLE>(_beginthreadex(
            NULL, 0, worker_thread,
            reinterpret_cast<void*>(static_cast<uintptr_t>(g_pool.count)),
            0, nullptr));
        if (!h) break;
        g_pool.handles[g_pool.count++] = h;
    }
    if (g_pool.active <= 0 || g_pool.active > g_pool.count) g_pool.active = g_pool.count;
    return g_pool.count;
}

int worker_count()
{
    // the ACTIVE gate (POOL-AUTO): every consumer computes its band split
    // from this, so the sweep applies to all of them consistently
    return g_pool.active;
}

void set_active_workers(int n)
{
    if (n < 1) n = 1;
    if (n > kMaxWorkers) n = kMaxWorkers;
    if (n > g_pool.count) ensure_workers(n);
    if (n > g_pool.count) n = g_pool.count;
    g_pool.active = n;
}

int total_workers() { return g_pool.count; }
int released_last() { return g_pool.released_last; }
int woken_last() { return static_cast<int>(g_pool.wakes_last); }

void set_sweep(int windows_per_count)
{
    g_sweepWindows = windows_per_count < 0 ? 0 : windows_per_count;
    g_sweepCount = 0;
    if (g_sweepWindows >= 2) {
        g_sweepN = 2;                      // rotation starts at 2
        ensure_workers(kMaxWorkers);       // force-grow so every rung exists
        if (g_sweepN > g_pool.count) g_sweepN = g_pool.count;
        g_pool.active = g_sweepN;          // the FIRST window runs at 2
    }
}

int sweep_windows_per_phase() { return g_sweepWindows; }

const char* sweep_window_tick()
{
    // stamp the COMPLETED window with the count it ran under, then pick the
    // NEXT count AT RANDOM from [2..count] and apply it to the gate. Random
    // order (instead of +1 cycling) rules out aliasing: on 16-LP systems the
    // sequential 2..N cycle is ~30 s, exactly the period of common
    // background activity, which phase-locks onto one rung and biases its
    // population (the w6 dip candidate). Random keeps every flip a fresh
    // sample and decorrelates the counts from any periodic external work.
    static char stamp[8];
    const int hi = g_pool.count;
    if (g_sweepWindows <= 0) {
        snprintf(stamp, sizeof(stamp), "w%d", g_pool.active);
        return stamp;
    }
    if (hi < 2) {
        // pool fell below the sweep floor (thread spawn shortfall): stamp
        // reality and hold the rotation instead of picking a rung above the
        // parked worker count (that used to mis-release counts)
        snprintf(stamp, sizeof(stamp), "w%d", g_pool.active);
        return stamp;
    }
    snprintf(stamp, sizeof(stamp), "w%d", g_sweepN);
    if (++g_sweepCount >= g_sweepWindows) {
        g_sweepCount = 0;
        int next;
        do {
            if (g_sweepRng == 0) g_sweepRng = GetTickCount() | 1u;   // per-session sequence
            g_sweepRng ^= g_sweepRng << 13;
            g_sweepRng ^= g_sweepRng >> 17;
            g_sweepRng ^= g_sweepRng << 5;
            next = 2 + static_cast<int>(g_sweepRng % static_cast<unsigned long>(hi - 1));
        } while (next == g_sweepN && hi > 2);
        g_sweepN = next;
        g_pool.active = g_sweepN;          // the NEXT window runs at the new count
    }
    return stamp;
}

void run_parallel(const Job& job)
{
    if (job.bands <= 0) return;
    if (job.bands == 1 || g_pool.count == 0) {
        for (int b = 0; b < job.bands; ++b)
            job.band_fn(job.user, b);
        return;
    }
    // nested fork-join would corrupt the single job slot — run inline instead
    static volatile LONG g_inJob = 0;
    if (InterlockedCompareExchange(&g_inJob, 1, 0) != 0) {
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
    // the join barrier counts PARTICIPANTS — the released workers plus the
    // caller — not bands. The two coincide only because every consumer
    // happens to pass worker_count()+1; seeding it from bands stalled the
    // join forever on any skew (bands exceeding workers, gate changed
    // mid-frame, spawn shortfall). min() guards against active > count;
    // with this, any band count >= 1 is legal — the atomic grab distributes
    // the surplus.
    const int released = g_pool.active < g_pool.count ? g_pool.active : g_pool.count;
    g_pool.remaining = released + 1;
    g_pool.wakes_last = 0;
    g_pool.released_last = released;
    ReleaseSemaphore(g_pool.kick_sem, released, NULL);   // [POOL-AUTO] the active gate
    grab_bands(job);
    // the caller's join, split from the worker's (join_decrement): when the
    // caller is not last, some participant saw remaining == 0 and set the
    // auto-reset event — wait and consume it; when the caller IS last, nobody
    // waits, so skip the SetEvent + Wait syscall pair entirely. No ResetEvent
    // at publish: exactly one participant sees remaining == 0 per job and
    // every Set is consumed by exactly one wait, so the event is always clear
    // when a job starts.
    if (InterlockedDecrement(&g_pool.remaining) != 0)
        WaitForSingleObject(g_pool.done_event, INFINITE);
    g_inJob = 0;
}

} // namespace bandpool
