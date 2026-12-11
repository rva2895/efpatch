#include "stdafx.h"

#include <Windows.h>
#include <windowsx.h>
#include <process.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "zoom.h"
#include "palfile.h"
#include "fog.h"

// palette.cpp — popcount over GetProcessAffinityMask: processors available to
// this process, which decides the present threading mode.
unsigned int getAffinityCount();

#pragma comment(lib, "user32.lib")

namespace {

// Addresses for the supported x2 executable.
constexpr std::uintptr_t kDrawViewCall = 0x0060BC64;
// RGE_Main_View::draw's call to RGE_View::draw (00618DF5): the entry of every
// rendered main-view frame, in gameplay and the editor alike. The engine only
// reaches it while alt_render_area and use_alt_render_area are set - exactly
// when the alt frame is active - and at that point nothing has locked or
// composed a surface yet, so the per-frame zoom settle and the deferred
// relocations land here and compose cleanly into the frame that follows.
// Relocating inside frame composition flickers; the message pump is not a
// carrier either (it runs once per message, and the editor's blocking
// GetMessage loop never reaches the PeekMessageA site).
constexpr std::uintptr_t kMainViewDrawCall = 0x00618DF5;
// The scroll-drag cursor reel-back: RGE_View::handle_scroll_view and
// RGE_View::end_scroll_view pin the OS cursor back to the mouse_down anchor
// (ClientToScreen through the render-area window, then SetCursorPos) whenever
// the drag wanders past the tolerance or ends — the wall-placement drag
// (scroll_action 3/9) rides these constantly. While the alt frame is active,
// mouse_down_x/y hold crop-space coordinates (CallZoomedViewMouse re-syncs
// them after the down, start_scroll_view stores the mapped dispatch
// coordinates), so the vanilla conversion pins the cursor off the viewport.
// All four call sites (each a 6-byte call ds:SetCursorPos) get the same
// transcription: un-map the anchor and redo the conversion.
constexpr std::uintptr_t kCursorSnapSites[] = {
    0x006122B5,   // handle_scroll_view: edge-scroll reel-back
    0x006123E7,   // handle_scroll_view: pan reel-back
    0x00612585,   // handle_scroll_view: placement-drag reel-back (wall build)
    0x006127CD,   // end_scroll_view: release snap-back
};
// RGE_Base_Game::get_mouse_pos (00428700) call sites are split by consumer:
// the world-space ones (TRIBE_Main_View::draw_object_outline,
// RGE_View::draw_object_outline, RGE_View::draw_paint_brush) are redirected to
// the zoom-aware transcription, while the UI hover consumer
// (TRIBE_Screen_Game::handle_mouse_pointing_at) keeps the raw transcription.
constexpr std::uintptr_t kPointingAtGetMousePosCall = 0x00500813;
constexpr std::uintptr_t kTribeOutlineGetMousePosCall = 0x005FBE9B;
constexpr std::uintptr_t kViewOutlineGetMousePosCall = 0x0060C149;
constexpr std::uintptr_t kPaintBrushGetMousePosCall = 0x0060CAFE;
// RGE_View::Get_Cursor_Position; replaced with a zoom-aware implementation.
constexpr std::uintptr_t kGetCursorPosition = 0x00610D80;
// The TRIBE_Main_View vftable (from the constructor's vfptr store): the copy
// source for our own table...
constexpr std::uintptr_t kTribeMainViewVftable = 0x6691A4;
// ...and the immediate of `mov dword ptr [esi], 0x6691A4` inside
// TRIBE_Main_View::TRIBE_Main_View (C7 06 A4 91 66 00), which gets patched to
// store our table instead. The table itself is 83 slots (from the IDA
// initializer).
constexpr std::uintptr_t kTribeMainViewVftableStore = 0x5FA8FA;
constexpr int kViewVtableSlots = 83;
// RGE_Diamond_Map::draw_view_rect; minimap viewport rect, replaced with a zoom-aware transcription.
constexpr std::uintptr_t kDrawViewRect = 0x00456F90;
// Zoom range, in 16.16 fixed point.
constexpr std::uint32_t kScaleOne = 1u << 16;
constexpr DWORD kZoomTransitionMilliseconds = 180;
// Zoom ladder, in level order: every rung is an exact 16.16 value and every
// step is a ratio of small integers, (k+1)/k — so the nearest-neighbor
// pattern period stays short (<= 8 destination pixels) on every rung (long
// periods are what made the old 1.25-geometric ladder shimmer and wobble).
// 0.5x and 4x are rungs, not snaps; the anchors 0.5x / 1x / 1.5x / 2x all
// sit exactly.
constexpr std::uint32_t kZoomLadder[] = {
    32768,   // -3: 0.50x
    40960,   // -2: 0.625x
    49152,   // -1: 0.75x
    65536,   //  0: 1.00x
    81920,   // +1: 1.25x
    98304,   // +2: 1.50x
    131072,  // +3: 2.00x
    163840,  // +4: 2.50x
    196608,  // +5: 3.00x
    262144,  // +6: 4.00x
};
constexpr int kZoomLevelMin = -3;
constexpr int kZoomLevelMax = 6;
constexpr int kZoomLevelOne = 3;   // table index of the 1x rung
static_assert(kZoomLevelOne + kZoomLevelMin == 0, "ladder must start at the min rung");
static_assert(kZoomLevelMax - kZoomLevelMin + 1 == sizeof(kZoomLadder) / sizeof(kZoomLadder[0]),
              "ladder bounds must cover the table");
static_assert(kZoomLadder[kZoomLevelOne] == kScaleOne, "the 1x rung must be exact");

std::uint32_t g_targetScale = kScaleOne;
// Ladder level behind g_targetScale (0 = 1x); the scale is recomputed from the
// level, never chained off the previous scale.
int g_zoomLevel = 0;
std::uint32_t g_transitionStartScale = kScaleOne;
DWORD g_transitionStartTime = 0;
// Set while a scale transition runs; once CurrentScale() reaches the target,
// the relocated viewport shrinks back to the target extent.
bool g_settlePending = false;

int g_viewWidth;
int g_viewHeight;

char g_logPath[MAX_PATH]{};
// Sub-1x viewport extension state: the main view relocates to an enlarged rect and
// renders into a system-memory alt surface; the present resamples it into the
// visible viewport.
bool g_altActive = false;
TDrawArea* g_altArea = nullptr;
TDrawArea* g_screenArea = nullptr;
LONG g_viewportX = 0;
LONG g_viewportY = 0;
LONG g_viewportW = 0;
LONG g_viewportH = 0;
// Set when the engine assigns the main view a new rect while the alt frame is
// active (window resize, editor layout change): the assigned rect is captured
// as the vanilla viewport at once, and the zoom relocation is deferred to the
// frame-entry tick. Applying it inside the layout burst pollutes the math —
// handle_size walks children twice, the editor adds position_panels between
// walks, and panels parented to the view are laid out from the view's rect, so
// the zoomed extent would leak into that math and the rects coming back
// through the layout hook would be captured as "vanilla".
bool g_relayoutPending = false;
// Screen-x -> crop-relative-x remap table for the present: the mapping is
// row-invariant, so it is built once per scale instead of per pixel.
std::vector<std::uint16_t> g_presentColLut;
// Per-column B1 operation, decided once at LUT build time so the row loops
// never test fractions again: 0 = nearest sample at x0, 1 = plain next pixel
// (x0 + 1), 2 = 50/50 blend of the pair through the half-mix table.
struct PresentColOp {
    std::uint16_t x0;
    std::uint8_t op;
    std::uint8_t pad;
};
std::vector<PresentColOp> g_presentColOps;
bool g_presentColAnyMix = false;   // no blend column exists at this scale
// Horizontally processed source rows are cached per band in the present
// threading block below (two slots per band: a source row consumed as top on
// one output row and as bottom on the next is mixed once per band instead of
// once per consumer; tags reset every frame — the alt content changes beneath
// them).
std::uint32_t g_presentColLutScale = 0;
LONG g_presentColLutAltW = 0;

// Stage 1 instrumentation: per-frame present cost, reported periodically
// through Log while zoomed. Prices the NN baseline and, later, the blend
// paths — measured, not guessed.
struct QpcClock {
    double ms_per_count;
    std::uint64_t report_interval;   // report window, in counts (500 ms)
    QpcClock() {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        ms_per_count = 1000.0 / static_cast<double>(f.QuadPart);
        report_interval = static_cast<std::uint64_t>(f.QuadPart) / 2;
    }
};
const QpcClock g_qpcClock;
std::uint64_t QpcNow() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<std::uint64_t>(c.QuadPart);
}
std::uint64_t g_presentCycles = 0;       // accumulated copy-section cycles
std::uint32_t g_presentFrames = 0;       // frames since the last report
std::uint64_t g_presentMaxCycles = 0;    // slowest frame since the last report
std::uint64_t g_presentReportTick = 0;   // QPC of the last report (0 = arm first window)
std::uint64_t g_presentHorizCycles = 0;  // horizontal op pass, per report window
std::uint64_t g_presentBlendCycles = 0;  // vertical blend rows, per report window
std::uint64_t g_presentMinifyCycles = 0; // minification area filter, per report window

// Stage 2: palette-blending state. The present resamples palette INDICES, so
// a blend must resolve RGB through the active palette and map back to the
// nearest index — a materialized palette-index-pair table (halfMix) is that
// inverse map. Same lifecycle as textrender's color table: memcmp the local
// palette copy against the engine palette on every filtered frame, rebuild on
// change (palette swaps happen between scenes). Measured at 1.25x (1024-wide):
// the pair table beats computing the mix through a quantized-RGB table per
// lookup — one random 64KB access outruns two dependent palette loads plus a
// table access, despite the table's L2 residency.
PALETTEENTRY g_presentPal[256];
COLOR_TABLE* g_presentColorTable = nullptr;
std::uint8_t g_presentHalfMix[256][256];   // [i][j] = nearest index to avg(rgb_i, rgb_j)
// Blend only when the sample lands near the midpoint between two source
// pixels; near the integers the plain nearest sample is already faithful.
// The window is mode-dependent (set at init from the core count): MT machines
// run the full [96, 160] window (all three of a period's blend positions at
// the expensive rungs — affordable because the blend frame is multithreaded);
// single/low-core machines run the reduced [110, 160] window, which keeps one
// blend column/row per period at 1.25x/2.5x (frac 153 — the sample sitting
// 60% between its source pixels) and drops the milder 40%-off sample. Full
// blending measured ~5.3 ms/frame single-threaded against ~1.3 ms pure NN
// (present avg, 1024-wide); pure NN is reachable via [110, 145].
std::uint8_t g_mixFracLow = 110;   // ~0.43
std::uint8_t g_mixFracHigh = 160;  // ~0.625

// Rebuilds the blending table when the engine palette changed.
void EnsurePresentColorTable() {
    const PALETTEENTRY* active = (*base_game)->draw_system->palette;
    if (g_presentColorTable && !std::memcmp(g_presentPal, active, sizeof g_presentPal))
        return;
    std::memcpy(g_presentPal, active, sizeof g_presentPal);
    delete g_presentColorTable;
    g_presentColorTable = new COLOR_TABLE(g_presentPal);
    for (int i = 0; i < 256; ++i) {
        const COLORREF ci = g_presentColorTable->get_entry(i);
        for (int j = 0; j < 256; ++j) {
            const COLORREF cj = g_presentColorTable->get_entry(j);
            g_presentHalfMix[i][j] = g_presentColorTable->get_index(RGB(
                (GetRValue(ci) + GetRValue(cj)) >> 1,
                (GetGValue(ci) + GetGValue(cj)) >> 1,
                (GetBValue(ci) + GetBValue(cj)) >> 1));
        }
    }
}

// Minification area filter (s == 0.5x): every output pixel averages the 2x2
// source block it covers. The average happens in quantized cell space —
// (kMinColorShift)-granular per-channel codes per palette index, then one
// lookup into the small color table for the nearest entry — at 4-bit
// granularity (Shift 4 -> 4KB table, L1-resident; one-line dial: Shift 3 ->
// 32KB, Shift 2 -> 256KB and the same granularity the magnification blend
// uses). MT mode only; single/low-core machines keep NN.
constexpr int kMinColorShift = 4;
PALETTEENTRY g_minPal[256];
ColorTable<kMinColorShift>* g_minColors = nullptr;
std::uint8_t g_minCellR[256];
std::uint8_t g_minCellG[256];
std::uint8_t g_minCellB[256];
// Column span tables for the minification filter: per output column, the
// first/last source column its box covers (center convention, clamped to the
// crop). Rebuilt when the scale or crop geometry changes.
std::vector<std::uint16_t> g_minCol0;
std::vector<std::uint16_t> g_minCol1;
std::uint32_t g_minColScale = 0;
LONG g_minColVisW = 0;
LONG g_minColCropW = 0;

// Rebuilds the minification area-filter table when the engine palette
// changed (memcmp guard, same lifecycle as the blend tables; the cube-shaped
// GDI-call build is 4,096 calls at Shift 4 — 64x cheaper than the shift-2
// table).
void EnsureMinColorTable() {
    const PALETTEENTRY* active = (*base_game)->draw_system->palette;
    if (g_minColors && !std::memcmp(g_minPal, active, sizeof g_minPal))
        return;
    std::memcpy(g_minPal, active, sizeof g_minPal);
    delete g_minColors;
    g_minColors = new ColorTable<kMinColorShift>(g_minPal);
    for (int i = 0; i < 256; ++i) {
        g_minCellR[i] = static_cast<std::uint8_t>(g_minPal[i].peRed >> kMinColorShift);
        g_minCellG[i] = static_cast<std::uint8_t>(g_minPal[i].peGreen >> kMinColorShift);
        g_minCellB[i] = static_cast<std::uint8_t>(g_minPal[i].peBlue >> kMinColorShift);
    }
}

// ---------------------------------------------------------------------------
// Present threading. On 4+ core machines the blend frame is split into
// horizontal bands, processed by a persistent worker pool with the main
// thread participating (pool = cores - 2, so cores - 1 compute threads leave
// one logical CPU for OS/sound/Voobly), and MT mode restores the full blend
// window. Bands are disjoint in both their dst rows and their source rows, so
// no pixel is computed twice and no line is written by two threads; each band
// runs ColorTable-free pure-memory loops safe to run while the main thread
// holds the surface locks. Fork-join: the engine blits the screen surface
// right after PresentZoomedFrame returns, so the main thread joins before
// returning — torn frames are impossible by construction.

struct PresentBandCtx {
    LONG cacheSrc[2];                  // rel row currently in cacheBuf[i]
    std::uint8_t* cacheBuf[2];
    std::uint8_t flip;
    std::uint64_t horizCycles;         // band-local, merged at join
    std::uint64_t blendCycles;
    std::uint64_t minifyCycles;
};

struct PresentFrameShared {
    std::uint8_t** srcRows;
    std::uint8_t** dstRows;
    LONG cropX, cropY, visX, visY, visW, visH, cropW, cropH;
    std::uint32_t scale;
    int bands;
    bool minify;                       // band path selector: 0.5x area filter
    PresentBandCtx* ctxs;
    volatile LONG nextBand;            // atomic band grab, counts down from bands + 1
    volatile LONG remaining;           // compute threads not finished
};

constexpr int kPresentMaxWorkers = 8;
bool g_presentMt = false;              // 4+ cores: MT present, full blend window
int g_presentWorkerTarget = 0;         // pool size: cores - 2, capped
int g_presentWorkerCount = 0;          // successfully started workers
PresentBandCtx g_presentBandCtxs[kPresentMaxWorkers + 1];
PresentFrameShared g_presentFrame;
std::vector<std::uint8_t> g_presentBandBuf;   // bands*2*visW processed-row slots
LONG g_presentBandBufVisW = 0;
int g_presentBandBufBands = 0;

HANDLE g_presentWorkerHandles[kPresentMaxWorkers] = {};
HANDLE g_presentKickSem = NULL;        // one count releases one parked worker
HANDLE g_presentDoneEvent = NULL;      // auto-reset: last compute thread signals
bool g_presentWorkersStarted = false;

// Processes one horizontal band of the blend frame: the vertical rows
// [y0, y1) straight into the screen rows, with the horizontal op pass for
// each distinct source row the band consumes (two-slot cache, per band).
// Timing accumulates into the band context; the main thread merges all band
// contexts into the report counters at the join.
void PresentBandRun(PresentFrameShared& f, int band)
{
    PresentBandCtx& ctx = f.ctxs[band];
    const LONG baseRows = f.visH / f.bands;
    const LONG remRows = f.visH % f.bands;
    const LONG y0 = band * baseRows + (band < remRows ? band : remRows);
    const LONG y1 = y0 + baseRows + (band < remRows ? 1 : 0);
    if (y0 >= y1) return;

    std::uint64_t horiz = 0;
    std::uint64_t blend = 0;

    auto processedRow = [&](LONG rel) -> const std::uint8_t* {
        if (ctx.cacheSrc[0] == rel)
            return ctx.cacheBuf[0];
        if (ctx.cacheSrc[1] == rel)
            return ctx.cacheBuf[1];
        std::uint8_t* out = ctx.cacheBuf[ctx.flip];
        const std::uint64_t row_start = QpcNow();
        const std::uint8_t* src = f.srcRows[f.cropY + rel] + f.cropX;
        for (LONG x = 0; x < f.visW; ++x) {
            const PresentColOp& col = g_presentColOps[x];
            if (col.op == 2) {
                out[x] = g_presentHalfMix[src[col.x0]][src[col.x0 + 1]];
            } else if (col.op == 1) {
                out[x] = src[col.x0 + 1];
            } else {
                out[x] = src[col.x0];
            }
        }
        horiz += QpcNow() - row_start;
        ctx.cacheSrc[ctx.flip] = rel;
        ctx.flip ^= 1;
        return out;
    };

    for (LONG y = y0; y < y1; ++y) {
        const std::int64_t scaledY = static_cast<std::int64_t>(y) * kScaleOne;
        const LONG rel0 = std::min<LONG>(static_cast<LONG>(scaledY / f.scale), f.cropH - 1);
        const std::uint8_t fy = rel0 >= f.cropH - 1
            ? std::uint8_t{0}
            : static_cast<std::uint8_t>(static_cast<std::int64_t>(scaledY % f.scale) * 256 / f.scale);
        std::uint8_t* dst = f.dstRows[f.visY + y] + f.visX;
        const std::uint8_t* top = processedRow(rel0);
        if (fy < g_mixFracLow) {
            // On the row itself: the processed row is the output.
            std::memcpy(dst, top, static_cast<std::size_t>(f.visW));
        } else {
            // rel0 + 1 stays inside the crop: fy is forced to 0 on the
            // last crop row, so these branches are unreachable there.
            const std::uint8_t* bottom = processedRow(rel0 + 1);
            if (fy > g_mixFracHigh) {
                // On the next row: plain copy of its processed row,
                // mirroring the horizontal op 1 (the previous code
                // blended here — asymmetric with fx and softer than
                // the sample position warrants).
                std::memcpy(dst, bottom, static_cast<std::size_t>(f.visW));
            } else {
                const std::uint64_t blend_start = QpcNow();
                for (LONG x = 0; x < f.visW; ++x) {
                    const std::uint8_t a = top[x];
                    const std::uint8_t b = bottom[x];
                    // Flat terrain repeats colors: skip the table walk.
                    dst[x] = a == b ? a : g_presentHalfMix[a][b];
                }
                blend += QpcNow() - blend_start;
            }
        }
    }

    ctx.horizCycles += horiz;
    ctx.blendCycles += blend;
}

// Same band contract as PresentBandRun, but for minification (scale <
// kScaleOne): every output pixel averages the cell codes of the source
// pixels its box covers — 1-2 columns x 1-2 rows depending on the stride —
// through the small color table (kMinColorShift cells), killing the shimmer
// that NN's dropped/irregular pixels produce at s < 1. Center-convention
// spans (ceil of the scaled bounds) give exact pixel coverage: 0.5x averages
// aligned 2x2 blocks, 0.625x mixes 2/1-span pixels, 0.75x mostly nearest —
// and spans clamp to the crop, so transitional frames whose extent lags the
// animated scale degrade gracefully instead of misaddressing rows. No
// two-slot cache: nothing is reused between output rows.
void PresentBandRunMin(PresentFrameShared& f, int band)
{
    PresentBandCtx& ctx = f.ctxs[band];
    const LONG baseRows = f.visH / f.bands;
    const LONG remRows = f.visH % f.bands;
    const LONG y0 = band * baseRows + (band < remRows ? band : remRows);
    const LONG y1 = y0 + baseRows + (band < remRows ? 1 : 0);
    if (y0 >= y1) return;

    ColorTable<kMinColorShift>* colors = g_minColors;
    std::uint64_t minify = 0;
    for (LONG y = y0; y < y1; ++y) {
        // Row span (center convention): the source rows the output row's box
        // covers — 1-2 rows, clamped to the crop.
        const LONG row0 = f.cropY + std::min<LONG>(
            (y * kScaleOne + f.scale - 1) / f.scale, f.cropH - 1);
        const LONG row1 = f.cropY + std::min<LONG>(
            ((y + 1) * kScaleOne + f.scale - 1) / f.scale - 1, f.cropH - 1);
        const std::uint8_t* pA = f.srcRows[row0] + f.cropX;
        const std::uint8_t* pB = f.srcRows[row1] + f.cropX;   // == pA when the span is 1 row
        std::uint8_t* dst = f.dstRows[f.visY + y] + f.visX;
        const std::uint64_t t0 = QpcNow();
        for (LONG x = 0; x < f.visW; ++x) {
            const LONG x0 = g_minCol0[x];
            const LONG x1 = g_minCol1[x];                     // == x0 when the span is 1 col
            const int r = (g_minCellR[pA[x0]] + g_minCellR[pA[x1]]
                + g_minCellR[pB[x0]] + g_minCellR[pB[x1]] + 2) >> 2;
            const int g = (g_minCellG[pA[x0]] + g_minCellG[pA[x1]]
                + g_minCellG[pB[x0]] + g_minCellG[pB[x1]] + 2) >> 2;
            const int b = (g_minCellB[pA[x0]] + g_minCellB[pA[x1]]
                + g_minCellB[pB[x0]] + g_minCellB[pB[x1]] + 2) >> 2;
            dst[x] = colors->get_index_cells(r, g, b);
        }
        minify += QpcNow() - t0;
    }
    ctx.minifyCycles += minify;
}

// Parked worker: one semaphore count per frame releases one worker, which
// grabs bands through the atomic counter until exhausted, then counts down
// the join barrier. Lives for the process lifetime (the DLL is never
// unloaded); teardown is process exit.
static unsigned int __stdcall presentWorkerThread(void*)
{
    for (;;) {
        if (WaitForSingleObject(g_presentKickSem, INFINITE) != WAIT_OBJECT_0)
            return 0;
        for (;;) {
            const LONG b = InterlockedDecrement(&g_presentFrame.nextBand) - 1;
            if (b < 0) break;
            if (g_presentFrame.minify)
                PresentBandRunMin(g_presentFrame, static_cast<int>(b));
            else
                PresentBandRun(g_presentFrame, static_cast<int>(b));
        }
        if (InterlockedDecrement(&g_presentFrame.remaining) == 0)
            SetEvent(g_presentDoneEvent);
    }
}

// Spawns the worker pool once (MT mode only). Failure degrades gracefully:
// bands collapse to 1 and the frame runs single-threaded at full blend
// quality.
void EnsurePresentWorkers()
{
    if (g_presentWorkersStarted) return;
    g_presentWorkersStarted = true;
    g_presentKickSem = CreateSemaphore(NULL, 0, kPresentMaxWorkers, NULL);
    g_presentDoneEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!g_presentKickSem || !g_presentDoneEvent) return;
    while (g_presentWorkerCount < g_presentWorkerTarget) {
        HANDLE h = reinterpret_cast<HANDLE>(_beginthreadex(
            NULL, 0, presentWorkerThread, nullptr, 0, nullptr));
        if (!h) break;
        g_presentWorkerHandles[g_presentWorkerCount++] = h;
    }
}

void Log(const char* message) {
    OutputDebugStringA(message);
    if (!g_logPath[0]) return;
    HANDLE file = CreateFileA(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, message, static_cast<DWORD>(std::strlen(message)), &written, nullptr);
    CloseHandle(file);
}

void SetLogPath(HMODULE module) {
    const DWORD length = GetModuleFileNameA(module, g_logPath, MAX_PATH);
    if (!length || length >= MAX_PATH) { g_logPath[0] = '\0'; return; }
    char* name = g_logPath + length;
    while (name != g_logPath && name[-1] != '\\' && name[-1] != '/') --name;
    lstrcpyA(name, "gb-scroll-wheel-gameplay-zoom.log");
}

// Calculates the current zoom scale.
std::uint32_t CurrentScale() {
    const DWORD elapsed = GetTickCount() - g_transitionStartTime;
    const std::uint32_t target = g_targetScale;
    if (elapsed >= kZoomTransitionMilliseconds) return target;
    const std::uint32_t t = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(elapsed) * kScaleOne / kZoomTransitionMilliseconds);
    const std::uint32_t eased = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(t) * t / kScaleOne
        * (3 * kScaleOne - 2 * t) / kScaleOne);
    const std::int64_t distance = static_cast<std::int64_t>(target) - g_transitionStartScale;
    return static_cast<std::uint32_t>(
        static_cast<std::int64_t>(g_transitionStartScale) + distance * eased / kScaleOne);
}

// Centered crop origin for the current zoom scale.
LONG CalculateOrigin(LONG extent, LONG cropExtent) {
    return (extent - cropExtent) / 2;
}

// Zoom rung for a level: a plain table lookup — every rung is an exact 16.16
// value (see kZoomLadder), so the same level always yields the identical
// scale with no rounding at all, and zooming out then back in lands on the
// exact same rung. The clamp is in level space; + kZoomLevelOne then maps it
// to the table index.
std::uint32_t ScaleForZoomLevel(int level) {
    return kZoomLadder[std::clamp(level, kZoomLevelMin, kZoomLevelMax) + kZoomLevelOne];
}

void RelocViewportForScale(std::uint32_t targetScale);

// Periodic present-cost report: one line per 500 ms of zoomed frames.
void ReportPresentTiming(std::uint32_t scale) {
    const std::uint64_t now = QpcNow();
    if (!g_presentReportTick) {
        g_presentReportTick = now;   // arm the first window
        return;
    }
    if (now - g_presentReportTick < g_qpcClock.report_interval) return;
    const double ms = g_qpcClock.ms_per_count;
    // In MT mode the band segments are wall times measured concurrently, so
    // summing them across bands overstates wall time by ~the thread count.
    // Dividing by the compute-thread count turns them into per-thread CPU
    // estimates (slightly inflated by preemption and fork-join ramp); the
    // avg/max pair is the actual wall truth.
    const int computeThreads = g_presentMt ? g_presentWorkerCount + 1 : 1;
    char line[224]{};
    std::snprintf(line, sizeof(line),
                  "[GB Zoom] present avg %.2f ms (horiz %.2f, blend %.2f, minify %.2f per thread), max %.2f ms over %lu frames @ %.2fx\r\n",
                  g_presentCycles * ms / g_presentFrames,
                  g_presentHorizCycles * ms / g_presentFrames / computeThreads,
                  g_presentBlendCycles * ms / g_presentFrames / computeThreads,
                  g_presentMinifyCycles * ms / g_presentFrames / computeThreads,
                  g_presentMaxCycles * ms,
                  static_cast<unsigned long>(g_presentFrames),
                  static_cast<double>(scale) / kScaleOne);
    Log(line);
    g_presentCycles = 0;
    g_presentFrames = 0;
    g_presentMaxCycles = 0;
    g_presentHorizCycles = 0;
    g_presentBlendCycles = 0;
    g_presentMinifyCycles = 0;
    g_presentReportTick = now;
}

// Presents the composed alt frame into the visible viewport, resampled about the
// viewport centre: 1:1 at 1x, magnified above, minified below. The engine renders
// terrain and objects into the alt surface (use_alt_render_area), so this only
// resamples what already exists. The enclosing screen draw holds the screen lock.
void PresentZoomedFrame(RGE_Main_View* view) {
    if (!g_altActive) return;
    TDrawArea* alt = view->alt_render_area;
    if (!alt) return;
    const std::uint32_t scale = CurrentScale();

    const LONG visW = g_viewportW;
    const LONG visH = g_viewportH;
    if (visW <= 0 || visH <= 0) return;
    // The visible viewport sits at the captured vanilla origin in the screen
    // area, not at the window corner: the editor offsets the view (toolbars,
    // status bars), so the crop must land there — while the panel itself is
    // relocated to (0,0) for the renderer frame.
    const LONG visX = g_viewportX;
    const LONG visY = g_viewportY;
    const LONG cropW = std::clamp<LONG>(
        static_cast<LONG>(static_cast<std::int64_t>(visW) * kScaleOne / scale), 1, alt->Width);
    const LONG cropH = std::clamp<LONG>(
        static_cast<LONG>(static_cast<std::int64_t>(visH) * kScaleOne / scale), 1, alt->Height);
    const LONG cropX = (alt->Width - cropW) / 2;
    const LONG cropY = (alt->Height - cropH) / 2;

    // The alt surface's Bits/row pointers are only valid while it is locked.
    if (!TDrawArea__Lock(alt, "zoom::present_alt", 1)) return;
    TDrawArea* screen = g_screenArea;
    if (!screen) {
        TDrawArea__Unlock(alt, "zoom::present_alt");
        return;
    }

    // CurDisplayOffsets is the row-pointer table Update_Render_Pointers fills
    // with one row per Height line while the surface is locked.
    auto** srcRows = reinterpret_cast<std::uint8_t**>(alt->CurDisplayOffsets);
    auto** dstRows = reinterpret_cast<std::uint8_t**>(screen->CurDisplayOffsets);
    if (!srcRows || !dstRows) {
        TDrawArea__Unlock(alt, "zoom::present_alt");
        return;
    }

    // Stage 1 instrumentation: measure the resample work — every path from
    // here to Unlock is linear, so the section is fully accounted.
    const std::uint64_t present_start = QpcNow();
    if (scale == kScaleOne) {
        // Identity at 1x: the reloc-coherence invariant sizes the alt surface
        // to the captured viewport at 1x (every viewport change is paired
        // wrapper capture + tick relocation before any present), so the crop
        // spans the buffer and rows copy 1:1 with no row clamp — unlike the
        // NN path below, whose cropH floors against a ceil-sized extent and
        // really binds at 1.5x.
        for (LONG y = 0; y < visH; ++y) {
            std::memcpy(dstRows[visY + y] + visX, srcRows[cropY + y] + cropX, static_cast<std::size_t>(visW));
        }
    } else if (g_presentMt && scale < kScaleOne) {
        // Minification area filter: every output pixel averages the cell
        // codes of the source pixels its box covers — 1-2 columns x 1-2 rows
        // depending on the stride — through the kMinColorShift-quantized
        // color table, killing the shimmer that NN's dropped/irregular
        // pixels produce at s < 1. MT mode only (single/low-core machines
        // keep NN); magnification rungs unaffected. Spans clamp to the crop,
        // so transitional frames whose extent lags the animated scale
        // degrade to nearest-like sampling instead of misaddressing rows.
        EnsureMinColorTable();
        if (g_presentMt) EnsurePresentWorkers();
        const int bands = g_presentWorkerCount + 1;
        // Column span tables: rebuilt whenever the scale or crop geometry
        // moves (one division per column, once per change).
        if (scale != g_minColScale || visW != g_minColVisW || cropW != g_minColCropW) {
            g_minColScale = scale;
            g_minColVisW = visW;
            g_minColCropW = cropW;
            g_minCol0.resize(static_cast<std::size_t>(visW));
            g_minCol1.resize(static_cast<std::size_t>(visW));
            for (LONG x = 0; x < visW; ++x) {
                LONG c0 = static_cast<LONG>((x * kScaleOne + scale - 1) / scale);
                LONG c1 = static_cast<LONG>(((x + 1) * kScaleOne + scale - 1) / scale) - 1;
                if (c0 >= cropW) c0 = cropW - 1;
                if (c1 < c0) c1 = c0;
                if (c1 >= cropW) c1 = cropW - 1;
                g_minCol0[x] = static_cast<std::uint16_t>(c0);
                g_minCol1[x] = static_cast<std::uint16_t>(c1);
            }
        }
        for (int b = 0; b < bands; ++b)
            g_presentFrame.ctxs[b].minifyCycles = 0;
        g_presentFrame.srcRows = srcRows;
        g_presentFrame.dstRows = dstRows;
        g_presentFrame.cropX = cropX;
        g_presentFrame.cropY = cropY;
        g_presentFrame.cropW = cropW;
        g_presentFrame.cropH = cropH;
        g_presentFrame.visX = visX;
        g_presentFrame.visY = visY;
        g_presentFrame.visW = visW;
        g_presentFrame.visH = visH;
        g_presentFrame.scale = scale;
        g_presentFrame.bands = bands;
        g_presentFrame.ctxs = g_presentBandCtxs;
        g_presentFrame.minify = true;
        g_presentFrame.nextBand = bands + 1;
        g_presentFrame.remaining = bands;
        ResetEvent(g_presentDoneEvent);
        ReleaseSemaphore(g_presentKickSem, g_presentWorkerCount, NULL);
        for (;;) {
            const LONG b = InterlockedDecrement(&g_presentFrame.nextBand) - 1;
            if (b < 0) break;
            PresentBandRunMin(g_presentFrame, static_cast<int>(b));
        }
        if (InterlockedDecrement(&g_presentFrame.remaining) == 0)
            SetEvent(g_presentDoneEvent);
        WaitForSingleObject(g_presentDoneEvent, INFINITE);
        for (int b = 0; b < bands; ++b)
            g_presentMinifyCycles += g_presentFrame.ctxs[b].minifyCycles;
    } else {
        // The screen-x -> crop-x mapping is row-invariant: remap it once per
        // scale into a table (same math the per-pixel loop used) so the row
        // loop is a division-free gather. The fraction to the next source
        // pixel rides along for the magnification blender; zero at the crop
        // edge, where there is no neighbor to blend toward.
        if (scale != g_presentColLutScale || alt->Width != g_presentColLutAltW
            || static_cast<LONG>(g_presentColLut.size()) != visW) {
            g_presentColLutScale = scale;
            g_presentColLutAltW = alt->Width;
            g_presentColLut.resize(static_cast<std::size_t>(visW));
            g_presentColOps.resize(static_cast<std::size_t>(visW));
            g_presentColAnyMix = false;
            for (LONG x = 0; x < visW; ++x) {
                // x scaled into 16.16, divided by the 16.16 scale: the quotient
                // is the plain source index and the remainder carries the
                // fraction to the next source pixel (the same value a true
                // 16.16 quotient's (p >> 8) & 0xFF would hold). The index must
                // NOT itself be shifted — it is already an integer, and >> 16
                // flattens every column to 0.
                const std::int64_t scaled = static_cast<std::int64_t>(x) * kScaleOne;
                const LONG idx = std::min<LONG>(static_cast<LONG>(scaled / scale), cropW - 1);
                g_presentColLut[x] = static_cast<std::uint16_t>(idx);
                // Only magnification consults the ops; minification resamples
                // through the column LUT alone.
                const std::uint8_t frac = idx >= cropW - 1
                    ? std::uint8_t{0}
                    : static_cast<std::uint8_t>(static_cast<std::int64_t>(scaled % scale) * 256 / scale);
                const std::uint8_t op = frac >= g_mixFracLow
                    ? (frac <= g_mixFracHigh ? std::uint8_t{2} : std::uint8_t{1})
                    : std::uint8_t{0};
                PresentColOp& col = g_presentColOps[x];
                col.x0 = static_cast<std::uint16_t>(idx);
                col.op = op;
                col.pad = 0;
                g_presentColAnyMix = g_presentColAnyMix || op == 2;
            }
        }
        if (scale > kScaleOne && (scale & 0xFFFF) != 0 && g_presentColAnyMix) {
            // Magnification, non-integer rungs with blend columns: B1
            // pixel-mixing. Nearest sampling everywhere, except where the
            // sample lands near the midpoint between two source pixels —
            // there the two candidates are blended 50/50 through the half-mix
            // table, removing the irregular pixel-width wobble of
            // non-integer nearest scaling while keeping the art crisp. A
            // scale whose fraction cycle never enters the blend window
            // (1.5x) dispatches to the plain loop below with identical
            // output. Exact-integer rungs (2x/3x/4x) must not enter here:
            // every odd sample lands at fraction 128 — squarely inside the
            // blend window — so the doubling would soften into a blur; plain
            // duplication is the faithful scaling there.
            //
            // The frame is split into horizontal bands, one per compute
            // thread (MT mode: the worker pool plus the main thread; ST
            // mode: a single band covering the whole frame — identical
            // pixels, same code path). Each band runs the horizontal op pass
            // for the source rows it consumes into its own two-slot cache
            // (consecutive output rows consume overlapping row pairs — the
            // bottom of one is the top of the next — so caching halves the
            // mix work; rows whose vertical fraction falls outside the blend
            // window reduce to a plain copy of one processed row), then
            // writes its vertical rows straight to the screen rows.
            EnsurePresentColorTable();
            if (g_presentMt) EnsurePresentWorkers();
            const int bands = g_presentMt ? g_presentWorkerCount + 1 : 1;
            g_presentFrame.srcRows = srcRows;
            g_presentFrame.dstRows = dstRows;
            g_presentFrame.cropX = cropX;
            g_presentFrame.cropY = cropY;
            g_presentFrame.visX = visX;
            g_presentFrame.visY = visY;
            g_presentFrame.visW = visW;
            g_presentFrame.visH = visH;
            g_presentFrame.cropW = cropW;
            g_presentFrame.cropH = cropH;
            g_presentFrame.scale = scale;
            g_presentFrame.bands = bands;
            g_presentFrame.ctxs = g_presentBandCtxs;
            g_presentFrame.minify = false;   // blend bands, not the 0.5x area filter
            if (g_presentBandBufVisW != visW || g_presentBandBufBands != bands) {
                g_presentBandBuf.assign(static_cast<std::size_t>(bands) * 2 * visW, 0);
                g_presentBandBufVisW = visW;
                g_presentBandBufBands = bands;
                for (int b = 0; b < bands; ++b)
                    for (int s = 0; s < 2; ++s)
                        g_presentFrame.ctxs[b].cacheBuf[s] =
                            g_presentBandBuf.data() + (static_cast<std::size_t>(b) * 2 + s) * visW;
            }
            for (int b = 0; b < bands; ++b) {
                g_presentFrame.ctxs[b].cacheSrc[0] = -1;
                g_presentFrame.ctxs[b].cacheSrc[1] = -1;
                g_presentFrame.ctxs[b].flip = 0;
                g_presentFrame.ctxs[b].horizCycles = 0;
                g_presentFrame.ctxs[b].blendCycles = 0;
            }
            g_presentFrame.nextBand = bands + 1;
            g_presentFrame.remaining = bands;
            if (bands > 1) {
                ResetEvent(g_presentDoneEvent);
                ReleaseSemaphore(g_presentKickSem, g_presentWorkerCount, NULL);
            }
            // The main thread participates: grab bands until exhausted
            // (workers grab from the same counter), then count down the join
            // barrier — the last compute thread signals completion, and the
            // join happens before this function returns because the engine
            // blits the screen surface immediately afterwards.
            for (;;) {
                const LONG b = InterlockedDecrement(&g_presentFrame.nextBand) - 1;
                if (b < 0) break;
                PresentBandRun(g_presentFrame, static_cast<int>(b));
            }
            if (InterlockedDecrement(&g_presentFrame.remaining) == 0)
                SetEvent(g_presentDoneEvent);
            if (bands > 1)
                WaitForSingleObject(g_presentDoneEvent, INFINITE);
            for (int b = 0; b < bands; ++b) {
                g_presentHorizCycles += g_presentFrame.ctxs[b].horizCycles;
                g_presentBlendCycles += g_presentFrame.ctxs[b].blendCycles;
            }
        } else {
            // Everything else: plain nearest sampling through the column LUT —
            // all minification, exact-integer magnification (2x/3x/4x, where
            // duplication is the faithful scaling), and magnification whose
            // fraction cycle never enters the blend window (1.5x). No
            // present-side dither: at 0.5x the plain stride sy = 2y' already
            // alternates the engine fog mask's row groups (y&3 == 0 on even
            // output rows, 2 on odd), so the scale-safe staggered fog
            // pattern (fog.cpp) reconstructs its checkerboard in the output
            // with no row offset — sampling stays exactly the plain NN
            // lattice. (The per-pixel palette round-trips of averaging —
            // RGB-space box blend — measured 8.5-14 ms against NN's 1.16;
            // the anti-aliasing lives engine-side now.)
            for (LONG y = 0; y < visH; ++y) {
                const LONG sy = cropY + std::min<LONG>(
                    static_cast<LONG>(static_cast<std::int64_t>(y) * kScaleOne / scale), cropH - 1);
                const std::uint8_t* src = srcRows[sy] + cropX;
                std::uint8_t* dst = dstRows[visY + y] + visX;
                for (LONG x = 0; x < visW; ++x) {
                    // Crop-relative column: src already points at the crop origin,
                    // so adding cropX here would sample the anchor twice.
                    dst[x] = src[g_presentColLut[x]];
                }
            }
        }
    }

    const std::uint64_t present_cycles = QpcNow() - present_start;
    g_presentCycles += present_cycles;
    if (present_cycles > g_presentMaxCycles)
        g_presentMaxCycles = present_cycles;
    ++g_presentFrames;

    // The screen surface stays locked by the enclosing screen draw; only the alt
    // lock is ours to release.
    TDrawArea__Unlock(alt, "zoom::present_alt");
    ReportPresentTiming(scale);
}

// Captures the visible viewport extent — and its origin — from the view's
// vanilla render rect, refreshed on every drawn frame while no zoom is
// active: the vanilla rect is only readable then (it is relocated to (0,0)
// while zoomed), and the editor re-lays its view out during loading, so a
// first-frame snapshot goes stale and leaves the alt buffer smaller than the
// panel — the terrain scroll blits then overrun it in OverlayMemCopy.
// Refreshing also fixes the original sin of capturing on the first zoom
// event: the captured-drag clamp compares against these extents, and before
// the first zoom they were still zero, so every captured mouse event clamped
// into the inverted empty rect [left, left-1] and the drag anchor landed on
// the view corner. The origin is captured because relocation moves the panel
// to (0,0) for the renderer frame, while the visible viewport (present
// destination, mouse gates) stays at the vanilla position. Force overrides the
// zoom-active skip — used at the vanilla re-layout moment (the set_rect
// vtable hook), where the rect just assigned by the engine IS the vanilla one.
void CaptureViewport(const RGE_Main_View* view, bool force = false) {
    if (!view || (g_altActive && !force)) return;
    const LONG left = view->render_rect.left;
    const LONG top = view->render_rect.top;
    LONG width = view->render_rect.right - left + 1;
    LONG height = view->render_rect.bottom - top + 1;
    if (width <= 0 || height <= 0) return;   // retried on the next drawn frame
    // The viewport feeds the present destination and the extent math — keep it
    // inside the drawing surface: transient rects during a resize burst can
    // exceed it before the surface itself catches up, and an oversized capture
    // once drove the alt extent past the surface-creation caps.
    if (const TDrawArea* area = view->render_area) {
        if (width > area->Width - left) width = area->Width - left;
        if (height > area->Height - top) height = area->Height - top;
        if (width <= 0 || height <= 0) return;
    }
    g_viewportX = left;
    g_viewportY = top;
    g_viewportW = width;
    g_viewportH = height;
    g_screenArea = view->render_area;
}

void __fastcall HookedDrawView(RGE_Main_View* view, void*, unsigned __int8 function_mode_in, TDrawArea* draw_area_in)
{
    g_viewWidth = view->pnl_wid;
    g_viewHeight = view->pnl_hgt;
    CaptureViewport(view);
    // While zoomed, the renderer frame and the alt buffer must stay coherent
    // with the panel: the editor re-lays its view out during loading and on
    // UI changes, and either a buffer smaller than the panel or a nonzero
    // panel origin ends in an OverlayMemCopy overrun (the terrain scroll
    // blits bound their rects by pnl and write through the alt buffer).
    if (g_altActive && g_altArea
        && (g_altArea->Width < view->pnl_wid || g_altArea->Height < view->pnl_hgt
            || view->render_rect.left != 0 || view->render_rect.top != 0)) {
        RelocViewportForScale(CurrentScale());
    }
    // The fog-of-war dither is drawn into the alt buffer at render resolution
    // and would alias under the NN present at deep zoom-out (see fog.cpp).
    // Applies only below the 0.75x rung: there the sampling lattice is close
    // enough to the source grid that the configured pattern reads fine as-is,
    // while the stripe mask brought its own aliasing artifacts at 0.75x.
    // Gated on the target scale so the mask does not flip mid-transition.
    fog_set_scaled(g_altActive && g_targetScale < kZoomLadder[kZoomLevelOne - 1]);
    RGE_View__draw_view((RGE_View*)view, function_mode_in, draw_area_in);
    PresentZoomedFrame(view);

    if (g_settlePending)
        view->vfptr->set_redraw(view, 2);
}

// Maps a screen-space point through the centered zoom crop to render-buffer space.
// Below 1x the view rect is relocated larger, so the crop (viewport-sized) is
// centered within it and the mapped point may land outside the vanilla viewport;
// above 1x the rect is relocated smaller and the crop covers it entirely.
bool mapZoomedPoint(LONG* x, LONG* y)
{
    if (!x || !y) return false;
    // Keyed on the alt frame being active, not on the scale: at exactly 1x
    // the renderer still draws into the 0-based alt buffer, so the point must
    // drop the captured vanilla origin (identity scale) — bailing on scale
    // == 1x left raw window coordinates there and misanchored the editor's
    // paint brush and world picks. When the alt frame is inactive the render
    // frame is the vanilla screen, so raw coordinates are correct.
    if (!g_altActive) return false;
    const std::uint32_t scale = CurrentScale();
    // The gate works in window space against the captured vanilla viewport —
    // the panel itself is relocated to (0,0) for the renderer frame — and the
    // result is a 0-based alt-buffer coordinate.
    const LONG left = g_viewportX;
    const LONG top = g_viewportY;
    const LONG width = g_viewportW;
    const LONG height = g_viewportH;
    if (width <= 0 || height <= 0) return false;
    if (*x < left || *y < top || *x >= left + width || *y >= top + height) return false;
    // The crop extents only feed the centered origin (nothing divides by them):
    // viewport/scale with the viewport guarded positive above and the scale a
    // ladder/transition value in [0.5x, 4x], so both are positive.
    const LONG cropWidth = static_cast<LONG>(
        static_cast<std::int64_t>(g_viewportW) * kScaleOne / scale);
    const LONG cropHeight = static_cast<LONG>(
        static_cast<std::int64_t>(g_viewportH) * kScaleOne / scale);
    const LONG originX = CalculateOrigin(g_viewWidth, cropWidth);
    const LONG originY = CalculateOrigin(g_viewHeight, cropHeight);
    *x = originX + static_cast<LONG>(
        static_cast<std::int64_t>(*x - left) * kScaleOne / scale);
    *y = originY + static_cast<LONG>(
        static_cast<std::int64_t>(*y - top) * kScaleOne / scale);
    return true;
}

// Inverse of mapZoomedPoint: maps an alt-buffer (crop-space) coordinate back to
// the window coordinate it was mapped from. Above 1x the map is many-to-one
// (several window pixels share one crop pixel) and the fractional anchor
// rounding cannot be recovered, so the result lands within a pixel of the
// original — close enough for the cursor pinning that consumes it. Keyed on the
// alt frame and the same captured viewport / panel extent globals as the
// forward map, so the pair stays a consistent round trip at every rung.
bool unmapZoomedPoint(LONG* x, LONG* y)
{
    if (!x || !y) return false;
    if (!g_altActive) return false;
    const std::uint32_t scale = CurrentScale();
    const LONG left = g_viewportX;
    const LONG top = g_viewportY;
    if (g_viewportW <= 0 || g_viewportH <= 0) return false;
    // Same crop extents as the forward map: positive by the viewport guard and
    // the [0.5x, 4x] scale invariant, and only feeding the centered origin.
    const LONG cropWidth = static_cast<LONG>(
        static_cast<std::int64_t>(g_viewportW) * kScaleOne / scale);
    const LONG cropHeight = static_cast<LONG>(
        static_cast<std::int64_t>(g_viewportH) * kScaleOne / scale);
    const LONG originX = CalculateOrigin(g_viewWidth, cropWidth);
    const LONG originY = CalculateOrigin(g_viewHeight, cropHeight);
    *x = left + static_cast<LONG>(
        static_cast<std::int64_t>(*x - originX) * scale / kScaleOne);
    *y = top + static_cast<LONG>(
        static_cast<std::int64_t>(*y - originY) * scale / kScaleOne);
    return true;
}

// Vanilla-exact RGE_Base_Game::get_mouse_pos (00428700): raw window
// coordinates, used by the UI hover path (handle_mouse_pointing_at).
void __fastcall RGE_Base_Game__get_mouse_pos_raw(RGE_Base_Game* game, void*, tagPOINT* point)
{
    GetCursorPos(point);
    if (!game || !game->prog_info) return;
    if (!game->prog_info->full_screen) {
        ScreenToClient(game->prog_window, point);
        if (point->x > 60000) point->x -= 0x10000;
        if (point->y > 60000) point->y -= 0x10000;
    }
}

// Zoom-aware RGE_Base_Game::get_mouse_pos (00428700): the placement ghost
// outlines, the wall build outline and the terrain paint brush pick world
// tiles with these coordinates, so they must go through the active crop.
void __fastcall RGE_Base_Game__get_mouse_pos_zoom(RGE_Base_Game* game, void*, tagPOINT* point)
{
    RGE_Base_Game__get_mouse_pos_raw(game, nullptr, point);
    // Exclusive fullscreen client space equals screen space, so the crop applies to both branches.
    mapZoomedPoint(&point->x, &point->y);
}

// True when the view's render rect extends past the visible viewport: the
// sub-1x relocation stretches it over the UI band, which the vanilla rect
// (from the screen_coords spreadsheet) never covered, so acceptance tests
// against the rect must clamp to the viewport.
bool ViewRectStretched(const RGE_View* view) {
    return g_viewportW > 0
        && (view->render_rect.right - view->render_rect.left + 1 > g_viewportW
            || view->render_rect.bottom - view->render_rect.top + 1 > g_viewportH);
}

// True when a window point lands in the visible viewport. Anchored to the
// captured vanilla origin: after relocation the panel (and its rect) sit at
// the window corner, while the viewport the user sees stays in place.
bool PointInViewport(const RGE_View* view, LONG x, LONG y) {
    (void)view;
    return x >= g_viewportX && x < g_viewportX + g_viewportW
        && y >= g_viewportY && y < g_viewportY + g_viewportH;
}

// Zoom-aware replacement for RGE_View::Get_Cursor_Position (00610D80).
int __fastcall RGE_View__Get_Cursor_Position_zoom(RGE_View* view, void*, tagPOINT* point, int adjustX, int adjustY)
{
    GetCursorPos(point);
    const TDrawArea* area = view ? view->render_area : nullptr;
    if (area && area->DrawSystem && area->DrawSystem->ScreenMode == 1) {
        ScreenToClient(area->Wnd, point);
        if (point->x > 0x7FFF) point->x -= 0x10000;
        if (point->y > 0x7FFF) point->y -= 0x10000;
    }
    if (!view) return 0;
    // Sub-1x: the visible world is the viewport rect in window space (the UI
    // band lies outside it), so refuse out-of-viewport points *before* mapping
    // them into the crop.
    if (ViewRectStretched(view) && !PointInViewport(view, point->x, point->y)) return 0;
    // Crop in client space, before the render-rect offset, so the math matches the panel-space zoom rect.
    mapZoomedPoint(&point->x, &point->y);
    point->x += adjustX;
    point->y += adjustY;
    return point->x >= view->render_rect.left && point->x <= view->render_rect.right
        && point->y >= view->render_rect.top && point->y <= view->render_rect.bottom;
}

// The main view's mouse actions are the only panel-tree consumers that need
// crop-mapped coordinates: every other panel (HUD buttons, minimap, dialogs)
// hit-tests window-space rects, so mouse messages keep their raw coordinates
// and the remap happens here, at the view boundary. Slot indices follow the
// RGE_Main_View vtable layout.
constexpr int kViewMouseLeftDown = 40;
constexpr int kViewMouseLeftMove = 42;
constexpr int kViewMouseLeftUp = 43;
constexpr int kViewMouseLeftDblClick = 44;
constexpr int kViewMouseRightDown = 45;
constexpr int kViewMouseRightMove = 47;
constexpr int kViewMouseRightUp = 48;
constexpr int kViewMouseSlotCount = 7;

using ViewMouseAction = int (__thiscall*)(void*, int, int, int, int);
using ViewMouseHook = int (__fastcall*)(void*, void*, int, int, int, int);

ViewMouseAction g_viewMouseOriginals[kViewMouseSlotCount] = {};
// Our own TRIBE_Main_View vftable: a full copy of the vanilla table with the
// zoom-aware wrappers written over the wrapped slots. The constructor's vtable
// store is patched to hand this out, so every constructed instance is born
// with it; nothing is ever written to the vanilla .rdata table.
DWORD g_viewVtable[kViewVtableSlots];

// Vector deleting destructor (slot 0): the main view destructor destroys and
// deletes alt_render_area in place, so the owned alt buffer dies with the view.
constexpr int kViewVecDelDtor = 0;
using ViewVecDelDtorAction = void* (__thiscall*)(void*, unsigned int);
using ViewVecDelDtorHook = void* (__fastcall*)(void*, void*, unsigned int);
ViewVecDelDtorAction g_viewDeleteOriginal = nullptr;
void* __fastcall ViewDeleteHook(void* view, void*, unsigned int flags);

// RGE_View::setRect (slot 3; the (x, y, wid, hgt) layout entry that resizes
// the panel, its buffers, spans and camera caches): every engine rect
// assignment for the main view funnels through this slot — the slot-2
// TPanel::set_rect forwarder (set_rect_2 in the vtable layout), the
// handle_size chain (RGE_Base_Game::handle_size on WM_SIZE -> the screen's
// handle_size -> set_positioning -> set_rect) and the editor layout passes —
// and the vftable is the only way in (the body at 0060AA30 has no direct
// callers).
constexpr int kViewSetRect1 = 3;
using ViewSetRectAction = void (__thiscall*)(void*, int, int, int, int);
using ViewSetRectHook = void (__fastcall*)(void*, void*, int, int, int, int);
ViewSetRectAction g_viewSetRect1Original = nullptr;
void __fastcall MainViewSetRect1Hook(void* view, void*, int x_in, int y_in, int wid_in, int hgt_in);

int CallZoomedViewMouse(int slot, void* view, LONG x, LONG y, int ctrl_key, int shift_key) {
    auto* rge_view = static_cast<RGE_View*>(view);
    // Sub-1x: the stretched panel rect accepts the whole window, but the world
    // may only react inside the visible viewport (the vanilla rect excludes the
    // UI). In-flight captured drags keep flowing across the UI band.
    if (ViewRectStretched(rge_view) && !rge_view->mouse_captured
        && !PointInViewport(rge_view, x, y)) {
        return 1;  // swallowed so the panel walk does not fall through
    }
    LONG mappedX = x;
    LONG mappedY = y;
    // The clamp is only defined against a captured viewport; without one
    // (no draw yet) keep the vanilla raw coordinates.
    if (!mapZoomedPoint(&mappedX, &mappedY) && rge_view->mouse_captured
        && g_viewportW > 0 && g_viewportH > 0) {
        // A captured drag crossing the UI band / viewport edge: vanilla pins
        // the live corner at the world edge (bound_point into clip_rect).
        // Clamp in window space and map, so the corner rides that edge instead
        // of jumping to raw coordinates mid-drag.
        LONG clampedX = std::clamp<LONG>(x, g_viewportX, g_viewportX + g_viewportW - 1);
        LONG clampedY = std::clamp<LONG>(y, g_viewportY, g_viewportY + g_viewportH - 1);
        mapZoomedPoint(&clampedX, &clampedY);
        mappedX = clampedX;
        mappedY = clampedY;
    }
    int result = g_viewMouseOriginals[slot](view, mappedX, mappedY, ctrl_key, shift_key);
    // TPanel::handle_mouse_down stored the raw dispatch coordinates into
    // mouse_down_x/y before this action ran, but everything downstream of the
    // down (the drag-select box anchored by start_scroll_view, the move
    // tolerance, the up action's corners) works in crop space. Re-sync the
    // anchor so the rectangle is pinned to the cursor.
    if (slot == 0 || slot == 4) {
        rge_view->mouse_down_x = static_cast<int>(mappedX);
        rge_view->mouse_down_y = static_cast<int>(mappedY);
        // Diagnostic: what the world actually received for this click.
        char line[160]{};
        std::snprintf(line, sizeof(line),
                      "[GB Zoom] down slot %d raw %ld,%ld -> mapped %ld,%ld (scale %.3f, view %ldx%ld, vp %ldx%ld)\r\n",
                      slot, x, y, mappedX, mappedY, static_cast<double>(CurrentScale()) / kScaleOne,
                      static_cast<LONG>(g_viewWidth), static_cast<LONG>(g_viewHeight),
                      g_viewportW, g_viewportH);
        Log(line);
    }
    return result;
}

int __fastcall ViewMouseLeftDownHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(0, view, x, y, ctrl_key, shift_key);
}

int __fastcall ViewMouseLeftMoveHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(1, view, x, y, ctrl_key, shift_key);
}

int __fastcall ViewMouseLeftUpHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(2, view, x, y, ctrl_key, shift_key);
}

int __fastcall ViewMouseLeftDblClickHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(3, view, x, y, ctrl_key, shift_key);
}

int __fastcall ViewMouseRightDownHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(4, view, x, y, ctrl_key, shift_key);
}

int __fastcall ViewMouseRightMoveHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(5, view, x, y, ctrl_key, shift_key);
}

int __fastcall ViewMouseRightUpHook(void* view, void*, int x, int y, int ctrl_key, int shift_key) {
    return CallZoomedViewMouse(6, view, x, y, ctrl_key, shift_key);
}

// RGE_View::pointing_at (hover/tooltip): calc_pointing_at tests it before the
// HUD button panels, so over the UI band it must refuse, and its coordinates
// are world picks, so they go through the crop like the actions above.
constexpr int kViewPointingAt = 64;
using ViewPointingAtAction = int (__thiscall*)(void*, int, int, int*, int*, int*, int*, char*, int);
ViewPointingAtAction g_viewPointingAtOriginal = nullptr;

int __fastcall ViewPointingAtHook(void* view, void*, int x, int y, int* item, int* sub_item,
                                  int* extended, int* string_id, char* text, int max_text)
{
    auto* rge_view = static_cast<RGE_View*>(view);
    if (ViewRectStretched(rge_view) && !PointInViewport(rge_view, x, y)) {
        return 0;  // over the UI band: the panel tooltips handle it
    }
    // Raw coordinates: pointing_at only gates the point against the panel rect
    // and reports the per-frame hover cache, which is already crop-correct via
    // the Get_Cursor_Position hook.
    return g_viewPointingAtOriginal(view, x, y, item, sub_item, extended, string_id, text, max_text);
}

// TPanel::is_inside (slot 54; the vanilla test is clip_rect containment): the
// relocation repurposes clip_rect for the render extent — stretched below 1x,
// shrunk above 1x — where it clamps buffer-space scroll anchors (bound_point),
// so it no longer describes window-space input acceptance. While the alt frame
// is active, accept the visible viewport explicitly. The vanilla test still
// answers first, so buffer-space callers (handle_scroll_view's is_inside, the
// wall placement pick) are unaffected — the extent always contains their
// points. Sub-1x dispatch is unchanged: the viewport lies inside the stretched
// clip, and the actions keep filtering everything outside it.
constexpr int kViewIsInside = 54;
using ViewIsInsideAction = int (__thiscall*)(void*, int, int);
ViewIsInsideAction g_viewIsInsideOriginal = nullptr;

int __fastcall ViewIsInsideHook(void* view, void*, int x, int y)
{
    if (g_viewIsInsideOriginal(view, x, y))
        return 1;
    return g_altActive && PointInViewport(static_cast<const RGE_View*>(view), x, y) ? 1 : 0;
}

// RGE_View::setRect (slot 3) hook: sees the vanilla rect the engine assigns
// to the main view on every layout pass, zoomed or not. The rect being
// assigned IS the vanilla viewport at this moment, so it is captured at once;
// while the alt frame is active the relocation itself is deferred to the
// frame-entry tick (g_relayoutPending) — applying it here would leak the
// zoomed extent into the rest of the layout burst, and the rects coming back
// through this hook would be captured as "vanilla". Our own relocations call
// the saved original directly and never re-enter this hook.
void __fastcall MainViewSetRect1Hook(void* view, void*, int x_in, int y_in, int wid_in, int hgt_in)
{
    auto* main_view = static_cast<TRIBE_Main_View*>(view);
    // The resize can re-create save_area1 at a new height while a float-scroll
    // delta persisted at the old height is still set: SetSize's SetFloatOffsets
    // tail reads it against the new height and goes past the row table (the
    // crash at 00473337). Zero them before the engine re-lays the view out;
    // create_surfaces settles them to zero anyway.
    if (main_view->save_area1) {
        main_view->save_area1->Float_X_Delta = 0;
        main_view->save_area1->Float_Y_Delta = 0;
    }
    g_viewSetRect1Original(view, x_in, y_in, wid_in, hgt_in);
    // Forced capture: the zoom-active skip would otherwise keep the pre-resize
    // viewport, and every extent math downstream (relocation, present
    // destination, mouse gates) would follow the stale one.
    CaptureViewport((const RGE_Main_View*)view, true);
    if (g_altActive)
        g_relayoutPending = true;
}

// Builds our own copy of the TRIBE_Main_View vftable (vanilla content with the
// zoom-aware wrappers written over the wrapped slots) and patches the vtable
// store inside TRIBE_Main_View::TRIBE_Main_View to hand out our table: the
// constructor stores the vftable with `mov dword ptr [esi], imm32` — the
// immediate sits at kTribeMainViewVftableStore. Every instance the game ever
// constructs, past or future, is born with our vtable; the vanilla table in
// .rdata is never touched.
void InstallViewHooks()
{
    memcpy(g_viewVtable, reinterpret_cast<const void*>(kTribeMainViewVftable),
           sizeof(g_viewVtable));
    constexpr int kSlots[kViewMouseSlotCount] = {
        kViewMouseLeftDown, kViewMouseLeftMove, kViewMouseLeftUp, kViewMouseLeftDblClick,
        kViewMouseRightDown, kViewMouseRightMove, kViewMouseRightUp};
    constexpr ViewMouseHook kWrappers[kViewMouseSlotCount] = {
        ViewMouseLeftDownHook, ViewMouseLeftMoveHook, ViewMouseLeftUpHook,
        ViewMouseLeftDblClickHook, ViewMouseRightDownHook, ViewMouseRightMoveHook,
        ViewMouseRightUpHook};
    for (int i = 0; i < kViewMouseSlotCount; ++i) {
        g_viewMouseOriginals[i] = reinterpret_cast<ViewMouseAction>(g_viewVtable[kSlots[i]]);
        g_viewVtable[kSlots[i]] = reinterpret_cast<DWORD>(kWrappers[i]);
    }
    g_viewSetRect1Original =
        reinterpret_cast<ViewSetRectAction>(g_viewVtable[kViewSetRect1]);
    g_viewVtable[kViewSetRect1] = reinterpret_cast<DWORD>(MainViewSetRect1Hook);
    g_viewPointingAtOriginal =
        reinterpret_cast<ViewPointingAtAction>(g_viewVtable[kViewPointingAt]);
    g_viewVtable[kViewPointingAt] = reinterpret_cast<DWORD>(ViewPointingAtHook);
    g_viewIsInsideOriginal =
        reinterpret_cast<ViewIsInsideAction>(g_viewVtable[kViewIsInside]);
    g_viewVtable[kViewIsInside] = reinterpret_cast<DWORD>(ViewIsInsideHook);
    g_viewDeleteOriginal =
        reinterpret_cast<ViewVecDelDtorAction>(g_viewVtable[kViewVecDelDtor]);
    g_viewVtable[kViewVecDelDtor] = reinterpret_cast<DWORD>(ViewDeleteHook);
    writeDword(static_cast<DWORD>(kTribeMainViewVftableStore),
               reinterpret_cast<DWORD>(g_viewVtable));
}

void* __fastcall ViewDeleteHook(void* view, void*, unsigned int flags)
{
    auto* rge_view = static_cast<RGE_View*>(view);
    // Drop ownership before the original destructor tears alt_render_area down
    // with the view; the next wheel recreates the buffer for the active view.
    if (rge_view->alt_render_area == g_altArea) {
        g_altArea = nullptr;
        g_screenArea = nullptr;
    }
    g_altActive = false;
    // The world the zoom state described is gone with the view: settle at 1x so
    // the next view starts coherent and the next wheel anchors from there.
    g_targetScale = kScaleOne;
    g_transitionStartScale = kScaleOne;
    g_transitionStartTime = GetTickCount() - kZoomTransitionMilliseconds;
    g_settlePending = false;
    g_zoomLevel = 0;
    g_relayoutPending = false;
    // The next view recaptures its own viewport: a gameplay-to-editor switch
    // must not reuse the previous session's extent or origin.
    g_viewportX = 0;
    g_viewportY = 0;
    g_viewportW = 0;
    g_viewportH = 0;
    Log("[GB Gameplay Zoom] main view deleted: zoom state reset to 1x.\r\n");
    return g_viewDeleteOriginal(view, flags);
}

// Zoom-aware replacement for RGE_Diamond_Map::draw_view_rect (00456F90).
// Recomputes the cached minimap viewport rect when the camera or the zoom scale
// changes; the rect reflects the visible crop rather than the full viewport.
void __fastcall RGE_Diamond_Map__draw_view_rect_zoom(RGE_Diamond_Map* map, void*)
{
    if (!map || !map->player) return;
    RGE_Player* player = map->player;
    const std::uint32_t scale = CurrentScale();

    // The camera tracks the visible crop centre, so it anchors the rect directly.
    const int anchorX = static_cast<int>(player->view_x);
    const int anchorY = static_cast<int>(player->view_y);

    static std::uint32_t cachedScale = 0;
    if (static_cast<__int16>(anchorX) != map->view_col
        || static_cast<__int16>(anchorY) != map->view_row
        || scale != cachedScale) {
        if ((anchorX & 0x8000u) != 0) return;
        RGE_Map* world = map->map;
        if (!world || static_cast<__int16>(anchorX) >= world->map_width) return;
        if ((anchorY & 0x8000u) != 0 || static_cast<__int16>(anchorY) >= world->map_height) return;

        RGE_Map_Tile_Row* row = &map->map_tile_rows[static_cast<__int16>(anchorY) - 1
            + map->map_wid - static_cast<__int16>(anchorX)];
        __int16 top = static_cast<__int16>(anchorY);
        if (static_cast<__int16>(anchorX) < top)
            top = static_cast<__int16>(anchorX);
        const double anchorPxY = static_cast<double>(top)
            * (row->ratio >= 1.0 ? row->draw_step : row->ratio);
        const __int16 anchorMinimapY = static_cast<__int16>(
            row->image_line + map->pnl_y + map->map_image_start_y);
        const __int16 anchorMinimapX = static_cast<__int16>(static_cast<std::int64_t>(anchorPxY)
            + map->pnl_x + map->map_image_lines[row->image_line].start_x);

        __int16 cols = 0;
        __int16 rows = 0;
        // get_max_size returns max_col_num/max_row_num, derived by
        // calc_draw_vars from the panel extent — which RelocViewportForScale
        // scales at every rung — so the rect below already spans the visible
        // crop with no per-scale adjustment.
        RGE_View__get_max_size(map->main_view, &cols, &rows);

        const double anchorPxX = anchorMinimapX;
        const int halfCols = cols / 2;
        map->view_rect.left = static_cast<LONG>(
            anchorPxX - static_cast<double>(halfCols) * map->map_col_ratio);
        map->view_rect.top = static_cast<LONG>(
            static_cast<double>(anchorMinimapY) - static_cast<double>(rows) * map->map_row_ratio);
        map->view_rect.right = static_cast<LONG>(
            static_cast<double>(halfCols + 2) * map->map_col_ratio + anchorPxX);
        map->view_rect.bottom = static_cast<LONG>(
            static_cast<double>(rows + 4) * map->map_row_ratio + static_cast<double>(anchorMinimapY));
        map->view_col = static_cast<__int16>(anchorX);
        map->view_row = static_cast<__int16>(anchorY);
        cachedScale = scale;
    }

    int yRow = map->view_rect.top;
    int yShadow = yRow + 1;
    const LONG yBottom = map->view_rect.bottom;
    for (; yRow <= yBottom; ++yRow, ++yShadow) {
        const int imageTop = map->pnl_y + map->map_image_start_y;
        if (yRow < imageTop || yRow > map->pnl_y + map->map_image_hgt + map->map_image_start_y - 1)
            continue;
        const int right = map->view_rect.right;
        const int left = map->view_rect.left;
        RGE_Map_Image_Line* line = &map->map_image_lines[yRow - map->pnl_y - map->map_image_start_y];
        if (yRow == map->view_rect.top || yRow == map->view_rect.bottom) {
            const int lineStart = line->start_x + map->pnl_x;
            const int lineEnd = lineStart + line->line_len;
            if (left < lineEnd && right >= lineStart) {
                int x0 = left < lineStart ? lineStart : left;
                int x1 = right >= lineEnd ? lineEnd - 1 : right;
                const int count = x1 - x0 + 1;
                TDrawArea__DrawHorzLine(map->render_area, x0 + 1, yShadow, count, 0);
                TDrawArea__DrawHorzLine(map->render_area, x0, yRow, count, 0xFF);
            }
        } else {
            const int lineStart = line->start_x + map->pnl_x;
            const int lineEnd = lineStart + line->line_len;
            if (left < lineEnd && left >= lineStart) {
                TDrawArea__SetPixel(map->render_area, left + 1, yShadow, 0);
                TDrawArea__SetPixel(map->render_area, left, yRow, 0xFF);
            }
            if (right < lineEnd && right >= lineStart) {
                TDrawArea__SetPixel(map->render_area, right + 1, yShadow, 0);
                TDrawArea__SetPixel(map->render_area, right, yRow, 0xFF);
            }
        }
    }
}

TRIBE_Main_View* get_view() {
    TPanel* top_panel = TPanelSystem__getTop(panel_system);
    switch ((DWORD)top_panel->vfptr)
    {
    case 0x00661C50:
        return ((TRIBE_Screen_Sed*)top_panel)->main_view;
    case 0x0065FE48:
        return ((TRIBE_Screen_Game*)top_panel)->main_view;
    default:
        return nullptr;
    }
}

// Transcription for the scroll-drag cursor reel-back sites (kCursorSnapSites):
// vanilla converts the crop-space mouse_down anchor with ClientToScreen and
// pins the cursor there. While the alt frame is active, un-map the anchor to
// window space first and redo the conversion from the view's own fields — the
// call-site arguments are already the screen coordinates of the WRONG client
// point, so they are only carried for the passthrough. Anchored on the active
// screen's main view: the reel-back belongs to its scroll drag, and a null
// view or mapping failure (mid-layout transient) falls back to vanilla.
BOOL __fastcall HookedCursorAnchorSnap(void*, void*, int x, int y) {
    if (g_altActive) {
        if (TRIBE_Main_View* view = get_view()) {
            if (view->render_area) {
                LONG anchorX = view->mouse_down_x;
                LONG anchorY = view->mouse_down_y;
                if (unmapZoomedPoint(&anchorX, &anchorY)) {
                    POINT point = { anchorX, anchorY };
                    if (ClientToScreen(view->render_area->Wnd, &point))
                        return SetCursorPos(point.x, point.y);
                }
            }
        }
    }
    return SetCursorPos(x, y);
}

// Render extent for one viewport side at a scale: side/scale rounded up,
// in 16.16. Both operands are validated positive, so the result is >= 1.
LONG ExtentForScale(LONG side, std::uint32_t scale) {
    return static_cast<LONG>((static_cast<std::int64_t>(side) * kScaleOne + scale - 1) / scale);
}

// Relocates the main view (and its buffers) so the render extent matches the
// visible window at the target scale: enlarged for sub-1x, shrunk for s > 1
// (the engine renders only the crop the present magnifies), window-sized at
// 1x. Idempotent per size; the camera is untouched (the present resamples the
// buffer centre, where the camera always renders).
void RelocViewportForScale(std::uint32_t targetScale) {
    TRIBE_Main_View* view = get_view();
    if (!view || !view->save_area1 || !view->render_area) return;

    // Re-apply the vtable patch here, at first use: writing it at DLL init is
    // too early — the exe's own startup patching runs after us and restores
    // the vanilla table, silently wiping the wrappers. Idempotent.
    //InstallViewHooks();

    // Same capture as the first drawn frame; still needed when the first
    // wheel beats the first draw. The structs share the TPanel layout prefix.
    CaptureViewport((RGE_Main_View*)view);
    if (!g_viewportW || !g_viewportH) return;

    // While a transition is running, the buffers must cover the whole animated
    // range: zooming in reveals progressively less world, so the extent is
    // sized for the smaller of the target and the transition start scale.
    // Once settled (or when snapping for a popup), the target alone applies.
    const std::uint32_t sizingScale = CurrentScale() != targetScale
        ? std::min<std::uint32_t>(targetScale, g_transitionStartScale)
        : targetScale;
    // The extent follows the scale at every rung — viewport/scale rounded up:
    // enlarged below 1x, shrunk above 1x, viewport-sized at 1x.
    LONG neededW = ExtentForScale(g_viewportW, sizingScale);
    LONG neededH = ExtentForScale(g_viewportH, sizingScale);

    // The alt composition surface must exist before any use_alt frame; create
    // it on first use and keep it resized with the view thereafter.
    if (!g_altArea) {
        g_altArea = (TDrawArea*)operator_new_internal(sizeof(TDrawArea));
        TDrawArea__TDrawArea(g_altArea, "ZoomAltBuffer", 1);
        TDrawArea__Init(g_altArea, view->render_area->DrawSystem, neededW, neededH, 1, 0);
    } else if (g_altArea->Width != neededW || g_altArea->Height != neededH) {
        // SetSize tail-calls SetFloatOffsets with the area's persisted float
        // scroll deltas; a delta persisted at a taller extent exceeds the new
        // height and the first DisplayOffsets read goes past the row table
        // (the crash at 00473337). Zero them before the resize;
        // create_surfaces settles them to zero anyway.
        g_altArea->Float_X_Delta = 0;
        g_altArea->Float_Y_Delta = 0;
        TDrawArea__SetSize(g_altArea, neededW, neededH, 0);
    }
    // TDrawArea::SetSize/Init cannot report failure: a surface DDraw refuses
    // (the extent crossing the driver's surface caps — a large window at deep
    // zoom-out — or an allocation failure) still leaves Width/Height at the
    // requested values with a null DrawSurface. The panel must never claim an
    // extent the buffer cannot back: the re-layout below re-creates save_area1,
    // spans and pick lists for that extent, and their row-pointer math then
    // reads past the old tables. Verify the surface and fall back to the
    // viewport extent — provably creatable, it is the engine's own 1x surface.
    if (!g_altArea->DrawSurface) {
        char line[128]{};
        std::snprintf(line, sizeof(line),
                      "[GB Gameplay Zoom] alt surface refused at %ldx%ld, clamping extent to %ldx%ld\r\n",
                      neededW, neededH,
                      std::min<LONG>(neededW, g_viewportW), std::min<LONG>(neededH, g_viewportH));
        Log(line);
        neededW = std::min<LONG>(neededW, g_viewportW);
        neededH = std::min<LONG>(neededH, g_viewportH);
        g_altArea->Float_X_Delta = 0;
        g_altArea->Float_Y_Delta = 0;
        TDrawArea__SetSize(g_altArea, neededW, neededH, 0);
        if (!g_altArea->DrawSurface) {
            // No surface at all: abandon the alt path entirely — vanilla
            // rendering on the engine's own surfaces, no relocation.
            Log("[GB Gameplay Zoom] alt surface unavailable, zoom disabled.\r\n");
            view->use_alt_render_area = 0;
            g_altActive = false;
            return;
        }
    }
    if (!g_screenArea) g_screenArea = view->render_area;
    view->alt_render_area = g_altArea;
    view->use_alt_render_area = 1;
    g_altActive = true;

    // Re-anchor the panel to (0,0) whenever the layout drifts: the world
    // renderer bakes the panel origin into its tile coordinates (RGE_View::update
    // reads render_rect.left/top) while the alt buffer is 0-based, so a nonzero
    // origin overruns the buffer and crashes. The origin test is the only
    // trigger at 1x, where the extent equals the vanilla size. The visible
    // viewport keeps its place via the captured origin — present destination,
    // mouse gates.
    const bool extentChanged = view->pnl_wid != neededW || view->pnl_hgt != neededH;
    const bool panelMisplaced = view->render_rect.left != 0 || view->render_rect.top != 0;
    if (extentChanged || panelMisplaced) {
        char line[128]{};
        std::snprintf(line, sizeof(line), "[GB Gameplay Zoom] reloc %ldx%ld -> %ldx%ld\r\n",
                      static_cast<LONG>(view->pnl_wid), static_cast<LONG>(view->pnl_hgt), neededW, neededH);
        Log(line);
        // The re-layout re-creates save_area1 at the new extent; zero its
        // float-scroll deltas first (same SetFloatOffsets hazard as the alt
        // resize above).
        view->save_area1->Float_X_Delta = 0;
        view->save_area1->Float_Y_Delta = 0;
        // Direct call to the saved original: going through the vftable would
        // re-enter the slot-3 layout hook, which would capture the relocated
        // (0,0) rect as a vanilla viewport and flag another relayout.
        g_viewSetRect1Original(view, 0, 0, neededW, neededH);   // panel + buffers + spans + camera cache
        // set_rect points the mouse game window at the new rect; pin it back
        // to the visible viewport so the cursor does not draw over the UI band.
        if (TMousePointer* mouse_pointer = (*base_game)->mouse_pointer) {
            TMousePointer__set_game_window(mouse_pointer, g_viewportX, g_viewportY,
                                           g_viewportX + g_viewportW,
                                           g_viewportY + g_viewportH);
        }
    }
    // clip_rect is the buffer-space clamp rect for bound_point (scroll-drag
    // anchors): track the extent at every scale. Input acceptance does not use
    // it — the slot-54 is_inside wrapper answers dispatch with the viewport.
    view->clip_rect.left = 0;
    view->clip_rect.top = 0;
    view->clip_rect.right = neededW - 1;
    view->clip_rect.bottom = neededH - 1;

    view->vfptr->set_redraw(view, 2);
}

// Applies a zoom ladder level: recomputes the scale from the index and starts
// the animated transition when it differs from the active one. The zoom entry
// points called from the game's own message handling funnel through here.
void SetZoomLevel(int level) {
    level = std::clamp(level, kZoomLevelMin, kZoomLevelMax);
    const std::uint32_t scale = ScaleForZoomLevel(level);
    g_zoomLevel = level;
    if (scale == g_targetScale) return;
    g_transitionStartScale = CurrentScale();
    g_targetScale = scale;
    g_transitionStartTime = GetTickCount();
    g_settlePending = true;
    RelocViewportForScale(scale);
    char line[96]{};
    std::snprintf(line, sizeof(line), "[GB Gameplay Zoom] Scale changed to %.2fx.\r\n",
                  static_cast<double>(scale) / kScaleOne);
    Log(line);
}

// The frame-entry zoom layout tick: applies a finished transition's settle and
// a resize burst's deferred relocation. The hooked call site sits at the entry
// of the view's frame — after all layout passes have completed and before
// RGE_View::draw locks or renders into any surface — so a relocation here
// composes cleanly into the frame that follows. Relocating inside frame
// composition (in HookedDrawView, which runs with the surfaces already
// locked) flickers, and the message pump is not a carrier: it runs once per
// message rather than once per frame, and the editor's blocking GetMessage
// loop never reaches the PeekMessageA site at all.
void __fastcall HookedMainViewDraw(RGE_Main_View* view, void*) {
    if (g_settlePending && CurrentScale() == g_targetScale) {
        g_settlePending = false;
        RelocViewportForScale(g_targetScale);
    } else if (g_relayoutPending) {
        g_relayoutPending = false;
        RelocViewportForScale(CurrentScale());
    }
    RGE_View__draw((RGE_View*)view);
}
}

bool remapZoomPoint(LONG* x, LONG* y) {
    return mapZoomedPoint(x, y);
}

// Zoom entry points for the game's input handling (rundll.cpp wndproc):
// Ctrl+wheel steps one ladder rung, Ctrl+Backspace snaps back to the default.
void zoom_in() {
    SetZoomLevel(g_zoomLevel + 1);
}

void zoom_out() {
    SetZoomLevel(g_zoomLevel - 1);
}

// Snaps to the default 1x without the animated transition, mirroring the
// view-delete reset.
void zoom_default() {
    if (g_zoomLevel == 0) return;
    g_zoomLevel = 0;
    g_targetScale = kScaleOne;
    g_transitionStartScale = kScaleOne;
    g_transitionStartTime = GetTickCount() - kZoomTransitionMilliseconds;
    g_settlePending = false;
    RelocViewportForScale(kScaleOne);
    Log("[GB Gameplay Zoom] Scale reset to default 1x.\r\n");
}

#pragma optimize( "s", on )
void initializeGameplayZoom(HMODULE module) {
    SetLogPath(module);
    // Present threading mode: 4+ cores run the MT present with the full blend
    // window restored; fewer cores keep the reduced-window single-threaded
    // path. Worker pool = cores - 2 (the main thread participates as one more
    // compute thread), capped so huge machines don't spawn a small army.
    const unsigned int cores = getAffinityCount();
    g_presentMt = cores >= 4;
    g_presentWorkerTarget = g_presentMt
        ? static_cast<int>(cores - 2 < kPresentMaxWorkers ? cores - 2 : kPresentMaxWorkers)
        : 0;
    if (g_presentWorkerTarget < 1) g_presentMt = false;
    g_mixFracLow = static_cast<std::uint8_t>(g_presentMt ? 96 : 110);
    g_mixFracHigh = 160;
    // The band-context array is a static invariant; pin it now so no frame
    // path can ever run against a stale/null ctxs pointer.
    g_presentFrame.ctxs = g_presentBandCtxs;
    {
        char line[160]{};
        std::snprintf(line, sizeof(line),
                      "[GB Zoom] present threading: %u cores, mt %d, workers %d, blend window [%d, %d]\r\n",
                      cores, g_presentMt ? 1 : 0, g_presentWorkerTarget,
                      g_mixFracLow, g_mixFracHigh);
        Log(line);
    }
    setHookCall((void*)kDrawViewCall, HookedDrawView);
    // The frame-entry zoom layout tick: runs at the entry of the view's frame,
    // before any surface is locked or rendered, in gameplay and the editor
    // alike — the settle and the deferred relocations ride on it.
    setHookCall((void*)kMainViewDrawCall, HookedMainViewDraw);
    // The scroll-drag cursor reel-back sites: the anchor must be un-mapped from
    // crop space before the screen conversion while zoomed (wall-build drag).
    for (const std::uintptr_t site : kCursorSnapSites) {
        setHookCall((void*)site, HookedCursorAnchorSnap);
        writeNops(static_cast<DWORD>(site + 5), 1);
    }
    // World-space get_mouse_pos consumers pick world tiles with these
    // coordinates, so their call sites get the crop-mapped transcription; the
    // UI hover path tests window-space panel rects and keeps the raw one.
    setHookCall((void*)kTribeOutlineGetMousePosCall, RGE_Base_Game__get_mouse_pos_zoom);
    setHookCall((void*)kViewOutlineGetMousePosCall, RGE_Base_Game__get_mouse_pos_zoom);
    setHookCall((void*)kPaintBrushGetMousePosCall, RGE_Base_Game__get_mouse_pos_zoom);
    setHookCall((void*)kPointingAtGetMousePosCall, RGE_Base_Game__get_mouse_pos_raw);
    setHook((void*)kGetCursorPosition, RGE_View__Get_Cursor_Position_zoom);
    InstallViewHooks();
    setHook((void*)kDrawViewRect, RGE_Diamond_Map__draw_view_rect_zoom);
    Log("[GB Gameplay Zoom] Gameplay and minimap hooks installed.\r\n");
}
#pragma optimize( "", on )
