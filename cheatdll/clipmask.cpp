// clipmask.cpp — [P4] the stage-5 region (occlusion compares + master-mask
// build), docs/rendering-mt-analysis.md §5.6 + the 2026-12-14 split survey.
// See clipmask.h for the design summary; this file holds the ground-truth
// transcription notes.
//
// Ground truth (battlegrounds_x2.lst 882764..883006, decompile .c:443560):
//   the bracket is INLINE in RGE_View::view_function_terrain between the
//   Merge_n_Align return (0x0060EFF3) and the compose prep (0x0060F1EF).
//   ebp = the view; the mask is [ebp+194h]; futur/prior draw lists are
//   [ebp+358h]/[ebp+354h] (DClipInfo_List, NOT TSpan_List_Manager — their
//   per-line chains live in Draw_Clip_Nodes [+0x58], line count YLine_Size
//   [+0x68]; the compare loops read the heads array directly by line).
//   The nodes are DClipInfo_Node: Next +0, Shape +0xC, Draw_Level +0x10,
//   Draw_X +0x14, Draw_Y +0x18, Draw_Flag +0x1C, Shape_Base +0x20,
//   Node_Type +0x2C (byte). The match test is `repe cmpsw` over 33 words
//   (66 bytes) from +0xC — Shape pointer, draw level/pos/flags, shape base,
//   color table, xform, node type/point count and both polygon point
//   unions — i.e. "the same shape instance at the same screen position".
//
// Region, instruction-exact:
//   0x0060EFF3  mov eax,[ebp+2B4h]          ; Limited_Render_Rect
//   0x0060EFFB  jz  0x60F089                ; no rects -> skip both fills
//   rect1: if (Render_Rect1.left >= 0)                     (0x0060F001..)
//          for (i = top; i <= bottom; ++i)
//             AddSpan(mask, Render_Rect1.left, Render_Rect1.right, i);
//   rect2: if (Use_Rect2 && Render_Rect2.left >= 0)        (0x0060F040..)
//          for (i = top2; i <= bottom2; ++i)
//             AddSpan(mask, Render_Rect2.left, Render_Rect2.right, i);
//   0x0060F089  line = 0; if (futur->YLine_Size <= 0) -> tail (0x60EFC7 path)
//   0x0060F0A2  per line y (futur->Draw_Clip_Nodes[y]):
//     loop 1: for futur nodes with Draw_Level >= 6:
//       scan prior->Draw_Clip_Nodes[y] for the 33-word match;
//       match    -> prior->Node_Type = 0xFF              (0x0060F10F)
//       no match -> Node_Type == 0 ? AddShape_Align      (0x0060F108)
//                    : Add_GDI_Clip_Mask                 (0x0060F11F)
//     loop 2: for prior nodes with Draw_Level >= 6, Node_Type != 0xFF:
//       scan the futur chain; match -> nothing; no match -> same two adds
//       (0x0060F1A7 / 0x0060F1B8)
//   tail 0x0060F1E1: esi = [esp+0xC8] (save_render_rect.left), edi =
//   [esp+0xCC] (top); the compose prep at 0x60F1EF consumes both.
//
// AddShape_Align 0x00547C90 (decompile .c:293967) — the per-row unit:
//   out = Shape_Base + SI->Shape_Outline_Offset (4 bytes per row:
//   [left short][right short]); xend = SI->Width + Xpos - 1 (unsigned);
//   for row in [Ypos, Ypos+Height):
//     left = *(short*)out; right = *(short*)(out+2); out += 4;
//     if (row >= Min_Line && row <= Max_Line && left >= 0)
//       non-mirror: AddSpan(mask, (Xpos + left) & ~3, (xend - right) | 3, row)
//       mirror:     AddSpan(mask, (Xpos + right) & ~3, (xend - left) | 3, row)
//
// AddSpan 0x00547880 (decompile .c:293667, listing 544353..): the union
// insert maintaining a sorted, disjoint, NON-ADJACENT interval chain per
// line; updates only per-row state (heads/tails/LeftMost/RightMost/
// Span_Count) + the shared VSList pool (GetNode pops / coalesce frees).
// The canonical set is order-independent (union of intervals with
// touching-merge), so a row-partitioned parallel apply that only changes
// WHERE nodes allocate from produces the identical public state. That is
// exactly what band_add_span below transcribes (verified branch-by-branch
// against the listing, including the two unreachable duplicate-gap
// returns the compiler kept at 0x00547A6E / 0x00547B4C).
//
// Hazards handled here (do not rediscover):
//   - the detour is the project's first flow-redirect patch; the register
//     contract at 0x0060EFF3: eax/ecx/edx dead (right after a call), ebx
//     rewritten by the continuation before use, esi/edi reloaded from the
//     stack args by the region tail, ebp = the view is read all over the
//     continuation. The thunk restores esi/edi from [esp+0xC8]/[esp+0xCC]
//     explicitly and relies on the C ABI only for ebp preservation (belt
//     and braces: it also passes ebp as an argument).
//   - the master mask pool is NEVER mutated concurrently: bands own
//     disjoint row ranges and allocate from band-local arenas (ResetAll
//     semantics per frame: zones persist, books reset). Coalesced nodes
//     freed from a row return to the owning band's arena; nodes that came
//     from the master's own pool (Merge_n_Align / vanilla runs) may land
//     in a band arena — memory-safe (fully unlinked before the free push)
//     and invisible after the next frame's ResetAll, which drops all books.
//   - the compare marks (prior->Node_Type = 0xFF) are line-local (a prior
//     node lives in exactly one line chain) and idempotent (0xFF over 0xFF).
//   - deferred GDI items keep DClipInfo_Node pointers; the nodes stay alive
//     until the futur/prior swap AFTER stage 8, and the serial GDI tail
//     runs before that. Shape items copy everything by value.
//   - once this detour is live the vanilla region never executes, so the
//     six in-region setHookCall retargets (RT_S5AddSpan/Shape/Gdi) stay
//     dormant; the build share lands in B_Stage5MaskAdd from HERE.
//   - E9 rel32 reach: the patch sites sit in the exe (~0x400000..0x6xxxxx),
//     the thunks in this DLL — a 32-bit process keeps every rel32 inside
//     ±2 GB, so no scratch allocation is needed (the DLL is never unloaded).

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "clipmask.h"
#include "bandpool.h"
#include "spritereplay.h"

// rendertiming bridge (rendertiming.cpp; main-thread-only, called with the
// pool parked — the render thread is the only writer at those moments).
namespace rendertiming {
    extern const int kCmMaskAdd;   // B_Stage5MaskAdd (build share)
    extern const int kCmPhase1;    // B_Stage5Phase1  (compare bands + fork)
    extern const int kCmApply;     // B_Stage5Apply   (row-band apply + sort)
    extern const int kCmGdi;       // B_Stage5Gdi     (serial GDI tail)
}
void rendertiming_cm_add(int bucket, std::uint64_t cycles, unsigned calls);

// The thunks + their callees (plain extern "C" __cdecl symbols for the
// inline asm; definitions at the bottom of this file). Note:
// __declspec(naked) belongs on the DEFINITIONS only — MSVC rejects it on
// declarations (C2488).
extern "C" void __cdecl cm_region_impl(RGE_View* view);
extern "C" void __cdecl cm_verify_tail_entry(RGE_View* view);
static void cm_thunk();
static void cm_tail_thunk();

// Render-thread QPC (rendertiming's QpcNow is inside its anonymous
// namespace; the bracket/phase timings here use the same clock).
namespace {

    // -----------------------------------------------------------------------
    // Log -> gb-clipmask.log (same pattern as compose.cpp).

    char g_logPath[MAX_PATH] = {};

    void Log(const char* message) {
        OutputDebugStringA(message);
        if (!g_logPath[0]) return;
        HANDLE file = CreateFileA(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                                  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        DWORD written = 0;
        WriteFile(file, message, static_cast<DWORD>(strlen(message)), &written, nullptr);
        CloseHandle(file);
    }

    void SetLogPath(HMODULE module) {
        const DWORD length = GetModuleFileNameA(module, g_logPath, MAX_PATH);
        if (!length || length >= MAX_PATH) { g_logPath[0] = '\0'; return; }
        char* name = g_logPath + length;
        while (name != g_logPath && name[-1] != '\\' && name[-1] != '/') --name;
        lstrcpyA(name, "gb-clipmask.log");
    }

    // -----------------------------------------------------------------------
    // Patch points (bytes verified against the listing before install).

    constexpr std::uintptr_t kHeadAddr = 0x0060EFF3;   // after Merge_n_Align call
    constexpr std::uintptr_t kTailAddr = 0x0060F1EF;   // compose prep
    constexpr std::uintptr_t kTailCont = 0x0060F1F5;   // after the stolen tail instr
    // head: mov eax, [ebp+2B4h]  (6 bytes — the E9 eats the first 5)
    // tail: mov ebx, [ebp+90h]   (6 bytes — the E9 eats the first 5)
    // Both verified against the actual battlegrounds_x2.exe image (not just
    // the .lst): 0x60EFF3 = 8B 85 B4 02 00 00, 0x60F1EF = 8B 9D 90 00 00 00
    // (ModRM 9D = ebx, [ebp+d32]; the .lst renders both as the same text).
    const std::uint8_t kHeadBytes[5] = { 0x8B, 0x85, 0xB4, 0x02, 0x00 };
    const std::uint8_t kTailBytes[5] = { 0x8B, 0x9D, 0x90, 0x00, 0x00 };

    bool g_detourLive = false;               // head patch installed

    void* g_tailTargetAbs = nullptr;         // the head thunk's indirect-jmp slot

    bool write_bytes(std::uintptr_t addr, const void* bytes, size_t n) {
        if (!WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(addr),
                                bytes, n, nullptr))
            return false;
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(addr), n);
        return true;
    }

    bool patch_jmp(std::uintptr_t addr, const void* target) {
        const std::int32_t rel = static_cast<std::int32_t>(
            reinterpret_cast<std::uintptr_t>(target) - (addr + 5));
        std::uint8_t patch[5] = { 0xE9,
            static_cast<std::uint8_t>(rel), static_cast<std::uint8_t>(rel >> 8),
            static_cast<std::uint8_t>(rel >> 16), static_cast<std::uint8_t>(rel >> 24) };
        return write_bytes(addr, patch, 5);
    }

    // -----------------------------------------------------------------------
    // Config + counters.

    bool g_mtOn = false;                 // MT path gate. The [CM-VERIFY] mask A/B
                                         // passed (2 arms x 60 frames, 0 diffs),
                                         // but the first [CM-AUTO] perf session
                                         // measured a NET LOSS at 1x-mid scenes:
                                         // region ON 0.379+-0.008 vs OFF
                                         // 0.199+-0.005 ms/frame (fps -4.6+-1.9),
                                         // apply bucket 0.347 vs serial ~0.162
                                         // (2.1x) - band imbalance (equal-ROW
                                         // partition over a skewed span
                                         // distribution) + fork/join overhead.
                                         // Re-enable after the equal-span
                                         // partition + apply-bucket split fix
                                         // and a 0.5x heavy-scene test.
                                         // /clipmask on or EFPATCH_CLIPMASK_MT=1
                                         // re-arms it.
    int  g_autoWindows = 0;              // [CM-AUTO] 0 = off; N >= 2 = rotation
    bool g_autoMtOn = true;              // rotation starts ON
    int  g_autoCount = 0;

#ifdef EFPATCH_RENDER_VERIFY
    bool g_verifyArmed = false;
    int  g_verifyCount = 0;
    constexpr int kVerifyCap = 60;       // frames per arm
    std::uint64_t g_verifyFrames = 0;
    std::uint64_t g_verifyDiffFrames = 0;
#endif

    // Lifetime counters (stats + sanity).
    std::uint64_t g_regions = 0;         // detour entries (own-path regions)
    std::uint64_t g_serialRegions = 0;   // serial-path executions
    std::uint64_t g_mtRegions = 0;       // MT-path executions
    std::uint64_t g_shapeItems = 0;      // deferred AddShape_Align items
    std::uint64_t g_gdiItems = 0;        // deferred Add_GDI_Clip_Mask items
    std::uint64_t g_spanRows = 0;        // phase-3 per-row spans
    volatile LONG g_lineClamps = 0;      // prior-YLine_Size disagreements (0
                                         // expected; Interlocked from band
                                         // workers — plain ++ would tear on
                                         // a 32-bit process)
#ifdef EFPATCH_RENDER_VERIFY
    std::uint64_t g_vanillaFrames = 0;   // [CM-VERIFY] vanilla region runs
#endif

    bool mt_path_wanted() {
        return clipmask::mt_active();
    }

    // -----------------------------------------------------------------------
    // Band-local node arena (ResetAll semantics per frame; zones persist).

    struct CmArena {
        VSpan_Node** zones = nullptr;
        int zone_count = 0;
        int zone_cap = 0;
        int cur_zone = 0;
        int cur_idx = 0;
        VSpan_Node* free_head = nullptr;
        int zone_nodes = 4096;           // 16 B nodes -> 64 KB per zone
        std::uint64_t allocs = 0;
        std::uint64_t grows = 0;

        VSpan_Node* alloc() {
            ++allocs;
            if (free_head) {
                VSpan_Node* n = free_head;
                free_head = n->Next;
                return n;
            }
            if (cur_idx >= zone_nodes) { ++cur_zone; cur_idx = 0; }
            if (cur_zone >= zone_count) grow();
            if (cur_zone >= zone_count) return nullptr;   // OOM (realloc/malloc failed)
            return zones[cur_zone] + cur_idx++;
        }

        void freen(VSpan_Node* n) {
            n->Prev = nullptr;           // vanilla zeroes Prev on the free push
            n->Next = free_head;
            free_head = n;
        }

        void grow() {
            if (zone_count == zone_cap) {
                const int nc = zone_cap ? zone_cap * 2 : 4;
                VSpan_Node** nz = static_cast<VSpan_Node**>(
                    realloc(zones, static_cast<size_t>(nc) * sizeof(VSpan_Node*)));
                if (!nz) return;
                zones = nz;
                zone_cap = nc;
            }
            zones[zone_count++] = static_cast<VSpan_Node*>(
                malloc(static_cast<size_t>(zone_nodes) * sizeof(VSpan_Node)));
            ++grows;
        }

        // ResetAll semantics: books reset, zones stay (no per-frame mallocs).
        void reset() {
            free_head = nullptr;
            cur_zone = 0;
            cur_idx = 0;
        }

        void shutdown() {
            for (int i = 0; i < zone_count; ++i) free(zones[i]);
            free(zones);
            zones = nullptr; zone_count = zone_cap = 0;
        }
    };

    // One arena per band index (0..bandpool::kMaxWorkers; band 0 also serves
    // the main thread's single-band apply).
    CmArena g_arenas[bandpool::kMaxWorkers + 1];

    // -----------------------------------------------------------------------
    // Band AddSpan — the transcribed union insert (see the file header for
    // the ground truth). `ar` replaces the shared TSpan_Node_List pool.

    void band_add_span(TSpan_List_Manager* m, CmArena* ar, int left, int right, int line) {
        if (line < m->Min_Line || line > m->Max_Line) return;
        int l = left;
        int r = right;
        if (l > r) { const int t = l; l = r; r = t; }
        if (r < m->Min_Span_Px) return;
        const int max_px = m->Max_Span_Px;
        if (l > max_px) return;
        if (l < m->Min_Span_Px) l = m->Min_Span_Px;
        if (r > max_px) r = max_px;

        VSpan_Node** heads = m->Line_Head_Ptrs;
        VSpan_Node** tails = m->Line_Tail_Ptrs;
        int* LM = m->LeftMostPx;
        int* RM = m->RightMostPx;
        int* SC = m->Span_Count;

        VSpan_Node* head = heads[line];
        if (!head) {                                        // 0x005478EA: empty row
            VSpan_Node* n = ar->alloc();
            if (!n) return;
            n->Prev = n->Next = nullptr;
            n->StartPx = l; n->EndPx = r;
            heads[line] = tails[line] = n;
            LM[line] = l; RM[line] = r;
            ++SC[line];
            return;
        }

        if (l > LM[line]) {                                 // right-side cases
            if (r < RM[line]) {                             // strictly inside: locate + union
                VSpan_Node* node = head;
                if (node->EndPx < l - 1) {
                    do node = node->Next; while (node->EndPx < l - 1);   // 0x00547B7C walk
                }
                if (node->StartPx <= r + 1) {               // merge path (0x00547BC9)
                    if (l < node->StartPx) node->StartPx = l;
                    if (node->EndPx < r) {
                        VSpan_Node* nx = node->Next;
                        if (!nx) return;   // vanilla's broken-invariant guard
                                           // (0x00547BDF): return without
                                           // extending (unreachable: r <
                                           // RightMost = tail->EndPx)
                        const int rp1 = r + 1;
                        for (;;) {
                            if (rp1 < nx->StartPx) { node->EndPx = r; return; }  // gap extend
                            if (r <= nx->EndPx) break;                            // absorb nx
                            // consume nx (fully covered): unlink both sides, free
                            VSpan_Node* after = nx->Next;
                            if (nx->Prev) nx->Prev->Next = after;
                            if (after) after->Prev = nx->Prev;
                            ar->freen(nx);
                            --SC[line];
                            nx = after;
                            if (!nx) return;    // unreachable: r < RightMost invariant
                        }
                        node->EndPx = nx->EndPx;
                        node->Next = nx->Next;
                        if (node->Next) node->Next->Prev = node;
                        else tails[line] = node;
                        ar->freen(nx);
                        --SC[line];
                    }
                } else {                    // disjoint inside: insert BETWEEN
                                            // node->Prev and node (0x00547B91
                                            // — the new span is LEFT of node;
                                            // inserting AFTER it, as an
                                            // earlier draft did, breaks the
                                            // sorted-chain invariant and every
                                            // later walk/merge on the row —
                                            // the "interval count own N /
                                            // van N-1" verify signature)
                    VSpan_Node* n = ar->alloc();
                    if (!n) return;
                    VSpan_Node* prev = node->Prev;   // != 0: node != head here
                    n->Next = node;
                    n->Prev = prev;
                    node->Prev = n;
                    prev->Next = n;
                    n->StartPx = l;
                    n->EndPx = r;
                    ++SC[line];
                }
            } else if (l <= RM[line] + 1) {                 // extend tail (0x00547AE9)
                RM[line] = r;
                VSpan_Node* cur = tails[line];
                const int lm1 = l - 1;
                for (;;) {
                    if (l >= cur->StartPx) { cur->EndPx = r; return; }
                    VSpan_Node* prev = cur->Prev;
                    if (lm1 > prev->EndPx) {                // gap: cur survives as [l..r]
                        cur->StartPx = l; cur->EndPx = r;
                        return;
                    }
                    // cur fully covered: unlink + free, walk back
                    tails[line] = prev;
                    prev->Next = nullptr;
                    ar->freen(cur);
                    --SC[line];
                    cur = prev;
                }
            } else {                                        // disjoint after tail (0x00547AA9)
                VSpan_Node* n = ar->alloc();
                if (!n) return;
                n->Prev = tails[line];
                n->Next = nullptr;
                tails[line]->Next = n;
                n->StartPx = l; n->EndPx = r;
                RM[line] = r;
                tails[line] = n;
                ++SC[line];
            }
        } else {                                            // left-side cases
            if (r >= LM[line] - 1) {                        // touching/overlap (0x00547A13)
                if (r < RM[line]) {
                    LM[line] = l;
                    VSpan_Node* cur = head;
                    const int rp1 = r + 1;
                    if (r + 1 >= head->StartPx) {
                        for (;;) {
                            if (r <= cur->EndPx) { cur->StartPx = l; return; }
                            VSpan_Node* nxt = cur->Next;
                            if (rp1 < nxt->StartPx) {       // gap: cur becomes [l..r]
                                cur->EndPx = r;
                                cur->StartPx = l;
                                return;
                            }
                            // consume cur (fully covered): new head, free old
                            heads[line] = nxt;
                            nxt->Prev = nullptr;
                            ar->freen(cur);
                            --SC[line];
                            cur = nxt;
                        }
                    }
                    // else: only LeftMost updated (gap before head)
                } else {                                    // covers the whole row (0x00547998)
                    int count = 0;
                    VSpan_Node* walk = head->Next;
                    VSpan_Node* last = nullptr;
                    while (walk) { last = walk; ++count; walk = walk->Next; }
                    if (count) {
                        last->Next = ar->free_head;
                        ar->free_head = head->Next;
                        head->Next = nullptr;
                        head->Prev = nullptr;
                    }
                    SC[line] -= count;
                    head->StartPx = l; head->EndPx = r;
                    tails[line] = head;
                    RM[line] = r;
                    LM[line] = l;
                }
            } else {                                        // disjoint before head (0x00547954)
                VSpan_Node* n = ar->alloc();
                if (!n) return;
                n->Prev = nullptr;
                n->Next = head;
                head->Prev = n;
                n->StartPx = l; n->EndPx = r;
                LM[line] = l;
                heads[line] = n;
                ++SC[line];
            }
        }
    }

    // -----------------------------------------------------------------------
    // Item model.

    struct ShapeItem {                       // deferred AddShape_Align (by value)
        const unsigned __int8* shape_base;
        const Shape_Info* si;
        int x;
        int y;
        int mirror;
    };

    struct GdiItem {                         // deferred Add_GDI_Clip_Mask (node ptr)
        DClipInfo_Node* sdi;
    };

    struct SpanRow {                         // one per-row span insert
        int left;
        int right;
        int row;
    };

    // Grow buffers (phase 1 writes band-locally; no sharing; capacities
    // settle after a few frames so steady state does no reallocs).
    template <typename T>
    struct GrowBuf {
        T* data = nullptr;
        int count = 0;
        int cap = 0;
        void push(const T& v) {
            if (count == cap) {
                const int nc = cap ? cap * 2 : 64;
                T* nd = static_cast<T*>(realloc(data, static_cast<size_t>(nc) * sizeof(T)));
                if (!nd) return;         // OOM: drop (stats show it; A/B fails loudly)
                data = nd;
                cap = nc;
            }
            data[count++] = v;
        }
        void clear() { count = 0; }
        void shutdown() { free(data); data = nullptr; count = cap = 0; }
    };

    GrowBuf<ShapeItem> g_shapes[bandpool::kMaxWorkers + 1];
    GrowBuf<GdiItem> g_gdis[bandpool::kMaxWorkers + 1];
    GrowBuf<SpanRow> g_spanbuf;          // phase-2 flat span list (main thread)
    GrowBuf<SpanRow> g_spansorted;       // sorted destination (swapped in place)
    std::vector<int> g_rowoff;           // per-window-row offsets (rows+1)
    int g_window_lo = 0;
    int g_window_rows = 0;

    // -----------------------------------------------------------------------
    // The 33-word match (vanilla `repe cmpsw` over [node+0Ch], ecx = 0x21).

    inline bool shape_match(const DClipInfo_Node* a, const DClipInfo_Node* b) {
        return memcmp(reinterpret_cast<const char*>(a) + 0x0C,
                      reinterpret_cast<const char*>(b) + 0x0C, 66) == 0;
    }

    // -----------------------------------------------------------------------
    // SERIAL path — vanilla primitives, transcribed loop structure. This is
    // validation gate (i): the whole region re-implemented, with the mask
    // adds still going through the ENGINE functions (AddSpan / AddShape_Align
    // / Add_GDI_Clip_Mask via their idb entries — the AddShape_Align entry
    // hook keeps the "span shape" row alive).

    void region_serial(RGE_View* view) {
        TSpan_List_Manager* mask = view->Master_Clip_Mask;
        if (!mask) return;
        // -- rect fills (0x0060F001..0x0060F087), instruction-exact
        if (view->Limited_Render_Rect) {
            if (view->Render_Rect1.left >= 0) {
                for (int i = view->Render_Rect1.top; i <= view->Render_Rect1.bottom; ++i)
                    TSpan_List_Manager__AddSpan(mask, view->Render_Rect1.left,
                                                view->Render_Rect1.right, i);
            }
            if (view->Use_Rect2 && view->Render_Rect2.left >= 0) {
                for (int i = view->Render_Rect2.top; i <= view->Render_Rect2.bottom; ++i)
                    TSpan_List_Manager__AddSpan(mask, view->Render_Rect2.left,
                                                view->Render_Rect2.right, i);
            }
        }
        // -- compare loops (0x0060F089..0x60F1C7). The whole loop section is
        // bucketed into B_Stage5MaskAdd (the §5.6 build share) so the derived
        // "s5 compare" line stays finite in serial windows too — in serial
        // mode the bucket is an UPPER BOUND (compares included); the exact
        // split comes from the MT windows (phase1 vs apply/gdi rows).
        DClipInfo_List* futur = view->futur_objs;
        DClipInfo_List* prior = view->prior_objs;
        if (futur && prior && futur->YLine_Size > 0) {
#ifdef EFPATCH_RENDER_TIMING
            const std::uint64_t t0 = qpc_now();
#endif
            unsigned adds = 0;
            DClipInfo_Node** const fheads = futur->Draw_Clip_Nodes;
            DClipInfo_Node** const pheads = prior->Draw_Clip_Nodes;
            const int prior_lines = prior->YLine_Size;
            for (int y = 0; y < futur->YLine_Size; ++y) {
                // vanilla indexes the prior array with the futur line index
                // unclamped; the sizes are equal in practice — count any
                // disagreement instead of reading out of bounds
                DClipInfo_Node* pchain = y < prior_lines ? pheads[y] : nullptr;
                if (y >= prior_lines) InterlockedIncrement(&g_lineClamps);
                for (DClipInfo_Node* kk = fheads[y]; kk; kk = kk->Next) {
                    if (kk->Draw_Level < 6) continue;
                    bool matched = false;
                    for (DClipInfo_Node* p = pchain; p; p = p->Next) {
                        if (shape_match(p, kk)) { p->Node_Type = 0xFF; matched = true; break; }
                    }
                    if (matched) continue;
                    ++adds;
                    if (kk->Node_Type)
                        RGE_View__Add_GDI_Clip_Mask(view, kk, mask);
                    else
                        TSpan_List_Manager__AddShape_Align(mask, kk->Shape_Base, kk->Shape,
                                                           kk->Draw_X, kk->Draw_Y,
                                                           (kk->Draw_Flag >> 1) & 1);
                }
                for (DClipInfo_Node* ll = pchain; ll; ll = ll->Next) {
                    if (ll->Draw_Level < 6 || ll->Node_Type == 0xFF) continue;
                    bool matched = false;
                    for (DClipInfo_Node* f = fheads[y]; f; f = f->Next) {
                        if (shape_match(ll, f)) { matched = true; break; }
                    }
                    if (!matched) {
                        ++adds;
                        if (ll->Node_Type)
                            RGE_View__Add_GDI_Clip_Mask(view, ll, mask);
                        else
                            TSpan_List_Manager__AddShape_Align(mask, ll->Shape_Base, ll->Shape,
                                                               ll->Draw_X, ll->Draw_Y,
                                                               (ll->Draw_Flag >> 1) & 1);
                    }
                }
            }
#ifdef EFPATCH_RENDER_TIMING
            rendertiming_cm_add(rendertiming::kCmMaskAdd, qpc_now() - t0, adds);
#endif
        }
    }

    // -----------------------------------------------------------------------
    // MT path — phase 1 compare bands, phase 2 row expansion + sort,
    // phase 3 row-band apply with band arenas, serial GDI tail.

    struct P1Job {
        DClipInfo_List* futur;
        DClipInfo_List* prior;
        int lines;
        int bands;
    };

    void p1_band_fn(void* user, int band) {
        const P1Job& j = *static_cast<const P1Job*>(user);
        const int base = j.lines / j.bands;
        const int rem = j.lines % j.bands;
        const int y0 = band * base + (band < rem ? band : rem);
        const int y1 = y0 + base + (band < rem ? 1 : 0);
        DClipInfo_List* futur = j.futur;
        DClipInfo_List* prior = j.prior;
        DClipInfo_Node** const fheads = futur->Draw_Clip_Nodes;
        DClipInfo_Node** const pheads = prior->Draw_Clip_Nodes;
        const int prior_lines = prior->YLine_Size;
        GrowBuf<ShapeItem>& sbuf = g_shapes[band];
        GrowBuf<GdiItem>& gbuf = g_gdis[band];
        sbuf.clear();
        gbuf.clear();
        for (int y = y0; y < y1; ++y) {
            DClipInfo_Node* pchain = y < prior_lines ? pheads[y] : nullptr;
            if (y >= prior_lines) InterlockedIncrement(&g_lineClamps);   // any band
            for (DClipInfo_Node* kk = fheads[y]; kk; kk = kk->Next) {
                if (kk->Draw_Level < 6) continue;
                bool matched = false;
                for (DClipInfo_Node* p = pchain; p; p = p->Next) {
                    if (shape_match(p, kk)) { p->Node_Type = 0xFF; matched = true; break; }
                }
                if (matched) continue;
                if (kk->Node_Type) gbuf.push({ kk });
                else sbuf.push({ kk->Shape_Base, kk->Shape, kk->Draw_X, kk->Draw_Y,
                                 (kk->Draw_Flag >> 1) & 1 });
            }
            for (DClipInfo_Node* ll = pchain; ll; ll = ll->Next) {
                if (ll->Draw_Level < 6 || ll->Node_Type == 0xFF) continue;
                bool matched = false;
                for (DClipInfo_Node* f = fheads[y]; f; f = f->Next) {
                    if (shape_match(ll, f)) { matched = true; break; }
                }
                if (!matched) {
                    if (ll->Node_Type) gbuf.push({ ll });
                    else sbuf.push({ ll->Shape_Base, ll->Shape, ll->Draw_X, ll->Draw_Y,
                                     (ll->Draw_Flag >> 1) & 1 });
                }
            }
        }
    }

    // Phase 2: rect fills + shape items -> per-row spans; counting sort by
    // master-mask row. Vanilla AddShape_Align per-row body (see header).
    void expand_all(RGE_View* view) {
        TSpan_List_Manager* mask = view->Master_Clip_Mask;
        g_spanbuf.clear();
        // rect fills (same gates as the serial path)
        if (view->Limited_Render_Rect) {
            if (view->Render_Rect1.left >= 0) {
                for (int i = view->Render_Rect1.top; i <= view->Render_Rect1.bottom; ++i)
                    g_spanbuf.push({ view->Render_Rect1.left, view->Render_Rect1.right, i });
            }
            if (view->Use_Rect2 && view->Render_Rect2.left >= 0) {
                for (int i = view->Render_Rect2.top; i <= view->Render_Rect2.bottom; ++i)
                    g_spanbuf.push({ view->Render_Rect2.left, view->Render_Rect2.right, i });
            }
        }
        // shape items -> per-row spans
        const int min_line = mask->Min_Line;
        const int max_line = mask->Max_Line;
        for (int b = 0; b <= bandpool::kMaxWorkers; ++b) {
            const GrowBuf<ShapeItem>& buf = g_shapes[b];
            for (int i = 0; i < buf.count; ++i) {
                const ShapeItem& it = buf.data[i];
                if (!it.si || it.si->Height <= 0) continue;
                const unsigned __int8* out = it.shape_base + it.si->Shape_Outline_Offset;
                const unsigned xend = static_cast<unsigned>(it.si->Width + it.x - 1);
                int lo = it.y;
                int hi = it.y + it.si->Height;
                if (lo < min_line) lo = min_line;
                if (hi > max_line + 1) hi = max_line + 1;
                for (int row = lo; row < hi; ++row) {
                    const int k = row - it.y;
                    const short lft = *reinterpret_cast<const short*>(out + 4 * k);
                    const short rgt = *reinterpret_cast<const short*>(out + 4 * k + 2);
                    if (lft < 0) continue;           // vanilla per-row validity check
                    int a, c;
                    if (it.mirror) {
                        a = static_cast<int>(static_cast<unsigned>(it.x + rgt) & 0xFFFFFFFCu);
                        c = static_cast<int>((xend - static_cast<unsigned>(lft)) | 3u);
                    } else {
                        a = static_cast<int>(static_cast<unsigned>(it.x + lft) & 0xFFFFFFFCu);
                        c = static_cast<int>((xend - static_cast<unsigned>(rgt)) | 3u);
                    }
                    g_spanbuf.push({ a, c, row });
                }
            }
        }
        // counting sort by row over the mask window [Min_Line..Max_Line]
        int lo = min_line;
        int hi = max_line;
        const int num_lines = mask->Num_Lines;
        if (lo < 0) lo = 0;
        if (hi > num_lines - 1) hi = num_lines - 1;
        g_window_lo = lo;
        g_window_rows = hi >= lo ? hi - lo + 1 : 0;
        if (!g_window_rows) {
            g_rowoff.assign(1, 0);
            return;
        }
        g_rowoff.assign(static_cast<size_t>(g_window_rows) + 1, 0);
        for (int i = 0; i < g_spanbuf.count; ++i) {
            const int r = g_spanbuf.data[i].row;
            if (r < lo || r > hi) continue;          // outside: AddSpan would refuse
            ++g_rowoff[static_cast<size_t>(r - lo) + 1];
        }
        for (int r = 0; r < g_window_rows; ++r)
            g_rowoff[static_cast<size_t>(r) + 1] += g_rowoff[r];
        // stable placement into the swap buffer (persistent; no per-frame
        // malloc once capacities settle)
        if (g_spansorted.cap < g_spanbuf.count) {
            const int nc = g_spanbuf.count * 2 + 64;
            SpanRow* nd = static_cast<SpanRow*>(
                realloc(g_spansorted.data, static_cast<size_t>(nc) * sizeof(SpanRow)));
            if (!nd) { g_window_rows = 0; return; }  // OOM: apply nothing this frame
            g_spansorted.data = nd;
            g_spansorted.cap = nc;
        }
        {
            std::vector<int> cur(g_rowoff.begin(), g_rowoff.end() - 1);
            for (int i = 0; i < g_spanbuf.count; ++i) {
                const SpanRow& sr = g_spanbuf.data[i];
                const int r = sr.row;
                if (r < lo || r > hi) continue;
                g_spansorted.data[cur[static_cast<size_t>(r - lo)]++] = sr;
            }
        }
        g_spansorted.count = g_spanbuf.count;
        // swap roles for the next frame (sorted data now lives in g_spanbuf)
        GrowBuf<SpanRow> tmp = g_spanbuf;
        g_spanbuf = g_spansorted;
        g_spansorted = tmp;
        g_spansorted.count = 0;
    }

    struct P3Job {
        TSpan_List_Manager* mask;
        int bands;
    };

    void p3_band_fn(void* user, int band) {
        const P3Job& j = *static_cast<const P3Job*>(user);
        const int base = g_window_rows / j.bands;
        const int rem = g_window_rows % j.bands;
        const int r0 = band * base + (band < rem ? band : rem);
        const int r1 = r0 + base + (band < rem ? 1 : 0);
        CmArena& ar = g_arenas[band];
        ar.reset();
        for (int r = r0; r < r1; ++r) {
            const int s0 = g_rowoff[static_cast<size_t>(r)];
            const int s1 = g_rowoff[static_cast<size_t>(r) + 1];
            if (s0 == s1) continue;
            const int row = g_window_lo + r;
            for (int k = s0; k < s1; ++k) {
                const SpanRow& sr = g_spanbuf.data[k];
                band_add_span(j.mask, &ar, sr.left, sr.right, row);
            }
        }
    }

    void region_mt(RGE_View* view) {
        TSpan_List_Manager* mask = view->Master_Clip_Mask;
        DClipInfo_List* futur = view->futur_objs;
        DClipInfo_List* prior = view->prior_objs;
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t0 = qpc_now();
#endif

        // phase 1: compares + deferral (bands over futur lines)
        P1Job j1{ futur, prior, futur->YLine_Size, 0 };
        j1.bands = bandpool::worker_count() >= 2 && j1.lines >= 32
            ? bandpool::worker_count() + 1 : 1;
        bandpool::run_parallel({ &p1_band_fn, &j1, j1.bands });
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t1 = qpc_now();
        rendertiming_cm_add(rendertiming::kCmPhase1, t1 - t0, 1);
#endif

        // phase 2: expansion + sort (main thread)
        expand_all(view);
        int shapes = 0, gdis = 0;
        for (int b = 0; b <= bandpool::kMaxWorkers; ++b) {
            shapes += g_shapes[b].count;
            gdis += g_gdis[b].count;
        }
        g_shapeItems += shapes;
        g_gdiItems += gdis;
        g_spanRows += g_spanbuf.count;

        // phase 3: apply (bands over mask rows; tiny work stays on main via
        // band 0 — the same code path)
        P3Job j3{ mask, 0 };
        j3.bands = bandpool::worker_count() >= 2 && g_window_rows >= 32 && g_spanbuf.count >= 64
            ? bandpool::worker_count() + 1 : 1;
        bandpool::run_parallel({ &p3_band_fn, &j3, j3.bands });
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t3 = qpc_now();
        rendertiming_cm_add(rendertiming::kCmApply, t3 - t1, 1);
        rendertiming_cm_add(rendertiming::kCmMaskAdd, t3 - t1, shapes + g_spanbuf.count);
#endif

        // tail: GDI items through the ORIGINAL function (rare — selection
        // boxes, ghosts, rally lines; keeps the line-Bresenham transcription
        // out of this file)
        if (gdis) {
            for (int b = 0; b <= bandpool::kMaxWorkers; ++b) {
                const GrowBuf<GdiItem>& buf = g_gdis[b];
                for (int i = 0; i < buf.count; ++i)
                    RGE_View__Add_GDI_Clip_Mask(view, buf.data[i].sdi, mask);
            }
        }
#ifdef EFPATCH_RENDER_TIMING
        const std::uint64_t t4 = qpc_now();
        rendertiming_cm_add(rendertiming::kCmGdi, t4 - t3, gdis);
        rendertiming_cm_add(rendertiming::kCmMaskAdd, t4 - t3, gdis);
#endif
        ++g_mtRegions;
    }

    // -----------------------------------------------------------------------
    // [CM-VERIFY] — in-place GDIV mask A/B. Snapshots record the master
    // mask's per-row interval sets + per-row ints and the prior nodes'
    // Node_Type bytes. Restore = vanilla ResetAll + re-add in ascending
    // order (reproduces the identical canonical set, head/tail/leftmost/
    // rightmost/span_count and chain layout — see the file header for why).
    // (EFPATCH_RENDER_VERIFY layer — compiles out of production builds.)

#ifdef EFPATCH_RENDER_VERIFY
    struct CmSnap {
        int rows = 0;
        std::vector<int> off;                                        // rows+1, in ints (pairs)
        std::vector<int> spans;                                      // 2 ints per interval
        std::vector<int> lm, rm, sc;
        std::vector<std::pair<DClipInfo_Node*, int>> marks;

        void capture(TSpan_List_Manager* m, DClipInfo_List* prior) {
            rows = m->Num_Lines > 0 ? m->Num_Lines : 0;
            off.assign(static_cast<size_t>(rows) + 1, 0);
            spans.clear();
            lm.assign(static_cast<size_t>(rows), 0);
            rm.assign(static_cast<size_t>(rows), 0);
            sc.assign(static_cast<size_t>(rows), 0);
            for (int r = 0; r < rows; ++r) {
                off[static_cast<size_t>(r)] = static_cast<int>(spans.size());
                lm[static_cast<size_t>(r)] = m->LeftMostPx[r];
                rm[static_cast<size_t>(r)] = m->RightMostPx[r];
                sc[static_cast<size_t>(r)] = m->Span_Count[r];
                for (VSpan_Node* n = m->Line_Head_Ptrs[r]; n; n = n->Next) {
                    spans.push_back(n->StartPx);
                    spans.push_back(n->EndPx);
                }
            }
            off[static_cast<size_t>(rows)] = static_cast<int>(spans.size());
            marks.clear();
            if (prior && prior->YLine_Size > 0) {
                for (int y = 0; y < prior->YLine_Size; ++y)
                    for (DClipInfo_Node* n = prior->Draw_Clip_Nodes[y]; n; n = n->Next)
                        marks.emplace_back(n, static_cast<int>(n->Node_Type));
            }
        }

        void restore(TSpan_List_Manager* m, DClipInfo_List* prior) const {
            TSpan_List_Manager__ResetAll(m);
            for (int r = 0; r < rows; ++r) {
                const int s0 = off[static_cast<size_t>(r)];
                const int s1 = off[static_cast<size_t>(r) + 1];
                for (int k = s0; k < s1; k += 2)
                    TSpan_List_Manager__AddSpan(m, spans[static_cast<size_t>(k)],
                                                spans[static_cast<size_t>(k) + 1], r);
            }
            for (const auto& mk : marks)
                mk.first->Node_Type = static_cast<unsigned __int8>(mk.second);
        }

        // kind: 0 Num_Lines, 1 interval count, 2 interval, 3 LeftMost,
        //       4 RightMost, 5 Span_Count, 6 mark population, 7 mark value
        bool same(const CmSnap& o, int& row_out, int& kind_out,
                  int& a_out, int& b_out) const {
            if (rows != o.rows) {
                kind_out = 0; a_out = rows; b_out = o.rows; row_out = -1;
                return false;
            }
            for (int r = 0; r < rows; ++r) {
                const int s0 = off[static_cast<size_t>(r)];
                const int s1 = off[static_cast<size_t>(r) + 1];
                const int d0 = o.off[static_cast<size_t>(r)];
                const int d1 = o.off[static_cast<size_t>(r) + 1];
                if (s1 - s0 != d1 - d0) {
                    row_out = r; kind_out = 1;
                    a_out = (s1 - s0) / 2; b_out = (d1 - d0) / 2;
                    return false;
                }
                for (int k = 0; k < s1 - s0; k += 2) {
                    if (spans[static_cast<size_t>(s0 + k)] != o.spans[static_cast<size_t>(d0 + k)] ||
                        spans[static_cast<size_t>(s0 + k + 1)] != o.spans[static_cast<size_t>(d0 + k + 1)]) {
                        row_out = r; kind_out = 2;
                        a_out = spans[static_cast<size_t>(s0 + k)];
                        b_out = o.spans[static_cast<size_t>(d0 + k)];
                        return false;
                    }
                }
                if (lm[static_cast<size_t>(r)] != o.lm[static_cast<size_t>(r)]) {
                    row_out = r; kind_out = 3;
                    a_out = lm[static_cast<size_t>(r)]; b_out = o.lm[static_cast<size_t>(r)];
                    return false;
                }
                if (rm[static_cast<size_t>(r)] != o.rm[static_cast<size_t>(r)]) {
                    row_out = r; kind_out = 4;
                    a_out = rm[static_cast<size_t>(r)]; b_out = o.rm[static_cast<size_t>(r)];
                    return false;
                }
                if (sc[static_cast<size_t>(r)] != o.sc[static_cast<size_t>(r)]) {
                    row_out = r; kind_out = 5;
                    a_out = sc[static_cast<size_t>(r)]; b_out = o.sc[static_cast<size_t>(r)];
                    return false;
                }
            }
            if (marks.size() != o.marks.size()) {
                row_out = -1; kind_out = 6;
                a_out = static_cast<int>(marks.size());
                b_out = static_cast<int>(o.marks.size());
                return false;
            }
            for (size_t i = 0; i < marks.size(); ++i) {
                if (marks[i].second != o.marks[i].second) {
                    row_out = -1; kind_out = 7;
                    a_out = marks[i].second; b_out = o.marks[i].second;
                    return false;
                }
            }
            return true;
        }
    };

    CmSnap g_snap0;                      // pre-region state
    CmSnap g_snapOwn;                    // own result
    bool g_verifyInFlight = false;       // between the head stub and the tail thunk

    // Tail patch handler (runs from cm_tail_thunk, render thread, inside the
    // vft frame): diff own-vs-vanilla, restore the own result, re-arm the
    // detour. Self-healing: a failed re-arm write can leave a stray tail
    // patch or an unpatched head; every entry state below recovers to
    // "detour live" or "region vanilla", never to a corrupt mix.
    void verify_tail(RGE_View* view) {
        if (!g_verifyInFlight) {
            // stray hit: the tail patch survived a failed re-arm while the
            // head detour is live — this frame ran the OWN path. Keep its
            // result, restore the vanilla tail, keep the detour, count
            // nothing (a diff against the stale own snapshot would lie).
            write_bytes(kTailAddr, kTailBytes, 5);
            g_tailTargetAbs = reinterpret_cast<void*>(kTailAddr);
            Log("[CM-VERIFY] stray tail hit after a failed re-arm - detour "
                "kept, own frame stands\r\n");
            return;
        }
        CmSnap van;
        van.capture(view->Master_Clip_Mask, view->prior_objs);
        int fr = -1, fk = 0, fa = 0, fb = 0;
        const bool equal = g_snapOwn.same(van, fr, fk, fa, fb);
        ++g_verifyCount;
        ++g_verifyFrames;
        ++g_vanillaFrames;
        if (!equal) {
            ++g_verifyDiffFrames;
            static const char* const kKind[] = {
                "Num_Lines", "interval count", "interval", "LeftMost",
                "RightMost", "Span_Count", "mark population", "mark value"
            };
            char line[192];
            std::snprintf(line, sizeof(line),
                          "[CM-VERIFY] DIFF frame %d: %s, first row %d "
                          "(own %d / van %d)\r\n",
                          g_verifyCount,
                          fk >= 0 && fk <= 7 ? kKind[fk] : "?",
                          fr, fa, fb);
            Log(line);
        }
        // continue the frame with the OWN result (production behavior)
        g_snapOwn.restore(view->Master_Clip_Mask, view->prior_objs);
        // re-arm the detour + restore the vanilla tail; on write failure
        // DISARM entirely (vanilla region from then on — correct and safe)
        const bool headOk = patch_jmp(kHeadAddr, reinterpret_cast<const void*>(&cm_thunk));
        const bool tailOk = write_bytes(kTailAddr, kTailBytes, 5);
        if (headOk && tailOk) {
            g_tailTargetAbs = reinterpret_cast<void*>(kTailAddr);
            g_verifyInFlight = false;
        } else {
            write_bytes(kTailAddr, kTailBytes, 5);      // best effort
            g_tailTargetAbs = reinterpret_cast<void*>(kTailAddr);
            g_verifyInFlight = false;
            g_verifyArmed = false;
            g_detourLive = headOk;                      // stats reflect reality
            Log("[CM-VERIFY] re-arm writes FAILED - disarmed; the region runs "
                "vanilla (head) or detour-serial (head ok, tail stray recovery "
                "on the next frame)\r\n");
        }
        if (g_verifyCount >= kVerifyCap) {
            char line[160];
            std::snprintf(line, sizeof(line),
                          "[CM-VERIFY] done: %d frames, %llu with diffs "
                          "(gb-clipmask.log); detour re-armed\r\n",
                          g_verifyCount,
                          static_cast<unsigned long long>(g_verifyDiffFrames));
            Log(line);
            g_verifyArmed = false;
        }
    }
#endif   // EFPATCH_RENDER_VERIFY

    // -----------------------------------------------------------------------
    // The dispatcher (thunk entry): pick serial vs MT, run the [CM-VERIFY]
    // dance when armed.

    void region_dispatch(RGE_View* view) {
        ++g_regions;
        const bool mt = mt_path_wanted()
            && view->futur_objs && view->prior_objs && view->Master_Clip_Mask
            && view->futur_objs->YLine_Size >= 96
            && view->Master_Clip_Mask->Num_Lines > 0;

#ifdef EFPATCH_RENDER_VERIFY
        if (g_verifyArmed && g_verifyCount < kVerifyCap && !g_verifyInFlight
            && view->Master_Clip_Mask && view->prior_objs) {
            // 1. S0 -> own run (the production path) -> S_own -> unwind to S0
            g_verifyInFlight = true;
            g_snap0.capture(view->Master_Clip_Mask, view->prior_objs);
            if (mt) region_mt(view);
            else { region_serial(view); ++g_serialRegions; }
            g_snapOwn.capture(view->Master_Clip_Mask, view->prior_objs);
            g_snap0.restore(view->Master_Clip_Mask, view->prior_objs);
            // 2. hand the frame to the VANILLA region: unpatch the head,
            //    patch the tail, retarget the thunk jump. The tail patch
            //    catches the vanilla region's end (0x0060F1EF) and routes
            //    through cm_tail_thunk -> verify_tail. If either write
            //    fails, recover instead of risking a stuck unpatched head:
            //    re-run the own path (the mask must end post-region), put
            //    the detour back, count a skipped frame.
            const bool headOk = write_bytes(kHeadAddr, kHeadBytes, 5);
            const bool tailOk = headOk && patch_jmp(kTailAddr, reinterpret_cast<const void*>(&cm_tail_thunk));
            if (!tailOk) {
                if (mt) region_mt(view);
                else { region_serial(view); ++g_serialRegions; }
                patch_jmp(kHeadAddr, reinterpret_cast<const void*>(&cm_thunk));
                write_bytes(kTailAddr, kTailBytes, 5);
                g_tailTargetAbs = reinterpret_cast<void*>(kTailAddr);
                g_verifyInFlight = false;
                Log("[CM-VERIFY] patch write failed - vanilla leg skipped, "
                    "own result stands, detour re-armed\r\n");
                return;
            }
            g_tailTargetAbs = reinterpret_cast<void*>(kHeadAddr);
            return;   // thunk tail: restore esi/edi, jmp 0x0060EFF3 (vanilla)
        }
#endif   // EFPATCH_RENDER_VERIFY

        if (mt) region_mt(view);
        else { region_serial(view); ++g_serialRegions; }
    }

} // namespace

// ---------------------------------------------------------------------------
// The thunks (naked; the register contract is documented in clipmask.h).
// Plain extern "C" symbols so the inline asm resolves the names.

extern "C" void __cdecl cm_region_impl(RGE_View* view) {
    // the anon-namespace dispatcher — same TU, direct call
    region_dispatch(view);
}

#ifdef EFPATCH_RENDER_VERIFY
extern "C" void __cdecl cm_verify_tail_entry(RGE_View* view) {
    verify_tail(view);
}
#endif

__declspec(naked) static void cm_thunk() {
    _asm {
        push    ebp                                ; cdecl arg1 = the view
        call    cm_region_impl
        add     esp, 4
        mov     esi, [esp+0C8h]                    ; save_render_rect.left
        mov     edi, [esp+0CCh]                    ; save_render_rect.top
        jmp     dword ptr [g_tailTargetAbs]        ; 0x0060F1EF (verify: 0x0060EFF3)
    }
}

#ifdef EFPATCH_RENDER_VERIFY
__declspec(naked) static void cm_tail_thunk() {
    _asm {
        push    ebp
        call    cm_verify_tail_entry
        add     esp, 4
        mov     ebx, [ebp+90h]                     ; the stolen tail instruction
        mov     eax, 0060F1F5h                     ; continue the compose prep
        jmp     eax
    }
}
#endif   // EFPATCH_RENDER_VERIFY

namespace clipmask {

bool mt_active() {
    const bool gate = g_autoWindows > 0 ? g_autoMtOn : g_mtOn;
    return gate && spritereplay::mt_ready();
}

void set_mt(bool on) { g_mtOn = on; }
bool mt_enabled() { return g_mtOn; }

#ifdef EFPATCH_RENDER_VERIFY
bool verify_armed() { return g_verifyArmed; }

void arm_verify(bool on) {
    g_verifyArmed = on;
    g_verifyCount = 0;
    char line[128];
    std::snprintf(line, sizeof(line),
                  "[CM-VERIFY] %s (cap %d frames; vanilla region runs IN PLACE "
                  "per frame; watches gb-clipmask.log)\r\n",
                  on ? "armed" : "disarmed", kVerifyCap);
    Log(line);
}
#endif   // EFPATCH_RENDER_VERIFY

#ifdef EFPATCH_RENDER_TIMING
void set_auto(int windows_per_phase) {
    g_autoWindows = windows_per_phase < 0 ? 0 : windows_per_phase;
    g_autoCount = 0;
    if (g_autoWindows >= 2)
        g_autoMtOn = true;   // rotation starts ON
}

int auto_windows_per_phase() { return g_autoWindows; }

const char* auto_window_tick() {
    if (g_autoWindows <= 0)
        return g_mtOn ? "on" : "off";
    const char* stamp = g_autoMtOn ? "on" : "off";
    if (++g_autoCount >= g_autoWindows) {
        g_autoCount = 0;
        g_autoMtOn = !g_autoMtOn;
        char line[96];
        std::snprintf(line, sizeof(line), "[CM-AUTO] -> %s\r\n",
                      g_autoMtOn ? "on" : "off");
        Log(line);
    }
    return stamp;
}
#endif

int write_stats(char* out, int cap) {
    if (!out || cap <= 0) return 0;
    int off = std::snprintf(out, static_cast<size_t>(cap),
                            "clipmask: detour %s, mt %s (gate %s)",
                            g_detourLive ? "live" : "OFF",
                            (g_autoWindows > 0 ? g_autoMtOn : g_mtOn) ? "on" : "off",
                            spritereplay::mt_ready() ? "ready" : "not-ready");
#ifdef EFPATCH_RENDER_TIMING
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             ", auto %d win/phase", g_autoWindows);
#endif
#ifdef EFPATCH_RENDER_VERIFY
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             ", verify %s (%d/%d, diffs %llu/%llu)",
                             g_verifyArmed ? "armed" : "off",
                             g_verifyCount, kVerifyCap,
                             static_cast<unsigned long long>(g_verifyDiffFrames),
                             static_cast<unsigned long long>(g_verifyFrames));
#endif
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             "; regions %llu "
                             "(serial %llu, mt %llu), items %llu shape / %llu gdi, "
                             "spanrows %llu, line-clamps %llu",
                             static_cast<unsigned long long>(g_regions),
                             static_cast<unsigned long long>(g_serialRegions),
                             static_cast<unsigned long long>(g_mtRegions),
                             static_cast<unsigned long long>(g_shapeItems),
                             static_cast<unsigned long long>(g_gdiItems),
                             static_cast<unsigned long long>(g_spanRows),
                             static_cast<unsigned long long>(g_lineClamps));
#ifdef EFPATCH_RENDER_VERIFY
    if (off > 0 && off < cap)
        off += std::snprintf(out + off, static_cast<size_t>(cap - off),
                             ", vanilla %llu",
                             static_cast<unsigned long long>(g_vanillaFrames));
#endif
    if (off < 0) off = 0;
    if (off > cap - 1) off = cap - 1;
    return off;
}

void initializeClipmask(HMODULE module) {
    SetLogPath(module);

    char env[16] = {};
    size_t len = 0;
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_CLIPMASK_DISABLE") && len > 0
        && (_stricmp(env, "1") == 0 || _stricmp(env, "on") == 0)) {
        Log("[CLIPMASK] EFPATCH_CLIPMASK_DISABLE set - region left vanilla "
            "(no flow-redirect; /clipmask unavailable)\r\n");
        return;
    }
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_CLIPMASK_MT") && len > 0)
        g_mtOn = !(_stricmp(env, "0") == 0 || _stricmp(env, "off") == 0);
#ifdef EFPATCH_RENDER_VERIFY
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_CLIPMASK_VERIFY") && len > 0
        && _stricmp(env, "1") == 0) {
        g_verifyArmed = true;
        g_verifyCount = 0;
    }
#endif
#ifdef EFPATCH_RENDER_TIMING
    if (!getenv_s(&len, env, sizeof(env), "EFPATCH_CLIPMASK_AUTO") && len > 0) {
        const int v = atoi(env);
        set_auto(v >= 2 ? v : 0);
    }
#endif

    // Byte verification at both patch points (the listing is the ground
    // truth; refuse anything else instead of corrupting an unknown build).
    if (memcmp(reinterpret_cast<const void*>(kHeadAddr), kHeadBytes, 5) != 0 ||
        memcmp(reinterpret_cast<const void*>(kTailAddr), kTailBytes, 5) != 0) {
        char line[160];
        std::snprintf(line, sizeof(line),
                      "[CLIPMASK] refusing install: bytes at %08X/%08X do not match "
                      "the verified listing\r\n",
                      static_cast<unsigned>(kHeadAddr), static_cast<unsigned>(kTailAddr));
        Log(line);
        return;
    }

    g_tailTargetAbs = reinterpret_cast<void*>(kTailAddr);
    if (!patch_jmp(kHeadAddr, reinterpret_cast<const void*>(&cm_thunk))) {
        Log("[CLIPMASK] refusing install: head patch write failed\r\n");
        return;
    }
    g_detourLive = true;

    char line[192];
#ifdef EFPATCH_RENDER_VERIFY
    std::snprintf(line, sizeof(line),
                  "[CLIPMASK] flow-redirect live: 0x0060EFF3 -> clipmask thunk "
                  "(serial transcription live, MT %s, verify %s; "
                  "[CM-VERIFY] runs the vanilla region in place per frame)\r\n",
                  g_mtOn ? "on" : "off", g_verifyArmed ? "armed" : "off");
#else
    std::snprintf(line, sizeof(line),
                  "[CLIPMASK] flow-redirect live: 0x0060EFF3 -> clipmask thunk "
                  "(serial transcription live, MT %s; verification compiled out)\r\n",
                  g_mtOn ? "on" : "off");
#endif
    Log(line);
}

} // namespace clipmask
