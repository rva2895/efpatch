# Genie engine rendering pipeline — multi-threading analysis

*SW: Galactic Battlegrounds (`battlegrounds_x2.exe`), decompiled source `battlegrounds_x2.c`, listing `battlegrounds_x2.lst`, typed API in `cheatdll/src/idb/idb_functions.h` / `idb_types.h`. Addresses below are for the supported x2 build.*

## 1. Executive summary

The engine renders the entire world **single-threaded**, but its design is friendlier to
multi-threading than a first read suggests. The frame is already split into a
*record* phase (objects register draw commands into a deferred list) and a *replay*
phase (the list is blitted in painter order), and the blitter is natively
span-clipped per destination row. Three concrete, ranked opportunities fall out of
the analysis:

| # | Opportunity | Expected gain | Effort | Risk |
|---|-------------|--------------|--------|------|
| 1 | Parallel **final sprite replay** (draw levels 6–40) with row-band fork-join | High (largest per-pixel stage in busy scenes) | High — needs a re-entrant blitter first | Medium, correctness provable by construction |
| 2 | Parallel **dynamic terrain tile recomposition** (`draw_tile` blend/ICM work) | High while scrolling / animating terrain, ~0 on static camera | Medium | Low-medium (cache mutation must be serialized) |
| 3 | Parallel **`PtrSpanCopy`** compose (save_area1 → render_area) | Moderate (memcpy-bound, scales with viewport) | Low once the fork-join infra exists | Very low (rows are disjoint) |

**Hard prerequisite for #1 (and useful for #2):** the "This is Cool" ASM sprite
blitter (`THIS_COD` section, 0x00648000–0x00652xxx) keeps *all* of its interpreter
state in module-level globals — it is not re-entrant. The viable fix in this
project's patch-DLL model is a **context-based C++ reimplementation** of the SLP
interpreter (the ASM stays as a fallback for unknown paths); a binary patch of the
ASM is not practical (see §4.2).

The zoom present (`zoom.cpp`) already demonstrated the fork-join band pattern that
all three opportunities reuse; the same worker pool (cores − 2, main thread
participating) can serve the sprite replay, the terrain pre-pass, and the compose,
sequenced within the frame.

## 2. Frame anatomy

```
TRIBE_Screen_Game::draw                                  (panel tree driver)
RGE_Main_View::draw (0x00618DF5 callsite → RGE_View::draw)
└─ RGE_View::draw                              0x0060B590
   ├─ reset span masks (Terrain, Terrain_Fog, Master)
   ├─ RGE_View::update                         0x0060BCC0   camera / map_scr offsets
   ├─ scroll optimization (render_terrain_mode):
   │    OverlayMemCopy / CreateBlitQueue+ProcessQueuedBlit   0x0060B4B0
   │    (async DDraw BltFast when UsingVidMem; float-delta row rotation of save_area1)
   ├─ RGE_View::draw_view(0xA, save_area1)     0x0060BF40
   │  TDrawArea::Lock(save_area1)                           the world frame:
   │  └─ RGE_View::view_function_terrain      0x0060DBE0
   │     [1] diagonal tile walk (see §2.1)                 terrain + object capture
   │     [2] outline / GDI nodes, mouse pick
   │     [3] YLine buckets → Draw_Level chains (levels 0..40)
   │     [4] replay levels 0–5 into save_area1 (2 passes: normal + fog)
   │     [5] Merge_n_Align masks; AddShape_Align for level ≥ 6 sprites
   │     [6] TDrawArea::PtrSpanCopy           0x004738F0   save_area1 → render_area
   │     [7] Update_Render_Pointers           0x0060F550   + ASMSet_Surface_Info(render_area)
   │     [8] replay levels 6–40 into render_area           ASMDraw_Sprite per node
   │     [9] TDrawArea::Unlock; swap futur_objs ⇄ prior_objs
   │  (zoom.cpp HookedDrawView wraps this, then PresentZoomedFrame — already MT)
   └─ draw_finish → TDrawSystem::Paint         0x00471CB0   present to display
```

### 2.1 The tile walk (stage [1])

`view_function_terrain` walks the visible map as diagonal scanlines
(`v28 & 1` alternates geometry steps; `MouseSystem→Poll` every 4th line). Per tile:

* visibility test (`VIEW_TileVisibleMask` / `VIEW_TileFoggedMask` = the player's
  `mutualVisibleMask` / `mutualExploredMask`),
* `RGE_View::draw_tile` 0x0060FE60 — dynamic terrain recomposition (see below),
* `RGE_View::draw_terrain_shape` 0x00610BB0 — blit the tile through
  `TShape::shape_draw` → ASMDraw_Sprite, twice when fogged (fog pass then normal
  pass), clipped by `Terrain_Clip_Mask` / `Terrain_Fog_Clip_Mask`
  (`CurSpanList` on the render area selects the mask),
* `RGE_Map::OL_Draw` 0x00496E80 — for each object on the tile, with
  `SDI_Capture_Info = 1`: `RGE_Sprite::do_draw` 0x0054A3A0 →
  `TShape::shape_draw` records a `DClipInfo_Node` into `futur_objs`
  (`DClipInfo_List::AddDrawNode` 0x00614000). Nothing is blitted here.
* `RGE_Sprite_Particle_System::draw_list` for tile particles.

### 2.2 Dynamic terrain recomposition (`draw_tile`)

Tiles are not blitted from static art: `draw_tile` composes each tile's pixels
into a cached `TShape` (`tile->TileShape`):

* edge-pattern masks from the 8-neighbour terrain types
  (`GetPatternMasks1..16`, `graphics_detail` 2+),
* neighbour blend into `TempBlendShape` / `TileShape` via
  `RGE_View::AlphaBlendTiles` / `NonAlphaBlendTiles` 0x0060A4D0,
* per-pixel light-map / ICM shading (`FilterMask`, `LightMaps`, `PalICMOffset`,
  `LoQualShadingLookup`) for detail levels 0–3.

The cache is `RGE_Map::GetCachedDynamicTile` 0x004973E0: per-tile-type free/used
lists with an off-screen eviction scan, sized by physical RAM (400–2500 nodes,
`Init_Dynamic_Tile_Cache`). Only dirty tiles recompose (static camera ≈ no work;
scrolling or animated terrain ≈ every tile).

### 2.3 The deferred draw list (`futur_objs` / `prior_objs`)

`DClipInfo_List` (idb_types.h) is a pool-allocated double-buffered command list:

* capture: `AddDrawNode` stores shape base, `Shape_Info`, `Draw_X/Y`,
  `Draw_Flag` (mirror / shadow bits), `Xform_Mask` (player colour), draw level,
  object id, occluders (`OccludingShape/Num`, `Special1Color`),
* level assignment: sprites land in per-Y-line buckets (`Draw_Clip_Nodes`,
  `YLine_Size`), then buckets are chained into per-level lists
  (`Draw_Level_Head/Tail`, `Max_Draw_Levels` = 41; sprites 0–5, world objects
  6–23, overlays 24+, GDI/panel nodes 30/39/40),
* `prior_objs` keeps the previous frame's list for occlusion culling
  (`Node_Type = -1` marks nodes hidden behind later sprites; compare loops at
  stage [5]),
* the list is **fully rebuilt and reset every frame**
  (`memset` of buckets, `Free_Blocks` reset, swap at frame end).

### 2.4 The two replay passes

**Levels 0–5** (shadows, decals, elevation footprints) replay *early*, straight
into `save_area1`, under the terrain clip masks, two passes each (normal +
fog): `ASMSet_Surface_Info(save_area1->CurDisplayOffsets, …)` →
`ASMDraw_Sprite(...)` per node (`view_function_terrain` at .c:443390–443410).

**Levels 6–40** replay *after* the compose: `PtrSpanCopy` copies the terrain
pixels from `save_area1` into `render_area` *only* through the master span mask
regions where a sprite or GDI node will draw (dirty-rect optimization), then each
node blits directly into `render_area`:

```c
ASMSet_Color_Xform(node->Xform_Mask);
ASMSet_Special_Colors(node->OccludingShape, node->OccludingShapeNum);
ASMDraw_Sprite(node->Shape_Base, node->Draw_X, node->Draw_Y, ...);
// plus per-node shadow bits → ASMSet_Shadowing; selection "hidden unit"
// occlusion via ASMSetStaticClipMask + ASMSpecialDraw_Sprite
```

`Draw_GDI_Object` nodes (polyline selection boxes etc.) route through
`TDrawArea::DrawLine` → `ASMDraw_HLine` — software lines, same global-state
machinery, not Win32 GDI.

## 3. Concurrency inventory

### 3.1 What already runs concurrently

* **Nothing in the engine.** No `CreateThread`/`_beginthreadex` anywhere in the
  decompiled exe; audio runs on OS callbacks (DirectSound/waveOut), and DirectDraw
  may blit async (the `Blt_Queue` polls `GetBltStatus`).
* **efpatch's zoom present** (`zoom.cpp`) already runs the only worker pool:
  `cores − 2` persistent workers + main thread, fork-join per frame, band-grab
  via `InterlockedDecrement`, auto-reset join event. Bands write disjoint rows of
  a surface that only the main thread touches otherwise; the main thread joins
  before returning (the engine blits immediately after). This is the proven
  template.

### 3.2 Shared mutable state per frame (the hazards)

| State | Owner | Mutated in | Notes |
|---|---|---|---|
| ASM blitter globals (§4.1) | process-wide | every blit | the core blocker |
| `futur_objs` pool + buckets | view | walk + stage [5] | rebuilt per frame |
| `Terrain_Clip_Mask`, `Terrain_Fog_Clip_Mask`, `Master_Clip_Mask` (`TSpan_List_Manager`) | view | per tile / stage [5] | per-row span chains |
| `save_area1`, `render_area` pixels | view | walk / compose / replay | locked via `TDrawArea::Lock` |
| dynamic tile cache (`FreeByType`, `UsedByType*`, `DynamicTileCacheUsed`) | map | `GetCachedDynamicTile` | LRU-ish, eviction steals neighbours' buffers |
| `TempBlendShape` | view | per blended tile | a single scratch shape |
| `tile->TileShape`, `last_drawn_as`, `terrain_types[].drawn` | map | per tile | counters + cache fields |
| frame globals: `VIEW_map_scr_x/y_offset`, `VIEW_Tile*Mask`, `Global_Draw_Flags`, `SDI_Capture_Info`, `SDI_Draw_Level/Line/Object_ID`, `map_current_x/y`, `View_Tiles_Drawn` | process | walk | set/read during the walk |
| `TMousePointer::Poll` | process | every 4th diagonal line | input polling mid-render |
| `base_game->add_to_timing` | process | frame timing | category 6/11/12/17 |

### 3.3 What is conveniently *read-only* during the replay

* the whole `futur_objs` level chains (built at stages [1–3], consumed at [4]/[8]),
* the span masks (built before each consumer stage),
* `prior_objs` (occlusion marks settled in stage [5]),
* `save_area1` pixels after the walk completes,
* all shape/SLP data, colour tables, `Xlate_Table`.

This is what makes the **replay** stages safe targets: they consume finished,
frozen data and only write pixels.

## 4. The ASM blitter ("This is Cool") — the pivotal blocker

### 4.1 State catalog

`ASMDraw_Sprite` 0x00651BC0 is an SLP command interpreter (16 base + extended
commands, `slp_draw_commands` jump tables) whose entire working set lives in
`ds:` globals set through the `ASMSet_*` API:

| Global | Writer | Role |
|---|---|---|
| `Buffer_Line_Ptrs` | `ASMSet_Surface_Info` | dest row-pointer table |
| `Span_List_Head_Ptrs`, `Span_List_Tail_Ptrs` | `ASMSet_Surface_Info` | per-row clip spans |
| `Min_Line`, `Max_Line`, `Min_Span_Px`, `Max_Span_Px` | `ASMSet_Surface_Info` | clip bounds |
| `color_xform`, `primary_`/`alternate_color_xform` | `ASMSet_Color_Xform` | player-colour transform |
| `shadowing_and/or[4]` | `ASMSet_Shadowing` | shadow/HUD colour ops |
| `Xlate_Table` | `ASMSet_Xlate_Table` | colour translation |
| `dword_7A4094/98`, `special_colors_enabled` | `ASMSet/Enable_Special_Colors` | occluder colours |
| `color_and/or`, `color_xform_and` | derived per blit | per-pixel op masks |
| `dword_7A400C..7A4054`, `off_7A4044` | per blit | interpreter scratch: data/outline ptrs, dst ptr, span cursor, y-counter, command return trampoline (`off_7A4044`, 655 refs) |

Reference counts in the listing: `off_7A4044` 655, `color_and` 534, `color_or`
359, `color_xform_and` 186, scratch ~200, setters ~110 — **≈1.9k sites total**,
all inside the `THIS_COD` section.

### 4.2 Re-entrancy verdict

Two threads cannot interleave blits: every call first writes the shared scratch
(`dword_7A4024/28/38`, `color_*`) and then reads it back hundreds of times
through the command handlers; any interleaving corrupts both sprites. Worse, the
set→draw pairs from the C side (`ASMSet_Color_Xform(node)` → `ASMDraw_Sprite`)
are not atomic, so even disjoint sprite sets race.

Fixing this by binary patching is impractical: the accesses are hard-coded
`ds:disp32` forms (5-byte `mov`/`cmp`), and a TLS/segment-based per-thread base
would need 7+ bytes per site plus code caves for ~1.9k sites.

**The practical route** (consistent with how this project already replaces
`Get_Cursor_Position`, `draw_view_rect`, etc.): a C++ reimplementation of the SLP
interpreter taking a `BlitContext&` —

```c
struct BlitContext {
    // surface
    std::uint8_t** Buffer_Line_Ptrs;
    VSpan_Node** Span_Head; VSpan_Node** Span_Tail;
    int Min_Line, Max_Line, Min_Span_Px, Max_Span_Px;
    // state
    std::uint32_t Xlate_Table, color_xform, primary_xform, alternate_xform;
    std::uint32_t shadow_and[4], shadow_or[4];
    std::uint32_t special_color1, special_color2; int special_enabled;
    // scratch
    const std::uint8_t* data; const std::uint8_t* outline; std::uint8_t* dst; ...
};
int ASMDraw_Sprite_ctx(BlitContext& ctx, void* slp, int x, int y, int w, int h,
                       int data_offset, int outline_offset, int fog);
```

* one context per thread (worker-local), initialized from the same
  `ASMSet_*` inputs the C caller already computes;
* the command set is small and the palette-space pixel ops are already
  reimplemented in this codebase (`zoom.cpp` half-mix/minify tables,
  `terrain_blend.cpp`);
* verification: the project's frame-dump probes (`zoom_probe_*.bmp`) give an
  A/B harness — run vanilla ASM path and ctx path in alternation, diff.
* the `Draw_Flag` bit contract is already captured in zoom/fog work
  (`fog_draw = flag & 1`, mirror = bit 1, shadow bits 4/8 with the
  `Global_Draw_Flags` masks) — the interpreter's per-row span walk and
  `Min_Line` clamping prologue (0x651BC6–0x651C14) maps 1:1 to C.

## 5. Opportunities, ranked

### 5.1 [P1] Parallel final sprite replay (levels 6–40)

**Why this stage:** it is the biggest pixel-pushing stage in busy scenes
(every unit, building, projectile, UI overlay), it consumes the frozen
`futur_objs` chains, and — critically — **the blitter's interface already
supports row-banded rendering**: `Min_Line`/`Max_Line` clip vertically and the
span lists clip per row. A band worker draws the *entire* level chain in painter
order with its band's clip; every pixel row is written by exactly one worker, so
overlap/painter correctness holds *by construction* — no reordering, no
z-buffer, no double writes.

**Design**

```
stage [8'] (MT, replaces stage [8] when enabled):
  partition render_area rows into B bands (B = worker_count + 1)
  for each band b: ctx[b] = main ctx with Min_Line/Max_Line = band rows
  fork: workers + main grab bands atomically (zoom.cpp pattern);
        per band: walk Draw_Level_Head[6..40] in order, skipping
          - GDI nodes (Node_Type != 0) → main thread only
          - Special1Color/occluded-sprite sub-pass → main thread only
        set per-node state into ctx, call ASMDraw_Sprite_ctx
  join before returning (engine blits immediately after, like the present)
```

* level-0–5 early replay can use the same scheme into `save_area1` later.
* sprites straddling band edges pay only setup duplication (header walk,
  clip-out) — pixel work stays disjoint; overhead ~5–10%.
* the occlusion sub-pass (`ASMSetStaticClipMask` + `ASMSpecialDraw_Sprite`,
  selection circles over hidden units) is rare; keep it sequential on the main
  thread after the band pass (it draws over the same rows — must re-draw after
  join, which it already does in vanilla order).
* `Draw_GDI_Object` (selection boxes, drag rect) is negligible; keep on main.
* contention with the zoom present: none — they are sequential within a frame;
  share the same worker pool and semaphore/event primitives.

**Risk:** medium. Pixel-level races are impossible (row-disjoint), so failures
are confined to missed nodes or band math — verifiable with the A/B frame dumps
and by checksumming the viewport (the project already has
`rge_checksum_dump*.txt` tooling for sim state; the same idea works for pixels).

**Gain:** scales with unit count × sprite size. In late-game scenes this stage
dominates; 3–4× wall-clock reduction is realistic at 4+ cores (same shape as the
present's measured scaling).

### 5.2 [P2] Parallel dynamic terrain recomposition

**Why:** `draw_tile`'s per-pixel blend/ICM/filter work is pure compute on
**disjoint** destination buffers (`tile->TileShape`), reading only base shapes
and neighbour *metadata* (terrain types, not their caches). It is the
second-largest cost while scrolling or with animated terrain, and ~0 on a static
camera — a nice complement to P1 (which pays off when many units move).

**Design:** producer/consumer split of the walk.

```
pre-pass (MT): collect visible, cache-missing/dirty tiles (the same
  last_drawn_as / cache checks the walk performs), then workers compose
  tile pixels into per-worker scratch TShapes (TempBlendShape clone),
  publishing into tile->TileShape under a small lock that also guards
  GetCachedDynamicTile's allocation/eviction.
walk (ST): unchanged, but draw_tile finds its cache warm and only blits.
```

* keep `GetCachedDynamicTile` allocation/eviction inside the lock; composition
  (the expensive part) runs outside it on disjoint buffers.
* `DisableTileCaching` mode (`map->DisableTileCaching`, editor) uses shared
  `ScratchTile[]` — keep that path single-threaded.
* one-frame-ahead prefetch over the same diagonal order the walk uses keeps
  LRU eviction aligned with visibility.

**Risk:** low-medium. The only shared mutation is the cache bookkeeping; the
pixel work is embarrassingly parallel. The subtle part is replicating the
dirty-check logic exactly (the walk's `last_drawn_as`/`terrain_to_draw` /
`GetPatternMasks` state) — a missed dirty tile renders stale terrain.

### 5.3 [P3] Parallel `PtrSpanCopy`

**Why:** it is a per-row span-walk memcpy (`save_area1` → `render_area`); rows
are fully disjoint; both surfaces are stable at that point. Trivially banded
with the same fork-join helper.

**Design:** split rows into bands; each band walks
`SpanListPtrs[y]` chains and copies its spans. No blitter involvement at all —
this one does not even need the ctx blitter.

**Risk:** very low. **Gain:** proportional to masked pixel area; on 1024-wide
viewports with many sprites (large mask) this is several ms ST.

### 5.4 Considered and rejected (with reasons)

| Candidate | Verdict |
|---|---|
| Parallel tile *walk* (span accumulators, OL_Draw capture) | No: `TSpan_List_Manager`, `futur_objs` pool, `Global_Draw_Flags`, `SDI_*` capture state and painter-order span construction are heavily interleaved; the payoff duplicates P1/P2. |
| Parallel `Merge_n_Align` / occlusion compare | No: sequential scans over shared mask state; small cost. |
| Frame pipelining (compose N while terrain N+1) | Deferred: needs a third surface (save_area2) and restructures the scroll float-delta rotation; worthwhile only after P1–P3. |
| Moving the mouse pick (stage [2]) to a worker on `prior_objs` | Possible later (result feeds only the mouse pointer; 1-frame latency is fine), but it re-walks tiles with the frame globals — do it after the blitter work, and gate on profiling. |
| Threading HUD/panel/UI draws | No: separate `TDrawArea`s but shared blitter state; small cost; GDI interop. |

### 5.5 Never parallelize

* `TMousePointer::Poll`, anything GDI/`DDraw` surface locks (main thread only),
* allocation/eviction inside `GetCachedDynamicTile` (serialize under a lock),
* `add_to_timing` bookkeeping (atomic counters if workers report),
* anything touching `prior_objs` occlusion marking.

## 6. Roadmap

1. **Instrument first** (cheap, no risk): QPC band timers around
   stage [4], [6], [8] and the tile walk, logged through the existing
   `ReportPresentTiming` channel; use `add_to_timing` categories 11/12 for
   cross-checks. Decide P1 vs P2 priority from data.
2. **P3** `PtrSpanCopy` bands — smallest, validates the fork-join helper and
   measurement pipeline.
3. **Ctx blitter**: implement + A/B verify (`zoom_probe`-style dumps), wire as a
   `graphics_detail`-style option, keep ASM fallback.
4. **P1** sprite replay bands on top of the ctx blitter; gate on core count
   (reuse `getAffinityCount()`, `g_presentMt` thresholds) and an on/off config.
5. **P2** terrain pre-pass with per-worker scratch shapes and the cache lock.
6. Optionally fold the zoom present and P1 into one shared pool (already the
   same primitive set) — sequence them within the frame to avoid oversubscription.

### 6.1 Instrumentation (implemented — `cheatdll/rendertiming.cpp`)

`initializeRenderTiming` (called from `setHooksCC`, after the zoom init)
installs two kinds of hooks and reports every 1000 ms of drawn frames to
`gb-render-timing.log` next to `efpatch.dll` (and `OutputDebugStringA`):

* **Entry trampolines** — prologue-replay style: the first N bytes of each
  function are copied to executable scratch (a fixed-hint low-2GB block) and
  followed by a jump back to `original+N`; the entry is patched with a jump to
  the wrapper. N per function was verified instruction-by-instruction against
  the listing, and the installer re-decodes the bytes at runtime (a small
  instruction-length decoder, so a stale length can never corrupt a hook).
  Hooked: `RGE_View::draw` / `update` / `draw_view` (split by mode) /
  `view_function_terrain` / `draw_tile` / `draw_terrain_shape` /
  `AlphaBlendTiles` / `NonAlphaBlendTiles`, `RGE_Map::OL_Draw` /
  `GetCachedDynamicTile`, `TShape::shape_draw` (split into capture/blit via
  `SDI_Capture_Info`) / `shape_mirror`, `TDrawArea::PtrSpanCopy` /
  `OverlayMemCopy`, `RGE_View::ProcessQueuedBlit` / `Update_Render_Pointers`,
  `DClipInfo_List::AddDrawNode`, `TSpan_List_Manager::AddMiniList` /
  `SubtractMiniList` / `Merge_n_Align` / `AddShape_Align`,
  `RGE_Sprite_Particle_System::draw_list`.
* **Call-site wrappers inside `view_function_terrain`** — stage boundaries
  without function borders: the stage-4 `ASMDraw_Sprite` normal/fog sites
  (0x60EB83/0x60EBDD), the stage-8 `ASMDraw_Sprite`/`ASMSpecialDraw_Sprite`/
  `Draw_GDI_Object` sites (0x60F3AF/0x60F4B3/0x60F4E7), and the in-frame pick
  calls `Pick_Tile`/`pick1`/`pick_touched_object` (0x60ECA8/0x60ED72/0x60EDC4
  — `pick1` has 35 call sites, so only the in-frame one is attributed).
* **Second round (residual attribution)**: `RGE_Base_Game::add_to_timing`
  (0x004257A0) reported per engine category (11 = lazy shape load — the prime
  hitch suspect, 17 = pick), `pick_best_target` (0x005FD030 — the unhooked
  indirect vfptr pick), `update_display_selected_objects` (0x0060A900),
  `get_tile_mask_num` (0x0060FCC0 — ~2 calls per tile; its QPC overhead is a
  visible fraction of the ~100 ns function, read the avg accordingly).

Each report line carries the stage's gross ms, % of frame, call count, average
and max per call; derived residual lines attribute the leftovers (frame
residual ≈ zoom present + setup/finish, lock residual, walk residual,
tile-recomposition residual, non-terrain shape blits). Reading guide: if
**stage8 spr** dominates → P1 first; if **tiles** (blend/cache rows) dominate →
P2 first; **compose** is P3. The same report doubles as the before/after
harness for each parallelization step.

### 6.2 Measured priorities (three instrumented sessions, 1x and 0.5x)

Three runs (unzoomed, zoomed-out to 0.5x, and a repeat with the full hook set)
settled the attribution. Dead ends, each killed by data:

* **Lazy shape loads** — engine category 11 (add_to_timing around the TShape
  ctor) shows 0-4 ms *per window*: innocent.
* **Stage-5 occlusion compares** — the Merge_n_Align → PtrSpanCopy bracket
  measures 48 µs/frame at 1x, 0.4-1.3 ms/frame at 0.5x: real but modest.
* **draw_object_outline** — registered 0.00 ms in every window (the game_mode
  gate did not fire); its pick walk is 8-20 µs/frame. Hypothesis dead.
* **Tile cache churn** — `TShape::TShape2` (exclusive to the dynamic tile
  cache) counts creations: 0.0/frame at steady state in both zoom regimes;
  the only spike (127/frame) is switching to an entirely new area — a
  transient the cache-enlargement patch already covers. The
  `tile cache: X creates/frame, Y recompositions/frame` line shows warm cache
  against a small recomposition rate in all common paths.

What remains of the walk residual (0.15-0.45 ms/frame at 1x, 1.4-4.2 ms/frame
at 0.5x) has no single culprit left — it is the diagonal walk's own per-tile
interpreter cost (~0.3-0.5 µs × walked tiles: ~2.4k tiles at 1x, ~8k at 0.5x)
plus inline YLine bucketing. Distributed and serial; park it.

**Common-path budget and the plan:**

| Stage | 1x steady | 0.5x steady | Verdict |
|---|---|---|---|
| stage8 sprite replay | 40-55% combined (1.0-1.7 ms) | 23% (5.0 ms) + spec 24% (5.3 ms, 30k-106k clip-out calls/frame) | **P1 — band-parallel replay of BOTH passes**; the only large common-path win |
| walk interpreter residual | 8-15% | 10-30% | parked — distributed serial cost, no single function |
| present (zoom, already MT) | — | 6-8% | done |
| stage5 region | 1.7% | 3-8% | parked with the walk |
| compose (PtrSpanCopy) | 2-4% | 3-6% | trivial add-on to the P1 fork-join helper |
| tiles (blend) | 0-19% (scroll only) | 0-28% (scroll only) | P2 — second tier, scroll/transition paths |
| picks, outlines, poll, gdi, particles | <2% | <2% | never parallelize |

P1 expected effect on this machine: the two replay passes drop from ~1-1.7 ms
(1x) and ~10 ms (0.5x) to roughly a 4-6× reduction with 6-8 compute threads.
GDI nodes and the `Draw_GDI_Object` path stay main-thread; the occluded-unit
spec pass is band-split exactly like the sprite pass (each band re-walks the
level chain in painter order with its own `Min_Line`/`Max_Line` — rows are
disjoint, so overlap correctness holds by construction).

## 7. Next step: P1 — the context-based SLP blitter (implementation plan)

The prerequisite for band-parallel sprite replay is a re-entrant blitter. The
original is the "This is Cool" ASM module (`THIS_COD`, 0x00648000-0x00652xxx):
an SLP command interpreter whose entire working set lives in ~17 module
globals (~1.9k `ds:` references — see §4.1). Binary-patching those to
per-thread storage is impractical (5-byte access forms, no caves); the viable
route is a **C++ reimplementation taking a `BlitContext&`**, verified A/B
against the ASM original, then used by the band replay. The ASM stays as a
config-gated fallback.

### 7.1 Dispatch map (extracted from the listing — the rewrite is smaller than it looks)

`slp_draw_commands[16]` at `0x00650400` collapses the 16 command values onto
**8 distinct handlers** + an extended dispatcher + a terminator:

| Cmd | Handler | Address |
|---|---|---|
| 0x00, 0x04, 0x08, 0x0C | `slp_command_0x00` | 0x00651EA0 |
| 0x01, 0x05, 0x09, 0x0D | `slp_command_0x01` | 0x00651F40 |
| 0x02 | `slp_command_0x02` | 0x00651EA5 |
| 0x03 | `slp_command_0x03` | 0x00651F51 |
| 0x06 | `slp_command_0x06` | 0x00651F80 |
| 0x07 | `slp_command_0x07` | 0x00652020 |
| 0x0A | `slp_command_0x0A` | 0x006520C0 |
| 0x0B | `slp_command_0x0B` | 0x00652160 |
| 0x0E | extended dispatcher `slp_command_0x0E_ext` → `slp_draw_extended_commands[8]` at 0x00650480 | 0x00651E80 |
| 0x0F | terminator (end of row) | 0x006526C0 |

`slp_draw_extended_commands[8]`: 0x0E → shared loop 0x00651E40, 0x1E →
0x00652300, 0x2E → 0x00652320, 0x3E → 0x00652360, 0x4E → 0x00652256,
0x5E → 0x00652240, 0x6E → 0x00652216, 0x7E → 0x00652200 (each tiny —
variant setup that jumps into shared draw code).

The bulk pixel loops live in the three function chunks of ASMDraw_Sprite:
0x00648000 (0x3732 bytes), 0x0064B786 (0x144A), 0x0064CBEF (0x26B8).
Transcribe handler semantics from the listing — do not trust external SLP
docs; the asm *is* the spec.

### 7.2 The per-pixel operation is three masks

Every handler ends in the same pixel op against the destination:
`dst = (dst & color_and) | color_or`, with player-colour pixels first mapped
through `Xlate_Table` and combined via `color_xform_and`. Those four globals
(`color_and` 534 refs, `color_or` 359, `color_xform_and` 186, `Xlate_Table` 6)
*are* the operation; `ASMSet_Shadowing` / the fog bit (`Draw_Flag & 1` →
`color_and/or` reset per row: see prologue 0x00651C75) and the HUD colour ops
only *compute* the masks. A faithful rewrite reduces to: (1) the span walk,
(2) the command decoding, (3) the xlate + 3-mask pixel op — everything else
feeds the masks.

### 7.3 BlitContext

```c
struct BlitContext {
    // destination surface + clip (from ASMSet_Surface_Info)
    std::uint8_t** Buffer_Line_Ptrs;      // dest row-pointer table
    VSpan_Node**   Span_Head;             // per-row clip span chains
    VSpan_Node**   Span_Tail;
    int Min_Line, Max_Line, Min_Span_Px, Max_Span_Px;
    // state (from ASMSet_Color_Xform / ASMSet_Xlate_Table)
    std::uint32_t Xlate_Table;            // pointer to 256-byte table
    std::uint32_t color_xform, primary_xform, alternate_xform;
    // shadow/HUD ops (from ASMSet_Shadowing, 4+4 dwords)
    std::uint32_t shadow_and[4], shadow_or[4];
    // occluder replay (from ASMSet/Enable_Special_Colors + ASMSetStaticClipMask)
    std::uint32_t special1, special2; int special_enabled;
    TShape_Clip_Mask* static_clip; int static_x, static_y;
    // interpreter scratch (replaces dword_7A400C..7A4054 + off_7A4044)
    const std::uint8_t* data; const std::uint8_t* outline;
    std::uint8_t* dst; const VSpan_Node* span; int y_count, x_start, x_end;
    std::uint32_t color_and, color_or, color_xform_and;
};
```

One per thread; the main thread's ctx mirrors the vanilla globals so unhooked
callers keep identical behaviour. `VSpan_Node` = `{Next@0, ?@4, Left@8,
Right@0Ch}` (walk semantics transcribed from 0x00651D79-0x00651D92). The row
header decode (0x00651D22-0x00651D74): `word = data[row*4]`; bit 15 = skip
row; low 15 bits = pixel-run start offset; the following word is the run's
x-origin; `outline_offset` drives the outline/HUD row pairs.

### 7.4 Integration and verification

* Redirect in this order: `TShape::shape_draw`/`shape_mirror` (0x005430C0 /
  0x00543270 — all terrain + UI blits), the stage-4/stage-8 call sites already
  instrumented (0x0060EB83 / 0x0060EBDD / 0x0060F3AF), `ASMSpecialDraw_Sprite`
  (0x006531E0). All are `setHook`-able points we already own; the ctx values
  they set per call (xform, surface info, shadowing) move into the ctx.
* Config flag chooses ASM vs ctx per call; a zoom_probe-style frame dump
  (render the same frame both ways, diff the viewport) is the acceptance
  harness — pixel-identical or near-identical (document any intentional
  divergence, e.g. none expected).
* Known pitfalls for the next session: 32-bit MSVC, cdecl call-site wrappers
  for the ASM sites; check `rendertiming.cpp`'s decoder before reusing its
  prologue lengths; efpatch's own `core.cpp` pre-hooks some targets (scan the
  project for `setHook` collisions first — `pick_best_target` lesson); the
  spec pass needs `ASMSetStaticClipMask` state in the ctx too.

### 7.5 After the blitter is trusted

1. Band fork-join for the stage-8 sprite pass (levels 6-40) and the spec pass:
   B bands = workers + 1, each band re-walks the frozen level chains in
   painter order with `ctx.Min_Line/Max_Line` = band rows; rows disjoint ⇒
   painter correctness by construction. Main thread keeps GDI nodes.
2. Same helper for `PtrSpanCopy` bands (row-disjoint memcpy).
3. Keep the zoom present sharing the pool; sequence within the frame.
4. Gate everything on core count (`getAffinityCount()`) and a config switch;
   the rendertiming harness is the before/after measurement.

## Appendix — key addresses

| Symbol | Address |
|---|---|
| `RGE_Main_View::draw` → `RGE_View::draw` callsite (zoom hook) | 0x00618DF5 |
| `RGE_View::draw` / `RGE_View::update` | 0x0060B590 / 0x0060BCC0 |
| `RGE_View::CreateBlitQueue` / `ProcessQueuedBlit` | 0x0060B360 / 0x0060B4B0 |
| `RGE_View::draw_view` | 0x0060BF40 |
| `RGE_View::view_function_terrain` | 0x0060DBE0 |
| `RGE_View::draw_tile` / `draw_terrain_shape` | 0x0060FE60 / 0x00610BB0 |
| `RGE_View::AlphaBlendTiles` / `NonAlphaBlendTiles` | 0x0060A4D0 |
| `RGE_View::Update_Render_Pointers` | 0x0060F550 |
| `RGE_View::get_tile_mask_num` | 0x0060FCC0 |
| `TDrawArea::PtrSpanCopy` / `OverlayMemCopy` | 0x004738F0 / 0x00473A40 |
| `TShape::shape_draw` / `shape_mirror` | 0x005430C0 / 0x00543270 |
| `RGE_Sprite::do_draw` / `draw` | 0x0054A3A0 / 0x0054A5C0 |
| `RGE_Map::OL_Draw` / `GetCachedDynamicTile` / `Init_Dynamic_Tile_Cache` | 0x00496E80 / 0x004973E0 / 0x004970F0 |
| `DClipInfo_List::AddDrawNode` | 0x00614000 |
| `ASMDraw_Sprite` / `ASMDraw_HLine` | 0x00651BC0 / 0x00651A00 |
| `ASMSet_Shadowing` / `ASMSet_Surface_Info` / `ASMSet_Color_Xform` / `ASMSet_Special_Colors` / `ASMEnable_Special_Colors` / `ASMSet_Xlate_Table` | 0x00651780 / 0x00651820 / 0x00651860 / 0x00651940 / 0x00651980 / 0x006519C0 |
| `TDrawSystem::Paint` | 0x00471CB0 |
