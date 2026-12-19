// rendertiming.cpp — stage-level timing instrumentation for the Genie world
// renderer. Answers "which stages need parallelizing" with measurements, not
// guesses: every stage of the frame identified in docs/rendering-mt-analysis.md
// gets a QPC pair, a call count and a periodic report.
//
// GATED BY EFPATCH_RENDER_TIMING (stdafx.h): production builds compile the
// measurement layer out — the QPC pairs, the buckets, the per-second report
// and the deadlock-hunt trace all vanish. What stays in BOTH configurations:
// the MT-routing hooks the enhancements need (frame_reset for P1, the
// compose span-walk routing + mask bounds, the stage-8 journaling sites) and
// the timing bridges other modules report through (rendertiming_cm_add).
// The game-screen async present is a FEATURE, not instrumentation — it lives
// in presentasync.cpp.
//
// Hook mechanics — two kinds:
//
// 1. Prologue-replay trampolines (function entry): the first `stolen` bytes of
//    the original function are copied into executable scratch memory and
//    followed by a jump back to original+stolen; the function entry itself is
//    patched with a jump to our wrapper. The wrapper accumulates timing and
//    calls the trampoline, which replays the original prologue and falls
//    through into the original body. The `stolen` length for every target was
//    verified instruction-by-instruction against battlegrounds_x2.lst (from
//    the listing's address deltas); the shared installer (hooktramp.cpp)
//    re-checks the bytes at runtime with a small instruction-length decoder
//    and refuses to hook if the prologue does not decode into exactly
//    `stolen` bytes.
//
// 2. Call-site wrappers (inside RGE_View::view_function_terrain, the linear
//    world renderer): setHookCall retargets one call instruction to a wrapper
//    that times the stage and calls the original callee through the idb
//    pointer. Used for stages that have no function boundary of their own
//    (the ASMDraw_Sprite replay passes) or whose attribution must exclude
//    other callers (pick1 has 35 call sites; only the in-frame one counts).
//
// ABI notes for the wrappers: the engine is 32-bit MSVC __thiscall, so entry
// wrappers are __fastcall(this, void*) — identical stack layout (the same
// pattern zoom.cpp uses). Stack arguments are 4-byte slots: byte/word args
// ride the low half of a slot (matching the engine's movzx+push sequences),
// and view_function_terrain's 16-byte tagRECT argument is declared as four
// LONGs rather than a by-value struct — a fastcall aggregate > 8 bytes would
// marshal as a pointer, which the engine's by-value stack block is not.
//
// Everything runs on the engine's single render thread, so the accumulators
// are plain adds; the zoom present workers never call any hooked function.
// Overhead is one QPC pair per measured call (~50 ns) — negligible next to a
// per-frame stage, and per-call averages are reported alongside counts so
// tiny-span rows (AddMiniList et al.) can be read with that in mind.
//
// [REPORT-IO] the report batches its output into ONE WriteFile per window
// (the per-line CreateFileA/WriteFile/CloseHandle rounds cost ~60 ms per
// window late-session — the ~1 Hz stutter), and the tick QPC-wraps itself
// into the "[RT]   report io" row (one window behind; window counters, not
// Buckets — the tick zeroes the buckets after Report runs).

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <intrin.h>

#include "rendertiming.h"
#include "presentasync.h"
#include "hooktramp.h"
#include "bandpool.h"
#include "slpblit.h"
#include "spritereplay.h"
#include "compose.h"
#include "clipmask.h"

namespace {

// ---------------------------------------------------------------------------
// Addresses (supported x2 executable, same base the zoom patch targets).

// --- entry hooks that carry MT-enhancement routing (always installed) ---
constexpr std::uintptr_t kViewDraw = 0x0060B590;             // RGE_View::draw (frame_reset for P1)
constexpr std::uintptr_t kPtrSpanCopy = 0x004738F0;          // TDrawArea::PtrSpanCopy (compose MT routing)
constexpr std::uintptr_t kMergeAlign = 0x005481A0;           // TSpan_List_Manager::Merge_n_Align (compose mask bounds)

#ifdef EFPATCH_RENDER_TIMING
// --- entry hooks that carry MEASUREMENT only (compiled out of production) ---
constexpr std::uintptr_t kViewUpdate = 0x0060BCC0;           // RGE_View::update
constexpr std::uintptr_t kDrawView = 0x0060BF40;             // RGE_View::draw_view
constexpr std::uintptr_t kVft = 0x0060DBE0;                  // RGE_View::view_function_terrain
constexpr std::uintptr_t kDrawTile = 0x0060FE60;             // RGE_View::draw_tile
constexpr std::uintptr_t kTerrainShape = 0x00610BB0;         // RGE_View::draw_terrain_shape
constexpr std::uintptr_t kShapeDraw = 0x005430C0;            // TShape::shape_draw
constexpr std::uintptr_t kShapeMirror = 0x00543270;          // TShape::shape_mirror
constexpr std::uintptr_t kOLDraw = 0x00496E80;               // RGE_Map::OL_Draw
constexpr std::uintptr_t kCacheTile = 0x004973E0;            // RGE_Map::GetCachedDynamicTile
constexpr std::uintptr_t kNonAlphaBlend = 0x0060A320;        // RGE_View::NonAlphaBlendTiles
constexpr std::uintptr_t kAlphaBlend = 0x0060A4D0;           // RGE_View::AlphaBlendTiles
constexpr std::uintptr_t kUpdateRenderPtrs = 0x0060F550;     // RGE_View::Update_Render_Pointers
constexpr std::uintptr_t kOverlayMemCopy = 0x00473A40;       // TDrawArea::OverlayMemCopy
constexpr std::uintptr_t kQueuedBlit = 0x0060B4B0;           // RGE_View::ProcessQueuedBlit
constexpr std::uintptr_t kAddDrawNode = 0x00614000;          // DClipInfo_List::AddDrawNode
constexpr std::uintptr_t kAddShapeAlign = 0x00547C90;        // TSpan_List_Manager::AddShape_Align
constexpr std::uintptr_t kAddMiniList = 0x00547EE0;          // TSpan_List_Manager::AddMiniList
constexpr std::uintptr_t kSubMiniList = 0x00547F30;          // TSpan_List_Manager::SubtractMiniList
constexpr std::uintptr_t kParticleList = 0x00549090;         // RGE_Sprite_Particle_System::draw_list

// --- call-site hooks inside view_function_terrain (0x60DBE0..0x60F550) ---
constexpr std::uintptr_t kStage4NormalSite = 0x0060EB83;     // call ASMDraw_Sprite (levels 0-5, normal pass)
constexpr std::uintptr_t kStage4FogSite = 0x0060EBDD;        // call ASMDraw_Sprite (levels 0-5, fog pass)
constexpr std::uintptr_t kPickTileSite = 0x0060ECA8;         // call RGE_View::Pick_Tile
constexpr std::uintptr_t kPick1Site = 0x0060ED72;            // call RGE_Main_View::pick1
constexpr std::uintptr_t kPickTouchedSite = 0x0060EDC4;      // call RGE_View::pick_touched_object

// [P4-split] the six mask-add call sites INSIDE the stage5 bracket
// (Merge_n_Align return 0x0060EFF3 -> compose prep 0x0060F1C7), verified
// against the listing: the rect-fill AddSpan loops (the futur/prior-side
// preamble blocks) and the no-match branches of the two compare loops.
// Retargeting these derives compare-vs-build without the flow-redirect
// detour §5.6 assumed necessary for instrumentation.
constexpr std::uintptr_t kS5AddSpanA = 0x0060F030;           // call TSpan_List_Manager::AddSpan (rect fill 1)
constexpr std::uintptr_t kS5AddSpanB = 0x0060F079;           // call TSpan_List_Manager::AddSpan (rect fill 2)
constexpr std::uintptr_t kS5AddShapeA = 0x0060F108;          // call TSpan_List_Manager::AddShape_Align (loop 1 no-match)
constexpr std::uintptr_t kS5AddGdiA = 0x0060F11F;            // call RGE_View::Add_GDI_Clip_Mask (loop 1 no-match)
constexpr std::uintptr_t kS5AddShapeB = 0x0060F1A7;          // call TSpan_List_Manager::AddShape_Align (loop 2 no-match)
constexpr std::uintptr_t kS5AddGdiB = 0x0060F1B8;            // call RGE_View::Add_GDI_Clip_Mask (loop 2 no-match)

// --- second-round entry hooks: attributing the walk residual ---
constexpr std::uintptr_t kAddTiming = 0x004257A0;            // RGE_Base_Game::add_to_timing
// pick_best_target: core.cpp already reroutes the TRIBE override (0x005FD030)
// to the base implementation — both the entry (E9) and the vtable slot
// (writeDword 0x006692E8) point at RGE_Main_View::pick_best_target, so all
// calls funnel here. Hooking the funnel point avoids colliding with that
// patch and measures the work that actually runs.
constexpr std::uintptr_t kPickBestTarget = 0x00619FB0;       // RGE_Main_View::pick_best_target
constexpr std::uintptr_t kUpdateDispSel = 0x0060A900;        // RGE_View::update_display_selected_objects
constexpr std::uintptr_t kTileMaskNum = 0x0060FCC0;          // RGE_View::get_tile_mask_num

// --- third round: the stage-2 outline/pick path (the remaining walk
// residual suspect — draw_object_outline runs every gameplay frame and
// contains a full second tile walk) ---
constexpr std::uintptr_t kObjectOutline = 0x005FBE30;        // TRIBE_Main_View::draw_object_outline
constexpr std::uintptr_t kPickWalk = 0x0060CC00;             // RGE_View::pick
constexpr std::uintptr_t kGdiNodes = 0x006142C0;             // DClipInfo_List::AddGDINode

// --- terrain tile cache creation: TShape::TShape2 is called exclusively by
// the dynamic tile cache (initial pool fill in Init_Dynamic_Tile_Cache, the
// under-size allocate in GetCachedDynamicTile, and the eviction path's
// destroy+recreate) and once by the view's terrain-system init — so its call
// count is an exact "tile shapes created" counter: 0/frame means a fully warm
// cache, N/frame means N evict+recreate churns whose buffers then need a full
// recomposition (which shows up in the blend rows) ---
constexpr std::uintptr_t kTileCreate = 0x00542A60;           // TShape::TShape2

// --- frame-phase hooks: the update cycle OUTSIDE the world render. The
// engine's own profiler books these as add_to_timing categories (id 1 =
// handle_game_update, id 6 = Main_View::draw body - they surface in the
// "engine timers:" report lines); the QPC hooks below give them cycle
// resolution and add the main-loop iteration itself (the previously
// unaccounted gap between handle_idle entry and its update+paint children).
constexpr std::uintptr_t kGameIdle = 0x005EF300;            // TRIBE_Game::handle_idle - main-loop iteration body
constexpr std::uintptr_t kScreenPaint = 0x004F7E60;         // TRIBE_Screen_Game::handle_paint - paint orchestration
#endif // EFPATCH_RENDER_TIMING

// --- stage-8 call sites that carry P1 journaling routing (always
// retargeted; the wrappers below call the spritereplay paths and the
// vanilla callee regardless of the measurement layer) ---
constexpr std::uintptr_t kStage8SpriteSite = 0x0060F3AF;     // call ASMDraw_Sprite (levels 6-40 replay)
constexpr std::uintptr_t kStage8SpecialSite = 0x0060F4B3;    // call ASMSpecialDraw_Sprite (occluded replay)
constexpr std::uintptr_t kStage8GdiSite = 0x0060F4E7;        // call RGE_View::Draw_GDI_Object
constexpr std::uintptr_t kStage8UnlockSite = 0x0060F515;     // call TDrawArea::Unlock (vft tail —
                                                             // the [P1] band-join point: the
                                                             // stage-8 loop is complete and the
                                                             // frame is still render-locked)

// ASMSpecialDraw_Sprite lives at 0x006531E0; the slpblit dispatchers own the
// ASM fallback pointers now (rendertiming just routes through them).

#ifdef EFPATCH_RENDER_TIMING
// SDI_Capture_Info (0x77FA70): shape_draw runs in capture mode (records a
// DClipInfo node instead of blitting) while the tile walk collects objects.
int* g_sdiCaptureInfo = reinterpret_cast<int*>(0x77FA70);
#endif

#ifdef EFPATCH_RENDER_TIMING
// ---------------------------------------------------------------------------
// Timing plumbing (TickReport is forward declared here: the frame hook below
// drives the report tick).

void TickReport();
#endif

struct Bucket {
    std::uint64_t cycles;    // accumulated QPC counts
    std::uint64_t calls;
    std::uint64_t max_cycles;
};

enum {
    B_FrameDraw = 0,     // RGE_View::draw (whole world frame incl. scroll + zoom present)
    B_Update,            // RGE_View::update
    B_OverlayMemCopy,    // scroll blit (system-memory path)
    B_QueuedBlit,        // ProcessQueuedBlit (async DDraw; fires in draw AND in the walk)
    B_DrawViewWorld,     // draw_view(mode 0xA) — lock + world render
    B_DrawViewPick,      // draw_view(other modes)
    B_Vft,               // view_function_terrain
    B_DrawTile,          // per-tile recompose + blit
    B_TerrainShape,      // per-tile blit (fog + normal shape_draw passes)
    B_AlphaBlend,
    B_NonAlphaBlend,
    B_CacheTile,         // GetCachedDynamicTile
    B_OLDraw,            // object capture per tile
    B_AddDrawNode,       // per captured node
    B_AddMiniList,
    B_SubMiniList,
    B_ShapeDrawCapture,  // shape_draw with SDI_Capture_Info set
    B_ShapeDrawBlit,     // shape_draw direct blits (terrain rides inside TerrainShape)
    B_ShapeMirror,
    B_Particles,
    B_Stage4Normal,      // levels 0-5 replay, normal pass
    B_Stage4Fog,         // levels 0-5 replay, fog pass
    B_MergeAlign,        // stage 5 span merge
    B_AddShapeAlign,     // stage 5 per-sprite spans
    B_PtrSpanCopy,       // stage 6 compose
    B_UpdateRenderPtrs,  // stage 7
    B_Stage8Sprite,      // levels 6-40 replay
    B_Stage8Special,     // occluded-unit replay
    B_Stage8Gdi,
    B_Stage8Mt,          // [P1] band replay + main-list replay at the vft tail
                         // Unlock join (only while a capture joined; the A/B
                         // diff runs inside this window and inflates it —
                         // read timings with AB off)
    B_PickTile,
    B_Pick1,
    B_PickTouched,
    B_PickBestTarget,    // pick_best_target (indirect vfptr call, entry hook)
    B_UpdateDispSel,     // update_display_selected_objects
    B_TileMaskNum,       // get_tile_mask_num (~2 per tile; QPC overhead ~40 ns
                         // is significant vs the ~100 ns function — read the
                         // avg with that in mind)
    B_Stage5Region,      // bracket: Merge_n_Align return -> PtrSpanCopy entry
                         // (occlusion compares + master-mask building; both
                         // called once per frame, so the bracket is exact)
    B_WmPaint,           // [FRAME-PHASE] RGE_Base_Game::handle_paint 0x429830 -
                         // the WM_PAINT handler WALL that CONTAINS
                         // B_ScreenPaint: check_paint + the GetBltStatus
                         // spin-wait (mouse_blit_sync, up to 100 ms) + sound
                         // play_list + mouse erase/draw + the panel-tree
                         // paint + the present. Dispatched synchronously by
                         // the game-update tail (draw_window = UpdateWindow).
                         // Its difference vs B_ScreenPaint + B_Present is the
                         // unbooked wait/work (blit spin, sound, mouse).
    B_Present,           // [FRAME-PHASE] TDrawSystem::Paint 0x471CB0 - the
                         // PRESENT: DDraw Blt backbuffer -> primary with
                         // DDBLT_WAIT (partial-rect capable). Engine-booked
                         // as timings[3]. The one stage that reads only the
                         // finished backbuffer - the natural async-offload
                         // candidate (fence at next-frame render start).
    B_PresentFence,      // [PRESENT-ASYNC] the MAIN-THREAD STALL inside
                         // join_present() waiting for the worker's blit to
                         // complete (the WM_PAINT-entry fence + the mouse
                         // trio's pre-blit joins). 0 calls when async is
                         // off; the wall is the direct cost the async
                         // design trades against the off-thread blit.
    B_Stage5MaskAdd,     // mask-add share of the stage5 region: the six
                         // call sites inside the bracket (2x AddSpan rect
                         // fills, 2x AddShape_Align, 2x Add_GDI_Clip_Mask).
                         // compare = Stage5Region - Stage5MaskAdd — the
                         // §5.6 split without the mid-function detour
                         // (call-site retargets only, existing patch shape).
                         // [P4] once the clipmask flow-redirect is live the
                         // vanilla sites are dead; the BUILD share then lands
                         // here from clipmask.cpp (apply + serial GDI), keeping
                         // the derived compare line continuous.
    B_CmPhase1,      // [P4] clipmask MT phase 1: the compare bands (futur
                         // vs prior per y-line) + fork/join — the deferred
                         // item production. One entry per region.
    B_CmApply,       // [P4] clipmask MT phase 2+3: row expansion, counting
                         // sort, the row-band AddSpan apply (+fork/join).
                         // One entry per region.
    B_CmGdi,         // [P4] clipmask serial GDI tail: the deferred
                         // Add_GDI_Clip_Mask items through the original
                         // function. One entry per region.
    B_ObjectOutline,     // TRIBE_Main_View::draw_object_outline — the unmeasured
                         // vfptr stage-2 call: a full second tile walk via
                         // RGE_View::pick(0x28) plus check_placement
    B_PickWalk,          // RGE_View::pick — the pick-walk wrapper (mode 0x28
                         // hit tests over the tile grid)
    B_MousePoll,         // TMousePointer::Poll — every 4th diagonal line
    B_GdiNodes,          // DClipInfo_List::AddGDINode — obstruction outline nodes
    B_TileCreate,        // TShape::TShape2 — exact "tile shapes created"
                         // counter (cache growth + evict/recreate churn)
    B_GameIdle,          // TRIBE_Game::handle_idle — one main-loop iteration
                         // (update + paint + everything else); the frame
                         // period from the loop's own perspective
    B_ScreenPaint,       // TRIBE_Screen_Game::handle_paint — paint
                         // orchestration (drives the view/panel draws)
    B_COUNT
};

#ifdef EFPATCH_RENDER_TIMING
// RGE_Base_Game::add_to_timing categories (engine-accumulated, milliseconds):
// 11 wraps lazy TShape loads (disk I/O inside the draw loop — the prime hitch
// suspect), 17 wraps the pick block, 6/12 wrap the view frame itself.
constexpr int kTimingCategories = 32;
Bucket g_engineTiming[kTimingCategories];   // cycles = engine milliseconds

Bucket g_buckets[B_COUNT];     // per report window (render thread)
Bucket g_totals[B_COUNT];      // lifetime accumulators (render thread)

// Per-pool-worker rows for bucket_add (bandpool::this_thread_slot): any band
// worker that executes a wrapped site accumulates into its own row. The
// render thread merges the rows at the report tick — safe because every pool
// worker is parked behind the frame's join barrier between frames, so no
// worker is mid-add at merge time. Without this, the first MT path that
// touches a hooked site races plain uint64 accumulators (torn 64-bit RMWs on
// a 32-bit process included).
Bucket g_slotBuckets[bandpool::kMaxWorkers][B_COUNT];
Bucket g_slotTotals[bandpool::kMaxWorkers][B_COUNT];

std::uint32_t g_frames = 0;            // frames in the current window
std::uint64_t g_frameCycles = 0;       // sum of per-frame draw times in the window
std::uint64_t g_frameMaxCycles = 0;
std::uint64_t g_lifeFrames = 0;
std::uint64_t g_lifeFrameCycles = 0;
std::uint32_t g_windows = 0;

double g_msPerCount = 0.0;
std::uint64_t g_reportInterval = 0;    // QPC counts per window (~1000 ms)
std::uint64_t g_nextReport = 0;        // QPC of the next report
std::uint64_t g_mergeReturn = 0;       // stage-5 bracket anchor (Merge_n_Align return)
std::uint64_t g_s5AnchorClamps = 0;    // [P4] stale-anchor attributions clamped out
int g_s5AnchorClampLogs = 0;

void bucket_add(int b, std::uint64_t cycles) {
    const int slot = bandpool::this_thread_slot();
    if (slot >= 0) {
        Bucket& bucket = g_slotBuckets[slot][b];
        Bucket& total = g_slotTotals[slot][b];
        bucket.cycles += cycles;
        ++bucket.calls;
        if (cycles > bucket.max_cycles)
            bucket.max_cycles = cycles;
        total.cycles += cycles;
        ++total.calls;
        if (cycles > total.max_cycles)
            total.max_cycles = cycles;
        return;
    }
    Bucket& bucket = g_buckets[b];
    Bucket& total = g_totals[b];
    bucket.cycles += cycles;
    ++bucket.calls;
    if (cycles > bucket.max_cycles)
        bucket.max_cycles = cycles;
    total.cycles += cycles;
    ++total.calls;
    if (cycles > total.max_cycles)
        total.max_cycles = cycles;
}

// Merge the per-worker rows into the report/lifetime accumulators and zero
// them. Render thread only (called from TickReport; all workers parked).
void mergeWorkerSlots() {
    for (int s = 0; s < bandpool::kMaxWorkers; ++s) {
        for (int b = 0; b < B_COUNT; ++b) {
            Bucket& w = g_slotBuckets[s][b];
            if (!w.calls) continue;
            Bucket& d = g_buckets[b];
            d.cycles += w.cycles;
            d.calls += w.calls;
            if (w.max_cycles > d.max_cycles) d.max_cycles = w.max_cycles;
            Bucket& t = g_totals[b];
            t.cycles += w.cycles;
            t.calls += w.calls;
            if (w.max_cycles > t.max_cycles) t.max_cycles = w.max_cycles;
            w = Bucket{};
        }
    }
}
#endif // EFPATCH_RENDER_TIMING

// The master mask manager (view+0x194), stashed by RT_MergeAlign — its
// `this` IS the manager (the only Merge_n_Align call site, 0x0060EFEE,
// `mov ecx,[ebp+194h]`). The compose reads Min_Line/Max_Line/line-count
// from it to bound the span walk (see compose.cpp — the zoom-transition
// crash fix). Refreshed every frame before the compose runs. MT-routing
// state: stays in production builds.
TSpan_List_Manager* g_masterMask = nullptr;

// ---------------------------------------------------------------------------
// Log plumbing. The FILE is owned by presentasync (gb-render-timing.log,
// opened once at init, FILE_APPEND_DATA - every write appends; the per-line
// CreateFileA/WriteFile/CloseHandle rounds cost ~60 ms per report window
// late-session - the ~1 Hz stutter, fixed). rendertiming's Log() batches the
// report into one write per window on top of that.

// [REPORT-IO] batch buffer: armed ONLY around the report tick (TickReport is
// its sole arm/flush point, on the render/main thread between frames - chat
// commands and everything else Log() outside the armed region and write
// directly). 16 KB covers the worst-case window (~12 KB with the
// every-10th-window lifetime totals); an overflow degrades that one line to a
// direct write - bounded, never truncated.
char g_logBatch[16384]{};
std::size_t g_logBatchLen = 0;
bool g_logBatchArmed = false;

#ifdef EFPATCH_RENDER_TIMING
// Per-tick counters - window counters, NOT Buckets: TickReport zeroes
// g_buckets AFTER Report() has run, so anything accumulated inside the tick
// would be wiped before it could ever be printed. Scalars are
// snapshot-carried instead: Report() prints the PREVIOUS tick's values
// (one-window lag, unambiguous - the current tick's numbers are only complete
// after its flush). Runs on the render/main thread only (the present worker
// and the band workers never Log), so plain adds are safe.
std::uint64_t g_reportWallLast = 0;  // whole report-tick wall (Report + stamps + flush)
std::uint64_t g_reportWallSum = 0;
std::uint64_t g_reportWallMax = 0;
std::uint64_t g_reportTicks = 0;
std::uint64_t g_tickLogWrites = 0;   // file writes since the last snapshot
std::uint64_t g_tickLogCycles = 0;
std::uint64_t g_tickLogMax = 0;
std::uint64_t g_tickLogBytes = 0;
std::uint64_t g_lastLogWrites = 0;   // the previous tick's snapshot
std::uint64_t g_lastLogCycles = 0;
std::uint64_t g_lastLogMax = 0;
std::uint64_t g_lastLogBytes = 0;
#endif

void Log(const char* message) {
    const std::size_t length = std::strlen(message);
    if (g_logBatchArmed) {
        // +1 reserves the terminator byte: the batch is always
        // null-terminated (OutputDebugStringA on the flush block relies on
        // it), but the flush write NEVER uses strlen - it passes
        // g_logBatchLen explicitly (an unterminated strlen ran past the
        // report into stale bytes from previous windows and re-emitted them
        // - the interleaved/duplicated lifetime lines in the session log).
        if (length + 1 > sizeof(g_logBatch) - g_logBatchLen) {
            presentasync_log(message);   // overflow: degrade, never truncate
            return;
        }
        std::memcpy(g_logBatch + g_logBatchLen, message, length);
        g_logBatchLen += length;
        g_logBatch[g_logBatchLen] = '\0';
        return;
    }
    presentasync_log(message);
}

#ifdef EFPATCH_RENDER_TIMING
// [REPORT-IO] end of the armed region: ONE queued request for the whole
// report block - explicit length, never strlen.
void LogFlush() {
    if (!g_logBatchArmed) return;
    g_logBatchArmed = false;         // strays after this point write directly
    if (g_logBatchLen) {
        presentasync_log_ex(g_logBatch, g_logBatchLen);
        g_logBatchLen = 0;
    }
}
#endif

// ---------------------------------------------------------------------------
// Trampoline typedefs (thiscall member functions; the engine is 32-bit so
// every original is reached through a trampoline entry pointer).

using Fn_ViewDraw = void (__thiscall*)(RGE_View*);
using Fn_PtrSpanCopy = void (__thiscall*)(TDrawArea*, TDrawArea*, int, int, tagRECT*, unsigned __int8**);
using Fn_MergeAlign = void (__thiscall*)(TSpan_List_Manager*, TSpan_List_Manager*, TSpan_List_Manager*);

#ifdef EFPATCH_RENDER_TIMING
using Fn_ViewUpdate = void (__thiscall*)(RGE_View*);
using Fn_DrawView = void (__thiscall*)(RGE_View*, unsigned __int8, TDrawArea*);
using Fn_Vft = int (__thiscall*)(RGE_View*, unsigned __int8, tagRECT);
using Fn_DrawTile = int (__thiscall*)(RGE_View*, RGE_Tile*, unsigned __int8, int, int, int, int, unsigned __int8, int, int);
using Fn_TerrainShape = void (__thiscall*)(RGE_View*, int, int, TShape*, int, unsigned __int8, unsigned __int8, int, int);
using Fn_ShapeDraw = bool (__thiscall*)(TShape*, TDrawArea*, int, int, int, unsigned __int8*);
using Fn_OLDraw = void (__thiscall*)(RGE_Map*, RGE_Tile*, TDrawArea*, __int16, __int16, DClipInfo_List*, unsigned __int8);
using Fn_CacheTile = void (__thiscall*)(RGE_Map*, RGE_Tile*);
using Fn_BlendTiles = bool (__thiscall*)(RGE_View*, TShape*, int, TShape*, int, TShape*, int, int, int, int);
using Fn_UpdateRenderPtrs = void (__thiscall*)(RGE_View*);
using Fn_OverlayMemCopy = void (__thiscall*)(TDrawArea*, tagRECT*, tagRECT*, int, int, int, int);
using Fn_QueuedBlit = void (__thiscall*)(RGE_View*, int);
using Fn_AddDrawNode = DClipInfo_Node* (__thiscall*)(DClipInfo_List*, void*, Shape_Info*, int, int, int, int, unsigned __int8*, int, int, int, TShape*, int);
using Fn_AddShapeAlign = void (__thiscall*)(TSpan_List_Manager*, unsigned __int8*, Shape_Info*, int, int, int);
using Fn_MiniList = void (__thiscall*)(TSpan_List_Manager*, VSpanMiniList*, int, int);
using Fn_Particles = void (__thiscall*)(RGE_Sprite_Particle_System*, RGE_Sprite_Particle*, int, int, TDrawArea*, unsigned __int8);
using Fn_AddTiming = void (__thiscall*)(RGE_Base_Game*, int, unsigned int);
using Fn_PickBestTarget = RGE_Static_Object* (__thiscall*)(RGE_Main_View*, int, int, int*, __int16, int, RGE_Master_Action_Object*, RGE_Action_Object*, int);
using Fn_UpdateDispSel = void (__thiscall*)(RGE_View*);
using Fn_TileMaskNum = int (__thiscall*)(RGE_View*, int, int, int, int, unsigned int, bool);
using Fn_TileCreate = TShape* (__thiscall*)(TShape*, SLP_Template*);
using Fn_ObjectOutline = void (__thiscall*)(RGE_Main_View*);
using Fn_PickWalk = unsigned __int8 (__thiscall*)(RGE_View*, unsigned int, unsigned __int8, int, int, RGE_Pick_Info*, RGE_Static_Object*);
using Fn_GdiNodes = DClipInfo_Node* (__thiscall*)(DClipInfo_List*, int, int, int, int, int, int, int, int, int, int, int, int, int);
using Fn_GameIdle = int (__thiscall*)(TRIBE_Game*);
using Fn_ScreenPaint = int (__thiscall*)(TRIBE_Screen_Game*);
#endif

// trampoline entries, filled by installHooks in table order
void* g_tr_viewDraw;
void* g_tr_ptrSpanCopy;
void* g_tr_mergeAlign;
#ifdef EFPATCH_RENDER_TIMING
void* g_tr_viewUpdate;
void* g_tr_drawView;
void* g_tr_vft;
void* g_tr_drawTile;
void* g_tr_terrainShape;
void* g_tr_shapeDraw;
void* g_tr_shapeMirror;
void* g_tr_olDraw;
void* g_tr_cacheTile;
void* g_tr_nonAlphaBlend;
void* g_tr_alphaBlend;
void* g_tr_updateRenderPtrs;
void* g_tr_overlayMemCopy;
void* g_tr_queuedBlit;
void* g_tr_addDrawNode;
void* g_tr_addShapeAlign;
void* g_tr_addMiniList;
void* g_tr_subMiniList;
void* g_tr_particles;
void* g_tr_addTiming;
void* g_tr_pickBestTarget;
void* g_tr_updateDispSel;
void* g_tr_tileMaskNum;
void* g_tr_tileCreate;
void* g_tr_objectOutline;
void* g_tr_pickWalk;
void* g_tr_gdiNodes;
void* g_tr_gameIdle;
void* g_tr_screenPaint;
#endif

// The stage wrappers below route through slpblit's dispatchers (config-gated
// ASM-vs-ctx blitter plus the A/B verify mode) instead of calling the ASM
// entry points directly — see slpblit.cpp. Timing lands in the same buckets,
// so the before/after channel keeps working; A/B mode triples the cost by
// design and is for verification, not for timing reads.
//
// ASMDraw_Sprite (0x00651BC0) and ASMSpecialDraw_Sprite (0x006531E0) sit in
// the THIS_COD section; the dispatchers own the fallback pointers now.

#ifdef EFPATCH_RENDER_TIMING
// ---------------------------------------------------------------------------
// Call-site wrappers inside view_function_terrain.

// levels 0-5 replay (normal/fog passes) and levels 6-40 replay: __cdecl like
// the ASM callee, so the wrapper keeps the caller's stack contract exactly.
int __cdecl RT_Stage4Normal(void* slp, int x, int y, int width, int height,
                            int data_offset, int outline_offset, int fog) {
    const std::uint64_t start = qpc_now();
    const int result = slpblit::DispatchDraw_Sprite(slp, x, y, width, height, data_offset, outline_offset, fog);
    bucket_add(B_Stage4Normal, qpc_now() - start);
    return result;
}

int __cdecl RT_Stage4Fog(void* slp, int x, int y, int width, int height,
                         int data_offset, int outline_offset, int fog) {
    const std::uint64_t start = qpc_now();
    const int result = slpblit::DispatchDraw_Sprite(slp, x, y, width, height, data_offset, outline_offset, fog);
    bucket_add(B_Stage4Fog, qpc_now() - start);
    return result;
}
#endif // EFPATCH_RENDER_TIMING

// [P1] the stage-8 sprite site: while a capture is armed the draw is
// journaled (frozen blitter state + args + visible row span) and the band
// workers replay it at the vft tail Unlock join. MT-routing wrapper: stays
// in production builds, its timing compiles out.
int __cdecl RT_Stage8Sprite(void* slp, int x, int y, int width, int height,
                            int data_offset, int outline_offset, int fog) {
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
#endif
    if (spritereplay::journal_sprite(slp, x, y, width, height,
                                     data_offset, outline_offset, fog)) {
#ifdef EFPATCH_RENDER_TIMING
        bucket_add(B_Stage8Sprite, qpc_now() - start);
#endif
        return 0;
    }
    const int result = slpblit::DispatchDraw_Sprite(slp, x, y, width, height, data_offset, outline_offset, fog);
#ifdef EFPATCH_RENDER_TIMING
    bucket_add(B_Stage8Sprite, qpc_now() - start);
#endif
    return result;
}

#ifdef EFPATCH_RENDER_TIMING
// [P1-RING] the implementation behind the naked thunk below. The occluded
// node pointer arrives as the hidden first argument (see RT_Stage8Special).
// extern "C" so the thunk's inline asm can resolve the plain symbol name.
#endif
extern "C" int __cdecl RT_Stage8SpecialImpl(DClipInfo_Node* node, void* slp, int x, int y, int width, int height,
                                            int data_offset, int outline_offset, int fog) {
#ifdef EFPATCH_RENDER_TIMING
    // [P1] spec sub-pass draws are journaled INTO THE BAND WALK (they are
    // level-ordered content — deferring them put selection rings on top of
    // occluding units). The site fires thousands of times per frame in busy
    // scenes (the sub-pass loops over the occluded list), so a QPC pair per
    // call costs more than the journal itself (~30 ns measured vs ~60 ns of
    // clock reads). In journal mode, time a 1-in-16 sample and weight it
    // into the bucket: the avg column stays comparable, the max column
    // becomes 16x-quantized. Sequential mode keeps exact per-call timing.
    static unsigned int journal_seq = 0;   // render thread only
    const bool sample = (++journal_seq & 15u) == 0u;
    if (sample) {
        const std::uint64_t jstart = qpc_now();
        const bool journaled = spritereplay::journal_special(node, slp, x, y, width, height,
                                                             data_offset, outline_offset, fog);
        const std::uint64_t jcost = qpc_now() - jstart;
        if (journaled) {
            // 16x the sampled journal cost ≈ the unsampled calls' share; the
            // clock-read latency rides in both paths, so the avg stays honest
            bucket_add(B_Stage8Special, jcost * 16u);
            return 0;
        }
        // sequential: the journal attempt is tiny and the dispatch is the
        // real cost — time both exactly
        const std::uint64_t start = qpc_now();
        const int result = slpblit::DispatchSpecialDraw_Sprite(slp, x, y, width, height,
                                                               data_offset, outline_offset, fog);
        bucket_add(B_Stage8Special, jcost + (qpc_now() - start));
        return result;
    }
    if (spritereplay::journal_special(node, slp, x, y, width, height,
                                      data_offset, outline_offset, fog)) {
        bucket_add(B_Stage8Special, 0);   // count the call; cost rides in the weighted sample
        return 0;
    }
    // [SPEC-VERIFY] on vanilla frames, wrap the engine's spec draw to
    // ground-truth the ring-derived replay (see spritereplay)
    const bool sver = spritereplay::spec_verify_begin(node, slp, x, y, width, height,
                                                      data_offset, outline_offset, fog);
    const std::uint64_t start = qpc_now();
    const int result = slpblit::DispatchSpecialDraw_Sprite(slp, x, y, width, height, data_offset, outline_offset, fog);
    if (sver)
        spritereplay::spec_verify_end(node, slp, x, y, width, height,
                                      data_offset, outline_offset, fog);
    bucket_add(B_Stage8Special, qpc_now() - start);
    return result;
#else
    if (spritereplay::journal_special(node, slp, x, y, width, height,
                                      data_offset, outline_offset, fog))
        return 0;
    // [SPEC-VERIFY] on vanilla frames, wrap the engine's spec draw to
    // ground-truth the ring-derived replay (see spritereplay)
    const bool sver = spritereplay::spec_verify_begin(node, slp, x, y, width, height,
                                                      data_offset, outline_offset, fog);
    const int result = slpblit::DispatchSpecialDraw_Sprite(slp, x, y, width, height, data_offset, outline_offset, fog);
    if (sver)
        spritereplay::spec_verify_end(node, slp, x, y, width, height,
                                      data_offset, outline_offset, fog);
    return result;
#endif
}

#ifdef EFPATCH_RENDER_TIMING
// [P1-RING] the occluded node pointer is live in EDI at the spec call site
// (listing 0x0060F445: `mov edi, [eax+ecx*4]` loads Occluded_List[i]; the
// argument pushes before the 0x0060F4B3 call use only eax/ecx/edx). The
// naked thunk forwards it as the hidden first argument of the cdecl
// implementation; ebx/esi/edi/ebp pass through untouched and the trailing
// `ret` keeps the site's cdecl stack contract (the caller cleans its own
// 32 bytes of arguments).
//
// Push order: cdecl args are pushed right-to-left, so fog (last impl
// argument) goes first and the node (FIRST impl argument) goes LAST,
// immediately before the call. With EDI deferred to the end, every
// stack-argument push sits at the CONSTANT [esp+20h] (ESP and the target
// slot descend 4 bytes per push together). The impl sees:
//   [esp+4]=node, [esp+8]=slp, ... [esp+24h]=fog.
#endif
__declspec(naked) void __cdecl RT_Stage8Special(void) {
    _asm {
        push dword ptr [esp+20h]   ; fog           (last cdecl argument)
        push dword ptr [esp+20h]   ; outline_offset (offsets self-adjust per push)
        push dword ptr [esp+20h]   ; data_offset
        push dword ptr [esp+20h]   ; height
        push dword ptr [esp+20h]   ; width
        push dword ptr [esp+20h]   ; y
        push dword ptr [esp+20h]   ; x
        push dword ptr [esp+20h]   ; slp
        push edi                   ; node (first cdecl argument — pushed last)
        call RT_Stage8SpecialImpl
        add  esp, 24h              ; 9 pushed arguments
        ret
    }
}

// ---------------------------------------------------------------------------
// Trampoline typedefs (thiscall member functions; the engine is 32-bit so
// every original is reached through a trampoline entry pointer).
// (the typedefs live next to their wrapper groups above/below)

// trampoline entries, filled by installHooks in table order
// (g_tr_viewDraw / g_tr_ptrSpanCopy / g_tr_mergeAlign declared above)

// The world-frame entry: drops a leaked P1 capture, times the frame and
// drives the per-window report tick. MT-routing (frame_reset for P1) stays
// in production; the timing/tick compiles out.
void __fastcall RT_ViewDraw(RGE_View* view, void*) {
    spritereplay::frame_reset();   // drop a leaked P1 capture before the frame
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_ViewDraw>(g_tr_viewDraw)(view);
    const std::uint64_t cycles = qpc_now() - start;
    bucket_add(B_FrameDraw, cycles);
    g_frameCycles += cycles;
    g_lifeFrameCycles += cycles;
    if (cycles > g_frameMaxCycles)
        g_frameMaxCycles = cycles;
    ++g_frames;
    ++g_lifeFrames;
    TickReport();
#else
    reinterpret_cast<Fn_ViewDraw>(g_tr_viewDraw)(view);
#endif
}

#ifdef EFPATCH_RENDER_TIMING
void __fastcall RT_ViewUpdate(RGE_View* view, void*) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_ViewUpdate>(g_tr_viewUpdate)(view);
    bucket_add(B_Update, qpc_now() - start);
}

void __fastcall RT_DrawView(RGE_View* view, void*, unsigned __int8 mode, TDrawArea* area) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_DrawView>(g_tr_drawView)(view, mode, area);
    bucket_add(mode == 0xA ? B_DrawViewWorld : B_DrawViewPick, qpc_now() - start);
}

// The 16-byte tagRECT travels as a raw stack block (the caller writes it with
// sub esp,10h / mov [ecx]..), so the wrapper takes four LONG slots; a by-value
// struct in a fastcall wrapper would marshal as a pointer instead.
int __fastcall RT_Vft(RGE_View* view, void*, unsigned __int8 mode,
                      LONG rect_left, LONG rect_top, LONG rect_right, LONG rect_bottom) {
    tagRECT rect;
    rect.left = rect_left;
    rect.top = rect_top;
    rect.right = rect_right;
    rect.bottom = rect_bottom;
    // [P4] kill a stale stage5 anchor: some vft modes reach the compose
    // WITHOUT a Merge_n_Align in the same call (the render_terrain_mode==0
    // clear path), and the previous frame's anchor would then attribute a
    // whole frame period into B_Stage5Region. Merge_n_Align re-stamps it.
    g_mergeReturn = 0;
    const std::uint64_t start = qpc_now();
    const int result = reinterpret_cast<Fn_Vft>(g_tr_vft)(view, mode, rect);
    bucket_add(B_Vft, qpc_now() - start);
    return result;
}

int __fastcall RT_DrawTile(RGE_View* view, void*, RGE_Tile* tile, unsigned __int8 terrain_type,
                           int x, int y, int map_col, int map_row, unsigned __int8 visible,
                           int norm_draw, int fog_draw) {
    const std::uint64_t start = qpc_now();
    const int result = reinterpret_cast<Fn_DrawTile>(g_tr_drawTile)(
        view, tile, terrain_type, x, y, map_col, map_row, visible, norm_draw, fog_draw);
    bucket_add(B_DrawTile, qpc_now() - start);
    return result;
}

void __fastcall RT_TerrainShape(RGE_View* view, void*, int x, int y, TShape* shape, int index,
                                unsigned __int8 visible, unsigned __int8 draw_attribute,
                                int draw_normal, int draw_fog) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_TerrainShape>(g_tr_terrainShape)(
        view, x, y, shape, index, visible, draw_attribute, draw_normal, draw_fog);
    bucket_add(B_TerrainShape, qpc_now() - start);
}

bool __fastcall RT_ShapeDraw(TShape* shape, void*, TDrawArea* area, int x, int y, int shape_num,
                             unsigned __int8* color_table) {
    const bool capture = *g_sdiCaptureInfo != 0;
    const std::uint64_t start = qpc_now();
    const bool result = reinterpret_cast<Fn_ShapeDraw>(g_tr_shapeDraw)(
        shape, area, x, y, shape_num, color_table);
    bucket_add(capture ? B_ShapeDrawCapture : B_ShapeDrawBlit, qpc_now() - start);
    return result;
}

bool __fastcall RT_ShapeMirror(TShape* shape, void*, TDrawArea* area, int x, int y, int shape_num,
                               unsigned __int8* color_table) {
    const std::uint64_t start = qpc_now();
    const bool result = reinterpret_cast<Fn_ShapeDraw>(g_tr_shapeMirror)(
        shape, area, x, y, shape_num, color_table);
    bucket_add(B_ShapeMirror, qpc_now() - start);
    return result;
}

void __fastcall RT_OLDraw(RGE_Map* map, void*, RGE_Tile* tile, TDrawArea* area, __int16 x, __int16 y,
                          DClipInfo_List* list, unsigned __int8 fog_flag) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_OLDraw>(g_tr_olDraw)(map, tile, area, x, y, list, fog_flag);
    bucket_add(B_OLDraw, qpc_now() - start);
}

void __fastcall RT_CacheTile(RGE_Map* map, void*, RGE_Tile* tile) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_CacheTile>(g_tr_cacheTile)(map, tile);
    bucket_add(B_CacheTile, qpc_now() - start);
}

bool __fastcall RT_NonAlphaBlend(RGE_View* view, void*, TShape* dest, int dest_index,
                                 TShape* src1, int src_index1, TShape* src2, int src_index2,
                                 int index, int blend_to_use, int side_variant) {
    const std::uint64_t start = qpc_now();
    const bool result = reinterpret_cast<Fn_BlendTiles>(g_tr_nonAlphaBlend)(
        view, dest, dest_index, src1, src_index1, src2, src_index2, index, blend_to_use, side_variant);
    bucket_add(B_NonAlphaBlend, qpc_now() - start);
    return result;
}

bool __fastcall RT_AlphaBlend(RGE_View* view, void*, TShape* dest, int dest_index,
                              TShape* src1, int src_index1, TShape* src2, int src_index2,
                              int index, int blend_to_use, int side_variant) {
    const std::uint64_t start = qpc_now();
    const bool result = reinterpret_cast<Fn_BlendTiles>(g_tr_alphaBlend)(
        view, dest, dest_index, src1, src_index1, src2, src_index2, index, blend_to_use, side_variant);
    bucket_add(B_AlphaBlend, qpc_now() - start);
    return result;
}
#endif // EFPATCH_RENDER_TIMING

// [P3-RETRY] the stage-6 compose: RT_PtrSpanCopy routes to compose::run
// (the own span-walk copy, bandpool bands over disjoint rows) while P1 MT
// is active; the vanilla trampoline stays for MT-off frames. The 2026-12-13
// P3 band split — which called the ORIGINAL per band and broke rendering
// (TDrawArea::Lock never releases + Bits/Pitch/SetAccessOffsets rebasing) —
// is gone; the retry never calls the original from a band
// (docs/rendering-mt-analysis.md §5.3, cheatdll/compose.cpp).
// MT-routing wrapper: stays in production builds (compose is an MT
// enhancement), its timing compiles out.
void __fastcall RT_PtrSpanCopy(TDrawArea* area, void*, TDrawArea* dest, int dest_x, int dest_y,
                               tagRECT* src_rect, unsigned __int8** span_ptrs) {
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
    // stage-5 bracket: everything between Merge_n_Align's return and this
    // call — the futur-vs-prior occlusion compare loops and the master-mask
    // span building — is the prime suspect for the super-linear walk
    // residual at deep zoom (it scales with node count, not tile count)
    if (g_mergeReturn) {
        std::uint64_t delta = start - g_mergeReturn;
        // [P4] anchor hardening: attributions larger than 50 ms cannot be a
        // same-frame region (hitch frames aside, the region is sub-ms) —
        // they are stale anchors (skipped frames, mode changes) and poison
        // the window populations; clamp them out and count the event
        const std::uint64_t clamp = static_cast<std::uint64_t>(50.0 / g_msPerCount);
        if (delta > clamp) {
            ++g_s5AnchorClamps;
            if (g_s5AnchorClampLogs < 8) {
                ++g_s5AnchorClampLogs;
                char line[128];
                std::snprintf(line, sizeof(line),
                              "[RT] stage5 anchor clamp: %.2f ms discarded "
                              "(lifetime %llu)\r\n",
                              delta * g_msPerCount,
                              static_cast<unsigned long long>(g_s5AnchorClamps));
                Log(line);
            }
            delta = 0;
        }
        bucket_add(B_Stage5Region, delta);
    }
#endif
    // [COMPOSE-VERIFY] ground truth (the only gate that compares against the
    // engine): snapshot -> VANILLA compose -> unwind -> own banded copy ->
    // full-row diff (gb-compose.log). Armed explicitly; off otherwise.
    // (EFPATCH_RENDER_VERIFY layer; verify_begin/end are no-ops when the
    // verification layer is compiled out - production takes the MT-routing
    // chain below unchanged.)
    if (compose::verify_begin(area, dest, dest_x, dest_y, src_rect, span_ptrs, g_masterMask)) {
        reinterpret_cast<Fn_PtrSpanCopy>(g_tr_ptrSpanCopy)(area, dest, dest_x, dest_y, src_rect, span_ptrs);
        compose::verify_end(area, dest, dest_x, dest_y, src_rect, span_ptrs, g_masterMask);
    } else if (compose::mt_active()) {
        // false = the mask bounds could not be established safely (e.g. a
        // zoom-transition frame without a Merge_n_Align yet) — vanilla walk
        if (!compose::run(area, dest, dest_x, dest_y, src_rect, span_ptrs, g_masterMask))
            reinterpret_cast<Fn_PtrSpanCopy>(g_tr_ptrSpanCopy)(area, dest, dest_x, dest_y, src_rect, span_ptrs);
    } else {
        reinterpret_cast<Fn_PtrSpanCopy>(g_tr_ptrSpanCopy)(area, dest, dest_x, dest_y, src_rect, span_ptrs);
    }
#ifdef EFPATCH_RENDER_TIMING
    bucket_add(B_PtrSpanCopy, qpc_now() - start);
#endif
}

#ifdef EFPATCH_RENDER_TIMING
void __fastcall RT_UpdateRenderPtrs(RGE_View* view, void*) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_UpdateRenderPtrs>(g_tr_updateRenderPtrs)(view);
    bucket_add(B_UpdateRenderPtrs, qpc_now() - start);
}

void __fastcall RT_OverlayMemCopy(TDrawArea* area, void*, tagRECT* src_rect, tagRECT* dest_rect,
                                  int x_delta, int y_delta, int x_offset, int y_offset) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_OverlayMemCopy>(g_tr_overlayMemCopy)(
        area, src_rect, dest_rect, x_delta, y_delta, x_offset, y_offset);
    bucket_add(B_OverlayMemCopy, qpc_now() - start);
}

void __fastcall RT_QueuedBlit(RGE_View* view, void*, int wait_if_busy) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_QueuedBlit>(g_tr_queuedBlit)(view, wait_if_busy);
    bucket_add(B_QueuedBlit, qpc_now() - start);
}

DClipInfo_Node* __fastcall RT_AddDrawNode(DClipInfo_List* list, void*, void* shape_base,
                                          Shape_Info* shape, int sort_line, int x, int y,
                                          int draw_flags, unsigned __int8* color_table,
                                          int xform_mask, int draw_level, int object_id,
                                          TShape* shape_class, int frame_num) {
    const std::uint64_t start = qpc_now();
    DClipInfo_Node* node = reinterpret_cast<Fn_AddDrawNode>(g_tr_addDrawNode)(
        list, shape_base, shape, sort_line, x, y, draw_flags, color_table,
        xform_mask, draw_level, object_id, shape_class, frame_num);
    bucket_add(B_AddDrawNode, qpc_now() - start);
    return node;
}
#endif // EFPATCH_RENDER_TIMING

// MT-routing wrapper: stashes the compose mask bounds (g_masterMask) and the
// stage-5 bracket anchor. Stays in production builds, its timing compiles out.
void __fastcall RT_MergeAlign(TSpan_List_Manager* mask, void*, TSpan_List_Manager* a1, TSpan_List_Manager* a2) {
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
#endif
    reinterpret_cast<Fn_MergeAlign>(g_tr_mergeAlign)(mask, a1, a2);
    g_masterMask = mask;   // the compose bounds its walk by this manager's region
#ifdef EFPATCH_RENDER_TIMING
    g_mergeReturn = qpc_now();
    bucket_add(B_MergeAlign, g_mergeReturn - start);
#endif
}

// [P1] GDI nodes (selection rings/footprints from the RGE_Static_Object::
// *frame* capture functions) are journaled INTO THE BAND WALK and replayed
// through the transcribed DrawLine primitives (ctx_gdi_draw) — in-chain,
// vanilla layering. On vanilla frames the [GDI-VERIFY] knob wraps the engine
// draw to ground-truth the transcription. MT-routing wrapper: stays in
// production builds, its timing compiles out.
void __fastcall RT_Stage8Gdi(RGE_View* view, void*, DClipInfo_Node* node, TDrawArea* area) {
    if (spritereplay::journal_gdi(view, node, area)) {
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t jstart = qpc_now();
        bucket_add(B_Stage8Gdi, qpc_now() - jstart);
#endif
        return;
    }
#ifdef EFPATCH_RENDER_VERIFY
    const bool verify = spritereplay::gdi_verify_begin(node);
#endif
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
#endif
    RGE_View__Draw_GDI_Object(view, node, area);
#ifdef EFPATCH_RENDER_VERIFY
    if (verify)
        spritereplay::gdi_verify_end(node);
#endif
#ifdef EFPATCH_RENDER_TIMING
    bucket_add(B_Stage8Gdi, qpc_now() - start);
#endif
}

// [P1] the stage-8 join point: view_function_terrain's tail Unlock call
// (0x0060F515 — after the Draw_Level_Head[6..40] loop, still inside the
// render lock). While a P1 capture is armed this runs the band replay +
// main-list replay before the vanilla unlock proceeds. MT-routing wrapper:
// stays in production builds, its timing compiles out.
void __fastcall RT_Stage8Unlock(TDrawArea* area, void*, const char* caller_name) {
#ifdef EFPATCH_RENDER_TIMING
    const std::uint64_t start = qpc_now();
    const bool joined = spritereplay::stage8_end();
    if (joined)
        bucket_add(B_Stage8Mt, qpc_now() - start);
#else
    spritereplay::stage8_end();
#endif
    TDrawArea__Unlock(area, caller_name);
}

#ifdef EFPATCH_RENDER_TIMING
int __fastcall RT_PickTile(RGE_View* view, void*, int x, int y, int* tile_x, int* tile_y) {
    const std::uint64_t start = qpc_now();
    const int result = RGE_View__Pick_Tile(view, x, y, tile_x, tile_y);
    bucket_add(B_PickTile, qpc_now() - start);
    return result;
}

unsigned __int8 __fastcall RT_Pick1(RGE_Main_View* view, void*, unsigned __int8 pick_mode,
                                    unsigned __int8 select_level, int x, int y,
                                    RGE_Pick_Info* pick_info, RGE_Static_Object* last_picked,
                                    int pick_dopples) {
    const std::uint64_t start = qpc_now();
    const unsigned __int8 result = RGE_Main_View__pick1(
        view, pick_mode, select_level, x, y, pick_info, last_picked, pick_dopples);
    bucket_add(B_Pick1, qpc_now() - start);
    return result;
}

int __fastcall RT_PickTouched(RGE_View* view, void*, DClipInfo_List* list, int x, int y,
                              int min_level, int max_level, int* touched_id) {
    const std::uint64_t start = qpc_now();
    const int result = RGE_View__pick_touched_object(view, list, x, y, min_level, max_level, touched_id);
    bucket_add(B_PickTouched, qpc_now() - start);
    return result;
}
#endif // EFPATCH_RENDER_TIMING

#ifdef EFPATCH_RENDER_TIMING
void __fastcall RT_AddShapeAlign(TSpan_List_Manager* mask, void*, unsigned __int8* shape_base,
                                 Shape_Info* shape, int x, int y, int mirror) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_AddShapeAlign>(g_tr_addShapeAlign)(mask, shape_base, shape, x, y, mirror);
    bucket_add(B_AddShapeAlign, qpc_now() - start);
}

// [P4-split] stage5-region mask-add call-site wrappers (see kS5AddSpanA..):
// all six retargeted sites land here — the bucket is the mask-BUILD share of
// the bracket; derived compare = B_Stage5Region - B_Stage5MaskAdd.
// AddShape_Align routes through its entry trampoline so the bracket split
// and the standalone B_AddShapeAlign row never double-count (AddSpan and
// Add_GDI_Clip_Mask have no entry hooks — plain idb-pointer calls). The
// rect-fill loops run per line, so their ~60 ns/call QPC pair can add up on
// tall fills; read the avg column with that in mind.
void __fastcall RT_S5AddSpan(TSpan_List_Manager* mask, void*, int left_px, int right_px, int line) {
    const std::uint64_t start = qpc_now();
    TSpan_List_Manager__AddSpan(mask, left_px, right_px, line);
    bucket_add(B_Stage5MaskAdd, qpc_now() - start);
}

void __fastcall RT_S5AddShape(TSpan_List_Manager* mask, void*, unsigned __int8* shape_base,
                              Shape_Info* shape, int x, int y, int mirror) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_AddShapeAlign>(g_tr_addShapeAlign)(mask, shape_base, shape, x, y, mirror);
    bucket_add(B_Stage5MaskAdd, qpc_now() - start);
}

void __fastcall RT_S5AddGdi(RGE_View* view, void*, DClipInfo_Node* sdi, TSpan_List_Manager* clip_mask) {
    const std::uint64_t start = qpc_now();
    RGE_View__Add_GDI_Clip_Mask(view, sdi, clip_mask);
    bucket_add(B_Stage5MaskAdd, qpc_now() - start);
}

void __fastcall RT_AddMiniList(TSpan_List_Manager* mask, void*, VSpanMiniList* list, int x, int y) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_MiniList>(g_tr_addMiniList)(mask, list, x, y);
    bucket_add(B_AddMiniList, qpc_now() - start);
}

void __fastcall RT_SubMiniList(TSpan_List_Manager* mask, void*, VSpanMiniList* list, int x, int y) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_MiniList>(g_tr_subMiniList)(mask, list, x, y);
    bucket_add(B_SubMiniList, qpc_now() - start);
}

void __fastcall RT_Particles(RGE_Sprite_Particle_System* system, void*, RGE_Sprite_Particle* particle,
                             int x, int y, TDrawArea* area, unsigned __int8 map_vis) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_Particles>(g_tr_particles)(system, particle, x, y, area, map_vis);
    bucket_add(B_Particles, qpc_now() - start);
}

// add_to_timing is engine-measured milliseconds (timeGetTime deltas), not
// QPC: the bucket accumulates the engine's own numbers, which is what catches
// lazy shape loads (category 11) where they happen.
void __fastcall RT_AddTiming(RGE_Base_Game* game, void*, int id, unsigned int time) {
    reinterpret_cast<Fn_AddTiming>(g_tr_addTiming)(game, id, time);
    if (id >= 0 && id < kTimingCategories) {
        Bucket& b = g_engineTiming[id];
        b.cycles += time;
        ++b.calls;
        if (time > b.max_cycles)
            b.max_cycles = time;
    }
}

RGE_Static_Object* __fastcall RT_PickBestTarget(RGE_Main_View* view, void*, int x, int y,
                                                int* attacking_in, __int16 action_type,
                                                int ignore_task, RGE_Master_Action_Object* master_override,
                                                RGE_Action_Object* object_override, int alt_task) {
    const std::uint64_t start = qpc_now();
    RGE_Static_Object* result = reinterpret_cast<Fn_PickBestTarget>(g_tr_pickBestTarget)(
        view, x, y, attacking_in, action_type, ignore_task, master_override, object_override, alt_task);
    bucket_add(B_PickBestTarget, qpc_now() - start);
    return result;
}

void __fastcall RT_UpdateDispSel(RGE_View* view, void*) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_UpdateDispSel>(g_tr_updateDispSel)(view);
    bucket_add(B_UpdateDispSel, qpc_now() - start);
}

int __fastcall RT_TileMaskNum(RGE_View* view, void*, int map_col, int map_row, int map_width,
                              int map_height, unsigned int visible_mask, bool set_edges) {
    const std::uint64_t start = qpc_now();
    const int result = reinterpret_cast<Fn_TileMaskNum>(g_tr_tileMaskNum)(
        view, map_col, map_row, map_width, map_height, visible_mask, set_edges);
    bucket_add(B_TileMaskNum, qpc_now() - start);
    return result;
}

TShape* __fastcall RT_TileCreate(TShape* shape, void*, SLP_Template* tmpl) {
    const std::uint64_t start = qpc_now();
    TShape* result = reinterpret_cast<Fn_TileCreate>(g_tr_tileCreate)(shape, tmpl);
    bucket_add(B_TileCreate, qpc_now() - start);
    return result;
}

void __fastcall RT_ObjectOutline(RGE_Main_View* view, void*) {
    const std::uint64_t start = qpc_now();
    reinterpret_cast<Fn_ObjectOutline>(g_tr_objectOutline)(view);
    bucket_add(B_ObjectOutline, qpc_now() - start);
}

unsigned __int8 __fastcall RT_PickWalk(RGE_View* view, void*, unsigned int pick_mode,
                                       unsigned __int8 select_level, int x, int y,
                                       RGE_Pick_Info* pick_info, RGE_Static_Object* last_picked) {
    const std::uint64_t start = qpc_now();
    const unsigned __int8 result = reinterpret_cast<Fn_PickWalk>(g_tr_pickWalk)(
        view, pick_mode, select_level, x, y, pick_info, last_picked);
    bucket_add(B_PickWalk, qpc_now() - start);
    return result;
}

DClipInfo_Node* __fastcall RT_GdiNodes(DClipInfo_List* list, void*, int gdi_type, int sort_line,
                                       int x1, int y1, int x2, int y2, int x3, int y3,
                                       int x4, int y4, int draw_level, int draw_color, int object_id) {
    const std::uint64_t start = qpc_now();
    DClipInfo_Node* node = reinterpret_cast<Fn_GdiNodes>(g_tr_gdiNodes)(
        list, gdi_type, sort_line, x1, y1, x2, y2, x3, y3, x4, y4, draw_level, draw_color, object_id);
    bucket_add(B_GdiNodes, qpc_now() - start);
    return node;
}

// [FRAME-PHASE] main-loop iteration + paint orchestration (see kGameIdle).
// The engine's own add_to_timing books the game update (id 1) and the
// Main_View::draw body (id 6) in integer milliseconds; with these two QPC
// hooks the report can decompose the frame period into
// idle = paint + engine-update + residual (message pump, present, misc).
int __fastcall RT_GameIdle(TRIBE_Game* game, void*) {
    const std::uint64_t start = qpc_now();
    const int result = reinterpret_cast<Fn_GameIdle>(g_tr_gameIdle)(game);
    bucket_add(B_GameIdle, qpc_now() - start);
    return result;
}

int __fastcall RT_ScreenPaint(TRIBE_Screen_Game* screen, void*) {
    const std::uint64_t start = qpc_now();
    const int result = reinterpret_cast<Fn_ScreenPaint>(g_tr_screenPaint)(screen);
    bucket_add(B_ScreenPaint, qpc_now() - start);
    return result;
}
#endif // EFPATCH_RENDER_TIMING

// ---------------------------------------------------------------------------
// Reporting.

#ifdef EFPATCH_RENDER_TIMING
struct StageLine {
    int bucket;
    const char* label;
};

// Gross per-stage lines; the report computes derived residuals on top.
const StageLine kStageLines[] = {
    { B_FrameDraw,       "frame draw        " },
    { B_Update,          "  update          " },
    { B_OverlayMemCopy,  "  scroll blit     " },
    { B_QueuedBlit,      "  queued blits    " },
    { B_DrawViewWorld,   "  draw_view world " },
    { B_DrawViewPick,    "  draw_view pick  " },
    { B_Vft,             "    world render  " },
    { B_DrawTile,        "      tiles       " },
    { B_TerrainShape,    "        tile blit " },
    { B_AlphaBlend,      "        blend a   " },
    { B_NonAlphaBlend,   "        blend n   " },
    { B_CacheTile,       "        cache     " },
    { B_OLDraw,          "      ol_capture  " },
    { B_AddDrawNode,     "        nodes     " },
    { B_AddMiniList,     "      span add    " },
    { B_SubMiniList,     "      span sub    " },
    { B_ShapeDrawCapture,"      shp capture " },
    { B_ShapeDrawBlit,   "      shp blit    " },
    { B_ShapeMirror,     "      shp mirror  " },
    { B_Particles,       "      particles   " },
    { B_Stage4Normal,    "      stage4 norm " },
    { B_Stage4Fog,       "      stage4 fog  " },
    { B_MergeAlign,      "      span merge  " },
    { B_AddShapeAlign,   "      span shape  " },
    { B_PtrSpanCopy,     "      compose     " },
    { B_UpdateRenderPtrs,"      render ptrs " },
    { B_Stage8Sprite,    "      stage8 spr  " },
    { B_Stage8Special,   "      stage8 spec " },
    { B_Stage8Gdi,       "      stage8 gdi  " },
    { B_Stage8Mt,        "      stage8 MT   " },
    { B_PickTile,        "      pick tile   " },
    { B_Pick1,           "      pick1       " },
    { B_PickTouched,     "      pick touch  " },
    { B_PickBestTarget,  "      pick best   " },
    { B_UpdateDispSel,   "      disp sel    " },
    { B_TileMaskNum,     "      tile masks  " },
    { B_Stage5Region,    "      stage5 reg  " },
    { B_Stage5MaskAdd,   "      s5 maskadd " },
    { B_CmPhase1,       "      cm phase1  " },
    { B_CmApply,     "      cm apply   " },
    { B_CmGdi,       "      cm gdi     " },
    { B_ObjectOutline,   "      obj outline " },
    { B_PickWalk,        "      pick walk   " },
    { B_MousePoll,       "      mouse poll  " },
    { B_GdiNodes,        "      gdi nodes   " },
    { B_GameIdle,        "  game idle(frame)" },
    { B_ScreenPaint,     "  screen paint    " },
    { B_WmPaint,         "  wm paint wall  " },
    { B_Present,         "  present        " },
    { B_PresentFence,    "  present wait   " },
    { B_TileCreate,      "        tile new  " },
};

void Report() {
    const double ms_per = g_msPerCount;
    const std::uint64_t frames = g_frames ? g_frames : 1;
    const double frame_ms = g_frameCycles * ms_per / frames;
    const double frame_max = g_frameMaxCycles * ms_per;
    const double total = g_buckets[B_FrameDraw].cycles * ms_per;

    char line[256]{};
    std::snprintf(line, sizeof(line),
                  "[RT] timing window: %lu frames, avg %.2f ms, max %.2f ms\r\n",
                  static_cast<unsigned long>(g_frames), frame_ms, frame_max);
    Log(line);

    // [REPORT-IO] the report tick's own cost, one window behind (the wall is
    // booked at the END of the tick, after the flush - see TickReport).
    // calls = file writes the previous tick paid, avg/max = per-write wall,
    // "tick avg/max" = whole-tick walls over the session. Deliberately NOT a
    // Bucket: TickReport zeroes g_buckets after Report() runs, so a bucket
    // added inside the tick would be wiped before it could ever be printed.
    // Analyzer: p1_phase_report.ps1 -Stage "report io".
    {
        const double wall_ms = g_reportWallLast * ms_per;
        const double tick_avg = g_reportTicks
            ? g_reportWallSum * ms_per / g_reportTicks : 0.0;
        char lineR[288]{};
        std::snprintf(lineR, sizeof(lineR),
                      "[RT]   %s %7.3f ms  (%5llu calls, avg %6.1f us, max %6.1f us, "
                      "%.1f KB; tick avg %.2f, max %.2f ms over %llu)\r\n",
                      "  report io       ",
                      wall_ms,
                      static_cast<unsigned long long>(g_lastLogWrites),
                      g_lastLogWrites
                          ? g_lastLogCycles * ms_per * 1e3 / g_lastLogWrites : 0.0,
                      g_lastLogMax * ms_per * 1e3,
                      g_lastLogBytes / 1024.0,
                      tick_avg, g_reportWallMax * ms_per,
                      static_cast<unsigned long long>(g_reportTicks));
        Log(lineR);
    }

    for (const StageLine& stage : kStageLines) {
        const Bucket& b = g_buckets[stage.bucket];
        if (!b.calls) continue;
        char msStr[32];
        std::snprintf(msStr, sizeof(msStr), "%.3f", b.cycles * ms_per);
        char line2[192]{};
        std::snprintf(line2, sizeof(line2),
                      "[RT]   %s %6s ms  (%5.1f%%)  %7lu calls, avg %7.2f us, max %7.2f us\r\n",
                      stage.label, msStr,
                      total > 0.0 ? 100.0 * b.cycles * ms_per / total : 0.0,
                      static_cast<unsigned long>(b.calls),
                      b.calls ? b.cycles * ms_per * 1e3 / b.calls : 0.0,
                      b.max_cycles * ms_per * 1e3);
        Log(line2);
    }

    // Derived residuals — the unattributed remainder of each enclosing stage.
    auto cyc = [](int b) { return g_buckets[b].cycles; };
    auto sub = [](std::uint64_t a, std::uint64_t b) { return a > b ? a - b : 0; };    const std::uint64_t frame_residual = sub(cyc(B_FrameDraw),
        cyc(B_Update) + cyc(B_DrawViewWorld) + cyc(B_DrawViewPick) + cyc(B_OverlayMemCopy));
    const std::uint64_t lock_residual = sub(cyc(B_DrawViewWorld), cyc(B_Vft));
    const std::uint64_t walk_residual = sub(cyc(B_Vft),
        cyc(B_DrawTile) + cyc(B_OLDraw) + cyc(B_Particles)
        + cyc(B_Stage4Normal) + cyc(B_Stage4Fog)
        + cyc(B_MergeAlign) + cyc(B_AddShapeAlign) + cyc(B_Stage5Region)
        + cyc(B_PtrSpanCopy) + cyc(B_UpdateRenderPtrs)
        + cyc(B_Stage8Sprite) + cyc(B_Stage8Special) + cyc(B_Stage8Gdi)
        + cyc(B_Stage8Mt)
        + cyc(B_PickTile) + cyc(B_Pick1) + cyc(B_PickTouched)
        + cyc(B_PickBestTarget) + cyc(B_UpdateDispSel) + cyc(B_TileMaskNum)
        + cyc(B_ObjectOutline) + cyc(B_PickWalk)
        + cyc(B_MousePoll));
    // note: B_TileCreate is NOT subtracted — its calls run inside draw_tile
    // (already inside the tiles bucket) and at map/view init (outside vft);
    // B_GdiNodes also has callers outside vft. Both are standalone rows.
    const std::uint64_t tile_residual = sub(cyc(B_DrawTile),
        cyc(B_TerrainShape) + cyc(B_AlphaBlend) + cyc(B_NonAlphaBlend) + cyc(B_CacheTile));
    const std::uint64_t blit_other = sub(cyc(B_ShapeDrawBlit), cyc(B_TerrainShape));
    // [P4-split] stage5 compare share: the bracket minus its mask-add call
    // sites — the §5.6 compare-vs-build split (confirm at 0.5x; the
    // duplicate-tick hypothesis predicts the compare share collapses in MT
    // windows relative to SEQ)
    const std::uint64_t s5_compare = sub(cyc(B_Stage5Region), cyc(B_Stage5MaskAdd));

    char line3[224]{};
    std::snprintf(line3, sizeof(line3),
                  "[RT]   derived: frame-residual %.3f (present/setup/misc), lock %.3f, "
                  "walk %.3f, tile %.3f, shp-blit-other %.3f, "
                  "s5 compare %.3f / maskadd %.3f ms\r\n",
                  frame_residual * ms_per, lock_residual * ms_per, walk_residual * ms_per,
                  tile_residual * ms_per, blit_other * ms_per,
                  s5_compare * ms_per, cyc(B_Stage5MaskAdd) * ms_per);
    Log(line3);

    // [FRAME-PHASE] main-loop decomposition: the idle iteration wall time
    // minus its known children (paint orchestration + the engine-booked game
    // update, add_to_timing id 1 in integer ms) = the loop's residual
    // (message pump, present, misc). This is the non-render frame share.
    {
        const double idle_ms = cyc(B_GameIdle) * ms_per;
        const double paint_ms = cyc(B_ScreenPaint) * ms_per;
        const double upd_ms = static_cast<double>(g_engineTiming[1].cycles);
        char lineP[192]{};
        std::snprintf(lineP, sizeof(lineP),
                      "[RT]   frame phases: idle %.3f = paint %.3f + game-update %.1f + "
                      "residual %.3f ms (%.0f idle calls/window)\r\n",
                      idle_ms, paint_ms, upd_ms, idle_ms - paint_ms - upd_ms,
                      g_buckets[B_GameIdle].calls
                          ? static_cast<double>(g_buckets[B_GameIdle].calls) / frames : 0.0);
        Log(lineP);
        // [FRAME-PHASE] the paint interior, engine-booked (add_to_timing,
        // INTEGER ms granularity): id 6 = Main_View::draw body minus sprite
        // segments, id 12 = the sprite segments inside it, id 7 = the
        // minimap, id 21 = the misc panels. The rest of B_ScreenPaint =
        // the screen's own draw + orchestration. NOTE: in P1-MT windows
        // ids 11/12 are ~0 (the band replay bypasses RGE_Sprite::draw), so
        // main-view reads as id 6 alone there.
        const double fr = frames;
        const double main_ms = static_cast<double>(g_engineTiming[6].cycles) / fr;
        const double spr_ms = static_cast<double>(g_engineTiming[12].cycles) / fr;
        const double map_ms = static_cast<double>(g_engineTiming[7].cycles) / fr;
        const double pan_ms = static_cast<double>(g_engineTiming[21].cycles) / fr;
        const double screen_frame = paint_ms / fr;
        const double rest = screen_frame - main_ms - spr_ms - map_ms - pan_ms;
        char lineS[192]{};
        std::snprintf(lineS, sizeof(lineS),
                      "[RT]   paint split: screen %.3f = main-view %.3f (spr %.3f) + "
                      "map %.3f + panels %.3f; self+orch %.3f ms/frame\r\n",
                      screen_frame, main_ms, spr_ms, map_ms, pan_ms, rest);
        Log(lineS);
        // [PRESENT-FENCE] the async-present design check (presentasync owns
        // the fence/gate state; the line reports the worker's blit wall per
        // window and the fence give-up count - any nonzero giveups is a
        // stalled-blit event (occlusion/mode change) that the 100 ms cap
        // caught).
        char lineF[192]{};
        presentasync_write_fence_line(lineF, sizeof(lineF));
        char lineF2[224]{};
        std::snprintf(lineF2, sizeof(lineF2), "[RT]   present fence: %s\r\n", lineF);
        Log(lineF2);
    }

    // Tile cache churn: creations/frame against recompositions/frame —
    // creations ≈ blends means the cache is thrashing (evict+recreate) and the
    // blend work is all cold; creations ≈ 0 means warm-cache re-blends only.
    {
        const double per_frame = frames > 0 ? static_cast<double>(frames) : 1.0;
        char line6[160]{};
        std::snprintf(line6, sizeof(line6),
                      "[RT]   tile cache: %.1f creates/frame, %.1f recompositions/frame\r\n",
                      g_buckets[B_TileCreate].calls / per_frame,
                      (g_buckets[B_AlphaBlend].calls + g_buckets[B_NonAlphaBlend].calls) / per_frame);
        Log(line6);
    }

    // Engine timers (timeGetTime-ms categories; 11 = lazy shape loads, 17 =
    // pick block) — these fire wherever the engine books them, so they catch
    // disk-I/O hitches inside the draw loop that pixel buckets miss.
    {
        char lineT[224]{};
        int written = std::snprintf(lineT, sizeof(lineT), "[RT]   engine timers:");
        for (int id = 0; id < kTimingCategories && written > 0 && written < (int)sizeof(lineT); ++id) {
            const Bucket& b = g_engineTiming[id];
            if (!b.calls) continue;
            const char* name =
                id == 11 ? "shape-load" : id == 17 ? "pick" :
                id == 6 ? "view-6" : id == 12 ? "view-12" : "";
            char label[24]{};
            if (name[0])
                std::snprintf(label, sizeof(label), "-%s", name);
            int n = std::snprintf(lineT + written, sizeof(lineT) - written,
                                  " %d%s %.1f ms/%lu", id, label,
                                  static_cast<double>(b.cycles),
                                  static_cast<unsigned long>(b.calls));
            if (n < 0) break;
            written += n;
        }
        if (written > 0 && written < (int)sizeof(lineT)) {
            lineT[written] = '\0';
            Log(lineT);
            Log("\r\n");
        }
    }

    const double life_avg = g_lifeFrames ? g_lifeFrameCycles * ms_per / g_lifeFrames : 0.0;
    char line4[192]{};
    std::snprintf(line4, sizeof(line4),
                  "[RT]   lifetime: %llu frames, avg %.2f ms over %lu windows\r\n",
                  static_cast<unsigned long long>(g_lifeFrames), life_avg,
                  static_cast<unsigned long>(g_windows));
    Log(line4);
    // every 10th window: lifetime totals per stage, for cross-session reads
    if (g_windows % 10 == 0) {
        char line5[224]{};
        Log("[RT]   lifetime stage totals:\r\n");
        for (const StageLine& stage : kStageLines) {
            const Bucket& b = g_totals[stage.bucket];
            if (!b.calls) continue;
            std::snprintf(line5, sizeof(line5),
                          "[RT]     %s %9.1f ms, %8llu calls\r\n",
                          stage.label, b.cycles * ms_per,
                          static_cast<unsigned long long>(b.calls));
            Log(line5);
        }
    }
}

// Report tick: fires from RT_ViewDraw once per report window (the render
// thread is the only writer, so this is safe mid-frame).
void TickReport() {
    if (!g_nextReport) {
        g_nextReport = qpc_now() + g_reportInterval;
        return;
    }
    if (qpc_now() < g_nextReport) return;
    // [REPORT-IO] snapshot the PREVIOUS tick's log traffic for Report's
    // "report io" row, zero the live counters, then arm the batch: everything
    // Report() and the phase stamps below Log() is buffered and issued as ONE
    // WriteFile at the flush - the report's I/O no longer punctures the frame
    // (~55 per-line CreateFileA/WriteFile/CloseHandle rounds used to cost
    // ~60 ms once per window late-session; see Report's "report io" row).
    g_lastLogWrites = g_tickLogWrites;
    g_lastLogCycles = g_tickLogCycles;
    g_lastLogMax = g_tickLogMax;
    g_lastLogBytes = g_tickLogBytes;
    g_tickLogWrites = 0;
    g_tickLogCycles = 0;
    g_tickLogMax = 0;
    g_tickLogBytes = 0;
    const std::uint64_t tickStart = qpc_now();
    g_logBatchArmed = true;
    g_logBatchLen = 0;
    ++g_windows;
    mergeWorkerSlots();
    Report();
    // [P1-AUTO] stamp the completed window with its phase; the 3-phase
    // rotation (seq -> MT -> MTF, see spritereplay::auto_window_tick) flips
    // AT the window boundary — frame-aligned, so every window contains
    // exactly one phase and a whole demo run produces cleanly labeled
    // alternating windows for src/tools/p1_phase_report.ps1.
    char stampLine[64];
    std::snprintf(stampLine, sizeof(stampLine), "[RT]   p1 phase: %s\r\n",
                  spritereplay::auto_window_tick());
    Log(stampLine);
    // [COMPOSE-AUTO] stamp (only while armed): the compose gate this window
    // ran under — p1_phase_report.ps1 -Group compose reads it for the
    // compose on/off A/B with P1 MT fixed (see compose.h).
    if (compose::auto_windows_per_phase() > 0) {
        char composeStamp[64];
        std::snprintf(composeStamp, sizeof(composeStamp), "[RT]   compose phase: %s\r\n",
                      compose::auto_window_tick());
        Log(composeStamp);
    }
    // [POOL-AUTO] stamp (only while armed): the active worker count this
    // window ran under - p1_phase_report.ps1 -Group pool -Stage <stage>
    // aggregates per-count timings for the worker-count sweep.
    if (bandpool::sweep_windows_per_phase() > 0) {
        char poolStamp[64];
        std::snprintf(poolStamp, sizeof(poolStamp), "[RT]   pool phase: %s\r\n",
                      bandpool::sweep_window_tick());
        Log(poolStamp);
    }
    // [CM-AUTO] stamp (only while armed): the clipmask MT gate this window ran
    // under - p1_phase_report.ps1 -Group cm aggregates the on/off A/B with
    // P1 fixed (the clipmask rotation is independent of the compose rotation;
    // arm them one at a time).
    if (clipmask::auto_windows_per_phase() > 0) {
        char cmStamp[64];
        std::snprintf(cmStamp, sizeof(cmStamp), "[RT]   cm phase: %s\r\n",
                      clipmask::auto_window_tick());
        Log(cmStamp);
    }
    // [PRESENT-AUTO] stamp (only while armed): the async-present gate this
    // window ran under - p1_phase_report.ps1 -Group present aggregates the
    // on/off A/B. The flip happens at the window boundary, frame-aligned.
    if (presentasync_present_auto_windows() > 0) {
        char presentStamp[64];
        std::snprintf(presentStamp, sizeof(presentStamp), "[RT]   present phase: %s\r\n",
                      presentasync_auto_tick());
        Log(presentStamp);
    }
    // [REPORT-IO] close the tick: one write for the whole buffered report,
    // then book the wall the frame just paid (printed by the NEXT tick's
    // "report io" row - the wrap must span Report + stamps + flush + resets).
    LogFlush();
    g_nextReport = qpc_now() + g_reportInterval;
    g_frames = 0;
    g_frameCycles = 0;
    g_frameMaxCycles = 0;
    for (Bucket& b : g_buckets) {
        b.cycles = 0;
        b.calls = 0;
        b.max_cycles = 0;
    }
    for (Bucket& b : g_engineTiming) {
        b.cycles = 0;
        b.calls = 0;
        b.max_cycles = 0;
    }
    const std::uint64_t wall = qpc_now() - tickStart;
    g_reportWallLast = wall;
    g_reportWallSum += wall;
    if (wall > g_reportWallMax) g_reportWallMax = wall;
    ++g_reportTicks;
}
#endif // EFPATCH_RENDER_TIMING

// ---------------------------------------------------------------------------
// Installation.

bool installHooks() {
#ifdef EFPATCH_RENDER_TIMING
    g_msPerCount = 1000.0 / static_cast<double>(qpc_freq());
    g_reportInterval = qpc_freq();   // ~1000 ms
#endif

    // The single pairing table (see hooktramp.h): one row per entry hook.
    // Prologue byte counts were verified instruction-by-instruction against
    // the IDA listing (boundaries from address deltas); the shared installer
    // re-checks before patching. The MT-routing rows install in production
    // builds too; the measurement rows compile out with the timing layer.
    struct HookRow {
        std::uintptr_t target;
        std::size_t stolen;
        void** trampoline_out;
        void* hook;
    };
    const HookRow rows[] = {
        // draw: sub esp,50h(3) push ebp(1) push edi(1) mov ebp,ecx(2)
        { kViewDraw, 7, &g_tr_viewDraw, reinterpret_cast<void*>(&RT_ViewDraw) },
        // PtrSpanCopy: push ebp(1) mov ebp,esp(2) sub esp,0Ch(3) push ebx esi edi (3)
        { kPtrSpanCopy, 9, &g_tr_ptrSpanCopy, reinterpret_cast<void*>(&RT_PtrSpanCopy) },
        // Merge_n_Align: push ebx ebp esi (3) mov esi,ecx(2) xor ebp,ebp(2) push edi(1)
        { kMergeAlign, 8, &g_tr_mergeAlign, reinterpret_cast<void*>(&RT_MergeAlign) },
#ifdef EFPATCH_RENDER_TIMING
        // update: sub esp,8(3) push esi(1) mov esi,ecx(2)
        { kViewUpdate, 6, &g_tr_viewUpdate, reinterpret_cast<void*>(&RT_ViewUpdate) },
        // draw_view: mov eax,[esp+8](4) sub esp,10h(3)
        { kDrawView, 7, &g_tr_drawView, reinterpret_cast<void*>(&RT_DrawView) },
        // vft: sub esp,0B0h(6) push ebx push ebp mov ebp,ecx push esi push edi (6)
        { kVft, 12, &g_tr_vft, reinterpret_cast<void*>(&RT_Vft) },
        // draw_tile: push ebp(1) mov ebp,esp(2) sub esp,0D8h(6) push ebx esi edi (3)
        { kDrawTile, 12, &g_tr_drawTile, reinterpret_cast<void*>(&RT_DrawTile) },
        // draw_terrain_shape: push ebx(1) mov ebx,[esp+10h](4) push ebp(1) push esi(1)
        { kTerrainShape, 7, &g_tr_terrainShape, reinterpret_cast<void*>(&RT_TerrainShape) },
        // shape_draw: mov eax,[esp+10h](4) push ebx push ebp xor bl,bl push esi push edi (6)
        { kShapeDraw, 10, &g_tr_shapeDraw, reinterpret_cast<void*>(&RT_ShapeDraw) },
        // shape_mirror: same shape as shape_draw
        { kShapeMirror, 10, &g_tr_shapeMirror, reinterpret_cast<void*>(&RT_ShapeMirror) },
        // OL_Draw: sub esp,0Ch(3) mov ecx,[esp+10h](4) xor eax,eax(2)
        { kOLDraw, 9, &g_tr_olDraw, reinterpret_cast<void*>(&RT_OLDraw) },
        // GetCachedDynamicTile: push -1(2) push seh(5) mov eax,fs:0(6) push eax(1)
        { kCacheTile, 14, &g_tr_cacheTile, reinterpret_cast<void*>(&RT_CacheTile) },
        // NonAlphaBlendTiles: sub esp,0Ch(3) mov eax,[esp+8](4) mov edx,ecx(2)
        { kNonAlphaBlend, 9, &g_tr_nonAlphaBlend, reinterpret_cast<void*>(&RT_NonAlphaBlend) },
        // AlphaBlendTiles: push ebp(1) mov ebp,esp(2) sub esp,60h(3) push ebx push esi mov esi,ecx push edi (6)
        { kAlphaBlend, 11, &g_tr_alphaBlend, reinterpret_cast<void*>(&RT_AlphaBlend) },
        // Update_Render_Pointers: push esi(1) mov esi,ecx(2) push edi(1) mov eax,[esi+20h](3) mov ecx,[esi+348h](6)
        { kUpdateRenderPtrs, 13, &g_tr_updateRenderPtrs, reinterpret_cast<void*>(&RT_UpdateRenderPtrs) },
        // OverlayMemCopy: push ebp(1) mov ebp,esp(2) sub esp,18h(3) mov eax,[ebp+xDelta](3)
        { kOverlayMemCopy, 9, &g_tr_overlayMemCopy, reinterpret_cast<void*>(&RT_OverlayMemCopy) },
        // ProcessQueuedBlit: sub esp,10h(3) push esi(1) mov esi,ecx(2) push edi(1)
        { kQueuedBlit, 7, &g_tr_queuedBlit, reinterpret_cast<void*>(&RT_QueuedBlit) },
        // AddDrawNode: push ecx(1) mov edx,[esp+30h](4) push ebx(1) mov ebx,ecx(2) push ebp(1)
        { kAddDrawNode, 9, &g_tr_addDrawNode, reinterpret_cast<void*>(&RT_AddDrawNode) },
        // AddShape_Align: mov edx,[esp+8](4) push ebx ebp esi edi (4) mov edi,ecx(2)
        { kAddShapeAlign, 10, &g_tr_addShapeAlign, reinterpret_cast<void*>(&RT_AddShapeAlign) },
        // AddMiniList: push ebx ebp esi (3) mov esi,[esp+10h](4) test esi,esi(2) push edi(1)
        { kAddMiniList, 10, &g_tr_addMiniList, reinterpret_cast<void*>(&RT_AddMiniList) },
        // SubtractMiniList: same shape as AddMiniList
        { kSubMiniList, 10, &g_tr_subMiniList, reinterpret_cast<void*>(&RT_SubMiniList) },
        // draw_list: push ecx(1) push esi(1) mov esi,[esp+8](4) test esi,esi(2)
        { kParticleList, 8, &g_tr_particles, reinterpret_cast<void*>(&RT_Particles) },
        // add_to_timing: mov eax,[esp+4](4) shl eax,5(3) add eax,ecx(2)
        { kAddTiming, 9, &g_tr_addTiming, reinterpret_cast<void*>(&RT_AddTiming) },
        // pick_best_target (base impl): sub esp,524h(6) mov eax,[esp+530h](7)
        { kPickBestTarget, 13, &g_tr_pickBestTarget, reinterpret_cast<void*>(&RT_PickBestTarget) },
        // update_display_selected_objects: push ebp(1) push esi(1) mov esi,ecx(2) call [timeGetTime](6)
        { kUpdateDispSel, 10, &g_tr_updateDispSel, reinterpret_cast<void*>(&RT_UpdateDispSel) },
        // get_tile_mask_num: sub esp,8(3) mov eax,[esp+0Ch](4) mov edx,[esp+10h](4) push ebx(1)
        { kTileMaskNum, 11, &g_tr_tileMaskNum, reinterpret_cast<void*>(&RT_TileMaskNum) },
        // TShape::TShape2: push ebx(1) push ebp(1) mov ebp,[esp+8](4) mov ebx,ecx(2) push esi(1) push edi(1)
        { kTileCreate, 10, &g_tr_tileCreate, reinterpret_cast<void*>(&RT_TileCreate) },
        // draw_object_outline: sub esp,4Ch(3) push ebx ebp esi edi (4) mov edi,ecx(2)
        { kObjectOutline, 9, &g_tr_objectOutline, reinterpret_cast<void*>(&RT_ObjectOutline) },
        // pick: sub esp,10h(3) mov eax,[esp+14h](4) push esi(1)
        { kPickWalk, 8, &g_tr_pickWalk, reinterpret_cast<void*>(&RT_PickWalk) },
        // AddGDINode: push ebx(1) push ebp(1) mov ebp,[esp+8+DrawLevel](4) push esi(1) mov esi,ecx(2) push edi(1)
        { kGdiNodes, 10, &g_tr_gdiNodes, reinterpret_cast<void*>(&RT_GdiNodes) },
        // TRIBE_Game::handle_idle: mov eax,fs:0(6) push 0FFFFFFFFh(2) push offset SEH(5) push eax(1) mov fs:0,esp(7) - the ESP form is 89/ModRM, not the EAX-only A3
        { kGameIdle, 21, &g_tr_gameIdle, reinterpret_cast<void*>(&RT_GameIdle) },
        // TRIBE_Screen_Game::handle_paint: sub esp,8(3) push esi(1) mov esi,ecx(2) mov eax,[esi+20h](3)
        { kScreenPaint, 9, &g_tr_screenPaint, reinterpret_cast<void*>(&RT_ScreenPaint) },
#endif // EFPATCH_RENDER_TIMING
    };
    constexpr int kHookEntryCount = sizeof(rows) / sizeof(rows[0]);

    int installed = 0;
    for (const HookRow& r : rows) {
        *r.trampoline_out = hooktramp_install(r.target, r.hook, r.stolen);
        if (*r.trampoline_out) ++installed;
    }

#ifdef EFPATCH_RENDER_TIMING
    // stage-boundary call sites inside view_function_terrain
    setHookCall((void*)kStage4NormalSite, RT_Stage4Normal);
    setHookCall((void*)kStage4FogSite, RT_Stage4Fog);
#endif
    // [P1] the stage-8 journaling sites: MT-enhancement routing, always live
    setHookCall((void*)kStage8SpriteSite, RT_Stage8Sprite);
    setHookCall((void*)kStage8SpecialSite, RT_Stage8Special);
    setHookCall((void*)kStage8GdiSite, RT_Stage8Gdi);
    setHookCall((void*)kStage8UnlockSite, RT_Stage8Unlock);
#ifdef EFPATCH_RENDER_TIMING
    setHookCall((void*)kPickTileSite, RT_PickTile);
    setHookCall((void*)kPick1Site, RT_Pick1);
    setHookCall((void*)kPickTouchedSite, RT_PickTouched);

    // [P4-split] the six stage5 mask-add sites (see kS5AddSpanA..)
    setHookCall((void*)kS5AddSpanA, RT_S5AddSpan);
    setHookCall((void*)kS5AddSpanB, RT_S5AddSpan);
    setHookCall((void*)kS5AddShapeA, RT_S5AddShape);
    setHookCall((void*)kS5AddGdiA, RT_S5AddGdi);
    setHookCall((void*)kS5AddShapeB, RT_S5AddShape);
    setHookCall((void*)kS5AddGdiB, RT_S5AddGdi);
#endif

#ifdef EFPATCH_RENDER_TIMING
    // [FRAME-PHASE] entry hooks (installed with the trampolines above); the
    // call-site count in the log line covers only setHookCall sites
    char line[160]{};
    std::snprintf(line, sizeof(line),
                  "[RT] instrumentation installed: %d/%d entry trampolines, 15 call sites\r\n",
                  installed, kHookEntryCount);
    Log(line);
#else
    char line[160]{};
    std::snprintf(line, sizeof(line),
                  "[RT] measurement layer off (production); MT-routing hooks: %d/%d entry, 4 call sites\r\n",
                  installed, kHookEntryCount);
    Log(line);
#endif
    return installed == kHookEntryCount;
}

} // namespace

// ---------------------------------------------------------------------------
// [P4] stage5 bridge - the flow-redirect stub (cheatdll/clipmask.cpp) runs
// INSIDE the B_Stage5Region bracket and lands its build/apply timings here.
// The stage5 path calls this only from the render thread while the pool is
// parked (after joins), so plain bucket writes are race-free.
namespace rendertiming {
    // bucket ids for the bridges (validated against the enum above; extern
    // const so the definitions get external linkage)
    extern const int kCmMaskAdd = B_Stage5MaskAdd;
    extern const int kCmPhase1  = B_CmPhase1;
    extern const int kCmApply   = B_CmApply;
    extern const int kCmGdi     = B_CmGdi;
    // presentasync bridge ids (fence/wm paint/present/mouse poll rows)
    extern const int kBucketWmPaint = B_WmPaint;
    extern const int kBucketPresent = B_Present;
    extern const int kBucketPresentFence = B_PresentFence;
    extern const int kBucketMousePoll = B_MousePoll;
}

void rendertiming_cm_add(int bucket, std::uint64_t cycles, unsigned calls) {
#ifdef EFPATCH_RENDER_TIMING
    if (bucket < 0 || bucket >= B_COUNT) return;
    Bucket& b = g_buckets[bucket];
    b.cycles += cycles;
    b.calls += calls;
    if (cycles > b.max_cycles) b.max_cycles = cycles;
#endif
}

#pragma optimize( "s", on )
void initializeRenderTiming(HMODULE module) {
#ifdef EFPATCH_RENDER_TIMING
    if (installHooks())
        Log("[RT] render timing ready - report every 1000 ms of drawn frames\r\n");
#else
    installHooks();   // MT-routing rows only (frame_reset/compose/stage-8 journaling)
    Log("[RT] measurement layer off (production build)\r\n");
#endif
}
#pragma optimize( "", on )
