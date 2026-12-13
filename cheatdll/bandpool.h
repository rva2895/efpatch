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

struct Job {
    void (*band_fn)(void* user, int band);   // disjoint work for one band
    void* user;                              // per-frame shared context
    int bands;                               // band count (>= 1)
};

// Spawns the persistent worker pool once (idempotent). target = desired
// worker count; capped internally. Returns the number of workers running
// (0 = pool unavailable, run_parallel degrades to sequential).
int ensure_workers(int target);
int worker_count();

// Fork-join: kicks the parked workers, the calling thread grabs bands too,
// joins, returns. Single-threaded fallback when the pool never started.
void run_parallel(const Job& job);

} // namespace bandpool
