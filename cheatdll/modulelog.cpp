// modulelog.cpp - shared async per-module debug log core (see modulelog.h).
//
// The ring + serial writer moved from presentasync.cpp (which owned only
// gb-render-timing.log) and generalized to N channels: the frame is now
// [u32 channel slot][u32 length][payload], the writer resolves the target
// HANDLE per frame, and each channel's file stays open for the whole
// session - one WriteFile per line, no per-line CreateFile/CloseHandle.
//
// Production IMPORTANT lines do not run through this core: they go through
// the standard log() (log.h). This file carries the per-module DEBUG
// channels only, opened behind their content gates - and with both gates
// off the whole translation unit compiles to nothing (the entry points are
// inline no-ops in modulelog.h).

#include "stdafx.h"

#if defined(EFPATCH_RENDER_TIMING) || defined(EFPATCH_RENDER_VERIFY)

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <process.h>

#include "modulelog.h"

namespace {

constexpr std::size_t kRingSize = 256 * 1024;    // pending bytes cap
constexpr std::size_t kMaxMessage = 16384 + 8;   // the rendertiming report batch is the largest request
constexpr int kMaxChannels = 12;

ModLogChannel* g_channels[kMaxChannels];
int g_channelCount = 0;

CRITICAL_SECTION g_qCs;                          // guards the ring + counters + registry
HANDLE g_qEvent = nullptr;                       // auto-reset: bytes pending
HANDLE g_logThread = nullptr;
char g_ring[kRingSize];
std::size_t g_ringHead = 0;                      // writer read position
std::size_t g_ringTail = 0;                      // producer write position
std::size_t g_ringUsed = 0;                      // bytes pending
char g_stage[kMaxMessage];                       // dequeue staging buffer
bool g_initDone = false;
volatile LONG g_shutdown = 0;

unsigned __stdcall log_writer_thread(void*);


} // namespace

void modlog_init() {
    if (g_initDone) return;
    InitializeCriticalSectionAndSpinCount(&g_qCs, 400);
    g_qEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);   // auto-reset
    unsigned tid = 0;
    g_logThread = reinterpret_cast<HANDLE>(_beginthreadex(
        nullptr, 0, log_writer_thread, nullptr, 0, &tid));
    g_initDone = true;
}

void modlog_open(ModLogChannel& ch) {
    modlog_init();
    if (ch.slot >= 0) return;                        // already opened
    const HANDLE file = CreateFileA(ch.filename, FILE_APPEND_DATA, FILE_SHARE_READ,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    EnterCriticalSection(&g_qCs);
    if (g_channelCount < kMaxChannels) {
        ch.file = file;
        ch.slot = g_channelCount;
        g_channels[g_channelCount++] = &ch;
    }
    LeaveCriticalSection(&g_qCs);
    if (ch.slot < 0) CloseHandle(file);              // registry full: stay closed
}

void modlog_v(ModLogChannel& ch, const char* fmt, va_list ap) {
    char buf[1024];
    const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
    if (n < 0) return;
    std::size_t length = static_cast<std::size_t>(
        n > static_cast<int>(sizeof(buf) - 1) ? sizeof(buf) - 1 : n);
    // append the line terminator automatically (log() convention); a message
    // that already ends with one (multi-line dump blocks) is written as-is
    if (length < 2 || buf[length - 2] != '\r' || buf[length - 1] != '\n') {
        if (length > sizeof(buf) - 3) length = sizeof(buf) - 3;   // make room
        buf[length++] = '\r';
        buf[length++] = '\n';
        buf[length] = '\0';
    }
    OutputDebugStringA(buf);
    const std::size_t enqueue_len = length;
    if (ch.slot < 0 || !ch.file) {                   // channel closed (gate off / open failed)
        InterlockedIncrement(&ch.dropped);
        return;
    }
    const std::size_t need = enqueue_len + 8;        // [slot][len] + payload
    bool queued = false;
    EnterCriticalSection(&g_qCs);
    if (enqueue_len <= kMaxMessage && g_ringUsed + need <= kRingSize) {
        const std::uint32_t slot32 = static_cast<std::uint32_t>(ch.slot);
        const std::uint32_t len32 = static_cast<std::uint32_t>(enqueue_len);
        for (std::size_t i = 0; i < 4; ++i)
            g_ring[(g_ringTail + i) % kRingSize] = reinterpret_cast<const char*>(&slot32)[i];
        for (std::size_t i = 0; i < 4; ++i)
            g_ring[(g_ringTail + 4 + i) % kRingSize] = reinterpret_cast<const char*>(&len32)[i];
        for (std::size_t i = 0; i < enqueue_len; ++i)
            g_ring[(g_ringTail + 8 + i) % kRingSize] = buf[i];
        g_ringTail = (g_ringTail + need) % kRingSize;
        g_ringUsed += need;
        queued = true;
    } else {
        InterlockedIncrement(&ch.dropped);
    }
    LeaveCriticalSection(&g_qCs);
    if (queued) SetEvent(g_qEvent);
}

void modlog(ModLogChannel& ch, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    modlog_v(ch, fmt, ap);
    va_end(ap);
}

void modlog_close_all() {
    if (!g_initDone) return;
    InterlockedExchange(&g_shutdown, 1);
    SetEvent(g_qEvent);
    if (g_logThread) {
        // bounded wait: a hard-kill path (crash) must not hang the unload on
        // a stalled disk write; past the cap the handles leak deliberately
        // (the process is going away anyway)
        WaitForSingleObject(g_logThread, 2000);
        CloseHandle(g_logThread);
        g_logThread = nullptr;
    }
    EnterCriticalSection(&g_qCs);
    for (int i = 0; i < g_channelCount; ++i) {
        ModLogChannel* ch = g_channels[i];
        if (ch->file && ch->file != INVALID_HANDLE_VALUE) CloseHandle(ch->file);
        ch->file = nullptr;
    }
    LeaveCriticalSection(&g_qCs);
}

namespace {

// One writer thread for ALL channels: drains the ring serially, one
// WriteFile per line against the channel's persistent handle. Independent
// of the game threads - a hung main thread doesn't stall the drain, so the
// log tail stays usable for deadlock diagnosis.
unsigned __stdcall log_writer_thread(void*) {
    for (;;) {
        WaitForSingleObject(g_qEvent, INFINITE);
        for (;;) {
            std::size_t len = 0;
            int slot = -1;
            EnterCriticalSection(&g_qCs);
            if (g_ringUsed) {
                std::uint32_t slot32 = 0;
                std::uint32_t msgLen = 0;
                for (std::size_t i = 0; i < 4; ++i)
                    reinterpret_cast<char*>(&slot32)[i] = g_ring[(g_ringHead + i) % kRingSize];
                for (std::size_t i = 0; i < 4; ++i)
                    reinterpret_cast<char*>(&msgLen)[i] = g_ring[(g_ringHead + 4 + i) % kRingSize];
                for (std::size_t i = 0; i < msgLen; ++i)
                    g_stage[i] = g_ring[(g_ringHead + 8 + i) % kRingSize];
                g_ringHead = (g_ringHead + 8 + msgLen) % kRingSize;
                g_ringUsed -= 8 + msgLen;
                slot = static_cast<int>(slot32);
                len = msgLen;
            }
            LeaveCriticalSection(&g_qCs);
            if (!len) break;
            if (slot >= 0 && slot < g_channelCount) {
                ModLogChannel* ch = g_channels[slot];
                if (ch->file && ch->file != INVALID_HANDLE_VALUE) {
                    DWORD written = 0;
                    WriteFile(ch->file, g_stage, static_cast<DWORD>(len), &written, nullptr);
                }
            }
            if (g_ringUsed == 0) break;
        }
        // per-channel overflow report (once per drain epoch), into the
        // channel file itself - the producers never touch the disk
        for (int i = 0; i < g_channelCount; ++i) {
            ModLogChannel* ch = g_channels[i];
            const LONG dropped = InterlockedExchange(&ch->dropped, 0);
            if (dropped > 0 && ch->file && ch->file != INVALID_HANDLE_VALUE) {
                char line[160];
                const int n = std::snprintf(line, sizeof(line),
                                            "[MODLOG] %s: queue overflow - %lu requests dropped "
                                            "(disk slower than production)\r\n",
                                            ch->filename,
                                            static_cast<unsigned long>(dropped));
                if (n > 0) {
                    DWORD written = 0;
                    WriteFile(ch->file, line, static_cast<DWORD>(n), &written, nullptr);
                }
            }
        }
        if (g_shutdown && g_ringUsed == 0) break;
    }
    return 0;
}

} // namespace
#endif   // the module log compiles out of production
