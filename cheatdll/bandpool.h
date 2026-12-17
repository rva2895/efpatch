#pragma once

// bandpool — the shared persistent worker pool for band-parallel rendering,
// extracted from zoom.cpp's present threading (the docs' "zoom.cpp pattern")
// so every band-parallel consumer shares one pool instead of duplicating the
// machinery. Consumers run sequentially within a frame (zoom present, the
// stage-6 compose, later the P1 sprite bands), so a single current job is
// safe; workers sit parked on a semaphore between frames.
//
// Contract — identical to the zoom present's original kick/join, with the
// calling thread participating as the last worker:
//   run_parallel publishes the job, releases one semaphore count per worker,
//   and every participant (workers + the caller) grabs bands atomically via
//   InterlockedDecrement until exhausted, then counts the join barrier down;
//   the last one signals the auto-reset event the caller waits on. Bands are
//   handed out from the top, so band indices are grabbed in reverse — band
//   work must be disjoint, order irrelevant.
//
// Failure degrades gracefully: if the pool cannot start, run_parallel runs
// all bands sequentially on the calling thread.

#include <cstdint>

namespace bandpool {

constexpr int kMaxWorkers = 12;  // pool cap (raised from 8 for the POOL-AUTO sweep - 16-LP system, stage8 MT still improved at 8)

struct Job {
    void (*band_fn)(void* user, int band);   // disjoint work for one band
    void* user;                              // per-frame shared context
    int bands;                               // band count (>= 1)
};

// Pool-worker identity for the instrumented paths. Returns the calling
// thread's worker slot (0..count-1) inside a pool worker thread, -1 on the
// main thread and every foreign thread. Backed by a classic TlsAlloc index
// (thread_local is unusable on XP). Timing accumulators keyed by this
// slot (rendertiming buckets, slpblit path timing) stay race-free when band
// workers execute instrumented code: each worker writes its own row, and the
// consumer merges the rows at report time (all workers are parked between
// frames by the join barrier, so the merge on the render thread is safe).
int this_thread_slot();

// Spawns the persistent worker pool once (idempotent). target = desired
// worker count; capped internally. Returns the number of workers running
// (0 = pool unavailable, run_parallel degrades to sequential).
int ensure_workers(int target);
int worker_count();

// Fork-join: kicks the parked workers, the calling thread grabs bands too,
// joins, returns. Single-threaded fallback when the pool never started.
// Any band count >= 1 is legal: bands may exceed the participant count (the
// atomic grab distributes the surplus) — the join barrier is participant-
// counted. Config APIs (set_sweep, set_active_workers) are game-thread-only.
void run_parallel(const Job& job);

// [POOL-AUTO] active-worker gate + sweep. worker_count() returns the ACTIVE
// worker count (every consumer computes its band split from it, so the gate
// applies to P1 bands, compose bands and the zoom present alike). The pool
// itself grows on demand up to kMaxWorkers; threads beyond the active count
// stay parked on the semaphore during jobs.
void set_active_workers(int n);          // clamp [1, spawned]; spawns up to n
int total_workers();                     // threads actually spawned
int released_last();                     // counts released for the last job
int woken_last();                        // workers actually woken by the last job
                                         // (== released_last when the gate is
                                         // honored; > released = semaphore
                                         // residual counts)
void set_sweep(int windows_per_count);   // 0 = off; N >= 2 arms random picks from [2..count]
int sweep_windows_per_phase();
const char* sweep_window_tick();         // stamp of the COMPLETED window, then picks the
                                         // next count at random

} // namespace bandpool
