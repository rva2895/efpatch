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
* **DESIGN CORRECTION (P1-VERIFY, 2026-12-13 — see §7.6.1): the
  `Min_Line/Max_Line` band clip in the sketch above is DEAD** — the blitter's
  `y := 0` top-clamp quirk repositions every draw starting above the band to
  row 0. The implemented mechanism is node-level skipping against the
  draw's PlanRows span, with **caller-side pre-clipping** of straddling
  draws (start row + reduced height + header-table offsets advanced by the
  dropped rows × 4 — the interpreter's own y<0 adjustment, applied by the
  caller so the blitter call always starts inside the band and the quirk
  cannot fire). Every pixel row keeps exactly one writer; concurrent
  duplicate paints of straddling draws (the earlier "both adjacent bands
  redraw with untouched bounds" idea) are NOT safe — dst-reading XLATE runs
  double-translate nondeterministically.
* **SECOND CORRECTION (live sessions, 2026-12-13): the selection rings are
  NEITHER the spec sub-pass NOR sprite draws — they are GDI NODES.** The
  capture walk (RGE_Map::OL_Draw → RGE_Static_Object::draw →
  capture_frame_3d_square and friends) adds the selected object's
  footprint/ring as GDI nodes (quads, octagons, point lists), and stage 8
  renders them via RGE_View::Draw_GDI_Object → TDrawArea::DrawLine →
  ASMDraw_HLine — software line primitives, in-chain at their draw level.
  Deferring them to main-after-join drew every ring on top of the world.
  The fix runs them IN-CHAIN inside the band walk through a transcription of
  DrawLine + ASMDraw_HLine (row-clipped; the HLine fill is a flat colour —
  no masks, no dst-reading — so the span-intersected memset is byte-exact).
  With a typical multi-selection, GDI entries are present in essentially
  EVERY gameplay frame, so they band-parallelize like any other entry.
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

**RETRY DESIGN (2026-12-14, post-P1 session record — the recommended next
implementation):** the P3 rejection was about calling the ORIGINAL
PtrSpanCopy concurrently (its internal `TDrawArea::Lock` never releases +
shared `Bits/Pitch/SetAccessOffsets` rebasing mid-frame) — not about the
concept. The retry never calls the original per band:
1. On main, inside the already-held render lock (draw_view mode 0xA holds
   it across vft): capture the geometry ONCE — `render_area->Bits`,
   `Pitch`, `DisplayOffsets` row table, `save_area1->CurDisplayOffsets`,
   and the mask (`Master_Clip_Mask->Line_Head_Ptrs` chains, [StartPx,EndPx]
   VSpan nodes — the same chains stage-8 clips against).
2. Transcribe the span walk from the listing (PtrSpanCopy 0x004738F0,
   decompile .c:136804): per row, walk the row's VSpan chain and memcpy
   each [StartPx..EndPx] range from the save_area1 row to the render_area
   row. KNOWN GOTCHA (from the P3 post-mortem): the function treats
   `bottom` as INCLUSIVE (v12 = bottom − top + 1).
3. bandpool bands over row ranges (disjoint rows — the same contract as
   the stage-8 bands); each band memcpys its rows' masked ranges.
4. Hook: the existing `RT_PtrSpanCopy` wrapper routes to the own
   implementation in MT mode; the vanilla path stays for MT-off.
5. Validation gates, in order: (a) [COMPOSE-VERIFY] — GDIV pattern:
   snapshot render_area rows, run the VANILLA PtrSpanCopy, unwind, run
   the own span-walk copy, diff (catches transcription errors — this is
   the only gate that compares against the engine); (b) frame A/B on
   (covers band math on top); (c) visual + perf at 1x and 0.5x.
Measured prize: compose = 0.19–0.28 ms/frame at 1x, **1.45 ms in 0.5x MT
windows** (4x supersampled area) — the largest single addressable item at
high zoom. Parallel gain at ~5 workers: compose → ~0.3–0.5 ms.

**Risk:** very low. **Gain:** proportional to masked pixel area; on 1024-wide
viewports with many sprites (large mask) this is several ms ST.

**IMPLEMENTED (2026-12-14) - `cheatdll/compose.cpp` + `compose.h`.** What
landed, plus the two transcription facts the listing added to the design:

* The engine call site (0x0060F22D..0x0060F24D) passes `src_rect =
  &save_area1->ClipRect` (embedded in the source area at +0x28),
  `SpanListPtrs = Master_Clip_Mask->Line_Head_Ptrs` (mask +0x3C), dest_x /
  dest_y from the vft scroll-shifted frame fields ([ebp+90h]/[ebp+94h],
  shifted by the float-scroll delta around the call), `this` = save_area1
  ([ebp+344h]), dest = render_area ([ebp+20h]). The wrapper sees all of it
  in its arguments - no view-field reads needed.
* The compose uses the two areas' **CurDisplayOffsets** row tables
  (+0xC0), NOT Bits/Pitch; the span chain is indexed by the SOURCE row and
  both rows advance in lockstep. Copy length per span = EndPx - StartPx + 1
  (inclusive end, `inc ecx`); rows = bottom - top + 1 (inclusive bottom),
  pre-clipped to dest->Height - dest_y.
* The vanilla `TDrawArea::Lock(dest)` guard (only when
  DrawSystem->DrawType == 2) is skipped: draw_view mode 0xA locks
  render_area across view_function_terrain (0x0060C001..0x0060C054,
  verified), the copy reads neither Bits nor Pitch, and a nested Lock is a
  no-op (Bits already set) - skipping it is behavior-equal AND removes the
  per-band engine-call hazard for good.
* Routing: RT_PtrSpanCopy calls `compose::run` (capture on the render
  thread, bandpool bands over disjoint row ranges, B = workers + 1, tiny
  rects single-band) while `spritereplay::mt_ready()` is true (P1 MT
  active, [P1-AUTO]-phase aware); the vanilla trampoline stays for MT-off
  frames. Kill switch `EFPATCH_COMPOSE_MT=0` / chat `/compose off` (the
  old P3 env semantics - opt-in - are retired with the P3 code).
* [COMPOSE-VERIFY] gate in place (GDIV pattern, `compose::verify_begin` /
  `verify_end` around the vanilla call in RT_PtrSpanCopy): snapshot the
  touched render_area rows -> run the VANILLA compose -> save result ->
  unwind -> run the OWN banded copy (the production path, so band math is
  validated in the same gate) -> full-row diff (catches transcription
  errors, band-math errors, and unmasked overwrites). Arms via
  `EFPATCH_COMPOSE_VERIFY=1` or chat `/compose verify` (120 composes per
  arm), logs to gb-compose.log. Validation order: (a) COMPOSE-VERIFY at
  1x and 0.5x; (b) the regular frame A/B on top; (c) visual + perf at
  1x and 0.5x.
* Expected: compose 1.45 → ~0.3-0.5 ms at 0.5x with ~5 workers; 1x win
  smaller (~0.1-0.15 ms).

**MEASURED (2026-12-14, [COMPOSE-AUTO] A/B sessions - compose gate flipping
on/off every N windows with P1 MT fixed, `p1_phase_report.ps1 -Group
compose -Stage compose`):**
* **1x** (two short sessions + one 19-min long session): compose row
  0.075/0.084/0.093 ms (own, banded) vs 0.175/0.187/0.214 ms (vanilla) =
  **-0.10..-0.12 ms/frame, 2.2-2.3x**, reproduced across all three.
  Frame-avg deltas at 1x are noise-dominated BY DESIGN: the frame loop
  carries non-render work per frame (measured: draw ~2.4, view `update`
  ~0, present ~0.1; total period ~7.2 ms = ~139 fps in the light scene,
  ~9.8 ms = ~102 fps in the heavy one), so a 0.10-0.12 ms saving is
  ~1.2-1.4% of the period - under scene-variance noise. Present cap
  removal (fps ~103 -> ~140 light-scene) is bounded by total per-frame
  work, not the draw.
* **1x long-session confirmation** (1126 windows / 114.7K frames, ~19 min,
  [COMPOSE-AUTO] 112 switches): compose row population 0.093 vs 0.214 ms
  (-0.121, 2.3x); **paired switch estimator** (every gate flip is a
  scene-continuous sample): compose/frame net **-0.133 +/- 0.004 ms**
  (switch sd only ~0.05 - the row is nearly deterministic), frame-avg net
  **-0.084 +/- 0.072 ms** - direction right but at 1x the drawn-frame A/B
  is fundamentally underpowered (per-switch scene sd ~0.7-0.8 ms vs a
  0.12 ms effect; rendering is not the only per-frame work). fps +0.7
  (+0.7%, expected ~+1.2%). Zero clamps / crashes / incidents across the
  run - production stability evidence. The analyzer reports the paired
  net +/- SE directly (`p1_phase_report.ps1 -Group compose|p1`).
* **0.5x** (184 windows / 8.8K frames): compose row **1.037 -> 0.341 ms
  (3.0x)**; frame draw **-0.79 ms** (tracks the compose delta as predicted
  - the 0.5x frame is above the refresh budget, so the saving converts 1:1
  to drawn-frame time); frame avg -1.01 ms; fps +3%. Paired group switches
  agree (mean OFF->ON -1.51 / ON->OFF +1.09). P1 stage8 rows identical
  across groups (spec ~3.5 ms at ~71K draws/frame + band replay ~2.3 ms) -
  the A/B is compose-only. Compose drops out of the top 0.5x items; the
  remaining big blocks are the stage8 spec journal and stage5's mask build.
* **§5.6 split CONFIRMED at 0.5x (instrumented counters):** stage5 reg
  1.58-1.61 ms/frame = s5 maskadd 1.11-1.24 (the six build call sites,
  ~2K calls/frame) + compare ~0.37-0.47 - **build dominates ~3:1**, same
  shape as the earlier session's estimate (2.49 vs ~0.8, heavier scene).
  Parallelizing the compares would capture <=0.5 ms; the mask BUILD is the
  real target (row-disjoint chains + shared node-pool allocation).
* **GATE (b) PASSED (2026-12-14, `/p1 ab1` session):** frame A/B with the
  compose MT in the loop feeding the stage-8 base state - 474 windows /
  **15,162 frames, 0 diff frames, 0 diff px, 0 race frames** (gb-p1replay.log,
  same-impl band math, per-window checksums). Gate (a) COMPOSE-VERIFY was
  clean earlier (capped arm); gate (c) visual + perf at 1x/0.5x done
  (sessions above). **All compose validation gates green - the campaign
  is closed.**
* **WORKER-COUNT SWEEP MEASURED (2026-12-14, [POOL-AUTO] 1x, 1571 windows /
~178K frames, 225 windows per count, bandpool active gate actually
applied - first sweep run had the gate never assigned, fixed same day):**
active workers 2..8 with everything else fixed (P1 MT on):
  stage8 MT ms/frame: w2 0.908, w3 0.776, w4 0.663, w5 0.602, w6 0.628,
  w7 0.544, w8 0.496 - scales to the top rung, no plateau at 1x
  (-45% w2->w8).
  compose ms/frame: 0.091 -> 0.076, flattens at ~w4-w5 (1x volume too
  small to feed more workers; 0.5x volume is ~10x).
  fps: 109.4 / 113.3 / 113.9 / 115.5 / 109.6 / 114.5 / 115.8.
  The w6 dip observed here did NOT repeat under the randomized sweep
  (see below) - it was aliasing, closed.
**WORKER-COUNT SWEEP MEASURED AT 0.5x + CAP 12 (2026-12-14, 1873 windows
/ ~66K frames, RANDOM next-count order on 16 logical processors):**
  stage8 MT ms/frame: w2 4.510, w3 3.118, w4 3.229, w5 3.840, w6 2.538,
  w7 2.673, w8 2.326, w9 2.645, **w10 1.909**, w11 2.163, w12 2.332.
  compose ms/frame: w10 0.286 best (w2 0.406). frame avg: w10 16.329
  best (w2 22.394). fps: w10 36.2 / w6 36.3 best (w5 28.3 worst).
  **w10 leads every robust estimator at 0.5x; the knee is ~= logical
  processors - 6. w12 oversubscribes (worse than w10/w11 everywhere); w6
  is normal under randomized order -> the first sweep's w6 dip was
  aliasing, closed.** Variance caveat: population MEANS are
  noise-dominated at 0.5x (scene composition swings per-window costs
  2-4x the between-count differences; window frame avgs spread 0.5-38).
  **Bootstrap SEs (1500 resamples) - stage8 us/call median +- SE,
  per count:** w2 5343+-634, w3 3857+-239, w4 4225+-406, w5 4450+-166,
  w6 3214+-434, w7 3706+-260, w8 3006+-86, w9 3438+-208, w10
  2499+-170, w11 2668+-211, w12 2897+-140; frame medians agree (w10
  16.52+-0.92 best, w12 19.36+-0.64). **Pairwise significance (z =
  diff/sqrt(SE1^2+SE2^2)):** SIGNIFICANT - w2 vs w8 z=3.65, w2 vs w6
  z=2.77, w5 vs w10 z=8.20, w8 vs w10 z=2.66; NOT significant - w10 vs
  w11 (z=-0.62), w11 vs w12 (z=-0.90), w10 vs w12 (z=-1.80), w6 vs w10
  (z=1.53). So: w2 and w5 are significantly worse than the optimum; the
  optimum plateau is w6-w12 (all within each other's error bars, w10
  numerically best); **the shipped default of 10 sits on the plateau**,
  and the earlier w6-dip suspicion is closed for good (both sweeps fail
  to show a significant w6 deficit). Statistical confidence for the fine
  ranking within the plateau needs a stationary-scene protocol (pause at
  a battle, toggle /pool N manually, ~30 windows per count - scene
  variance ~0).
  **Shipped default gate set to 10** (kPresentMaxWorkers 11 -> 10;
  bandpool cap stays 12 for sweeps). 1x sweep had w11 marginally best
  (within scene noise - the 1x band share is ~0.4-1.0 ms); 0.5x is the
  fps-critical case and w10 leads it on every metric.
* **PARTICLES PROFILE + CANDIDATE (2026-12-14, deferred - surfaced by the
  long 1x session, previously hidden by an analyzer gap):** the
  `particles` row (RGE_Sprite_Particle_System::draw_list, 0x00549090) was
  invisible in every stage readout because the analyzer required a stage
  row in EVERY window before reporting it (fixed: intermittent rows now
  report with coverage - particles present in 1113/1126 windows). Measured
  (long 1x session): mean **0.08 ms/frame**, but battle windows spike to
  **55 ms/window = 14% of window time** (~0.5-0.9 ms/frame at 13-14K
  calls, ~4 us/call, single-call spikes to 166 us - lazy sprite loads,
  cf. engine category 11). At 0.5x the blit share scales with the
  supersampled area (unmeasured - no 0.5x battle session yet).
  Path: ONE call site in the tile walk (vft 0x0060E5C6), INSIDE the
  per-tile sequence - draw_tile terrain (0x0060E4E2) -> OL_Draw capture
  (0x0060E56F) -> draw_list (per-tile particle bucket) -> next tile
  (diagonal walk, inc map_col/map_row). Per particle (linked list,
  [esi+3Ch]): visibility checks, frame selection, `ASMSet_Color_Xform
  (0x10)`, `SDI_Draw_Line`, then `RGE_Sprite__draw`.
  **Layering is walk-coupled - the naive deferred replay is WRONG:**
  vanilla layering includes (1) stage-4 levels-0-5 sprite passes (normal
  0x0060EB83 / fog 0x0060EBDD) drawing AFTER the particles and BEFORE
  stage 8; (2) the compose terrain refresh erasing walk-drawn particle
  pixels inside mask spans; (3) later-walked tiles' draw_tile overwriting
  particle pixels extending into them (particles anchor at ground and
  extend up into earlier-walked tiles, which mostly masks this, but it is
  a real vanilla behavior). A "replay at the head of stage-8" journal
  (the obvious P1-style sketch) would break all three. The only
  vanilla-consistent deferred position is post-walk / pre-stage-4 with
  the later-tile-clipping divergence accepted (bounded: downward particle
  extents; needs a visual gate), or the particles stay in-walk. Deferred
  pending a battle-heavy 0.5x measurement that justifies the complexity
  (the stage8 spec journal and the stage5 mask build are bigger).

**ZOOM CRASH - DIAGNOSED AND FIXED (2026-12-14, live findings, two
iterations):** the first live run crashed at the span walk when zooming -
`n` was unaligned garbage, i.e. `heads[row]` was not a node pointer.
**Root cause (the vanilla `Lock(dest)` is NOT optional):** vanilla guards
the walk with `TDrawArea::Lock(dest_area)` when the source's DrawSystem
runs DrawType 2 (0x0047397C..0x004739A1). At 1x that is a no-op
(draw_view mode 0xA holds the render_area lock, Bits already set), which
made it look skippable. At zoom the dest is the ALT surface, and
`TDrawArea::Unlock` clears Bits after every present (0x00472B47:
`mov [esi+8], 0`) - the alt sits UNLOCKED during the render frame, so
vanilla's Lock performs the real DDraw lock and, when the surface moved
since the last lock (Bits != LastBits, 0x00472B00), `SetAccessOffsets`
REBUILDS CurDisplayOffsets. The first retry skipped the lock ("no engine
calls"): the bands copied through the stale row table of a
re-created/moved surface, writes landed on freed heap and smashed the
mask node pool - chain nodes read back as "valid pointer, garbage
contents". Fix: the lock runs ONCE on the main thread inside capture
(before the tables are read and the fork); a failed lock refuses the MT
path (caller runs vanilla), exactly vanilla's early-out; no per-band
engine calls (the P3 hazard was concurrent per-band locks).
**Region bound (hardening, second finding):** heads[row] is only
engine-maintained inside the mask's active region - `AddSpan`
(0x00547880) refuses lines outside `[Min_Line(0x60) .. Max_Line(0x64)]`,
`SetSpanRegions` (0x00547770) clamps that region into `[0, Num_Lines)`,
and `ResetAll` (0x005477E0) zeroes Num_Lines entries every frame. The
vanilla compose bounds rows by the source ClipRect only, which always
held in the vanilla game; the zoom mod's relocated extents can hand the
compose rows beyond the mask array (heads there = undefined memory,
vanilla's other latent UB, masked by the same Lock early-out). The walk
window is now intersected with `[Min_Line..Max_Line]` - the manager is
stashed from `RT_MergeAlign` (its `this` IS view+0x194; the only
Merge_n_Align call site) - skipping rows outside the region is
byte-identical to vanilla (NULL chains, nothing copied; the clamp can
never drop a live chain). Refusals fall back to vanilla; region clamps
are counted + logged (`[COMPOSE] region clamp: ...`, gb-compose.log,
first 12). The observed crash produced NO clamp lines - consistent with
the Lock diagnosis (bounds were fine, tables were stale).
**idb_types.h verification (retraction):** an earlier note here claimed
`TSpan_List_Manager`'s layout was wrong (Line_Head_Ptrs at +0x20). That
came from a truncated grep: TSpan_Node_List is a 15-field zone allocator
(0x3C bytes - Zone_Ptrs, Zone_Size_Ptrs, Used_Zones, Max_Zones,
Free_Head, Free_Pool_Zone, Free_Pool_Index, Total_Blocks, Free_Blocks,
Default_Grow_Size, Element_Size, Alloc_Count, Dealloc_Count,
NewZone_Count, Reset_Count), so idb's Line_Head_Ptrs IS at +0x3C and the
whole struct verifies field-by-field against the listing: AddSpan's
heads/tails/LeftMost/RightMost/Span_Count row arrays at
+3C/+40/+44/+48/+4C; SetSpanRegions clamping Min/Max into
[0,Num_Lines)=[0,+50h) and [0,Num_Pixels)=[0,+54h) then storing
Min_Span_Px/Max_Span_Px/Min_Line/Max_Line at
+58/+5C/+60/+64; ResetAll bumping Reset_Count (+38h) and zeroing
Num_Lines entries; the ctor's Element_Size (+28h) = 0x10 = the 16-byte
VSpan_Node. idb_types.h is CORRECT for this struct - compose.cpp now
uses the typed fields (Line_Head_Ptrs/Num_Lines/Min_Line/Max_Line,
VSpan_Node) directly.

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

### 5.6 [P4] stage5 region — occlusion compares + master-mask building (analysis, deferred)

**What the region is.** The bracket between `Merge_n_Align`'s return
(vft 0x0060EFF3) and the compose prep (~0x0060F1C7), measured as `stage5
reg`. It implements the renderer's frame-coherence optimization: a sprite
whose captured node is UNCHANGED since the previous frame (same 33-word
Shape_Info prefix — `repe cmpsw` over [node+0Ch], i.e. same shape instance
at the same screen position) keeps its old pixels on `render_area`; every
new/moved node has its silhouette ADDED to the master mask so the compose
copies terrain underneath (erasing stale content). Per y-line, two loops:

1. futur side: for each captured node with Draw_Level ≥ 6, scan the prior
   y-line chain for a match → on match mark the prior node
   `Node_Type = -1` (byte write, offset 0x2C); on no match →
   `AddShape_Align` / `Add_GDI_Clip_Mask` into the master mask;
2. prior side: for each prior node still unmarked, scan the futur chain →
   match means "still present, nothing to do"; no match → mask add.

**Measured cost.** `stage5 reg` ≈ 0.5 ms/frame lifetime (74.8 s over the
demo; 0.645 ms/frame in SEQ demo windows, 0.375 in MT windows) — the #2
vft item after the stage-8 group. The measured `span shape` row
(AddShape_Align, ~520 calls/frame) sits INSIDE the region, so the compare
loops alone are roughly stage5 − span_shape ≈ 0.42 ms (SEQ windows) /
~0.15 ms (MT windows). **The MT-window split matters**: in MT frames the
region is already much cheaper than in SEQ frames — the leading
hypothesis is duplicate-game-tick rendering (at ~103 fps over a slower
tick stream, consecutive frames capture identical state, every futur node
matches its prior immediately, and the compare loops degenerate toward
O(F+P)); an alternative explanation is plain scene variance between the
alternating windows. The split is uninstrumented today — the compare
loops are inline vft code with no call-site hooks, so ANY stage5 work
(compare instrumentation included) requires a **mid-function detour**:
patch the instruction after the Merge_n_Align call (0x0060EFF3) with a
jump to a reimplementation stub and jump back to the compose prep
(0x0060F1C7). The region is single-entry/single-exit and reloads all
state from the vft frame ([ebp+...]) — the stub must preserve ebp (the
vft frame pointer, read by the continuation) which the compiled ABI
guarantees. This would be the project's first flow-redirect patch
(existing hooks are call-site redirects and prologue trampolines) — the
main entry barrier.

**Parallelization design (if pursued).** The per-y-line units are
disjoint: each y-line's futur/prior chains are exclusive to it, and the
match marks (byte writes to `prior->Node_Type`) touch only nodes of the
same y-line. The shared mutation is the master-mask building
(AddShape_Align/AddSpan) — sprite footprints span MANY mask rows, so
concurrent adds race on shared row span-chains; span unions are
order-independent as sets but the manager is not thread-safe. Design:
one parallel pass over y-line bands performing both compare loops and
deferring mask-add items to per-y-line work lists, followed by a serial
pass applying them in y-line order (union = order-independent). Expected
gain: only the compare share parallelizes — ~0.15 ms (MT frames) to
~0.42 ms (SEQ frames) at ~5 workers → **realistic MT-frame saving
~0.1 ms, up to ~0.25 ms in heavy scenes**; the serial mask build (~0.2
ms) stays. Prerequisites: the mid-function detour (new patch shape,
needs instruction-exact listing verification of 0x0060EFF3–0x0060F1C7
register liveness), a serial-reimplementation first iteration as the
validation gate (visual + A/B + a mask-state sanity check), and split
counters (compare vs build) inside the stub to confirm the duplicate-
tick hypothesis.

**Verdict (2026-12-13): DEFER.** In MT frames the parallelizable share
is only ~0.15 ms - the detour risk outweighs the gain for now.
Re-evaluate if (a) live heavy-scene play shows `stage5 reg` growing well
past 1 ms (the compares scale with node count; demos under-represent
late-game node churn), or (b) the present-cap limitation is lifted,
making draw-time reductions convert to fps directly. Until then the
region stays vanilla; this section is the recorded design.

**SPLIT COUNTERS INSTRUMENTED (2026-12-14, no detour needed):** the
"ANY stage5 work requires a mid-function detour" premise was too strong
for MEASUREMENT - the mask-add share has six ordinary call sites inside
the bracket, all retargetable with the existing setHookCall shape
(AddSpan rect fills 0x0060F030/0x0060F079, AddShape_Align
0x0060F108/0x0060F1A7, Add_GDI_Clip_Mask 0x0060F11F/0x0060F1B8).
rendertiming now wraps all six into `B_Stage5MaskAdd` (AddShape_Align
routed through its trampoline so B_AddShapeAlign never double-counts)
and the report derives **s5 compare = stage5 reg - s5 maskadd** per
window - the compare-vs-build split the duplicate-tick hypothesis needs,
readable per phase in the [P1-AUTO] analyzer. The 0.5x estimate above
(compare ~0.8 / mask-add ~2.5 ms, derived from the span-shape row alone)
gets its exact counterpart once a 0.5x session runs with the new build.
The flow-redirect detour stays a prerequisite ONLY for the actual
parallelization (compare instrumentation no longer needs it).

**IMPLEMENTED (2026-12-14, `cheatdll/clipmask.cpp/.h` — the project's first
flow-redirect detour):** both halves of the region now parallelize, not
just the compares — the split counters inverted the §5.6 premise (build
~3:1 over compares), and AddShape_Align's real parallel unit turned out to
be its per-ROW body (a row-clamped AddSpan per outline row), not the
y-line. What shipped:

* **Detour.** 5-byte E9 at 0x0060EFF3 (Merge_n_Align's return) → an own
  naked thunk; it calls the region implementation and jumps to the compose
  prep (0x0060F1EF). Register contract at the patch point: eax/ecx/edx
  dead (just after a call), ebx rewritten by the continuation before use,
  ebp = the view (C-ABI preserved and also passed explicitly), esi/edi
  restored by the thunk from [esp+0xC8]/[esp+0xCC]
  (save_render_rect.left/top — arg_4/arg_8 = dword ptr 8/0xC in the vft
  frame). Install verifies the raw image bytes first (8B 85 B4 02 00 00 at
  the head, 8B 9D 90 00 00 00 at the tail — NOTE the tail ModRM is 9D in
  the actual exe; the .lst text renders identically for 9E and only the
  byte check catches it), refuses anything else.
* **Serial transcription (gate i, live by default).** The whole region
  re-implemented with the ENGINE primitives still doing the mask work
  (AddSpan / AddShape_Align / Add_GDI_Clip_Mask via idb entries — the
  AddShape_Align entry hook keeps the "span shape" row alive); the loop
  structure (rect fills + both compare loops + marks) is the transcription
  under test. EFPATCH_CLIPMASK_DISABLE=1 skips the detour entirely.
* **MT path (gate ii, /clipmask on or EFPATCH_CLIPMASK_MT=1; default OFF until
  the A/B gates pass).** Three phases: (1) bands over futur y-lines run
  both compare loops — marks are line-local (a prior node lives in exactly
  one line chain) and idempotent (0xFF over 0xFF) — and DEFER mask adds as
  items (shape adds copied by value; GDI adds keep node pointers, alive
  until the futur/prior swap after stage 8); (2) main thread expands rect
  fills + shape items into per-row spans (AddShape_Align's outline-table
  body, `left >= 0` per-row check included) and counting-sorts them by
  master-mask row; (3) bands over mask rows apply with a transcribed
  AddSpan whose node pool is BAND-LOCAL — the shared TSpan_Node_List is
  never touched concurrently (rows are exclusive per band; coalesced nodes
  return to the owning band's arena; all arenas reset per frame with
  ResetAll semantics, zones persist). The tail applies GDI items through
  the ORIGINAL Add_GDI_Clip_Mask serially (rare — selection boxes/ghosts;
  keeps the line-Bresenham transcription out). Correctness argument: the
  per-row chains are canonical sorted disjoint non-adjacent interval sets
  (the union with touching-merge), so the apply is order-independent as a
  SET; every consumer (compose, stage-8 clip) reads interval sets only —
  node addresses may differ from vanilla.
* **[CM-VERIFY] (gate for both, /clipmask verify or EFPATCH_CLIPMASK_VERIFY=1).**
  In-place GDIV: the stub snapshots the mask (per-row interval sets +
  LeftMost/RightMost/Span_Count) plus all prior Node_Type bytes, runs the
  OWN path (whatever production would run), unwinds to the snapshot
  (vanilla ResetAll + re-add in ascending order — reproduces the identical
  canonical set, per-row ints and chain layout), then hands the frame to
  the VANILLA region IN PLACE: head bytes restored, a temporary tail patch
  at 0x0060F1EF (→ a second naked thunk re-executing the stolen
  `mov ebx,[ebp+90h]` and jumping 0x0060F1F5) catches the region end,
  diffs vanilla-vs-own, restores the OWN result for the rest of the frame,
  and re-arms the detour. 60 frames per arm; gb-clipmask.log; diff kinds =
  Num_Lines / interval count / interval / per-row ints / marks.
* **Instrumentation.** B_Stage5Region bracket unchanged (now around the
  detour); NEW rows `cm phase1` (compare bands + fork), `s5 apply`
  (expansion + sort + row bands), `s5 gdi` (serial tail); the build share
  still lands in `s5 maskadd` (apply + gdi in MT windows; the loop section
  in serial windows — an upper bound there), keeping the derived
  `s5 compare / maskadd` line continuous across the detour. The six
  in-region setHookCall retargets stay installed but dormant (the vanilla
  sites are dead code now).
* **Anchor hardening (the open §8 item):** B_Stage5Region attributions
  > 50 ms are clamped to zero + counted + logged (stale-anchor poisoning:
  frames that reach the compose without a same-frame Merge_n_Align used
  to attribute a whole frame period); additionally RT_Vft invalidates the
  anchor at vft entry, so the render_terrain_mode==0 clear path can no
  longer see the previous frame's stamp at all.
* **[CM-AUTO]** (`/clipmask auto N`, stamp `[RT]   cm phase: on|off`,
  `p1_phase_report.ps1 -Group cm`): the MT on/off rotation with P1 fixed —
  the same frame-aligned window protocol as [COMPOSE-AUTO]. Arm one
  rotation at a time (never together with /compose auto, /p1 auto or the
  pool sweep).

**Validation protocol (next live sessions, in order):** (a) `/clipmask verify`
+ a replay or active scene at 1x — expect `0 diffs` across 60 frames
(serial transcription ground truth); (b) repeat at 0.5x with `/clipmask on`
first (MT path ground truth — this validates the band AddSpan + arenas);
(c) `/p1 ab1` frame A/B on top; (d) perf: [CM-AUTO] at 0.5x heavy scene
(stage5 reg was 3.31 ms MT there — the target is the apply share
parallelizing: ~2.5 ms → ~1/5-1/8 with w10) and the worker sweep with
`-Stage "cm"` to check the phase-3 band split. Watch `line-clamps` in
`/clipmask stats` — it counts prior/futur YLine_Size disagreements (0 expected;
vanilla indexes the prior array unclamped, we guard instead).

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

### 7.6 Status: implemented — `cheatdll/slpblit.cpp` + `slpblit.h`

The interpreter is transcribed from the listing (the ASM module is hand-written
assembly — the decompiler never saw it, so only the listing is the spec):

* `BlitContext` (doc §7.3 sketch): persistent state only — surface row table,
  span head/tail tables, Min/Max_Line, Min/Max_Span_Px, Xlate_Table,
  color_xform/primary/alternate, shadowing_and/or[4], special colours, and the
  ASMSetStaticClipMask state. The per-call/per-row scratch
  (dword_7A400C..7A4054, color_and/or/xform_and) lives in locals inside the
  draw functions, which is equivalent because none of it survives a call.
* `SnapshotGlobals` copies the live ASM globals into a context before every
  dispatch — the ctx blitter then always runs against byte-identical state
  without hooking the ASMSet_* entries (zero extra hook surface). The same
  function will initialize per-worker contexts for the band-parallel step.
* Both interpreters are implemented, forward and mirror (Draw_Flag bit 1):
  row-header decode, span selection (Head/Next forward, Tail/Prev mirror),
  fast vs clipped command dispatch (whole-row-in-one-span selects the fast
  path exactly like the ASM's `off_7A4044` entry choice), all 16 base
  commands + the extended dispatcher + terminator, and
  ASMSpecialDraw_Sprite (the occluded-unit spec pass over a Shape_Clip_Mask
  with its flat {left,right} pair arrays and the raw special-colour fills).
* Pixel semantics (verified against the loop families in the function
  chunks): copy `(src&and)|or`, xform `((src|xform)&and)|or`, fills baked by
  the handler, xlate `((Xlate[dst]|or)&and)` — the fog variants collapse into
  the same forms once the per-row shadowing masks are substituted.
* Wiring: the ctx/ASM choice is config-gated (`slpblit::set_mode`,
  env `EFPATCH_SLPBLIT=asm|ctx|ab`, chat command `/slpblit [asm|ctx|ab]`).
  **DEFAULTS since 2026-12-14: ctx blitter + impl opt** (validated bit-exact,
  measured faster; `EFPATCH_SLPBLIT=asm` / `EFPATCH_SLPBLIT_IMPL=ref` fall
  back to the vanilla/reference paths).
  Redirected call sites: TShape::shape_draw's internal ASMDraw_Sprite call
  (0x00543238) and shape_mirror's (0x005433F4) via `setHookCall` — these are
  the only two callers outside view_function_terrain; the four replay sites
  (0x0060EB83/0x0060EBDD/0x0060F3AF/0x0060F4B3) route through rendertiming's
  stage wrappers, which now call `slpblit::Dispatch[Special]Draw_Sprite`.
  Together that covers every ASMDraw_Sprite/ASMSpecialDraw_Sprite call in the
  exe; the ASM path stays intact as the fallback (mode asm).
* Verification: `BLIT_MODE_AB` runs BOTH blitters over identical state on
  every call — backs up the touched rows/columns, runs the ASM, snapshots,
  rewinds, runs the ctx, diffs, then restores the ASM result so the frame
  stays vanilla. Mismatches are logged to `gb-slpblit.log` (next to the DLL)
  with coordinates and values, and the first 8 are dumped as
  before/asm/ctx BMP tiles. The rendertiming stage buckets keep timing the
  dispatch sites (read them for ctx-vs-asm perf only in mode ctx; A/B mode
  costs ~3x by design).
* Known intentional divergences (documented in slpblit.cpp): the ASM's int3
  traps on unreachable extended encodings become benign no-ops, and clipped
  0x2E/0x3E keep the current interpreter mode (the shipped mirror variants
  would jump into the fast interpreter with a coordinate in the pointer
  register — latent corruption the real data never triggers). Everything
  else is bit-faithful, including the `y := 0` top-clamp quirk (the ASM
  zeroes the y stack slot rather than clamping to Min_Line — safe because
  the live span masks always carry Min_Line == 0), the mirror header-word
  role swap, the mirror 0x0E/0x1E role swap, and the xlate or-then-and fog
  order.

#### 7.6.1 Differential validation status (tests/slpdiff harness)

The offline A/B harness maps the game exe at its fixed addresses, runs the
real ASM blitter and the ctx blitter over byte-identical state (patterned
surface + span chains + fog masks), and diffs every surface byte per case.
Build: `MSBuild tests\slpdiff\slpdiff_dll.vcxproj /p:Configuration=Release
/p:Platform=Win32`; run via `tests\slpdiff\run_fresh.ps1` (fresh timestamped
child names — hung children lock their exe/dll until reboot). Env knobs:
`SLPDIFF_SLPDIR` (real-SLP corpus mode), `SLPDIFF_GUARD=1` (ctx bounds
guard), `SLPDIFF_SYNTH=0` (corpus-only), `SLPDIFF_CASE=n` (run everything,
report only case n), `SLPDIFF_SIDE=1|2` (dumpA/dumpB surface dumps).
  `SLPDIFF_LIVE=1` (live-state replication: the logged xlate table, neutral
  transforms, disabled specials, full-row spans, tall-sprite tiled tables),
  `SLPDIFF_MAXFRAMES=n` (corpus frame cap, defaults to 40 in live mode),
  `SLPDIFF_TRUTH=1` (chunk ground-truth matrix behind the fog lane tables),
  `SLPDIFF_CLIP=1` (clipped-path truth matrix — runs exclusively, pair with
  `SLPDIFF_SIDE=1` for ASM-only), `SLPDIFF_C401=1|2` (the sprite-401 repro
  under a position-unique even dst pattern and/or a bijection xlate so
  painted bytes name their sources), `SLPDIFF_DISPATCH=1` (binary-instruments
  the game image copy to trace the clipped xlate/draw dispatches; see the
  fixed-class bullet below).
`SLPDIFF_VARIANTS` bit0/bit1 select fog/mirror variants.

Results (Dec 2026 sweep, post fog-family transcription):

* **Real-SLP corpus, x2 (40 files from slpcorpus, ≤3 frames × 4 placements,
  variants 0-3, with real span chains and the corpus+sweep running before
  the synthetic matrix): 3274 cases, 0 failures** — first measured with
  spans that actually clip (the earlier "376 cases 0 failures"/"3274/0"
  numbers predate both the real-span runs and the corpus-first ordering;
  with SLPDIFF_SYNTH=0 the old harness had NULL span chains and drew
  nothing). Identical 0 with the bounds guard ON (`SLPDIFF_GUARD=1
  SLPDIFF_SYNTH=0`). p1 corpus (graphics_p1 2438 + the 165x104 id 401):
  0 failures. The remaining failures in the default (SYNTH=1) runs are
  ALL in the synthetic matrix (case ids ≥ 3274 / ≥ 1972).
* **Truth matrix (SLPDIFF_TRUTH=1): every mirror fog chunk bit-exact** —
  5 pixel families × counts 1..92 × 4 dst alignments under the live-state
  globals, 2532/0 with the p1 corpus. This is the ground truth behind the
  generated lane tables; the run also re-validates the count-7 and live
  micro repros.
* **Live-state matrix (SLPDIFF_LIVE=1): 692/0** — the logged live
  globals (neutral transforms, special colors disabled, the session's
  fog-remap xlate table, full-row spans, every dst alignment, tall-sprite
  rows via the tiled tables) over the p1 corpus, plus the byte-exact
  row-22 micro repro and the sprite-401 FAST + span-split sweeps.
* Synthetic matrix: the spec pass (mirror included) is now fully clean.
  Two real ctx bugs in the mirror spec path were found via the live A/B
  log and fixed 2026-12-12: (1) `SpecDrawRows` started the mirror walk's
  dst cursor at the row's LEFT edge — the ASM loads dword_7A4014 =
  `row_base + (x_end − w1)` for mirror (0x653738), i.e. the RIGHT edge,
  descending; every mirror occlusion-mask fill painted at a wrong
  position. (2) `SpecFillRun`'s mirror partial-advance computed the
  undrawn window edge as `draw_x − draw_len − 1`, dropping exactly one
  pixel at every pair boundary the ASM's resume (loc_653760, full-run
  re-clip against the next pair) still paints. The harness gained a
  deterministic micro repro (mirror special fill across adjacent mask
  pairs {40,80}/{10,39}) and the spec block now runs FIRST in the sweep
  so its results survive the ASM's layout-dependent wild writes later in
  the run (specimen 5 below). The three spec failures in earlier runs
  (old cases 90/91/95) were this mirror-spec cursor bug, not BUG-1.
  Remaining draw-matrix failures (24/99 in the current layout) are the
  documented classes: BUG-1 specimens and clipped-mirror BUG-1-twin rows
  (verified: the ctx paints the model-intent pixels, the ASM's skip-rest
  drops them).
* Synthetic matrix (hand-crafted sprite × variants × span profiles, micro
  regression cases, random sprites × placements, spec pass): stable
  failure sets per layout, every failure one of the documented divergence
  classes: the fixed-spans BUG-1 specimens, random-matrix rows carrying
  mid-row 0x1E/0x0E that render clipped (vanilla drops the row tail, the
  ctx draws the intent — failures cluster on the sprites whose streams
  carry those commands), and — before 2026-12-12 — the mirror spec cases
  failing on the ctx's two spec-path bugs (fixed, see above; the harness
  now runs the spec block first and it is fully clean). The remaining
  `NOTE` lines are the cosmetic return-value difference (the ASM returns
  the row counter, the ctx returns 0; the game ignores the value).
* The mirror-xlate "renderer fix" transcription: efpatch's miscbugfix
  `writeNops(0x0064DC8D, 25)` NOPs out the body of loc_64DC8D — the
  mirror-xlate 4-byte lane handler for the (count ≡ 3 mod 4, dst ≡ 2
  mod 4) chunk of `off_651200` — so the patched game leaves those three
  dst pixels un-translated (the handler reduces to `edi -= 3; jmp`).
  `Emit` skips mirror-xlate runs of exactly 3 pixels whose right edge is
  ≡ 2 (mod 4), matching the patched ASM; offline repro via the
  span-boundary sweep failed 4 cases (all pure-xlate rows of one 70x34
  sprite) before the fix and 0 after.
* The live A/B npix=2/4 fog=2 mirror draw class (sprite = graphics_p1.drs
  id 2438 frame 31, the dominant live class — 300+ mismatches/session) is
  **FIXED 2026-12-13**: a ctx transcription miss in the vanilla mirror
  count-7 xform handlers (loc_64C7E2/64C7BB/64C796/64C770, selected by dst
  alignment via off_650E00 entries 0x1C-0x1F). All four chunks paint
  px_j ← src[j] STRAIGHT (the earlier "dst≡0 paints px1..4 reversed" note
  was a transcription miss — the `bswap` before `mov [edi-4], eax`
  un-reverses the dword lanes); only the dst≡3 chunk has a quirk: it
  reuses the stale dl (= src[4]) for px6 after `shr ebx,16` instead of
  reloading src[6]. The xform transform byte (ebx = ds:color_xform, OR'd
  raw — no color_and/color_or in the xform family) rotates per chunk; the
  ctx now carries the true per-alignment lane tables. Repro: the harness
  live-state micro (the exact row-22 stream at four placements) failed
  with the old reversed table (asm=04 ctx=05, exactly the live signature)
  and passes 516/0 after the fix.
* **The whole mirror FOG chunk family is now transcribed exactly
  (2026-12-13)** — this was a previously-invisible transcription gap that
  the live log never reached but the corpus did. The ASM dispatches fog
  rows (Draw_Flag bit 0 → dword_7A4048 bit 7) into COMPLETELY SEPARATE
  chunk sets: off_650600 / off_650E00 table halves 0x80+ (draw handlers
  0x64BC19.., xform handlers 0x64CB32..), plus the fog XLATE chunks
  (off_651200 0x80+ half) which are AND-then-OR — `(Xlate[dst] & and) |
  or` — the reverse of the forward handler's or-then-and. The ctx's
  generic "absolute address lane" model matched the fog chunks only
  accidentally (the game's shadowing masks alternate 00/FF per lane, so
  lane parity mostly coincided). The lanes were transcribed from
  MEASUREMENT: the harness gained a TRUTH matrix (SLPDIFF_TRUTH=1) that
  runs one command per case — all five pixel families (draw/xform/xlate/
  fill/fillx) × counts 1..92 × four dst alignments — under distinctive
  per-lane masks, so every painted byte identifies the consumed mask-lane
  byte and src position. Generated tables (cheatdll/slpdiff_fog_lanes_*.inc)
  drive Emit's Mirror+fog path; every measured count is bit-exact
  (2532/0), and the FogChunk fallback for counts > 92 is the descending
  byte-position cycle. Also fixed while here: the renderer-fix skip
  (len-3 dst≡2 mirror xlate) applies ONLY to the non-fog chunk
  loc_64DC8D = off_651200 entry 0x0E; the fog half's len-3 dst≡2 chunk
  (loc_64E5CE, entry 0x8E) is a different handler and is NOT patched.
* Harness validation-hygiene fixes (2026-12-13): the real-SLP corpus +
  span-boundary sweep now run BEFORE the synthetic matrix (the unguarded
  ASM's layout-dependent wild writes used to poison the in-memory corpus
  blobs — adding the fog tables shifted the heap layout and turned 5 ASM
  faults into 30 phantom corpus fails), and BuildSpans runs even with
  SLPDIFF_SYNTH=0 (the old corpus-only runs had NULL span chains and drew
  nothing — the historical "corpus 0 failures" numbers were vacuous).
  The surface is now 112 wide and the row/span tables are tiled to 256
  rows so tall sprites (h > 48, e.g. the 165x104 class-2 sprite) draw
  their lower rows inside the diffed surface like the live game's
  2048-row table.
* The remaining live A/B class (ONE pixel per draw, fog=0 FORWARD,
  sprite = EF-mod graphics_p1.drs id 401 frame 0, 165x104, row 93,
  w1=0x27 w2=0x2B, extracted to tests/slpdiff/slpcorpus_p1/
  graphics_p1_401.slp — the live stream matched the extraction byte for
  byte) is **FIXED 2026-12-13 (harness case 668 → 0)**. The live row runs
  the CLIPPED path (spans [1028..1047] [1112..1119] split it; the failing
  pixel = the FIRST pixel of an xlate-2 run whose px1 falls outside the
  span). Root cause, established by a purpose-built **dispatch tracer**
  (SLPDIFF_DISPATCH=1: the harness binary-instruments the game image copy,
  redirecting the clipped xlate dispatch at 0x6521AC and the draw dispatch
  at 0x651EE5 into a private ring-buffer tracer that logs (edi, esi, ecx)
  per dispatch and re-emits the original bytes verbatim — verified
  faithful: traced and untraced ASM surfaces diff 0): the vanilla keeps
  the span-chain position in the GLOBAL dword_7A403C (= the row's first
  intersecting span); the per-command walk advances a LOCAL pointer that
  is never stored back, and when a run right-clips the command arms
  off_7A4044 = 651DE0 and the chunk tail jumps there immediately. The
  resume restores (esi, edi) from the command's entry state, advances
  dword_7A403C by ONE node (cur → cur->Next) and re-runs the ENTIRE
  command against that span. When the walk had advanced locally past cur
  before intersecting, the resume re-intersects the SAME span, so the
  segment is PAINTED TWICE (traced: chunk fires twice at dst[111], first
  pass reads 0xBB → writes X[0xBB] = 0xC3, second pass reads its own
  paint 0xC3 → writes X[0xC3] = 0x01 — a DOUBLE TRANSLATION; under the
  XOR-xlate probe the second pass reads 0x44 → writes 0xBB, i.e. looks
  like "no paint", which is what the earlier probe runs saw). Draws,
  fills and xforms re-paint their stream-derived bytes and are
  idempotent — only dst-reading XLATE makes the double paint visible,
  which is why every logged live mismatch was asm=translated vs
  ctx=raw/translated. The ctx's clipped path now implements the exact
  resume machine (cur = dword_7A403C, local walk pointer, arm →
  cur->Next → full command re-run, row-done when cur->Next is NULL — the
  rest of the row is dropped, matching the vanilla). The mirror clipped
  loop keeps the plain model (its live exposure is clean; its fog xlate
  is AND-then-OR through measured lane tables). Validation: a new
  **CLIP truth matrix** (SLPDIFF_CLIP=1, runs exclusively, ASM-only via
  SLPDIFF_SIDE=1; identity xlate + neutral masks + position-unique dst
  (dst[x] = 2x) and odd stream data so every painted byte names its
  source) — 5 families × counts 1..92 × 4 dst alignments × 7 clip shapes
  (end-straddle into gap/next span, live-min, fill-clipped, gap swallow,
  head-clip, chain-end right-clip) × fog 0/1 = **25760 cases 0 failures**
  with the new machine; the earlier fog=1 half of the first measurement
  run collapsed to zeros because the clip block had not neutralized
  shadowing_and/or — fixed. Full battery after the fix: x2 corpus 3274/0
  (guard ON also 0), p1 corpus live-state 688/0, truth matrix 2528/0,
  default battery unchanged (35 = the documented BUG-1/specimen classes).
  The dispatch tracer is kept behind SLPDIFF_DISPATCH=1 for future clipped
  questions; the SLPDIFF_C401=1/2 probe (401 repro under a position-unique
  even dst pattern and/or a bijection xlate) is kept as well. Note: the
  identity-xlate "clean repro" from the earlier round was vacuous — an
  identity table makes any same-position xlate paint invisible, so it
  could not distinguish read positions; the bijection-xlate probe
  replaced it.
* **The mirror clipped class is FIXED 2026-12-13 (the post-fog-fix live
  class)**: gb-slpblit.log 13.12 03:05 — `fog=2 sprite (47,2) npix=1
  asm=0B ctx=CE`, sprite 97x50, row stream `9B 31 2B 0F` = xlate-9,
  skip-12 (0x31>>2 = 12), xlate-2, end; spans [200..207][211..231] after
  [60..179]. The mirror clipped interpreter (0x652EC0 xlate / 0x652C0B
  draw, resume 0x652B40) is the SAME resume machine as the forward path,
  mirrored: dword_7A403C = the row's found span, the walk advances a
  LOCAL Prev pointer, a run crossing the span's StartPx arms
  off_7A4044 = 652B40 and the chunk tail resumes cur → cur->Prev with
  the whole command re-run — the same double-paint. Live decode: the
  xlate-2 lands at x200, left-clips against [200..207], paints
  X[terrain] once (the ctx's output), the resume re-paints
  X[X[terrain]] (the asm's output); the earlier fog=0 class was the
  identical mechanism on the forward side. The ctx's mirror clipped loop
  now implements the machine (arm = LEFT clip, resume = cur->Prev, row
  done when cur->Prev is NULL). ALSO fixed while measuring: the mirror
  xlate dispatches through TWO sites (loc_652988 = the FAST mirror,
  loc_652F00 = the CLIPPED mirror, both → off_651200); the dispatch
  tracer now covers both plus the mirror entry (652BAE) and the clipped
  mirror entry (6527D5); the tracer ring grew to 4096 entries (the
  256-entry ring rolled over mid-sprite and its in-ring index slot was
  being clobbered by entry stores — the index now lives outside the
  ring). Validation: the CLIP matrix extended to fog/mirror variants
  0-3 (bit0 = fog, bit1 = mirror) = **51520 cases 0 failures**; p1
  live-state 692/0 (the new mirror micro case 672 = the exact live
  geometry, transplanted spans and 4-byte stream, now passes); truth
  2532/0; x2 corpus 3274/0 (guard ON also 0); default battery unchanged
  (the documented BUG-1/specimen classes). Note the stream decoder
  gotcha: skip-family counts are byte>>2 (0x31 = skip-12, NOT skip-3).
* **The fog=1 (FORWARD fog) class is FIXED 2026-12-13 (clean re-capture +
  listing decode + Emit wire-up)**: the live class = gb-slpblit.log 13.12
  03:31, npix in the hundreds, sprites slp=2124DF18 (126x137) /
  2893A008 (150x82), single fog-slab spans ([1992..2111]). Root cause: the
  ctx's forward-fog Emit used the generic absolute-address lane model, and
  the first fog=1 measurement was made through the BUGGY 652400 dispatch
  tracer — that capture (`res_truth_fog_dispatch.txt`, kept for the
  tracer-bug post-mortem: 1339 fails / 168 faults int3 at 6526A6) produced
  a WRONG model ("the whole padded row is rewritten dst − ((and+1)>>1)";
  the pre-fix lane tables were generated from it AND were shifted by 8
  pixels because the old analyzer read `row[8+p]` and let the fog=3 mirror
  lines overwrite the fog=1 keys — the tables were committed from the
  perturbed file, not the clean one as assumed). CLEAN re-capture (no
  -Dispatch, 4372 cases / 964 fails / **0 faults** — tests/slpdiff/
  res_truth_fog.txt) + listing decode settled the machine:
  - dispatch: index = (edi&3) | byte_650300[count] | mode(0x80); tables
    off_64F300 (draw), off_64FB00 (xform), off_64F700 (fill/fillx),
    off_64FF00 (xlate); byte_650300[n] = n<<2 for n<16, else
    0x40|((n&15)<<2) — for n ≥ 16 the body depends on n mod 16 only.
  - bodies = head stub + dword loop + tail stub; the mask byte = the EAX
    BYTE POSITION of each partial write (`mov [edi],ah` = lane 1 etc.),
    NOT the address lane — e.g. n=7 align2 (6488A7) = word [0,1] + dword
    [0,1,2,3] + byte [0]; n=16 align2 (648BAA) = word + dwords + word.
  - values: draw (src&and)|or; xform (src&and)|color_xform_and (649D52);
    fill/fillx precomputed by the dispatcher as (fill4&and)|or /
    |xform_and; xlate = (xlate[dst]|or)&and — DST-based, or-then-and
    (64B0A9) — the truth showed high-nibble 0 (no or visible under
    uniform 0F and), which kills the earlier "dst − 8 darkening" model.
  - skips never paint (loc_652460 = `edi += count` only); paint is
    EXACTLY the run pixels (no overshoot: the head/tail stubs eat the
    remainder) — the earlier "whole-row scope" claim was also an artifact.
  - the run starts at padded col 18+k in the truth geometry, so the true
    dst align = (k+2)&3; the regenerated tables are in TRUE-ALIGN order.
  - counts > 92: same body class (len mod 16) with the dword loop
    stretched — the lane rows decompose into head + period-4 cycle + tail
    (emitted as the _ext_* tables; decomposition verified exact against
    all measured rows).
  The xlate family's lane is unobservable in the truth capture (uniform
  0F and kills the or lane); its bodies are shape clones of the draw
  bodies (verified in the listing), so Emit reuses the DRAW lane tables
  with the xlate value formula. The ctx's forward+fog branch now
  implements all of this (slpblit.cpp, the !Mirror && m.fog block; the
  tables = cheatdll/slpdiff_fwd_fog_lanes_{xform,draw,fill,fillx}.inc,
  analyzer = tests/slpdiff/analyze_truth_fog_full.py). Validation: truth
  matrix + live corpus **4372 cases 0 failures 0 faults** (was 964);
  the CLIP matrix extended to REAL live-style masks — SLPDIFF_CLIP=2
  (and = 00FFFFFF, cxform 10101010/20202020) and CLIP=3 (00FF00FF,
  swapped cxform) — **2 × 51520 cases 0 failures**; default battery
  unchanged (99/35 = the documented BUG-1/specimen classes). The
  live-class mechanism fits: with live and0 = 00FFFFFF the lane-3 pixels
  of each run paint 0x00 (asm=00), while the ctx's old absolute-lane
  model picked the wrong lane there (ctx=29) — npix ≈ a few per run ×
  the sprite's rows = the observed hundreds.
* **The mirror fog >92 class is FIXED 2026-12-13 ~05:07 (the extended
  gameplay session class)**: gb-slpblit.log 13.12 04:52 — four fog=3
  mismatches, npix 1..9, sprites 129x63 / 229x30 / 145x68 / 189x92
  (261AE008 / 2923DC70 / 25D0D0B8 / 22D9DFC8), every one a MIRROR fog
  XLATE run LONGER THAN 92 px (`0B 6B` = xlate-107 — the row extent
  1+107+21 = 129 proves the count; likewise 218, 135, 156) wrapped in
  0x4E/0x5E/0x6E/0x7E player-colour commands (extents verified: 2+2+218+
  3+2 = 227, 1+1+135+1+1 = 139, 6+3+156+2+2 = 169). Those runs hit the
  ctx's old "descending-cycle approximation" fallback for unmeasured
  lengths (the >92 mirror path was NEVER ASM-validated — the truth and
  CLIP matrices both cap n at 92) and diverged at the head/tail stub
  positions (a few px per run = the small npix). Extended gameplay simply
  reached sprites whose rows wrap long xlate runs between player-colour
  commands — the first geometry needing len > 92. Fix: the mirror fog
  lane tables regenerated from the clean capture with the CORRECT mirror
  geometry (the paint span = dump idx [102+k−n .. 101+k], run pixel j at
  101+k−j, rows plain k-order — the pre-13.12 files' convention CONFIRMED:
  all 17112 measured slots per family agree, 0 disagreements) — now FULL
  coverage (the old files were sparse with 255 don't-cares) — plus the
  s_fog_<fam>_ext_{ht,head,cyc,tail} tables (head + period-4 cycle + tail
  per n = 16..31 row, decomposition asserted exact) wired as the mirror
  >92 path. CAUTION learned the hard way: OP_XLATE must use its OWN ext
  tables — the forward fog xlate reuses the DRAW tables because its lane
  is unobservable, but the MIRROR fog xlate is AND-then-OR with a
  measured lane table; the first wiring pointed xlate at the draw ext and
  produced exactly the old-approximation values (caught by the truth
  extension below). The mirror dispatch classes follow byte_650300
  (len mod 16) like the forward ones, so the live runs (107/218/135/156 =
  classes 11/10/7/12) all map onto the n = 16..31 measured rows.
  Validation: the truth matrix extended to n = 93/94 (classes 13/14; n
  capped at 94 — the truth sprite is 96 px wide and w2 = 96−2−n goes
  negative above, the 95+ lines painted non-lane garbage geometry) =
  **4452 cases 0 failures 0 faults** (the 5 fails of the first attempt
  were the xlate→draw-ext mis-wiring, exactly reproducing the old
  approximation's values); CLIP real masks re-run after the table
  regeneration **2 × 51520 cases 0 failures**; default battery unchanged
  (99/35). Analyzers: tests/slpdiff/analyze_mirror_fog_tables.py (mirror)
  and analyze_truth_fog_full.py (forward); both skip n > 92 lines.
* **Ref/opt split + validation & bench infrastructure (2026-12-13 ~08:00,
  landed BEFORE any optimization)**: the current validated ctx
  implementation is FROZEN as the reference — Emit/DrawRows/SpecDrawRows
  templated on `Opt` (0 = reference, 1 = the optimized copy, currently
  byte-identical). New modes/knobs: BLIT_MODE_REFAB ("/slpblit refab", env
  EFPATCH_SLPBLIT=refab) = reference-vs-optimized A/B on EVERY call, the
  REF result kept as the frame output, zero divergence tolerated (any byte
  diff is a bug in opt — the reference already encodes the intentional ASM
  divergences); EFPATCH_SLPBLIT_IMPL=ref|opt ("/slpblit impl") selects the
  implementation inside ctx mode; SLPDIFF_IMPL=opt routes the slpdiff
  harness's comparisons through opt (validating opt against the ASM
  directly); SLPDIFF_BENCH=N runs the ref-vs-opt bench over the live
  corpus (run_fresh -Bench N; pair with -Synth 0 — the bench runs after
  the sweep and a specimen crash would kill it first). Timing = QPC per
  path (asm / ctx-ref / ctx-opt / ab-asm / ab-ctx / refab-ref / refab-opt /
  copies+diff buckets — the same source as rendertiming; raw rdtsc
  rejected as unreliable under frequency scaling), and refab feeds a
  4096-sample opt/ref ratio ring (median/p90/p99 in the dump). Always-on
  pixel-mix counters (per-op pixels, fog/clear, fwd/mir, fast/clipped,
  run-length buckets; REF path only so refab doesn't double-count) — they pick
  optimization targets by data. /slpblit stats dumps everything. The bench
  corpus gained the four live-class sprites, located in the archives by
  exact frame fingerprints (dims + data_off + outline_off + the failing
  row's outline words; tests/slpdiff/find_live_sprites.ps1):
  live129x63 = graphics_x1 id 3806, live145x68 / live189x92 / live229x30 =
  graphics_x2 ids 4761 / 5452 / 12725, written to slpcorpus_p1.
  Validated: truth matrix on BOTH impls (4772 cases each with the expanded
  corpus) 0 failures 0 faults; CLIP=2 51520/0; bench identity self-test
  ratios ≈ 1.0 (±noise — raise -Bench for small deltas).
  BATTERY BASELINE MOVED — layout sensitivity (documented, NOT a ctx
  regression): the default battery's synthetic specimen block is
  layout-dependent on the ASM side (§7.7 specimen 5). The harness DLL grew
  (the counters/BSS) → the heap layout shifted → the specimen ASM wild
  write manifests differently run-to-run: one run tripped the documented
  mirror-fast 0x2E int3 (SEH 80000003 @ 652AAA, case 11 → 99 cases /
  36 failures / 1 fault), the next died at case ~12 with a C0000005 the
  outer SEH could not catch (the ASM wild write smashes the SEH chain
  itself). The ctx side is unaffected — impl=ref and impl=opt truth
  matrices are green through the same build. Regression gating should use
  the truth matrix + CLIP (deterministic); treat battery specimen faults
  as ASM-side layout noise unless a non-specimen case fails.
* **opt-1: non-fog copy/fill fast paths (2026-12-13 ~08:30)** — first
  optimization, chosen by the pixel-mix counters (copy 82.4%, fill 11.8%,
  xlate 3.9%, xform 0.9%, fillx 0.9%; the reference measured ≈ 3× the ASM
  per pixel). In Emit, `Opt`-only: non-fog OP_COPY forward (len ≥ 16) =
  memcpy, mirror = descending byte loop (no mask ops); non-fog OP_FILL =
  memset / descending constant loop; non-fog OP_FILLX = the same when the
  xform dword's four bytes are uniform (live cxform 10101010 always is),
  else the reference loop. Bounds-guarded runs keep the reference loop
  (guard is a validation mode). Everything else — fog runs, xlate, xform,
  len < 16 forward copies — stays on the reference loop pending opt-2 (the
  fog dword path: copy+fill are 94.2% of pixels, but half the bench
  variants are fog). Validated: truth matrix impl=opt vs the ASM, 4772
  cases 0 failures 0 faults (the fast paths are byte-exact incl. the
  live-class sprites); impl=ref untouched; CLIP=2 51520/0. Bench (50
  reps, live corpus): file-level opt/ref ratios 0.87–0.97 — real but
  modest, bounded by the fog half of the bench variants and short slp
  runs; the in-game non-fog-heavy mix should see more. refab now measures
  every future opt change against the reference live.
* **opt-2: structural inline of the dominant run (2026-12-13 ~09:30)** -
  the fast interpreter draw commands (0x0/4/8/C and the 12-bit 0x2 form)
  handle non-fog unguarded OP_COPY inline for Opt: memcpy for n >= 16,
  a byte loop below, mirror descends - byte-identical to the reference
  identity-mask generic loop, but with NO Emit call, no TryFast cascade,
  no per-pixel mask arithmetic (the asm loc_648006 shape: the handler IS
  the copy loop). Scope deliberately minimal: fill/xlate/xform, fog runs,
  the clipped interpreter and the guarded mode still route through
  EmitDispatch/Emit. Validated: truth matrix impl=opt 4772 cases 0
  failures 0 faults (byte-exact incl. the live sprites); CLIP=2 51520/0.
  Bench (100 reps x 2 runs, live corpus): TOTAL opt/ref 0.898 -> 0.876
  across runs, per-file medians 0.90-0.99 - the first time opt beats the
  reference on the MEDIAN case (the baseline median was 1.012: opt slower
  per median case, faster only on the long-run heavy ones). Context: two
  prior candidate sets (mirror dword loops unconditional; gated
  dword/bswap variants) were A/B-ed and REJECTED at the +-3-4% level
  (median regression on the mirror-heavy files) - the run-length data
  (76% of runs = 1-7 px) shows why: the cost is per-RUN overhead, not
  per-pixel op count, so only the call-eliminating structural change
  clears the noise floor. The remaining gap to the asm: xlate/xform byte
  loops, fog table paths, and the per-run decode - each a candidate for
  Same gates: truth impl=opt 4772/0/0, bench (100 reps) and CLIP=2 51520/0,
  then a refab gameplay session.
* **opt-3: xlate inline + short-run dword copies (2026-12-13 ~10:30)** -
  bundle of two single-shape changes, A/B-ed together as approved:
  (1) EmitTryFast gains OP_XLATE non-fog (identity masks = pure xlate[dst]
  table lookup; includes the miscbugfix mirror len-3 dst-2 skip) — fills
  and xlate runs no longer pay the EmitDispatch/Emit call per run; and
  (2) forward copies below 16 px use the asm loc_648006 dword loop instead
  of the reference generic loop. Byte-exact: truth impl=opt 4772 cases 0
  failures 0 faults; CLIP=2 51520/0. Bench (100 reps x 2 runs): TOTAL
  opt/ref 0.863 -> 0.854 across runs (was 0.893 before the bundle); the
  xlate-heavy live229x30 sprite (the 218-px xlate runs wrapped in
  player-colour commands) dropped to 0.786. The mirror descending byte
  loops stay: the bswap-dword variants were already rejected. Remaining
  candidates: a fused decode loop for the common consecutive-draw command
  sequence (attacks the indirect-branch mispredicts — the one structural
  item left), then parity is the ceiling.
  COUNTERS REMOVED (~08:50): the /slpblit-stats pixel-mix and run-length
  counters (PixStats/g_pix, added with the infra above) cost ~18-22 memory
  RMWs per run — uint64 counters emit add+adc pairs, and the opaque
  memcpy/memset calls force the compiler to commit the global increments
  every run (no register hoisting) — ~2/3 of the short-run per-run cost,
  confirmed by the codegen audit (the emitted add [mem],1 / adc [mem],0
  pairs in Emit and the inlined DrawRows blocks). They served their purpose
  (the copy/fill/xlate mix and the 76%-short-runs distribution that drove
  opt-1/opt-2 are recorded above); removed entirely, both impls ~3%
  faster in absolute terms. If profiling is ever needed again, re-add
  behind a diagnostic knob — the bench measures timing without them.
* **opt-4: fused decode loop (2026-12-13 ~11:00)** - the fast interpreter
  draw case (Opt, non-fog, unguarded) now processes consecutive 0x0-class
  draws AND 0x1-class skips in one tight fused loop (decode + CopyInline,
  no interpreter-switch round trip - the asm handler jumps back to its own
  entry the same way). Skips are fused too: real rows alternate
  [skip][draw][skip][draw], and breaking out at every skip would fall back
  to the full switch per command. Anything non-draw/skip breaks out and
  the outer switch handles it; stream_end clamping semantics identical to
  the main loop. Byte-exact: truth impl=opt 4772/0/0; CLIP=2 51520/0.
  Bench (100 reps, live corpus): TOTAL opt/ref 0.876 -> 0.835; the
  short-run-heavy live129x63 sprite dropped to 0.705 - the run-length
  data predicted this was the dominant cost. Also: the stats timing
  avg column switched to avg_us (ms resolution was insufficient).
  Remaining gap to the asm: fill/xlate/xform still round-trip to
  EmitDispatch, fog paths, decode - parity is the ceiling, and the
  blitter stage is a small slice of frame time anyway; MT is next.
* **opt-5: fill inline in the fast interpreter (2026-12-13 ~11:30)** -
  the 0x7/0xA cases handle non-fog unguarded fills inline (memset forward,
  descending constant loop mirror; fillx requires the uniform-xform dword,
  live cxform 10101010 always is, non-uniform falls back) — same shape as
  the copy inline. A/B result: TOTAL opt/ref 0.835 -> 0.829 — within
  noise, kept (byte-exact, same shape as the accepted copy inline, no
  regression). Conclusion: the measurable per-run wins are exhausted at
  this level; the blitter stands at ~0.83 of the reference (~2.5x the ASM
  on the avg, with a 2.25x BETTER worst case: max_ms 0.465 vs 1.047).
  Declared done — MT is the next work item.
* **P3 (compose band split): bandpool extracted; the band split itself
  INVESTIGATED AND REJECTED (2026-12-13 ~10:30)** - the zoom.cpp
  present-threading machinery (semaphore-kick, atomic band grab,
  main-as-last-worker join) is extracted verbatim into
  cheatdll/bandpool.cpp+h as a shared pool with a job callback; zoom.cpp
  migrates onto it (its kick/join sequences collapse to bandpool::
  run_parallel calls; the worker thread, EnsurePresentWorkers and the pool
  globals are deleted from zoom.cpp). P3 (compose band split) was
  implemented on the helper - RT_PtrSpanCopy splits src_rect vertically
  into worker_count+1 disjoint sub-rects, each band calling the ORIGINAL
  PtrSpanCopy through the trampoline - and BROKE RENDERING COMPLETELY on
  the first live run. Root cause (decompiled 0x4738F0, line 136804):
  PtrSpanCopy takes TDrawArea::Lock(dest_area) - a real DDraw surface
  Lock (DrawType != 1 path; the d3d11 shim surface) - and NEVER unlocks
  (the engine releases it in the present path). B concurrent band calls
  race IDirectDrawSurface::Lock and the shared Bits/Pitch/
  SetAccessOffsets state; once one thread re-locks/rebases mid-frame, all
  other bands write through stale CurDisplayOffsets - the whole
  render_area trashes. (Secondary: the function treats bottom as
  INCLUSIVE (v12 = bottom-top+1); the split used exclusive height and
  dropped the bottom row.) LESSON: rows are disjoint as PIXELS, but the
  call is not re-entrant - the surface-lock protocol makes the compose
  stage un-parallelizable through the original function. State: the band
  split is disabled by default (kill-switch EFPATCH_COMPOSE_MT=1 re-enables
  it, do not); compose runs vanilla; bandpool STAYS - it is validated by
  the zoom present and P1 uses it with per-band BlitContexts (the ctx
  blitter never locks; it writes through Buffer_Line_Ptrs). The pool
  spawns at startup now (initializeGameplayZoom, cores >= 4, workers =
  cores - 2 cap 8) instead of lazily at the first present - the compose
  gate and P1 both need it from frame 1.
  BANDPOOL OFF-BY-ONE (found + fixed 2026-12-13 ~10:32): the pool
* **[P1-VERIFY] RESULTS (2026-12-13 ~11:20): per-draw verify on the live
  frame - 600 draws, full-diff 0 (the ctx replay is byte-exact vs the asm
  on every real draw), and the band-clip experiment FALSIFIED the
  Min_Line/Max_Line band-clipping mechanism: with Min_Line = the band
  start, the ASM y:=0 top-clamp quirk (the blitter zeroes the y slot
  instead of clamping - a documented blitter quirk from day one)
  REPOSITIONS every draw starting above the band to row 0 (measured: a
  draw at y=1190 with band clip [1280,1440) ran PlanRows -> y=0 h=160 and
  painted the TOP of the screen instead of its own rows). Band clipping
  via Min_Line/Max_Line is therefore UNSAFE in this engine - full stop.
  THE CORRECT P1 MECHANISM (validated by the same data): node-level
  skipping - each band worker walks the full chain in painter order and
  simply does not call the draw for nodes entirely outside its band;
  nodes straddling the boundary are drawn with the UNTOUCHED mask bounds
  (Min_Line stays 0 live - the quirk never fires) by BOTH adjacent
  workers, double-writing identical bytes to the straddle rows (benign).
  Evidence: the full-bounds replay matched vanilla on all 600 draws
  (full-diff 0), and in-band clips were exact (a [91,140) draw in clip
  [0,133) drew exactly rows [91,133), leaving exactly 7 out-of-band rows
  untouched - the clip machinery itself is precise when the draw starts
  inside the band). P1 GO on the corrected mechanism; Min_Line/Max_Line
  band clipping is dead and documented as such.
  run_parallel set next_band = bands instead of the zoom original
  nextBand = bands + 1 — the counter must count down THROUGH the
  terminating empty grab; with = bands the loop ended after N-1 grabs and
  the LAST band never ran: zoom cut the bottom horizontal stripe of the
  view every frame, and the compose split lost its last band too (both
  symptoms of the same off-by-one). Fixed: next_band = bands + 1.
* **[P1] stage-8 band-parallel replay IMPLEMENTED (2026-12-13 ~11:45,
  `cheatdll/spritereplay.cpp+h`, default OFF)** — the levels 6–40 replay
  (the 40–55%-of-frame stage) runs on the shared bandpool. Prerequisite
  instrumentation races fixed first:
  - `bandpool::this_thread_slot()` — pool workers carry a TLS slot index
    (set at thread spawn); main/foreign threads are -1.
  - `rendertiming::bucket_add` writes per-slot rows
    (`g_slotBuckets/g_slotTotals`), merged into the report/lifetime
    accumulators at the report tick (render thread; every worker is parked
    behind the frame's join barrier at that point, so no worker is mid-add).
  - `slpblit` path timing (the dispatcher QPC rows) got the same per-slot
    treatment (`time_acc` + merge in `write_stats`); the draw/spec tickers
    are per-slot and `MaybePeriodicReport` stays render-thread-only.
    AB/REFAB remain sequential-only by construction (captures only arm in
    ctx mode; refab's rewind machinery is not worker-safe).
  Design — JOURNAL REPLAY, not a per-band chain re-walk: the vanilla stage-8
  loop keeps running on the render thread exactly as today (its per-node
  ASMSet_* state is the state of record), but the three replay call sites
  route into the journal while a capture is armed: each entry freezes the
  blitter state (SnapshotGlobals at the exact dispatch point — bit-exact by
  construction, zero setter-transcription risk), the draw args, the impl
  selection, and the draw's visible row span (`slpblit::draw_row_span` — the
  one copy of the PlanRows/y:=0-quirk math). The band workers then walk the
  journal (the frozen walk, materialized) in painter order: node-level
  skipping for out-of-band draws, caller-side pre-clip for straddling draws
  (`y' = first in-band row`, `h'` reduced, both header offsets advanced by
  the dropped rows × 4 — the interpreter's own y<0 adjustment; the blitter
  call starts INSIDE the band with full mask bounds so the y:=0 quirk is
  structurally unable to fire, and every row has exactly one writer).
  A chain re-walk per band would need ASMSet_Color_Xform/Shadowing/
  Special_Colors re-transcribed and re-validated for zero gain; the journal
  is also cache-friendly (contiguous entries vs B cold chain walks).
  STRADDLE REFINEMENT (differs from the earlier P1-VERIFY description):
  "straddling draws are drawn by both adjacent bands with untouched bounds"
  is NOT safe under concurrency — a duplicate paint is byte-identical only
  for stream-derived ops; dst-reading XLATE runs double-translate depending
  on which band lands first (nondeterministic; the per-draw verify ran both
  band replays against the same pristine pre-state and could not see this).
  Pre-clipping removes both the hazard and the duplicate pixel work.
  Wiring: the fork-join fires at view_function_terrain's tail Unlock call
  site **0x0060F515** (the stage-8 loop is complete, the frame still inside
  the render lock; single call site, all paths reach it). **NOTHING defers
  to main-after-join any more.** The first design deferred GDI nodes
  ("UI overlays"), which kept the selection rings on top of the world —
  live-testing + the RGE_Static_Object::*frame* functions identified the
  rings AS GDI nodes (created per selected object during the capture walk;
  rendered as TDrawArea::DrawLine/ASMDraw_HLine primitives, NOT sprite
  draws). GDI nodes now band-replay IN-CHAIN through the transcribed
  primitives (`ctx_gdi_draw`: Draw_GDI_Object's type switch + DrawLine's
  run decomposition + ASMDraw_HLine's clip/span-walk, byte-exact for flat
  fills), with the same node-level skip. The spec sub-pass is likewise
  in-chain (CtxSpecialDraw_SpriteImpl clamps identically — PlanRows +
  skip4 at 0x653280/0x65328D, rows walked as screen rows `row = y + i`,
  pair table indexed `row − Draw_Y`, bounded by
  `[Draw_Y, static_clip_mask]` — the journaled span intersects that extent).
  Entries captured before the first sprite of a frame ran vanilla-inline
  (pixel-exact vanilla for the pre-capture tail). A capture leaked past its
  frame (Unlock never reached) is dropped at the next frame start
  (`frame_reset` from RT_ViewDraw).
  Gates/knobs: `EFPATCH_P1_MT=1` or `/p1 on` (default OFF), eligible only
  when slpblit mode == ctx AND pool >= 2 workers (cores >= 4 — the pool
  spawns at startup since the P3 round). `/p1 off|stats`; `/p1 ab` (or
  `EFPATCH_P1_AB=1`) arms the per-frame A/B: the journal is replayed
  sequentially into a scratch surface (seeded with the pre-band rows, full
  draws, raw args) and full-row memcmp'd against the production result
  (captured after the band replay, before the main-list, so the diff
  isolates the sprite layer) — mismatches + a per-frame FNV checksum go to
  `gb-p1replay.log` (per-frame lines only on diff frames, 500 ms window
  summaries otherwise). `/p1 ab2`/`EFPATCH_P1_AB=2` runs the sequential
  replay through the OTHER impl (ref vs opt) — the refab semantics at frame
  level under MT. Rendertiming: new `stage8 MT` bucket = the band replay +
  main-list wall at the join (before/after vs the `stage8 spr/spec/gdi`
  journal-cost buckets; inflated while AB is armed — read timings with AB
  off). GO/NO-GO protocol for the live session: ctx mode + impl=opt, /p1 on
  + /p1 ab → extended gameplay with `gb-p1replay.log` all-zeros (same-impl),
  then /p1 ab2 all-zeros (cross), rendertiming windows for the stage8 MT
  vs sequential comparison, then eyes-on + the zoom present unchanged.
  **FIRST LIVE SESSION RESULTS (2026-12-13 ~19:25, same-impl AB, ~2200
  AB frames): band math 0 diffs** — the pre-clip band replay was byte-exact
  against the sequential replay on every frame; identical checksums during
  pauses confirm determinism. stage8 MT bucket ≈ 3.6–3.7 ms avg (~30% of a
  12.2 ms frame window; the A/B copies+diff run inside that bucket and
  inflate it — production cost is lower). The spec sub-pass volume in busy
  scenes: ~129M journaled spec draws per session — band-splitting it (the
  layering fix above) also parallelizes a substantial cost.
  TWO 1-px A/B deviations logged ((125,1227) prod 3F seq 3D and
  (545,1303) prod 3E seq 3F) — diagnosed as HARNESS artifacts, not band
  bugs, and fixed: (1) `ab_ensure` only reallocated on GROWTH — after a
  view resize the stale-large buffer indexed PAST the current
  RenderOffsets table (garbage row pointers → arbitrary byte reads between
  the base and banded copies); now reallocates whenever dims change.
  (2) the scratch surface was PACKED at width stride while the render rows
  use the real pitch — an unguarded stream overrun past the row extent
  (BUG-2, vanilla does it into pitch padding too) lands in the NEXT ROW'S
  VISIBLE bytes on the scratch only; the scratch now uses the RENDER row
  stride so overrun bytes land in padding on both surfaces. Additionally
  added a RACE PROBE (the render rows are copied twice back-to-back around
  the band join; any difference = an external writer during the band
  window, reported as `RACE probe` lines) — next session's log distinguishes
  harness noise from real divergence by construction.
  Tooling fix: the A/B window summary threshold had a units bug
  (`msPerCount*500` instead of `500/msPerCount` QPC counts) firing the
  summary every frame; corrected. The stage8 spr/spec buckets now also
  carry the journal cost in MT mode (previously zero rows in MT windows).
  Remaining open items: the same-impl A/B must re-run clean with the fixed
  harness; stage-4 (levels 0–5 into save_area1) band split follows the same
  scheme once stage-8 revalidates.
  **SECOND LIVE SESSION (2026-12-13 ~19:40): rings STILL on top with the
  spec fix** → the user's pointer ("the rings aren't sprite draws; clues in
  RGE_Static_Object::*frame* functions") decoded the real mechanism: the
  rings are GDI NODES from the capture functions (RGE_Map::OL_Draw →
  RGE_Static_Object::draw → capture_frame_3d_square for the selected
  object; Draw_GDI_Object renders them as DrawLine/ASMDraw_HLine line
  primitives — never the sprite blitter). The GDI deferral was the bug.
  Fix: GDI nodes band-replay IN-CHAIN through the transcribed primitives
  (see §5.1 second correction) with a per-type visible-row span for the
  node-level skip. Ground truth for the transcription: **[GDI-VERIFY]**
  (`/p1 gdiv`, EFPATCH_P1_GDIV=1, capped 300 nodes) — on vanilla frames it
  snapshots the node's rows, unwinds the engine draw, replays the node
  through the transcription into a scratch and diffs: `GDIV: DIFF node
  type N` lines = transcription bugs, zero lines = ground truth. The A/B
  scratch replay includes the GDI entries (via the same transcription), so
  the frame diff covers all three kinds.
  Validation results: GDIV 300 nodes / 0 px-diffs (transcription
  ground-truthed); same-impl A/B ~2200 frames 0 diffs; cross ref/opt 0.
  **FIRST PERF COMPARISON (2026-12-13 ~20:26, light scene ~150 fps):
  sequential frame avg 3.03 ms → MT 2.08 ms (−31%)** in interleaved-phase
  runs. The scene's spec sub-pass fires ~5400 calls/frame (~600 sprites,
  ~560 GDI): sequential spec 0.96 ms/frame (0.16 µs/call dispatch) → MT
  0.34 ms/frame (0.06 µs/call journal); `stage8 MT` (band replay of ~11.5K
  journaled entries, workers+1 bands) ≈ 0.29 ms/frame. FINDING: the
  MT-mode spec row is VOLUME-dominated (the sub-pass loops over the
  occluded list), and its 0.06 µs/call was ~2/3 clock-read overhead — the
  QPC pair (~40–60 ns) cost more than the journal itself (~30 ns), i.e.
  the instrumentation burned ~0.3 ms/frame at this volume. Fix:
  `RT_Stage8Special` now times a 1-in-16 sample and weights it ×16 into
  the bucket (avg column honest, max column 16x-quantized;
  sequential-mode timing stays exact-per-call). Re-measured with the fix:
  frame 2.08 → 1.89 ms (−0.19 ms; the QPC pair on this machine is cheaper
  than the first estimate — the sampled weighting also over-reports the
  true journal cost by ~one clock-read per call, ~40% of the reported
  row). Corrected MT-mode stage-8 budget in that scene: spec journal
  ~0.24 ms + band replay ~0.29 ms + spr/gdi journal ~0.02 ms ≈ 0.55 ms of
  a 1.89 ms frame — stage 8 is no longer the bottleneck; remaining
  candidates (compact spec snapshot ~0.1 ms, per-band pre-partitioned
  journal lists ~0.1–0.15 ms) are deferred pending a heavy-scene
  measurement.
  **[P1-AUTO] DEMO PROTOCOL (2026-12-13 ~20:45):** `/p1 auto N` (env
  EFPATCH_P1_AUTO=N, N ≥ 2) flips MT/seq every N rendertiming windows
  (~N s each) AT the window boundary and stamps every completed window
  with `[RT]   p1 phase: MT|seq` plus a switch line — a whole game demo
  then produces cleanly labeled alternating pure-phase windows end to
  end (the flip is frame-aligned: the next frame starts the new phase).
  Keep ab + gdiv OFF for perf runs (ab inflates MT windows; gdiv only
  fires on seq-phase frames anyway). Aggregate with
  `src/tools/p1_phase_report.ps1` (per-phase window/frame counts,
  mean/median/min/max frame avg, per-stage ms-per-frame + calls + avg µs,
  and the phase-to-phase frame deltas in log order; unstamped pre-auto
  log history is skipped automatically; `-Tail N` limits to the last N
  stamped windows).
  **[P1-FAST] IMPLEMENTED (2026-12-13 ~21:45, commit 78d058a+):** (b1)
  compact spec snapshots — `SpecCompactCtx` (slpblit) carries ONLY the 12
  fields the spec interpreter reads (verified against every `c.` field read
  in CtxSpecialDraw_SpriteImpl + SpecDrawRows/SpecFindPair/SpecFillRun:
  Min/Max_Line, Min/Max_Span_Px, Buffer_Line_Ptrs, Draw_X/Y,
  static_clip_mask, Line_List, special colors + enabled — no xlate, no
  shadowing, no color_xform, no span chains, no bounds_guard); journal side
  snapshots ~48 bytes instead of the ~130-byte context, band replay fills a
  per-band-zeroed scratch ctx with 12 field stores (no per-entry 190-byte
  copy). (b2) per-band pre-partitioned journal lists — stage8_end
  partitions entry indices per band in O(N) (`band_of` inverts the
  base/rem band-layout arithmetic exactly; dead entries excluded;
  multi-band straddlers appended to every band they touch in journal
  order), so each band walks only its own list and the B×N cross-band skip
  scan disappears. Both gated on the [P1-FAST] package flag; the full-scan
  path remains as the A/B baseline. **[P1-AUTO] is now a 3-phase rotation
  seq → MT → MTF (MT + fast package), N windows each** — the demo A/B
  measures the package against current P1 MT directly in the same run
  (phase stamps: `p1 phase: seq|MT|MTF`; `/p1 fast` toggles the package
  manually, auto overrides in the MTF phase; EFPATCH_P1_FAST=0 default-off
  switch). Analyzer groups all three phases. Expected from the demo data:
  spec journal 0.53 → ~0.25 ms and band replay 0.61 → ~0.45 ms (heavy
  scene ~1.7 ms), i.e. ~0.3-0.4 ms/frame over current P1 MT. Run the demo
  with `/p1 auto N` again and compare the three phases.
  **[P1-FAST] MEASURED (2026-12-13 ~23:43, 3-phase demo: 366/320/320
  windows, ~82K frames): frame avg seq 5.712 → MT 3.257 → MTF 3.148 ms**
  (MTF vs MT: −0.11 ms / −3.3%; vs sequential −45% — consistent with the
  first demo). Per-call spec journal: 0.16 µs (seq dispatch) → 0.06 (MT
  full snapshot) → **0.05 µs (MTF compact)**; MT bucket 0.694 → 0.661
  ms/frame. **Verdict: the package is real but SMALL — ~0.1 ms/frame,
  not the hoped 0.3-0.4** — two offsets ate the estimate: (1) the compact
  snapshot's replay-side fill_spec_ctx (12 field stores per spec entry)
  moves rather than removes work — the journal saves ~10-15 ns/call but
  the band replay pays ~10 back; (2) the B×N skip scan was cheaper than
  the ~0.25 ms estimate (branch-predictable chain walk), and the
  partition's index indirection adds a dependent load per painted entry —
  the band bucket netted only −5%. Both optimizations are kept (default
  on, no downside), but **the structural spec cost is the ENTRY COUNT**
  (~9-12K spec draws/frame — the sub-pass loops over the occluded list
  per ring node).
  **[P1-FAST] RE-MEASURED AT VOLUME (2026-12-14 ~01:50, 0.5x scroll-heavy
  3-phase demo: 57/50/49 windows, ~5.9K frames, ~57K spec draws/frame —
  the volume case): the compact package delivers a VERIFIED −0.89 ms/frame
  (−5.3%) vs the full-snapshot baseline** — MT 16.935 → MTF 16.043 ms
  (fps ~59 → ~62), directly attributed: spec journal 2.933 → 2.746 ms
  (−0.19), MT bucket 2.587 → 2.535 (−0.05); the remaining ~−0.65 ms is
  consistent with reduced journal memory traffic (~5.7 MB/frame less on
  the compact path) relieving cache pressure frame-wide. **The gain scales
  with spec volume as predicted** (−3.3% frame at ~12K draws → −5.3% at
  ~57K). The structural next step, if pursued: ring-level sub-pass
  journaling (one entry per Special1Color node instead of one per
  occluded draw — entry count drops ~20x). **IMPLEMENTED 2026-12-14
  — see the [P1-RING] note below; the compact path it references was
  superseded by the ring path, and its AB-validation debt transferred to
  the ring path's [SPEC-VERIFY].** The [P1-RING] implementation
  (2026-12-14): the occluded node pointer is live in EDI at the spec
  call site (listing 0x0060F445: `mov edi, [eax+ecx*4]` loads
  Occluded_List[i]; the argument pushes use only eax/ecx/edx) —
  recovered by a `__declspec(naked)` thunk at the site (the project's
  first naked thunk: forwards EDI as a hidden first cdecl argument to
  RT_Stage8SpecialImpl; ebp/ebx/esi/edi pass through untouched,
  trailing `ret` keeps the site's cdecl stack contract — the caller
  cleans its own 32 argument bytes). The journal now stores ONLY the
  occluded node pointer (4 bytes) + a ring id per spec draw;
  ring-constant state (mask table + anchor + clip extents) is
  snapshotted once per distinct ASMSetStaticClipMask parameter set
  (change detected by the 4 mask-set fields moving) into a ring table
  (~48 bytes per ring, ~20-40 rings/frame vs ~12K draws). At replay,
  EVERYTHING derives from the occluded node + ring header: draw args
  from node->Shape_Base/Draw_X/Draw_Y/Shape->{Width,Height,Data,
  Outline}/Draw_Flag&3, special colours from the transcribed setters
  over the node's packed OcclusionColor1/2 dwords. Entry footprint for
  spec drops ~250 → ~28 bytes; the journal per draw = node + ring id +
  span + ring compare (4 field reads). **Validation: [SPEC-VERIFY]**
  (`/p1 sver`, EFPATCH_P1_SVER=1, 300-draw cap) — the GDIV pattern for
  the spec path: snapshot the draw's rows, unwind the engine draw,
  replay through the ring derivation into a scratch, diff (`SVER: DIFF`
  lines = ring-path bugs; zero = ground truth).
  **idb_types.h CORRECTION (2026-12-14):** DClipInfo_Node's
  "OccludingShape" (TShape*) / "OccludingShapeNum" fields are an IDA
  type-guess error — they are PACKED COLOUR DWORDS
  (ASMSet_Special_Colors 0x651940 byte-replicates the low byte of each
  into special_color1/2; a heap pointer as input would make spec fills
  heap-address-dependent). Renamed to OcclusionColor1/OcclusionColor2
  (all struct variants). `Special1Color` IS a real TShape* (consumed by
  TShape::GetClipMask) and `reserved` is load-bearing (the second
  GetClipMask argument — the mask cache key); both documented in the
  struct. The compact spec snapshot path was REMOVED (superseded by the
  ring path; full-snapshot remains as the [P1-FAST=off] A/B baseline).
  **MEASURED + BASELINE DECISION (2026-12-14, second 3-phase demo: 510/480/477
  windows, ~132K frames): the ring journal is PERF-NEUTRAL vs the compact
  snapshot** — seq 5.663 → MT (compact) 2.960 → MTF (ring) 2.938 ms; spec
  per-call identical 0.06 µs; MT bucket 0.592 vs 0.608 (+2.7%) tracking the
  +2.3% spec-volume scene variance between phases. The theoretical byte
  savings (250 → ~28 B/entry) sit below the noise floor: the compact
  journal was already at the per-call cost floor, the eliminated B×N scan
  was cheaper than estimated, and the partition build runs on main.
  **DECISION: the ring journal is REMOVED; the compact snapshot is DEFERRED
  (kept behind EFPATCH_P1_FAST=1 / /p1 fast, default OFF); the production
  baseline is PLAIN P1 MT = the FULL-snapshot spec journal.** The verified
  numbers: compact vs full snapshot = −3.3% frame (first 3-phase demo:
  3.257 → 3.148, median 3.270 → 3.005 — real but small); ring vs compact =
  ~0%. `[P1-AUTO]` returns to the 2-phase seq↔MT rotation (the MTF phase
  is gone; the analyzer still understands MTF stamps from old logs). The
  transcribed setters + SpecCompactCtx/draw_row_span_compact remain
  exported (documented transcriptions; the derivation machinery behind
  [SPEC-VERIFY]). Re-evaluate both optimizations only if a future profile
  shows the spec journal re-growing past ~0.7 ms/frame.
  **NEXT MEASUREMENT: live scroll-heavy session on the baseline** — the
  demo cannot provide it (0.0 tile-cache churn): P2 terrain-recomposition
  data, `stage5 reg` under real node churn (the §5.6 defer triggers), and
  the stage-8 baseline in scroll-heavy scenes.
  **SCROLL-HEAVY MEASUREMENT (2026-12-14 ~01:32, baseline P1 MT, 100
  phase-stamped windows / ~11.5K frames, live scrolling @1x):** drawn frame
  seq 4.00 → MT 2.75 ms (**−31%**), fps 108 → 126 (**+17%**), worst
  window 7.28 → 4.40 ms. The P1 win carries fully to scrolling: stage-8
  seq 1.91 ms/frame (spr 1.16 @ 4.9 µs/call + spec 0.74 @ 0.19 µs) →
  MT 0.72 ms (journal 0.22 + band replay 0.51) = **−62%**.
  **P2 TERRAIN DATA (first real measurement):** scrolling runs ~124
  draw_tile recompositions+blits per frame = **0.34–0.38 ms/frame total**
  (recomposition ≈ 0.19 + surface blit ≈ 0.19), i.e. ~10% of vft — the
  §5.2 "second-largest cost while scrolling" estimate was optimistic for
  this scene. P2 stays available but is NOT the next-biggest win; the
  demo's zero-churn limitation is now closed with data.
  **stage5 reg under scroll churn: 0.35 (SEQ windows) → 0.57 ms (MT
  windows, 23% of vft — the #2 vft item)**, with span shape (mask adds)
  +59% in the MT windows — real churn grows it toward the §5.6 trigger
  (~1 ms) but does not cross it yet. The §5.6 DEFER stands; re-check on
  late-game node-dense scenes.
  **Post-P1 MT frame profile (scroll scene, vft ≈ 2.49 ms):** flat —
  stage8 0.72, stage5 0.57, ol_capture 0.31, draw_tile 0.34, compose 0.28,
  stage4 0.10, walk residual small. No single item dominates any more;
  remaining stage-8 squeezing is exhausted at this scene density, and the
  rest is spread thin across serial engine stages (each documented as
  rejected/deferred in §5.4–5.6). **Stage-8 campaign: COMPLETE** —
  validated (SVER/GDIV/AB at zero) and measured (−48% demo, −31% scroll,
  −62% stage-8 internal) on the shipped baseline (ctx+opt, full-snapshot
  journal).
  **0.5x ZOOM MEASUREMENT (2026-12-14 ~01:38, baseline P1 MT, ~123+53
  windows / ~4.3K frames, scroll @0.5x — weighted per-frame values):**
  the 0.5x render (supersampled surface, 4x map area) is a different
  world: drawn seq ≈ 21.6 ms → MT ≈ 17.5 ms (**−19% weighted**), fps
  33.5 → 35.9 (**+7% only — frame-bound**, wall ≈ 28 ms incl. the zoom
  minify present ~2.4 ms). Stage-8 at 0.5x volume: **spec ~38.6K
  draws/frame** (3× the 1x demo), stage8 SEQ 11.13 ms (spr 4.95 + spec
  6.18) → MT 6.20 ms (spec journal 3.29 + band replay 2.86) = **−44%**
  — P1 holds at 0.5x volume. THREE TRIGGERED FINDINGS:
  1. **stage5 reg CROSSED the §5.6 re-evaluation trigger**: 2.06 ms (SEQ)
     / **3.31 ms (MT)** — and the §5.6 SPLIT INVERTED: span shape (mask
     adds) = 2.49 ms INSIDE the bracket, so the compare loops are only
     ~0.8 ms while the MASK BUILD dominates. The §5.6 design (parallel
     compares + serial build) would capture only ~0.15 ms; the real win
     requires parallelizing the mask BUILD itself — the per-row span
     chains are row-disjoint (the same argument as the blitter bands),
     leaving the VSpan node-pool allocation as the shared resource (atomic
     free-list or per-worker arenas + serial merge). Bigger design, much
     bigger prize at 0.5x (stage5 3.31 → est. ~1 ms).
  2. **compose = 1.45 ms in MT windows** — the huge mask + 4x area makes
     the P3-rejected stage material at 0.5x; the rejection stands
     (structural TDrawArea::Lock race) but its cost is now documented at
     this zoom.
  3. **spec volume 38.6K draws/frame** means the DEFERRED spec-journal
     optimizations scale here: the compact snapshot (−3.3% frame at ~12K
     draws) plausibly reaches ~−1 ms at 0.5x — re-test with
     EFPATCH_P1_FAST=1 before dismissing it at high zoom.
  Also: the zoom minify present (~2.4 ms at 0.5x, already multi-threaded)
  is now a top-5 frame item outside the world render — a candidate only if
  the frame-bound ceiling needs breaking further.
  **[SPEC-VERIFY] RESULT (2026-12-14): 300 spec draws, 0 px-diffs** — the
  ring derivation (ring header + node-arg derivation + transcribed colour
  setters) is bit-exact against the engine's spec dispatch across a full
  real-draw sample. This also retroactively covers the naked thunk (a
  garbled EDI forward — e.g. the two argument-push bugs caught in review
  before any run — produces instant massive SVER diffs on vanilla frames,
  since the thunk executes on every spec draw regardless of P1 state).
  **[P1-FAST] APPLIED AS DEFAULT (2026-12-14, after the 0.5x volume
  measurement): production P1 MT = the COMPACT spec snapshot** (verified
  −0.89 ms/frame / −5.3% vs full-snapshot at ~57K draws/frame; −3.3% at
  ~12K). The full-snapshot path remains as the A/B baseline behind
  `EFPATCH_P1_FAST=0` / `/p1 fast off`; the ring journal stays removed
  (measured neutral). `[P1-AUTO]` returns to the 2-phase seq↔MT rotation
  for baseline sessions; the 3-phase seq/MT/MTF rotation and the
  analyzer's MTF support remain for explicit fast-vs-base A/Bs (the
  compact gain scales with spec volume — run it at 0.5x).
  **SESSION RECORD (2026-12-14, ~00:30–01:50):** defaults applied
  (ctx + impl opt; P1 baseline = full-snapshot journal); [P1-RING] ring
  journaling implemented, measured NEUTRAL vs the compact snapshot in the
  0.5x 3-phase demo (2.960 vs 2.938 ms), and REMOVED; two thunk
  argument-forwarding bugs caught in review before any run (push-offset
  walk + node push position); [SPEC-VERIFY] added and clean (300 draws /
  0 px-diffs); [P1-FAST] compact re-measured AT VOLUME and applied as the
  production default (−0.89 ms/frame / −5.3% at ~57K spec draws/frame on
  0.5x); 1x scroll + 0.5x scroll measurements recorded above (P2 terrain
  data, stage5 trigger CROSSED at 0.5x with the split inverted — mask
  adds dominate, see §5.6); span shape + compose explained and ranked as
  the largest remaining cluster (~3.9 ms at 0.5x MT windows) - next
  session: the compose re-implementation (§5.3 retry design).
  **SESSION RECORD (2026-12-14, compose retry):** [P3-RETRY] implemented
  per §5.3 as designed - `cheatdll/compose.cpp/.h`; the transcription is
  instruction-exact against the listing with two facts the design had not
  pinned down: (1) src_rect at the compose call site is
  `&save_area1->ClipRect` (+0x28) and the span chains are indexed by the
  SOURCE row (lockstep rows), (2) the row bases come from the two areas'
  CurDisplayOffsets (+0xC0) - Bits/Pitch are never read, which makes the
  "capture geometry once" step argument-only (no view reads) and the
  vanilla Lock guard provably skippable (draw_view 0xA holds the render
  lock across vft, 0x0060C001; nested Lock is a Bits-already-set no-op).
  Routing: RT_PtrSpanCopy -> compose::run under spritereplay::mt_ready()
  (so [P1-AUTO] phases pick vanilla/MT compose automatically); the old
  P3 EFPATCH_COMPOSE_MT opt-in code removed, the env name reused as the
  kill switch (=0 forces vanilla). [COMPOSE-VERIFY] gate added (GDIV
  pattern, env EFPATCH_COMPOSE_VERIFY=1 or /compose verify, 120 arms,
  gb-compose.log): snapshot -> vanilla compose -> unwind -> own BANDED
  copy -> full-row diff, so one gate covers transcription + band math +
  unmasked-overwrite; run it at 1x and 0.5x before trusting MT frames,
  then the regular frame A/B on top. [P4-SPLIT] the §5.6 stage5
  compare-vs-maskadd counters landed WITHOUT the flow-redirect detour:
  the region's six mask-add call sites (2x AddSpan fills, 2x
  AddShape_Align, 2x Add_GDI_Clip_Mask) are setHookCall retargets into
  B_Stage5MaskAdd; the report derives "s5 compare = stage5 reg - s5
  maskadd" (see §5.6 note). Gates run this session: build green
  (Release|Win32); [COMPOSE-VERIFY], frame A/B and the 1x/0.5x visual +
  perf runs are the next live-session steps (procedure in §5.3).
  **SESSION RECORD (2026-12-14, stage5 campaign):** [P4] implemented per
  the §5.6 design above - `cheatdll/clipmask.cpp/.h`, the project's first
  flow-redirect detour (E9 at 0x0060EFF3 -> naked thunk -> 0x0060F1EF,
  register contract: eax/ecx/edx dead, ebx dead-out, esi/edi reloaded
  from [esp+C8]/[esp+CC], ebp = view preserved + passed explicitly).
  Design decisions locked by ground truth: the parallel unit of the mask
  BUILD is AddShape_Align's per-ROW body (not the y-line); the compare
  marks are line-local + idempotent; the per-row chains are canonical
  union sets so the apply is order-independent; band-local node arenas
  replace the shared TSpan_Node_List (ResetAll semantics, zones persist).
  GDI adds stay serial through the original function (rare; keeps the
  line-Bresenham transcription out). Two transcription catches worth
  remembering: the tail patch bytes are 8B 9D (mov ebx,[ebp+90h]) - the
  .lst text is ambiguous between 9D/9E and only the raw-image check
  caught it - and the two "duplicate-gap" returns in AddSpan
  (0x00547A6E / 0x00547B4C) are dead branches the compiler kept.
  Instrumentation: s5 phase1/apply/gdi rows + the maskadd bucket
  continuity (MT windows = exact split, serial windows = upper bound),
  the >50 ms anchor clamp + RT_Vft anchor invalidation (the §8 open
  item), [CM-AUTO] rotation + `p1_phase_report.ps1 -Group cm`, and
  /clipmask on|off|auto|verify|stats. Build green (Release|Win32), deployed
  via the Release symlink. **FIRST LIVE SESSION: VERIFY FAILED with a
  textbook signature - 60/60 frames diffing "interval count own N / van
  N-1" at recurring rows + three "interval value own ~940 / van ~472" -
  i.e. a mis-ordered per-row chain. Root cause: band_add_span's
  middle-insert case inserted the new span AFTER the located node; the
  listing (0x00547B91) inserts BEFORE it (new->Next = node; new->Prev =
  node->Prev; node->Prev = new; new->Prev->Next = new - the new span is
  LEFT of the located node by construction, so insert-after breaks the
  sorted-chain invariant and every later walk/merge/LeftMost-update on
  that row lands in the wrong place). One-line class of bug, whole-mask
  corruption: exactly the "visually massively broken" the compose's clip
  then amplified. FIXED + the unreachable `else` in the merge path aligned
  with vanilla's guard (0x00547BDF returns WITHOUT extending when
  node->Next == 0). Module renamed stage5.* -> clipmask.* (files,
  namespace, env EFPATCH_CLIPMASK_*, chat /clipmask + /cm alias, log
  gb-clipmask.log, rows cm phase1/apply/gdi, stamp "[RT]   cm phase:",
  analyzer -Group cm; the legacy B_Stage5Region/B_Stage5MaskAdd rows and
  the six dormant RT_S5* hook names stay - they pre-date the module and
  keep log history continuous). Re-verify from gate (a).
  NEXT LIVE STEPS in order: (a) /clipmask verify at
  1x (serial ground truth, expect 0 diffs/60 frames), (b) /clipmask on + the
  same at 0.5x (MT ground truth - band AddSpan + arenas), (c) /p1 ab1
  frame A/B, (d) [CM-AUTO] perf at 0.5x heavy scene + the worker sweep
  with -Stage "cm".
  **GATE RESULT (2026-12-15): [CM-VERIFY] PASSED - two arms (two game
  starts), 60 frames each, 0 diff frames.** The second arm ran with
  /clipmask on: the timing log's MT windows show the region internally
  consistent under MT - e.g. stage5 reg 334.8 us/frame = cm phase1 22.3 +
  cm apply 297.0 + cm gdi ~14.8 (+ dispatch residual), s5 maskadd bucket =
  apply+gdi exactly, ~18K span rows/frame, GDI adds ~78/frame (~4.8K/63) -
  confirming GDI items are rare and the serial-tail design is right.
  MT shipped as the DEFAULT (the documented precondition - mask A/B gates
  pass - is met); /clipmask off or EFPATCH_CLIPMASK_MT=0 is the kill
  switch. REMAINING GATES: (c) /p1 ab1 frame A/B, (d) perf - [CM-AUTO]
  rotation (no stamps exist yet; the session ran the gate fixed-on) and
  the worker sweep with -Stage "cm" at 0.5x heavy scene (the target is
  the apply share: 297-313 us/frame under MT at this scene).
  **[CM-AUTO] PERF SESSION (2026-12-15, 1516 stamped windows / ~170K
  frames, P1 fixed MTF): NEGATIVE RESULT - the MT path is a measured net
  loss at this scene; default flipped back OFF.** Scene ramps 1.3 -> 3.5
  ms frames through the log (battle buildup). Statistics: analytic SE for
  means, bootstrap SE (1500 resamples) for medians, paired gate-flip
  estimator (151 flips whole log) as the scene-controlled check.
  WHOLE LOG: stage5 reg ON 0.379+-0.008 vs OFF 0.199+-0.005 ms/frame
  (diff +0.180+-0.009, z=19.3); frame draw ON 2.817+-0.042 vs OFF
  2.477+-0.036 (+0.340+-0.056, z=6.1); fps ON 109.7+-1.4 vs OFF
  114.3+-1.3 (-4.6+-1.9, z=-2.4). LATE section (last 30% of the log,
  frame 2.9-3.5 ms, 455 w): reg ON 0.478+-0.014 vs OFF 0.238+-0.009
  (+0.240+-0.017, z=14.3); frame +0.542+-0.091 (z=5.9); fps -5.3+-1.3
  (z=-4.1) - the loss GROWS with scene density, it does not amortize.
  EARLY (frame 1.3-2.4 ms): frame +0.068+-0.057 (z=1.2, ns) - a wash.
  PAIRED FLIPS agree (WHOLE, 151 flips): stage5 reg net -0.142+-0.011
  (z=-12.4), frame draw -0.210+-0.053 (z=-3.9), fps -2.4+-1.2 (z=2.0).
  The loss is concentrated in the apply: cm apply 0.347+-0.008 ms/frame
  vs the serial apply ~0.162 (span shape row) = 2.1x - while cm phase1
  (compares) 0.027 matches the serial compares (~0.037). Since the masks
  are proven identical and the per-row span sequences are order-identical
  (bands partition lines in order + stable counting sort), the loss is
  pure overhead/imbalance: (1) phase-3 bands partition equal ROW counts
  but spans/row are heavily skewed (unit clusters) - the join waits for
  the densest band; (2) two fork/joins per frame (wake + join latency);
  (3) cm apply conflates phase 2 (expand+sort) with phase 3 - a bucket
  split is needed to attribute. NEXT: (1) split cm apply into expand vs
  bands buckets; (2) partition bands by equal SPAN COUNT (prefix over
  g_rowoff - still contiguous rows, disjointness preserved); (3) re-test
  here AND at the 0.5x heavy scene (reg 3.31 ms - the regime where fixed
  overheads amortize; that is the 5.6 target). Mask correctness stands
  (verify gates green); only the performance case is unproven.
  **LIVE FIX (zoom crash, two iterations):** the first manual run crashed
  in compose_band_fn when zooming - `n` unaligned garbage. Iteration 1
  bounded the walk by the mask's [Min_Line..Max_Line] (AddSpan/
  SetSpanRegions contract; manager stashed from RT_MergeAlign) - did NOT
  fix it and no clamps fired. Iteration 2 found the real cause: the
  skipped vanilla `TDrawArea::Lock(dest)`. At 1x it is a no-op
  (render_area locked by draw_view), but the zoom ALT surface sits
  UNLOCKED during the render frame (Unlock clears Bits after every
  present, 0x00472B47), so vanilla's Lock really locks + SetAccessOffsets
  rebuilds CurDisplayOffsets when the surface moved (0x00472B00). Without
  it the bands copied through the stale row table of a re-created surface,
  smashing freed heap incl. the mask node pool - "valid pointer, garbage
  contents" nodes. The lock now runs ONCE on the main thread inside
  capture (before tables are read / fork); failed lock refuses MT ->
  vanilla early-out, exactly vanilla. The region bound stays as
  engine-contract hardening (skipping NULL-chain rows is byte-identical;
  clamps counted + logged). **idb_types.h RECHECK (retraction):** the
  earlier "TSpan_List_Manager layout is wrong" claim was a truncated-grep
  error - TSpan_Node_List is a 15-field zone allocator (0x3C bytes), idb's
  Line_Head_Ptrs IS at +0x3C and the whole struct verifies field-by-field
  against AddSpan/SetSpanRegions/ResetAll/ctor; compose.cpp now uses the
  typed idb fields (VSpan_Node included). The reinterpret_cast itself was
  always layout-faithful.
  **[P1-AUTO] FULL-DEMO MEASUREMENT (2026-12-13 ~21:19, 1630 windows /
  149,874 frames, whole replayed demo):** interleaved SEQ/MT windows
  (842/788) across diverse scenes. Whole-demo: drawn frame avg 6.18 →
  3.31 ms (**−46%**), real fps 82 → 103 (**+26%**, the loop is
  present-capped so part of the draw savings becomes headroom). Heavy
  late-demo section (last 700 windows): drawn 8.30 → 4.20 ms, fps 51 → 72
  (**+41%**); worst-window draw 13.66 → 6.51 ms (hitch profile halved).
  Stage-8 whole-demo: SEQ 2.79 ms/frame (spr 1.57 + spec 1.21 + gdi 0.01;
  ~59% of vft) → MT 1.17 ms (journal 0.56 + band replay 0.61) = −58%.
  Per-frame volume in the demo: ~830 sprite draws, ~9000 spec draws, ~98
  GDI nodes per frame. **Reconciliation with the original analysis:**
  stage-8-dominates CONFIRMED and delivered; P3 compose rejection STANDS
  (compose 0.20 ms/frame — never a factor); **§5.4's "occlusion compare =
  small cost" is now WRONG — `stage5 reg` (the futur-vs-prior occlusion
  compares + master-mask region) is the #2 vft item at ~0.5 ms/frame
  lifetime** (74.8 s over the demo) — a candidate for re-evaluation (the
  per-Y-line compare loops may parallelize; the shared master-mask
  building stays serial). Other newly-quantified serial items:
  ol_capture ~0.43 ms/frame (2660 object captures/frame — the rejected
  parallel-tile-walk still looks correctly rejected), particles
  ~0.11 ms/frame, pick block ~0.12 ms/frame. **P2 (terrain
  recomposition) has NO demo data**: the replay runs 0.0 tile-cache
  creates/recompositions per frame — the terrain path needs live
  scrolling play to measure. Spec journal remains the largest MT-mode
  stage-8 line (0.53 ms/frame at ~9000 entries/frame) — the compact
  spec snapshot (~0.25 ms) + per-band pre-partitioned lists (~0.15 ms)
  are the next stage-8 candidates when wanted.
* The hand-crafted mirror cases (2/3) additionally expose an **ASM-side,
  heap-layout-dependent wild write**: with certain malloc layouts the ASM
  writes fog-masked bytes from *adjacent heap* (UTF-16 string fragments)
  into unrelated surface-row allocations, or trips the mirror fast 0x2E
  int3 (0x652AAA), or (most layouts) does nothing visible. The ctx is
  provably clean in the same runs — its pixels equal the untouched pattern
  at every diff. Mechanism: the mirror fast path selects its pixel-lane
  handlers by `dst & 3 | count parity | fog`; the alignment class of a row
  block varies with heap layout, and at least one original lane handler
  mis-writes for a specific class. Not a transcription error; see §7.7
  (specimen 5). This also resolves the earlier "mirror geometry" question:
  the ctx header decode (start = x + w2, end = x_end − w1, dst descending,
  src[0] on the rightmost pixel) matches the listing (0x652742, 0x652799,
  0x652800) byte-for-byte — verified by dumpA against a hand-traced row.
* Historical note: an earlier corpus run reported "30 failures". Those
  were *not* corpus divergences — the synthetic BUG-1 specimens ran first
  in the same process and the ASM's wild writes silently corrupted the
  in-memory corpus blobs before the corpus cases executed. Run corpus-only
  (`SLPDIFF_SYNTH=0`) for clean numbers.
* Harness ergonomics added this round: sweep-level `__try` so unguarded
  ASM heap corruption degrades to a logged abort + summary instead of a
  silent process death (writes that hit the SEH chain itself still kill),
  live interpreter state logged at ASM fault time (row counter, stream/dst
  pointers, return dispatch, clipped-interpreter slots), active span table
  printed in case dumps, and the removed leftover TRACE block in
  RunScenario.

### 7.7 Original memory-safety bugs in the SLP blitter (enumerated)

All verified against the listing and by differential-harness experiments;
the ctx transcribes the *intent* and the bounds guard (§7.6, `BlitContext::
bounds_guard`, env `EFPATCH_SLPBLIT_GUARD`, `/slpblit guard on|off`) clamps
the rest. Guard OFF is bit-faithful to the original including these bugs
(default); ON is graceful and output-identical on valid data. Band-parallel
workers must always run guarded.

1. **Clipped 0x0E/0x1E corrupt the destination base (forward and mirror).**
   In both clipped interpreters the loop head keeps `edi` as a
   stream-relative *offset* (`sub edi, ds:dword_7A4020` per command) while
   `dword_7A4054` holds the dst *pointer*. The extended handlers jump
   straight back to the loop head with the offset still in `edi`, which the
   head then stores into the pointer variable:
   forward `0x0E` = `slp_draw_extended_commands[0]` = the loop head itself;
   forward `0x1E` = 0x652300 (`call sub_653100; add edi, ecx; jmp
   slp_command_0x0E`); mirror roles swap — `0x0E` = loc_653060
   (`call sub_653100; sub edi, ecx; jmp loc_652BA0`) and `0x1E` =
   off_650580[1] = the mirror loop head itself. The *fast* handlers
   (0x652640 forward, loc_652A80 mirror) are correct (pointer-based).
   Consequences from the first trigger onward in the row: (a) subsequent
   draws compare garbage run bounds against the span and take the skip-rest
   path — the rest of the row silently draws nothing (vanilla-visible on
   any valid sprite with 0x0E/0x1E rendered clipped, e.g. behind fog);
   (b) if garbage passes the span test, the left-clip computes
   `span_left − garbage_edi (~+2GB)` and `add esi, eax` throws esi
   megabytes past the stream; (c) dst writes through the garbage base land
   outside the surface row (heap corruption, C0000005 reproduced). The ctx
   keeps the transcribed intent (advance by the skip extent, keep drawing).
   **Prevalence: zero in shipped data** — a stream analyzer over the 73-file
   slpcorpus (tests/slpdiff/analyze_bug1.ps1; 2542 frames, 131,050 rows,
   130,567 drawn rows) found **no mid-row 0x0E/0x1E at all** and 100% exact
   per-row extent coverage, no stream overruns, no unterminated rows. The
   bug is latent for the shipped interfac/terrain/graphics archives and
   fires only on data that carries the long-skip commands (custom/EP art).
2. **No destination bounds anywhere.** Neither interpreter clamps writes to
   the surface row; command counts are trusted and the mirror walk descends
   from `row_base + (x_end − w1)`, so a cleanly-decoding stream with a run
   past the row extent writes into the previous heap block (reproduced: a
   single mis-decoded draw-45 corrupted the heap and crashed the process at
   the next allocation). The guard clamps every write to
   `[row_base + Min_Span_Px, row_base + Max_Span_Px]`.
3. **The stream walk has no end bound.** Rows terminate only on 0x0F; a
   desynced (BUG 1/2) or malformed stream is walked into adjacent heap,
   decoding arbitrary bytes as commands (12-bit counts up to 4095, int3
   traps, wild pixel data). Reproduced: fault at 0x651E4E (`mov al,[esi]`).
   The guard bounds each row's walk at the next row's stream offset (last
   row: `8*width + 64` slack), clamping copy/xform counts only — fills and
   xlate carry no stream data, and clamping their counts would break valid
   fills near a row end.
4. **The spec-pass pair walkers stop only on their sentinels** (negative
   left for the find walks, the 0x4C4B400 marker for the fill walks); a
   Shape_Clip_Mask missing its marker walks the fill into adjacent heap.
   Not guarded — the real mask format always carries the marker.
5. **Mirror fast-path lane-handler specimen (heap-layout dependent).** The
   mirror fast draws/fills/xlates dispatch through per-lane tables
   (off_650600/off_650A00/off_650E00/off_651200) indexed by
   `dst&3 | count parity | fog byte`. For at least one alignment class an
   original lane handler mis-writes: observed as fog-masked copies of
   *adjacent heap bytes* (UTF-16 string fragments) landing in unrelated
   surface-row allocations, and as the mirror fast 0x2E int3 (0x652AAA,
   its 0x3E twin at 0x652AEA) tripping instead. Which behaviour appears
   varies per process (malloc alignment of the row blocks); hand-crafted
   mirror cases 2/3 of the harness provoke it in some layouts, the real
   corpus never shows visible damage. Additionally the mirror fast 0x8E
   entry (off_6505C0[8] = byte_652B20) executes a bare 0xCC as an int3,
   and the mirror clipped 0x2E/0x3E handlers (loc_653080/loc_6530A0) end
   `jmp loc_652800` — entering the *fast* interpreter with the offset in
   the pointer register (the divergence documented in slpblit.cpp; latent,
   never present in real streams).

## 8. Game update cycle - frame skeleton and parallelization survey (2026-12-14)

The question: rendering is not the only per-frame work - can any ENTIRE
system be parallelized? Evidence: the engine's own profiler
(`RGE_Base_Game::add_to_timing`, 12 call sites, ids mapped below) plus new
entry hooks on the main-loop iteration and the paint orchestrator.

**Frame skeleton (listing-verified):**
```
TRIBE_Game::handle_idle              0x005EF300  [NEW B_GameIdle = iteration wall]
  message pump / timing / dispatch               (residual)
  TRIBE_Screen_Game__handle_game_update 0x004F8290  [engine id 1]
    giant game-state switch: command processing, sim advance,
    RGE_Game_World__update (id 14, ~0 booked), OOS checks, sounds,
    message panel, win/lose flow - called from TRIBE_Game__handle_idle
    0x005EFAD7 (single call site)
  TRIBE_Screen_Game__handle_paint       0x004F7E60  [NEW B_ScreenPaint]
    screen draws -> RGE_Main_View::draw 0x00618DC0 [engine id 6 = the whole
    body: world view draw (RGE_View::draw 0x0060B590) OR clear path;
    engine id 12 = the empty segment after] + minimap
    (RGE_Diamond_Map_View__draw, id 7) + panels
```
add_to_timing category map (call sites verified): 1 =
Screen_Game::handle_game_update; 6 = Main_View::draw body MINUS the sprite
segments; 7 = Diamond_Map_View::draw (minimap); 11 (4 sites in
RGE_Sprite::draw/do_draw) = sprite-draw segments; 12 = the id-11 sprite
segment delta inside Main_View::draw (accum(11) across the body - NOT
"the empty segment after" as first guessed); 13 =
Main_View::handle_mouse_up; 14 = Game_World::update; 15/16 = never booked
(reserved); 17 = vft pick segment; 21 = misc panels paint sum. Plus
DIRECT timings[] bookings in the WM_PAINT handler
(RGE_Base_Game::handle_paint 0x429830): 2 = the panel-tree paint
(getTop()->handle_paint = our B_ScreenPaint), 3 = the present
(TDrawSystem::Paint + ValidateRect), 5 = check_paint, 8 = mouse
erase/draw, 10 = sound play_list. calc_timings (every ~1 s from
handle_paint) then derives 0 = the window wall, 4 = the residual (window
wall minus booked total), 9 = timings[2] - id 6 - id 7.

**Measured (ab1-session engine timers, 1x):** id 1 (game update)
~2.2-2.4 ms/frame; id 6 (Main_View::draw body) = the draw itself (the
world render already measured 2.4-3.0 with our instrumentation; ab1
inflated it ~2x); id 21 (paint orchestration) ~0.05-0.15 ms; ids 7/12/14
~0. The NEW `frame phases:` report line decomposes each window:
`idle = paint + game-update + residual` - the residual (message pump,
present, misc) was previously the unaccounted ~4-8 ms of the period.

**Parallelization survey - entire systems:**

1. **The simulation (inside handle_game_update): NOT parallelizable.**
   Deterministic sequential state machine; MP desync (out_of_sync checks
   live in this very function) makes any sim-internal parallelization an
   OOS hazard. Its ~2.2 ms/frame at 1x is the price of the architecture.
2. **Update-vs-render pipelining: the only large structural candidate**
   (draw frame N while updating N+1 would overlap ~2.4 + ~2.2 ms), but
   Genie renders LIVE sim state through raw object pointers - no
   snapshot, no transaction boundary. Overlapping requires a
   render-state snapshot or double-buffered world, a rewrite-class
   change. Not an incremental project.
3. **The paint path: its parallelizable share is already taken** (stage-8
   band replay + compose bands). Remaining serial paint items are
   documented and smaller (spec journal, mask build, walk-coupled
   particles). UPDATE 2026-12-14: the mask build is now the stage5 MT
   path (§5.6 — the flow-redirect detour shipped); the remaining serial
   items are the spec journal (deferred, re-test at 0.5x) and the
   walk-coupled particles (§6.2).
4. **Sound**: BASS mixes on its own thread. **Network**: separate path.
   Neither is loop-serial work.
5. **The residual** (pump/present/misc): unknown until a session runs
   with the new `frame phases:` line. If it is present-wait or deliberate
   pacing, there is nothing to parallelize; if it is real work, it gets
   decomposed then.

Verdict: no entire system is sitting idle waiting for a thread. The
engine frame is a strictly ordered update -> paint pipeline whose
parallelizable share (the sprite blitting) has already been extracted;
what remains serial is either determinism-bound (the sim) or
composition-order-bound (paint layering). The next quantified step is a
session with the new frame-phases line to size the residual.

**PAINT DISPATCH INSTRUMENTED (2026-12-16, B_WmPaint/B_Present + the
paint-split line): first session measured (26 windows, P1 seq, mid-weight
scene ~2.9 ms view draws).** Verified dispatch chain: handle_paint
(B_ScreenPaint) runs INSIDE the WM_PAINT handler
(RGE_Base_Game::handle_paint 0x429830), which the game-update tail
dispatches synchronously (draw_window = UpdateWindow when
main_view->need_redraw). MEAN +- SE per frame:
  present (B_Present = timings[3])   2.938 +- 0.026 ms  (median 2.907)
  screen paint (B_ScreenPaint)       3.418 +- 0.141
  wm paint wall (B_WmPaint)          6.325 +- 0.121
  wm - screen - present              -0.049 +- 0.090  -> surroundings
  (check_paint + GetBltStatus spin + sound + mouse) are ~0 this session -
  no blit-wait storm.
  paint interior: main-view 2.981 +- 0.103 (the world render), map
  0.044 +- 0.004, misc panels 0.117 +- 0.012, screen-self+orch
  0.267 +- 0.080 - the minimap/panels are CONFIRMED small (the earlier
  0.544 ms paint-minus-framedraw attribution was wrong; the real body is
  the world render itself).
  frame budget: idle 9.06 +- 0.43 = paint 3.42 + game-update 2.00 +
  residual 3.64 +- 0.32.
**THE PRESENT IS A TOP-TIER BLOCK: ~2.9 ms/frame of DDraw Blt
(backbuffer -> primary, DDBLT_WAIT) - equal to the entire world render
(2.93 +- 0.10 ms/view draw) and larger than the sim update (2.0).** It
reads ONLY the finished backbuffer - no sim-state dependency - so the
async-offload design needs no snapshot: kick present(N) on a worker after
ValidateRect, fence at the START of frame N+1's world render (the only
backbuffer writer). The overlap window (game-update + residual before the
next render, ~5.6 ms) exceeds the present (2.9), so the fence join would
be free -> up to ~2.9 ms/frame wall saving IF the frame loop is
present-capped. Caveats: DDBLT_WAIT on a worker thread still contends for
the blitter queue (the engine's own GetBltStatus spin anticipates this),
and the zoom path already bypasses this present via the D3D11 renderer's
own threaded present. Next step if pursued: implement the fence +
worker-present behind a kill switch, A/B with the frame loop uncapped.
**IMPLEMENTED (2026-12-16, second iteration after the crash + design
review): NUDGE-ALWAYS.** The first iteration kicked async only for the
handle_paint tail site and ran the other ten callers synchronously -
that dual-thread Blt issuance crashed (see above). Final mechanics:
EVERY TDrawSystem::Paint call is a NUDGE - copy the rect BY VALUE into
the shared slot (callers pass stack addresses that dangle; null flag =
full surface), mark queued, signal the dedicated present thread, return.
The worker executes blits sequentially, reading the backbuffer at
execution time - so nudges arriving while queued are coalesced
content-correctly (the pending blit captures whatever the backbuffer
holds at execution, including any writes after the coalesced nudge).
[CORRECTED 2026-12-19: "content-correct" is stronger than modeled - see
the TEARING MODEL CORRECTED entry below: ddraw Lock/Blt exclusion
serializes every blit against frame writes; presents are complete
frames, substitution not tearing.]
FENCE: RT_WmPaint entry drains queued before the handler writes the
surface (covers world render + panels + minimap + mouse draw); the
mouse trio JOINS at its own wrappers before the cursor Blts (no skip,
no save_area/erase_mouse desync; the join can block up to the remaining
blit time - bounded ~3 ms). Paint never executes on the main thread in
async mode - the blit-issuing thread is unique. Toggle: chat
/present on|off|stats + EFPATCH_PRESENT_ASYNC, default OFF; disabling
drains before the flag flips. init note: Paint self-guards on null
surfaces, so worker execution during setup_graphics_system is identical
to main execution - no init special case needed (the earlier
"arm on first WM_PAINT" idea was dropped as convoluted).
**A/B AUTOMATED:** [PRESENT-AUTO] - chat /present auto N arms the
rotation: the async gate flips ON/OFF every N rendertiming windows
(frame-aligned at the boundary), each completed window is stamped
"[RT]   present phase: on|off", and p1_phase_report.ps1 -Group present
aggregates the two populations. Keep /p1 auto + ab, /compose auto,
/cm auto and the pool sweep OFF while running it.
**FENCE-WAIT METRIC:** B_PresentFence ("present wait" row) logs the
main-thread stall inside join_present() - the time the handler entry
(mouse blits) blocks waiting for the worker's blit to complete. This is
the direct cost the async design trades against the ~2.9 ms off-thread
blit: async is a net win only if fence-wait + residual races stay well
under the off-thread blit wall. 0 calls when async is off.
**FENCE LIVENESS HARDENED (2026-12-16, the "present on can deadlock"
report):** the fence's wait was INFINITE and the worker's payload is the
engine's own PrimarySurface->Blt(backbuffer, DDBLT_WAIT) (decompile
0x471CB0: one Blt + GetClientRect/ClientToScreen, no locks, no
SendMessage) - and DDBLT_WAIT has NO timeout. A windowed primary blit
blocks for an unbounded time when the window is occluded/minimized (DWM
stops composing the present queue), on display-mode changes, or on a
driver stall - and the fence then hung the main thread indefinitely (the
handler-entry fence fires every frame, the mouse trio on every move).
Not an ABBA cycle in the handshake (the kick/done protocol is sound; no
lost wakeups are constructible) - an unbounded wait amplifying any
worker-side stall. FIX, mirroring the engine's own precedent
(mouse_blit_sync GetBltStatus spin in handler 0x429830: capped 100 ms,
then gives up): (1) the fence waits BOUNDED (100 ms) - past the cap it
DISOWNS the pending blit (worker still completes or errors on its own),
counts the event, and proceeds - one frame of content race beats a frozen
game; (2) three fences giving up in a row = permanent worker stall ->
async AUTO-DISABLES (vanilla inline present, full speed; /present on
re-arms; skipped while /present auto is armed so A/B phases stay clean);
(3) handshake hardened while auditing: the worker now CLAIMS a kick
(in-flight=1 before queued=0) and drops in-flight BEFORE the final
SetEvent(done) - the old single-flag handshake let blit N's completion
clear the flag nudge N+1 had set, so a fence landing between the claim
and blit N+1's completion proceeded MID-BLT (torn-frame window). The
fence condition is (queued || in-flight); RT_WmPaint no longer force-
clears in-flight (worker-owned). Evidence surfaces: "present fence:" row
gains in-flight + giveups, /present stats gains both, and the bounded
log lines "[RT] present fence GAVE UP ..." / "present async
AUTO-DISABLED ..." (first 8) document any stall class seen in the wild.
Fence walls still land in B_PresentFence - a give-up reads as a ~100 ms
max in the row.
**SESSION RECORD (2026-12-15/16, present-async arc complete):** three
stack-corruption bugs found and fixed en route (the HookRow pairing
cross-wire, the kMousePtrErase stolen 4 < 5-byte jmp overrun, the loose
kick condition catching panel set_focus presents) - each visible in the
debugger as caller-frame corruption, each fixed with a listing-verified
invariant (index-paired single table, stolen >= 5 guard, call-site-exact
retaddr kick). Redesigned to nudge-always per design review. A/B verdict:
+31.9 +- 2.2 fps (z = 14.8), handler wall -3.23 +- 0.06 ms, fence stall
1.242 +- 0.016 ms - DEFAULT ON. OPEN THREAD handed to the next session:
stutters ~every second near session end (late-game scene). LEADING
HYPOTHESIS: the per-second REPORT WRITE - rendertiming's Report() fires
from RT_ViewDraw once per g_reportInterval (~1000 ms) INSIDE THE WORLD
RENDER on the main thread, and Log() opens/writes/closes the log file PER
LINE (~50 CreateFileA/WriteFile/CloseHandle rounds per window) - a
multi-millisecond hitch once per second, felt more in late-game frames.
Secondary suspects on the same 1 s cadence: the engine's calc_timings +
show_timings inside the handler tail, and OUR fence line + paint-split
Log() calls in the same tick. VERIFY FIRST: QPC-wrap Report() and the
Log() helper (bucket or counter), confirm the stall wall and cadence,
then fix (persistent file handle, single-buffered write, or move the
report off the render thread) and A/B with /present auto.
**A/B MEASURED (2026-12-16, [PRESENT-AUTO] session: 1529 stamped
windows / ~203K frames, ON 769 w / OFF 760 w, all means +- SE):**
  present wait (fence stall)   1.242 +- 0.016 ms/frame (async cost)
  wm paint wall   ON 2.912 +- 0.038 | OFF 6.143 +- 0.047
                  -> the handler wall shrinks 3.23 +- 0.06 ms (z = -53)
  frame draw      ON 2.414 +- 0.035 | OFF 2.571 +- 0.039
                  -> -0.157 +- 0.053 ms (z = -3.0), async faster
  fps             ON 148.5 +- 1.6 | OFF 116.6 +- 1.5
                  -> +31.9 +- 2.2 fps (z = 14.8)
  paired flips (152): wm paint +3.10 +- 0.05 (z = 61), frame draw
  +0.052 +- 0.041 (ns), fps async +29.7 +- 1.3 (z = 22.9).
VERDICT: the async present is a MAJOR measured win - +30 fps with the
main-thread handler wall shrinking by the full present wall minus a
1.2 ms fence stall. The worker's Paint call itself returns in ~30 us
(DDBLT_WAIT queues/respects blitter availability - the CPU-side call is
nearly free on the worker), so the design's remaining cost is just the
fence scheduling latency (~1.2 ms average, the main thread hitting the
fence before the worker drains). No crashes across the full session
including aggressive mouse movement - the call-site-exact kick +
join-gate fixed the crash class. DEFAULT FLIPPED TO ON.
**STUTTER ROOT-CAUSED (2026-12-16, the ~1 Hz late-session hitch - it was
OUR report write):** Confirmed from the stutter-session log (439 windows
across 2 installs, 320 full windows) BEFORE code changes, by subtraction:
on the report frame the hitch runs inside RT_ViewDraw AFTER the
B_FrameDraw QPC snapshot, so screen-paint MAX - frame-draw MAX isolates it
per window. 287/320 full windows carry it: median 57.5 ms, p90 75.7 ms,
max 476.8 ms, once per window (= 1 Hz = the report interval). It grows
with session length (block medians 4.9 -> 5.9 -> 49 -> 61 -> 66 ms across
the log) tracking the log file's growth - the per-line
CreateFileA/WriteFile/CloseHandle cost (~55 lines/window) inflates with
file size under the filter-driver stack. Location proof: the spike sits
inside screen paint (wm-paint-max - screen-paint-max median 0.06 ms),
which excludes the engine's calc_timings/show_timings in the handler TAIL
- the whole tail residual (blit spin, sound, mouse-restore, calc_timings)
is bounded < 4 ms p90, two orders below the hitch; engine timer id 6 (the
main-view draw body that contains TickReport) inflates consistently. FIX
shipped same day: (1) persistent append handle opened once at init
(FILE_APPEND_DATA means every WriteFile appends - no per-line open/close);
(2) the report tick arms a 16 KB batch buffer - Report() + the phase
stamps append in memory and the tick issues ONE WriteFile at flush;
(3) the tick QPC-wraps itself into a new "[RT]   report io" row (whole
tick wall last window + per-write calls/avg/max + tick avg/max over the
session; one window behind; window counters, NOT a Bucket - TickReport
zeroes the buckets AFTER Report runs, so a bucket added inside the tick
would be wiped unprinted). Analyzer: p1_phase_report.ps1 -Stage
"report io". (The legacy per-line I/O pattern was briefly kept switchable
as /rtlog legacy|batch + EFPATCH_LOG_LEGACY - AXED same day, never used:
the fix needs no A/B switch.) RE-VERIFY: play a session - the
"report io" wall must read sub-ms in batch mode (~60 ms with the old
pattern), then re-run /present auto 10; the earlier present A/B's windows
each carried one ~60 ms report hitch that this removes.
**DEADLOCK TRACE (2026-12-16, the present hang twice more - proper
logging):** the bounded fence did NOT stop the hangs (the 23:26-23:28
session deadlocked with ZERO fence give-ups - the fence never even
waited long, so the hang is OUTSIDE join_present). Per the agreed
diagnosis protocol the instrumentation now brackets EVERY call that can
block on the present machinery with one "[RTT]" line before and one
after: main fence wait enter/exit (with queued/inflight), wrk blit
enter/exit (with the blit wall), main present inline enter/exit (the
vanilla path, relevant after an auto-disable), main mouse draw/erase/
poll enter/exit, main wm paint enter/exit (the handler wall - catches
hangs in the engine's own GetBltStatus spin / sound / panel paint).
Trace lines are real-time (they bypass the report's batch buffer and the
report io accounting; the worker writes concurrently with the tick, so
cross-thread file order may swap - per-thread order is exact). When the
game hangs, the log tail NAMES the call that never returned: tail = "wrk
blit enter" = worker stuck in the engine's DDBLT_WAIT blit; tail = "main
wm paint enter" = hung inside engine handler code; tail = "main fence
wait enter" = fence-side (should be impossible at 100 ms cap). Volume:
~6-7 lines/frame (~70 KB/s, ~250 MB/h) - a debugging-build tradeoff.
**FIRST TRACE SESSION CRASHED - STACK CLASS #4 FOUND (2026-12-16,
23:49):** the log tail was the diagnosis: "main mouse draw enter" ->
"main mouse draw exit" -> death (no "wm paint exit") - the crash is the
mouse-draw wrapper's RETURN path. Root cause: TMousePointer::draw takes
dMode as a STACK argument (thiscall callee-clean ret 4; handler calls
draw(mouse, 0|1)), but the wrapper was fastcall(mp, void*) = ret 0 and
called the trampoline WITHOUT dMode - draw's ret 4 popped 4 unpushed
bytes (+4 ESP drift inside the wrapper, and a garbage dMode read from
our own frame). The old 2-line wrapper survived by accident: its
epilogue restored ESP from the frame pointer and the caller's leftover
slot was absorbed by the next callee-clean call; adding the tracef exit
call after the trampoline changed the wrapper's codegen and made the
drift fatal. This violates the documented mouse-trio dMode convention
("draw takes dMode - wrapper is ret 4") - the convention had been lost
in code. FIXED: the wrapper is now fastcall(mp, void*, int dMode)
(ret 4 - matches the engine) and the trampoline is called WITH dMode -
no drift, and draw now sees the real dMode (the garbage-dMode behavior
bug dies with it). erase(this)/Poll(this) take NO stack args - their
2-argument wrappers (ret 0) are correct (decompile-verified). Audit of
every other bracketed site: RT_WmPaint ret 16 == handle_paint ret 16,
RT_DrawSystemPaint ret 4 == Paint ret 4 (nudge path included) - no other
violations. NOTE surfaced by the same audit: kMousePtrPoll (0x49FBE0) is
the SECOND hook row on that address (kMousePoll -> RT_MousePoll installs
first), so it is refused as pre-hooked (E9 -> our own RT_MousePoll at
0x68213750): g_tr_mousePtrPoll stays NULL, RT_MousePtrPoll is dead code,
and the mouse Poll path does NOT fence - only draw/erase do.
**THE DEAD POLL HOOK INVESTIGATED (2026-12-17):** the dead row was the
Poll FENCE (join_present before Poll's surface writes); the ALIVE row on
the same address is the Poll TIMING hook (kMousePoll -> RT_MousePoll,
the "mouse poll" row). Decompile ground truth on what the dead fence
was protecting: TMousePointer::Poll writes THE PRIMARY SURFACE DIRECTLY
- restore Blt -> restoreSurface/PrimarySurface, save Blt READING the
primary into save_area, cursor via PrimarySurface->BltFast (Mouse_Mode
0) or Lock(primary_area)+shape_draw (mode 1) - and calls NO erase/draw
internally, so none of Poll's primary writes were ever fenced under
async present. The docs' earlier "cursor redraws the render surface"
model was wrong for Poll: draw/erase write the render-surface side
(draw's save-Blt reads renderSurface), Poll writes the primary (the
surface the worker blits INTO). Consequences of the dead fence:
(1) Poll's primary writes raced the worker's present blit - the save-Blt
can capture torn frame content and the next restore paints it back, plus
cursor-vs-present overwrites - visible worst around window switches
(activation churn + present spikes); (2) Poll's own Blt(DDBLT_WAIT on
the primary) can block behind a stuck worker blit ON THE MAIN THREAD -
invisible to the bounded fence (the fence row was dead - never ran) and
invisible to the trace (the bracketed wrapper was the dead one): a
plausible culprit for the zero-give-up deadlock, unproven until a traced
repro; (3) the trace had a blind spot exactly at Poll. FIX (merged into
the RT_MousePoll hook): ONE row on 0x49FBE0 now fences (join_present) +
brackets ("[RTT] main mouse poll enter/exit") + times (B_MousePoll row
unchanged) - 37/37 trampolines install, the fence-coverage claim in the
writer enumeration is true again, and a hang inside Poll's blits will
now show as "main mouse poll enter" without exit. THE GONE GLITCH: the
visual update glitch on window switching died with the 6139857 dMode
fix - draw had been reading GARBAGE dMode from the wrapper frame since
the fence trio was installed (dMode forces draw past its
throttle/position gates and selects the render-area path), so every
window-switch forced draw ran with undefined mode; passing the real
dMode restored the engine's behavior. Poll's primary-write race class
is separately closed by the merged fence.
**FIRST ASYNC SESSION CRASHED (same day) - root cause found and fixed:**
TDrawSystem::Paint has ELEVEN call sites (listing-verified):
setup_graphics_system, check_paint (&update_rect partial present),
handle_paint tail (0x429AD4, rect = 0 - the intended kick site),
handle_close, TMousePointer::off, TPanel::paint (&clip_rect),
TEasy_Panel::set_focus, TScreenPanel::set_focus x2, Credits handle_idle
x2. The first kick condition (g_inWmPaint && rect == 0) was LOOSE -
panel set_focus presents fire at arbitrary times (e.g., the very chat
interaction of arming the toggle) and got kicked onto the worker,
racing whatever the main thread did next. Fixed: the kick is now
CALL-SITE EXACT - RT_DrawSystemPaint checks _ReturnAddress() against
0x429AD4 + 5 (the timings[3] call inside the handler) - the other ten
callers take the synchronous path and fence first. A new hook on a
site with a <5-byte prologue is now also refused by installTrampoline
(stolen < 5 guard - the E9 must fit the stolen region).
ENVIRONMENT FACT (user-verified, recorded): NOTHING wraps ddraw.dll in
this setup, and NOTHING except efpatch.dll alters the game's code - a
foreign-thread Blt goes straight to the game's own DDraw stack; crash
analysis must not assume wrapper layers.
**RESIDUAL MEASURED (2026-12-14, 164 windows / 1x / ~153 fps, first
session with the frame-phases hooks):** `idle 986 = paint 335 (34%) +
game-update 189 (19.2%) + residual 462 ms (46.8%)` per ~1 s window.
Structure discovered: `TRIBE_Game::handle_idle` is called ONCE per
window and internally LOOPS (~153 iterations) - it is the main loop
itself, not a per-frame callback; `RGE_Base_Game::handle_idle`
(0x00429330) is a small per-iteration helper called from inside it
(palette restore, `SoundManager::updateSoundManager`, panel system,
`TCommunications_Handler::ReceiveGameMessages` - no pump, no sleep).
Per frame at ~153 fps: paint ~2.2 + update ~1.2 + residual ~3.0 ms.
The residual lives in TRIBE_Game::handle_idle's own loop body outside
the two hooks: message pump, timing/pacing checks, draw_window
orchestration overhead. No Sleep/Wait found in either handler - if the
loop paces via timeGetTime spin-checks, the residual is throttle slack,
not parallelizable work. Classifying wait-vs-work needs one more
instrumentation round inside handle_idle (pump segment vs pacing vs
draw_window overhead); until then there is no evidence of a
parallelizable system in the residual.

**CURSOR REDESIGNED — THE ENGINE'S OWN PATH, RECREATED ON THE PRESENTING
THREAD (2026-12-18):** the worker overlay ON THE PRIMARY is GONE — both
reported bugs were inherent to it. (1) FLICKER: the present blit wiped the
overlay every frame (the cursor is not in the backbuffer — draw/erase are
hooked dead), then the worker repainted 1-4 ms later; the DWM composes
asynchronously, so the cursorless intermediate was sampled at will — a
guaranteed blink at the present rate, unfixable by scheduling. (2) FREEZES
on mouse actions: the overlay wrote the primary 3-4 blits per pass at the
12 ms cadence, concurrent with main's own synchronous primary work on
mouse actions (handle_mouse_move re-enters handle_idle IN THE WINDOW PROC;
TPanel::paint / TEasy_Panel::set_focus / TMousePointer::off are
synchronous Paint callers) — the zero-fence-give-up hang class recorded
2026-12-16 ("outside join_present"), with a near-certain collision window.
RECREATED per review, then RE-PLACED after the scroll-imprint repro: the
engine's own two cursor mechanisms run VERBATIM (gates, order, fields,
error paths, the clipper dances, the menu-mode InvalidateRects) IN THE
ENGINE'S SLOTS ON MAIN — draw(dMode=1) at the handler tail (save
render-surface region -> BltFast the cursor INTO THE FRAME; the present
blit carries it atomically — one primary write per frame), draw(dMode=0)
on menu mouse moves (the movement-gated redraw — KILLED by the first
placement, restored), and Poll's primary cycle on game-mode mouse moves
(restore/save/draw ON THE PRIMARY), throttled by the ENGINE's own 34 ms
(0x22 — the MP patch never touched Poll's compare; the first placement
wrongly reused the patched 12 there). The present worker is
PRESENT-ONLY. TWO ROOT CAUSES found by comparison against the engine +
the palette patch set: (1) PLACEMENT — the first placement ran
erase/save/draw at the present CLAIM on the worker and on a 12 ms
deadline; the WM_PAINT fence gates handler ENTRY only, so those passes
RACED THE LOOP-BODY WORLD RENDER; while scrolling (content shifts every
frame) the race corrupted the save/restore state machine — stale patches
stamped mid-render, saves capturing polluted content, save_area then
re-stamping ghosts including CURSOR ART — the terrain imprints; the
engine never had this because every cursor write was ordered with the
render on one thread. (2) TRANSPARENCY — the setPaletteHooks cursor
fixes are FOUR byte patches: 0x49F08F (LoadCursors Clear color),
0x49F0C0 (LoadCursors FillRect color), 0x49F824 (draw SetTrans color),
0x49FE02 (Poll SetTrans color) — ALL FOUR write 252 (the EF transparent
index); the first owned LoadCursors transcribed the vanilla decompile's
0 for the fills (the .lst shows pre-patch bytes — the patch is applied
at runtime), so the sprite backgrounds were index 0 under a 252 color
key: nothing transparent, the full 64x64 rect blitted opaque, and the
opaque cursor rect entered save_area and propagated through the restore
cycle — the same imprint, seen as transparency loss. The owned
LoadCursors now fills with cursor_trans_color() (252 EF / 0 1x) at both
sites; the owned draw/poll re-assert the key before every BltFast as the
patched engine did. LESSON RECORDED: when porting a patched binary's
function, diff the port against palette.cpp's writeByte/writeDword set
for that address range — the .lst/.c ground truth is PRE-PATCH.
HOOK COVERAGE (the design constraint, FINAL: total owned replacement —
not a single byte of any original TMousePointer method executes, at any
circumstance; the trampolines hooktramp builds are never called): all 23
methods are hooked and replaced with owned reimplementations ported from
the decompiles — ctor 0x49E900, destructor 0x49EAC0, Shutdown_Mouse
0x49EB00, Restore_Mouse 0x49EB60, setup 0x49EBE0, set_game_mode 0x49EDE0,
get_game_enable 0x49EDF0, in_game_mode 0x49EE00, set_game_window
0x49EE20, LoadCursors 0x49EE50, delete_surfaces 0x49F130,
create_surfaces 0x49F1B0, update_mouse_position 0x49F320 (owned — the
presenter passes call the owned port, not the original), draw 0x49F630,
erase 0x49F930, set_facet 0x49F9F0, set_game_facet 0x49FA50, off
0x49FAC0 (owned body: real erase + Paint — under the previous trampoline
design its erase was a dead hook), on 0x49FB30, center 0x49FB70, Poll
0x49FBE0 (owned: comm-poll; the cursor cycle is the presenter's), GetDDBltError 0x49FF00 (the full 19-entry DDERR translation table), set_game_enable 0x4C4B80. The engine object survives as the STATE CONTAINER
the rest of the game reads (active/custom_draw/GameMode/GameEnabled/
facets/game_window); all behavior is the module's. Engine classes are
SERVICES called from owned bodies exactly as the engine used them
(TShape load/rasterize, TDrawArea create/lock/fill, TDrawSystem::Paint —
itself hooked: nudge/inline, TCommunications_Handler::pollReceieve,
operator_new/delete_internal, the MouseSystem global @.data:006ACCF0).
Writers hold g_cursorCs (a CRITICAL_SECTION — worker jobs hold it across
their surface work, main-side writes land between jobs; reentrant, so
off -> erase/Paint nests safely; the previous session's g_ovInFlight
"handshake" was a declared-never-set dead variable — the hand-rolled
spin is GONE). The trampoline-passthrough intermediate design (call the
original bodies under a lock) was REJECTED per review: a trampoline call
is a jump to original code, and the task is a thread-safe TMousePointer,
not a mutex-wrapped original. INSTALL BUG FIXED EN ROUTE: the destructor
hook had NEVER installed (the "installed: 5/6" log line — "prologue does
not decode into 12 bytes": the prologue's jz short at offset 12 was split
mid-instruction; stolen 12 -> 14): g_dead was never set, so game shutdown
freed the cursor surfaces under a possibly in-flight worker job.
DEVIATIONS (two, deliberate, documented): (1) cursors[] are rasterized in
BOTH mouse modes (mode-0 mechanics everywhere — shape_draw is the
single-thread-only ASM blitter; pixels identical); (2) main's draw/erase
call sites are no-ops — the cursor pass belongs to the presenting
thread, and the menu-mode InvalidateRect duties of the original bodies
run in the presenter pass. RE-VERIFY: flicker gone in menus AND game
(the cursor rides the present); the cursor tracks the mouse between
frames at low fps (the 12 ms Poll cycle); no freezes on mouse actions;
clean game exit (the log line must read installed: 23/23). If a freeze
class survives, the [RTT] brackets + a traced repro name the stuck call -
that is the next lever, not another primary overlay.
CORRECTIONS (2026-12-19, after the committed build + review rounds): the
schedule above went through three review rounds - FINAL COMMITTED STATE:
the owned draw/erase bodies run in the engine's slots ON MAIN (handler
tail + menu mouse moves; handler start), MP_Poll is comm-poll only, and
OUR polling (the owned Poll cycle on the primary, 12 ms cadence,
movement-gated, superseding the engine's Poll redraw) runs on the WORKER
(wired: present_thread waits on mousepointer_wait_timeout and calls
mousepointer_poll_tick on WAIT_TIMEOUT - it was dead code once, never
wired). mousepointer_wait_timeout was rewritten to integer counts math
(unsigned wraparound at the deadline produced garbage DWORD waits; no
float milliseconds). The fill bug is FIXED: LoadCursors Clear/FillRect
use the patched transparent index 252 (0x49F08F/0x49F0C0) matching the
draw/Poll key asserts - the original "constant flicker" diagnosis was
opaque-rect ghosting from that mismatch. shape_draw is OWNED-BLITTER-
BACKED (the slpblit dispatch wires its internal entry into
CtxDraw_Sprite) - the "single-thread-only ASM blitter" deviation note
was stale; the call stays main-only to avoid tearing the dispatch's
ASM-globals snapshot. Hook install is 23/23 with byte-verified stolen
counts (decoder whitelist gained 3D cmp eax,imm32); MP_Draw's owned call
is presently commented out (review experiment) - the parameter is kept
for the ret-4 ABI.

**TEARING MODEL CORRECTED — THE TORN-FRAME WINDOW DOES NOT EXIST
(2026-12-19):** the "accepted torn-frame window" (a worker blit reading
the backbuffer while main concurrently writes it, capturing mixed
frame-N/N+1 content) was an inherited, never-verified model assumption
from the nudge-always design; the audit disproves it. Backbuffer writes
are ALL ddraw-mediated: the world render holds TDrawArea::Lock (exclusive
ddraw Lock, Bits cached) for the frame and writes through the locked
Bits; panels draw through TDrawArea Locks or through TDrawArea::GetDc
(the hooked, g_ddraw_cs-covered GDI path); the mouse surface paths are
owned hooks. DrawType 2 is proven two ways (the custom cursor is alive,
so setup's DrawType==1 gate passed; cursor transparency works, and
SetTrans only issues SetColorKey on DrawType 2). Therefore ddraw's
exclusive Lock vs the worker's Blt(DDBLT_WAIT) on the same surface
MUTUALLY EXCLUDE: the blit either wins the race and copies the complete
nudged frame, or loses and blocks until the render's Unlock, then copies
the complete newer frame. Substitution (latency — a delayed blit presents
a newer complete frame), NOT torn pixels. The measured record
corroborates: frame-draw unchanged ON/OFF (2.414 vs 2.571 ms — main's
render never stalls on the blit), the ~3 ms blit wall (which includes
the Lock-wait), and the 1.242 ms average fence stall — all impossible
under a real unsynchronized write/read race. The one interop case ddraw
does NOT serialize (GetDC+GDI writes vs a concurrent blit) is covered by
g_ddraw_cs on both sides: the worker's present job holds DDrawLockGuard
(Blocking) and the TDrawArea::GetDc/ReleaseDc hooks hold it on main;
instrumentation shipped (per-present stats: waits/last/avg/max/>1ms,
bounded >1 ms log lines). The worker poll tick's primary writes never
touch the backbuffer. Guarantee condition recorded for future write
paths: any code that writes the backbuffer MUST go through a ddraw Lock
or the hooked GetDc — the audit found no bypass (the P1 band workers run
inside the render's held Lock and join before Unlock). The fence's
handler-entry drain remains necessary for its original purpose (main's
own handler-phase writes ordering against pending jobs); what dies is
the tearing claim.

## Appendix - key addresses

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
| compose call site (vft; src_rect = &save_area1->ClipRect) | 0x0060F22D..0x0060F24D |
| draw_view render lock window (mode 0xA holds it across vft) | 0x0060C001..0x0060C054 |
| stage5 bracket (Merge_n_Align return -> compose prep) | 0x0060EFF3..0x0060F1EF |
| stage5 flow-redirect head patch (E9 -> s5_thunk) | 0x0060EFF3 (bytes 8B 85 B4 02 00 00) |
| stage5 verify tail patch (E9 -> cm_tail_thunk, during [CM-VERIFY] only) | 0x0060F1EF (bytes 8B 9D 90 00 00 00) -> re-exec tail jumps 0x0060F1F5 |
| stage5 mask-add sites (AddSpan / AddShape_Align / Add_GDI_Clip_Mask) | 0x0060F030 / 0x0060F079 / 0x0060F108 / 0x0060F11F / 0x0060F1A7 / 0x0060F1B8 |
| `TShape::shape_draw` / `shape_mirror` | 0x005430C0 / 0x00543270 |
| `RGE_Sprite::do_draw` / `draw` | 0x0054A3A0 / 0x0054A5C0 |
| `RGE_Map::OL_Draw` / `GetCachedDynamicTile` / `Init_Dynamic_Tile_Cache` | 0x00496E80 / 0x004973E0 / 0x004970F0 |
| `DClipInfo_List::AddDrawNode` | 0x00614000 |
| `ASMDraw_Sprite` / `ASMDraw_HLine` | 0x00651BC0 / 0x00651A00 |
| `ASMSet_Shadowing` / `ASMSet_Surface_Info` / `ASMSet_Color_Xform` / `ASMSet_Special_Colors` / `ASMEnable_Special_Colors` / `ASMSet_Xlate_Table` | 0x00651780 / 0x00651820 / 0x00651860 / 0x00651940 / 0x00651980 / 0x006519C0 |
| `TDrawSystem::Paint` | 0x00471CB0 |
