#pragma once

// [MODULE-LOG] shared async per-module debug log core.
//
// One writer thread for ALL module channels (the ring + drain loop moved
// verbatim from presentasync.cpp, generalized to N channels). Producers
// format + enqueue and return - never a blocking or per-line file open on
// the render/frame threads (the per-line CreateFileA/WriteFile/CloseHandle
// rounds cost ~60 ms per report window late-session; this core is the
// module-wide version of that fix).
//
// Channels are the per-module DEBUG files (gb-*.log, created in the
// process working directory).
// A channel exists only when its content gate is active:
//   - EFPATCH_RENDER_TIMING - measurement-layer channels
//   - EFPATCH_RENDER_VERIFY - A/B verification channels
//   - both, for the MT/analysis channels that carry both kinds of rows
//
// PRODUCTION BUILDS COMPILE ALL OF THIS OUT: when both gates are undefined
// every entry point below is an inline no-op and modulelog.cpp compiles to
// an empty translation unit - no writer thread, no ring, no file handles,
// no channel objects. Only production-important lines exist there, and
// they go through log() (log.h), NEVER through here.
//
// FIFO enqueue order == write order; a hung producer cannot stall the
// writer, so a log tail stays usable for deadlock diagnosis. Overflow
// (disk slower than production) DROPS the request and counts it - logging
// must never stall the frame.

#include <Windows.h>
#include <cstdarg>

struct ModLogChannel {
    const char* filename;   // created in the process working directory
    HANDLE      file;       // opened by modlog_open; INVALID_HANDLE_VALUE = closed
    int         slot;       // writer registry slot (-1 until opened)
    volatile LONG dropped;  // requests dropped (ring full / channel closed)
};

#if defined(EFPATCH_RENDER_TIMING) || defined(EFPATCH_RENDER_VERIFY)

// Starts the shared writer thread. Idempotent; also called lazily by
// modlog_open.
void modlog_init();

// Opens the channel's file in the process working directory
// (FILE_APPEND_DATA, kept open for the session). Call once from the
// module's initializeX.
void modlog_open(ModLogChannel& ch);

// Format + enqueue (variadic, like log()). modlog() APPENDS THE LINE
// TERMINATOR automatically (a "\r\n" is added unless the formatted message
// already ends with one, so multi-line dumps stay as written) - call-site
// formats must not embed the terminator themselves. Never blocks; drops on
// a closed channel or a full ring (counted). OutputDebugStringA stays
// real-time on the caller.
void modlog(ModLogChannel& ch, const char* fmt, ...);
void modlog_v(ModLogChannel& ch, const char* fmt, va_list ap);

// Flush + stop the writer (bounded wait). Call from the DLL detach path;
// a hard process kill loses the ring tail, same as before.
void modlog_close_all();

#else   // production: both gates undefined - everything below is a no-op

inline void modlog_init() {}
inline void modlog_open(ModLogChannel&) {}
inline void modlog(ModLogChannel&, const char*, ...) {}
inline void modlog_v(ModLogChannel&, const char*, va_list) {}
inline void modlog_close_all() {}

#endif   // defined(EFPATCH_RENDER_TIMING) || defined(EFPATCH_RENDER_VERIFY)
