#include "stdafx.h"
#pragma float_control(precise, on, push)   // the file-wide x87 53-bit model (the precision census 2026-12-05)
#include "RGE_Action_Types.h"           // the RGE_ACTION_TYPE registry (the production-queue type gates)
#include "RGE_Master_Static_Object.h"   // the RGE_MASTER_TYPE registry (the tier gates)
#include "harbor.h"                     // HARBOR_ID_COMPLETE (the adopted gbg_is_regenerating_bldg body)
#include "casts.h"                      // UNIT_EXTRA / createUnitExtra (the CONSTRUCTION_CANCEL_DESOLID_FIX bake)

extern int current_loaded_version;      // dataload.cpp:14 (the adopted handler's DAT-version gate)
extern TRIBE_Building_Object *cancel_exception_obj;   // miscbugfix.cpp:693 (the CONSTRUCTION_CANCEL_DESOLID_FIX shared marker - the cancel_build_exception hook reads it)
extern void __fastcall TRIBE_Building_Object__cancel_build_exception(TRIBE_Building_Object *obj);   // miscbugfix.cpp:727 (the 0x55824D call-redirect target - the cancel_build guard)
extern bool __fastcall is_sleeping_object(TRIBE_Building_Object *obj);   // sleepingobjects.cpp:6 (the ON_SLEEP bake predicate: <9 id==72, >=9 id==70||group==6)
extern bool __stdcall isSnow(unsigned __int8 terrain);                   // terrain.cpp:283 (the SNOW_TERRAIN bake predicate: the 19-terrain version-proof snow set)
extern void __stdcall zannfort_onChange(RGE_Player *player);             // zannfort.cpp:44 (the ZANNFORT bake: the fort-cost recalibration on the id-82 attribute writes)
extern int __stdcall get_geo_terrain(int terrain);                       // terrain_gen.cpp:106 (the FARM_TERRAIN bake helper: {7->226, 8->228, 29->227, default keep})
extern void __stdcall doResGen(TRIBE_Building_Object *obj);               // resgenbldgs.cpp:52 (the RESGEN bake: the txt-driven resource-producing buildings)
// ============ THE CONVERSION-ERA A/B INFRASTRUCTURE (the Static pilot
// model, the sec-14 owner rulings): NO pre-made _orig forms. The coarse ORIG
// leg = git revert of the conversion commit. The per-method apparatus is
// added ON DEMAND - one DIAG-marked gated edit per addition; the interior
// patch sites' leg-gating lines land with the owning method's _orig form.
//
// THE SITE->METHOD TABLE (the retired patch call sites inside the owned
// ranges; the leg-gating classes per the conversion amendment):
//   NEVER-BAKE (MAP_SIZE - live in both legs unchanged):
//     mapsize.cpp:1749/1750/1751  0x553396/0x553602/0x5537F2 (the dopple-tile
//       disp32s in ctor1/ctor2/ctor3; the unified_map_offsets base kept)
//     mapsize.cpp:1789  (solidifyBuildingBeingConstructed - the retired
//       disp32; the // MAP_SIZE marker at the access)
//     mapsize.cpp:1788  0x555DCF (change_ownership)
//     mapsize.cpp:1810  (update - the VisibleUnitManager slot read)
//   STAY-RETIRED (the verbatim adoption - never re-enabled):
//     sleepingobjects.cpp (gbg_is_regenerating_bldg - the handler
//       tombstoned; the body = the adopted live form)
//   INTERIOR (leg-gate on g_origTRIBEBuilding at the _orig additions):
//     terrain_gen.cpp:270/271  0x553BB7 (onFarmDead2, recycle_out_of_game) /
//       0x5539C8 (onFarmDead3, ~TRIBE_Building_Object) - the FARM_DEAD 228
//       skip-set bakes
//     harbor.cpp:366/367  (HARBOR_GARRISON x2, update - the +7353
//       garrison-sprite skip ladders)
//     miscbugfix.cpp:781  (ANNEX_CRASH, update - the state-0 facet arm's
//       sprite null guard)
//     resgenbldgs.cpp:71  (RESGEN, update - doResGen at the per-second head)
//     miscbugfix.cpp:899  0x55824D (the cancel_build_exception call-redirect,
//       interior of cancel_desolid_buildings_under_building)
//     set_terrain's four: GUNGAN_FOUNDATION (iuserpatch writeByte 0x557DD6
//       x3), ON_CHANGE_TERRAIN_2 (terrain_gen:262 @0x557E45), ON_FARM_TERRAIN
//       (terrain_gen:267 @0x557DAA), ON_FOUNDATION_TERRAIN (terrain_gen:286
//       @0x557DE5) - the terrain-set/geo bakes
//     + the bake predicates riding their owning methods: is_sleeping_object
//       (ON_SLEEP), isSnow (SNOW_TERRAIN), zannfort_onChange (ZANNFORT),
//       get_geo_terrain (FARM_TERRAIN), doResGen (RESGEN),
//       TRIBE_Building_Object__cancel_build_exception
//       (CONSTRUCTION_CANCEL_DESOLID_FIX)
bool g_origTRIBEBuilding = false;

// ---- THE DELETE-TRIPWIRE BODIES (the sec-8 documented flip: the functional
// private form; the external delete-expressions still fire C2248; the
// game-heap pairing holds) ----
void TRIBE_Building_Object::operator delete(void* p) { operator_delete_internal(p); }
void TRIBE_Building_Object::operator delete[](void* p) { operator_delete_internal(p); }

// TEMP_HACK_USE_OLD_BLDG_LOS - the byte global @.data:0077FC24 (lst
// :1104525; read-only in the binary - the old-building-LOS hack knob; the
// cpp-local pointer-to-slot binding per the temp_disable_sound_playing
// precedent).
static char *const temp_hack_use_old_bldg_los = (char *)0x0077FC24;

// unified_map_offsets = project constant (common.h:119, common.cpp:24 =
// .data:007A1CBC); row-dword reads: unified_map_offsets[row] = table + row*4.

// Replacement for TRIBE_Building_Object::TRIBE_Building_Object (runtime
// ctor1, the uID form). Original: @ 0x005531A0 (idb_functions.h:3907).
// Range [0x5531A0, 0x5533C7) (lst :566272/:566433, retn 1Ch = 7 stack
// args incl. uID), returns this. ABI: __thiscall - this_ in ECX.
// Caller: TRIBE_Master_Building_Object__make_new_obj2 +54 (owned,
// hook-routed; lst :566273).
// Decode (asm 0x5531A0-0x5533C7): base runtime TRIBE_Combat ctor with
// do_setup = 0 (hooked -> routes), then the Building(80) extension init
// in asm order 0x5531E3-0x55335F (all fields census-cited idb_types.h
// :9857-9899; exact offsets from the asm stores), the vfptr store
// (asm 0x5532CE, AFTER the field block), the linked_child[4] clear
// (asm 0x5532D4-0x5532EA), the gather-point block (asm 0x5532F0-
// 0x553318), IF do_setup the derived Building setup (:3915, same-class
// call), the Monument default-task set (master id 276 = Monument,
// owner-supplied: word @+0x18 == 0x114 -> set_task(master->default_task
// @+0x108), idb :139), and the doppleganger-install tail.
// SEH fold: chunk 0x6448F0 = mov ecx, [ebp-10h] / jmp
// TRIBE_Combat_Object__destructor (0x555A040 - HOOKED -> routes; the
// IMMEDIATE base level - runtime ladder evidence).
TRIBE_Building_Object::TRIBE_Building_Object(
    TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner, float x, float y, float z, int uID, int do_setup)
    : TRIBE_Combat_Object((TRIBE_Master_Combat_Object*)tobj, obj_owner, x, y, z, 0)
{
        this->save_damage_percent = 0;                     // asm 0x5531E3 (byte @+0x1CC)
    this->captured_unit_count = 0;                     // asm 0x5531E9 (byte @+0x1CD)
    this->extra_actions = 0;                           // asm 0x5531EF (@+0x1D0)
    this->research_actions = 0;                        // asm 0x5531F5 (@+0x1D4)
    this->villager_count = 0;                          // asm 0x5531FB (@+0x1D8)
    this->linked_owner = 0;                            // asm 0x553201 (@+0x1DC)
    this->production_queue = 0;                        // asm 0x553207 (@+0x1F4)
    this->production_queue_size = 0;                   // asm 0x55320D (WORD @+0x1F8)
    this->production_queue_count = 0;                  // asm 0x55321C (WORD @+0x1FA)
    this->production_queue_total_units = 0;            // asm 0x553223 (WORD @+0x1FC)
    this->production_queue_enabled = 1;                // asm 0x553227-0x55322A (byte @+0x1FE)
    this->production_queue_actions = 0;                // asm 0x553230 (@+0x200)
    this->production_queue_change_flag = 0;            // asm 0x553236 (byte @+0x204)
    this->production_queue_auto_paused = 0;            // asm 0x55323C (byte @+0x205)
    this->production_queue_need_attr = -1;             // asm 0x553242 (WORD @+0x206)
    this->relic_count = 0;                             // asm 0x553249 (@+0x208)
    this->specific_relic_count = 0;                    // asm 0x55324F (@+0x20C)
    this->raider_transform_count = 0;                  // asm 0x553255 (@+0x210)
    this->wonder_node = 0;                             // asm 0x5532B5-region (@+0x22C)
    this->default_frame = 0;                           // asm 0x553261 (byte @+0x234)
    this->desolid_flag = 0;                            // asm 0x553267 (byte @+0x235)
    this->pending_order = 0;                           // asm 0x55326D (@+0x238)
    this->snow_flag = 0;                               // asm 0x553273 (byte @+0x23C)
    this->mEndpoint1.x = 0.0f;                         // asm 0x553279 (@+0x240)
    this->mEndpoint1.y = 0.0f;                         // asm 0x55327F (@+0x244)
    this->mEndpoint1.z = 0.0f;                         // asm 0x553285 (@+0x248)
    this->mEndpoint2.x = 0.0f;                         // asm 0x55328B (@+0x24C)
    this->mEndpoint2.y = 0.0f;                         // asm 0x553291 (@+0x250)
    this->mEndpoint2.z = 0.0f;                         // asm 0x553297 (@+0x254)
    this->mGateLocked = 0;                             // asm 0x5532A9 (@+0x258)
    this->mCloseTimer = 0.0f;                          // asm 0x5532AF (@+0x260)
    this->building_terrain_type = 0xFF;                // asm 0x5532B5 (byte @+0x264; the -1 store)
    this->semi_asleep = 0;                             // asm 0x5532BC (byte @+0x265)
    this->unique_build_id = uID;                       // asm 0x5532C2 (@+0x268; ctor2 stores -1, ctor3 none)
    this->DoppleInstalled = 0;                         // asm 0x5532C8-region (@+0x270)
    for (size_t i = 0; i < _countof(this->linked_child); ++i)   // asm 0x5532D4-0x5532EA (@+0x1E0..0x1EC)
        this->linked_child[i] = 0;
    this->gather_point_target = -1;                    // asm 0x5532F0 (@+0x224)
    this->gather_point_target_master = -1;             // asm 0x5532F6 (WORD @+0x228)
    this->gather_point_exists = 0;                     // asm 0x553303 (@+0x214)
    this->gather_point_x = 0;                          // asm 0x553318 (@+0x218)
    this->gather_point_y = 0;                          // asm 0x55330F (@+0x21C)
    this->gather_point_z = 0;                          // asm 0x553309 (@+0x220)
    if (do_setup != 0)
        TRIBE_Building_Object::setup(tobj, obj_owner, x, y, z);   // asm 0x553330 (:3915)
    if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                   // asm 0x553335-0x55333E (word @+0x18; 276 = Monument)
        RGE_Action_Object::set_task(((TRIBE_Master_Building_Object *)this->master_obj)->default_task);           // asm 0x553338-0x55334A (:139; default_task @+0x108)
    TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;
    __int16 object_group = master->object_group;        // asm 0x55334F-0x553352 (word @+0x1E)
    if (object_group != 34 && object_group != 36        // asm 0x553356-0x553360 (0x22 Undeployed Cannon /
        && this->desolid_flag == 0                     // 0x24 Cannon; asm jz skip both)
        && (master->object_flags & 4) == 0              // asm 0x55336A-0x553371 (byte @+0xAC, bit 4)
        && (this->linked_owner == 0 || object_group == 8))   // asm 0x553373-0x55337F (@+0x1DC; 8 = Gate)
    {
        // MAP_SIZE: mapsize.cpp:1749 re-points the tile-table disp32
        // (0x553396) at mapptr when setMapSizeHooks runs. NOT baked
        // (owner-directed MAP_SIZE rule): the replacement keeps the
        // original's unified_map_offsets base - under the big-map mod
        // the dopple tile intentionally diverges from the patched
        // original.
        this->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(
            this->owner->doppleganger_creator,         // asm 0x55339D-0x5533A2 (@+0x90)
            (RGE_Static_Object*)this,
            (unsigned int*)((int)unified_map_offsets[(int)this->world_y]   // MAP_SIZE - asm 0x553381-0x55339A:
                + 4 * (int)this->world_x));            // ftol(world_y @0x4C) row, + ftol(world_x @0x48)*4
    }
}

// Replacement for TRIBE_Building_Object::scalar_deleting_destructor.
// Original: @ 0x005533F0 (idb_functions.h:3910). Range [0x5533F0,
// 0x55340B) (lst :566469/:566487, retn 4), void* result. ABI:
// __thiscall. Virtual: vftable slot 0 (lst :566470). Body: the Building
// destructor (IN BATCH - the direct call routes into
// TRIBE_Building_Object__destructor_new per the hook-routing ruling),
// then flags & 1 -> operator_delete, return this. No SEH.
void* TRIBE_Building_Object::vector_deleting_destructor(unsigned int flags)
{

    this->~TRIBE_Building_Object();
    if (flags & 1)
        operator_delete_internal(this);
    return this;
}

// Replacement for TRIBE_Building_Object::TRIBE_Building_Object2 (runtime
// ctor2, no uID). Original: @ 0x00553410 (idb_functions.h:3911). Range
// [0x553410, 0x553633) (lst :566496/:566655, retn 18h = 6 stack args),
// returns this. ABI: __thiscall - this_ in ECX. Caller: TRIBE_Master_
// Building_Object__make_new_obj +4F (owned, hook-routed; lst :566497).
// Decode (asm 0x553410-0x553633): IDENTICAL to ctor1 except
// unique_build_id @+0x268 = -1 (asm 0x55352E stores eax from the
// or eax, -1; ctor1 stores the uID param) and the SEH chunk
// (0x644910 -> TRIBE_Combat_Object__destructor, HOOKED -> routes).
TRIBE_Building_Object::TRIBE_Building_Object(
    TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner, float x, float y, float z, int do_setup)
    : TRIBE_Combat_Object((TRIBE_Master_Combat_Object*)tobj, obj_owner, x, y, z, 0)
{
        this->save_damage_percent = 0;                     // asm 0x553453
    this->captured_unit_count = 0;                     // asm 0x553459
    this->extra_actions = 0;                           // asm 0x55345F
    this->research_actions = 0;                        // asm 0x553465
    this->villager_count = 0;                          // asm 0x55346B
    this->linked_owner = 0;                            // asm 0x553471
    this->production_queue = 0;                        // asm 0x553477
    this->production_queue_size = 0;                   // asm 0x55347D (WORD)
    this->production_queue_count = 0;                  // asm 0x55348C (WORD)
    this->production_queue_total_units = 0;            // asm 0x55348C-0x553493 (WORD)
    this->production_queue_enabled = 1;                // asm 0x55349A
    this->production_queue_actions = 0;                // asm 0x5534A0
    this->production_queue_change_flag = 0;            // asm 0x5534A6
    this->production_queue_auto_paused = 0;            // asm 0x5534AC
    this->production_queue_need_attr = -1;             // asm 0x5534B2 (WORD)
    this->relic_count = 0;                             // asm 0x5534B9
    this->specific_relic_count = 0;                    // asm 0x5534BF
    this->raider_transform_count = 0;                  // asm 0x5534C5
    this->wonder_node = 0;                             // asm 0x5534CB-region
    this->default_frame = 0;                           // asm 0x5534D1
    this->desolid_flag = 0;                            // asm 0x5534D7
    this->pending_order = 0;                           // asm 0x5534DD
    this->snow_flag = 0;                               // asm 0x5534E3
    this->mEndpoint1.x = 0.0f;                         // asm 0x5534E9-0x5534F5
    this->mEndpoint1.y = 0.0f;
    this->mEndpoint1.z = 0.0f;
    this->mEndpoint2.x = 0.0f;
    this->mEndpoint2.y = 0.0f;
    this->mEndpoint2.z = 0.0f;
    this->mGateLocked = 0;                             // asm 0x553515
    this->mCloseTimer = 0.0f;                          // asm 0x55351B
    this->building_terrain_type = 0xFF;                // asm 0x553521
    this->semi_asleep = 0;                             // asm 0x553528
    this->unique_build_id = -1;                        // asm 0x55352E (eax from or eax, -1)
    this->DoppleInstalled = 0;                         // asm 0x553534-region
    for (size_t i = 0; i < _countof(this->linked_child); ++i)   // asm 0x553540-0x553556
        this->linked_child[i] = 0;
    this->gather_point_target = -1;                    // asm 0x55355C
    this->gather_point_target_master = -1;             // asm 0x553562 (WORD)
    this->gather_point_exists = 0;                     // asm 0x553587-region (@+0x214)
    this->gather_point_x = 0;                          // asm 0x553575-region (@+0x218)
    this->gather_point_y = 0;                          // asm 0x55357B-region (@+0x21C)
    this->gather_point_z = 0;                          // asm 0x553581-region (@+0x220)
    if (do_setup != 0)
        TRIBE_Building_Object::setup(tobj, obj_owner, x, y, z);   // asm 0x55359C (:3915)
    if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                   // asm 0x5535A1-0x5535AA (Monument)
        RGE_Action_Object::set_task(((TRIBE_Master_Building_Object *)this->master_obj)->default_task);           // asm 0x5535AC-0x5535B6 (:139)
    TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;
    __int16 object_group = master->object_group;        // asm 0x5535BB-0x5535BE
    if (object_group != 34 && object_group != 36        // asm 0x5535C2-0x5535CC
        && this->desolid_flag == 0                     // asm 0x5535CE-0x5535D4
        && (master->object_flags & 4) == 0              // asm 0x5535D6-0x5535DD
        && (this->linked_owner == 0 || object_group == 8))   // asm 0x5535DF-0x5535EB
    {
        // MAP_SIZE: mapsize.cpp:1750 re-points the tile-table disp32
        // (0x553602) at mapptr when setMapSizeHooks runs. NOT baked
        // (owner-directed MAP_SIZE rule): the replacement keeps the
        // original's unified_map_offsets base.
        this->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(
            this->owner->doppleganger_creator,         // asm 0x553609-0x55360E (@+0x90)
            (RGE_Static_Object*)this,
            (unsigned int*)((int)unified_map_offsets[(int)this->world_y]   // MAP_SIZE - asm 0x5535ED-0x553606
                + 4 * (int)this->world_x));
    }
}

// Replacement for TRIBE_Building_Object::TRIBE_Building_Object3 (runtime
// ctor_read; the IDA name is numbered, the signature is the ctor_read
// shape). Original: @ 0x00553640 (idb_functions.h:3912). Range
// [0x553640, 0x553823) (lst :566664/:566797, retn 0Ch = 3 stack args),
// returns this. ABI: __thiscall - this_ in ECX. Caller: TRIBE_Object_
// List__Load +6D (lst :566665).
// Decode (asm 0x553640-0x553823): base runtime TRIBE_Combat ctor_read
// (TRIBE_Combat_Object3, :3984 - HOOKED -> routes), the SAME extension
// init block (asm 0x553672-0x5537FD; NO unique_build_id store - the asm
// leaves @+0x268 to the derived setup_read), vfptr, linked_child[4],
// gather-point block, IF do_setup the derived Building setup_read
// (:3916, same-class call), then the doppleganger-install tail (NO
// set_task block in ctor3).
// SEH fold: chunk 0x644930 -> TRIBE_Combat_Object__destructor (HOOKED,
// routes).
TRIBE_Building_Object::TRIBE_Building_Object(
    int infile, RGE_Game_World* gworld, int do_setup)
    : TRIBE_Combat_Object(infile, gworld, 0)
{
        this->save_damage_percent = 0;                     // asm 0x553672
    this->captured_unit_count = 0;                     // asm 0x553678
    this->extra_actions = 0;                           // asm 0x55367E
    this->research_actions = 0;                        // asm 0x553684
    this->villager_count = 0;                          // asm 0x55368A
    this->linked_owner = 0;                            // asm 0x553690
    this->production_queue = 0;                        // asm 0x553696
    this->production_queue_size = 0;                   // asm 0x5536A4 (WORD)
    this->production_queue_count = 0;                  // asm 0x5536AB (WORD)
    this->production_queue_total_units = 0;            // asm 0x5536B2 (WORD)
    this->production_queue_enabled = 1;                // asm 0x5536B9
    this->production_queue_actions = 0;                // asm 0x5536BF
    this->production_queue_change_flag = 0;            // asm 0x5536C5
    this->production_queue_auto_paused = 0;            // asm 0x5536CB
    this->production_queue_need_attr = -1;             // asm 0x5536D1 (WORD)
    this->relic_count = 0;                             // asm 0x5536D8
    this->specific_relic_count = 0;                    // asm 0x5536DE
    this->raider_transform_count = 0;                  // asm 0x5536E4
    this->wonder_node = 0;                             // asm 0x5536EA-region
    this->default_frame = 0;                           // asm 0x5536F0
    this->desolid_flag = 0;                            // asm 0x5536F6
    this->pending_order = 0;                           // asm 0x5536FC
    this->snow_flag = 0;                               // asm 0x553702
    this->mEndpoint1.x = 0.0f;                         // asm 0x553708-0x553726
    this->mEndpoint1.y = 0.0f;
    this->mEndpoint1.z = 0.0f;
    this->mEndpoint2.x = 0.0f;
    this->mEndpoint2.y = 0.0f;
    this->mEndpoint2.z = 0.0f;
    this->mGateLocked = 0;                             // asm 0x553734
    this->mCloseTimer = 0.0f;                          // asm 0x55373A
    this->building_terrain_type = 0xFF;                // asm 0x553740
    this->semi_asleep = 0;                             // asm 0x553747
    this->DoppleInstalled = 0;                         // asm 0x55374D-region
    for (size_t i = 0; i < _countof(this->linked_child); ++i)   // asm 0x553759-0x55376F
        this->linked_child[i] = 0;
    this->gather_point_target = -1;                    // asm 0x553775
    this->gather_point_target_master = -1;             // asm 0x55377B (WORD)
    this->gather_point_exists = 0;                     // asm 0x553788 (@+0x214)
    this->gather_point_x = 0;                          // asm 0x55379A (@+0x218)
    this->gather_point_y = 0;                          // asm 0x553794 (@+0x21C)
    this->gather_point_z = 0;                          // asm 0x55378E (@+0x220)
    if (do_setup != 0)
        TRIBE_Building_Object::setup_read(infile, gworld);   // asm 0x5537A6 (:3916)
    TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;
    __int16 object_group = master->object_group;        // asm 0x5537AB-0x5537AE
    if (object_group != 34 && object_group != 36        // asm 0x5537B2-0x5537BC
        && this->desolid_flag == 0                     // asm 0x5537BE-0x5537C4
        && (master->object_flags & 4) == 0              // asm 0x5537C6-0x5537CD
        && (this->linked_owner == 0 || object_group == 8))   // asm 0x5537CF-0x5537DB
    {
        // MAP_SIZE: mapsize.cpp:1751 re-points the tile-table disp32
        // (0x5537F2) at mapptr when setMapSizeHooks runs. NOT baked
        // (owner-directed MAP_SIZE rule): the replacement keeps the
        // original's unified_map_offsets base.
        this->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(
            this->owner->doppleganger_creator,         // asm 0x5537F6-0x553804 (@+0x90)
            (RGE_Static_Object*)this,
            (unsigned int*)((int)unified_map_offsets[(int)this->world_y]   // MAP_SIZE - asm 0x5537DD-0x5537FF
                + 4 * (int)this->world_x));
    }
}

// Replacement for TRIBE_Building_Object::destructor. Original:
// @ 0x00553830 (idb_functions.h:3913). Range [0x553830, 0x553A92)
// (lst :566806/:567042), void, no stack args. ABI: __thiscall. Caller:
// the scalar deleting destructor above (lst :566807).
// Decode (asm 0x553830-0x553A92): vfptr store; the doppleganger
// de-registration (remove_doppleganger_check :1493 on owner->
// doppleganger_creator @+0x90, asm 0x553857-0x553867); IF semi_asleep
// @+0x265: RemoveObject (:1125) on owner->visible_object_updator
// @+0x94 and semi_asleep = 0 (asm 0x55386C-0x553885); the linked_child
// sweep (each non-null child's linked_owner @+0x1DC = 0, asm
// 0x55388B-0x5538A6); the linked-owner back-link removal (search
// linked_owner->linked_child[0..3] for this_, null the slot, asm
// 0x5538A8-0x5538C9); the three action-list deleting destructors
// (extra_actions @+0x1D0, research_actions @+0x1D4,
// production_queue_actions @+0x200 - RGE_Action_List vtbl slot 0,
// each then zeroed, asm 0x5538D0-0x553913); empty_production_queue
// (:3957, unhooked); the production_queue free (asm 0x553924 - the
// game's own free; free_internal keeps the game-heap pairing, CRT
// rule) and production_queue = 0; the wonder-node removal (owner->
// world @+0x8C -> wonders @+0x2C0; find_by_id (:2288) == this ->
// remove_node (:2287); wonder_node = 0, asm 0x553932-0x553970); the
// Farm terrain-decay gate (see the FARM_DEAD bake-in below);
// the mROO/tile/linked-owner clear_map_area_reference block (asm
// 0x5539DB-0x553A4A); the snow-sprite removal (IF snow_flag @+0x23C
// == 1: remove_sprite (:564) of master->snow_sprite @+0x1D0 = 464,
// snow_flag = 0, asm 0x553A50-0x553A6B); the runtime Combat
// destructor (HOOKED -> routes).
// SEH fold: chunk 0x644950 -> TRIBE_Combat_Object__destructor (HOOKED,
// routes) - the throw-during-destruction unwind runs the FULL base
// destructor, immediate base level.
TRIBE_Building_Object::~TRIBE_Building_Object()
{
    RGE_Doppleganger_Creator__remove_doppleganger_check(
        this->owner->doppleganger_creator,              // asm 0x553857-0x553861 (@+0x90)
        (RGE_Static_Object*)this);
    if (this->semi_asleep != 0)                         // asm 0x55386C-0x553874 (byte @+0x265)
    {
        RGE_Visible_Object_Updator__RemoveObject(        // :1125
            this->owner->visible_object_updator,        // asm 0x553876-0x55387A (@+0x94)
            (RGE_Combat_Object*)this);
        this->semi_asleep = 0;                          // asm 0x553885
    }
    for (size_t i = 0; i < _countof(this->linked_child); ++i)   // asm 0x55388B-0x5538A6
    {
        if (this->linked_child[i] != 0)                 // asm 0x553896-0x55389A
            this->linked_child[i]->linked_owner = 0;    // asm 0x55389C (child @+0x1DC)
    }
    if (this->linked_owner != 0)                        // asm 0x5538A8-0x5538B0 (@+0x1DC)
    {
        size_t index = 0;                                // asm 0x5538B2-0x5538C5
        while (index < _countof(this->linked_owner->linked_child)
            && this->linked_owner->linked_child[index] != this)
            ++index;
        if (index < _countof(this->linked_owner->linked_child))
            this->linked_owner->linked_child[index] = 0;   // asm 0x5538C9
    }
    if (this->extra_actions != 0)                       // asm 0x5538D0-0x5538D8 (@+0x1D0)
    {
        this->extra_actions->vfptr->__vecDelDtor(this->extra_actions, 1);   // asm 0x5538DA-0x5538DE (slot 0)
        this->extra_actions = 0;                        // asm 0x5538E0
    }
    if (this->research_actions != 0)                    // asm 0x5538E6-0x5538EE (@+0x1D4)
    {
        this->research_actions->vfptr->__vecDelDtor(this->research_actions, 1);   // asm 0x5538F0-0x5538F4
        this->research_actions = 0;                     // asm 0x5538F6
    }
    TRIBE_Building_Object::empty_production_queue();   // asm 0x5538FE (:3957, unhooked)
    if (this->production_queue_actions != 0)            // asm 0x553903-0x55390B (@+0x200)
    {
        this->production_queue_actions->vfptr->__vecDelDtor(this->production_queue_actions, 1);   // asm 0x55390D-0x553911
        this->production_queue_actions = 0;             // asm 0x553913
    }
    if (this->production_queue != 0)                    // asm 0x553919-0x553921 (@+0x1F4)
    {
        free_internal(this->production_queue);          // asm 0x553924 call _free (CRT rule: game-heap pairing)
        this->production_queue = 0;                     // asm 0x55392C
    }
    if (this->wonder_node != 0)                         // asm 0x553932-0x553938 (@+0x22C)
    {
        RGE_Object_List* wonders = this->owner->world->wonders;   // asm 0x55393A-0x55393D (world @+0x8C, wonders @+0x2C0)
        if (wonders != 0
            && RGE_Object_List__find_by_id(wonders, this->id)   // asm 0x55394D-0x553956 (:2288, id @+0x10)
                == (RGE_Static_Object*)this)                // asm 0x553956-0x553958
            RGE_Object_List__remove_node(wonders, (RGE_Static_Object*)this, 0);   // asm 0x55395A-0x55396B (:2287)
        this->wonder_node = 0;                          // asm 0x553970-0x553938
    }
    __int16 master_id = ((TRIBE_Master_Building_Object *)this->master_obj)->id;           // asm 0x553976-0x553979 (word @+0x18)
    TRIBE_World* world = this->owner->world;            // asm @+0x8C (game_state @+0x29, map @+0x34)
    int do_change = 0;
    if (master_id == 357)                                // asm 0x55397D (0x165 = Depleted Farm)
        do_change = (world->game_state == 0);            // asm 0x553947-0x553991 (byte @+0x29)
    else if (master_id == 50 && world->game_state == 0)  // asm 0x553993-0x5539A7 (0x32 = Farm)
    {
        unsigned __int8 terrain = RGE_Map__get_terrain(  // asm 0x5539A9-0x5539BE (:1994; map @+0x34)
            world->map, (int)this->world_x, (int)this->world_y);   // ftol; push order mapcol=x, maprow=y
        do_change = (terrain != 8 && terrain != 31
            && terrain != 228);                          // FARM_DEAD: baked from terrain_gen.cpp:271
                                                         // (onFarmDead3 hooked @0x5539C8 - extends the
                                                         // skip set with terrain 228); patch site retired
    }
    if (do_change != 0)
        TRIBE_Building_Object::change_terrain(27);// asm 0x5539D2-0x5539D6 (:3961, 0x1B)
    if (this->mROOAlreadyCalled == 0 && this->tile != 0 && this->linked_owner == 0)   // asm 0x5539DB-0x5539F0
    {
        TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;   // asm 0x5539F2
        RGE_Map__clear_map_area_reference(               // :1954
            this->owner->world->map,                    // asm 0x553A3F-0x553A47 (world @+0x8C, map @+0x34)
            (int)((double)this->world_x - (double)master->radius_x),    // asm 0x5539F6-0x5539FC (radius_x @+0x3C - the DIRECT 53-bit trunc)
            (int)((double)this->world_y - (double)master->radius_y),    // asm 0x553A01-0x553A09 (radius_y @+0x40)
            (int)((double)master->radius_x + (double)this->world_x - 0.01f),   // asm 0x553A0E-0x553A1C (flt_654978 = float32 0.01 - widened exactly)
            (int)((double)master->radius_y + (double)this->world_y - 0.01f));  // asm 0x553A21-0x553A31
    }
    if (this->snow_flag == 1)                           // asm 0x553A50-0x553A57 (byte @+0x23C)
    {
        RGE_Active_Sprite_List__remove_sprite(           // :564
            this->sprite_list,                          // asm 0x553A62 (@+0x24)
            ((TRIBE_Master_Building_Object *)this->master_obj)->snow_sprite);             // asm 0x553A59-0x553A5C (master @+0x1D0 = 464)
        this->snow_flag = 0;                            // asm 0x553A6B
    }
}

// Replacement for TRIBE_Building_Object::recycle_out_of_game. Original:
// @ 0x00553AA0 (idb_functions.h:3914). Range [0x553AA0, 0x553C37)
// (lst :567051/:567182), void, no stack args. ABI: __thiscall. Virtual:
// vftable slot (lst :567052).
// Decode (asm 0x553AA0-0x553C37): the three action lists go through
// delete_list (:62) here - NOT the deleting destructor (vs the
// destructor's vecDelDtor form): extra_actions @+0x1D0, research_
// actions @+0x1D4, then empty_production_queue (:3957), then
// production_queue_actions @+0x200; the production_queue free + the
// queue-state reset block (size/count/total_units words = 0, enabled
// = 1, change_flag/auto_paused = 0, need_attr word = -1, asm
// 0x553AE4-0x553B1B); the wonder-node removal (same as the destructor,
// asm 0x553B24-0x553B62); the Farm terrain-decay gate (FARM_DEAD
// bake-in below, asm 0x553B68-0x553BC9); the endpoint/gate resets
// (mEndpoint1/2 = 0, mGateLocked = 0, mFirstUpdate = 1, mCloseTimer =
// 0, building_terrain_type = 0xFF - with the snow_flag read saved
// BEFORE the resets, asm 0x553BEE); the snow-sprite removal; then the
// runtime Action recycle (:122 - HOOKED -> routes; the main `actions`
// list cleanup comes from that hook). No SEH.
void TRIBE_Building_Object::recycle_out_of_game()
{

    if (this->extra_actions != 0)                       // asm 0x553AA6-0x553AAE (@+0x1D0)
        RGE_Action_List__delete_list(this->extra_actions);           // asm 0x553AB0 (:62)
    if (this->research_actions != 0)                    // asm 0x553AB5-0x553ABD (@+0x1D4)
        RGE_Action_List__delete_list(this->research_actions);        // asm 0x553ABF (:62)
    TRIBE_Building_Object::empty_production_queue();             // asm 0x553AC6 (:3957, unhooked)
    if (this->production_queue_actions != 0)            // asm 0x553ACB-0x553AD3 (@+0x200)
        RGE_Action_List__delete_list(this->production_queue_actions);// asm 0x553AD5 (:62)
    if (this->production_queue != 0)                    // asm 0x553ADA-0x553AE2 (@+0x1F4)
    {
        free_internal(this->production_queue);          // asm 0x553AE5 (CRT rule: game-heap pairing)
        this->production_queue = 0;                     // asm 0x553AED
        this->production_queue_size = 0;                // asm 0x553AF3 (WORD @+0x1F8)
        this->production_queue_count = 0;               // asm 0x553AFA (WORD @+0x1FA)
        this->production_queue_total_units = 0;         // asm 0x553B01 (WORD @+0x1FC)
        this->production_queue_enabled = 1;             // asm 0x553B08 (byte @+0x1FE)
        this->production_queue_change_flag = 0;         // asm 0x553B0F (byte @+0x204)
        this->production_queue_auto_paused = 0;         // asm 0x553B15 (byte @+0x205)
        this->production_queue_need_attr = -1;          // asm 0x553B1B (WORD @+0x206)
    }
    if (this->wonder_node != 0)                         // asm 0x553B24-0x553B2A (@+0x22C)
    {
        RGE_Object_List* wonders = this->owner->world->wonders;   // asm 0x553B2C-0x553B2F
        if (wonders != 0
            && RGE_Object_List__find_by_id(wonders, this->id)       // asm 0x553B3F-0x553B43 (:2288)
                == (RGE_Static_Object*)this)                        // asm 0x553B48-0x553B4A
            RGE_Object_List__remove_node(wonders, (RGE_Static_Object*)this, 0);   // asm 0x553B4C-0x553B5D (:2287)
        this->wonder_node = 0;                          // asm 0x553B62-0x553B14
    }
    __int16 master_id = ((TRIBE_Master_Building_Object *)this->master_obj)->id;           // asm 0x553B68-0x553B6C (word @+0x18)
    TRIBE_World* world = this->owner->world;            // asm @+0x8C
    int do_change = 0;
    if (master_id == 357)                                // asm 0x553B70 (Depleted Farm)
        do_change = (world->game_state == 0);            // asm 0x553B76-0x553B82 (byte @+0x29)
    else if (master_id == 50 && world->game_state == 0)  // asm 0x553B84-0x553B93 (Farm)
    {
        unsigned __int8 terrain = RGE_Map__get_terrain(  // asm 0x553B98-0x553BAD (:1994)
            world->map, (int)this->world_x, (int)this->world_y);
        do_change = (terrain != 8 && terrain != 31
            && terrain != 228);                          // FARM_DEAD: baked from terrain_gen.cpp:270
                                                         // (onFarmDead2 hooked @0x553BB7 - extends the
                                                         // skip set with terrain 228); patch site retired
    }
    if (do_change != 0)
        TRIBE_Building_Object::change_terrain(27);// asm 0x553BC1-0x553BC5 (:3961, 0x1B)
    this->mEndpoint1.x = 0.0f;                          // asm 0x553BCA-0x553BE8 (@+0x240..0x254)
    this->mEndpoint1.y = 0.0f;
    this->mEndpoint1.z = 0.0f;
    this->mEndpoint2.x = 0.0f;
    this->mEndpoint2.y = 0.0f;
    this->mEndpoint2.z = 0.0f;
    unsigned __int8 snow = this->snow_flag;             // asm 0x553BEE (read BEFORE the resets, byte @+0x23C)
    this->mGateLocked = 0;                              // asm 0x553BF4 (@+0x258)
    this->mFirstUpdate = 1;                             // asm 0x553BFC (@+0x25C)
    this->mCloseTimer = 0.0f;                           // asm 0x553C06 (@+0x260)
    this->building_terrain_type = 0xFF;                 // asm 0x553C0C (@+0x264)
    if (snow == 1)                                       // asm 0x553BFA-0x553C14 (saved flags)
    {
        RGE_Active_Sprite_List__remove_sprite(           // :564
            this->sprite_list,                          // asm 0x553C1F (@+0x24)
            ((TRIBE_Master_Building_Object *)this->master_obj)->snow_sprite);             // asm 0x553C16-0x553C19 (@+0x1D0)
        this->snow_flag = 0;                            // asm 0x553C28
    }
    RGE_Action_Object::recycle_out_of_game();   // asm 0x553C30 (:122 - HOOKED, routes)
}

// ============================================================================
// BD1' batch (2026-12-02): the power/gate/getter family - 16 functions.
// Ground = the .lst/binary + the idb prototypes (the tier fully exported,
// idb_functions.h:3905+; 76/76 runtime constants, 0 address mismatches).
// Every body .c-cross-checked (the one artifact = modify's (__int64) ftol
// rendering, corrected per the modify-family rule).
// ============================================================================

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::is_powered. Original: @ 0x00553150
// [0x553150, 0x553173), u8 __thiscall + 1 stack arg (retn 4), idb :3905.
// The linked-owner delegation: a chained building answers via its owner
// building's slot 21; else the Static base. Vtbl walk: slot 21 = +0x54
// (.rdata:00663110).
// ----------------------------------------------------------------------------
unsigned __int8 TRIBE_Building_Object::is_powered(unsigned __int8 flag)
{

    TRIBE_Building_Object* linked = this->linked_owner;              // asm 0x553150 (mov eax,[ecx+1DCh] = 476)
    if (linked != 0)                                                   // asm 0x553156-0x553158 (test eax,eax; jz)
        return linked->is_powered(flag);                // asm 0x55315A-0x553166 (slot 21 = +0x54; the member's int flag = the promoted stack slot)
    return RGE_Static_Object::is_powered(flag);   // asm 0x553169-0x553173 (the base constant; ecx = this untouched)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::do_i_care_about_power. Original: @ 0x00553180
// [0x553180, 0x553191), u8 __thiscall (retn 0 - both exits are the tail
// forms), idb :3906. Slot 22 = +0x58.
// ----------------------------------------------------------------------------
unsigned __int8 TRIBE_Building_Object::do_i_care_about_power()
{

    TRIBE_Building_Object* linked = this->linked_owner;              // asm 0x553180
    if (linked != 0)                                                   // asm 0x553186-0x553188
        return linked->do_i_care_about_power();           // asm 0x55318A-0x55318E (slot 22 = +0x58; the TAIL dispatch, eax = the u8 result)
    return RGE_Static_Object::do_i_care_about_power();   // asm 0x553191 (the tail-jmp constant)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::getGateLocked. Original: @ 0x005533E0
// [0x5533E0, 0x5533E6), int __thiscall (retn 0), idb :3909.
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::getGateLocked()
{

    return this->mGateLocked;                                         // asm 0x5533E0 (mov eax,[ecx+258h] = 600)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::give_building_attribute_to_owner. Original:
// @ 0x005544B0 [0x5544B0, 0x554505), void __thiscall (retn 0), idb :3918.
// The build-completion refund: for each of the three attribute slots, if the
// master flags the attribute mode >= 4 and the id is non-negative, bank the
// amount into the owner via the PLAYER vtbl slot 32 (add_attribute_num).
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::give_building_attribute_to_owner()
{

    TRIBE_Building_Object* this_local = this;                         // asm 0x5544B5 (the ecx spill var_4)
    for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this_local->master_obj)->attribute_flag); ++i)   // asm 0x5544C5-0x5544FE (edi; ebp = 122+2i; esi = 128+4i; until esi >= 140 - the declared [3] dimension)
    {
        TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this_local->master_obj;   // asm 0x5544C5 (mov eax,[ecx+14h]; the per-iteration re-read)
        if (master->attribute_flag[i] < 4)                             // asm 0x5544C8 (cmp byte ptr [eax+edi+98h], 4; jb - u8 UNSIGNED)
            continue;                                                  // asm loc_5544F1
        __int16 attr_id = master->attribute_type_held[i];              // asm 0x5544D2 (mov dx,[eax+ebp]; the i16 @122+2i)
        if (attr_id < 0)                                               // asm 0x5544D6 (test dx,dx; jl - SIGNED)
            continue;
        TRIBE_Player* owner = this_local->owner;                       // asm 0x5544DB (mov ecx,[ecx+18h])
        float amount = master->attribute_amount_held[i];               // asm 0x5544DE (mov eax,[esi+eax]; the float dword @128+4i)
        owner->vfptr->add_attribute_num(owner, attr_id, amount, 0);    // asm 0x5544E1-0x5544E7 (slot 32 = +0x80, the TC10 map; the member: i16, float, u8)
        this_local = this;                                            // asm 0x5544ED (the ecx restore)
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::destroy_obj. Original: @ 0x00554510
// [0x554510, 0x55456B), void __thiscall (retn 0), idb :3919.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::destroy_obj()
{

    if (this->semi_asleep != 0)                                       // asm 0x554513-0x55451B (+0x265 = 613)
    {
        this->semi_asleep = 0;                                        // asm 0x55451F
        RGE_Static_Object::set_sleep_flag(0);   // asm 0x55451D-0x554526 (the flag pushed before the store - the scheduled order, value-identical)
        RGE_Visible_Object_Updator__RemoveObject(this->owner->visible_object_updator,
            (RGE_Combat_Object *)this);                               // asm 0x55452B-0x554535 (owner+0x94)
    }
    if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                                      // asm 0x55453A-0x55453E (+0x58 == 2)
        take_building_attribute_from_owner();       // asm 0x554540-0x554544 (slot 256 = +0x400, the named dispatch; the vtbl has 258 slots)
    RGE_Action_Object::destroy_obj();        // asm 0x55454C (the base constant; ecx = this)
    RGE_Doppleganger_Creator__remove_doppleganger_check(this->owner->doppleganger_creator,
        (RGE_Static_Object *)this);                                   // asm 0x554551-0x55455B (owner+0x90)
    this->DoppleInstalled = 0;                                        // asm 0x554560 (+0x270 = 624)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::modify. Original: @ 0x00555F40
// [0x555F40, 0x555F67), void __thiscall + 2 stack args (retn 8), idb :3931.
// flag 17 = the facet store; everything else delegates to the Combat base.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::modify(float amount, unsigned __int8 flag)
{

    if (flag == 17)                                                    // asm 0x555F45-0x555F49 (cmp al,11h; jz)
        this->facet = (unsigned __int8)(int)amount;                   // asm 0x555F5A-0x555F63 (fld; __ftol = float->int32; mov [esi+45h],al - the byte store; the .c's (__int64) = the known ftol rendering artifact)
    else
        TRIBE_Combat_Object::modify(amount, flag);   // asm 0x555F4B-0x555F51 (the base constant - unowned, routes)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::transform. Original: @ 0x00555F70
// [0x555F70, 0x555F7A), void __thiscall + 1 stack arg (retn 4), idb :3932.
// The pure forwarder.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::transform(RGE_Master_Static_Object* obj)
{

    TRIBE_Combat_Object::transform(obj);   // asm 0x555F74-0x555F75 (ecx = this untouched)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::cancel_object. Original: @ 0x00556250
// [0x556250, 0x556260), void __thiscall (retn 0), idb :3935.
// Stashes the current build progress, flags the user release, and tails into
// cancel_build. Both percent fields = u8 (curr_damage_percent@68,
// save_damage_percent@460) - the 1-byte asm copy = the plain field copy.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::cancel_object()
{

    unsigned __int8 v = this->curr_damage_percent;                    // asm 0x556250 (mov al,[ecx+44h] = 68)
    this->user_released = 1;                                          // asm 0x556253 (+0x1BC = 444)
    this->save_damage_percent = v;                                    // asm 0x55625A (+0x1CC = 460)
    TRIBE_Building_Object::cancel_build();   // asm 0x556260 (the tail-jmp constant; ecx = this)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::set_angle. Original: @ 0x005567C0
// [0x5567C0, 0x5567CF), void __thiscall (retn 0), idb :3936.
// Walls (group 6) never rotate; everything else takes the Moving ancestor.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::set_angle()
{

    if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group == 6)                          // asm 0x5567C0-0x5567C8 (cmp word ptr [eax+1Eh],6 - group 6 = WALL, the registry)
        return;                                                        // asm locret_5567CF
    RGE_Moving_Object::set_angle();          // asm 0x5567CA (the ancestor constant)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::extra_arrow_count. Original: @ 0x00557ED0
// [0x557ED0, 0x557EF7), int __thiscall (retn 0), idb :3937.
// The UI's extra-arrows count: the volley progress minus one, clamped to the
// master's volley capacity. Caller: TRIBE_Panel_Object::draw (the .lst XREF).
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::extra_arrow_count()
{

    int fired = (int)this->current_volley_fire_amount;                // asm 0x557ED3-0x557ED9 (fld [esi+1B0h] = 432; __ftol)
    TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;          // asm 0x557EDE
    int max_attacks = master->max_attacks_in_volley;                   // asm 0x557EE4 (mov dl,[ecx+1A8h] = 424; the u8)
    if (fired > max_attacks)                                           // asm 0x557EEC-0x557EEE (cmp/jle - SIGNED)
        fired = max_attacks;
    if (fired > 0)                                                     // asm 0x557EF2-0x557EF4 (test/jle)
        --fired;                                                       // asm 0x557EF6
    return fired;
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::garrisoned_count. Original: @ 0x005582A0
// [0x5582A0, 0x5582B1), int __thiscall (retn 0), idb :3963.
// The Combat base count minus the raider transforms held in the building.
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::garrisoned_count()
{

    int n = TRIBE_Combat_Object::garrisoned_count();   // asm 0x5582A3 (the base constant - unowned, routes)
    return n - this->raider_transform_count;                          // asm 0x5582A8-0x5582AF (+0x210 = 528)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::have_action. Original: @ 0x0055582C0
// [0x5582C0, 0x5582E7), u8 __thiscall (retn 0), idb :3970.
// ----------------------------------------------------------------------------
unsigned __int8 TRIBE_Building_Object::have_action()
{

    if (RGE_Action_List__have_action(this->actions))                  // asm 0x5582C3-0x5582D0 (actions @+0x13C = 316)
        return 1;                                                      // asm 0x5582D2
    return (unsigned __int8)(RGE_Action_List__have_action(this->production_queue_actions) != 0);   // asm 0x5582D6-0x5582E3 (+0x200 = 512; setnz)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::isGateOpenable. Original: @ 0x005582F0
// [0x5582F0, 0x55834F), int __thiscall + 1 stack arg (retn 4), idb :3971.
// The mutual-ally gate test for opening a gate (group 8) with a wired
// open/close id, unlocked. NOTE: the live binary carries the cheat-era
// 14-byte entry optimization at 0x5582F0 (core.cpp, is_gate_openable_patch)
// - semantically the vanilla's first two gates, dead under this hook, the
// writeData retired (the entry-fight class).
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::isGateOpenable(int playerID)
{

    TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;          // asm 0x5582F4
    if (master->object_group != 8)                                     // asm 0x5582F7-0x5582FC (group 8 = GATE, the registry)
        return 0;
    if (master->open_close_id == -1)                                   // asm 0x5582FE-0x558306 (i16 @+0x20E = 526; == 0xFFFF)
        return 0;
    if (this->mGateLocked == 1)                                       // asm 0x558308-0x55830F (@+0x258 = 600)
        return 0;
    TRIBE_Player* owner = this->owner;                                // asm 0x558311
    if (!owner->vfptr->isAlly(owner, playerID))                        // asm 0x558318-0x558320 (slot 9 = +0x24, the TC10 map)
        return 0;
    TRIBE_Player* other = owner->world->players[playerID];             // asm 0x558322-0x558331 (owner+0x8C = world; world+0x4C = players, the TC10 map)
    if (!other->vfptr->isAlly(other, owner->id))                       // asm 0x558331-0x55833F (owner+0xA0 = 160)
        return 0;
    return 1;                                                          // asm 0x558341-0x558348
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::setGateLocked. Original: @ 0x00558360
// [0x558360, 0x558383), void __thiscall + 1 stack arg (retn 4), idb :3969.
// Locking a gate also stamps the world time (the last-move stamp).
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::setGateLocked(int v)
{

    this->mGateLocked = v;                                            // asm 0x558364-0x558367 (@+0x258 = 600)
    if (v == 1)                                                        // asm 0x558364 (cmp eax,1; jnz skips)
        this->lastMoveTimeValue = (*base_game)->world->world_time;    // asm 0x55836F-0x55837D (base_game -> world @+0x420 -> world_time @+0x10, the TC10 map; this+0x124 = 292)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::getLinkedChild. Original: @ 0x005586B0
// [0x5586B0, 0x5586D1), int __thiscall + 1 stack arg (retn 4), idb :3975.
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::getLinkedChild(int childNumber)
{

    if (childNumber < 0 || childNumber >= (int)_countof(this->linked_child))   // asm 0x5586B4-0x5586BB (jl / cmp eax,4 / jge - the declared linked_child[4] dimension)
        return -1;                                                     // asm loc_5586CE (or eax,-1)
    TRIBE_Building_Object* child = this->linked_child[childNumber];   // asm 0x5586BD (+0x1E0 = 480)
    if (child == 0)                                                    // asm 0x5586C6
        return -1;
    return child->id;                                                  // asm 0x5586C8 (mov eax,[eax+10h] - id @+0x10 = 16, the object id offset)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::new_sprite. Original: @ 0x00559DF0
// [0x559DF0, 0x559DFA), void __thiscall + 1 stack arg (retn 4), idb :3981.
// The pure forwarder.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::new_sprite(RGE_Sprite* nsprite)
{

    TRIBE_Combat_Object::new_sprite(nsprite);   // asm 0x559DF4-0x559DF5
}

// ============================================================================
// BD2' batch (2026-12-02): the production-queue family + the attribute
// take-back - 9 functions. Ground = the .lst/binary + the idb prototypes
// (:3917, :3952-:3959); every body .c-cross-checked. The queue state:
// production_queue (the Production_Queue_Record* array @500, the {i16
// master_id, i16 unit_count} records), production_queue_size (the capacity
// @504), production_queue_count (@506), production_queue_total_units (@508,
// the cap 15), production_queue_actions (@512), production_queue_enabled
// (@510), production_queue_auto_paused (@517), production_queue_change_flag
// (@516), production_queue_need_attr (@518, the -1 sentinel). The pop
// bookkeeping = attribute [80] Queued Units (the registry) via the PLAYER
// vtbl slot 32; the notify types: 132 = the queue-full, 125 = the need-attr
// cleared, 124 = the need-attr set, 127 = the queue changed (all registry
// candidates).
// ============================================================================

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::take_building_attribute_from_owner. Original:
// @ 0x00554410 [0x554410, 0x5544A0), void __thiscall (retn 0), idb :3917.
// The destruction take-back: for each of the three attribute slots, if the
// master flags the mode >= 4 (u8) and the id is non-negative (i16), revoke
// the amount from the owner via the PLAYER vtbl slot 32. THE STOREMODE FOLD:
// the cheat hook at 0x554429 (onBuildingDestruction) adds the mode == 8 skip
// - a "stored" building keeps its attribute on destruction (the retired
// storemode.cpp hook). The tail: attribute_type_held == 4 (Population
// Headroom - the housing provider) revokes the held amount and releases the
// slot via the TRIBE vtbl slot 62 (set_attribute, +0xF8, the TC10 map).
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::take_building_attribute_from_owner()
{

    for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this->master_obj)->attribute_flag); ++i)   // asm 0x554426-0x554468 (edi; ebp = 122+2i; esi = 128+4i; until esi >= 140 - the declared [3] dimension)
    {
        TRIBE_Master_Building_Object* master = (TRIBE_Master_Building_Object *)this->master_obj;              // asm 0x554426 (mov eax,[edi+14h]; the per-iteration re-read)
        if (master->attribute_flag[i] < 4 || master->attribute_flag[i] == 8)   // asm 0x554429-0x554431 (cmp byte ptr [eax+ebp+98h], 4; jb - u8 UNSIGNED; the == 8 arm = the storemode patch folded)
            continue;                                                          // asm loc_554457
        __int16 attr_id = master->attribute_type_held[i];                      // asm 0x554433-0x554437 (mov dx,[ecx+eax]; the i16 @122+2i)
        if (attr_id < 0)                                                       // asm 0x55443B-0x55443E (test dx,dx; jl - SIGNED)
            continue;
        TRIBE_Player* owner = this->owner;                                    // asm 0x554440
        owner->vfptr->add_attribute_num(owner, attr_id,
            -master->attribute_amount_held[i], 0);                             // asm 0x554443-0x554451 (slot 32 = +0x80; the float @128+4i; fchs = the exact sign flip, the m32 store-round identity)
    }
    if (this->attribute_type_held == 4)                                       // asm 0x55446E-0x554473 (the i16 @+0x5C = 92)
    {
        TRIBE_Player* owner = this->owner;                                    // asm 0x554475
        owner->vfptr->add_attribute_num(owner, 4,
            -this->attribute_amount_held, 0);                                 // asm 0x554478-0x554487 (the float @+0x54 = 84)
        set_attribute(-1, 0);                             // asm 0x55448D-0x554495 (slot 62 = +0xF8)
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::add_to_production_queue. Original: @ 0x00557270
// [0x557270, 0x557439), void __thiscall + 2 stack args (retn 8), idb :3952.
// The cap gate (total >= 15 -> the notify 132), the count clamp, the
// pay-retry loop (the failed attempts never charge), the Queued-Units pop
// reservation, the same-master tail merge or the append with the
// grow-by-10 array, the change_flag epilogue. Callers:
// TRIBE_Command__do_command_make / do_command_queue.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::add_to_production_queue(__int16 master_id, __int16 unit_count)
{

    if (this->production_queue_total_units >= 15)                     // asm 0x557276-0x557281 (cmp ax,0Fh; jl proceeds)
    {
        (*base_game)->vfptr->notification(*base_game, 132, this->owner->id, master_id, 0, 0);   // asm 0x557283-0x5572A4 (the base_game slot 17 = +0x44; 132 = the queue-full)
        return;                                                        // asm 0x5572A7-0x5572AB
    }
    __int16 count = unit_count;                                        // asm 0x5572AE
    if (unit_count + this->production_queue_total_units > 15)          // asm 0x5572B2-0x5572BD (the movsx pair; the SIGNED sum/jle)
        count = (__int16)(15 - this->production_queue_total_units);    // asm 0x5572BF-0x5572C4 (edi = 0Fh - eax)
    __int16 paid = 0;
    int paid_ok = 0;
    while (1)                                                          // asm 0x5572D1-0x557315 (the pay-retry: the first attempt charges `count`, the failures decrement and retry)
    {
        if (TRIBE_Player__pay_obj_cost(this->owner, master_id, (float)count, 1))
        {
            paid = count;                                              // asm 0x55730D-0x55730F (jnz -> the proceed; the paid = the charged count, the degenerate 0 included)
            paid_ok = 1;
            break;
        }
        if (count <= 1)                                                // asm 0x5572E8/0x557315 (cmp di,1; jle/jg)
        {
            return;                                                    // asm loc_557435
        }
        --count;                                                       // asm 0x5572F2 (dec edi)
    }
    if (!paid_ok)                                                      // asm 0x557317 -> loc_557435 (all attempts failed - nothing charged)
        return;
    TRIBE_Player* owner = this->owner;                                // asm 0x55731E/0x55733A
    float queued_pop = TRIBE_Player__unit_pop_count(owner, master_id) * (float)count;   // asm 0x557321-0x55733D (unit_pop_count; fimul count - the integer operand at 53-bit; the double form = bit-identical)
    owner->vfptr->add_attribute_num(owner, 80, queued_pop, 0);         // asm 0x557340-0x557342 (slot 32 = +0x80; 80 = Queued Units, the registry)
    __int16 n = this->production_queue_count;                         // asm 0x557348 ([esi+1FAh])
    if (n > 0 && this->production_queue[n - 1].master_id == master_id)   // asm 0x55734F-0x557365 (the same-master tail merge)
    {
        this->production_queue[n - 1].unit_count = (__int16)(this->production_queue[n - 1].unit_count + count);   // asm 0x557367 (add [ecx-2],di)
        this->production_queue_total_units = (__int16)(this->production_queue_total_units + count);               // asm 0x55736B
        ++this->production_queue_change_flag;                          // asm loc_55742F
        return;
    }
    if (n == this->production_queue_size)                             // asm 0x557377-0x557381 (cmp ax,cx)
    {
        Production_Queue_Record* grown = (Production_Queue_Record*)calloc_internal(
            this->production_queue_size + 10, sizeof(Production_Queue_Record));   // asm 0x557383-0x557393 (the +10 slots; the 4-byte records)
        if (grown == 0)                                                 // asm 0x557396-0x557398
            return;                                                    // asm loc_557435
        if (this->production_queue != 0)                              // asm 0x55739E-0x5573A6
        {
            for (__int16 j = 0; j < this->production_queue_size; ++j)  // asm 0x5573A8-0x5573DF (the i16 counter; the pair copy)
            {
                grown[j].master_id = this->production_queue[j].master_id;           // asm 0x5573B3-0x5573C4
                grown[j].unit_count = this->production_queue[j].unit_count;         // asm 0x5573C8-0x5573D3
            }
            free_internal(this->production_queue);                     // asm 0x5573E1-0x5573ED
        }
        this->production_queue_size = (__int16)(this->production_queue_size + 10);   // asm 0x5573F0
        this->production_queue = grown;                                // asm 0x5573F8
    }
    this->production_queue[n].master_id = master_id;                   // asm 0x5573FE-0x55740B
    this->production_queue[n].unit_count = count;                      // asm 0x55740F-0x55741C
    this->production_queue_total_units = (__int16)(this->production_queue_total_units + count);           // asm 0x557421
    this->production_queue_count = (__int16)(n + 1);                   // asm 0x557428 (inc word)
    ++this->production_queue_change_flag;                              // asm 0x55742F (inc byte [esi+204h])
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::remove_from_production_queue. Original: @ 0x00557440
// [0x557440, 0x557593), void __thiscall + 2 stack args (retn 8), idb :3953.
// The tail-first master_id scan, the per-unit reimburse, the Queued-Units
// revocation, the entry decrement, the exhausted-entry shift, and the
// position-0 block (the notify 125 + need_attr = -1 + the action list
// delete). Caller: TRIBE_Command__do_command_queue.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::remove_from_production_queue(__int16 master_id, __int16 unit_count)
{

    __int16 n = this->production_queue_count;                         // asm 0x557445
    if (n == 0)                                                        // asm 0x55744C-0x55744F
        return;                                                        // asm loc_557590
    __int16 idx = (__int16)(n - 1);                                    // asm 0x557455-0x557459 (dec; js)
    if (idx < 0)
        return;
    Production_Queue_Record* queue = this->production_queue;          // asm 0x55745F (the asm pointer-walk - sub eax,4 - transcribed as the indexed form; the element = the verified {i16,i16} record)
    while (queue[idx].master_id != master_id)                          // asm 0x557468-0x557470
    {
        if (--idx < 0)                                                 // asm 0x557472-0x557478
            return;
    }
    __int16 remove_n = unit_count;                                     // asm 0x557485-0x55748E (the clamp)
    if (remove_n > queue[idx].unit_count)
        remove_n = queue[idx].unit_count;
    for (int j = remove_n; j > 0; --j)                                 // asm 0x557490-0x5574AC (ebp; the per-unit reimburse)
        TRIBE_Player__reimburse_obj_cost(this->owner, master_id, 1);  // asm 0x55749C-0x5574A6
    TRIBE_Player* owner = this->owner;                                // asm 0x5574AE-0x5574B3
    float refund_pop = -(TRIBE_Player__unit_pop_count(owner, master_id) * (float)remove_n);   // asm 0x5574B9-0x5574CA (fimul; fchs)
    owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);         // asm 0x5574CD-0x5574CF (slot 32)
    queue[idx].unit_count = (__int16)(queue[idx].unit_count - remove_n);   // asm 0x5574D5-0x5574DB
    ++this->production_queue_change_flag;                             // asm 0x5574E0-0x5574F3 (the cl/inc interleaved with the total store)
    this->production_queue_total_units = (__int16)(this->production_queue_total_units - remove_n);       // asm 0x5574E6
    if (queue[idx].unit_count > 0)                                     // asm 0x557500-0x557506
        return;                                                        // asm loc_557590
    this->production_queue_count = (__int16)(this->production_queue_count - 1);   // asm 0x55750C
    for (__int16 j = idx; j < this->production_queue_count; ++j)      // asm 0x557521-0x55754C (the shift-left; the i16 counter)
    {
        queue[j].master_id = queue[j + 1].master_id;                   // asm 0x557521-0x557534
        queue[j].unit_count = queue[j + 1].unit_count;                 // asm 0x557534-0x557547
    }
    if (idx == 0)                                                      // asm 0x55754E-0x557550
    {
        if (this->production_queue_need_attr != -1)                   // asm 0x557552-0x55755D
        {
            (*base_game)->vfptr->notification(*base_game, 125, this->owner->id,
                this->production_queue_need_attr, 0, 0);              // asm 0x55755F-0x557579 (slot 17; 125 = the need-attr cleared)
            this->production_queue_need_attr = -1;                    // asm 0x55757C
        }
        RGE_Action_List__delete_list(this->production_queue_actions);   // asm 0x557585-0x55758B
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::remove_from_production_queue2. Original: @ 0x005575A0
// [0x5575A0, 0x5576DD), void __thiscall + 1 stack arg (retn 4), idb :3954.
// The flattened-unit-index walk (the per-entry counts) locates the entry; a
// single unit is reimbursed and revoked; the position-0 block as above.
// Caller: TRIBE_Command__do_command_unit_order.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::remove_from_production_queue2(int position)
{

    __int16 n = this->production_queue_count;                         // asm 0x5575A6
    if (n == 0)                                                        // asm 0x5575AD-0x5575B0
        return;                                                        // asm loc_5576D9
    int flat = 0;                                                      // asm 0x5575BE (ecx)
    __int16 entry = 0;                                                 // asm 0x5575BC (edi)
    int in_entry = 0;                                                  // asm 0x5575C0 (eax)
    while (position != flat)                                           // asm 0x5575C0-0x5575E3
    {
        if (++in_entry >= this->production_queue[entry].unit_count)   // asm 0x5575C4-0x5575D2
        {
            if (++entry >= n)                                          // asm 0x5575D4-0x5575DA
                return;                                                // asm loc_5576D9
            in_entry = 0;                                              // asm 0x5575E0
        }
        ++flat;                                                        // asm 0x5575E2
    }
    TRIBE_Player__reimburse_obj_cost(this->owner,
        this->production_queue[entry].master_id, 1);                  // asm 0x5575E5-0x5575F5 (bx = [ecx+edi*4])
    TRIBE_Player* owner = this->owner;                                // asm 0x5575FA/0x557613
    float refund_pop = -TRIBE_Player__unit_pop_count(owner,
        this->production_queue[entry].master_id);                     // asm 0x5575FD-0x557618 (fchs; NO count multiply = the single unit)
    owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);         // asm 0x55761B-0x55761D (slot 32)
    this->production_queue[entry].unit_count--;                       // asm 0x557623-0x557629
    ++this->production_queue_change_flag;                             // asm 0x55762E-0x557641
    this->production_queue_total_units--;                             // asm 0x557634
    if (this->production_queue[entry].unit_count <= 0)                // asm 0x557647-0x557653
    {
        this->production_queue_count = (__int16)(this->production_queue_count - 1);   // asm 0x557655
        for (__int16 j = entry; j < this->production_queue_count; ++j)   // asm 0x55766A-0x557695 (the shift-left)
        {
            this->production_queue[j].master_id = this->production_queue[j + 1].master_id;   // asm 0x55766A-0x557679
            this->production_queue[j].unit_count = this->production_queue[j + 1].unit_count;   // asm 0x55767D-0x55768A
        }
    }
    if (position == 0)                                                 // asm 0x557697-0x557699 (test ebp,ebp; jnz skips)
    {
        if (this->production_queue_need_attr != -1)                   // asm 0x55769B-0x5576A6
        {
            (*base_game)->vfptr->notification(*base_game, 125, this->owner->id,
                this->production_queue_need_attr, 0, 0);              // asm 0x5576A8-0x5576C2 (slot 17)
            this->production_queue_need_attr = -1;                    // asm 0x5576C5
        }
        RGE_Action_List__delete_list(this->production_queue_actions);   // asm 0x5576CE-0x5576D4
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::unit_in_production_queue. Original: @ 0x005576E0
// [0x5576E0, 0x557734), i16 __thiscall + 1 stack arg (retn 4), idb :3955.
// The flattened walk; the entry's master_id at the position, else -1.
// Caller: TRIBE_Panel_Object::draw_prod_queue.
// ----------------------------------------------------------------------------
__int16 TRIBE_Building_Object::unit_in_production_queue(int position)
{

    __int16 n = this->production_queue_count;                         // asm 0x5576E4
    if (n == 0)                                                        // asm 0x5576EB-0x5576EE
        return -1;                                                     // asm loc_55772C
    int flat = 0;                                                      // asm 0x5576F6
    __int16 entry = 0;                                                 // asm 0x5576F4 (edx)
    int in_entry = 0;                                                  // asm 0x5576F8
    while (position != flat)                                           // asm 0x5576FA-0x557719
    {
        if (++in_entry >= this->production_queue[entry].unit_count)   // asm 0x5576FE-0x55770C
        {
            if (++entry >= n)                                          // asm 0x55770E-0x557714
                return -1;                                             // asm loc_55772C
            in_entry = 0;                                              // asm 0x557716
        }
        ++flat;                                                        // asm 0x557718
    }
    return this->production_queue[entry].master_id;                   // asm 0x55771B-0x557724 (mov ax,[ecx+edx*4])
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::advance_production_queue. Original: @ 0x00557740
// [0x557740, 0x5577E9), void __thiscall (retn 0), idb :3956.
// The front-entry completion: the Queued-Units pop revocation, the unit
// count decrement, the change_flag, the exhausted-entry shift-left. Called
// by update_production_queue.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::advance_production_queue()
{

    if (this->production_queue_count == 0)                            // asm 0x557743-0x55774B
        return;                                                        // asm loc_5577E8
    TRIBE_Player* owner = this->owner;                                // asm 0x557757
    float refund_pop = -TRIBE_Player__unit_pop_count(owner,
        this->production_queue[0].master_id);                         // asm 0x55775D-0x557582 (movsx edx,word ptr [eax]; fchs; NO count multiply)
    owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);         // asm 0x557571-0x557773 (slot 32)
    this->production_queue[0].unit_count--;                           // asm 0x557779-0x557780
    ++this->production_queue_change_flag;                             // asm 0x557784-0x557792
    this->production_queue_total_units--;                             // asm 0x55778A
    if (this->production_queue[0].unit_count > 0)                     // asm 0x557791-0x55779F
        return;                                                        // asm loc_5577E8
    this->production_queue_count--;                                   // asm 0x5577A6
    for (__int16 i = 0; i < this->production_queue_count; ++i)        // asm 0x5577AD-0x5577E6 (the shift-left)
    {
        this->production_queue[i].master_id = this->production_queue[i + 1].master_id;   // asm 0x5577BB-0x5577C6
        this->production_queue[i].unit_count = this->production_queue[i + 1].unit_count;   // asm 0x5577CA-0x5577D9
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::empty_production_queue. Original: @ 0x005577F0
// [0x5577F0, 0x5578BE), void __thiscall (retn 0), idb :3957.
// The full reimburse + the pop revocation per entry, the notify 125 +
// need_attr = -1, the list delete, the counters. Called by the destructor/
// recycle (owned, route) and by update_production_queue (the AI path).
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::empty_production_queue()
{

    for (int i = 0; i < this->production_queue_count; ++i)            // asm 0x5577F7-0x557857 (ebx, the int counter vs the movsx'd count)
    {
        int master_id = this->production_queue[i].master_id;          // asm 0x557802-0x557808 (movsx edi)
        int units = this->production_queue[i].unit_count;             // asm 0x55780C-0x557815
        for (int j = units; j > 0; --j)                                // asm 0x557819-0x557829 (ebp; the do-while form)
            TRIBE_Player__reimburse_obj_cost(this->owner, master_id, 1);   // asm 0x55781D-0x557823
        TRIBE_Player* owner = this->owner;                            // asm 0x55782B
        float refund_pop = -(TRIBE_Player__unit_pop_count(owner, master_id) * (float)units);   // asm 0x55782E-0x557842 (fimul; fchs)
        owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);     // asm 0x557845-0x557847 (slot 32)
    }
    if (this->production_queue_need_attr != -1)                       // asm 0x55785B-0x557866
    {
        (*base_game)->vfptr->notification(*base_game, 125, this->owner->id,
            this->production_queue_need_attr, 0, 0);                  // asm 0x557868-0x557884 (slot 17; the arg4 = 0, the arg5 = 0)
        this->production_queue_need_attr = -1;                        // asm 0x557887
    }
    this->production_queue_count = 0;                                 // asm 0x557890-0x557895
    RGE_Action_List__delete_list(this->production_queue_actions);     // asm 0x557896-0x55789F
    this->production_queue_total_units = 0;                           // asm 0x5578A4-0x5578AA
    ++this->production_queue_change_flag;                             // asm 0x5578A7-0x5578B5 (al; inc)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::update_production_queue. Original: @ 0x005578C0
// [0x5578C0, 0x557B1A), void __thiscall (retn 0), idb :3958. Caller:
// TRIBE_Building_Object::update+620.
// The SEH = the allocation-unwind M11 scoped form (the chunk @0x644990, the
// var_4 state machine collapsed per the work2 precedent). The gates: the
// enabled/count checks; the work_status (slot 252 = +0x3F0) type block
// {102 Make unit, 103 Make tech, 123 Housing, 124 Pack, 125 Unpack} -> the
// auto-pause (102 additionally only for the human: the slot 7
// computerPlayer); then the empty-list make path with the pop feasibility
// chains (the X87 masks: the 41h LE on the cap, the 1h C0-only LT on the
// headroom), the need-attr notify pair (124 set / 125 cleared), and the
// action-list update -> the remove+advance on the completion types 3/1.
// ----------------------------------------------------------------------------
void TRIBE_Building_Object::update_production_queue()
{

    if (this->production_queue_enabled == 0 || this->production_queue_count == 0)   // asm 0x5578DC-0x5578F2 ([esi+1FEh]; [esi+1FAh])
        return;
    __int16 ws_type = 0;
    __int16 ws_a = 0;
    __int16 ws_b = 0;
    if (work_status(&ws_type, &ws_a, &ws_b, 0, 0))   // asm 0x5578F8-0x557915 (slot 252 = +0x3F0; the 3 i16 out-params)
    {
        if (ws_type == RGE_ACTION_TYPE_MAKE_UNIT                       // asm 0x557919-0x557922 (cmp ax,66h - Make unit)
            && this->owner->vfptr->computerPlayer(this->owner) == 0)   // asm 0x557924-0x55792E (the PLAYER vtbl slot 7 = +0x1C)
        {
            this->production_queue_auto_paused = 1;                   // asm 0x55794D-0x557970 ([esi+205h] = 517)
            return;
        }
        if (ws_type == RGE_ACTION_TYPE_MAKE_TECH || ws_type == RGE_ACTION_TYPE_HOUSING
            || ws_type == RGE_ACTION_TYPE_PACK || ws_type == RGE_ACTION_TYPE_UNPACK)   // asm 0x557935-0x55794B (67h Make tech / 7Bh Housing / 7Ch Pack / 7Dh Unpack)
        {
            this->production_queue_auto_paused = 1;
            return;
        }
    }
    this->production_queue_auto_paused = 0;                           // asm 0x557965-0x557970
    RGE_Action_List* actions = this->production_queue_actions;
    if (actions->list == 0)                                            // asm 0x55796B-0x557977 ([eax+8]; test; jnz skips the make)
    {
        double pop_count = TRIBE_Player__unit_pop_count(this->owner,
            this->production_queue[0].master_id);                     // asm 0x55797D-0x55798A (the double-return constant; the original consumes it on the x87 stack with NO m32 store - the double local = the 53-bit capture)
        float* attributes = this->owner->attributes;                  // asm 0x55798F-0x557992 (+0xAC = 172)
        __int16 need = 0;
        if (!X87_LE_NAN((double)attributes[11] + (double)attributes[81] + pop_count,
                (double)attributes[32]))                               // asm 0x557993-0x5579AF (fld [edx+2Ch] = 11 Current Population; fadd [edx+144h] = 81 Training Count; fadd st,st(1) = pop; fcomp [edx+80h] = 32 Bonus Population Cap; test ah,41h = the LE-taken set)
            need = 32;                                                 // asm 0x5579B0-0x5579B2 (fstp st; edi = 20h)
        else if (X87_LT_NAN((double)attributes[4] - (double)attributes[81] - pop_count, 0.0f))   // asm 0x5579B9-0x5579D1 (fld [edx+10h] = 4 Population Headroom; fsub [edx+144h]; fsub st,st(1); fcomp const_f_zero; test ah,1 = the C0-only {<, NaN} set)
            need = 4;                                                  // asm 0x5579D7 (edi = 4)
        if (need != 0)                                                 // asm 0x5579DC (the converge)
        {
            if (this->owner->vfptr->computerPlayer(this->owner) != 0)   // asm 0x5579DC-0x5579E3 (slot 7)
            {
                TRIBE_Building_Object::empty_production_queue();   // asm 0x5579E5-0x5579FC (this batch - routes)
            }
            else
            {
                if (this->production_queue_need_attr != need)          // asm 0x5579FD-0x557A07 (cmp ax,di; jz out)
                {
                    if (this->production_queue_need_attr != -1)        // asm 0x557A0D-0x557A11
                        (*base_game)->vfptr->notification(*base_game, 125, this->owner->id,
                            this->production_queue_need_attr, 0, 0);   // asm 0x557A13-0x557A2F (slot 17; 125)
                    this->production_queue_need_attr = need;           // asm 0x557A35-0x557A3D
                    (*base_game)->vfptr->notification(*base_game, 124, this->owner->id, need, 0, 0);   // asm 0x557A44-0x557A55 (124 = the need-attr set)
                }
            }
            return;                                                    // asm 0x557A58-0x557A68
        }
        if (this->production_queue_need_attr != -1)                   // asm 0x557A69-0x557A76 (cmp dx,-1; jz skips)
        {
            (*base_game)->vfptr->notification(*base_game, 125, this->owner->id,
                this->production_queue_need_attr, 0, 0);              // asm 0x557A78-0x557A93 (slot 17)
            this->production_queue_need_attr = -1;                    // asm 0x557A96
        }
        void* mem = NULL;
        TRIBE_Action_Make_Obj* mk = NULL;
        __try
        {
            mem = operator_new_internal(sizeof(TRIBE_Action_Make_Obj));   // asm 0x557A9E-0x557AA5 (push 50h = 80 = sizeof walked: the base RGE_Action 64 + the obj_id/work_done/unique_id/side_switch tail)
            if (mem != 0)                                               // asm 0x557AAC-0x557AB6
                mk = TRIBE_Action_Make_Obj__TRIBE_Action_Make_Obj2((TRIBE_Action_Make_Obj *)mem,
                    (RGE_Action_Object *)this, this->production_queue[0].master_id, -1, 0);   // asm 0x557AB8-0x557ACD (uniqueID = -1, paid = 0)
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (mk == NULL && mem != NULL)                              // the ctor-throw unwind (the funclet @0x644990)
                operator_delete_internal(mem);
            mk = NULL;
        }
        if (mk != NULL)                                                 // asm 0x557AD1-0x557AD7
            RGE_Action_List__add_action(actions, (RGE_Action *)mk);    // asm 0x557AD9-0x557AE0
    }
    unsigned __int8 upd = actions->vfptr->update(actions);             // asm 0x557AE5-0x557AED (the list's slot 4 = +0x10)
    if (upd == 3 || upd == 1)                                          // asm 0x557AF0-0x557AF6 (cmp al,3; jz / cmp al,1; jnz)
    {
        RGE_Action_List__remove_action(actions);                       // asm 0x557AF8-0x557AFE
        TRIBE_Building_Object::advance_production_queue();   // asm 0x557B03-0x557B05 (this batch - routes)
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::production_queue_status. Original: @ 0x00557B20
// [0x557B20, 0x557B90), int __thiscall + 2 stack args (retn 8), idb :3959.
// The UI/AI status query: the in-flight Make_Obj action (the action_type
// 102 @+4) reports via get_info; else the queue-head fallback.
// Callers: TribeMainDecisionAIModule::getIdleBuilding,
// TRIBE_Panel_Object::draw.
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::production_queue_status(__int16* master_id, __int16* progress)
{

    *master_id = -1;                                                   // asm 0x557B2D (mov word ptr [edi],0FFFFh)
    *progress = 0;                                                     // asm 0x557B32
    TRIBE_Action_Make_Obj* mk = (TRIBE_Action_Make_Obj*)RGE_Action_List__get_action(this->production_queue_actions);   // asm 0x557B37-0x557B42
    if (mk != 0 && mk->action_type == RGE_ACTION_TYPE_MAKE_UNIT)       // asm 0x557B44-0x557B4B (cmp word ptr [eax+4],66h - Make unit)
    {
        TRIBE_Action_Make_Obj__get_info(mk, master_id, progress, 0, 0);   // asm 0x557B4D-0x557B55
        return 1;                                                      // asm 0x557B5C-0x557B5E
    }
    if (this->production_queue_count <= 0)                            // asm 0x557B65-0x557B6D
        return 0;                                                      // asm loc_557B8B
    *master_id = this->production_queue[0].master_id;                 // asm 0x557B6F-0x557B7D ([eax])
    *progress = 0;                                                     // asm 0x557B7D-0x557B81
    return 1;                                                          // asm 0x557B78
}

// ----------------------------------------------------------------------------
// BD3'a batch (2026-12-02): teleport / cancel_build / check.
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::teleport. Original: @ 0x00557040
// [0x557040, 0x5571AF), DOUBLE __thiscall + 3 stack args (retn 0Ch),
// idb :3950 (the rule-h double-return). Caller: TRIBE_Building_Object::update.
// THE X87 DANCE: the base Combat teleport's double result is side-stored as
// m32 (fst var_4, unconditional); the no-tile / linked-owner paths return the
// UNROUNDED st0 passthrough, while the work path returns the m32-ROUNDED
// reload (fld var_4) - two precisions per path, both replicated. THE PRECISE
// BRACKET: the fp:fast build elided the (float) narrowing (the 53-bit QWORD
// reload) and contracted the (double) chains to subss - the bracket restores
// the m32 round and the 53-bit chains.
// ----------------------------------------------------------------------------
#pragma float_control(precise, on, push)
double TRIBE_Building_Object::teleport(float x, float y, float z)
{

    if (this->tile != 0 && this->linked_owner == 0)                  // asm 0x557045-0x557054 (tile@40; linked_owner@476)
    {
        RGE_Map__clear_map_area_reference(this->owner->world->map,   // asm 0x557056-0x5570A1 (master@20; the OLD-position footprint cleared BEFORE the move)
            (int)((double)this->world_x - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x),
            (int)((double)this->world_y - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y),
            (int)((double)this->world_x + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x - 0.01f),
            (int)((double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y + (double)this->world_y - 0.01f));
    }
    // THE BASE RESULT: the original materializes it DIRECTLY as the 24-bit
    // float (fst DWORD var_4 - the single 80->24 round). The C-form below
    // captures it as the double first (the 80->53->24 double-round) - the
    // documented deviation (the MSVC long double = double; the direct store
    // inexpressible; the hazard ~2^-29 per call).
    double base_result = RGE_Combat_Object::teleport(x, y, z);   // asm 0x5570B7 (the double-return base @0x4461E0; routes)
    float volatile var_4 = (float)base_result;                     // asm 0x5570BF (fst DWORD var_4 - the m32 side-store, st0 preserved; the volatile pins the direct 80->24 round - the fp:fast copy-prop elided it into the 80->53->24 double-round)
    if (this->tile == 0 || this->linked_owner != 0)              // asm 0x5570C3-0x5570D3 (the tile/linked RE-READS - the base call may modify them)
        return base_result;                                        // asm loc_5571AC (the epilogue; the st0 = the base result - the caller reads st0 as the double)
    int cx_tile = (int)this->world_x;                                 // asm 0x5570DB-0x5570E0 (world_x @72)
    int cy_tile = (int)this->world_y;                                 // asm 0x5570E5-0x5570EA (world_y @76)
    int x1 = (int)((double)this->world_x - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x);             // asm 0x5570EF-0x5570FA (radius_x @60)
    int y1 = (int)((double)this->world_y - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y);             // asm 0x5570FF-0x557105 (radius_y @64)
    int x2 = (int)((double)this->world_x + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x - (double)0.01f);     // asm 0x557109-0x557118 (fsub flt_654978 = the widened 0.01f bits - the floor trick on the inclusive upper edge)
    int y2 = (int)((double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y + (double)this->world_y - (double)0.01f);     // asm 0x557123-0x557133
    RGE_Map__set_map_area_reference(this->owner->world->map, cx_tile, cy_tile, x1, y1, x2, y2);   // asm 0x557146-0x55715B (map@+0x34; the bool result discarded per the asm)
    // THE GET_UMV PROTOTYPE (the IDB corrected per the IR, the 2026-12-02 regen):
    // the args 4-7 = the four corner tile ints (the asm pushes the ftol values;
    // the callee returns the UMV index byte in al - no pointer derefs).
    this->Multi_Unified_Points = RGE_Map__get_UMV_data_index(this->owner->world->map,
        cx_tile, cy_tile, x1, y1, x2, y2);                         // asm 0x557169-0x557180 (mov [esi+16Ch],al = +364; the four corner tile ints)
    this->Large_Object_Radius = (unsigned __int8)(int)(((double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x
        + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y) * 0.5 + 0.5);           // asm 0x557186-0x5571A5 (+365; const_f_half fmul + fadd)
    return (double)var_4;                                              // asm 0x5571A0-0x5571AC (fld DWORD var_4 - the 24-bit ROUNDED reload; the caller reads st0 as the double)
}
#pragma float_control(pop)

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::cancel_build. Original: @ 0x00556270
// [0x556270, 0x5563DC), void __thiscall (retn 0), idb :3936.
// The refund-fraction ladder (the X87 masks: the 1h C0-only on hp vs 1.0,
// the 41h on the fraction clamp / the hp / the fraction zero-check), the
// build-inventory take-back (the 6-byte Attribute_Cost records), the sleep
// teardown, hp = 0, the desolid destroy, the owner cancelBuild notification
// (the PLAYER vtbl slot 92 = +0x170). THE PRECISE BRACKET: the fp:fast build
// transformed the X87_LE_NAN clamp into minss (the NaN -> 1.0 clamp, where
// the original's test ah,41h skips on NaN and leaves the NaN fraction for
// the zero-check skip) - the bracket restores the comparison forms.
// ----------------------------------------------------------------------------
#pragma float_control(precise, on, push)
void TRIBE_Building_Object::cancel_build()
{

    RGE_Static_Object::set_sleep_flag(0);   // asm 0x556276-0x556278
    if ((this->selected & 1) != 0)                                    // asm 0x55627D-0x556281 (selected@70; test byte [esi+46h],1)
        RGE_Player__unselect_one_object((RGE_Player *)this->owner, (RGE_Static_Object *)this);   // asm 0x556283-0x556287 (:2619; the TRIBE_Player/RGE_Player boundary cast)
    float fraction = 0.0f;                                             // asm loc_556301 (object_state >= RGE_OBJECT_STATE_ACTIVE -> 0.0; cmp/jnb = the u8 unsigned)
    if (this->object_state < RGE_OBJECT_STATE_ACTIVE
        && !X87_LT_NAN(this->hp, 1.0f))                               // asm 0x556292-0x5562A0 (fld hp@60; fcomp const_f_one; test ah,1 = the C0-only {<, NaN} - the update_new drain precedent)
    {
        fraction = (float)(((double)((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required - (double)this->build_pts)
            / (double)((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required);          // asm 0x5562A2-0x5562C4 (fild pts@398; fld st; fsub build_pts@560; fdiv st,st(1); fstp m32 - the ONE store-round; the 53-bit difference divides UNROUNDED)
        if (!X87_LE_NAN(fraction, 1.0f))                               // asm 0x5562C8-0x5562D3 (test ah,41h; jnz skips the clamp)
            fraction = 1.0f;                                           // asm 0x5562D5
    }
    // THE DESOLID OVERRIDE + THE TAKE-BACK: the original's sequential form -
    // the override sets fraction = 1.0, then the fraction > 0 gates the
    // take-back (the asm: loc_5562DD var_8 = 1.0 -> jmp loc_55631C; the
    // loc_55630B fraction <= 0 check -> loc_55636B skip).
    if (this->desolid_flag != 0 && this->hp > 0.0f)                  // asm 0x5562DD-0x5562FF ([esi+235h] = 565; the hp > 0 = test ah,41h; jnz -> loc_55630B)
        fraction = 1.0f;                                               // asm 0x5562F7
    if (!X87_LE_NAN(fraction, 0.0f))                                   // asm 0x55630B-0x55631A (fld fraction; fcomp const_f_zero; test ah,41h; jnz -> loc_55636B skip)
    {
        for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory); ++i)   // asm 0x556320-0x556367 (edi = 0,6,12; cmp 12h - the 6-byte Attribute_Cost records, the declared [3])
        {
            __int16 attr_type = ((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].type;   // asm 0x556323-0x55632B (+380+i*6; test dx,dx; jl = the SIGNED < 0 skips)
            if (attr_type >= 0 && ((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].flag != 0)   // asm 0x556330-0x556339 (the u8 flag @+4 = 384)
            {
                float refund = (float)((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].amount * fraction;   // asm 0x55633B-0x556357 (fild amount; fmul fraction; fstp m32 - the arg)
                TRIBE_Player* owner = this->owner;
                owner->vfptr->add_attribute_num(owner, attr_type, refund, 0);   // asm 0x55634E-0x55635B (slot 32 = +0x80; the reserved-slot staging)
            }
        }
    }
    if (this->semi_asleep != 0)                                       // asm 0x55636B-0x556373 (+0x265 = 613)
    {
        this->semi_asleep = 0;                                        // asm 0x556379
        RGE_Static_Object::set_sleep_flag(0);   // asm 0x556375-0x556380
        RGE_Visible_Object_Updator__RemoveObject(this->owner->visible_object_updator,
            (RGE_Combat_Object *)this);                               // asm 0x556385-0x55638F (owner+0x94)
    }
    unsigned __int8 old_state = this->object_state;                   // asm 0x556394
    this->hp = 0.0f;                                                  // asm 0x556397-0x55639E (+0x3C = 60 - the construction progress)
    if (old_state < 2 && this->desolid_flag != 0)                     // asm 0x55639E-0x5563AA (cmp al,2; jnb skips; [esi+235h]; jz skips)
        destroy_obj();                              // asm 0x5563AC-0x5563B0 (slot 56 = +0xE0 - destroy_obj, the vtbl walk member)
    this->owner->vfptr->cancelBuild(this->owner, 6, -1, 0,
        this->world_x, this->world_y, this->unique_build_id, -1);   // asm 0x5563B6-0x5563D2 (the PLAYER vtbl slot 92 = +0x170; unique_build_id@616)
}
#pragma float_control(pop)

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::check. Original: @ 0x00555F80
// [0x555F80, 0x55612F), int __thiscall + 1 stack arg (retn 4), idb :3933.
// The 8-direction gate-partner locator: for each of the 8 surrounding tiles,
// find the same-owner gate/building and compact it into checks[]. THE .C's
// TAIL MERGES THE TWO COUNTERS INTO ONE NAME (v5/v13) - the asm keeps them
// separate (var_20 = the slot index, var_C = the found count) - the asm
// decoded as the authority. Caller: TRIBE_Building_Object::connect (unowned,
// routes).
// ----------------------------------------------------------------------------
int TRIBE_Building_Object::check(TRIBE_Building_Object** checks)
{

    RGE_Map* map = this->owner->world->map;                           // asm 0x555F8D-0x555F99 (owner@24, world@140, map@+0x34)
    __int16 x_tile = (__int16)(int)this->world_x;                     // asm 0x555F90-0x555FAA (fld world_x@72; __ftol; the ftol = int, the 16-bit low-word tests)
    __int16 y_tile = (__int16)(int)this->world_y;                     // asm 0x555FA5-0x555FC7 (fld world_y@76; __ftol)
    __int16 width1 = map->map_width - 1;                               // asm 0x555FB3-0x555FB6 (map_width@+8, the i16)
    __int16 height1 = map->map_height - 1;                             // asm 0x555FB7-0x555FBF (map_height@+0xC)
    int found = 0;                                                     // asm var_C
    for (int slot = 0; slot < 8; ++slot)                               // asm 0x556116-0x55611E (the checks[] pointer param: no declared dimension, the asm literal 8 stands)
    {
        checks[slot] = 0;                                              // asm 0x555FDF-0x555FED
        __int16 cx = x_tile;
        __int16 cy = y_tile;
        switch (slot)                                                  // asm 0x555FEF (jmp ds:off_556134[ecx*4] - the 8-case jump table; the ja default = unreachable, slot < 8)
        {
        case 0: cx = x_tile; cy = y_tile - 1; break;                   // asm loc_555FF6
        case 1: cx = x_tile; cy = y_tile + 1; break;                   // asm loc_555FFD + loc_556027 (lea ebp,[eax+1] - the SHARED-LABEL +1: the .c's case-1 goto LABEL_12 merge; the shipped form dropped it - the desync fix)
        case 2: cx = x_tile - 1; cy = y_tile; break;                   // asm loc_556001
        case 3: cx = x_tile + 1; cy = y_tile; break;                   // asm loc_556008
        case 4: cx = x_tile - 1; cy = y_tile - 1; break;               // asm loc_55600F
        case 5: cx = x_tile + 1; cy = y_tile - 1; break;               // asm loc_556017
        case 6: cx = x_tile - 1; cy = y_tile + 1; break;               // asm loc_55601F
        case 7: cx = x_tile + 1; cy = y_tile + 1; break;               // asm loc_556024
        default: break;
        }
        if (cx >= 0 && cx <= width1 && cy >= 0 && cy <= height1)        // asm 0x55602A-0x55604A (the 16-bit signed tests: test bx/bp; cmp vs width1/height1)
        {
            RGE_Tile* tile = &map->map_row_offset[cy][cx];              // asm 0x556076-0x556085 ([map+0xBF18] = map_row_offset; row_offset[cy] + cx*32 - the 32-byte tile stride)
            RGE_Static_Object* hit = RGE_Map__OL_Find_by_master_id(map, tile,
                ((TRIBE_Master_Building_Object *)this->master_obj)->id, -1.0f, -1.0f, 0, 0, 0);          // asm 0x556050-0x55608D (the prototype: theTile, id, x, y, certain_state, object_state, zone_obj)
            if (hit == 0 && ((TRIBE_Master_Building_Object *)this->master_obj)->id == 117)               // asm 0x556091-0x55609D (id@24; 117 = the gate-pair master - the registry candidate)
                hit = RGE_Map__OL_Find_by_group(map, tile, 8);          // asm 0x55609F-0x5560B1 (group 8 = GATE, the registry)
            else if (hit == 0 && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group == 8)   // asm 0x5560B8-0x5560CF (the group @30)
                hit = RGE_Map__OL_Find_by_master_id(map, tile, 117, -1.0f, -1.0f, 0, 0, 0);   // asm 0x5560C3-0x5560E1 (the partner lookup)
            if (hit != 0 && hit->owner == this->owner)                 // asm 0x5560EA-0x5560F4 (the ownership gate)
            {
                checks[slot] = (TRIBE_Building_Object *)hit;            // asm 0x5560F6-0x5560FE (checks[slot], NOT the compacted index - the gaps keep their slots; the idb->class result cast)
                ++found;                                                // asm 0x556101-0x556106
            }
        }
    }
    return found;                                                       // asm 0x556124 (var_C)
}

// ---------------------------------------------------------------------------
// unload_object @0x00556C30 [0x556C30,0x556E74) (lst :572084/:572320, retn
// 0Ch; idb_functions.h:3947). Unloads `unit` at (x, y): the position resolve,
// the sound, the set_location/exit_obj/teleport bracket, then the tasking
// tail keyed on the -1.0f sentinel arguments and the building's gather point.
// JOIN-INBOUND: 7 labels, 1:1 (loc_556D80 x2, loc_556D9E x4, loc_556DAF jmp +
// fall, loc_556DD9 jmp + fall, loc_556E0C x2, loc_556E5C jmp + fall,
// loc_556E6B x1). EXITS: 5 (4x eax=1 @0x556D7D/D9B/E09/E68; eax=0 @0x556E74).
// PARAM-SLOT REUSE: the asm overwrites the x/y param slots with the
// gather-point position (0x556CE4/0x556CF1) BEFORE the target == -1 test -
// the loc_556D9E re-test consumes the overwritten values on the target==-1 /
// object==0 paths and the originals on the earlier paths; x/y stay ONE
// variable each, asm-exact.
// SENTINELS: flt_6545C8 = dd -1.0f; test ah,40h = the C3-only {==, NaN}
// taken set -> X87_EQ_NAN (the is_idle macro row). The goto-free convergence
// of loc_556E0C = the flag form (the reposition_artifact idiom); the D9E/DAF
// conditions land as the documented value-comparison class (comisd + setcc,
// truth-table identical incl. NaN).
// ---------------------------------------------------------------------------
int TRIBE_Building_Object::unload_object(RGE_Static_Object *unit, float x, float y)
{

    float unload_x = x;                                                  // 0x556C33-41
    float unload_y = y;                                                  // 0x556C45-4D
    bool full_reset = false;

    if (!TRIBE_Building_Object::get_unload_position(unit->master_obj, &unload_x, &unload_y))
        return 0;                                                        // loc_556E6B -> 0x556E74

    play_unload_sound();                              // 0x556C6A-6E (slot 1)
    RGE_Static_Object__set_location(unit, unload_x, unload_y, this->world_z); // 0x556C71-81 (:3876)
    unit->exit_obj();                                                    // 0x556C86-8A (slot 85)
    unit->teleport(unload_x, unload_y, this->world_z);                  // 0x556C90-A2 (slot 42; the double discarded @0x556CA8)

    if (X87_EQ_NAN(x, -1.0f))                                            // 0x556CAA-B9 (jz loc_556DAF on ordered !=)
    {
        if (this->gather_point_exists)                                  // 0x556CBF-C7 (+0x214; jz loc_556D9E)
        {
            int gather_target = this->gather_point_target;              // 0x556CCD (+0x224)
            if (gather_target != this->id)                              // 0x556CD6-D8 (jz loc_556D9E)
            {
                x = this->gather_point_x;                               // 0x556CDE-E4 (+0x218 - the slot reuse)
                y = this->gather_point_y;                               // 0x556CE7-F1 (+0x21C)
                if (gather_target != -1)                                 // 0x556CEA-F5 (jz loc_556D9E)
                {
                    RGE_Static_Object *target_obj = RGE_Game_World__object(  // 0x556CFB-D0 (:6086)
                        (RGE_Game_World *)this->owner->world, gather_target);
                    if (target_obj)                                      // 0x556D0C-E (jz loc_556D9E)
                    {
                        UnitAIModule__removeCurrentTarget(
                            RGE_Static_Object__unitAI(unit));            // 0x556D14-1D (:501 / :261)
                        unit->setWaitingToMove(1);                       // 0x556D22-28 (slot 110 = +0x1B8, u8)

                        // Building target: re-drive the task through the target
                        // master's task list; anything else: the plain command.
                        if (((TRIBE_Master_Building_Object *)target_obj->master_obj)->master_type == RGE_MASTER_TYPE_BUILDING)  // 0x556D2E-3D (byte @+4; jnz loc_556D80)
                        {
                            RGE_Task_List *tasks =                        // 0x556D3F-48 (mov eax,[esi+14h]; mov ecx,[eax+104h] - THE UNIT'S OWN master's task list, NOT the target's)
                                ((RGE_Master_Action_Object *)unit->master_obj)->tasks;
                            if (tasks->vfptr->get_target_task(            // 0x556D4E-55 (Task_List vtbl slot 1 = +4; 8 stack args)
                                    tasks,
                                    (RGE_Action_Object *)unit,
                                    (RGE_Master_Action_Object *)unit->master_obj,  // 0x556D53 push eax = THE UNIT'S OWN master (esi+14h), NOT the target's
                                    (RGE_Static_Object *)target_obj,
                                    x, y, 0.0f,
                                    RGE_ACTION_TYPE_ENTER, 0))           // (unit, master, target, x, y, 0, 3, 0)
                            {
                                ((RGE_Action_Object *)unit)->work2(      // 0x556D5C-6B (slot 227 = +0x38C; 7 stack args)
                                    target_obj, x, y, 0.0f, 0, 0,
                                    RGE_ACTION_TYPE_ENTER);              // (target, x, y, 0, 0, 0, 3)
                                return 1;                                // 0x556D71-7D
                            }
                        }
                        unit->do_command(target_obj, x, y, 0.0f);        // loc_556D80: 0x556D80-89 (slot 68 = +0x110)
                        return 1;                                        // 0x556D8F-9B
                    }
                }
            }
        }
        full_reset = X87_EQ_NAN(x, -1.0f);                               // loc_556D9E: 0x556D9E-AD (jnz loc_556E0C on {==, NaN}; the overwritten x)
    }
    if (!full_reset)                                                     // (the DAF skip when D9E already took {==, NaN})
        full_reset = X87_EQ_NAN(y, -1.0f);                               // loc_556DAF: 0x556DAF-BE (jnz loc_556E0C on {==, NaN})
    if (full_reset)                                                      // loc_556E0C (inbounds: D9E / DAF {==, NaN})
    {
        if (RGE_Static_Object__unitAI(unit))                             // 0x556E0C-15 (jz loc_556E5C)
        {
            UnitAIModule *module = RGE_Static_Object__unitAI(unit);      // 0x556E17-19
            module->vfptr->stopObject(module, 1);                        // 0x556E1E-24 (slot 21 = +0x54)
            UnitAIModule__removeCurrentTarget(RGE_Static_Object__unitAI(unit)); // 0x556E27-30
            unsigned __int8 saved_state =
                RGE_Static_Object__unitAI(unit)->stateValue;             // 0x556E35-44 (the x-slot scratch reuse -> named local)
            module = RGE_Static_Object__unitAI(unit);                    // 0x556E48 (the faithful re-fetch)
            module->vfptr->setState(module, saved_state);                // 0x556E4D-56 (slot 49 = +0xC4)
        }
        return 1;                                                        // loc_556E5C -> 0x556E68
    }
    if (RGE_Static_Object__unitAI(unit))                                 // 0x556DC0-C9 (jz loc_556DD9)
        UnitAIModule__removeCurrentTarget(RGE_Static_Object__unitAI(unit));  // 0x556DCB-D4
    unit->setWaitingToMove(1);                                           // loc_556DD9: 0x556DD9-DF (slot 110)
    unit->do_command(0, x, y, 0.0f);                                     // 0x556DE5-F7 (slot 68; (0, x, y, 0))
    return 1;                                                            // 0x556DFD-E09
}

// ---------------------------------------------------------------------------
// damage @0x00556820 [0x556820,0x556B29) (lst :571665/:571963, retn 18h; idb
// :3944). The Building damage: the semi-asleep wake, the linked-owner
// redirect, the base Combat damage (first_call = 1), then the death-score
// pipeline (the razings / kill-value attributes + the per-player ladders)
// and the damaged_lately_timer + the linked-child hp sync.
// JOIN-INBOUND: 13 labels, 1:1 (loc_55684A fall; loc_556883 x3; loc_556906/
// 55692F jmp+fall; loc_556983 loop; loc_55699B x2+fall; loc_5569F1 x2;
// loc_556A2B jmp+fall; loc_556A88 x2; loc_556AA5 jmp+fall; loc_556AAE x2;
// loc_556AED x2; loc_556B06 x9+fall; loc_556B15 loop; loc_556B21 jmp+fall;
// loc_556B28 jmp+fall). EXITS: 2 physical retns (the redirect 0x556880; the
// shared loc_556B28 epilogue).
// LABEL ARITHMETIC (the decode lesson): the IDA esp-frame AUTO-LABELS
// (arg_20) = the raw ENCODING offsets at the defining site, NOT the
// entry-relative frame offsets (the named args = entry-relative). The
// arg_20 reads (0x5569C8 / 0x5569A04, the raw bytes 8B 5C 24 24 = mov ebx,
// [esp+24h], 16 bytes pushed) = entry+14h = THE ATTACKING_OBJECT SLOT =
// THE WALKED-COST ACCUMULATOR (the fstp store at 0x5569A5, the same
// encoding) - the kill-value credit = THE BUILD COST (the TC-damage
// semantics), NOT a past-args read.
// ---------------------------------------------------------------------------
void TRIBE_Building_Object::damage(int weapon_num, RGE_Armor_Weapon_Info *damage, float attack_modifier, RGE_Player *attacking_player, RGE_Static_Object *attacking_object, int first_call)
{

    if (this->semi_asleep)                                              // 0x556823-2B (byte @+0x265)
    {
        this->semi_asleep = 0;                                          // 0x55682F
        RGE_Static_Object::set_sleep_flag(0);   // 0x55682D-36 (:3891, 0x5529A0)
        RGE_Visible_Object_Updator__RemoveObject(                        // 0x55683B-45 (:1125, 0x446450)
            this->owner->visible_object_updator, (RGE_Combat_Object *)this);   // the ladder-prefix downcast (the .c's cast)
    }
    if (first_call != 0 && this->linked_owner != 0)                     // 0x55684A-5A
    {
        this->linked_owner->damage(// 0x55685C-7F (slot 58 = +0xE8; the named dispatch, the explicit this)
            weapon_num, damage, attack_modifier,
            attacking_player, (RGE_Static_Object *)attacking_object, 1);
        return;                                                          // 0x55687F-80
    }
    if (this->hp > 0.0f)                                                // 0x556883-91 (test ah,41h; jnz exits on {<=, NaN} - the literal > MATCH row)
    {
        RGE_Combat_Object__damage(                                       // 0x556897-B5 (0x444820 - OWNED, routes; first_call = 1)
            (RGE_Combat_Object *)this, weapon_num, damage,
            attack_modifier, attacking_player, attacking_object, 1);
        const int owner_id = this->owner->id;                           // 0x5568BA-C5 (the attacking_object slot reuse - the named local)
        if (owner_id > 0 && X87_LT_NAN(this->hp, 1.0f))                 // 0x5568C9-DD (test ah,1 = C0-only = {<, NaN} - the TC-damage gate form)
        {
            if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 82)                             // 0x5568E3-EB (word @+0x18)
                TRIBE_History_Info__add_history_event(                   // 0x5568ED-901 (:4067, 0x561110; the fild/fstp m32 = the float rounding)
                    ((TRIBE_Player *)attacking_player)->history, 7,      // history @+0x23DC (the TRIBE_Player prefix downcast)
                    (float)this->owner->id, 0.0f, 0);
            if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                            // 0x556906-0F (the Monument - the registry)
                TRIBE_History_Info__add_history_event(                   // 0x556911-2A
                    ((TRIBE_Player *)attacking_player)->history, 5,
                    (float)this->owner->id, 0.0f, 0);
            if (this->linked_owner == 0)                                // 0x55692F-37
            {
                const __int16 master_id = ((TRIBE_Master_Building_Object *)this->master_obj)->id;         // 0x55693D-44
                if (master_id != 72 && master_id != 117                  // 0x556944-66 (the no-produce exclusion set - the registry candidates)
                    && master_id != 155 && master_id != 195)
                {
                    double build_cost = 0.0;                             // 0x55696C-74 (the 53-bit fiadd chain)
                    for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory); ++i)   // 0x556978-9F (ecx = 3; the stride-6 Attribute_Cost walk)
                        if (((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].type >= 0      // 0x556983 (word @+0; jl skips)
                            && ((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].flag == 1)  // 0x55698A (byte @+4)
                            build_cost += ((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].amount;  // 0x55698F-97 (movsx + fiadd)
                    const __int16 group = ((TRIBE_Master_Building_Object *)this->master_obj)->object_group;   // 0x5569A1 (word @+0x1E)
                    float kill_value = (float)build_cost;                // 0x5569A5 (fstp m32 = the store-round; the arms re-read it - [esp+24h] = entry+14h with 16 pushed, the raw bytes 8B 5C 24 24 / D9 5C 24 24)
                    if (group == 34 || group == 36)                      // 0x5569A9-B3 (the two-jz OR -> the cannon arm)
                    {
                        attacking_player->vfptr->add_attribute_num(attacking_player, 20, 1.0f, 0);   // 0x5569F1-FE ([20] Units Killed +1)
                        attacking_player->vfptr->add_attribute_num(attacking_player, 170, kill_value, 0);    // 0x556A08-14 ([170] Total Value of Kills += cost)
                        this->owner->vfptr->add_attribute_num(this->owner, 154, 1.0f, 0);  // 0x556A1A-2B ([154] Killed by Others +1)
                    }
                    else                                                 // 0x5569B5-D8 (the non-cannon arm)
                    {
                        attacking_player->vfptr->add_attribute_num(attacking_player, 43, 1.0f, 0);   // 0x5569B5-C6 ([43] Razings +1)
                        attacking_player->vfptr->add_attribute_num(attacking_player, 170, kill_value, 0);    // 0x5569CC-D8 ([170] += cost)
                        this->owner->vfptr->add_attribute_num(this->owner, 155, 1.0f, 0);  // 0x5569DE-A31 ([155] Razed by Others +1)
                    }
                    this->owner->vfptr->add_attribute_num(this->owner, 152, kill_value, 0);    // 0x556A31-3E (the shared tail - [152] Value Killed by Others += cost)
                    const int dead_owner_id = this->owner->id;          // 0x556A44-4D (the fresh re-read)
                    if (dead_owner_id > 0 && dead_owner_id <= 8)         // 0x556A4D-54
                    {
                        const __int16 group2 = ((TRIBE_Master_Building_Object *)this->master_obj)->object_group;   // 0x556A56-5D (the fresh re-read)
                        if (group2 == 34 || group2 == 36)                // 0x556A59-67
                        {
                            attacking_player->vfptr->add_attribute_num(attacking_player, dead_owner_id + 68, 1.0f, 0);   // 0x556A69-79 ([69..76] Killed P1-P8)
                            attacking_player->vfptr->add_attribute_num(attacking_player, dead_owner_id + 109, kill_value, 0);    // 0x556A7E-A8 ([110..117] P1-P8 Kill Value += cost)
                        }
                        else
                        {
                            attacking_player->vfptr->add_attribute_num(attacking_player, dead_owner_id + 117, 1.0f, 0);  // 0x556A69-region ([118..125] P1-P8 Razings)
                            attacking_player->vfptr->add_attribute_num(attacking_player, dead_owner_id + 125, kill_value, 0);    // 0x556AA1-A8 ([126..133] P1-P8 Razing Value += cost)
                        }
                    }
                    const int attacker_id = attacking_player->id;        // 0x556AAE-B4 (the fresh read)
                    if (attacker_id > 0 && attacker_id <= 8)             // 0x556AB7-BD
                    {
                        const __int16 group3 = ((TRIBE_Master_Building_Object *)this->master_obj)->object_group;   // 0x556ABF-C6 (the fresh re-read)
                        if (group3 == 34 || group3 == 36)                // 0x556AC6-D0
                            this->owner->vfptr->add_attribute_num(this->owner, attacker_id + 135, 1.0f, 0);    // 0x556AED-B00 ([136..143] Kills by P1-P8)
                        else
                            this->owner->vfptr->add_attribute_num(this->owner, attacker_id + 143, 1.0f, 0);    // 0x556AD2-E00 ([144..151] Razings by P1-P8)
                    }
                }
            }
        }
        this->damaged_lately_timer = 60;                                // 0x556B06-9 (byte @+0x78; 0x3C)
        for (size_t i = 0; i < _countof(this->linked_child); ++i)       // 0x556B0A-25 (edx = 4)
            if (this->linked_child[i] != 0)                             // 0x556B15-19
                this->linked_child[i]->hp = this->hp;                  // 0x556B1B-1E (the linked-child hp sync)
    }
}

// ---------------------------------------------------------------------------
// save @0x005559E0 [0x5559E0,0x555C89) (lst :570048/:570265, retn 4; idb
// :3929). The Building save: the base Combat save, then the Building
// extension stream (the built/build_pts/unique_build_id/culture head, the
// burn + garrison + relic + gather-point blocks, the linked_owner/
// linked_child id-or-(-1) block, the captured count + the two action lists,
// the production-queue block + its action list, the endpoint/gate/timer
// block, the tail flags). All sizes sizeof-form; the callee constants fold
// (0x55A5E0 the base save - OWNED, routes / 0x406480 the Action_List save /
// 0x4D5790 rge_write).
// THE ORIGINAL'S OWN QUIRK (the .c agrees): mEndpoint1 is written TWICE
// (0x555C00 / 0x555C11, both mov edx, ebx = edi+0x240, the raw 89 D3) -
// mEndpoint2 is NEVER saved. Faithful (the save/load pair is symmetric by
// construction: the loader reads 2x12 into its own slots).
// THE QUEUE GUARD: the asm carries the doubled size > 0 test (0x555B8A /
// 0x555B8E - the IDA note "conditional instruction was optimized away
// because of bx.2>=1") - the redundant-guard collapse (the second test
// subsumed by the loop's own jl), the loop = the .c's do-while form.
// ---------------------------------------------------------------------------
void TRIBE_Building_Object::save(int outfile)
{

    TRIBE_Combat_Object::save(outfile);      // 0x5559EA-EB (0x55A5E0 - OWNED, routes; the ladder-prefix downcast)
    rge_write(outfile, &this->built, sizeof(this->built));             // 0x5559F0-FA (u8 @+0x26D)
    rge_write(outfile, &this->build_pts, sizeof(this->build_pts));     // 0x5559FF-A9 (f32 @+0x230)
    rge_write(outfile, &this->unique_build_id, sizeof(this->unique_build_id));   // 0x555A0E-18 (@+0x268)
    rge_write(outfile, &this->culture, sizeof(this->culture));         // 0x555A1D-27 (u8 @+0x26C)
    rge_write(outfile, &this->burning, sizeof(this->burning));         // 0x555A2C-36 (u8 @+0x1C4)
    rge_write(outfile, &this->last_burn_time, sizeof(this->last_burn_time));   // 0x555A3B-45 (@+0x1C8)
    rge_write(outfile, &this->last_garrison_time, sizeof(this->last_garrison_time));   // 0x555A4A-54 (@+0x1F0)
    rge_write(outfile, &this->relic_count, sizeof(this->relic_count)); // 0x555A59-63 (@+0x208)
    rge_write(outfile, &this->specific_relic_count, sizeof(this->specific_relic_count));   // 0x555A68-72 (@+0x20C)
    rge_write(outfile, &this->gather_point_exists, sizeof(this->gather_point_exists));  // 0x555A77-81 (@+0x214)
    rge_write(outfile, &this->gather_point_x, sizeof(this->gather_point_x));    // 0x555A86-90 (@+0x218)
    rge_write(outfile, &this->gather_point_y, sizeof(this->gather_point_y));    // 0x555A95-9F (@+0x21C)
    rge_write(outfile, &this->gather_point_z, sizeof(this->gather_point_z));    // 0x555AA4-AE (@+0x220)
    rge_write(outfile, &this->gather_point_target, sizeof(this->gather_point_target));  // 0x555AB3-BD (@+0x224)
    rge_write(outfile, &this->gather_point_target_master, sizeof(this->gather_point_target_master));   // 0x555AC2-CC (i16 @+0x228)
    rge_write(outfile, &this->desolid_flag, sizeof(this->desolid_flag));   // 0x555AD1-DB (u8 @+0x235)
    rge_write(outfile, &this->pending_order, sizeof(this->pending_order)); // 0x555AE0-EA (@+0x238)
    int id_value;                                                        // 0x555AEF-B12 (the Buffer arg slot reuse - the named local)
    if (this->linked_owner != 0)                                        // 0x555AEF-F7
        id_value = this->linked_owner->id;                              // 0x555B03-06 (id @+0x10)
    else
        id_value = -1;                                                   // 0x555AF9
    rge_write(outfile, &id_value, sizeof(id_value));                     // 0x555B0A-12 (w4)
    for (size_t i = 0; i < _countof(this->linked_child); ++i)           // 0x555B17-4A (ebp = 4; the stride-4 walk)
    {
        if (this->linked_child[i] != 0)                                 // 0x555B22-30
            id_value = this->linked_child[i]->id;                       // 0x555B32-35
        else
            id_value = -1;                                               // 0x555B28
        rge_write(outfile, &id_value, sizeof(id_value));                 // 0x555B39-41
    }
    rge_write(outfile, &this->captured_unit_count, sizeof(this->captured_unit_count));  // 0x555B4C-56 (u8 @+0x1CD)
    RGE_Action_List__save(this->extra_actions, outfile);                // 0x555B5B-62 (:61, 0x406480)
    RGE_Action_List__save(this->research_actions, outfile);             // 0x555B67-6E
    rge_write(outfile, &this->production_queue_size, sizeof(this->production_queue_size));  // 0x555B73-7F (i16 @+0x1F8)
    for (size_t i = 0; i < this->production_queue_size; ++i)
    {
        rge_write(outfile, &this->production_queue[i].master_id,        // 0x555B93-9D (the stride-4 records; [edx+i*4])
            sizeof(this->production_queue[i].master_id));
        rge_write(outfile, &this->production_queue[i].unit_count,       // 0x555BAA-B8 ([edx+i*4+2])
            sizeof(this->production_queue[i].unit_count));
    }                                                                    // 0x555BBE-C5 (cmp bp, [edi+1F8h]; jl)
    rge_write(outfile, &this->production_queue_count, sizeof(this->production_queue_count));    // 0x555BC7-D1 (i16 @+0x1FA)
    rge_write(outfile, &this->production_queue_total_units, sizeof(this->production_queue_total_units));    // 0x555BD6-E0 (i16 @+0x1FC)
    rge_write(outfile, &this->production_queue_enabled, sizeof(this->production_queue_enabled));    // 0x555BE5-EF (u8 @+0x1FE)
    RGE_Action_List__save(this->production_queue_actions, outfile);     // 0x555BF4-FB (@+0x200)
    rge_write(outfile, &this->mEndpoint1, sizeof(this->mEndpoint1));   // 0x555C00-0C (BVector w12 @+0x240)
    rge_write(outfile, &this->mEndpoint1, sizeof(this->mEndpoint1));   // 0x555C11-17 (THE QUIRK - mEndpoint1 AGAIN; mEndpoint2 never saved)
    rge_write(outfile, &this->mGateLocked, sizeof(this->mGateLocked)); // 0x555C1C-26 (@+0x258)
    rge_write(outfile, &this->mFirstUpdate, sizeof(this->mFirstUpdate));   // 0x555C2B-35 (@+0x25C)
    rge_write(outfile, &this->mCloseTimer, sizeof(this->mCloseTimer)); // 0x555C3A-44 (@+0x260)
    rge_write(outfile, &this->building_terrain_type, sizeof(this->building_terrain_type));  // 0x555C49-53 (u8 @+0x264)
    rge_write(outfile, &this->semi_asleep, sizeof(this->semi_asleep)); // 0x555C58-62 (u8 @+0x265)
    rge_write(outfile, &this->snow_flag, sizeof(this->snow_flag));     // 0x555C67-71 (u8 @+0x23C)
    rge_write(outfile, &this->building_regen_accumulator, sizeof(this->building_regen_accumulator));   // 0x555C76-80 (@+0x274)
}

// ---------------------------------------------------------------------------
// change_ownership @0x00555C90 [0x555C90,0x555F33) (lst :570274/:570550,
// retn 4). The Building change_ownership: the old-owner attribute take-back
// (the master attribute-flag/type/amount tri-array walk), the unexplore,
// the action-list teardown, the dopple removal, the base TC transfer, the
// dopple re-install + the explore on the new owner, the on-build-make
// grants (the master make_new_obj dispatch + the tech), the attribute give
// walk, and the garrison unload/destroy.
// JOIN-INBOUND: 21 labels, 1:1. EXITS: 1 physical retn (the shared
// epilogue pop ecx/ret 4).
// WALKER ARITHMETIC (the corrected census): the master attribute arrays =
// attribute_type_held[3] @122 (i16), attribute_amount_held[3] @128 (f32),
// attribute_flag[3] @152 (u8) - the anchors (movement_type@120, max@140,
// rot@144, mult@148) hold; the earlier "124/132" census = the walker pad
// bug. The flag >= 4 gate = the "attribute mode" (the registry candidate).
// THE MAP_SIZE: the dopple re-install's unified_map_offsets tile address
// (0x555DCC) = the NOT-baked marker (the mapsize.cpp disp32 class) -
// CORRECTED 2026-12-03: mapsize.cpp:1788 DOES patch 0x555DCF (the
// retroactive scan caught it; the BD7 "no write in this range" claim =
// the failed-one-liner class). The marker text at the site updated.
// THE OBJECT_STATE == 2 GATES: the outer (0x555E04) + the faithful live
// re-check before walker2 (0x555E48) - the attribute calls between them
// can mutate the state; the original re-reads.
// ---------------------------------------------------------------------------
void TRIBE_Building_Object::change_ownership(RGE_Player *new_owner)
{

    if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                                        // 0x555C9C-A0 (byte @+0x58; the ACTIVE state)
    {
        for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this->master_obj)->attribute_flag); ++i)   // 0x555CB1-CFA (the 3-iteration walk; edi < 140)
        {
            if (((TRIBE_Master_Building_Object *)this->master_obj)->attribute_flag[i] >= 4)               // 0x555CB4-BB (byte @152+i; jb skips; the registry candidate: the attribute mode)
            {
                const __int16 held_type = ((TRIBE_Master_Building_Object *)this->master_obj)->attribute_type_held[i];   // 0x555CBD-C1 (i16 @122+2i - the corrected census)
                if (held_type >= 0)                                      // 0x555CC5-C8 (test dx,dx; jl skips)
                {
                    const float held_amount = ((TRIBE_Master_Building_Object *)this->master_obj)->attribute_amount_held[i];   // 0x555CCF (f32 @128+4i)
                    this->owner->vfptr->add_attribute_num(this->owner, held_type, -held_amount, 0);   // 0x555CCA-DB (fchs = the negation)
                }
            }
        }
        if (this->attribute_type_held == 4)                             // 0x555CFC-FF (i16 @+0x5C vs 4; the registry candidate: the held-type 4)
        {
            const float negated_amount = -this->attribute_amount_held;  // 0x555D07-D0F (fld [esi+54h]; fchs; fstp)
            this->owner->vfptr->add_attribute_num(this->owner, 4, negated_amount, 0);   // 0x555D12-13
        }
    }
    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING)                                        // 0x555D36-1E (test al,al; jnz skips)
        unexplore_terrain(// 0x555D20-2E (slot 89 = +0x164; the idb member 89 = the binary slot 89)
            (RGE_Player *)this->owner, 1, -1, 0);
    RGE_Action_List__delete_list(this->actions);                        // 0x555D34-3A (actions @+0x13C; :62, 0x4064C0)
    RGE_Action_List__delete_list(this->extra_actions);                  // 0x555D3F-45 (@+0x1D0)
    RGE_Action_List__delete_list(this->research_actions);               // 0x555D4A-50 (@+0x1D4)
    TRIBE_Building_Object::empty_production_queue();                // 0x555D55-57 (OWNED, routes)
    if (this->DoppleInstalled != 0)                                     // 0x555D5C-64 (@+0x270)
        RGE_Doppleganger_Creator__remove_doppleganger_check(             // 0x555D66-70 (:1493, 0x470820)
            this->owner->doppleganger_creator, (RGE_Static_Object *)this);
    if (this->semi_asleep != 0)                                         // 0x555D75-7D (byte @+0x265)
        RGE_Visible_Object_Updator__RemoveObject(                        // 0x555D7F-89 (:1125, 0x446450)
            this->owner->visible_object_updator, (RGE_Combat_Object *)this);
    TRIBE_Combat_Object::change_ownership(new_owner);   // 0x555D92-95 (0x55B820 - OWNED, routes)
    if (this->semi_asleep != 0)                                         // 0x555D9A-A2
        RGE_Visible_Object_Updator__AddObject(                           // 0x555DA4-AB (:1124, 0x4463A0)
            new_owner->visible_object_updator, (RGE_Combat_Object *)this);
    if (this->DoppleInstalled != 0)                                     // 0x555DB0-B8
    {
        const int y_index = (int)this->world_y;                         // 0x555DBA-BD (fld [esi+4Ch]; __ftol)
        const int x_index = (int)this->world_x;                         // 0x555DC2-C7 (fld [esi+48h]; __ftol)
        unsigned int *umv_addr = (unsigned int *)&unified_map_offsets[y_index][x_index];   // 0x555DCC-D6 (the 2D indexed form per the owner review - the Dopple recycle-in precedent; // MAP_SIZE: mapsize.cpp:1788 writeDword(0x555DCF, mapptr) RE-POINTS this disp32 under the big-map mod - the intentional divergence, the never-bake exception. THE BD7 "never patched" claim WAS WRONG - the retroactive scan caught it)
        this->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(    // 0x555DD6-E3 (:1492, 0x470770)
            new_owner->doppleganger_creator, (RGE_Static_Object *)this, umv_addr);   // the ladder-prefix downcast
    }
    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING)                                        // 0x555DE9-EE
        explore_terrain(// 0x555DF0-FE (slot 88 = +0x160; the POST-transfer dispatch)
            (RGE_Player *)this->owner, 1, -1, 0);
    if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                                        // 0x555E04-08 (the outer gate)
    {
        const __int16 make_obj_id = ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_obj;   // 0x555E0E-11 (i16 @+0x1DA = 474)
        if (make_obj_id >= 0)                                            // 0x555E18-1C (cmp 0FFFFh; jle skips the negatives)
        {
            TRIBE_Master_Building_Object *make_master =                  // 0x555E1E-2E (the NEW owner's master_objects @+0x74; the ladder-prefix downcast)
                (TRIBE_Master_Building_Object *)((TRIBE_Player *)this->owner)->master_objects[make_obj_id];
            make_master->vfptr->make_new_obj(make_master,                // 0x555E35-39 (slot 12 = +0x30; the idb member 12 = the binary slot 12)
                (RGE_Player *)this->owner, this->world_x, this->world_y, this->world_z);   // the dual-naming cast
        }
        const __int16 make_tech_id = ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tech;   // 0x555E3C-46 (i16 @+0x1E0 = 480)
        if (make_tech_id >= 0)                                           // 0x555E46-4A
            TRIBE_Player_Tech__do_tech(                                  // 0x555E4F-56 (:5021, 0x5BFEC9)
                ((TRIBE_Player *)this->owner)->tech_tree, make_tech_id);   // tech_tree @+0x1D94 (the .c names the field)
        if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                                    // 0x555E48-5F (THE FAITHFUL LIVE RE-CHECK before walker2)
        {
            for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this->master_obj)->attribute_flag); ++i)   // 0x555E70-B4
            {
                if (((TRIBE_Master_Building_Object *)this->master_obj)->attribute_flag[i] >= 4)           // 0x555E73-7A
                {
                    const __int16 held_type = ((TRIBE_Master_Building_Object *)this->master_obj)->attribute_type_held[i];   // 0x555E7C-80
                    if (held_type >= 0)                                  // 0x555E84-87 (test dx,dx; jl skips)
                    {
                        const float held_amount = ((TRIBE_Master_Building_Object *)this->master_obj)->attribute_amount_held[i];   // 0x555E8C (THE MASTER's amounts - the .c agrees)
                        this->owner->vfptr->add_attribute_num(this->owner, held_type, held_amount, 0);   // 0x555E89-95 (the POST-transfer owner = THE NEW owner; the amount NOT negated)
                    }
                }
            }
            if (this->attribute_type_held == 4)                         // 0x555EB6-BA
                this->owner->vfptr->add_attribute_num(this->owner, 4, this->attribute_amount_held, 0);   // 0x555EB6-C8 (the amount NOT negated)
        }
    }
    if (this->objects != 0)                                             // 0x555ECE-D3 (the RGE_New_Object_List @+0x30)
    {
        for (int i = this->objects->Number_of_objects - 1; i >= 0; --i) // 0x555ED5-F6 (edi = the count - 1; the DESCENDING unload)
            TRIBE_Building_Object::unload_object(// 0x555EE1-F6 (OWNED, routes; the -1/-1 = the gather-point path)
                (RGE_Static_Object *)this->objects->List[i], -1.0f, -1.0f);
    }
    if (this->objects != 0)                                             // 0x555EFE-03
    {
        for (int i = this->objects->Number_of_objects - 1; i >= 0; --i) // 0x555F08-0D (ebx = the count - 1)
        {
            RGE_Static_Object *garrisoned = (RGE_Static_Object *)this->objects->List[i];   // 0x555F0F-14 (the idb->class result cast)
            garrisoned->exit_obj();                                      // 0x555F17-1B (slot 85 = +0x154; the named virtual on the converted class)
            garrisoned->destroy_obj();                                   // 0x555F21-25 (slot 56 = +0xE0)
        }
    }
}

// ---------------------------------------------------------------------------
// setup @0x00553C40 [0x553C40,0x554075) (lst :567187/:567538, retn 14h;
// idb :3915). The Building setup: the Farm snow flag, the built/group head,
// the base TC setup, the type/state set, the build-count decrement, the
// build-pts branch + the construction block (the new_sprite/connect/farm
// terrain/hp), the obstruction relocate + the own-master make, the facet,
// the civ/burn/linked clears, check_destructables, the linked-slot spawn
// loop, the three action lists, the wonder node, the endpoint/gate clears,
// and the scenario sleep block.
// ---------------------------------------------------------------------------
int TRIBE_Building_Object::setup(TRIBE_Master_Building_Object *tobj, RGE_Player *obj_owner, float x, float y, float z)
{

    if (tobj->id == 50)                                                  // 0x553C4D-52 (word @+0x18; 50 = Farm)
    {
        const int x_tile = (int)x;                                       // 0x553C54-5D (fld x; __ftol)
        const int y_tile = (int)y;                                       // 0x553C5D-63
        if (x_tile >= 0 && y_tile >= 0)                                  // 0x553C68-6E
        {
            switch (obj_owner->world->map->map_row_offset[y_tile][x_tile].terrain_type)   // 0x553C70-C1 ([ecx+8C] world, [..+34] map, [map+0xBF18] map_row_offset; the tile @+5)
            {
            case 32:                                                     // 0x553CA8 (the jump-table cases: the .c's ' ','!','"','$','/' = {32,33,34,36,47})
            case 33:
            case 34:
            case 36:
            case 47:
                this->snow_flag = 2;                                    // 0x553CA8-B0 (byte @+0x23C)
                break;
            default:
                break;
            }
        }
    }
    this->built = 0;                                                    // 0x553CAF-B5 (byte @+0x26D)
    if (tobj->object_group == 34 || tobj->object_group == 36)            // 0x553CB5-C7 (word @+0x1E)
        this->built = 1;                                                // 0x553CC9
    TRIBE_Combat_Object::setup(// 0x553CD0-E7 (0x55A110 - OWNED, routes; the ladder-prefix downcast)
        (TRIBE_Master_Combat_Object *)tobj, obj_owner, x, y, z);
    this->type = 80;                                                    // 0x553CF1 (byte @+0x5E)
    this->object_state = RGE_OBJECT_STATE_CONSTRUCTING;                                             // 0x553CF5 (byte @+0x58)
    set_object_state(RGE_OBJECT_STATE_CONSTRUCTING);                            // 0x553CEC-F8 (slot 53 = +0xD4)
    RGE_Player__update_built_object_count((RGE_Player *)this->owner,    // 0x553CFE-0B (:2661, 0x4C4350; the dual-naming cast)
        ((TRIBE_Master_Building_Object *)this->master_obj)->id, -1);
    if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group == 34                            // 0x553D10-17 (jz -> the prebuilt)
        || ((TRIBE_Master_Building_Object *)this->master_obj)->id == 357                                  // 0x553D19-1F (jz -> the prebuilt; 357 = Depleted Farm)
        || ((TRIBE_Master_Building_Object *)this->master_obj)->construction_id != -1)                     // 0x553D21-29 (jnz -> the prebuilt; cid @+0x20C = 524)
    {
        this->build_pts = (float)((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required; // 0x553D84-93 (the fild/fstp-m32; build_pts_required i16 @+0x18E = 398)
    }
    else
    {
        if (((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required > 0)                   // 0x553D2B-32 (word vs 0)
        {
            new_sprite(((TRIBE_Master_Building_Object *)this->master_obj)->construction_sprite);   // 0x553D34-3F (slot 44 = +0xB0; construction_sprite @+0x1CC = 460)
            if (((TRIBE_Master_Building_Object *)this->master_obj)->building_connect_flag != 0)           // 0x553D45-4E (byte @+0x1D4 = 468)
                TRIBE_Building_Object::connect(1);                // 0x553D50-54 (:3934, 0x556160)
            if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 50)                             // 0x553D45-67 (word @+0x18)
                TRIBE_Building_Object::change_terrain(29);        // 0x553D63-67 (:3961, 0x557C10; 0x1D = 29 - the farm-placed terrain)
            if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 34)                   // 0x553D6C-73
                this->hp = 1.0f;                                        // 0x553D75 (@+0x3C)
        }
        this->build_pts = 0.0f;                                         // 0x553D7C
    }
    if (((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required > 0                        // 0x553D99-A0
        && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 34
        && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 36
        && this->own_master == 0                                        // 0x553DB5 (byte @+0x1AE)
        && X87_EQ_NAN(this->build_pts, 0.0f)                            // 0x553DBD-CE (test ah,40h; jz skips - the {==, NaN} proceed)
        && this->desolid_flag == 0)                                     // 0x555DD0-D6 (byte @+0x235)
    {
        (*OBSystem_Land)->vfptr->RemoveObjectObstruction(*OBSystem_Land, (RGE_Static_Object *)this);   // 0x553DD8-E1 (slot 11 = +0x2C; the pointer-to-slot deref; the class->idb arg cast)
        (*OBSystem_Air)->vfptr->RemoveObjectObstruction(*OBSystem_Air, (RGE_Static_Object *)this);     // 0x553DE4-ED
        TRIBE_Master_Building_Object *fresh_master =                     // 0x553DF0-F8 (slot 13 = +0x34; the idb member 13 = make_new_master)
            (TRIBE_Master_Building_Object *)this->master_obj->vfptr->make_new_master(this->master_obj);   // the ladder-prefix downcast
        this->master_obj = (RGE_Master_Static_Object *)fresh_master;    // 0x553DF8 (the base-ward result cast: the master vtbl returns the Building-master-typed; master_obj = the root-typed field)
        this->own_master = 1;                                           // 0x553DFB (byte @+0x1AE)
        fresh_master->radius_z = 0.0f;                                   // 0x553E02 (@+0x44)
        fresh_master->area_effect_object_level = 0;                      // 0x553E05-09 (byte @+0x9B = 155)
        RGE_Doppleganger_Creator__remove_doppleganger_check(             // 0x553E0F-18 (:1493, 0x470820)
            this->owner->doppleganger_creator, (RGE_Static_Object *)this);
        this->DoppleInstalled = 0;                                      // 0x553E1D (@+0x270)
        this->desolid_flag = 1;                                         // 0x553E23
    }
    if (((TRIBE_Master_Building_Object *)this->master_obj)->building_connect_flag == 0                    // 0x553E2A-42
        && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 34
        && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 36)
        this->facet = (unsigned __int8)((TRIBE_Master_Building_Object *)this->master_obj)->building_facet;   // 0x553E44-4A (byte @+0x1D6 = 470 -> facet @+0x45)
    this->culture = (unsigned __int8)gbg_get_civ_override();   // 0x553E4D-51 (slot 2 = +0x8; culture @+0x26C)
    this->burning = 0;                                                  // 0x553E64 (@+0x1C4)
    this->last_burn_time = 0;                                           // 0x553E6A (@+0x1C8)
    this->linked_owner = 0;                                             // 0x553E70 (@+0x1DC)
    for (size_t i = 0; i < _countof(this->linked_child); ++i)           // 0x553E76-7F (the 4-slot clear)
        this->linked_child[i] = 0;
    this->last_garrison_time = 0;                                       // 0x553E8F (@+0x1F0)
    this->building_regen_accumulator = 0;                                   // 0x553E95 (@+0x274)
    TRIBE_World__check_destructables(this->owner->world,                // 0x553E78-AF (:5750, 0x5FF900)
        this->owner->id, ((TRIBE_Master_Building_Object *)this->master_obj)->id, this->world_x, this->world_y, 0);
    this->owner->world->scenario_object_flag = 0;                       // 0x553EC7-ED5 (byte @+0x8C; the clear before the spawn loop - the width-diff CRITICAL catch)
    for (size_t i = 0; i < _countof(tobj->linked_id); ++i)               // 0x553EB7-F61 (var_4 = 4; the linked-slot spawn loop)
    {
        if (tobj->linked_id[i] != -1)                                    // 0x553EDB-E6 (i16 vs 0FFFFh)
        {
            const float spawn_y = y + tobj->linked_y[i];                 // 0x553EEC-F3 (linked_y @+0x1FC = 508)
            TRIBE_Master_Building_Object *linked_master =                 // 0x553EF6-F9 (the obj_owner's master_objects @+0x74)
                (TRIBE_Master_Building_Object *)obj_owner->master_objects[tobj->linked_id[i]];
            const float spawn_x = x + tobj->linked_x[i];                 // 0x553F0B-12 (linked_x @+0x1EC = 492)
            TRIBE_Building_Object *spawned = (TRIBE_Building_Object *)linked_master->vfptr->make_new_obj(   // 0x553F16-37 (slot 12 = +0x30; the idb->class result cast)
                linked_master, obj_owner, spawn_x, spawn_y, z);
            this->linked_child[i] = spawned;                            // 0x553F19-1B
            if (spawned != 0)                                            // 0x553F1E
            {
                spawned->linked_owner = this;                           // 0x553F20 (@+0x1DC = 476 - the back-link)
                if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 8)                // 0x553F26-2E (the GATE group 8 skips)
                    RGE_Doppleganger_Creator__remove_doppleganger_check( // 0x553F30-3D (:1493, 0x470820)
                        this->owner->doppleganger_creator, (RGE_Static_Object *)spawned);
            }
        }
    }
    this->extra_actions = create_action_list();      // 0x553F62-6C (slot 236 = +0x3B0)
    this->research_actions = create_action_list();   // 0x553F6C-76
    this->production_queue_actions = create_action_list();   // 0x553F7C-8C
    if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                                    // 0x553F8C-9B (the Monument - the registry)
    {
        RGE_Object_List *wonders = this->owner->world->wonders;         // 0x553F9D-A6 (world->wonders @+0x2C0)
        if (wonders != 0)
            this->wonder_node = RGE_Object_List__add_node(wonders,      // 0x553FB0-B6 (:2286, 0x4AEAF0)
                (RGE_Static_Object *)this);
    }
    this->mEndpoint1.x = 0.0f;                                          // 0x553FBC-90 (the mEndpoint1 zero triple @+0x240)
    this->mEndpoint1.z = 0.0f;
    this->mEndpoint1.y = 0.0f;
    this->mEndpoint2.x = 0.0f;                                          // (the mEndpoint2 zero triple @+0x24C)
    this->mEndpoint2.z = 0.0f;
    this->mEndpoint2.y = 0.0f;
    this->mGateLocked = 0;                                              // 0x553FE0-3 (@+0x258)
    this->mFirstUpdate = 1;                                             // 0x553FE9-F3 (@+0x25C)
    this->mCloseTimer = 0.0f;                                           // 0x553FF3 (@+0x260)
    if (this->owner->id != 0                                            // 0x553FF9-FF ([eax+0A0h])
        && this->owner->world->game_state == 3                          // 0x554001-0B ([ecx+29h] = the byte @+0x29; the 1b-6 grounding)
        && (*base_game)->vfptr->scenarioGame(*base_game)                 // 0x55400D-1A (slot 22 = +0x58)
        && RGE_Base_Game__singlePlayerGame(*base_game)                   // 0x55401C-29 (:740, 0x42C2F0)
        && (*base_game)->prog_mode != 7                                  // 0x55402B-37 (dword @+0x1DC)
        && ((TRIBE_Master_Building_Object *)this->master_obj)->id == 72                                   // 0x554015-41 (word @+0x18; the registry candidate)
        && this->semi_asleep != 1)                                      // 0x554018-4A (byte @+0x265)
    {
        this->semi_asleep = 1;                                          // 0x55404C-52
        RGE_Static_Object::set_sleep_flag(1);// 0x554057 (:3891, 0x5529A0)
        RGE_Visible_Object_Updator__AddObject(                           // 0x55405C-66 (:1124, 0x4463A0)
            this->owner->visible_object_updator, (RGE_Combat_Object *)this);
    }
    return 1;                                                            // 0x55406E
}

// ---------------------------------------------------------------------------
// setup_read @0x00554090 [0x554090,0x55440C) (lst :567553/:567841, retn 8 =
// 2 stack args: infile, gworld). int, __thiscall. Caller: ctor3+166 (lst
// :567554) + the runtime vftable slot (DATA XREF :567555).
// The stream reader mirroring save's 37-write extension stream (BD6): the
// base TRIBE_Combat setup_read (0x55A330 - UNOWNED, executes the original
// incl. its own-master reconstruction), type = 80, then the extension reads
// in the save order. The FAITHFUL QUIRKS: (1) relic_count/specific_relic_
// count are READ (the stream advances 8 bytes) then immediately ZEROED
// (0x55413E/0x554144 - later write wins; the loaded values are dead);
// (2) mEndpoint1 is read TWICE (0x554336/0x554347 - the save writes it
// twice; mEndpoint2 never streamed; the pair symmetric by construction);
// (3) the linked_owner/linked_child ids load ENCODED (-1 -> 0, else id+1,
// 0x5541CA-0x55420C) - the pending-fixup form; rehook @0x554ED0 rebinds
// via get_object_pointer(id) under savedGame (.c :304328/:304341);
// (4) the wonder block re-registers master-276 (Monument) buildings in
// owner->world->wonders @+0x2C0; (5) the semi_asleep reconcile swaps the
// visible-object-updator registration when the loaded byte differs.
// GATE TABLE (the 10-branch control-flow verification artifact): rows 1-10
// in the review presentation; the transcription partitions are per-row
// exact (the jz/jnz targets = the C else/skip arms, the fall-throughs =
// the if/bodies). JOIN-INBOUND: 10 labels, all 1:1. EXITS: 1 (return 1).
// STATEMENT CENSUS: 50/50. The pq second size guard (0x554294/0x55429D)
// COLLAPSED per the redundant-guard rule (subsumed by the loop condition;
// the BD6 save precedent).
// ---------------------------------------------------------------------------
int TRIBE_Building_Object::setup_read(int infile, RGE_Game_World *gworld)
{

    TRIBE_Combat_Object::setup_read(infile, gworld);  // 0x55409F-A0 (0x55A330 - unowned, routes to the original)
    this->type = 80;                                                               // 0x5540AF (byte @+0x5E; BUILDING)
    rge_read(infile, &this->built, sizeof(this->built));                          // 0x5540A5-B3 (u8 @+0x26D)
    rge_read(infile, &this->build_pts, sizeof(this->build_pts));                  // 0x5540B8-C2 (f32 @+0x230)
    rge_read(infile, &this->unique_build_id, sizeof(this->unique_build_id));      // 0x5540C7-D1 (int @+0x268)
    rge_read(infile, &this->culture, sizeof(this->culture));                      // 0x5540D6-E0 (u8 @+0x26C)
    rge_read(infile, &this->burning, sizeof(this->burning));                      // 0x5540E5-EF (u8 @+0x1C4)
    rge_read(infile, &this->last_burn_time, sizeof(this->last_burn_time));        // 0x5540F4-FE (u32 @+0x1C8)
    rge_read(infile, &this->last_garrison_time, sizeof(this->last_garrison_time));// 0x554103-0D (u32 @+0x1F0)
    rge_read(infile, &this->relic_count, sizeof(this->relic_count));              // 0x554118-1E (int @+0x208 - the DEAD read, zeroed below)
    rge_read(infile, &this->specific_relic_count, sizeof(this->specific_relic_count));  // 0x554129-2F (int @+0x20C - the DEAD read)
    this->relic_count = 0;                                                         // 0x55413E (dword store over the read)
    this->specific_relic_count = 0;                                                // 0x554144
    rge_read(infile, &this->gather_point_exists, sizeof(this->gather_point_exists));    // 0x554134-4B (int @+0x214)
    rge_read(infile, &this->gather_point_x, sizeof(this->gather_point_x));        // 0x554150-5A (f32 @+0x218)
    rge_read(infile, &this->gather_point_y, sizeof(this->gather_point_y));        // 0x55415F-69 (f32 @+0x21C)
    rge_read(infile, &this->gather_point_z, sizeof(this->gather_point_z));        // 0x55416E-78 (f32 @+0x220)
    rge_read(infile, &this->gather_point_target, sizeof(this->gather_point_target));    // 0x55417D-87 (int @+0x224)
    rge_read(infile, &this->gather_point_target_master, sizeof(this->gather_point_target_master));  // 0x55418C-96 (i16 @+0x228)
    rge_read(infile, &this->desolid_flag, sizeof(this->desolid_flag));            // 0x55419B-A5 (u8 @+0x235)
    rge_read(infile, &this->pending_order, sizeof(this->pending_order));          // 0x5541AA-B4 (int @+0x238)
    int id_value;                                                                   // the infile arg-home scratch (E+4; the .c's &infile render)
    rge_read(infile, &id_value, sizeof(id_value));                                  // 0x5541B9-C1 (w4)
    if (id_value == -1)                                                             // 0x5541CA-CD (jnz target = the else arm)
        this->linked_owner = 0;                                                    // 0x5541CF
    else
        this->linked_owner = (TRIBE_Building_Object *)(id_value + 1);              // 0x5541DB-DC (the ENCODED id+1; rehook rebinds)
    for (size_t i = 0; i < _countof(this->linked_child); ++i)                      // 0x5541E2/ED/212 (ebp = 4 = the declared linked_child[4] dimension)
    {
        rge_read(infile, &id_value, sizeof(id_value));                              // 0x5541ED-F5 (the same scratch)
        if (id_value == -1)                                                         // 0x5541FE-201 (jnz target = the else arm)
            this->linked_child[i] = 0;                                             // 0x554203
        else
            this->linked_child[i] = (TRIBE_Building_Object *)(id_value + 1);       // 0x55420B-0C (the same encoded form)
    }
    this->extra_actions = create_action_list();                 // 0x554214-1E (slot 236 = +0x3B0; the named virtual dispatch)
    this->research_actions = create_action_list();              // 0x554224-32
    this->production_queue_actions = create_action_list();      // 0x55422E-38
    rge_read(infile, &this->captured_unit_count, sizeof(this->captured_unit_count));    // 0x55423E-4E (u8 @+0x1CD)
    RGE_Action_List__load(this->extra_actions, infile);                            // 0x554253-5A (:59, 0x4063B0)
    RGE_Action_List__load(this->research_actions, infile);                         // 0x55425F-66
    rge_read(infile, &this->production_queue_size, sizeof(this->production_queue_size));  // 0x554271-77 (i16 @+0x1F8; ebx = esi+1F8h - the read the guard consumes)
    if (this->production_queue_size > 0)                                           // 0x55427C-82 (i16 signed; the skip arm = loc_5542D3)
    {
        this->production_queue = (Production_Queue_Record *)calloc_internal(       // 0x554284-97 (calloc(size, 4); the record stride 4)
            (size_t)this->production_queue_size, sizeof(Production_Queue_Record));
        // RESTRUCTURE (the redundant-guard elimination): the asm re-tests
        // production_queue_size <= 0 before the loop (0x554294 cmp [ebx],bp /
        // 0x55429D jle loc_5542D3) - subsumed by the loop condition
        // (i < size fails for size <= 0); the BD6 save precedent (the
        // compiler-optimized redundant pair).
        for (int i = 0; i < this->production_queue_size; ++i)                      // 0x55429F-D1 (cmp bp,[esi+1F8h]; jl - signed)
        {
            rge_read(infile, &this->production_queue[i].master_id,                 // 0x55429F-B1 (w2, [edx+i*4])
                sizeof(this->production_queue[i].master_id));
            rge_read(infile, &this->production_queue[i].unit_count,                // 0x5542B6-C4 (w2, [edx+i*4+2])
                sizeof(this->production_queue[i].unit_count));
        }
    }
    rge_read(infile, &this->production_queue_count, sizeof(this->production_queue_count));              // 0x5542D3-DD (i16 @+0x1FA)
    rge_read(infile, &this->production_queue_total_units, sizeof(this->production_queue_total_units));  // 0x5542E2-EC (i16 @+0x1FC)
    rge_read(infile, &this->production_queue_enabled, sizeof(this->production_queue_enabled));          // 0x5542F1-FB (u8 @+0x1FE)
    RGE_Action_List__load(this->production_queue_actions, infile);                 // 0x554300-07
    if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                                               // 0x55430C-15 (word @+0x18 vs 114h; 276 = Monument)
    {
        RGE_Object_List *wonders = this->owner->world->wonders;                    // 0x554317-20 (owner @+0x18, world @+0x8C, wonders @+0x2C0)
        if (wonders != 0)                                                           // 0x554326-28 (jz target = the skip arm)
            this->wonder_node = RGE_Object_List__add_node(wonders,                 // 0x55432A-30 (:2286, 0x4AEAF0)
                (RGE_Static_Object *)this);
    }
    rge_read(infile, &this->mEndpoint1, sizeof(this->mEndpoint1));                // 0x554336-42 (BVector w12 @+0x240)
    rge_read(infile, &this->mEndpoint1, sizeof(this->mEndpoint1));                // 0x554347-4D (THE QUIRK - mEndpoint1 AGAIN; mEndpoint2 never streamed)
    rge_read(infile, &this->mGateLocked, sizeof(this->mGateLocked));              // 0x554352-5C (int @+0x258)
    rge_read(infile, &this->mFirstUpdate, sizeof(this->mFirstUpdate));            // 0x554361-6B (int @+0x25C)
    rge_read(infile, &this->mCloseTimer, sizeof(this->mCloseTimer));              // 0x554370-7A (f32 @+0x260)
    rge_read(infile, &this->building_terrain_type, sizeof(this->building_terrain_type));  // 0x55437F-89 (u8 @+0x264)
    unsigned __int8 semi_asleep_read;                                               // the gworld arg-home scratch (E+8; the .c's &gworld render)
    rge_read(infile, &semi_asleep_read, sizeof(semi_asleep_read));                  // 0x55438E-96 (u8)
    if (semi_asleep_read != this->semi_asleep)                                     // 0x55439F-A7 (jz target = the skip arm)
    {
        this->semi_asleep = semi_asleep_read;                                      // 0x5543AB
        if (semi_asleep_read != 0)                                                  // 0x5543A9-B1 (test al,al; jz target = the else arm)
        {
            RGE_Static_Object::set_sleep_flag(1);       // 0x5543B3-B7 (:3891, 0x5529A0)
            RGE_Visible_Object_Updator__AddObject(                                  // 0x5543BC-C6 (:1124, 0x4463A0)
                this->owner->visible_object_updator, (RGE_Combat_Object *)this);
        }
        else
        {
            RGE_Static_Object::set_sleep_flag(0);       // 0x5543CD-D1
            RGE_Visible_Object_Updator__RemoveObject(                               // 0x5543D6-E0 (:1125, 0x446450)
                this->owner->visible_object_updator, (RGE_Combat_Object *)this);
        }
    }
    rge_read(infile, &this->snow_flag, sizeof(this->snow_flag));                  // 0x5543E5-EF (u8 @+0x23C)
    rge_read(infile, &this->building_regen_accumulator, sizeof(this->building_regen_accumulator));  // 0x5543F4-FE (float @+0x274 - the regen accumulator; the IDB retyped int -> float, the 2026-12-03 IR)
    return 1;                                                                       // 0x554403-0C (the single exit, eax = 1)
}

// ---------------------------------------------------------------------------
// draw @0x00557F60 [0x557F60,0x557FF5) (lst :574190/:574256, retn 10h = 4
// stack args: render_area, x, y, draw_color; idb :3965). void, __thiscall.
// Vftable-dispatched (the DATA XREF :574190 - the entry hook covers the
// dispatch).
// The BUILDING DRAW GATE (shared with shadow_draw/normal_draw - the same
// 4-branch preamble): the building draws when ACTIVE (object_state != RGE_OBJECT_STATE_CONSTRUCTING),
// or UNDER CONSTRUCTION (build_pts ordered != 0 - the asm's fcomp
// const_f_zero + test ah,40h + jz at 0x557F6A-0x557F7B is the C3-only
// {==,NaN} partition; the written X87_NE_ORD = the ordered-nonzero set -
// the literal != is unordered-TRUE and would skip the ally gate on a NaN
// build_pts), or when MUTUAL ALLIES with the local player (the idle
// construction-site visibility: owner->isAlly(local id) AND local->
// isAlly(owner id), the PLAYER vtbl slot 9 = +0x24, asm 0x557F8E-0x557FBF;
// get_player (:689) called once per check on *base_game - the two calls
// are the .c's v7/v8 form, never one shared call).
// The body: the one-shot terrain application (building_terrain_type
// != 0xFF -> set_terrain (:3962, 0x557CF0 - UNOWNED, executes the
// original) + the 0xFF reset, asm 0x557FC0-0x557FD8), then the base
// RGE_Static_Object draw (:3810, 0x54C9E0 - OWNED, hooked -> routes into
// the converted Static member per the hook-routing ruling).
// GATE TABLE: 5 rows (the review presentation) - the rows 1-2 = the
// OR-into-body (the same target), the rows 3-4 = the skip-exits (the AND
// proceed), the row 5 = the plain if. The written outer gate = the De
// Morgan of the rows 1-2 OR. JOIN-INBOUND: loc_557FC0 x3, loc_557FD9 x2,
// loc_557FF4 x3 - all 1:1. EXITS: 1 asm epilogue (the ally-fail returns
// compile into it - the mapping documented).
// ---------------------------------------------------------------------------
void TRIBE_Building_Object::draw(TDrawArea *render_area, __int16 x, __int16 y, RGE_Color_Table *draw_color)
{

    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING                                           // 0x557F63-68 (jnz -> the body; the negated arm)
        && !X87_NE_ORD(this->build_pts, 0.0f))                            // 0x557F6A-7B (fcomp .rdata:006545A4 = dd 0.0; test ah,40h; jz -> the body)
    {
        RGE_Player *local = RGE_Base_Game__get_player(*base_game);         // 0x557F80-89 (:689, 0x428750; the canonical *base_game deref)
        if (this->owner->vfptr->isAlly(this->owner, local->id) == 0)     // 0x557F8E-9D (TRIBE_PlayerVtbl slot 9 = +0x24; the local id @+0xA0)
            return;                                                        // 0x557F9E (jz -> the EXIT)
        RGE_Player *local2 = RGE_Base_Game__get_player(*base_game);        // 0x557FA0-A6 (the SECOND get_player call - the .c's v8)
        if (local2->vfptr->isAlly(local2, this->owner->id) == 0)          // 0x557FAE-BD (RGE_PlayerVtbl slot 9; the owner id @+0xA0)
            return;                                                        // 0x557FBE (jz -> the EXIT)
    }
    if (this->building_terrain_type != 0xFF)                              // 0x557FC0-C8 (jz = the skip arm)
    {
        TRIBE_Building_Object::set_terrain(// 0x557FCA-CD (:3962, 0x557CF0 - unowned)
            this->building_terrain_type);
        this->building_terrain_type = 0xFF;                               // 0x557FD2 (the .c's -1 = 0xFF)
    }
    RGE_Static_Object::draw(// 0x557FEF-F0 (:3810, 0x54C9E0 - OWNED, routes)
        render_area, x, y, draw_color);
}

// ---------------------------------------------------------------------------
// shadow_draw @0x00558000 [0x558000,0x55807C) (lst :574265/:574323, retn
// 10h = 4 stack args: render_area, x, y, flag; idb :3966). void,
// __thiscall. Vftable-dispatched (the DATA XREF :574266). The SAME gate
// preamble as draw (the rows 1-4; no terrain block) then the base
// RGE_Static_Object shadow_draw (:3811, 0x54CBD0 - OWNED, hooked ->
// routes).
// GATE TABLE: 4 rows, the same partition set (the NaN truth table above
// applies verbatim). JOIN-INBOUND: loc_558060 x3, loc_55807B x3 - 1:1.
// EXITS: 1.
// ---------------------------------------------------------------------------
void TRIBE_Building_Object::shadow_draw(TDrawArea *render_area, __int16 x, __int16 y, unsigned __int8 flag)
{

    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING                                           // 0x558003-08
        && !X87_NE_ORD(this->build_pts, 0.0f))                            // 0x55800A-1B (fcomp const_f_zero; test ah,40h; jz -> the body)
    {
        RGE_Player *local = RGE_Base_Game__get_player(*base_game);         // 0x55801D-29
        if (this->owner->vfptr->isAlly(this->owner, local->id) == 0)     // 0x55802E-3D
            return;                                                        // 0x55803E (the EXIT)
        RGE_Player *local2 = RGE_Base_Game__get_player(*base_game);        // 0x558040-46 (the second call)
        if (local2->vfptr->isAlly(local2, this->owner->id) == 0)          // 0x55804B-5D
            return;                                                        // 0x55805E (the EXIT)
    }
    RGE_Static_Object::shadow_draw(// 0x558076-77 (:3811, 0x54CBD0 - OWNED, routes)
        render_area, x, y, flag);
}

// ---------------------------------------------------------------------------
// normal_draw @0x00558080 [0x558080,0x5580F7) (lst :574332/:574387, retn
// 0Ch = 3 stack args: render_area, x, y; idb :3967). void, __thiscall.
// Vftable-dispatched (the DATA XREF :574333). The SAME gate preamble (the
// rows 1-4; no terrain block) then the base RGE_Static_Object normal_draw
// (:3812, 0x54CC70 - OWNED, hooked -> routes).
// GATE TABLE: 4 rows, the same partition set. JOIN-INBOUND: loc_5580E0 x3,
// loc_5580F6 x3 - 1:1. EXITS: 1.
// ---------------------------------------------------------------------------
void TRIBE_Building_Object::normal_draw(TDrawArea *render_area, __int16 x, __int16 y)
{

    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING                                           // 0x558083-88
        && !X87_NE_ORD(this->build_pts, 0.0f))                            // 0x55808A-9B (fcomp const_f_zero; test ah,40h; jz -> the body)
    {
        RGE_Player *local = RGE_Base_Game__get_player(*base_game);         // 0x55809D-A9
        if (this->owner->vfptr->isAlly(this->owner, local->id) == 0)     // 0x5580AE-BD
            return;                                                        // 0x5580BE (the EXIT)
        RGE_Player *local2 = RGE_Base_Game__get_player(*base_game);        // 0x5580C0-C6 (the second call)
        if (local2->vfptr->isAlly(local2, this->owner->id) == 0)          // 0x5580CB-DD
            return;                                                        // 0x5580DE (the EXIT)
    }
    RGE_Static_Object::normal_draw(// 0x5580F1 (:3812, 0x54CC70 - OWNED, routes)
        render_area, x, y);
}

// ---------------------------------------------------------------------------
// BD11 - the small band (11 functions, the smallest-first ladder batch).
// All vftable-dispatched except set_semi_asleep (TRIBE_Trigger_Effect__
// update) and get_construction_progress (the UI Panel callers).
// ---------------------------------------------------------------------------

// get_construction_progress @0x005566E0 [0x5566E0,0x556720) 64 B (lst
// :571486/:571520; idb :3940). The UI progress getter: an active building
// (or a zero-required master) reads 100; otherwise the percentage =
// build_pts / build_pts_required * 100 (the x87 fild/fdivr/fmul/__ftol
// chain at 53-bit - the written double division, rule (c)/(f)).
// GATE TABLE: 2 rows (the review presentation). Exits: 3. JOIN-INBOUND:
// none (the labels are single-jmp).
__int16 TRIBE_Building_Object::get_construction_progress()
{

    if (this->object_state != RGE_OBJECT_STATE_CONSTRUCTING)                                      // 0x5566E1-E6 (jz -> the required test)
        return 100;                                                    // 0x5566E8-ED (mov ax, 64h)
    const __int16 required = ((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required;    // 0x5566EE-F1 (word @+0x18E)
    if (required == 0)                                                 // 0x5566F4-FB (jnz -> the calc)
        return 100;                                                    // 0x5566FD-02
    return (__int16)(int)((double)this->build_pts / (double)required * 100.0f);   // 0x556703-1A (fild/fdivr [ecx+230h]/fmul flt_6565EC = dd 100.0 @006565EC/__ftol)
}

// rotate @0x005567D0 [0x5567D0,0x556812) 66 B (lst :571617/:571655; idb
// :3943). The Gate-facet rotation: master id 70 with a sprite advances the
// sprite's frame index through the sprite_list (the vtbl frame @+4 /
// set_frame @+1Ch, the line-arith slots 1/7), wrapping at frame_num
// @110; then the base Moving rotate. master_id 70 = the registry
// candidate (the facet-rotating gate id - designation owed).
// GATE TABLE: 3 rows. JOIN-INBOUND: loc_5567F9 x2, loc_556805 x3 - 1:1.
// EXITS: 1.
void TRIBE_Building_Object::rotate(int amount)
{

    if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 70 && this->sprite != 0)             // 0x5567D3-DB (jnz -> the base call) / 0x5567DD-E2 (jz -> the base call)
    {
        const __int16 current = this->sprite_list->vfptr->frame(      // 0x5567E4-ED (slot 1 = +0x04; the named virtual)
            this->sprite_list, this->sprite);
        __int16 next = current + 1;                                    // 0x5567F0 (inc eax)
        if (next >= this->sprite->frame_num)                          // 0x5567F1-F5 (cmp ax,[edx+6Eh]; jl keeps; else wraps)
            next = 0;                                                  // 0x5567F7 (xor eax, eax)
        this->sprite_list->vfptr->set_frame(                          // 0x5567F9-04 (slot 7 = +0x1C)
            this->sprite_list, this->sprite, next);
    }
    RGE_Moving_Object::rotate(amount);     // 0x55680C (:2167, 0x4A2F50)
}

// set_being_worked_on @0x005586E0 [0x5586E0,0x558723) 67 B (lst :575023/
// :575055; idb :3976). The base Animated registration, then the WAKE: a
// semi-asleep building being worked on clears the flag, the sleep flag,
// and leaves the visible-object updator.
// GATE TABLE: 1 row. Exits: 1.
void TRIBE_Building_Object::set_being_worked_on(RGE_Action_Object *work_obj, __int16 action_type, unsigned __int8 attack_flag)
{

    RGE_Animated_Object::set_being_worked_on(// 0x5586F4 (:553, 0x422E30)
        work_obj, action_type, attack_flag);
    if (this->semi_asleep != 0)                                       // 0x5586F9-01 (jz -> the exit)
    {
        this->semi_asleep = 0;                                        // 0x558707
        RGE_Static_Object::set_sleep_flag(0);    // 0x558703-0E (:3891)
        RGE_Visible_Object_Updator__RemoveObject(                      // 0x558713-1D (:1125)
            this->owner->visible_object_updator, (RGE_Combat_Object *)this);
    }
}

// set_semi_asleep @0x00559D90 [0x559D90,0x559DDE) 78 B (lst :577274/
// :577310; idb :3980). The setter twin of setup_read's reconcile: only a
// CHANGED value acts - 1 = set_sleep_flag(1) + AddObject, 0 = the remove
// pair. Caller: TRIBE_Trigger_Effect__update+1052.
// GATE TABLE: 2 rows (the BD9 rows 9-10 partition forms). Exits: 2
// physical (the AddObject arm + the shared epilogue).
void TRIBE_Building_Object::set_semi_asleep(unsigned __int8 val)
{

    if (val != this->semi_asleep)                                     // 0x559D97-9D (jz -> the exit)
    {
        this->semi_asleep = val;                                      // 0x559DA1
        if (val != 0)                                                  // 0x559D9F-A7 (test al,al; jz = the else arm)
        {
            RGE_Static_Object::set_sleep_flag(1);    // 0x559DA9-AD
            RGE_Visible_Object_Updator__AddObject(                     // 0x559DB2-BC (:1124)
                this->owner->visible_object_updator, (RGE_Combat_Object *)this);
        }
        else
        {
            RGE_Static_Object::set_sleep_flag(0);    // 0x559DC5-C9
            RGE_Visible_Object_Updator__RemoveObject(                  // 0x559DCE-D8 (:1125)
                this->owner->visible_object_updator, (RGE_Combat_Object *)this);
        }
    }
}

// stop @0x00557F00 [0x557F00,0x557F50) 80 B (lst :574149/:574181; idb
// :3964). The stop-immune set {50 Farm, 199 Aqua Harvester, 276 Monument}
// (the registry) ignores stop entirely; other buildings run the base
// Combat stop, then either stop+delete the RESEARCH action list or, when
// no research action exists, empty the production queue (OWNED, routes).
// GATE TABLE: 4 rows (the 3-way OR-skip = the AND proceed). JOIN-INBOUND:
// loc_557F4F x3 (no fall), loc_557F48 x1. EXITS: 2.
void TRIBE_Building_Object::stop()
{

    const __int16 master_id = ((TRIBE_Master_Building_Object *)this->master_obj)->id;                   // 0x557F03-0A (word @+0x18)
    if (master_id != 50 && master_id != 199 && master_id != 276)       // 0x557F0A-1A (the 3-way OR-skip; 50/199/276 = the registry set)
    {
        RGE_Combat_Object::stop();           // 0x557F1C (:1077, 0x443DF0)
        if (RGE_Action_List__get_action(this->research_actions) != 0) // 0x557F21-2E (:78, 0x406EA0; research_actions @+0x1D4)
        {
            RGE_Action_List__action_stop(this->research_actions);     // 0x557F30-36 (:75, 0x406E20)
            RGE_Action_List__delete_list(this->research_actions);     // 0x557F3B-41 (:62, 0x4064C0)
        }
        else
        {
            TRIBE_Building_Object::empty_production_queue();      // 0x557F4A (:3957 - OWNED, routes)
        }
    }
}

#pragma float_control(precise, on, push)
// explore_terrain @0x00555910 [0x555910,0x555978) 104 B (lst :569930/
// :569984; idb :3927). An UNBUILT building explores with the literal type
// 1; a built one with the caller's type and the derived Square: 1 when
// (int)(radius_y + radius_x) is even, the caller's Square when odd, 0
// under the TEMP_HACK_USE_OLD_BLDG_LOS byte (.data:0077FC24 - the
// cpp-local pointer-to-slot binding; the binary reads it, never writes).
// THE PRECISE BRACKET (rule (k)): the radius sum feeds the parity-on-
// truncation test (the boundary-sensitive consumer); under /fp:fast the
// (double) AND long-double forms both folded to addss + cvttss2si (the
// 24-bit-rounded sum - the TC10 excess-chain class); the bracket pins
// the fld/fadd-at-53-bit semantics.
// The radius sum = the widen-before-op form (the asm fld/fadd/__ftol at
// 53-bit feeding the bit test - the (double) casts emit cvtps2pd+addsd).
// GATE TABLE: 4 rows. JOIN-INBOUND: loc_555938 x2, loc_555944 x3,
// loc_55595F x1 - 1:1. EXITS: 2.
int TRIBE_Building_Object::explore_terrain(RGE_Player *whos, unsigned __int8 explore_type, int Override_LOS, int Square)
{

    if (this->built == 0)                                             // 0x555913-1B (jz -> the type-1 arm; built @621)
        return RGE_Static_Object__explore_terrain(                     // 0x55595F-72 (:3860, 0x5515B0; the literal type 1)
            (RGE_Static_Object *)this, whos, 1, Override_LOS, Square);
    int square = 1;                                                    // 0x55592D (mov eax, 1)
    const double radius_sum = (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y      // 0x55591D-26 (fld radius_y; fadd radius_x - the 53-bit x87 form; the bracket pins it)
        + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x;
    if ((((int)radius_sum) & 1) != 0)                                  // 0x555926-2B (__ftol; test al,1)
        square = Square;                                               // 0x555934 (the odd arm keeps the arg)
    if (*temp_hack_use_old_bldg_los != 0)                              // 0x555938-40 (mov cl, [0077FC24]; test; jz keeps)
        square = 0;                                                    // 0x555942 (xor eax, eax)
    return RGE_Static_Object__explore_terrain(                         // 0x555944-72
        (RGE_Static_Object *)this, whos, explore_type, Override_LOS, square);
}
#pragma float_control(pop)

#pragma float_control(precise, on, push)
// unexplore_terrain @0x00555980 [0x555980,0x5559D2) 82 B (lst :569993/
// :570039; idb :3928). The mirror: only a BUILT building applies the
// derived Square (the identical odd/even + TEMP_HACK rows); the type is
// always the caller's. The precise bracket per the explore_terrain note.
// GATE TABLE: 3 rows. JOIN-INBOUND: loc_5559A8 x2, loc_5559BA x3,
// loc_5559B6 x1 - 1:1. EXITS: 1.
void TRIBE_Building_Object::unexplore_terrain(RGE_Player *whos, unsigned __int8 explore_type, int Override_LOS, int Square)
{

    int square = Square;                                               // 0x5559B6-BA (the built == 0 arm)
    if (this->built != 0)                                             // 0x555983-8B (jz -> the passthrough arm)
    {
        square = 1;                                                    // 0x55599D-A2
        const double radius_sum = (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y  // 0x55598D-96 (fld/fadd - the 53-bit x87 form; the bracket pins it)
            + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x;
        if ((((int)radius_sum) & 1) != 0)                              // 0x555996-9B (__ftol; test al,1)
            square = Square;                                           // 0x5559A4
        if (*temp_hack_use_old_bldg_los != 0)                          // 0x5559A8-B0
            square = 0;                                                // 0x5559B2-4
    }
    RGE_Static_Object::unexplore_terrain(// 0x5559BA-D1 (:3861, 0x5516E0)
        whos, explore_type, Override_LOS, square);
}
#pragma float_control(pop)

// calc_attack_modifier @0x00557BA0 [0x557BA0,0x557C00) 96 B (lst :573729/
// :573778; idb :3960). double return (rule (h)): the base TC modifier
// (st0 passthrough) times the relic multipliers - the SELF pair first
// (specific_relic_count > 0 -> x1.2f, else relic_count > 0 -> x1.1f),
// then the TARGET pair when the target is a Building (master_type 80:
// specific > 0 -> x0.83333331f, else relic > 0 -> x0.90909088f). The
// fmuls consume st0 at 53-bit (no intermediate stores) - the written
// double chain = mulsd. The dd-constant mandate: the f-suffix forms; the
// /Fa pool must carry the widened bits. The .c's target[2].ei.y2/.ei.x2
// = the base-pointer artifact resolved to the target's @524/@520 (the
// mapping presented; the downcast guarded by master_type == 80).
// GATE TABLE: 4 integer rows. JOIN-INBOUND: loc_557BC0 x2, loc_557BD0 x3,
// loc_557BEE x2, loc_557BFE x3 - 1:1. EXITS: 2 (both st0-live retn 4).
double TRIBE_Building_Object::calc_attack_modifier(RGE_Static_Object *target)
{

    double modifier = TRIBE_Combat_Object__calc_attack_modifier(       // 0x557BA8-B (:4037-region, 0x55BBC0; the DERIVED-ward downcast)
        (TRIBE_Combat_Object *)this, target);
    if (this->specific_relic_count > 0)                               // 0x557BAE-B6 (jle -> the relic test)
        modifier *= 1.2f;                                              // 0x557BB8-B4 (fmul flt_663528 = dd 1.2 @00663528)
    else if (this->relic_count > 0)                                   // 0x557BC0-C8 (jle -> the target block)
        modifier *= 1.1f;                                              // 0x557BCA-B4 (fmul flt_65A9D8 = dd 1.1 @0065A9D8)
    if (((TRIBE_Master_Building_Object *)target->master_obj)->master_type == 80)                         // 0x557BD0-D7 (jnz -> the return)
    {
        const TRIBE_Building_Object *target_building = (const TRIBE_Building_Object *)target;   // the master_type-80 downcast (the factory identity)
        if (target_building->specific_relic_count > 0)                 // 0x557BD9-E1 (jle -> the relic test)
            modifier *= 0.83333331f;                                   // 0x557BE3-9 (fmul flt_663524 = dd 0.83333331 @00663524)
        else if (target_building->relic_count > 0)                     // 0x557BEE-F6 (jle -> the return)
            modifier *= 0.90909088f;                                   // 0x557BF8-FE (fmul flt_663520 = dd 0.90909088 @00663520)
    }
    return modifier;
}

// add_obj @0x00556B30 [0x556B30,0x556B9F) 111 B (lst :571972/:572019; idb
// :3945). The base TC registration + the counters: a Worker enters ->
// villager_count++; a Combat(70)-tier object with raider_build_countdown
// set -> raider_transform_count++ (THE BASE-POINTER RESOLUTION: the .c's
// obj[2].sprite_list = obj+396 = the TRIBE_Combat raider_build_countdown,
// the IDA stepped 2x180 and rendered the +36 slot with the base struct's
// field name - the downcast guarded by master_type == 70); a Holocron
// under a cultured owner -> relic_count++ and the owner's attributes[7]
// Holocrons Captured += 1.0f (the exact float+1.0 store form).
// GATE TABLE: 5 integer rows. JOIN-INBOUND: 3 two-inbound labels + the
// tail - 1:1. EXITS: 1.
void TRIBE_Building_Object::add_obj(RGE_Static_Object *obj)
{

    TRIBE_Combat_Object::add_obj(obj);   // 0x556B38-9 (:4034, 0x55EC20)
    if (((TRIBE_Master_Building_Object *)obj->master_obj)->object_group == 58)                           // 0x556B3E-46 (jnz skips; 58 = Worker)
        ++this->villager_count;                                       // 0x556B48 (@472)
    if (((TRIBE_Master_Building_Object *)obj->master_obj)->master_type == 70                             // 0x556B4E-55 (jnz skips; 70 = COMBAT)
        && ((TRIBE_Combat_Object *)obj)->raider_build_countdown != 0)  // 0x556B57-5F (the BASE-POINTER RESOLUTION: [edi+18Ch] = obj+396; the .c's obj[2].sprite_list render)
        ++this->raider_transform_count;                               // 0x556B61 (@528)
    if (((TRIBE_Master_Building_Object *)obj->master_obj)->object_group == 28                            // 0x556B67-6F (jnz skips; 28 = Holocron)
        && this->owner->culture != 0)                                 // 0x556B71-7C (byte @+0xA5; jz skips)
    {
        ++this->relic_count;                                          // 0x556B7E-85 (@520)
        this->owner->attributes[7] += 1.0f;                           // 0x556B8B-9A (fld [eax+1Ch]; fadd const_f_one = dd 1.0 @006545B8; fstp - the [7] = Holocrons Captured)
    }
}

// remove_obj @0x00556BB0 [0x556BB0,0x556C1F) 111 B (lst :572028/:572075;
// idb :3946). The exact add_obj mirror (dec / fsub 1.0f).
// GATE TABLE: 5 rows, the mirror partitions. JOIN-INBOUND: 1:1. EXITS: 1.
void TRIBE_Building_Object::remove_obj(RGE_Static_Object *obj)
{

    TRIBE_Combat_Object::remove_obj(obj);   // 0x556BB8-9 (:4035, 0x55ECC0)
    if (((TRIBE_Master_Building_Object *)obj->master_obj)->object_group == 58)                           // 0x556BBE-C6
        --this->villager_count;                                       // 0x556BC8
    if (((TRIBE_Master_Building_Object *)obj->master_obj)->master_type == 70                             // 0x556BCE-D5
        && ((TRIBE_Combat_Object *)obj)->raider_build_countdown != 0)  // 0x556BD7-DF (the same base-pointer resolution)
        --this->raider_transform_count;                               // 0x556BE1
    if (((TRIBE_Master_Building_Object *)obj->master_obj)->object_group == 28                            // 0x556BE7-EF
        && this->owner->culture != 0)                                 // 0x556BF1-FC
    {
        --this->relic_count;                                          // 0x556BFE-C5
        this->owner->attributes[7] -= 1.0f;                           // 0x556C0B-1A (fsub const_f_one)
    }
}

// notify_of_relation @0x00556E80 [0x556E80,0x556EF1) 113 B (lst :572329/
// :572391; idb :3948). The base TC notify, then on a non-zero relation
// the garrisoned-units flush: the objects list (@+0x30, the
// RGE_New_Object_List) walked DESCENDING; each unit owned by the notified
// player unloads (OWNED, routes - the -1.0f sentinel form) and, when
// inside something, exits + destroys (the named virtuals, slots
// 85/+0x154 and 56/+0xE0). THE REDUNDANT-GUARD COLLAPSE: the asm's count
// read + the explicit i<0 pre-guard are subsumed by the loop condition
// (the same skip set; documented). THE INVISIBLE-MUTATOR RE-READ: the
// list pointer re-reads per iteration (the unload mutates the list); the
// count reads once before the loop.
// GATE TABLE: 4 rows. JOIN-INBOUND: loc_556EA2 x2, loc_556EEE x3,
// loc_556EAA x2 - 1:1. EXITS: 1.
void TRIBE_Building_Object::notify_of_relation(int player_id, unsigned __int8 relation)
{

    TRIBE_Combat_Object::notify_of_relation(// 0x556E8F (:4031, 0x55E670)
        player_id, relation);
    if (relation != 0)                                                 // 0x556E94-6 (jz -> the exit)
    {
        const int count = this->objects != 0                          // 0x556E98-9D (the null guard: eax = 0 or [eax+4]; objects @+0x30)
            ? this->objects->Number_of_objects : 0;
        for (int i = count - 1; i >= 0; --i)                           // 0x556EA2-A7 (lea ebx,[eax-1]; test; jl - COLLAPSED into the condition)
        {
            RGE_Static_Object *obj = (RGE_Static_Object *)this->objects->List[i];   // 0x556EAA-B2 (the list pointer RE-READ per iteration; the idb->class boundary cast - the holder RGE_New_Object_List is unconverted, 15.1)
            if (obj->owner->id == player_id)                           // 0x556EB2-BB (owner @0x18; id @+0xA0)
            {
                TRIBE_Building_Object::unload_object(obj,       // 0x556EBD-CA (OWNED, routes; the 0xBF800000 sentinel pushes)
                    -1.0f, -1.0f);
                if (obj->inside_obj != 0)                              // 0x556ECF-D4 (@0x2C)
                {
                    obj->exit_obj();                                   // 0x556ED6-DA (slot 85 = +0x154; the converted class's named virtual - the dispatch through the object's current vfptr)
                    obj->destroy_obj();                                // 0x556EE0-E4 (slot 56 = +0xE0)
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// BD12 - the mid band (11 functions, 125-277 B). THREE COLLISION
// DISPOSITIONS: (1) gbg_is_regenerating_bldg = the VERBATIM ADOPTION from
// sleepingobjects.cpp:33 (the live full reimplementation; its setHook
// :141 retired); (2) solidify = the // MAP_SIZE marker (mapsize.cpp:1789
// re-points the dopple-table disp32 0x556468; retired in place); (3)
// change_terrain = the // FARM_DEAD bake (terrain_gen.cpp:269 onFarmDead1
// hooked @0x557C4E; extends the {8, 31} skip set with 228; retired in
// place).
// ---------------------------------------------------------------------------

// heal2 (heal) @0x00554570 [0x554570,0x5545ED) 125 B (lst :568020/:568080;
// idb :3920 heal2). u8, retn 4. The self-heal with the resource check:
// amount = master_hp * healing / build_pts_required (the x87
// fild/fld/fmul/fidiv at 53-bit), the m32 store (fst - the round the
// heal consumes, rule (e)); the cap vs this->hp @60 (the literal > = the
// polarity MATCH row: the asm's jnz targets the keep arm, NaN keeps);
// modifier = healing / (2*master_hp); pay_obj_cost(owner, master id,
// modifier, 0) - the modifier staged fstp-into-the-pushed-slot
// (codegen-neutral); paid -> the base TC heal; else 2.
// GATE TABLE: 2 rows (the review presentation). Exits: 2. JOIN-INBOUND:
// none (the labels are single-jmp).
unsigned __int8 TRIBE_Building_Object::heal2(float healing)
{

    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x554574 (@+0x14)
    const double amount = (double)master->hp * healing / (double)master->build_pts_required;   // 0x554577-94 (movsx word @+0x32 = hp; movsx word @+0x18E = required; fild; fld st; fmul healing; fidiv required)
    float heal_amount = (float)amount;                                 // 0x554598 (fst [esp+healing] - the m32 store, rule (e))
    if (amount + (double)this->hp > (double)master->hp)               // 0x55459C-A6 (fadd [esi+3Ch]; fcomp st(1); test ah,41h; jnz = the keep arm)
        heal_amount = (float)((double)master->hp - (double)this->hp); // 0x5545A8-AB (fsub [esi+3Ch]; fstp)
    const float modifier = (float)(heal_amount / (double)(2 * master->hp));   // 0x5545B3-CB (add edx,edx; fild var_4; fdivr [healing-store]; fstp)
    if (TRIBE_Player__pay_obj_cost(this->owner, master->id, modifier, 0))    // 0x5545CE-D4 (:5217, 0x5D0D00; ignore_pop = 0)
        return TRIBE_Combat_Object::heal2(heal_amount);   // 0x5545D8-DF (:4024, 0x55E000 - the (float healing) form; the idb heal/heal2 names are swapped vs the .lst proc names, the address proves the target)
    return 2;                                                          // 0x5545E9-ED (mov al, 2 - the cannot-afford code)
}

// heal_other @0x005545F0 [0x5545F0,0x554705) 277 B (lst :568087/:568223;
// idb :3921). u8, retn 0Ch. The cannons (group 34/36) forward plainly;
// else: first_call && linked_owner -> the LINKED OWNER's virtual
// heal_other (slot 253 = +0x3F4); the linked_child[4] walk -> each
// child's virtual heal_other(..., 0); then the self heal vs the PAYOR's
// purse (ignore_pop = 1) -> the base TC heal_other(healing, payor, 1);
// else 2.
// GATE TABLE: 6 rows. JOIN-INBOUND: loc_554646 x2, loc_5546AA-AC x2,
// loc_5546EB x2 - 1:1. EXITS: 3 physical.
unsigned __int8 TRIBE_Building_Object::heal_other(float healing, RGE_Player *payor, int first_call)
{

    const __int16 group = ((TRIBE_Master_Building_Object *)this->master_obj)->object_group;             // 0x5545F6-F9 (word @+0x1E)
    if (group == 34 || group == 36)                                    // 0x5545FD-0B (the 2-way OR-forward; the cannons)
        return TRIBE_Combat_Object::heal_other(healing, payor, first_call);   // 0x5546EB-FC (:4025, 0x55E0B0)
    const __int16 obj_id = ((TRIBE_Master_Building_Object *)this->master_obj)->id;                      // 0x554611-15 (movsx word @+0x18)
    if (first_call != 0 && this->linked_owner != 0)                   // 0x554619-29 (the 2 tests)
        return (unsigned __int8)this->linked_owner->heal_other(healing, payor, 1);   // 0x55462B-43 (slot 253 = +0x3F4; first_call = 1)
    float heal_amount = healing;                                       // 0x55464A (ebp)
    for (size_t i = 0; i < _countof(this->linked_child); ++i)         // 0x55464F-7B (esi = &linked_child[0]; the 4-counter = the declared dimension)
    {
        TRIBE_Building_Object *linked = this->linked_child[i];        // 0x55465D
        if (linked != 0)                                               // 0x55465F-61 (jz skips)
            linked->heal_other(healing, payor, 0);      // 0x554663-69 (slot 253; first_call = 0)
    }
    const __int16 master_hp = ((TRIBE_Master_Building_Object *)this->master_obj)->hp;                   // 0x55467D-81 (movsx word @+0x32)
    if (healing + (double)this->hp > (double)master_hp)               // 0x554689-9B (fild hp; fld healing; fadd [edi+3Ch]; fcomp st(1); test ah,41h; jnz = the keep arm)
        healing = (float)((double)master_hp - (double)this->hp);      // 0x55469D-A5 (fsub [edi+3Ch]; fstp - the param-slot rewrite replicated)
    const float modifier = (float)(healing / (double)(2 * master_hp)); // 0x5546AC-C3 (add ecx,ecx; fild; push 1; fdivr; fstp)
    if (TRIBE_Player__pay_obj_cost((TRIBE_Player *)payor, obj_id, modifier, 1))   // 0x5546B6-C7 (ecx = ebx = the PAYOR; ignore_pop = 1; the RGE_Player* -> TRIBE_Player* dual-naming cast)
        return TRIBE_Combat_Object::heal_other(healing, payor, 1);   // 0x5546D0-D6 (:4025; first_call = 1)
    return 2;                                                          // 0x5546E2-E8
}

// rehook @0x00554ED0 [0x554ED0,0x554F61) 145 B (lst :568943/:569000; idb
// :3923). void, retn 0. The base Action rehook; under savedGame the
// ENCODED linked ids rebind (id - 1 via get_object_pointer :3828 - the
// counterpart of setup_read's +1 encoding); the non-Gate linked owner
// drops its doppleganger check; then the three action lists rehook.
// GATE TABLE: 4 rows. JOIN-INBOUND: loc_554F19 x2, loc_554F37 x2,
// loc_554F3F x1 + fall - 1:1. EXITS: 1.
void TRIBE_Building_Object::rehook()
{

    RGE_Action_Object::rehook();             // 0x554ED3 (:127, 0x408F10)
    if (RGE_Base_Game__savedGame(*base_game) != 0)                     // 0x554ED8-E5 (:738, 0x42C2D0)
    {
        if (this->linked_owner != 0)                                  // 0x554EE7-EF (jz -> the child loop)
        {
            this->linked_owner = (TRIBE_Building_Object *)RGE_Static_Object__get_object_pointer(   // 0x554EF1-FA (:3828, 0x54F500; the id - 1 rebind)
                (RGE_Static_Object *)this, (int)this->linked_owner - 1);
            if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 8)                  // 0x554F00-08 (word @+0x1E; 8 = Gate)
                RGE_Doppleganger_Creator__remove_doppleganger_check(   // 0x554F0A-14 (:1493, 0x470820)
                    this->owner->doppleganger_creator, (RGE_Static_Object *)this);
        }
        for (size_t i = 0; i < _countof(this->linked_child); ++i)     // 0x554F19-3B (ebx = 4 = the declared dimension)
        {
            if (this->linked_child[i] != 0)                           // 0x554F26-2A
                this->linked_child[i] = (TRIBE_Building_Object *)RGE_Static_Object__get_object_pointer(   // 0x554F2C-35 (the same rebind)
                    (RGE_Static_Object *)this, (int)this->linked_child[i] - 1);
        }
    }
    RGE_Action_List__rehook(this->extra_actions);                     // 0x554F3F-45 (:60, 0x406460; @+0x1D0)
    RGE_Action_List__rehook(this->research_actions);                  // 0x554F4A-50 (@+0x1D4)
    RGE_Action_List__rehook(this->production_queue_actions);          // 0x554F55-5B (@+0x200)
}

// gbg_is_regenerating_bldg @0x00554F70 [0x554F70,0x55502C) 188 B (lst
// :569009/:569073; idb :3924). u8. VERBATIM ADOPTED from
// sleepingobjects.cpp:33 (the collision-audit rule (iii) - the live full
// reimplementation; the old copy tombstoned, its setHook :141 retired).
// THE ADOPTION MAPPING: the version >= 9 arm = the mod's semantics (no
// vanilla counterpart); the version < 9 switch = the vanilla 26-cmp asm
// chain 1:1 (the asm order = the case order) PLUS the flagged delta
// HARBOR_ID_COMPLETE (7353, harbor.h:4 - the mod addition).
unsigned __int8 TRIBE_Building_Object::gbg_is_regenerating_bldg()
{

    if (current_loaded_version >= 9)
    {
        if (this->object_state == RGE_OBJECT_STATE_ACTIVE)
        {
            switch (((TRIBE_Master_Building_Object *)this->master_obj)->object_group)
            {
            case 6:  //wall
            case 7:  //farm
            case 8:  //gate
            case 9:  //aa turret
            case 10: //turret
            case 18: //building
                return true;
            default:
                return false;
            }
        }
        else
        {
            return false;
        }
    }
    else
    {
        switch (((TRIBE_Master_Building_Object *)this->master_obj)->id)
        {
        case 68:    //food proc cntr
        case 319:   //animal nursery
        case 562:   //carbon proc cntr
        case 323:   //nova proc cntr
        case 584:   //ore proc cntr
        case 87:    //troop cntr
        case 101:   //mech factory
        case 45:    //shipyard
        case 104:   //jedi temple
        case 49:    //hvy wep factory
        case 317:   //airbase
        case 82:    //fortress
        case 103:   //war center
        case 209:   //research center
        case 84:    //spaceport
        case 530:   //tatooine spaceport
        case 598:   //sentry post
        case 70:    //prefab shelter
        case 79:    //light turret
        case 234:   //medium turret
        case 235:   //adv turret
        case 236:   //aa turret
        case 196:   //adv aa turret
        case 1001:  //underwater prefab shelter
        case 335:   //shield generator
        case 109:   //command center
        case HARBOR_ID_COMPLETE:
            return true;
        default:
            return false;
        }
    }
}

// solidifyBuildingBeingConstructed @0x005563E0 [0x5563E0,0x5564B0) 208 B
// (lst :571146/:571223; idb :3937). void, retn 0. The construction-site
// solidify (the set_object_state/build caller): the own master deletes
// (the master dtor slot +0x14), the base master restores from
// owner->master_objects[id], desolid clears; the dopple gate (group
// != 34/36, the master object_flags bit 2 clear, the linked-gate
// exemption) -> add_doppleganger_check with the tile address
// (// MAP_SIZE: mapsize.cpp:1789 re-points the disp32 0x556468 at mapptr
// - NOT baked, the marker per the rule); the OBSystem obstruction
// updates (slot +0x28 = UpdateObjectObstruction); the world time snapshot.
// GATE TABLE: 5 rows. JOIN-INBOUND: loc_556412 x1+fall, loc_556453 x2,
// loc_556482 x3, loc_5564AE x2 - 1:1. EXITS: 1.
void TRIBE_Building_Object::solidifyBuildingBeingConstructed()
{

    if (this->own_master != 0 && this->desolid_flag != 0)            // 0x5563E6-F8 (the 2 jz exits; own_master @430, desolid_flag @565)
    {
        TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;      // 0x5563FE
        const __int16 master_id = master->id;                          // 0x556405 (movsx word @+0x18)
        if (master != 0)                                               // 0x556402-09 (the null guard)
            master->vfptr->__vecDelDtor(master, 1);                    // 0x55640B-0F (the master dtor slot +0x14)
        TRIBE_Player *owner = this->owner;                            // 0x556412
        this->own_master = 0;                                         // 0x55641B
        this->master_obj = (RGE_Master_Static_Object *)(TRIBE_Master_Building_Object *)owner->master_objects[master_id];   // 0x556415-23 (@+0x74; the restore; the base-ward cast: master_obj = the root-typed field)
        this->desolid_flag = 0;                                       // 0x556426
        const __int16 base_group = ((TRIBE_Master_Building_Object *)this->master_obj)->object_group;    // 0x55642C (word @+0x1E)
        if (base_group != 34 && base_group != 36                       // 0x556430-3A (the cannons)
            && (((TRIBE_Master_Building_Object *)this->master_obj)->object_flags & 4) == 0              // 0x55643C-43 (byte @+0xAC; bit 2)
            && (this->linked_owner == 0 || base_group == 8))          // 0x556445-51 (the linked-gate exemption)
        {
            // MAP_SIZE: mapsize.cpp:1789 re-points the tile-table disp32
            // (0x556468) at mapptr when setMapSizeHooks runs. NOT baked
            // (the owner-directed MAP_SIZE rule): the replacement keeps
            // the original's unified_map_offsets base (the 2D indexed
            // form per the BD7 precedent).
            unsigned int *umv_addr = (unsigned int *)&unified_map_offsets[(int)this->world_y][(int)this->world_x];   // 0x556453-6C (ftol world_y -> the row; ftol world_x -> the col)
            this->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(   // 0x55646F-7C (:1492, 0x470770)
                owner->doppleganger_creator, (RGE_Static_Object *)this, umv_addr);
        }
        (*OBSystem_Land)->vfptr->UpdateObjectObstruction(*OBSystem_Land, (RGE_Static_Object *)this);   // 0x556482-8D (slot +0x28 = 10; the pointer-to-slot derefs; the class->idb ARG cast per 15.1)
        (*OBSystem_Air)->vfptr->UpdateObjectObstruction(*OBSystem_Air, (RGE_Static_Object *)this);     // 0x55648E-97
        this->lastMoveTimeValue = this->owner->world->world_time;    // 0x55649A-A6 (lastMoveTimeValue @292; world @+0x8C; world_time @+0x10)
    }
}

// work_status @0x00556600 [0x556600,0x5566D7) 215 B (lst :571373/:571477;
// idb :3939). int, retn 14h (5 stack args). The research action reports
// first (work_type = action_type; == 103 Make tech -> get_info + 1);
// non-AI owners fall to the base Combat work_status; AI owners report
// the production queue: the Make-unit action -> get_info, else the first
// queued record's master_id; the shared tail stamps work_type = 102 and
// clears name; the queue-less path falls to the base.
// GATE TABLE: 6 rows. JOIN-INBOUND: loc_556652 x2, loc_55668D x2,
// loc_5566A8 x3, loc_5566C5 x3 - 1:1. EXITS: 3 physical.
int TRIBE_Building_Object::work_status(__int16 *work_type, __int16 *work_target, __int16 *progress, char *name, __int16 name_size)
{

    TRIBE_Action_Make_Tech *research_action = (TRIBE_Action_Make_Tech *)RGE_Action_List__get_action(this->research_actions);   // 0x556606-11 (:78, 0x406EA0; research @+0x1D4)
    if (research_action != 0)                                          // 0x55661D-1F (jz -> the owner test)
    {
        *work_target = -1;                                             // 0x556621
        *progress = 0;                                                 // 0x556626
        *work_type = research_action->action_type;                     // 0x55662B-37 (action_type @+4 - the store BEFORE the compare)
        if (*work_type == 103)                                         // 0x55662F-37 (jnz -> the owner test; 103 = Make tech)
        {
            TRIBE_Action_Make_Tech__get_info(research_action, work_target, progress, 0, 0);   // 0x556639-41 (:4265, 0x5726A0)
            return 1;                                                  // 0x556646-4F
        }
    }
    if (this->owner->vfptr->computerPlayer(this->owner) == 0)        // 0x556652-5C (slot 7 = +0x1C)
        return TRIBE_Combat_Object::work_status(work_type, work_target, progress, 0, 0);   // 0x5566C5-D1 (:4042, 0x55F260)
    *work_target = -1;                                                 // 0x55665E-63
    *progress = 0;                                                     // 0x556663
    TRIBE_Action_Make_Obj *queue_action = (TRIBE_Action_Make_Obj *)RGE_Action_List__get_action(this->production_queue_actions);   // 0x556668-73 (:119-region, 0x406EA0? no - get_action; @+0x200)
    if (queue_action != 0 && queue_action->action_type == 102)         // 0x556675-7C (102 = Make unit; NO work_type store here)
    {
        TRIBE_Action_Make_Obj__get_info(queue_action, work_target, progress, 0, 0);   // 0x55667E-86 (:4205, 0x56E7D0)
    }
    else if (this->production_queue_count > 0)                        // 0x55668D-95 (word @+0x1FA)
    {
        *work_target = this->production_queue->master_id;             // 0x556697-A0 (the record @+0)
        *progress = 0;                                                 // 0x5566A3
    }
    else
    {
        return TRIBE_Combat_Object::work_status(work_type, work_target, progress, 0, 0);   // 0x5566C5-D1
    }
    *work_type = 102;                                                  // 0x5566A8-B0 (the shared tail)
    if (name != 0)                                                     // 0x5566B2-B4
        *name = 0;                                                     // 0x5566B6
    return 1;                                                          // 0x5566B9-C2
}

// copy_obj @0x00556730 [0x556730,0x5567BC) 140 B (lst :571529/:571591;
// idb :3941 - THE PARAM = the source MASTER). void, retn 4. The mirror
// building's sprite swap: when this carries the construction sprite, the
// SOURCE master's construction sprite installs (slot 44 = +0xB0); the
// snow pair re-dresses (remove this master's snow sprite, add the
// source's at order 0x4B); srand reseeds the rand stream; the base TC
// copy_obj; the connected masters re-connect.
// GATE TABLE: 4 rows. JOIN-INBOUND: loc_556757 x1, loc_556792 x1+fall,
// loc_5567BA x1+fall - 1:1. EXITS: 1.
void TRIBE_Building_Object::copy_obj(RGE_Master_Static_Object *source)
{

    if (this->sprite == ((TRIBE_Master_Building_Object *)this->master_obj)->construction_sprite)       // 0x556738-44 (sprite @+0x1C; construction_sprite @+0x1CC = 460)
    {
        TRIBE_Master_Building_Object *source_master = (TRIBE_Master_Building_Object *)source;   // the Building-master downcast (the gate: this carries the construction sprite = the Building context)
        new_sprite(source_master->construction_sprite);   // 0x556746-51 (slot 44 = +0xB0; the source master's @460)
    }
    const int rand_seed = rand_internal();                             // 0x556758-5D (call _rand - the CRT rule: rand_internal)
    if (this->snow_flag == 1)                                         // 0x55675F-67 (byte @+0x23C = 572)
    {
        TRIBE_Master_Building_Object *source_master = (TRIBE_Master_Building_Object *)source;   // the same downcast
        RGE_Active_Sprite_List__remove_sprite(this->sprite_list,      // 0x556769-76 (:564, 0x423290)
            ((TRIBE_Master_Building_Object *)this->master_obj)->snow_sprite);                           // (@+0x1D0 = 464)
        RGE_Active_Sprite_List__add_sprite(this->sprite_list,         // 0x55677B-8D (:563, 0x4231D0)
            source_master->snow_sprite, 0x4B, 0, 0, 0);                // (the source master's @464; order 0x4B = 75)
    }
    srand_internal(rand_seed);                                         // 0x556792-98 (:155; the game's srand)
    TRIBE_Combat_Object::copy_obj(source);   // 0x55679B-A2 (the TC base)
    if (((TRIBE_Master_Building_Object *)this->master_obj)->building_connect_flag != 0)                 // 0x5567A3-AF (byte @+0x1D4 = 468)
        TRIBE_Building_Object::connect(1);                      // 0x5567B1-B5 (:3934 - OWNED (this batch), routes)
}

// research_tech @0x005571C0 [0x5571C0,0x557256) 150 B (lst :572669/
// :572738; idb :3951). u8, retn 8. The Make-Tech action factory:
// operator_new(0x48) = sizeof(TRIBE_Action_Make_Tech) = 72 (the walked:
// 14 dwords + action_type/tech_id words + 3 bytes + gap + the pads), the
// ctor (:4258), then the research list swaps to the new action. The SEH
// chunk 0x644970 = the ALLOCATION-UNWIND fold (the var_4 state machine
// collapsed into the unconditional delete - the M11 form, documented).
// GATE TABLE: 2 rows. Exits: 2.
unsigned __int8 TRIBE_Building_Object::research_tech(int tech_id, int unique_id)
{

    TRIBE_Action_Make_Tech *action = (TRIBE_Action_Make_Tech *)operator_new_internal(sizeof(TRIBE_Action_Make_Tech));   // 0x5571DA-E1 (push 48h = 72 = the walked sizeof)
    TRIBE_Action_Make_Tech *made = 0;                                  // 0x557208-0A (the alloc-fail arm)
    __try
    {
        if (action != 0)                                               // 0x5571EA-F2
            made = TRIBE_Action_Make_Tech__TRIBE_Action_Make_Tech2(action, (RGE_Action_Object *)this, tech_id, unique_id);   // 0x5571F4-06 (:4258, 0x5722C0)
        if (made == 0)                                                 // 0x55720C-16
            return 0;                                                  // 0x557244-56 (xor al, al)
        RGE_Action_List__delete_list(this->research_actions);         // 0x557218-1E (:62, 0x4064C0)
        RGE_Action_List__add_action(this->research_actions, (RGE_Action *)made);   // 0x557223-2A
        return 1;                                                      // 0x55722F-41
    }
    __except (operator_delete_internal(action), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644970 (the allocation-unwind fold; the state machine collapsed - the M11 form)
    {
    }
    return 0;                                                          // the unreachable formality (CONTINUE_SEARCH propagates; the compiler demands the path return)
}

#pragma float_control(precise, on, push)
// getTradeAmount @0x00558730 [0x558730,0x5558803) 211 B (lst :575064/
// :575147; idb :3977). double, retn 10h (4 float args). The trade-amount
// formula (the .c's exact shape; the store-rounds replicated per rule
// (e)): dx = pickupX - world_x (THE m32 store), dy = pickupY - world_y
// (unrounded, in st); the |.| fixes = X87_LT_NAN (the C0-only fchs form);
// the half extents minus 2*radius minus 1 - dx's half STORED m32, dy's
// half stays 53-bit; both clamped at 0 (X87_LT_NAN); THE ASYMMETRIC
// SQUARE (rule (k-2)): the dx side = the 53-bit square of the
// m32-rounded float via the (double) casts, the dy side = the double
// square; the 0.1 floor (flt_6545BC = dd 0.1); v10 = distance/map_width
// + 0.3f (flt_6552F0 = dd 0.30000001); the doubled-add return (the asm's
// fadd st,st = the exact x2). THE PRECISE BRACKET (rule (k)): the dx
// chain folded to subss/maxss under /fp:fast (the BD11 class) - the
// bracket pins the 53-bit chain.
// GATE TABLE: 4 rows (the C0-only clamps). JOIN-INBOUND: loc_558755,
// loc_55876A, loc_5587A6, loc_5587BB, loc_5587E0 - all 1:1. EXITS: 1
// (retn 10h, st0 live).
double TRIBE_Building_Object::getTradeAmount(float pickupX, float pickupY, float workRate, float speed)
{

    float dx = pickupX - this->world_x;                               // 0x558730-3A (fld/fsub/fstp - the m32 store, rule (e))
    double half_y = (double)pickupY - (double)this->world_y;          // 0x55873B-42 (fld/fsub - NO store - the 53-bit)
    if (X87_LT_NAN(dx, 0.0f))                                          // 0x558746-53 (fcom const_f_zero; test ah,1; jz keeps)
        dx = -dx;                                                      // 0x558753 (fchs)
    if (X87_LT_NAN(half_y, 0.0f))                                      // 0x558755-68 (fld st(1); fcomp; test ah,1; the fxch/fchs/fxch dance)
        half_y = -half_y;
    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x55876A-6D
    float half_x = (float)(dx - ((double)master->radius_x + (double)master->radius_x) - 1.0);   // 0x55876F-7A (fld rx; fadd st,st; fsubr; fsub 1.0; fstp - the m32 store)
    half_y = half_y - ((double)master->radius_y + (double)master->radius_y) - 1.0;   // 0x558780-87 (fld ry; fadd st,st; fsubp; fsub 1.0)
    if (X87_LT_NAN(half_x, 0.0f))                                      // 0x55878D-9C (fld [pX]; fcom; test ah,1; jz keeps)
        half_x = 0.0f;                                                 // 0x55879E (mov [pX], 0 - the integer zero store)
    if (X87_LT_NAN(half_y, 0.0f))                                      // 0x5587A6-B8 (fcom; test ah,1; jz keeps; the fstp st; fld zero swap)
        half_y = 0.0;
    double distance = sqrt(half_y * half_y + (double)half_x * (double)half_x);   // 0x5587BB-C9 (fld st; fmulp; fld [pX]; fmul; faddp; fsqrt - the dx square at 53-bit per rule (k-2))
    if (X87_LT_NAN(distance, 0.1f))                                    // 0x5587CB-D6 (fcom flt_6545BC = dd 0.1 @006545BC; test ah,1; jz keeps)
        distance = 0.1;                                                // 0x5587D8-DA (the fstp st; fld swap)
    const double scaled = distance / (double)this->owner->world->map->map_width + 0.3f;   // 0x5587E0-F1 (world @+0x8C; map @+0x34; fild [map+8]; fdivr; fadd flt_6552F0 = dd 0.30000001 @006552F0)
    return (distance * scaled * (double)workRate + distance * scaled * (double)workRate) / (double)speed;   // 0x5587F2-FF (fmulp; fmul [workRate]; fadd st,st = the exact x2; fdiv [speed])
}
#pragma float_control(pop)

// change_terrain @0x00557C10 [0x557C10,0x557CE4) 212 B (lst :573787/
// :573885; idb :3961). void, retn 4. The terrain change with the fog
// hiding: the live-game gate (prog_mode == 7 && the master id != 50 Farm
// -> the plain return); the viewer = world->players[curr_player]; the
// {8, 31, 228} skip set (// FARM_DEAD: baked from terrain_gen.cpp:269 -
// onFarmDead1 hooked @0x557C4E, extends {8, 31} with 228; the site
// retired) -> the owner sets immediately, the non-owner sees terrain 27
// (the depleted look); the {1, 28, 14} types set for everyone; else the
// visibility gate (get_visible on the viewer's map, the C2 col/row
// order) and the map flag gates: visible_flag set -> fog set defers /
// fog clear sets; visible_flag clear -> fog set defers / fog clear ->
// only the explored-only (128) view sets; the DEFER arm stores
// building_terrain_type @612 (the one-shot the draw trio applies).
// GATE TABLE: ~10 rows. JOIN-INBOUND: loc_557C31/55/5F/CC1/CC9/CDB/CE1 -
// all 1:1. EXITS: 3 physical.
void TRIBE_Building_Object::change_terrain(unsigned __int8 terrain_type)
{

    if ((*base_game)->prog_mode == 7 && ((TRIBE_Master_Building_Object *)this->master_obj)->id != 50)   // 0x557C1A-2B (prog_mode @+0x1DC; the master id word @+0x18; 50 = Farm)
        return;                                                        // loc_557CE1
    unsigned __int8 effective = terrain_type;                          // 0x557C34 (bl)
    TRIBE_Player *owner = this->owner;                                // 0x557C31 (@+0x18)
    TRIBE_World *world = owner->world;                                 // 0x557C38-41 (@+0x8C)
    TRIBE_Player *viewer = world->players[world->curr_player];         // 0x557C41-4B (curr_player word @+0x94; players @+0x4C)
    bool apply_now = false;
    if (effective == 8 || effective == 31 || effective == 228)         // 0x557C4E-53 (the jz + cmp/jnz; FARM_DEAD: the 228 term baked from terrain_gen.cpp:269)
    {
        if (viewer == owner)                                           // 0x557C55-57
            apply_now = true;                                          // -> loc_557CC9
        else
            effective = 27;                                            // 0x557C59-5B (bl = 1Bh - the depleted look)
    }
    if (viewer == owner)                                               // 0x557C5F-61
        apply_now = true;                                              // -> loc_557CC9
    else if (effective == 1 || effective == 28 || effective == 14)     // 0x557C63-70 (the always-visible types)
        apply_now = true;                                              // -> loc_557CC9
    else
    {
        const unsigned __int8 visible = RGE_Visible_Map__get_visible(  // 0x557C72-8F (:3860-family; the C2 col/row order: world_y pushed first, world_x second)
            viewer->visible, (int)this->world_x, (int)this->world_y);   // visible @+0x88; world_x/y @+0x48/0x4C
        RGE_Map *map = world->map;                                     // 0x557C93-99 (@+0x34)
        if (map->map_visible_flag != 0)                                // 0x557C9C-A3 (byte @+0xBF59)
            apply_now = (map->fog_flag == 0);                          // 0x557CA3-AD (byte @+0xBF5A: set = defer)
        else if (map->fog_flag != 0)                                   // 0x557CC1-63
            apply_now = false;                                         // defer
        else
            apply_now = (visible == 128);                              // 0x557CC5-C7 (cmp al, 80h - the explored-only view sets)
    }
    if (!apply_now)
    {
        this->building_terrain_type = effective;                      // 0x557CDB (the DEFER @612 - the draw trio's one-shot applies it)
        return;                                                        // loc_557CE1
    }
    TRIBE_Building_Object::set_terrain(effective);              // 0x557CC9-D0 (:3962, 0x557CF0 - unowned; the effective after the 27 rewrite)
}

// connect @0x00556160 [0x556160,0x556244) 228 B (lst :570832/:570966; idb
// :3934). void, retn 4 (others_connect). The wall/gate connector: check()
// fills the 8-neighbor connectivity array (OWNED check, routes); gates
// (group 8) skip the facet logic; others set_angle (slot 222 = +0x378 -
// OWNED, routes) and pick the facet from the connectivity pairs:
// c0&&c1&&!c2&&!c3 -> 1, c2&&c3&&!c0&&!c1 -> 0 (the asm's push ecx = the
// known-zero), c4&&c7&&!c5&&!c6 -> 3, c5&&c6&&!c4&&!c7 -> 4, default 2
// (the asm authoritative - the .c's flow render is lossy, the attack3
// class) -> set_facet (:3892); others_connect recurses into the
// connected neighbors with 0.
// GATE TABLE: ~14 rows (the tree). JOIN-INBOUND: the tree labels + the
// loop head - all 1:1. EXITS: 1.
__declspec(safebuffers) void TRIBE_Building_Object::connect(int others_connect)
{

    TRIBE_Building_Object *checks[8];                                  // 0x556146 (sub esp, 20h - the checks block; the neighbor building pointers per the check proto)
    if (this->sprite == 0)                                            // 0x556167-6C (jz -> the exit)
        return;
    TRIBE_Building_Object::check(checks);                       // 0x556172-7C (OWNED, routes)
    if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 8)                          // 0x55617C-88 (word @+0x1E; 8 = Gate - the gates skip the facet logic)
    {
        set_angle();                                // 0x55618E-92 (slot 222 = +0x378 - OWNED, routes)
        int new_facet = 2;                                             // 0x556217 (the default)
        if (checks[0] != 0 && checks[1] != 0                           // 0x556198-B8
            && checks[2] == 0 && checks[3] == 0)
            new_facet = 1;                                             // 0x5561B8
        else if (checks[2] != 0 && checks[3] != 0                      // 0x5561BC-D5 (the push ecx = the known-zero = facet 0)
            && checks[0] == 0 && checks[1] == 0)
            new_facet = 0;                                             // 0x5561D4
        else if (checks[4] != 0 && checks[7] != 0                      // 0x5561D7-F9
            && checks[5] == 0 && checks[6] == 0)
            new_facet = 3;                                             // 0x5561F7
        else if (checks[5] != 0 && checks[6] != 0                      // 0x5561FB-13
            && checks[4] == 0 && checks[7] == 0)
            new_facet = 4;                                             // 0x556213
        RGE_Static_Object::set_facet(new_facet);   // 0x556219-1F (:3892, 0x552A10)
    }
    if (others_connect != 0)                                           // 0x556220-26
    {
        for (size_t i = 0; i < _countof(checks); ++i)                  // 0x55622C-3D (edi = 8 = the declared checks[8] dimension)
        {
            if (checks[i] != 0)                                        // 0x55622C-30
                checks[i]->TRIBE_Building_Object::connect(0);          // 0x556232-34 (the direct constant -> the qualified plain-member call; others_connect = 0)
        }
    }
}

// ---------------------------------------------------------------------------
// BD13 - the regen/unload/build/death band (4 functions). The
// gbg_do_regenerate decode restarted from the regenerated files after the
// owner's IDB correction: gbg_building_unknown_4 -> building_regen_accumulator
// (int -> float, idb_types.h:9934 - the field-pun IR, the
// shield_regen_accumulator precedent). The find_unload_position/build/
// spawn_death_obj decodes were unaffected by the regen (the anchors
// unchanged).
// ---------------------------------------------------------------------------

// gbg_do_regenerate @0x00555030 [0x555030,0x55512A) 250 B (lst :569082/
// :569165; idb :3925). void, retn 0. The building self-regen driver (the
// culture-2 sleeping-objects caller + the update caller): the membership
// test (the OWNED adopted gbg_is_regenerating_bldg routes), the
// attributes[47] Building Self Regeneration Timer > 0, the hp >= 1, the
// master hp > hp gates; the accumulator = world_time_delta_seconds +
// accumulator (the m32 store - the compare consumes the UNROUNDED
// double, the field the rounded float - rule (e) split); the spend loop:
// accumulator -= timer, hp += 1.0 (the compare on the UNROUNDED hp_new -
// the split), the master-hp clamp on the ordered >=, the threshold
// underflow exit (the X87_LT_NAN macro - the literal < diverges on NaN).
// GATE TABLE: 6 rows - rows 1/2/4/5 = the literal MATCH rows (the asm
// jnz/jz = the {<=,<,NaN} exits the literals reproduce); rows 3/6 = the
// X87_LE_NAN / X87_LT_NAN macro rows (the literal forms diverge on NaN).
// JOIN-INBOUND: loc_5550C4 x2 (the loop head), loc_555118 x1, loc_555127
// x6 - 1:1. EXITS: 2 physical (the shared epilogue + the loop-drain
// epilogue).
void TRIBE_Building_Object::gbg_do_regenerate()
{

    if (TRIBE_Building_Object::gbg_is_regenerating_bldg() == 0)   // 0x555035-3C (test al, al; jz -> the exit; the constant :3924 - OWNED, routes)
        return;
    TRIBE_Player *owner = this->owner;                                // 0x555042 (@+0x18)
    if (owner->attributes[47] > 0.0f && this->hp >= 1.0f)             // 0x555045-70 (fld [eax+0BCh] = attributes[47]; fcomp zero; test ah,41h; jnz -> the exit / fld [esi+3Ch] = hp; fcomp const_f_one; test ah,1; jnz -> the exit)
    {
        TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;      // 0x555076 (@+0x14)
        if (X87_LE_NAN((double)master->hp, (double)this->hp))         // 0x555079-8D (movsx word @+0x32; fild; fcomp [esi+3Ch]; test ah,41h; jnz -> the exit - the {master_hp <= hp, NaN} set; the literal > in the .c diverges on NaN)
            return;
        const double accumulator_new = (double)owner->world->world_time_delta_seconds   // 0x555093-99 (world @+0x8C; world_time_delta_seconds @+0xA8; fld)
            + (double)this->building_regen_accumulator;               // 0x555099 (fadd [esi+274h])
        this->building_regen_accumulator = (float)accumulator_new;    // 0x5550A5 (fst - the m32 store; the compare below consumes the UNROUNDED double)
        if (accumulator_new >= (double)owner->attributes[47])          // 0x5550AB-C2 (fcomp [eax+0BCh]; test ah,1; jnz -> the exit - the threshold not reached)
        {
            while (1)
            {
                this->building_regen_accumulator -= owner->attributes[47];   // 0x5550C4-CC (fld acc; fsub [ecx]; fstp - the timer spend)
                const double hp_new = (double)this->hp + 1.0;          // 0x5550D2-D8 (fld hp; fadd const_f_one @006545B8)
                this->hp = (float)hp_new;                         // 0x5550DB (fst - the m32 store; the compare below consumes the UNROUNDED)
                if ((double)hp_new >= (double)master->hp)          // 0x5550DE-F3 (movsx; fild; fxch; fcompp; test ah,1; jz = the ordered->= break)
                {
                    this->hp = (float)master->hp;                 // 0x555118-24 (fild; fstp - the master-hp clamp)
                    return;                                        // loc_555127
                }
                if (X87_LT_NAN(this->building_regen_accumulator, (double)owner->attributes[47]))   // 0x5550F5-12 (fld acc; fcomp [eax+0BCh]; lea ecx; test ah,1; jz = the loop back - the {acc < timer, NaN} set exits; the literal < in the .c diverges on NaN)
                    return;
            }
        }
    }
}

// find_unload_position @0x00559C60 [0x559C60,0x559D83) 291 B (lst
// :577118/:577265; idb :3979). u8, retn 20h (8 stack args). The unload
// spot validator: the working point walks the 4 offsets (the center, y -
// radius_y, x + radius_x, y + radius_y - the cumulative in-place
// mutation, the .c's exact switch); each point runs the MASTER's
// check_placement virtual (slot 14 = +0x38, the established 12-push
// form) - free (0) -> unload there with count = 0; all blocked -> the
// map fallback: the ORIGINAL test point bounds-checked
// (map_width/height @+8/+0xC), the map_row_offset[row][col] tile (the
// 2D indexed form), the null tile or tile->count @+13 >= *count -> 0;
// else unload = the original point, *count = tile->count, return 1.
// DESYNC FIX 2026-12-03 (the strict re-walk): the check_placement's 11th
// stack arg = THIS BUILDING (0x559CB3 push edi - the ignore_obj slot:
// the building's own footprint must not block its own unload
// candidates); the shipped form passed 0 and every candidate
// self-blocked. THE ARGUMENT-IDENTITY CLASS, the third instance. Also:
// the fallback count gate = the signed dword compare of the
// zero-extended byte vs the full deref (the invented u8 truncation
// dropped).
// GATE TABLE: 4 switch rows + 4 bounds rows + 2 tile rows. JOIN-INBOUND:
// loc_559CAD x2, loc_559CA9 x2, loc_559D7B x6 - 1:1. EXITS: 3 physical.
unsigned __int8 TRIBE_Building_Object::find_unload_position(RGE_Master_Static_Object *unload_master, float test_pt_x, float test_pt_y, float object_radius_x, float object_radius_y, int *num_objects_on_tile, float *unload_x, float *unload_y)
{

    float pt_x = test_pt_x;                                            // 0x559C74 (var_4)
    float pt_y = test_pt_y;                                            // 0x559C78 (var_8)
    for (int side = 0; side < 4; ++side)                               // 0x559C7E-DB (ebx = the side counter; the dec-chain switch = the .c's switch render)
    {
        switch (side)
        {
        case 1:                                                        // 0x559CA1-A8 (fld var_8; fsub radius_y; fstp)
            pt_y -= object_radius_y;
            break;
        case 2:                                                        // 0x559C93-9F (fld var_4; fadd radius_x; fstp)
            pt_x += object_radius_x;
            break;
        case 3:                                                        // 0x559C89-91 (fld var_8; fadd radius_y; fstp)
            pt_y += object_radius_y;
            break;
        default:                                                       // side 0 = the center (no movement)
            break;
        }
        if (unload_master->vfptr->check_placement(                     // 0x559CAD-D2 (slot 14 = +0x38; the established 12-push form)
                unload_master, (RGE_Player *)this->owner, pt_x, pt_y, 0, 1, 1, 1, 0, 1, 1,
                (RGE_Static_Object *)this, 0) == 0)                                        // 0x559CB3 push edi - THE ARGUMENT-IDENTITY FIX 2026-12-03 (the ignore_obj slot; the class->idb arg cast per 15.1)
        {
            *unload_x = pt_x;                                          // 0x559D52-63 (fld var_4; fstp [ecx])
            *unload_y = pt_y;                                          // 0x559D65-6B (fld var_8; fstp [edx])
            *num_objects_on_tile = 0;                                  // 0x559D6D
            return 1;                                                  // 0x559D73
        }
    }
    const int map_col = (int)test_pt_x;                                // 0x559CDD-E6 (fld; __ftol)
    const int map_row = (int)test_pt_y;                                // 0x559CE7-EC (fld; __ftol)
    RGE_Map *map = this->owner->world->map;                           // 0x559CF1-FC (owner @+0x18; world @+0x8C; map @+0x34)
    if (map_col < 0 || map_col >= map->map_width                       // 0x559CF3-:0404 (test esi; jl / cmp [ecx+8]; jge)
        || map_row < 0 || map_row >= map->map_height)                  // 0x559D06-0D (test eax; jl / cmp [ecx+0Ch]; jge)
        return 0;                                                      // loc_559D7B
    RGE_Tile *tile = (RGE_Tile *)&map->map_row_offset[map_row][map_col];   // 0x559D0F-1B (mov ecx,[ecx+0xBF18]; shl esi,5; mov eax,[ecx+eax*4]; add - the 2D indexed form per the BD7 precedent)
    if (tile == 0)                                                     // 0x559D1D (jz)
        return 0;
    const unsigned __int8 tile_count = tile->TileObject_Count;         // 0x559D1F-28 (mov dl, [eax+0Dh])
    if (tile_count >= *num_objects_on_tile)                            // 0x559D2A (cmp edx(zero-extended), [ecx](the full dword); jge - the signed dword compare; the faithful form drops the invented u8 truncation of the deref)
        return 0;
    *unload_x = test_pt_x;                                             // 0x559D2C-37 (fld test_pt_x; fstp [edx])
    *unload_y = test_pt_y;                                             // 0x559D39-41 (fld test_pt_y; fstp [edx])
    *num_objects_on_tile = tile_count;                                 // 0x559D43-4A (mov [ecx], edx)
    return 1;                                                          // 0x559D48 (mov al, 1)
}

// build @0x005564C0 [0x5564C0,0x5565EE) 302 B (lst :571232/:571364; idb
// :3938). u8, retn 4. The construction driver: the linked_child[4]
// recursion forwards the amount; the active/hp gates return 1; the
// desolid block = // CONSTRUCTION_CANCEL_DESOLID_FIX: baked from
// miscbugfix.cpp:891 (construction_cancel_desolid_fix hooked @0x556511,
// replacing both calls: the version-gated UNIT_EXTRA-guarded
// cancel_desolid - the solidify call skipped on v9+; the site retired);
// the completion split (the sum > required -> build_amount = the
// excess; the literal > = the MATCH row); required >= 1.0 -> the
// proportional hp gain, else the instant full hp (the .c's exact shape);
// the master-hp cap (X87_LT_NAN - the literal < diverges on NaN);
// build_pts += build_amount (the raw sum verbatim); the completion ->
// set_object_state(RGE_OBJECT_STATE_ACTIVE) (slot 53 = +0xD4) + 1, else 0.
// GATE TABLE: 7 rows. JOIN-INBOUND: loc_5564D6 x2 (the loop head),
// loc_5564E2 x1+fall, loc_55651F x1, loc_556550 x1+fall, loc_556570
// x1+fall, loc_55658A x2, loc_5565A7 x2, loc_5565DD x2, loc_5565A5 x1 -
// 1:1. EXITS: 2 physical.
unsigned __int8 TRIBE_Building_Object::build(float build_amount)
{

    for (size_t i = 0; i < _countof(this->linked_child); ++i)         // 0x5564CB-E6 (ebx = 4 = the declared dimension)
    {
        if (this->linked_child[i] != 0)                               // 0x5564D6-DA
            this->linked_child[i]->TRIBE_Building_Object::build(build_amount);   // 0x5564DC-DD (the recursion - the direct constant -> the qualified plain-member call)
    }
    if (this->object_state != RGE_OBJECT_STATE_CONSTRUCTING || X87_LT_NAN(this->hp, 1.0f))       // 0x5564E8-:0501 (mov al,[esi+58h]; test; jnz -> 1 / fld hp; fcomp const_f_one; test ah,1; jnz -> 1 - the macro: the literal < diverges on NaN hp)
        return 1;                                                      // loc_5565DD (mov al, 1)
    if (this->desolid_flag != 0)                                      // 0x556507-0F (byte @+0x235 = 565; jz skips)
    {
        // CONSTRUCTION_CANCEL_DESOLID_FIX: baked from miscbugfix.cpp:891
        // (construction_cancel_desolid_fix hooked @0x556511, replacing the
        // solidify + cancel_desolid pair; the site retired below).
        if (current_loaded_version >= 9)                               // miscbugfix.cpp:697
        {
            UNIT_EXTRA *ud = createUnitExtra((RGE_Static_Object *)this);   // miscbugfix.cpp:699
            if (ud->solidifyCounter <= 0)                              // miscbugfix.cpp:700
            {
                cancel_exception_obj = this;                          // miscbugfix.cpp:702 (the shared global - the cancel_build_exception hook reads it)
                TRIBE_Building_Object::cancel_desolid_buildings_under_building();   // miscbugfix.cpp:703 (:3968, 0x558100 - unowned, executes the original)
                cancel_exception_obj = NULL;                           // miscbugfix.cpp:704
                ud->solidifyCounter++;                                 // miscbugfix.cpp:705
                ud->keepUnitExtra = true;                              // miscbugfix.cpp:706
            }
        }
        else
        {
            TRIBE_Building_Object::solidifyBuildingBeingConstructed();   // 0x556511-17 (:3937 - OWNED (this batch), routes)
            TRIBE_Building_Object::cancel_desolid_buildings_under_building();   // 0x556518-1A (:3968, 0x558100)
        }
    }
    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x55651F
    const double required = (double)master->build_pts_required;        // 0x556522-2D (movsx word @+0x18E; fild)
    const double built = (double)build_amount + (double)this->build_pts;   // 0x556531-39 (fld build_amount; fadd [esi+230h] @560)
    float amount = build_amount;                                       // (the arg slot - the excess rewrite below replicates)
    if (built > required)                                              // 0x55653B-42 (fcomp st(1); test ah,41h; jnz = the NOT-> path - the literal > = the MATCH row: NaN -> no rewrite)
        amount = (float)(required - (double)this->build_pts);         // 0x556544-4C (fld st; fsub [esi+230h]; fstp - the excess)
    if (required >= 1.0)                                               // 0x556550-5B (fcom const_f_one; test ah,1; jz = the < 1.0 arm)
        this->hp = (float)((double)master->hp * amount / required + (double)this->hp);   // 0x556570-85 (fild master hp @+0x32; fmul build_amount; fdiv st, st(1); fadd [esi+3Ch]; fstp)
    else
        this->hp = (float)master->hp;                                 // 0x55655D-6B (fstp st; fild; fstp - the instant full hp)
    if (X87_LT_NAN((double)master->hp, (double)this->hp))             // 0x55658A-9E (fild; fcom [esi+3Ch]; test ah,1; jz drops / fstp = the cap - the macro: the literal < diverges on NaN)
        this->hp = (float)master->hp;                                 // 0x5565A0
    const double built_sum = (double)amount + (double)this->build_pts;   // 0x5565A7-A9 (fld build_amount; fadd [esi+230h] - st0 keeps the UNROUNDED sum through the store below - the rule-(e) split)
    this->build_pts = (float)built_sum;                               // 0x5565B1 (fst - the m32 store; the round the field carries)
    if (built_sum >= required)                                         // 0x5565B7-CF (fild [required]; fxch; fcompp compares the UNROUNDED st0 vs required: C0 = sum < required; test ah,1; jnz -> 0 - the written >= on the UNROUNDED sum; the equality row completes: the sum == required -> C0 clear -> the fall)
    {
        set_object_state(RGE_OBJECT_STATE_ACTIVE);                      // 0x5565D1-D7 (slot 53 = +0xD4; 2 = ACTIVE)
        return 1;                                                      // 0x5565DD
    }
    return 0;                                                          // 0x5565E7-EE (xor al, al)
}

// spawn_death_obj @0x00556F00 [0x556F00,0x55703E) 318 B (lst :572400/
// :572520; idb :3949). RGE_Static_Object*, retn 0. The salvage death
// object: the gates (master salvage_id @544 != -1, !user_released @444);
// the salvage master = (*world->players)->master_objects[salvage_id]
// (players[0]); make_new_obj (slot 12 = +0x30) with (players[0],
// world_x, world_y, world_z); null -> skip to the base; the
// build_inventory[3] resource transfer (the stride-6 Attribute_Cost
// entries: type != -1, amount > 0, the OWNED obj_attr_id remap routes,
// the amount scaled 0.3f + 0.5f -> ftol, the total += v,
// spawned->attr_amt[remapped] = v); the tail: the total <= 0 ->
// destroy_obj (slot 56 = +0xE0), else set_attribute(spawned, 12, the
// total) (slot 62 = +0xF8) + calc_sprite_frame (slot 249 = +0x3E4);
// then the base TC spawn_death_obj -> non-null && this->snow_flag == 2
// -> the spawned's snow_flag = 2 (the .c's result[3].old_sprite = the
// base-pointer render -> the spawned's @572, the resolution presented).
// GATE TABLE: 5 rows. JOIN-INBOUND: loc_556F73 x2 (the loop head),
// loc_556FD7 x2, loc_556FDC x3, loc_55701D x5, loc_55703A x2 - 1:1.
// EXITS: 1 physical.
RGE_Static_Object * TRIBE_Building_Object::spawn_death_obj()
{

    RGE_Static_Object *spawned = 0;                                    // 0x556F63-68 (the obj local)
    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x556F06
    if (master->salvage_id != -1 && this->user_released == 0)         // 0x556F09-22 (word @+0x220 = 544; byte @+0x1BC = 444; the 2 jz/jnz -> the base)
    {
        TRIBE_World *world = (*base_game)->world;                      // 0x556F28-31 (the *base_game deref; world @0x420)
        RGE_Master_Static_Object *salvage_master =
            (*world->players)->master_objects[master->salvage_id];     // 0x556F37-42 (players @+0x4C; [edx] = players[0]; master_objects @+0x74; the salvage master - RGE_Master_Static_Object is the declared member element type)
        if (salvage_master != 0)                                       // 0x556F44 (jz -> the base)
        {
            spawned = (RGE_Static_Object *)salvage_master->vfptr->make_new_obj(             // 0x556F4A-5E (slot 12 = +0x30; the .c's exact arg order; the idb->class result cast per 15.1)
                salvage_master, (RGE_Player *)world->players[0],
                this->world_x, this->world_y, this->world_z);       // world_x/y/z @+0x48/0x4C/0x50; players[0] = the players[0] pointer (the .c's *v3->players - ONE deref; the TRIBE downcast)
            if (spawned != 0)                                          // 0x556F61-68 (jz -> the base)
            {
                int total = 0;                                         // 0x556F41-44 (ebp = 0)
                for (size_t i = 0; i < _countof(master->build_inventory); ++i)   // 0x556F73-E2 (edi = 0/6/12; the stride-6 Attribute_Cost entries; _countof per the loop-bound rule)
                {
                    if (master->build_inventory[i].type != -1          // 0x556F46-85 (word @+0x17C+i*6; -1 = the empty entry)
                        && master->build_inventory[i].amount > 0)      // 0x556F87-8F (word @+0x17E+i*6)
                    {
                        const int remapped = TRIBE_Combat_Object__obj_attr_id(   // 0x556F94-97 (:4030, 0x55E620 - OWNED, routes)
                            (TRIBE_Combat_Object *)this, master->build_inventory[i].type);
                        if (remapped != -1)                            // 0x556F9E-A1 (jz skips)
                        {
                            const int transferred = (int)((double)master->build_inventory[i].amount * 0.3f + 0.5f);   // 0x556FA3-C6 (movsx; fild; fmul flt_6552F0 = dd 0.30000001; fadd const_f_half = dd 0.5 @006545A8; __ftol)
                            total += transferred;                      // 0x556FCD (add ebp, eax)
                            ((TRIBE_Combat_Object *)spawned)->attr_amt[remapped] = (short)transferred;   // 0x556FC7-CF (mov [edx+ebx*2+17Ch], ax - attr_amt @380 = the TRIBE_Combat field; the .c's own TRIBE_Combat downcast)
                        }
                    }
                }
                if (total <= 0)                                        // 0x556FE7-A (test bp, bp; jle)
                    ((TRIBE_Combat_Object *)spawned)->destroy_obj();   // 0x557015-17 (slot 56 = +0xE0)
                else
                {
                    const float total_f = (float)total;                // 0x556FEC-FA (movsx; fild; fstp [var_14] - the float staged into the arg area)
                    ((TRIBE_Combat_Object *)spawned)->set_attribute(12, total_f);   // 0x556FFD-:0500 (slot 62 = +0xF8; 12 = the attribute index)
                    ((TRIBE_Combat_Object *)spawned)->calc_sprite_frame();   // 0x557005-0D (slot 249 = +0x3E4)
                }
            }
        }
    }
    RGE_Static_Object *result = TRIBE_Combat_Object__spawn_death_obj(  // 0x55701D-1F (:4043-family, 0x55E120 - the .lst proc line verifies)
        (TRIBE_Combat_Object *)this);
    if (result != 0 && this->snow_flag == 2)                          // 0x557024-32 (test eax; jz / mov dl,[esi+23Ch] = 572; cmp 2; jnz)
        ((TRIBE_Building_Object *)result)->snow_flag = 2;              // 0x557034 (mov [eax+23Ch], cl - the spawned's @572; the .c's result[3].old_sprite base-pointer render resolved)
    return result;                                                     // 0x55703A-3E
}

// ---------------------------------------------------------------------------
// BD14 - the gate/terrain quartet (4 functions). The FitToRect callee =
// the idb :5781 constant (0x6067E0 - the int* form; the sibling
// FitToRect2 :5782 = the __int16* variant). The ignoreList_4/units data
// globals = the cpp-local pointer-to-slot bindings (0077FBB0 / 0077FBC0,
// the .lst-verified dd 3 dup / dd 19h dup; the temp_disable_sound_playing
// precedent).
// ---------------------------------------------------------------------------

// set_terrain @0x00557CF0 [0x557CF0,0x557E9F) 431 B (lst :573894/:574096;
// idb :3962). void, retn 4. The terrain setter with the fog hiding: the
// construction-footprint rect (X1 = world_x - construction_radius_x
// @108, Y1 = world_y - construction_radius_y @112, X2 = +radius_x -
// 0.001, Y2 = +radius_y - 0.001; dbl_656B88 dq 0.001 @00656B88 - the
// literal reproduces the dq bits), FitToRect (the idb :5781, 0x6067E0)
// clamps to the map; the snow override (terrain 27 + snow_flag -> 36);
// the culture dispatch (the culture-2 switch + the FARM_TERRAIN
// bake: the culture-10 GE-civ arm -> get_geo_terrain({7->226, 8->228,
// 29->227}); the FOUNDATION_TERRAIN bake: terrain 27 -> culture 6
// keeps 6 / culture 10 -> 11; the GUNGAN_FOUNDATION bake: the
// selector-2 arm = 53 - the vanilla 4 rewritten by
// writeByte(0x557DD6, 53)): THE SWITCH INDEX = terrain - 7 (add
// eax,-7 @0x557DBE = 0xFFFFFFF9; the range [7,29], 23 cases): terrain
// 7->48, 8->31, 27->53 (the GUNGAN bake over the vanilla 4), 29->30,
// else keep - the DESYNC FIX 2026-12-05: the prior 2026-12-03 fix
// mapped the byte table with a -27 index base and fired the wrong
// terrain set {27,28,47,49}; byte_557EB8 raw-verified (0,1,4x17,2,4,3
// - jpt = {DD9,DE1,DD5,DDD,def}, the listing :574100-:574110 + the
// EXE bytes agreeing); the emitted two-level table byte-matches the
// originals); the tile walk
// sets the terrain byte @+5 (skip the same, skip the {1,23,22} tiles
// unless the new == 28; the ON_CHANGE_TERRAIN_2 bake: the protected
// tiles {4,59,142,235} skip unless the new ∈ {7,8,29,30,31,48,226,
// 227,228}); the changed
// flag -> RGE_Map__set_terrain (:1998, 0x495F80) with the ORIGINAL arg.
// GATE TABLE: the 15 rows in the review artifact (the rows 1-7 = the
// override gates, the rows 8-15 = the loops/the set). JOIN-INBOUND:
// loc_557DA5 x2, loc_557DE5 x1+fall, def_557DCE x6 (the switch arms +
// the default), loc_557E27 x2 (the col loop), loc_557E67 x1+fall,
// loc_557E0E x1+jle, loc_557E99 x2 - 1:1. EXITS: 2 physical (retn 4
// x2 paths... the single shared epilogue + the jnz into it).
// DESYNC FIX 2 2026-12-03: the corner ftols compiled subss/addss + cvttss2si
// (the D2 rule-(f) class, the cancel_desolid sibling) - the precise bracket
// + the (double) operands restore the 53-bit feeds (0x557D04-52).
#pragma float_control(precise, on, push)
void TRIBE_Building_Object::set_terrain(unsigned __int8 terrain_type)
{

    TRIBE_Player *owner = this->owner;                                // 0x557CF8 (@+0x18)
    RGE_Map *map = owner->world->map;                                  // 0x557CFB-0D (world @+0x8C; map @+0x34; ebx)
    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x557D01 (@+0x14)
    unsigned __int8 effective = terrain_type;                          // 0x557D84 (dl)
    int x1 = (int)(this->world_x - (double)master->construction_radius_x);   // 0x557D04-1A (fld radius_x @+0x6C; fld world_x @+0x48; fsub st, st(1); ftol)
    int y1 = (int)(this->world_y - (double)master->construction_radius_y);   // 0x557D1F-2A (fld world_y @+0x4C; fsub [radius_y]; ftol)
    int x2 = (int)((double)master->construction_radius_x + (double)this->world_x - 0.001);   // 0x557D2F-3C (fadd wx; fsub dbl_656B88 dq 0.001; ftol)
    int y2 = (int)((double)master->construction_radius_y + (double)this->world_y - 0.001);   // 0x557D41-52 (fld wy; fadd; fsub 0.001; ftol)
    FitToRect(&x1, &y1, &x2, &y2, 0, 0, map->map_width - 1, map->map_height - 1);   // 0x557D63-7B (the idb :5781, 0x6067E0; the 8 pushes: bottom/right/top/y2/x2/y1/x1)
    int changed = 0;                                                   // 0x557D84 (var_8 = 0)
    if (effective == 27 && this->snow_flag != 0)                      // 0x557D8C-9D (cmp dl, 1Bh; jnz / al [esi+23Ch]; test; jz)
        effective = 36;                                                // 0x557D9F-A1 (dl = 24h - the snow-covered look)
    if (owner->culture == 2)                                           // 0x557DA5-B3 (xor eax; mov al,[ecx+0A5h]; cmp 2; jnz -> the culture-6 arm)
    {
        switch (effective)                                             // 0x557DB5-D7 (and eax, 0FFh; add eax,-7 [0xFFFFFFF9 - THE INDEX = terrain - 7, the range [7,29] 23 cases]; cmp eax,16h; ja default; mov cl,byte_557EB8[eax]; jmp jpt_557DCE[ecx*4])
        {
        case 7:                                                        // byte_557EB8[0] = 0 -> jpt[0] = loc_557DD9 (the table raw-verified 2026-12-05)
            effective = 48;                                            // 0x557DD9-DB (mov dl, 30h)
            break;
        case 8:                                                        // byte_557EB8[1] = 1 -> jpt[1] = loc_557DE1
            effective = 31;                                            // 0x557DE1-E3 (mov dl, 1Fh)
            break;
        case 27:                                                       // byte_557EB8[20] = 2 -> jpt[2] = loc_557DD5 - the GUNGAN_FOUNDATION bake (terrain_gen.cpp:259 + iuserpatch.cpp:316/324 writeByte(0x557DD6, 53): the arm's imm8 vanilla 4 -> 53; 27 = the gungan foundation terrain)
            effective = 53;                                            // 0x557DD5-D7 (mov edx, 53 under the patch)
            break;
        case 29:                                                       // byte_557EB8[22] = 3 -> jpt[3] = loc_557DDD
            effective = 30;                                            // 0x557DDD-DF (mov dl, 1Eh)
            break;
        default:                                                       // def_557DCE (the effective keeps - every other selector byte = 4 -> jpt[4], the out-of-range ja -> def; the table raw-verified 2026-12-05: 0,1,4x17,2,4,3 @0x557EB8)
            break;
        }
    }
    else if (owner->culture == 10)                                     // the FARM_TERRAIN bake (terrain_gen.cpp:267 @0x557DAA onFarmTerrain: the GE-civ dispatch - the vanilla culture load replayed + the culture 2/10/else routing)
    {
        effective = (unsigned __int8)get_geo_terrain(effective);       // terrain_gen.cpp:106 ({7->226, 8->228, 29->227, default keep}); then the flow joins the foundation test below (the stub resumes 0x5557DE5)
    }
    if (effective == 27)                                               // the FOUNDATION_TERRAIN bake (terrain_gen.cpp:286 @0x557DE5 onFoundationTerrain: the vanilla culture-6 arm head replaced - the effective-first order)
    {
        if (owner->culture == 6)                                       // 0x557DEA-ED (the vanilla mov dl, al = the culture byte)
            effective = 6;
        else if (owner->culture == 10)                                 // the GE foundation
            effective = 11;
    }
    if (y1 > y2)                                                       // 0x557DF9-FF (cmp ecx, eax; jg -> the exit)
        return;
    for (int row = y1; row <= y2; ++row)                               // 0x557E0E-72 (ecx = the row counter; cmp ecx, Y2; jle)
    {
        for (int col2 = x1; col2 <= x2; ++col2)                        // 0x557E24-5D (ebp = the col; cmp ebp, edi; jle)
        {
            unsigned __int8 *terrain_byte = (unsigned __int8 *)&map->map_row_offset[row][col2].terrain_type;   // 0x557E0E-27 (mov eax,[ebx+0BF18h]; mov eax,[eax+ecx*4]; add eax,ebp; add eax,5)
            if (*terrain_byte != terrain_type                          // 0x5567E29-2F (cmp bl, cl; jz skips)
                && (*terrain_byte != 1 && *terrain_byte != 23 && *terrain_byte != 22   // 0x5567E31-3E (the {1, 23, 22} chain)
                    || terrain_type == 28)                             // 0x5567E40-43 (cmp bl, 1Ch; jnz skips)
                && (*terrain_byte != 4 && *terrain_byte != 59          // the ON_CHANGE_TERRAIN_2 bake (terrain_gen.cpp:262 @0x557E45): the protected tile set
                    && *terrain_byte != 142 && *terrain_byte != 235
                    || effective == 7 || effective == 8 || effective == 29   // the override-new set (the stub's 9 jz ladder)
                    || effective == 30 || effective == 31 || effective == 48
                    || effective == 226 || effective == 227 || effective == 228))   // (the stub skips the store when the tile is protected AND the new terrain is not in the set)
            {
                *terrain_byte = effective;                             // 0x557E45 (mov [eax], dl; the stub's terrain_change arm replays the store + the X1 reload)
                changed = 1;                                           // 0x5567E4F (var_8 = 1)
            }
        }
    }
    if (changed != 0)                                                  // 0x557E74-7B (test ecx, ecx; jz -> the exit)
        RGE_Map__set_terrain(map, 0, 0, x1, y1, x2, y2, terrain_type, 0, 0);   // 0x557E7D-94 (:1998, 0x495F80; the ORIGINAL terrain arg)
}
#pragma float_control(pop)
// ---------------------------------------------------------------------------
// cancel_desolid_buildings_under_building @0x00558100
// [0x558100,0x558293) 403 B (lst :574396/:574566; idb :3968). void,
// retn 0. The construction-footprint cancel: the rect = the footprint
// +-5 tiles clamped to the map (x1 = ftol(world_x - radius_x) - 5, y1 =
// ftol(world_y - radius_y) - 5, x2 = ftol(radius_x + world_x) + 5, y2 =
// ftol(radius_y + world_y) + 5 - the 53-bit differences feed the ftols,
// the precise bracket per rules (f)/(k)); the tile walk: the tile count
// @+13 != 0 -> the Object_List @20 walk: the object's master_type == 80
// && the object's desolid_flag @565 != 0 -> the overlap test |dx| <
// rx_sum && |dy| < rx_sum (THE SAME SUM BOTH AXES - this.master.radius_x
// + obj.master.radius_x, the asm's var_C reuse at 0x558233/0x558242,
// radius_y never read) -> cancel_build(obj) (OWNED, routes; ecx = the
// object). THE FLOAT COMPARES = the X87_LT_NAN class (test ah,1 = the
// C0-only {<, NaN} mask at 0x558204/217/239/248; the |dx|/|dy|
// negations skip on the NOT-less; the overlap tests proceed on
// {<, NaN} - a NaN delta cancels).
// DESYNC FIX 2026-12-03 (the strict re-walk vs [0x558100,0x558293)):
// (1) D1 - the shipped body indexed map_row_offset[row] with a FIXED
// row (the dead row_ptr/col_left locals were the transcription tell):
// row y1 was re-scanned row_left times and rows y1+1..y2 NEVER scanned.
// The fix advances the row index - the asm's var_14 += 4 walk
// (0x558272-7E) and the .c's `v19 = &v8[v3]` + `++v19` agree.
// (2) D2 - the corner ftols consumed subss/addss-rounded differences
// (the rule-(f) class, the check_placement FIX #6 sibling); the bracket
// + the explicit (double) operands restore the 53-bit feeds
// (0x55810C-50).
// (3) D3 - the 0x55824D CALL-REDIRECT baked (miscbugfix.cpp:899
// setHookCall -> the cancel_build_exception guard, :727-731: skip when
// obj == cancel_exception_obj, the marker armed by build_new's
// CONSTRUCTION_CANCEL_DESOLID_FIX block) - the pre-fix body called the
// plain cancel_build, silently reverting the live patch.
// GATE TABLE: the 16 rows in the review artifact (16 asm conditional
// branches = 16 rows = the emitted jcc count, the codegen folds
// decoded per row). JOIN-INBOUND (jmp+fall): loc_558174 1+1,
// loc_55817A 1+1, loc_558185 1+1, loc_55818C 1+1, loc_5581A2 1+1 (the
// row loop), loc_5581BE 1+1 (the col loop), loc_5581D3 1+1 (the object
// loop), loc_558252 4+1 (the type/desolid/dx/dy skips + the call
// fall), loc_558264 1+1, loc_558272 1+1, loc_55828C 1+1 (the exit) -
// 1:1. EXITS: 1 physical (loc_55828C).
#pragma float_control(precise, on, push)
void TRIBE_Building_Object::cancel_desolid_buildings_under_building()
{

    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x558109 (@+0x14)
    int x1 = (int)((double)this->world_x - (double)master->radius_x) - 5;     // 0x55810C-22 (fld wx @+0x48; fsub radius_x @+0x3C; ftol; sub 5 - the 53-bit feed)
    int y1 = (int)((double)this->world_y - (double)master->radius_y) - 5;     // 0x558117-26 (fld wy @+0x4C; fsub radius_y @+0x40; ftol; sub 5)
    int x2 = (int)((double)master->radius_x + (double)this->world_x) + 5;     // 0x55812B-36 (fld radius_x; fadd wx; ftol; add 5)
    int y2 = (int)((double)master->radius_y + (double)this->world_y) + 5;     // 0x55813B-50 (fld ry; fadd wy; ftol; add 5)
    RGE_Map *map = this->owner->world->map;                           // 0x55814D-5B (owner @+0x18; world @+0x8C; map @+0x34)
    if (x1 < 0)                                                        // 0x558153-6C (test ebx; jge keeps)
        x1 = 0;                                                        // 0x55816C
    if (y1 < 0)                                                        // 0x558174-78 (test edi; jge keeps)
        y1 = 0;                                                        // 0x558178 (xor edi, edi)
    if (x2 >= map->map_width)                                          // 0x55817A-81 (cmp var_1C, edx; jl keeps; dec edx)
        x2 = map->map_width - 1;                                       // 0x558180-81
    if (y2 >= map->map_height)                                         // 0x558185-89 (cmp eax, esi; jl keeps; lea eax, [esi-1])
        y2 = map->map_height - 1;                                      // 0x558189
    if (y2 < y1)                                                       // 0x55818C-8E (cmp edi, eax; jg -> the exit)
        return;
    int row = y1;                                                      // 0x558194-9A (var_14 = &map_row_offset[y1])
    int row_left = y2 - y1 + 1;                                        // 0x558194-9E (var_4 = y2 - y1 + 1)
    do
    {
        if (x1 <= x2)                                                  // 0x5581A2-AC (cmp x1, x2; jg -> the row done)
        {
            for (int col = x1; col <= x2; ++col)                       // 0x5581BE-6C (the running tile += 32 per col)
            {
                RGE_Tile *tile = (RGE_Tile *)&map->map_row_offset[row][col];   // 0x5581BE-C4 (*var_14 + ebx - THE ADVANCED ROW; the stride 32)
                if (tile->TileObject_Count != 0)                       // 0x5581C8-D1 (mov al, [esi+0Dh]; test; jbe -> the col done)
                {
                    for (int i = 0; i < tile->TileObject_Count; ++i)   // 0x5581D3-5A (edi vs the FRESH count 0x558255; jl)
                    {
                        TRIBE_Building_Object *obj = (TRIBE_Building_Object *)tile->Object_List[i];   // 0x5581D3-92 ([esi+14h] load + [eax+edi*4] - the RGE_Static_Object** array base, idb_types.h:4211)
                        TRIBE_Master_Building_Object *obj_master = (TRIBE_Master_Building_Object *)obj->master_obj;   // 0x5581D9 (@+0x14)
                        if (obj_master->master_type == 80              // 0x5581DC-E0 (cmp byte [edx+4], 50h; jnz skips; 80 = BUILDING)
                            && obj->desolid_flag != 0)                 // 0x5581E2-EA (byte @+0x235 = 565; test; jz skips)
                        {
                            double dx = (double)obj->world_x - (double)this->world_x;   // 0x5581EC-F0 (fld [ecx+48h]; fsub [ebp+48h] - st0, unrounded)
                            float dy = (float)((double)obj->world_y - (double)this->world_y);   // 0x5581F2-F8 (fld/fsub; fstp var_18 - the m32 store, rule (e))
                            if (X87_LT_NAN(dx, 0.0))                   // 0x5581FC-209 (fcom zero; test ah,1; jz keeps)
                                dx = -dx;                              // 0x558209 (fchs)
                            if (X87_LT_NAN(dy, 0.0f))                  // 0x55820B-22 (fld var_18; fcomp zero; test ah,1; jz keeps; fld/fchs/fstp)
                                dy = -dy;
                            const float rx_sum = (float)((double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x   // 0x558226-2F (mov eax, [ebp+14h] - the PER-OBJECT re-read; fld [eax+3Ch]; fadd [edx+3Ch]; fstp var_C)
                                + (double)obj_master->radius_x);
                            if (X87_LT_NAN(dx, rx_sum) && X87_LT_NAN(dy, rx_sum))   // 0x558233-4B (fcomp var_C x2 - THE SAME SLOT both axes; test ah,1; jz skips)
                                TRIBE_Building_Object__cancel_build_exception(obj);   // 0x55824D - BAKED (miscbugfix.cpp:899 setHookCall redirects this original call site to the :727 guard: obj != cancel_exception_obj -> cancel_build; the marker armed by build_new's CONSTRUCTION_CANCEL_DESOLID_FIX block)
                        }
                    }
                }
            }
        }
        ++row;                                                         // 0x558272-7E (var_14 += 4 - THE ROW ADVANCE, the D1 fix)
    }
    while (--row_left != 0);                                           // 0x55827D-86 (var_4 -= 1; jnz)
}
#pragma float_control(pop)

// ---------------------------------------------------------------------------
// findUnitsUnderGate @0x00558520 [0x558520,0x5586A3) 387 B (lst
// :574836/:574984; idb :3974). void, retn 10h (4 stack args). The
// under-gate unit census: the ignore list = the OWNED local int[3]
// (this->id, the two linked children's ids); SetIgnoreList (slot 21 =
// +0x54); SetBufferRadius(sys, 1, 0.40000001f) (slot 23 = +0x5C);
// CheckForCollisions (slot 19 = +0x4C) between the two wing positions
// with 16/the results/10/-2; the result walk: the count gate, the
// Object null gate, the group skip set {6 Wall, 18 Building, 8 Gate,
// 10 Turret, 9 Fortress} (the .c's exact chain), the maximumSpeed
// virtual (slot 98 = +0x188) >= 1e-7 (flt_6565F4 dd 1.0e-7 @006565F4)
// OR the owner id != 0 -> the unit fills + numberUnits++; the isAlly
// == 1 (slot 9 = +0x24) -> numberAlliedUnits++; the tail SetBufferRadius
// (sys, 0, 0). The second caller = the unowned TRIBE_Player__open_and_
// close_gates+9F (through the hook).
// GATE TABLE: the 11 rows in the review artifact. JOIN-INBOUND:
// loc_5585DE x2 (the walk loop), loc_558645 x1+fall, loc_55867D x6 - 1:1.
// EXITS: 1 physical.
__declspec(safebuffers) void TRIBE_Building_Object::findUnitsUnderGate(int *units, int *numberUnits, int maxNumberUnits, int *numberAlliedUnits)
{

    int ignore_list[3];                                                // the OWNED storage (the .data:0077FBB0 counterpart - the sole accessor)
    ignore_list[0] = this->id;                                        // 0x55852B-33 (id @+0x10)
    ignore_list[1] = this->linked_child[0]->id;                       // 0x558538-43 (the child @+0x1E0; id @+0x10)
    ignore_list[2] = this->linked_child[1]->id;                       // 0x558549-52 (the child @+0x1E4; id @+0x10)
    (*OBSystem_Land)->vfptr->SetIgnoreList(*OBSystem_Land, 1, ignore_list, 3);   // 0x558558-60 (slot 21 = +0x54)
    (*OBSystem_Land)->vfptr->SetBufferRadius(*OBSystem_Land, 1, 0.40000001f);   // 0x558563-72 (slot 23 = +0x5C; 1053609165 = 0x3ECCCCCD = 0.4f)
    int result_count = 0;                                              // 0x558594-96 (v11 = 0)
    ObsRecord *results[10];                                            // 0x558587 (v12[10])
    (*OBSystem_Land)->vfptr->CheckForCollisions(*OBSystem_Land,        // 0x558575-AD (slot 19 = +0x4C; the 12-arg form)
        this->linked_child[0]->world_x, this->linked_child[0]->world_y,
        this->linked_child[1]->world_x, this->linked_child[1]->world_y,
        16, &result_count, results, 10, -2, 0, 0);
    *numberUnits = 0;                                                  // 0x5585B8
    *numberAlliedUnits = 0;                                            // 0x5585BE
    if (result_count > 0)                                              // 0x5585C4-D4 (test; jle -> the restore)
    {
        int index = 0;                                                 // 0x5585D0 (ebp = 0)
        ObsRecord **record = results;                                  // 0x5585DA (edi = v12)
        do
        {
            if (*numberUnits >= maxNumberUnits)                        // 0x5585DE-E6 (jge -> the exit)
                break;
            RGE_Static_Object *unit = (RGE_Static_Object *)(*record)->Object;   // 0x5585EC-EE (the ObsRecord->Object @+8; the idb->class RESULT cast per 15.1 - the converted class)
            if (unit != 0)                                             // 0x5585F1-F3 (jz skips)
            {
                const __int16 group = ((TRIBE_Master_Building_Object *)unit->master_obj)->object_group;  // 0x5585F9-FC (word @+0x1E)
                if (group != 6 && group != 18 && group != 8            // 0x5586-1C (the skip set {6 Wall, 18 Building, 8 Gate, 10 Turret, 9 Fortress})
                    && group != 10 && group != 9)
                {
                    if (unit->maximumSpeed() >= 0.0000001f             // 0x558620-31 (slot 98 = +0x188; fcomp flt_6565F4 = 1e-7 @006565F4; test ah,1 = the C0 {<, NaN}; jz = the count; the named virtual on the CONVERTED class - the implicit dispatch)
                        || unit->owner->id != 0)                       // 0x558633-43 (the owner @+0x18; id @+0xA0)
                    {
                        units[*numberUnits] = unit->id;                // 0x558645-53 (id @+0x10)
                        ++*numberUnits;                                // 0x558656-5B
                        if (this->owner->vfptr->isAlly(this->owner, unit->owner->id) == 1)   // 0x55865D-75 (slot 9 = +0x24)
                            ++*numberAlliedUnits;                      // 0x558677-7B
                    }
                }
            }
            ++index;                                                   // 0x556681
            ++record;                                                  // 0x556682
        }
        while (index < result_count);                                  // 0x556685-87 (jl)
    }
    (*OBSystem_Land)->vfptr->SetBufferRadius(*OBSystem_Land, 0, 0);    // 0x55868D-99 (slot 23 = +0x5C)
}

// ---------------------------------------------------------------------------
// updateGate @0x00558390 [0x558390,0x558515) 389 B (lst :574700/:574827;
// idb :3973). void, retn 0. The gate open/close driver: the gates
// (open_close_id @526 != -1, state == 2); the mFirstUpdate endpoints
// fetch (the linked children's position virtual, slot 171 = +0x2AC -
// the copy-out getter consumed before the next fetch; the .c's x/z/y
// store order); the open arm (radius_z > 1e-7 && allies > 0 && !locked
// -> openGate the PLAYER slot 86 = +0x158 + mCloseTimer = 0); the close
// arm (radius_z <= 1e-7 || allies <= 0 || locked -> radius_z < 1e-7 &&
// !units -> the timer: <= 0 -> 0.5f, else -= world_time_delta_seconds
// (the store + the st0 stays - the rule-(e) split) -> the drained < 0
// (the X87_LT_NAN macro - the literal < diverges on NaN) -> mCloseTimer
// = 0 + closeGate (the PLAYER slot 85 = +0x154)).
// GATE TABLE: the 14 rows in the review artifact. JOIN-INBOUND:
// loc_55841E x2, loc_558499 x4, loc_558511 x6 - 1:1. EXITS: 4 physical
// (the early retn + the shared epilogues).
__declspec(safebuffers) void TRIBE_Building_Object::updateGate()
{

    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;          // 0x558396 (@+0x14)
    if (master->open_close_id == -1 || this->object_state != RGE_OBJECT_STATE_ACTIVE)       // 0x558399-AB (word @+0x20E = 526; byte @+0x58; the 2 jz exits)
        return;                                                        // loc_558511
    int units_buf[25];                                                 // the OWNED storage (the .data:0077FBC0 counterpart - the 25-entry maxNumberUnits buffer; the sole accessors)
    int number_units;                                                  // the .c: uninitialized - the callee zeroes
    int number_allied;
    if (this->mFirstUpdate == 1)                                      // 0x5583B1-B8 (cmp dword [esi+25Ch], 1; jnz -> loc_55841E)
    {
        BVector endpoints;                                             // 0x5583BA (lea eax, [esp+var_C] - the copy-out buffer)
        BVector const *pt = this->linked_child[0]->position(&endpoints);   // 0x5583BC-C7 (slot 171 = +0x2AC)
        this->mEndpoint1.x = pt->x;                                   // 0x5583CD-D5 ([esi+240])
        this->mEndpoint1.z = pt->z;                                   // 0x5583DB-E1 ([esi+248])
        this->mEndpoint1.y = pt->y;                                   // 0x5583E1-E7 ([esi+244])
        pt = this->linked_child[1]->position(&endpoints);   // 0x5583E7-F4 (the second fetch - the first consumed)
        this->mEndpoint2.x = pt->x;                                   // 0x5583FA-:0402 ([esi+24C])
        this->mFirstUpdate = 0;                                       // 0x558411 ([esi+25Ch] = 0)
        this->mEndpoint2.z = pt->z;                                   // 0x55841B ([esi+250])
        this->mEndpoint2.y = pt->y;                                   // 0x55841D ([esi+250])
    }
    if (this->mGateLocked != 1 || X87_LE_NAN(master->radius_z, 0.0000001f))   // 0x55841E-38 (the rows 6-7: the locked != 1 -> loc_55843E; the radius_z {<=, NaN} -> loc_55843E; the ordered > -> the exit - the literal <= diverges on NaN -> the macro)
    {
        TRIBE_Building_Object::findUnitsUnderGate(units_buf, &number_units, 25, &number_allied);   // 0x55843E-51 (OWNED - this batch; the same-TU direct call to the replacement)
        master = (TRIBE_Master_Building_Object *)this->master_obj;                                    // 0x558456 (the INVISIBLE-MUTATOR re-read after the call)
        if (X87_LE_NAN(master->radius_z, 0.0000001f) || number_allied <= 0   // 0x558459-79 (the rows 8-9: the {<=, NaN} / the allies <= 0 -> loc_558499)
            || this->mGateLocked != 0)                                // 0x558471-79 (jnz -> loc_558499)
        {
            if (X87_LT_NAN(master->radius_z, 0.0000001f) && number_units == 0)   // 0x558499-AF (the rows 11-12: the radius_z {<, NaN} - the literal < diverges on NaN -> the macro - && !units)
            {
                if (X87_LE_NAN(this->mCloseTimer, 0.0f))              // 0x5584B1-C2 (fld [esi+260h]; fcomp zero; test ah,41h; jnz -> 0.5 - the {<=, NaN} set; the literal <= diverges on NaN -> the macro)
                    this->mCloseTimer = 0.5f;                         // 0x558507 (mov dword [esi+260h], 3F000000)
                else
                {
                    TRIBE_Player *owner = this->owner;                // 0x5584C4 (the re-read)
                    const double drained = (double)this->mCloseTimer - (double)owner->world->world_time_delta_seconds;   // 0x5584CD-D9 (fld [esi+260h]; fsub [edx+0A8h])
                    this->mCloseTimer = (float)drained;               // 0x5584D9 (fst - the m32 store; the compare below consumes the UNROUNDED - the rule-(e) split)
                    if (X87_LT_NAN(drained, 0.0f))                     // 0x5584DF-EA (fcomp zero; test ah,1; jz -> the exit - the {drained < 0, NaN} set -> the close; the literal < diverges on NaN -> the macro)
                    {
                        this->mCloseTimer = 0.0f;                     // 0x5584EC-EF
                        owner->vfptr->closeGate(owner, this->id);     // 0x5584F9-FC (the PLAYER slot 85 = +0x154; id @+0x10)
                    }
                }
            }
        }
        else
        {
            TRIBE_Player *owner = this->owner;                        // 0x558471-74 (the re-read)
            owner->vfptr->openGate(owner, this->id);                  // 0x558476-84 (the PLAYER slot 86 = +0x158; id @+0x10)
            this->mCloseTimer = 0.0f;                                 // 0x55848A
        }
    }
}

// set_object_state @0x00554710
// [0x554710,0x554EB4) 1956 B (lst :568232/:568927; idb :3922). void,
// retn 4 (1 stack arg, u8). SINGLE-PASS (1956 < 4096; 2 gotos; 3
// back-edges). The Building state driver: the linked_child[4] state
// propagation; the pre-state head (the built-count + the nomad lock,
// the construction solidify); the connect gate (new == 0); then the
// two arms - the COMPLETION arm (state 0 -> new 2: build_pts =
// build_pts_required, give_building_attribute (slot 257), the built
// un/explore pair (slots 89/88), the master get_sprite -> new_sprite
// (slot 44), the facet, set_frame, the connect, the on_build_make_obj
// spawn (the OB removals, the clear rect, the hp carry, the mROO
// mark), the rand/srand save-restore around the snow terrain check
// (the SNOW_TERRAIN bake), change_terrain, the tech, the
// combat_comparison-gated construction sound + the 105 notification
// (slot 17), registerBuild (slot 93), the build-cost walk ([98]/[165]
// or [184]), the history events 6/4, the id-gated 1.0f attribute
// grants (the ZANNFORT bake after the id-82 write), the scenario
// sleep (the ON_SLEEP bake)) and the CANCEL arm (new 3 && state 2:
// take_building_attribute (slot 256), the dopple removal, the clear
// rect, the three id-gated -1.0f drains with the X87_LT_NAN clamps
// (the ZANNFORT bake after the id-82 write), change_terrain(1), the
// snow removal); the garrison_sprite removal loop (the fresh
// re-reads); the TC base call (:3996, OWNED, routes); the v43
// tech-undo tail (find_by_master_id :2300) and the v44
// build_and_go_away destroy tail (slot 56).
// BAKES (all four interior sites retired, the details at the sites):
// ON_SLEEP (sleepingobjects.cpp:83 @0x554C17), SNOW_TERRAIN
// (terrain.cpp:1401 @0x554995), ZANNFORT built/destroyed
// (zannfort.cpp:84/:85 @0x554B81/@0x554D9C).
// GATE TABLE: the 68 rows in the review artifact (68 asm conditional
// branches = 68 rows; the 3 x87 clamps = test ah,1 = X87_LT_NAN; the
// replaced dispatch regions 24/46 emit as the bake calls). The corner
// ftols = the 53-bit feeds under the precise bracket (the rules
// (f)/(k); the 0.01f float literal per the teleport constant ruling).
// JOIN-INBOUND: all 1:1 (the table in the review artifact). EXITS: 1
// physical (loc_554EAD).
#pragma float_control(precise, on, push)
void TRIBE_Building_Object::set_object_state(char new_object_state)
{

    int built_flag = 0;                                                // 0x55471B (var_5 = 0)
    int cancel_tech_flag = 0;                                          // 0x55471F (var_6 = 0)
    for (size_t i = 0; i < _countof(this->linked_child); ++i)         // 0x554723-45 (edi = +0x1E0; the 4-walk)
    {
        TRIBE_Building_Object *child = this->linked_child[i];
        if (child != 0)                                                // 0x554730-32
            child->set_object_state(new_object_state);   // 0x55473A-3B (slot 53 = +0xD4)
    }
    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING)                                      // 0x554747-4A
    {
        if (new_object_state >= RGE_OBJECT_STATE_ACTIVE)                                     // 0x55474C-51
        {
            RGE_Player__update_built_object_count((RGE_Player *)this->owner,   // 0x554753-60 (:2661; movsx the i16 id)
                ((TRIBE_Master_Building_Object *)this->master_obj)->id, 1);
            if (this->owner->cp_nomad_tc_build_lock != 0              // 0x554765-6E
                && ((TRIBE_Master_Building_Object *)this->master_obj)->id == 109)                       // 0x554770-78
                this->owner->cp_nomad_tc_build_lock = 0;              // 0x55477A
        }
        if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING                                   // 0x554780-83 (the re-read)
            && new_object_state != RGE_OBJECT_STATE_CONSTRUCTING)                                  // 0x554785-89
            TRIBE_Building_Object::solidifyBuildingBeingConstructed();   // 0x55478B-8D (:3937, OWNED - routes)
    }
    if (new_object_state == RGE_OBJECT_STATE_CONSTRUCTING                                          // 0x554792-96
        && ((TRIBE_Master_Building_Object *)this->master_obj)->building_connect_flag != 0)              // 0x554798-A1
        TRIBE_Building_Object::connect(1);                      // 0x5547A3-A7 (:3934, OWNED - routes)
    if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING && new_object_state == RGE_OBJECT_STATE_ACTIVE)             // 0x5547AC-BC (the COMPLETION arm)
    {
        built_flag = 1;                                                // 0x5547C7 (var_5)
        this->build_pts = (float)((TRIBE_Master_Building_Object *)this->master_obj)->build_pts_required;   // 0x5547C2-DD (movsx the i16; fild; fstp m32)
        give_building_attribute_to_owner();         // 0x5547E3 (slot 257 = +0x404)
        if (this->built == 0)                                         // 0x5547E9-EF
        {
            this->built = 1;                                          // 0x5547FE
            unexplore_terrain((RGE_Player *)this->owner, 1, -1, 0);   // 0x5547F1-05 (slot 89 = +0x164)
            explore_terrain((RGE_Player *)this->owner, 0, -1, 0);   // 0x55480B-17 (slot 88 = +0x160)
        }
        RGE_Sprite *sprite = ((TRIBE_Master_Building_Object *)this->master_obj)->vfptr->get_sprite((TRIBE_Master_Building_Object *)this->master_obj,   // 0x55481D-25 (the master slot 1 = +4; the explicit-this downcast per the member's declared param)
            (RGE_Static_Object *)this);
        new_sprite(sprite);                       // 0x554828-2B (slot 44 = +0xB0)
        if (((TRIBE_Master_Building_Object *)this->master_obj)->building_connect_flag == 0              // 0x554831-3A
            && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 34                   // 0x55483C-44
            && ((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 36)                  // 0x554846-4A
            this->facet = ((TRIBE_Master_Building_Object *)this->master_obj)->building_facet;          // 0x55484C-52 (byte @+0x1D6 -> @+0x45)
        this->sprite_list->vfptr->set_frame(this->sprite_list, this->sprite,   // 0x554855-67 (slot 7 = +0x1C)
            this->default_frame);                                     // (THE RUNTIME field [esi+234h] @564 - the base-register identity; movzx u8 -> i16)
        if (((TRIBE_Master_Building_Object *)this->master_obj)->building_connect_flag != 0)             // 0x55486A-73 (the re-read)
            TRIBE_Building_Object::connect(1);                  // 0x554875-79
        if (((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_obj > -1)                 // 0x55487E-89 (word, jle)
        {
            (*OBSystem_Land)->vfptr->RemoveObjectObstruction(*OBSystem_Land,   // 0x55488F-98 (slot 11 = +0x2C)
                (RGE_Static_Object *)this);
            (*OBSystem_Air)->vfptr->RemoveObjectObstruction(*OBSystem_Air,   // 0x55489B-A4
                (RGE_Static_Object *)this);
            if (this->tile != 0 && this->linked_owner == 0)          // 0x5548A7-B2
            {
                RGE_Map__clear_map_area_reference(this->owner->world->map,   // 0x5548B4-FF (:1954; the push order y2/x2/y1/x1 = (x1,y1,x2,y2))
                    (int)((double)this->world_x - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x),   // 0x5548E6-F2 (fld wx; fsub rx; ftol - the 53-bit feed)
                    (int)((double)this->world_y - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y),   // 0x5548DA-E1
                    (int)((double)this->world_x + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x - 0.01f),   // 0x5548C8-D5 (fadd; fsub flt_654978)
                    (int)((double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y + (double)this->world_y - 0.01f));   // 0x5548B7-C3
            }
            const float hp_carry = (float)((double)((TRIBE_Master_Building_Object *)this->master_obj)->hp - (double)this->hp);   // 0x55490D-31 (fild the i16 hp; fsub hp; fstp m32 - rule (e))
            RGE_Static_Object *spawned = (RGE_Static_Object *)this->owner->vfptr->make_new_object(   // 0x554935 (slot 45 = +0xB4; the idb->class result cast)
                this->owner, ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_obj,
                this->world_x, this->world_y, this->world_z, 1);
            spawned->hp -= hp_carry;                                   // 0x55493B-42
            this->mROOAlreadyCalled = 1;                              // 0x554944-45
        }
        int const seed = rand_internal();                              // 0x55494C-51 (the game's CRT rand; the save for srand)
        if (this->snow_flag == 0)                                     // 0x554953-5B
        {
            const int tile_x = (int)this->world_x;                    // 0x55495D-60 (ftol)
            const int tile_y = (int)this->world_y;                    // 0x554965-6A (ftol)
            if (tile_x >= 0 && tile_y >= 0)                            // 0x55496F-75
            {
                const unsigned __int8 terrain =                        // 0x554977-91 ([eax+edi+5]; the 32-byte stride)
                    this->owner->world->map->map_row_offset[tile_y][tile_x].terrain_type;
                if (isSnow(terrain))                                   // the SNOW_TERRAIN bake (terrain.cpp:1401 @0x554995 - the 16-case switch dispatch replaced by isSnow; snow -> the add arm 0x5549AE, else -> the default 0x5549CC)
                {
                    RGE_Active_Sprite_List__add_sprite(this->sprite_list,   // 0x5549AE-C0 (:563; order 75 = 0x4B)
                        ((TRIBE_Master_Building_Object *)this->master_obj)->snow_sprite, 75, 0, 0, 0);
                    this->snow_flag = 1;                              // 0x5549C5
                }
            }
        }
        srand_internal((unsigned int)seed);                            // 0x5549CC-D1 (the RNG-stream restore)
        if (((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tile > -1)                // 0x5549D5-E2 (word, jle)
            TRIBE_Building_Object::change_terrain(// 0x5549E4-ED (:3961, OWNED - routes)
                (unsigned __int8)((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tile);   // (the low-byte read, 0x5549E4)
        if (((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tech > -1)                // 0x5549F2-FF (word, jle)
            TRIBE_Player_Tech__do_tech(this->owner->tech_tree,        // 0x554A01-0B (:5021; tech_tree @+0x1D94)
                ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tech);
        if (*combat_comparison == 0)                                   // 0x554A10-16 (the byte global @0x6A35FC)
        {
            if (((TRIBE_Master_Building_Object *)this->master_obj)->construction_sound != 0             // 0x554A18-23
                && this->owner->id == this->owner->world->curr_player)   // 0x554A25-3D (world->curr_player @+0x94 i16)
                RGE_Sound__play(((TRIBE_Master_Building_Object *)this->master_obj)->construction_sound, // 0x554A3F-45 (:3662)
                    1, 0, 0, -1, -1);
            if (((TRIBE_Master_Building_Object *)this->master_obj)->object_group != 34                  // 0x554A4A-52
                && this->linked_owner == 0                            // 0x554A54-5A
                && ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_obj == -1)         // 0x554A5C-63
                (*base_game)->vfptr->notification(*base_game, 105, this->owner->id,   // 0x554A65-83 (slot 17 = +0x44; the explicit this through the idb vtbl)
                    ((TRIBE_Master_Building_Object *)this->master_obj)->id, this->id, 0);
        }
        this->owner->vfptr->registerBuild(this->owner,               // 0x554A86-93 (slot 93 = +0x174)
            (RGE_Static_Object *)this, this->unique_build_id);
        int cost = 0;                                                  // 0x554A9C-A2
        for (size_t i = 0; i < _countof(((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory); ++i)   // 0x554AA7-C2 (the stride-6 walk)
        {
            if (((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].type >= 0        // 0x554AAD-B1 (the i16 signed)
                && ((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].flag == 1)    // 0x554AB3-B6
                cost += ((TRIBE_Master_Building_Object *)this->master_obj)->build_inventory[i].amount;  // 0x554AB8-BC
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 82)                               // 0x554AC4-D1
            TRIBE_History_Info__add_history_event(this->owner->history,   // 0x554AD3-EA (:4067; history @+0x23DC; new_data1 = (float)owner_id)
                6, (float)this->owner->id, 0.0f, 0);
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                              // 0x554AEF-B19
            TRIBE_History_Info__add_history_event(this->owner->history,   // 0x554AFD-B14
                4, (float)this->owner->id, 0.0f, 0);
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 104)                              // 0x554B19-21
            this->owner->vfptr->add_attribute_num(this->owner, 52, 1.0f, 0);   // 0x554B23-2E (slot 32 = +0x80)
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                              // 0x554B36-3D
        {
            this->owner->vfptr->add_attribute_num(this->owner, 42, 1.0f, 0);   // 0x554B3F-4C
            this->owner->vfptr->add_attribute_num(this->owner, 174, 1.0f, 0);   // 0x554B52-62
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 82)                               // 0x554B68-6F
        {
            this->owner->vfptr->add_attribute_num(this->owner, 134, 1.0f, 0);   // 0x554B71-81
            zannfort_onChange((RGE_Player *)this->owner);             // the ZANNFORT bake (zannfort.cpp:84 @0x554B81 - the stub replays the call then onChange then resumes the 173-add)
            this->owner->vfptr->add_attribute_num(this->owner, 173, 1.0f, 0);   // 0x554B87-97
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 82 || ((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)   // 0x554B9D-BAC
            this->owner->vfptr->add_attribute_num(this->owner, 184, (float)cost, 0);   // 0x554BC0-C02 (the fstp into the arg slot - the .c's __stdcall render = the IDA mis-level)
        else if (this->linked_owner == 0                              // 0x554BAE-B4
            && ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_obj == -1)             // 0x554BB6-BE
        {
            const float costf = (float)cost;                           // 0x554BC0-C8 (fild; fstp m32 - the shared float form)
            this->owner->vfptr->add_attribute_num(this->owner, 98, costf, 0);   // 0x554BCB-D5
            this->owner->vfptr->add_attribute_num(this->owner, 165, costf, 0);   // 0x554BDB-E7
        }
        if (this->owner->id != 0                                      // 0x554C08-11
            && is_sleeping_object(this)                               // the ON_SLEEP bake (sleepingobjects.cpp:83 @0x554C17 - the vanilla id==72 gate replaced: sleeping -> the prog_mode gate 0x554C25, else -> the tail 0x554E00)
            && (*base_game)->prog_mode != 7                            // 0x554C25-32
            && this->semi_asleep != 1)                                // 0x554C38-3F
        {
            this->semi_asleep = 1;                                    // 0x554C49
            RGE_Static_Object::set_sleep_flag(1);   // 0x554C45-50 (:3891, OWNED - routes)
            RGE_Visible_Object_Updator__AddObject(this->owner->visible_object_updator,   // 0x554C55-5F (:1124)
                (RGE_Combat_Object *)this);
        }
    }
    else if (new_object_state == RGE_OBJECT_STATE_KILLED && this->object_state == RGE_OBJECT_STATE_ACTIVE)        // 0x554C69-76 (the CANCEL arm; the al from 0x5547AC - fresh-equivalent, no calls on this path)
    {
        cancel_tech_flag = 1;                                          // 0x554C80 (var_6)
        take_building_attribute_from_owner();       // 0x554C7C-85 (slot 256 = +0x400)
        RGE_Doppleganger_Creator__remove_doppleganger_check(           // 0x554C8B-95 (:1493)
            this->owner->doppleganger_creator, (RGE_Static_Object *)this);
        this->DoppleInstalled = 0;                                    // 0x554C9D
        if (this->tile != 0 && this->linked_owner == 0)              // 0x554C9A-A5
        {
            RGE_Map__clear_map_area_reference(this->owner->world->map,   // 0x554CAF-FA (the same corner chain)
                (int)((double)this->world_x - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x),
                (int)((double)this->world_y - (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y),
                (int)((double)this->world_x + (double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_x - 0.01f),
                (int)((double)((TRIBE_Master_Building_Object *)this->master_obj)->radius_y + (double)this->world_y - 0.01f));
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 104)                              // 0x554CFF-D07
        {
            this->owner->vfptr->add_attribute_num(this->owner, 52, -1.0f, 0);   // 0x554D09-16
            if (X87_LT_NAN(this->owner->attributes[52], 0.0f))        // 0x554D25-36 (fld [attributes+0xD0]; fcomp; test ah,1; jz skips - the {<, NaN} clamp)
                this->owner->vfptr->new_attribute_num(this->owner, 52, 0);   // 0x554D38-3D (slot 31 = +0x7C)
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 276)                              // 0x554D40-49
        {
            this->owner->vfptr->add_attribute_num(this->owner, 42, -1.0f, 0);   // 0x554D4B-58
            if (X87_LT_NAN(this->owner->attributes[42], 0.0f))        // 0x554D67-78 ([attributes+0xA8])
                this->owner->vfptr->new_attribute_num(this->owner, 42, 0);   // 0x554D7A-7F
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 82)                               // 0x554D82-8A
        {
            this->owner->vfptr->add_attribute_num(this->owner, 134, -1.0f, 0);   // 0x554D8C-9C
            zannfort_onChange((RGE_Player *)this->owner);             // the ZANNFORT bake (zannfort.cpp:85 @0x554D9C - the stub replays the call then onChange then resumes the clamp read)
            if (X87_LT_NAN(this->owner->attributes[134], 0.0f))       // 0x554DAB-BC ([attributes+0x218])
                this->owner->vfptr->new_attribute_num(this->owner, 134, 0);   // 0x554DBE-C6
        }
        if (((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tile == 28)               // 0x554DC9-DD (word == 0x1C)
            TRIBE_Building_Object::change_terrain(1);           // 0x554DD6-DA
        if (this->snow_flag == 1)                                     // 0x554DDF-E6
        {
            RGE_Active_Sprite_List__remove_sprite(this->sprite_list,  // 0x554DE8-F5 (:564)
                ((TRIBE_Master_Building_Object *)this->master_obj)->snow_sprite);
            this->snow_flag = 0;                                      // 0x554DFA
        }
    }
    RGE_Sprite *garrison = ((TRIBE_Master_Building_Object *)this->master_obj)->garrison_sprite;         // 0x554E00-09
    while (garrison != 0)                                              // 0x554E0B
    {
        if (RGE_Active_Sprite_List__is_sprite_active(this->sprite_list, garrison) == 0)   // 0x554E0D-18 (:577)
            break;
        RGE_Active_Sprite_List__remove_sprite(this->sprite_list,      // 0x554E1A-27 (:564; the FRESH re-read arg)
            ((TRIBE_Master_Building_Object *)this->master_obj)->garrison_sprite);
        garrison = ((TRIBE_Master_Building_Object *)this->master_obj)->garrison_sprite;                 // 0x554E2C-35 (the FRESH re-read)
    }
    TRIBE_Combat_Object::set_object_state(// 0x554E39-40 (:3996, OWNED - routes; the derived-ward downcast)
        new_object_state);
    if (cancel_tech_flag != 0)                                         // 0x554E45-49 (var_6)
    {
        if (RGE_Player_Object_List__find_by_master_id(this->owner->objects,   // 0x554E4B-6F (:2300; objects @+0x78)
                ((TRIBE_Master_Building_Object *)this->master_obj)->id, -1.0f, -1.0f, 1, 2, 0, -1) == 0)
        {
            if (((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tech > -1)            // 0x554E73-81
                TRIBE_Player_Tech__undo_tech(this->owner->tech_tree,  // 0x554E83-8D (:5018)
                    ((TRIBE_Master_Building_Object *)this->master_obj)->on_build_make_tech);
        }
    }
    if (built_flag != 0)                                               // 0x554E92-96 (var_5)
    {
        if (((TRIBE_Master_Building_Object *)this->master_obj)->build_and_go_away != 0)                 // 0x554E98-A1
            destroy_obj();                          // 0x554EA3-A7 (slot 56 = +0xE0)
    }
}
#pragma float_control(pop)

// update @0x00555130 [0x555130,0x55590F) 2015 B (lst :569175/:569923;
// idb :3926). unsigned __int8, retn 0 (this-only - no dummy per the
// M9/M10 ruling). SINGLE-PASS (2015 < 4096; 5 gotos; 6 back-edges).
// The Building per-tick driver: the sleep re-registration arm; the
// group-18 power/garrison-sprite block; the work-rate; the linked
// decay sweeps; updateGate; the three-way state dispatch (the build
// progress arm / the garrison arm / the TC tail); the completion
// tests; the TC base update + the action-list/pipeline arms.
// BAKES (all four interior sites retired, the details at the sites):
// HARBOR_GARRISON x2 (harbor.cpp:366/367 @0x5551D3/0x55521E - the id
// skip-set ladders +7353), ANNEX_CRASH (miscbugfix.cpp:781 @0x555640 -
// the facet arm's sprite null guard), RESGEN (resgenbldgs.cpp:71
// @0x5553C6 - doResGen before the relic block).
// PRECISION: the precise bracket (the progress fidivs = the 53-bit
// divisions - the double-rounding class; the relic fimul chain); the
// two completion gates = X87_LE_NAN (test ah,41h; jz skips - the
// {<=, NaN} proceed; the literal <= diverges on NaN); the hp gate and
// the heal gates = the literal >=/> MATCH rows (the NaN rows skip in
// both).
// GATE TABLE: the 81 rows in the review artifact (81 asm conditional
// branches = 81 rows = the emitted conditional count, diffed at the
// gate). JOIN-INBOUND: loc_555181 x2, loc_5551D3 (the HARBOR-replaced
// powered ladder), loc_55520B/55521E (the HARBOR-replaced unpowered
// ladder), loc_555230 x1+fall, loc_555256 x9 (the block joins),
// loc_555274 fall, loc_55528C x2, loc_5552C3 x2, loc_5552DF x2,
// loc_55530D fall, loc_555339 x1+fall, loc_555356 x1+js, loc_55535F
// x1+fall, loc_55537E x3, loc_5553C6 (the RESGEN head), loc_55542E x2,
// loc_555438 x2, loc_55543F x1+fall, loc_55547A x1, loc_55548E x1,
// loc_555495 x2, loc_555498 x3, loc_5554CD x1+fall, loc_5554D3 x1+
// fall, loc_555509 x2, loc_55552F x1+fall, loc_555538 x3, loc_555554
// fall, loc_5556C9 x3, loc_5556F4 x4, loc_555715 x1+fall, loc_555727
// x1+fall, loc_555738 x1+jbe, loc_55575F x2, loc_5557D3 x1+fall,
// loc_555855 x3, loc_55583D x1+jnz, loc_5558BE x2, loc_5558C3 x4,
// loc_5558EE x1+fall - 1:1. EXITS: 3 physical (the sleep retn, the
// garrison-arm retn, the shared retn).
#pragma float_control(precise, on, push)
unsigned __int8 TRIBE_Building_Object::update()
{

    if (this->semi_asleep != 0)                                           // 0x555139-41 (byte @613)
    {
        if (this->goto_sleep_flag != 0)                                    // 0x555143-48 (byte @91)
        {
            TRIBE_Player *owner = this->owner;                              // 0x55514D (@24)
            RGE_Static_Object **node = this->player_object_node;                            // 0x55514A (@104; the idb-typed slot pointer)                           // 0x55514A (@104)
            const unsigned __int8 dopple = this->dopple_flag;                 // 0x555153 (@90)
            this->goto_sleep_flag = 0;                                       // 0x555156
            this->sleep_flag = 1;                                            // 0x55515A (@89)
            owner->vfptr->removeObject(owner,                                 // 0x55515E-64 (slot 73 = +0x124)
                (RGE_Static_Object *)this, 0, dopple, node);
            this->player_object_node = owner->vfptr->addObject(owner,        // 0x55516A-78 (slot 72 = +0x120)
                (RGE_Static_Object *)this, 1, dopple);
        }
        return 0;                                                             // 0x555181-86 (xor al, al)
    }
    TRIBE_Master_Building_Object *master = (TRIBE_Master_Building_Object *)this->master_obj;                  // 0x555109 (@20)
    if (master->object_group == 18 && this->object_state == RGE_OBJECT_STATE_ACTIVE)                // 0x55518E-9D (word @30 == 18; byte @88 == 2)
    {
        const __int16 id = master->id;                                         // 0x5551A7 (movsx word @24)
        const bool skip_id = (id == 109 || id == 12 || id == 82                // 0x5551B4-CB (the ladders)
            || id == 335 || id == HARBOR_ID_COMPLETE);                          // the HARBOR_GARRISON bakes (harbor.cpp:366/367 @0x5551D3/0x55521E: the stubs replay the vanilla 335 test then add the 7353 test - the skip set extended; the powered ladder resumes 0x5551DB, the unpowered 0x555226)
        if (!is_powered(1))                               // 0x5551A3-B2 (slot 21 = +0x54)
        {
            if (!skip_id)                                                      // 0x55520B-24
            {
                RGE_Sprite *garrison = master->garrison_sprite;                 // 0x555226-2E (@452)
                while (garrison != 0)                                          // 0x555230 (the fresh re-reads: 0x55523D/0x55524C)
                {
                    if (RGE_Active_Sprite_List__is_sprite_active(               // 0x555230-3B (:577)
                            this->sprite_list, garrison) == 0)
                        break;
                    RGE_Active_Sprite_List__remove_sprite(this->sprite_list,    // 0x55523D-47 (:564)
                        master->garrison_sprite);
                    garrison = master->garrison_sprite;                         // 0x55524C-54 (the fresh re-read)
                }
            }
        }
        else if (!skip_id)                                                     // 0x5551DB-209
        {
            if (master->garrison_sprite != 0                                   // 0x5551DB-E3
                && RGE_Active_Sprite_List__is_sprite_active(                    // 0x5551E5-EE (:577)
                    this->sprite_list, master->garrison_sprite) == 0)
                RGE_Active_Sprite_List__add_sprite(this->sprite_list,          // 0x5551F2-09 (:563; order 90 = 0x5A)
                    master->garrison_sprite, 90, 0, 0, 0);
        }
    }
    master = (TRIBE_Master_Building_Object *)this->master_obj;                                             // 0x555258 (the re-read)
    if (is_powered(1))                                 // 0x555256-64 (slot 21)
        master->gbg_work_rate_2 = master->work_rate;                         // 0x555266-6C (276 = 272; the mov-copy)
    else                                                                    // 0x555274-86
        master->gbg_work_rate_2 =                                           // 0x55527D-86 (fld attributes[19]; fmul work_rate; fstp m32 - rule (d))
            this->owner->attributes[19] * master->work_rate;                // (19 = the Unpowered Building Work Rate Multiplier)
    master = (TRIBE_Master_Building_Object *)this->master_obj;                                             // 0x55528C (the re-read for the selector)
    const __int16 group = master->object_group;                             // 0x55528F (word @30; carried in cx to 0x555790 - no calls on the span)
    if (group == 6 || master->id == 70)                                     // 0x555293-5A2 (the garrison-building arm selector; 70 = 0x46)
    {
        // the four arm guards (0x555762 jnz state != 0, 0x555774 jle bpr
        // <= 0, 0x555781 jz the list null, 0x55578A jz the sprite null)
        // share the skip target 0x5558C3 = the tail - the progress runs
        // when all hold (the multi-jcc AND form), the tail runs always.
        if (this->object_state == RGE_OBJECT_STATE_CONSTRUCTING && master->build_pts_required > 0       // 0x55575F-8A (i16 @398)
            && this->sprite_list != 0 && this->sprite != 0)                  // 0x55577A-8A (@36/@28)
        {
            RGE_Sprite *sprite = this->sprite;                                 // 0x555785 (the load sits AFTER the guard chain in the asm)
            if (group == 6)                                                  // 0x555790-94 (the cx carry)
            {
                const __int16 frame_num = sprite->frame_num;                  // 0x55579A-9E ([sprite+110] i16)
                const unsigned __int8 new_frame =                             // 0x5557A1-BA (fild frame_num; fmul build_pts; fidiv required; ftol; movzx al - the u8 truncation)
                    (unsigned __int8)((double)frame_num * (double)this->build_pts
                        / (double)master->build_pts_required);
                if (new_frame < frame_num                                      // 0x5557C3-C6 (the u8 vs the i16)
                    && new_frame != this->sprite_list->vfptr->frame(           // 0x5557CC-D2 (slot 1 = +4)
                        this->sprite_list, this->sprite))
                {
                    this->sprite_list->vfptr->set_frame(                       // 0x5557D8-E2 (slot 7 = +0x1C)
                        this->sprite_list, this->sprite, new_frame);
                    master = (TRIBE_Master_Building_Object *)this->master_obj;                                 // 0x5557EB (the INVISIBLE-MUTATOR re-read after set_frame)
                    RGE_Map__request_redraw(this->owner->world->map,           // 0x5557EE-838 (:1949)
                        (int)((double)this->world_x - (double)master->radius_x - 1.0f),   // 0x555819-26 (fsub const_f_one)
                        (int)((double)this->world_y - (double)master->radius_y - 1.0f),   // 0x555807-14
                        (int)((double)master->radius_x + (double)this->world_x),   // 0x5557F0-FA
                        (int)((double)master->radius_y + (double)this->world_y), 0);   // 0x5557EE-F6
                }
            }
            else                                                             // 0x55583D (the facet arm)
            {
                const __int16 facet_num = sprite->facet_num;                  // 0x55583D-41 ([sprite+112] i16)
                const unsigned __int8 new_facet =                             // 0x555844-5D (fild; fmul; fidiv; ftol; movzx)
                    (unsigned __int8)((double)facet_num * (double)this->build_pts
                        / (double)master->build_pts_required);
                if (new_facet < facet_num                                     // 0x555862-6A
                    && new_facet != this->facet)                              // 0x55586C-6F (facet @69)
                {
                    this->facet = new_facet;                                   // 0x555871
                    RGE_Map__request_redraw(this->owner->world->map,           // 0x555874-8BE
                        (int)((double)this->world_x - (double)master->radius_x - 1.0f),
                        (int)((double)this->world_y - (double)master->radius_y - 1.0f),
                        (int)((double)master->radius_x + (double)this->world_x),
                        (int)((double)master->radius_y + (double)this->world_y), 0);
                }
            }
        }
        if (X87_LE_NAN((double)master->build_pts_required,                       // 0x5558C3-E8 (the tail serves ALL arm paths: fild required; fcomp build_pts; test ah,41h; jz skips - the {<=, NaN} completion; the literal <= diverges on NaN; the master re-read 0x5558C3)
                (double)this->build_pts))
            set_object_state(RGE_OBJECT_STATE_ACTIVE);                            // 0x5558E2-E8 (slot 53 = +0xD4)
        if (this->owner->culture == 2)                                          // 0x5558EE-F8 (culture @165)
            TRIBE_Building_Object::gbg_do_regenerate();                     // 0x5558FA-FC (:3925)
        return TRIBE_Combat_Object::update();         // 0x555901-0F (:3990, OWNED - routes)
    }
    if (this->linked_owner != 0                                               // 0x5552A8-B2 (@476)
        && this->linked_owner->object_state >= RGE_OBJECT_STATE_DESTROYED)                              // 0x5552B4-B7 (byte @88; the unsigned jb form)
        this->linked_owner = 0;                                               // 0x5552B9
    for (size_t i = 0; i < _countof(this->linked_child); ++i)                  // 0x5552C3-E3 (@480, the 4-walk)
    {
        TRIBE_Building_Object *child = this->linked_child[i];
        if (child != 0 && child->object_state >= RGE_OBJECT_STATE_DESTROYED)                              // 0x5552D0-D7
            this->linked_child[i] = 0;                                          // 0x5552D9
    }
    if (master->object_group == 8)                                             // 0x5552E5-ED (the re-read 0x5552E5; 8 = Gate)
        TRIBE_Building_Object::updateGate();                           // 0x5552EF-F1 (OWNED - routes)
    if (this->object_state != RGE_OBJECT_STATE_CONSTRUCTING)                                              // 0x5552F6-FB
    {
        if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                                          // 0x555304-07
        {
            if ((double)((TRIBE_Master_Building_Object *)this->master_obj)->hp * 0.2f >= (double)this->hp)      // 0x55530D-2A (fild hp @50 i16; fmul flt_65479C = 0.2f [binary-verified]; fcomp hp @60; test ah,1; jnz skips - the literal >= MATCH row, the NaN skips; the master re-read 0x55530D)
            {
                RGE_New_Object_List *objects = this->objects;                    // 0x55532C (@48)
                if (objects != 0)                                                // 0x55532F-31
                {
                    const int count = objects->Number_of_objects;                 // 0x555335 (@52)
                    for (int j = count - 1; j >= 0; --j)                          // 0x555336-54 (the descending)
                        TRIBE_Building_Object::unload_object(// 0x555339-4E (OWNED - routes)
                            (RGE_Static_Object *)this->objects->List[j], -1.0f, -1.0f);
                    for (int k = this->objects->Number_of_objects - 1; k >= 0; --k)   // 0x555356-7C (the FRESH count re-read 0x555359)
                    {
                        RGE_Static_Object *unit = (RGE_Static_Object *)this->objects->List[k];   // 0x55535F-64 (the idb->class result cast; the FRESH re-read)
                        unit->exit_obj();                                         // 0x555367-6B (slot 85)
                        unit->destroy_obj();                                      // 0x555371-75 (slot 56)
                    }
                }
            }
            TRIBE_Player *owner = this->owner;                                   // 0x55537E (the re-read)
            const unsigned int last = this->last_garrison_time;                   // 0x555381 (@496)
            const unsigned int elapsed = owner->world->world_time - last;           // 0x555387-95 (world_time @+0x10)
            const int seconds = (int)(elapsed / 1000);                             // 0x555395-9E (mul 10624DD3h; shr edx, 6 - the unsigned magic-imul)
            if (seconds > 0)                                                       // 0x55539C-A2 (test edx, edx; jle skips)
            {
                this->last_garrison_time = last + 1000 * seconds;                  // 0x5553A8-B9 (the lea x1000 chain)
                if (this->damaged_lately_timer != 0)                               // 0x5553B4-B9 (byte @120)
                    --this->damaged_lately_timer;                                  // 0x5553BF-C3
                doResGen(this);                                                    // the RESGEN bake (resgenbldgs.cpp:71 @0x5553C6: the stub saves ecx/esi, calls doResGen, replays the master load + the id test, resumes 0x5553CE)
                if (((TRIBE_Master_Building_Object *)this->master_obj)->id == 104 && owner->game_status == 0)         // 0x5553C6-D8 (word @24 == 104; game_status @166 == 0; the master re-read)
                {
                    const float nova = (float)(                                      // 0x5553DA-40D (fild the sum; fld attributes[191]; fmul flt_66351C; fmulp; fimul seconds; fstp m32 - rule (e))
                        (double)(this->relic_count + 2 * this->specific_relic_count)   // 0x5553DA-E8 (lea [eax+edx*2]; @520/@524)
                        * ((double)owner->attributes[191] * (double)0.016666668f)         // 0x5553EB-407 (attributes[191] = the Holocron Nova Production Rate; flt_66351C = 1/60)
                        * seconds);
                    owner->vfptr->add_attribute_num(owner, 3, nova, 1);               // 0x555415-18 (slot 32 = +0x80; 3 = Nova Storage)
                    owner->vfptr->add_attribute_num(owner, 100, nova, 1);             // 0x55541E-28 (100 = Holocron Nova Sum)
                }
                RGE_New_Object_List *objects = this->objects;                          // 0x55542E-38 (the conditional load: the vanilla's null path leaves the pointer value in the register - unreachable in practice, the faithful form)
                for (int l = (objects != 0 ? objects->Number_of_objects                // 0x55543B-96
                        : (int)objects) - 1; l >= 0; --l)
                {
                    RGE_Static_Object *unit = (RGE_Static_Object *)this->objects->List[l];             // 0x55543F-44 (the idb->class result cast; the FRESH re-read)
                    if (((TRIBE_Master_Building_Object *)unit->master_obj)->master_type == 70)                             // 0x555447-4E (byte @4 == 70)
                    {
                        TRIBE_Combat_Object *cunit = (TRIBE_Combat_Object *)unit;         // (the 70-tier downcast - the runtime-type evidence = the gate above)
                        const int countdown = cunit->raider_build_countdown;               // 0x555450-56 (@396 - the BD11 base-pointer grounding)
                        if (countdown > 0)                                               // 0x555456-5D
                        {
                            if (countdown > 1)                                            // 0x55545A-5D
                                cunit->raider_build_countdown = countdown - 1;              // 0x55548E-91
                            else                                                          // 0x55545F
                            {
                                if (RGE_Static_Object__unitAI(unit) != 0)                  // 0x55545F-68 (:261)
                                {
                                    UnitAIModule *ai = RGE_Static_Object__unitAI(unit);     // 0x55546A-6C (the SECOND call - the asm-proven double)
                                    ai->vfptr->stopObject(ai, 1);                           // 0x55546E-77 (slot 21 = +0x54)
                                }
                                TRIBE_Building_Object::unload_object(// 0x55547A-87 (OWNED - routes)
                                    (RGE_Static_Object *)cunit, -1.0f, -1.0f);
                            }
                        }
                    }
                }
                objects = this->objects;                                          // 0x555498 (the re-read)
                if (objects != 0 && objects->Number_of_objects > 0)                      // 0x55549B-A8
                {
                    const bool heal_on = master->garrison_heal_rate > 0.0f;               // 0x5554AE-C9 (fld @536; fcomp const_f_zero; test ah,41h; jnz -> 0 - the literal > MATCH row, the NaN -> 0)
                    for (int h = 0; h < objects->Number_of_objects; ++h)                   // 0x5554CD-36 (the LIVE re-reads: 0x5554D3 the list via [ecx], 0x55552F-33 the objects + the count)
                    {
                        RGE_Static_Object *unit = (RGE_Static_Object *)objects->List[h];                         // 0x5554D5-57
                        if (heal_on                                                                  
                            && (double)((TRIBE_Master_Building_Object *)unit->master_obj)->hp > (double)unit->hp)              // 0x5554DC-F3 (fild the unit's MASTER hp @50 i16; fcomp the unit hp @60; test ah,41h; jnz skips - the literal > MATCH row)
                    unit->heal2(master->garrison_heal_rate);                          // 0x5554F5-03 (slot 65 = +0x104; the master re-read 0x5554F5)
                        if (((TRIBE_Master_Building_Object *)unit->master_obj)->object_group == 1)                               // 0x555509-11 (1 = Herd Animal)
                            owner->vfptr->add_attribute_num(owner, 0,                          // 0x555513-29 (the herd-food trickle; the master re-read 0x555513)
                                master->work_rate, 1);
                    }
                }
            }
            owner = this->owner;                                                              // 0x555538-3B (the re-read)
            if (owner->culture == 2)                                                            // 0x55553B-42 (culture @165)
                TRIBE_Building_Object::gbg_do_regenerate();                                 // 0x555548-4A (:3925)
        }
    }
    else                                                                                    // 0x555554 (the build arm)
    {
        TRIBE_Master_Building_Object *bmaster = (TRIBE_Master_Building_Object *)this->master_obj;                            // 0x555554 (the re-read)
        if (bmaster->build_pts_required > 0)                                                   // 0x555557-61 (i16 @398; jle -> the completion)
        {
            if (bmaster->object_group == 6)                                                    // 0x555567-6C (the edi carry)
            {
                if (this->sprite_list != 0)                                                   // 0x555572-77 (jz -> the completion)
                {
                    RGE_Sprite *sprite = this->sprite;                                         // 0x55557D (@28)
                    if (sprite != 0)                                                           // 0x555780-82 (jz -> the completion)
                    {
                        const __int16 frame_num = sprite->frame_num;                            // 0x555585-8C ([sprite+110])
                        const unsigned __int8 new_frame =                                      // 0x55558E-A8 (the fidiv chain; the u8 truncation)
                            (unsigned __int8)((double)frame_num * (double)this->build_pts
                                / (double)bmaster->build_pts_required);
                        if (new_frame < frame_num                                              // 0x5555AD-B4
                            && new_frame != this->sprite_list->vfptr->frame(                   // 0x5555BA-C6 (slot 1 = +4)
                                this->sprite_list, this->sprite))
                        {
                            this->sprite_list->vfptr->set_frame(                              // 0x5555CC-D6 (slot 7 = +0x1C)
                                this->sprite_list, this->sprite, new_frame);
                            bmaster = (TRIBE_Master_Building_Object *)this->master_obj;                                        // 0x5555D9 (the INVISIBLE-MUTATOR re-read after set_frame)
                            RGE_Map__request_redraw(this->owner->world->map,                   // 0x5555DC-626
                                (int)((double)this->world_x - (double)bmaster->radius_x - 1.0f),   // 0x555607-14 (fsub const_f_one)
                                (int)((double)this->world_y - (double)bmaster->radius_y - 1.0f),   // 0x5555F5-602
                                (int)((double)bmaster->radius_x + (double)this->world_x),       // 0x5555E9-F0
                                (int)((double)bmaster->radius_y + (double)this->world_y), 0);   // 0x5555DE-E4
                        }
                    }
                }
            }
            else if (bmaster->id == 50)                                                        // 0x55562B-6B (50 = Farm)
                TRIBE_Building_Object::change_terrain(29);                              // 0x555632-6B (0x1D - the farm-placed terrain; OWNED - routes)
            else if (this->sprite != 0)                                                       // 0x555640-45 - the ANNEX_CRASH bake (miscbugfix.cpp:781 @0x555640: the vanilla NULL-sprite deref crashes - sprite == 0 -> the completion test 0x5556C9; the stub replays the sprite load + movsx eax, ax then resumes 0x555646)
            {
                const __int16 facet_num = this->sprite->facet_num;                              // 0x555646-4A ([sprite+112])
                const unsigned __int8 new_facet =                                                // 0x55564C-66 (the fidiv chain)
                    (unsigned __int8)((double)facet_num * (double)this->build_pts
                        / (double)bmaster->build_pts_required);
                if (new_facet < facet_num && new_facet != this->facet)                          // 0x555668-75 (facet @69)
                {
                    this->facet = new_facet;                                                    // 0x555677
                    RGE_Map__request_redraw(this->owner->world->map,                             // 0x55567A-B18
                        (int)((double)this->world_x - (double)bmaster->radius_x - 1.0f),
                        (int)((double)this->world_y - (double)bmaster->radius_y - 1.0f),
                        (int)((double)bmaster->radius_x + (double)this->world_x),
                        (int)((double)bmaster->radius_y + (double)this->world_y), 0);
                }
            }
        }
        if (X87_LE_NAN((double)bmaster->build_pts_required, (double)this->build_pts))           // 0x5556C9-E6 (the {<=, NaN} completion; the literal <= diverges on NaN; the master re-read 0x5556C9)
            set_object_state(RGE_OBJECT_STATE_ACTIVE);                                              // 0x5556E2-E8 (slot 53)
    }
    unsigned __int8 result = TRIBE_Combat_Object__update(                                               // 0x5556F4-F6 (:3990, OWNED - routes; bl = al)
        (TRIBE_Combat_Object *)this);
    RGE_Action_List *extra = this->extra_actions;                                                          // 0x5556FB (@464)
    if (this->object_state <= RGE_OBJECT_STATE_ACTIVE)                                                                           // 0x555703-07 (the u8 jbe)
    {
        this->captured_unit_count =                                                                        // 0x555743 (@461)
            (unsigned __int8)TRIBE_Action_List__update_all((TRIBE_Action_List *)extra);                      // 0x555738-3D (:4187)
        TRIBE_Action_List__update_all((TRIBE_Action_List *)this->research_actions);                          // 0x555749-4D (@468)
        TRIBE_Building_Object::update_production_queue();                                                // 0x55574E-50 (:3958)
    }
    else                                                                                                    // 0x555709-29
    {
        if (extra->list != 0)                                                                                // 0x555709-0E (the list @8)
            RGE_Action_List__delete_list(extra);                                                             // 0x555710 (:62)
        if (this->research_actions->list != 0)                                                              // 0x555715-20
            RGE_Action_List__delete_list(this->research_actions);                                            // 0x555722
        TRIBE_Building_Object::empty_production_queue();                                                  // 0x555727-29 (:3957, OWNED - routes)
    }
    return result;                                                                                          // 0x55575E (mov al, bl)
}
#pragma float_control(pop)

// ============================================================================
// get_unload_position @0x00558810 [0x558810,0x559C55) 5189 B (lst :575156/
// :577109; idb_functions.h:3978). unsigned __int8, retn 0Ch = this + 3 stack
// args (unload_master, float* unload_x, float* unload_y). THE TWO-PASS BAR
// (a) FIRED (>= 4096); PASS 1 = the aligned transcription (SUITE-VERIFIED,
// the diff reference in VCS); THIS BODY = PASS 2, THE SHIPPED RESTRUCTURE:
// the v-names dissolved to the role names, the LABEL gotos dissolved to the
// sequential arm pipeline (the route flags for the arm-7/8 double gate),
// the IDA synthetic while(2) nests flattened to the do-while forms, the
// per-arm locals block-scoped. BD17 (2026-12-03).
//
// SHAPE: the two-pass directional ring search around the building. The four
// wall-corner probes (objectGroupOnTile(world, -1, 6, ...) - group 6 WALL,
// two probes per footprint corner) arm the corner-suppress flags; the
// gather-point override (-1.0 sentinel) biases aim_x/aim_y; the main
// do-loop (pass_num = 1..2) walks ten band arms, each a 4-point per-step
// rectangle test via the master check_placement (slot 14 = +0x38, the
// 12-push form (owner,x,y,0,1,1,1,0,0,1,0,0), the 0 return = FREE -> the
// write + 1); then the 1-tile-OUT ring (4 sides); then the 1-tile-IN ring
// via the OWNED find_unload_position (the constant routes into
// find_unload_position_new); the tail = num < 255 (setl, the signed int
// compare).
//
// THE STAGE MAP (each stage = the asm dispatch region):
//  S1  setup            0x558810-0x5588D2   S9  arm 6  0x559117-0x5591F4
//  S2  the probes       0x5588D2-0x558AAC   S10 arm 7 + the gates 0x5591F4-0x55932A
//  S3  gather + fabs    0x558AAC-0x558B1A   S11 arm 8  0x55932A-0x559418
//  S4  arm 1            0x558B1A-0x558C62   S12 arm 9  0x559418-0x559503
//  S5  arm 2            0x558C62-0x558D8E   S13 arm 10 0x559503-0x5595CA
//  S6  arm 3            0x558D8E-0x558EB0   S14 the pass tail 0x5595CA-0x5597AE
//  S7  arm 4            0x558EB0-0x558FD2   S15 the outer ring 0x5597AE-0x559A27
//  S8  arm 5            0x558FD2-0x559117   S16 the inner ring 0x559A27-0x559C42
//                                           S17 the tail return 0x559C42-0x559C55
//
// PRECISION LEDGER (retained from Pass 1 - every form asm-cited inline):
// the -1.0 sentinels = the {==,NaN} test ah,40h form -> X87_EQ_NAN /
// !X87_EQ_NAN (flt_6545C8 = dd -1.0 @006545C8); the __int64 renders -> the
// ftol class ((int)((double)expr +/- 1.0f)); the fst-no-pop step splits ->
// the double locals (the loop tests consume the UNROUNDED step, NEVER the
// for-condition on the stored float); the rule-(j) widen-before-op with the
// asm's faddp association ((2*brx + 2*orx) + LEFT); the X87_LE_NAN /
// X87_LT_NAN continue/entry classes per the test-mask table; the literal
// >=/> MATCH rows kept literal; the whole-function FILE-SCOPE precise wrap
// (the in-function bracket did not hold - the Pass-1 /Fa catch).
// CONSTANTS: flt_6545BC = dd 0.1 @006545BC; flt_654968 = dd 0.25 @00654968;
// const_f_one = 1.0f; const_f_half = 0.5f.
//
// THE NAME MAP (the Pass-1 v-name -> the role):
// v8/v9 = pos_x/pos_y (the st pins); v123/v121 = bldg_rx/bldg_ry; v10 =
// y_span (the UNROUNDED double); v128 = x_span; v115 = edge_left;
// test_pt_y + v131 = edge_yplus (the duplicate slots collapsed - the SAME
// value: wy+span commuted); v118 + var_70 = edge_yminus (collapsed);
// v124 = edge_right; v122/v127 = aim_x/aim_y; v144/v139 =
// aim_dist_x/aim_dist_y; v11 = pass_num; v148/v149/v158/v160 =
// walled_left_yplus / walled_right_yplus / walled_right_yminus /
// walled_left_yminus (the probe-corner names); v101..v110 = the per-arm
// `limit` blocks; v57/v58 = outer_wx/outer_wy (the FRESH loads); v148r =
// half_span_wide; v116/test_pt_ya/v125/v119 = outer_left/top/right/bottom;
// v70 = last_num; v130 = half_span_shrink; v117 = inner_left; v71 =
// ry_minus_half (the UNROUNDED double); test_pt_yb = inner_top; v126 =
// inner_right; v120 = inner_bottom; the arm cursor pairs (v147/v151 ...) =
// py/px per block; the step doubles (v14/v17/...) = stepped per block.
// ============================================================================
#pragma float_control(precise, on, push)
unsigned __int8 TRIBE_Building_Object::get_unload_position(RGE_Master_Static_Object *unload_master, float *unload_x, float *unload_y)
{

    int walled_left_yplus = 0;                           // 0x55882E / 0x558948 / 0x55893F (mov var_34, ebx=0; ebp=1 both paths)
    int walled_right_yplus = 0;                          // 0x55884D (mov var_30, ebx)
    int walled_right_yminus = 0;                         // 0x558864-region (mov var_C, ebx)
    int walled_left_yminus = 0;                          // 0x558823-region (mov var_4, ebx)
    int objectCount;                                     // 0x558849 (lea eax, [esp+objectCount])
    const float pos_x = this->world_x;                  // 0x558876 (fld [edi+48h] - the st1 pin)
    const float pos_y = this->world_y;                  // 0x558879 (fld [edi+4Ch] - the st0 pin)
    const float bldg_rx = ((TRIBE_Master_Building_Object *)this->master_obj)->radius_x;   // 0x55883B (mov ecx,[eax+3Ch]; mov var_88)
    const float bldg_ry = ((TRIBE_Master_Building_Object *)this->master_obj)->radius_y;   // 0x55883E (mov edx,[eax+40h]; mov var_90)
    const float object_radius_x = (float)((double)unload_master->radius_x + (double)unload_master->radius_x + (double)0.1f);   // 0x558823-54 (fld [esi+3Ch]; fadd st,st; fadd flt_6545BC; fstp) - the 53-bit chain, ONE store-round
    const float object_radius_y = (float)((double)unload_master->radius_y + (double)unload_master->radius_y + (double)0.1f);   // 0x558858-72 (fld [esi+40h]; ...; fstp)
    const double y_span = (double)bldg_ry + (double)object_radius_y;           // 0x558892-96 (fld var_90; fadd ory) - the st value NEVER stored
    const float x_span = (float)((double)bldg_rx + (double)object_radius_x);   // 0x55887C-84 (fld var_88; fadd orx; fstp var_7C)
    const float edge_left = (float)((double)pos_x - (double)x_span);           // 0x558888-8E (fld st(1); fsub var_7C; fstp var_9C)
    const float edge_yplus = (float)((double)pos_y + y_span);                   // 0x55889A-9E + 0x5588AC-B0 (test_pt_y AND var_74 - the SAME value, the duplicate slots collapsed)
    const float edge_right = (float)((double)x_span + (double)pos_x);          // 0x5588A2-B4 (fld var_7C; fadd st,st(3); fst var_84 + var_78)
    const float edge_yminus = (float)((double)pos_y - y_span);                  // 0x5588B6-C4 (fxch; fsub st,st(1); fst var_94 + var_70)
    float aim_x;                                         // 0x5589AC-BE (mov var_8C, [*unload_x])
    float aim_y;                                         // 0x5589B0-C2 (mov var_80, [*unload_y])
    float aim_dist_x;                                    // 0x558B00-09 (fld [edi+48h]; fsub var_8C; fabs; fstp var_44)
    float aim_dist_y;                                    // 0x558B0D-16 (fld [edi+4Ch]; fsub var_80; fabs; fstp var_58)
    int pass_num = 1;                                    // 0x55893A + 0x558948 (mov ebp,1 - BOTH probe-1 paths)

    // S2: the four wall-corner probes (the pair passes -> the flag)
    if (RGE_Game_World__objectGroupOnTile(               // probe 1a 0x5588D2-F9 (ftol(TOP-1.0) y; ftol(LEFT) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)edge_left, (int)((double)edge_yplus - 1.0f), &objectCount, 0) == -1
        || RGE_Game_World__objectGroupOnTile(            // probe 1b 0x558903-30 (ftol(TOP) y; ftol(LEFT+1.0) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)((double)edge_left + 1.0f), (int)edge_yplus, &objectCount, 0) == -1)
    {
        ;                                                // loc_558948 (mov ebp,1 - the flag stays 0)
    }
    else
    {
        walled_left_yplus = 1;                           // 0x55893A-3F (mov ebp,1; mov var_34, ebp)
    }
    if (RGE_Game_World__objectGroupOnTile(               // probe 2a 0x55894D-7A (ftol(BP) y; ftol(RIGHT-1.0) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)((double)edge_right - 1.0f), (int)edge_yplus, &objectCount, 0) != -1
        && RGE_Game_World__objectGroupOnTile(            // probe 2b 0x558984-B1 (ftol(BP-1.0) y; ftol(RIGHT) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)edge_right, (int)((double)edge_yplus - 1.0f), &objectCount, 0) != -1)
    {
        walled_right_yplus = 1;                          // 0x5589BB (mov var_30, ebp)
    }
    if (RGE_Game_World__objectGroupOnTile(               // probe 3a 0x5589C2-EF (ftol(BM+1.0) y; ftol(RIGHT) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)edge_right, (int)((double)edge_yminus + 1.0f), &objectCount, 0) != -1
        && RGE_Game_World__objectGroupOnTile(            // probe 3b 0x5589F9-26 (ftol(BM) y; ftol(RIGHT-1.0) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)((double)edge_right - 1.0f), (int)edge_yminus, &objectCount, 0) != -1)
    {
        walled_right_yminus = 1;                         // 0x558A30 (mov var_C, ebp)
    }
    if (RGE_Game_World__objectGroupOnTile(               // probe 4a 0x558A37-64 (ftol(BM) y; ftol(LEFT+1.0) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)((double)edge_left + 1.0f), (int)edge_yminus, &objectCount, 0) != -1
        && RGE_Game_World__objectGroupOnTile(            // probe 4b 0x558A6E-9B (ftol(BM+1.0) y; ftol(LEFT) x)
            (RGE_Game_World *)this->owner->world, -1, 6,
            (int)edge_left, (int)((double)edge_yminus + 1.0f), &objectCount, 0) != -1)
    {
        walled_left_yminus = 1;                          // 0x558AA5 (mov var_4, ebp)
    }

    // S3: the gather-point override + the direction distances
    aim_x = *unload_x;                                   // 0x5589AC-BE
    aim_y = *unload_y;                                   // 0x5589B0-C2
    if (X87_EQ_NAN(aim_x, -1.0f)                         // 0x5589C6-D5 (fld var_8C; fcomp flt_6545C8; test ah,40h; jz skips - the {==,NaN} override)
        && this->gather_point_exists                    // 0x5589D7-DD (cmp [edi+214h], ebx; jz)
        && this->gather_point_target != this->id)      // 0x5589DF-EA (cmp [edi+224h], [edi+10h]; jz)
    {
        aim_x = this->gather_point_x;                   // 0x5589EC-F8 (mov var_8C, [edi+218h])
        aim_y = this->gather_point_y;                   // 0x5589AF2-F8 (mov var_80, [edi+21Ch])
    }
    aim_dist_x = (float)fabs((double)this->world_x - (double)aim_x);   // 0x558B00-09 (fld [edi+48h]; fsub var_8C; fabs; fstp var_44)
    aim_dist_y = (float)fabs((double)this->world_y - (double)aim_y);   // 0x558B0D-16 (fld [edi+4Ch]; fsub var_80; fabs; fstp var_58)

    // S4-S14: the two-pass directional arm pipeline
    bool route_arm5gate = walled_left_yplus;             // 0x558B21 (jnz 558FD2 - v148 skips ARMS 1-4 to the arm-5 gate)
    do
    {
        // ---- arm 1: the y=edge_yplus band, x from edge_left stepping +orx (0x558B1A-C62) ----
        // the gate skip (0x558B1A-7F): v148; or (!EQ(aim_y,-1) && pass!=2 &&
        //   (LE(aim_y,wy) || LT(aim_dist_y,aim_dist_x) || (!EQ(aim_x,-1) && aim_x >= wx)));
        // the run = the inverted chain (the truth table per the multi-jcc rule).
        if (!route_arm5gate && (X87_EQ_NAN(aim_y, -1.0f) || pass_num == 2
                || (aim_y > this->world_y && aim_dist_y >= aim_dist_x
                    && (X87_EQ_NAN(aim_x, -1.0f) || aim_x < this->world_x)))) {
            const float limit = (float)(((double)bldg_rx * (double)0.25f + (double)bldg_rx) + (double)edge_left);   // 0x558B85-9F (fmul flt_654968; fadd var_88; fadd var_9C; fstp var_A8)
            if (X87_LT_NAN(edge_left, limit)) {          // 0x558BA3-B0 (fcomp var_A8; test ah,1; jz skips - the body on {<,NaN})
                float cx = edge_left;                    // 0x558B8F-93 (mov test_pt_x, var_9C)
                double stepped;
                do {
                    float py = edge_yplus;               // 0x558BB6-BE (mov var_38, test_pt_y - per iteration)
                    float px = cx;                       // 0x558BBA-C5 (mov var_28, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x558BCC-45
                        switch (k) {                     // 0x558BCE-D7 (the dec-chain)
                        case 1: py = py - object_radius_y; break;   // 0x558BFA-C5
                        case 2: px = px + object_radius_x; break;   // 0x558BE6-F8
                        case 3: py = py + object_radius_y; break;   // 0x558BD9-E4
                        default: break;                  // k == 0 (no adjust)
                        }
                        if (unload_master->vfptr->check_placement(   // 0x558C0C-36 (slot 14 = +0x38; the 12-push form)
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_5595F0
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cx + (double)object_radius_x;   // 0x558C47-4B (fld; fadd - the UNROUNDED st0)
                    cx = (float)stepped;                 // 0x558C4F (fst - the store-round)
                } while (X87_LT_NAN(stepped, limit));    // 0x558C53-5C (fcomp var_A8 NO-POP; test ah,1; jnz - {<,NaN} continue)
            }
        }

        // ---- arm 2: the x=edge_left band, y from edge_yplus stepping -ory (0x558C62-D8E) ----
        // the gate skip (0x558C62-BA): (!EQ(aim_x,-1) && pass!=2 &&
        //   (aim_x >= wx || LE(aim_dist_x,aim_dist_y) || (!EQ(aim_y,-1) && LE(aim_y,wy))))
        if (!route_arm5gate && (X87_EQ_NAN(aim_x, -1.0f) || pass_num == 2
            || (aim_x < this->world_x && aim_dist_x > aim_dist_y
                && (X87_EQ_NAN(aim_y, -1.0f) || aim_y > this->world_y)))) {
            const float limit = (float)((double)edge_yplus - ((double)bldg_ry * (double)0.25f + (double)bldg_ry));   // 0x558CC0-DA
            if (edge_yplus > limit) {                    // 0x558CDE-EB (test ah,41h; jnz skips - the {>} MATCH row)
                float cy = edge_yplus;                   // 0x558CCA-D2 (mov test_pt_x, test_pt_y - the y cursor)
                double stepped;
                do {
                    float px = edge_left;                // 0x558CF5-FD (mov var_8, var_9C - the fixed x)
                    float py = cy;                       // 0x558CF1-F9 (mov var_64, test_pt_x - per iteration)
                    for (int k = 0; k < 4; ++k) {        // 0x558D06-71
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x558D2F-37
                        case 2: px = px + object_radius_x; break;   // 0x558D1B-26
                        case 3: py = py + object_radius_y; break;   // 0x558D11-19
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x558D3B-62
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_55961F
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cy - (double)object_radius_y;   // 0x558D73-77
                    cy = (float)stepped;                 // fst
                } while (stepped > limit);               // 0x558D7F-88 (fcomp var_A8 NO-POP; test ah,41h; jz - the {>} MATCH row)
            }
        }

        // ---- arm 3: the y=edge_yplus band, x from 1.25*brx stepping +orx (0x558D8E-EB0) ----
        // the gate skip (0x558D8E-DD): v149; or (!EQ(aim_y,-1) && pass!=2 &&
        //   (LE(aim_y,wy) || LT(aim_dist_y,aim_dist_x)))
        if (!route_arm5gate && !walled_right_yplus && (X87_EQ_NAN(aim_y, -1.0f) || pass_num == 2
                || (aim_y > this->world_y && aim_dist_y >= aim_dist_x))) {
            const float limit = (float)((((double)bldg_rx + (double)bldg_rx) + ((double)object_radius_x + (double)object_radius_x)) + (double)edge_left);   // 0x558DD8-EA (the faddp ASSOCIATION)
            const double start = ((double)bldg_rx * (double)0.25f + (double)bldg_rx) + (double)edge_left;   // 0x558DEE-E00 (the UNROUNDED x0)
            if (X87_LT_NAN(start, limit)) {              // 0x558E04-0D (fst test_pt_x NO-POP; fcomp var_A8; test ah,1; jz skips)
                float cx = (float)start;                 // 0x558E00 (fst)
                double stepped;
                do {
                    float py = edge_yplus;               // 0x558E13-1B (mov var_48, test_pt_y)
                    float px = cx;                       // (mov var_20, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x558E28-45
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x558E51-59
                        case 2: px = px + object_radius_x; break;   // 0x558E3D-48
                        case 3: py = py + object_radius_y; break;   // 0x558E33-3B
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x558E5D-84
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_55964B
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cx + (double)object_radius_x;   // 0x558E95-99
                    cx = (float)stepped;                 // fst
                } while (X87_LT_NAN(stepped, limit));    // 0x558EA1-AA (test ah,1; jnz)
            }
        }

        // ---- arm 4: the x=edge_left band, y from TOP-1.25*bry stepping -ory (0x558EB0-FD2) ----
        // the gate skip (0x558EB0-F4): v160; or (!EQ(aim_x,-1) && pass!=2 &&
        //   (aim_x >= wx || LE(aim_dist_x,aim_dist_y)))
        if (!route_arm5gate && !walled_left_yminus && (X87_EQ_NAN(aim_x, -1.0f) || pass_num == 2
                || (aim_x < this->world_x && aim_dist_x > aim_dist_y))) {
            const float limit = (float)((double)edge_yplus - (((double)bldg_ry + (double)bldg_ry) + ((double)object_radius_y + (double)object_radius_y)));   // 0x558EFA-0C (faddp; fsubr test_pt_y; fstp)
            const double start = (double)edge_yplus - ((double)bldg_ry * (double)0.25f + (double)bldg_ry);   // 0x558F10-1E (the UNROUNDED y0)
            if (start > limit) {                         // 0x558F26-2F (fst test_pt_x NO-POP; fcomp var_A8; test ah,41h; jnz skips - the {>} MATCH row)
                float cy = (float)start;                 // 0x558F1E (fst)
                double stepped;
                do {
                    float px = edge_left;                // 0x558F39-41 (mov var_10, var_9C)
                    float py = cy;                       // 0x558F35-3D (mov var_50, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x558F4A-53
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x558F73-7B
                        case 2: px = px + object_radius_x; break;   // 0x558F5F-6A
                        case 3: py = py + object_radius_y; break;   // 0x558F55-5D
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x558F7F-A6
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_559677
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cy - (double)object_radius_y;   // 0x558FB7-BB
                    cy = (float)stepped;                 // fst
                } while (stepped > limit);               // 0x558FC3-CC (test ah,41h; jz - the {>} MATCH row)
            }
        }

        // ---- arm 5 gate (0x558FD2-9117): v149 -> THE ARM-7 REGION (0x5591F4, arm 6 SKIPPED);
        // the gate-1 bias failure (0x559003/0x559016 test ah,41h; jnz 5591F4) -> THE ARM-7 REGION;
        // the gate-2 (0x55901C-3E): EQ(aim_y,-1)/pass==2 -> the body; LE(aim_y,wy) -> arm 6;
        // the bounds fail -> arm 6; the body fall -> arm 6. EVERY arm-5 flow lands at arm 6 or
        // the arm-7 region.
        bool route_arm7region = walled_right_yplus;     // 0x558FDB (jnz 5591F4)
        if (!route_arm7region) {
            const bool g1_pass = X87_EQ_NAN(aim_x, -1.0f) || pass_num == 2
                || (aim_x > this->world_x && aim_dist_x > aim_dist_y);
            if (!g1_pass)
                route_arm7region = true;                 // the bias failure -> 5591F4 (ARM 6 SKIPPED)
        }
        bool arm5_runs = false;
        if (!route_arm7region && (X87_EQ_NAN(aim_y, -1.0f) || pass_num == 2
                || aim_y > this->world_y)) {
            const float limit = (float)((double)edge_yplus - (double)bldg_ry);   // 0x559044-54 (fld var_74; fsub var_90; fstp var_A8)
            if (edge_yplus > limit) {                    // 0x559058-65 (fld var_74; fcomp var_A8; test ah,41h; jnz skips - the {>} MATCH row; the {<=,NaN} fail -> arm 6)
                float cy = edge_yplus;                   // 0x55904C-50 (mov test_pt_x, var_74 - the y cursor = edge_yplus)
                double stepped;
                do {
                    float px = edge_right;               // 0x55906F-7A (mov var_18, var_84)
                    float py = cy;                       // 0x55906B-73 (mov var_3C, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x559083-8C
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x5590AF-BA
                        case 2: px = px + object_radius_x; break;   // 0x55909B-A6
                        case 3: py = py + object_radius_y; break;   // 0x55908E-99
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x5590C1-EB
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_5596A3
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cy - (double)object_radius_y;   // 0x5590FC-100
                    cy = (float)stepped;                 // fst
                } while (stepped > limit);               // 0x559108-11 (test ah,41h; jz - the {>} MATCH row)
            }
        }

        // ---- arm 6: the x=edge_right band, y from edge_yplus-bldg_ry stepping -ory (0x559117-91F4) ----
        // reachable ONLY via arm 5 (0x559117-3E): the v149/bias routes JUMP TO THE ARM-7 REGION
        // the gate skip (0x559117-20): v158 -> the arm-7 region
        if (!route_arm7region && !walled_right_yminus) {
            const float limit = (float)((double)edge_yplus - (((double)bldg_ry + (double)bldg_ry) + ((double)object_radius_y + (double)object_radius_y)));   // 0x559126-38 (faddp; fsubr var_74; fstp)
            const double start = (double)edge_yplus - (double)bldg_ry;   // 0x55913C-40 (the UNROUNDED y0)
            if (start > limit) {                         // 0x559148-51 (fst test_pt_x NO-POP; fcomp var_A8; test ah,41h; jnz skips - the {>} MATCH row)
                float cy = (float)start;                 // fst
                double stepped;
                do {
                    float px = edge_right;               // 0x55915B-63 (mov var_2C, var_84)
                    float py = cy;                       // 0x559157-5F (mov var_60, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x55916C-D7
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x559195-9D
                        case 2: px = px + object_radius_x; break;   // 0x559181-8C
                        case 3: py = py + object_radius_y; break;   // 0x559177-7F
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x5591A1-C8
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_5596D2
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cy - (double)object_radius_y;   // 0x5591D9-DD
                    cy = (float)stepped;                 // fst
                } while (stepped > limit);               // 0x5591E5-EE (test ah,41h; jz - the {>} MATCH row)
            }
        }

        // ---- the arm 7/8 gate region (0x5591F4-932A): the gate7 double route ----
        // gate7 skip (0x5591F4-38): v160; or (!EQ(aim_y,-1) && pass!=2 &&
        //   (aim_y >= wy || LT(aim_dist_y,aim_dist_x))) -> { v158 -> LABEL_185;
        //   else -> LABEL_158 (arm 9's gate - ARM 8 SKIPPED) }
        // gate7b (0x55923E-60): (!EQ(aim_x,-1) && pass!=2 && aim_x >= wx) ->
        //   LABEL_143 (arm 8's gate - arm 7's body skipped)
        bool exit_to_tail = false;                       // the LABEL_185 route
        bool arm8_skipped = false;                       // the LABEL_158 route
        if (walled_left_yminus || (!X87_EQ_NAN(aim_y, -1.0f) && pass_num != 2
                && (aim_y >= this->world_y || X87_LT_NAN(aim_dist_y, aim_dist_x)))) {
            if (walled_right_yminus)
                exit_to_tail = true;                     // loc_559409 -> 5595CA
            else
                arm8_skipped = true;                     // -> loc_559418
        } else if (!X87_EQ_NAN(aim_x, -1.0f) && pass_num != 2
            && aim_x >= this->world_x) {                // 0x55923E-60 (test ah,1; jz -> 55932A)
            ;                                            // -> LABEL_143 (arm 8's gate)
        } else {
            // ---- arm 7: the y=edge_yminus band, x from edge_left stepping +orx (0x559266-32A) ----
            const float limit = (float)((double)edge_left + (double)bldg_rx);   // 0x559266-76 (fld var_98; fadd var_88; fstp var_A8)
            if (X87_LT_NAN(edge_left, limit)) {          // 0x55927A-87 (test ah,1; jz skips - the body on {<,NaN})
                float cx = edge_left;                    // 0x55926A-72
                double stepped;
                do {
                    float py = edge_yminus;              // 0x55928D-95 (mov var_5C, var_70)
                    float px = cx;                       // (mov var_24, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x5592A2-D7
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x5592CB-D3
                        case 2: px = px + object_radius_x; break;   // 0x5592B7-C2
                        case 3: py = py + object_radius_y; break;   // 0x5592AD-B5
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x5592D7-FE
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_5596FE
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cx + (double)object_radius_x;   // 0x55930F-13
                    cx = (float)stepped;                 // fst
                } while (X87_LT_NAN(stepped, limit));    // 0x55931B-24 (test ah,1; jnz)
            }
        }

        // ---- arm 8: the y=edge_yminus band, x from LEFT+brx stepping +orx (0x55932A-9418) ----
        // the gate skip (0x55932A-33): v158 -> LABEL_185
        if (!exit_to_tail && !arm8_skipped) {
            if (walled_right_yminus) {
                exit_to_tail = true;                     // -> 5595CA
            } else {
                const float limit = (float)((((double)bldg_rx + (double)bldg_rx) + ((double)object_radius_x + (double)object_radius_x)) + (double)edge_left);   // 0x559339-4B (the faddp association, as arm 3)
                const double start = (double)edge_left + (double)bldg_rx;   // 0x55934F-53 (the UNROUNDED x0)
                if (X87_LT_NAN(start, limit)) {          // 0x55935B-64 (fst test_pt_x NO-POP; fcomp var_A8; test ah,1; jz skips)
                    float cx = (float)start;             // fst
                    double stepped;
                    do {
                        float py = edge_yminus;          // 0x55936A-72 (mov var_54, var_70)
                        float px = cx;                   // (mov var_1C, test_pt_x)
                        for (int k = 0; k < 4; ++k) {    // 0x55937F-EA
                            switch (k) {
                            case 1: py = py - object_radius_y; break;   // 0x5593A8-B0
                            case 2: px = px + object_radius_x; break;   // 0x559394-9F
                            case 3: py = py + object_radius_y; break;   // 0x55938A-92
                            default: break;
                            }
                            if (unload_master->vfptr->check_placement(   // 0x5593B4-DB
                                    unload_master, (RGE_Player *)this->owner, px, py,
                                    0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                                *unload_x = px;          // loc_55972A
                                *unload_y = py;
                                return 1;
                            }
                        }
                        stepped = (double)cx + (double)object_radius_x;   // 0x5593EC-F0
                        cx = (float)stepped;             // fst
                    } while (X87_LT_NAN(stepped, limit));     // 0x5593F8-401 (test ah,1; jnz)
                }
            }
            // 0x559407 jmp short 559418 - the fall into arm 9's gate
        }

        // ---- arm 9: the y=edge_yminus band, x from edge_right stepping -orx; BOTH
        // the corner flags AND pass 1 required (0x559418-9503) ----
        // the gate skip (0x559418-39): !v149 || !v160 || pass == 2 -> LABEL_185
        if (!exit_to_tail && walled_right_yplus && walled_left_yminus && pass_num == 2) {
            const float limit = (float)((double)edge_right - (double)bldg_rx);   // 0x55943F-4F (fld var_78; fsub var_88; fstp var_A8)
            if (edge_right > limit) {                    // 0x559453-60 (test ah,41h; jnz skips - the {>} MATCH row)
                float cx = edge_right;                   // 0x559447-4B (mov - the X cursor)
                double stepped;
                do {
                    float py = edge_yminus;              // 0x559466-6E (mov var_4C, var_94)
                    float px = cx;                       // (mov var_14, test_pt_x)
                    for (int k = 0; k < 4; ++k) {        // 0x55947B-E6
                        switch (k) {
                        case 1: py = py - object_radius_y; break;   // 0x5594A4-AC
                        case 2: px = px + object_radius_x; break;   // 0x559490-9B
                        case 3: py = py + object_radius_y; break;   // 0x559486-8E
                        default: break;
                        }
                        if (unload_master->vfptr->check_placement(   // 0x5594B0-D7
                                unload_master, (RGE_Player *)this->owner, px, py,
                                0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                            *unload_x = px;              // loc_559756
                            *unload_y = py;
                            return 1;
                        }
                    }
                    stepped = (double)cx - (double)object_radius_x;   // 0x5594E8-EC (fsub orx - DECREMENTS)
                    cx = (float)stepped;                 // fst
                } while (stepped > limit);               // 0x5594F4-FD (test ah,41h; jz - the {>} MATCH row)
            }
        }

        // ---- arm 10: the x=edge_right band, y from edge_yminus stepping +ory (0x559503-95CA) ----
        // reached ONLY through arm 9's region: the arm-9 gate skip (0x559418-39: !v149 || !v160 || pass==2
        // -> LABEL_185) skips ARM 10 TOO
        if (!exit_to_tail && walled_right_yplus && walled_left_yminus && pass_num != 2
            && X87_LT_NAN(edge_yminus, (float)((double)edge_yminus + (double)bldg_ry))) {
            const float limit = (float)((double)edge_yminus + (double)bldg_ry);   // 0x559503-0B (fld var_94; fadd var_90; fstp var_A8)
            float cy = edge_yminus;                      // 0x559505-0F (mov - the Y cursor)
            double stepped;
            do {
                float px = edge_right;                   // 0x55952E-39 (mov var_7C, var_78 - the SLOT REUSE of the setup's x_span slot)
                float py = cy;                           // 0x55952A-32 (mov var_40, test_pt_x)
                for (int k = 0; k < 4; ++k) {            // 0x55953F-AD
                    switch (k) {
                    case 1: py = py - object_radius_y; break;       // 0x559565-70
                    case 2: px = px + object_radius_x; break;       // 0x559557-5F
                    case 3: py = py + object_radius_y; break;       // 0x55954A-55
                    default: break;
                    }
                    if (unload_master->vfptr->check_placement(       // 0x559577-9E
                            unload_master, (RGE_Player *)this->owner, px, py,
                            0, 1, 1, 1, 0, 0, 1, 0, 0) == 0) {
                        *unload_x = px;                  // loc_559782
                        *unload_y = py;
                        return 1;
                    }
                }
                stepped = (double)cy + (double)object_radius_y;   // 0x5595AF-B3 (fadd ory - steps the Y)
                cy = (float)stepped;                     // fst
            } while (X87_LT_NAN(stepped, limit));        // 0x5595BB-C4 (test ah,1; jnz)
        }

        // ---- S14: the pass tail (0x5595CA-EB) ----
        if (X87_EQ_NAN(aim_x, -1.0f))                    // 0x5595CA-D9 (fld var_8C; fcomp flt_6545C8; test ah,40h; jnz 5597AE - the {==,NaN} break)
            break;
        ++pass_num;                                      // 0x5595DF (inc ebp)
    }
    while (pass_num <= 2);                               // 0x5595E0-EB (cmp ebp,2; jg 5597AE; xor ebx,ebx; jmp 558B1A)

    // ---- S15: the 1-tile-OUT ring (0x5597AE-9A27; the FRESH world_x/y loads) ----
    const float outer_wx = this->world_x;               // 0x5597AE-B1 (fld [edi+48h])
    const float outer_wy = this->world_y;               // 0x5597B1 (fld [edi+4Ch])
    const float half_span_wide = (float)((double)bldg_rx + 0.5f);             // 0x5597B4-C5 (fld var_88; fadd const_f_half; fstp var_34 - the SLOT REUSE)
    const float outer_left = (float)((double)outer_wx - (double)half_span_wide);   // 0x5597C5-CE (fld st(1); fsub var_34; fstp var_9C)
    const float outer_top = (float)(((double)outer_wy + (double)bldg_ry) + 0.5f);  // 0x5597D2-DE (fld st; fadd var_90; fadd const_f_half; fstp test_pt_y)
    const float outer_right = (float)(((double)outer_wx + (double)bldg_rx) + 0.5f);   // 0x5597E2-F8 (fst var_84 + var_78)
    const float outer_bottom = (float)((double)outer_wy - ((double)bldg_ry + 0.5f));  // 0x559806-12 (fld var_90; fadd const_f_half; fsubp st(1),st; fst var_94)
    {
        // side A: the y=outer_top walk, x from outer_left+1 stepping +1 (0x559827-8AC)
        const double start = (double)outer_left + 1.0f;  // 0x559827-2B (fld var_9C; fadd const_f_one)
        float cx = (float)start;                         // fst
        if (X87_LT_NAN(start, outer_right)) {            // 0x559835-3E (fcomp var_84; test ah,1; jz -> side B - the body on {<,NaN})
            for (;;) {
                if (!unload_master->vfptr->check_placement(   // 0x559844-69 (the fixed y = outer_top, ebx)
                        unload_master, (RGE_Player *)this->owner, cx, outer_top,
                        0, 1, 1, 1, 0, 0, 1, 0, 0)) {
                    *unload_x = cx;                      // loc_559886
                    *unload_y = outer_top;
                    return 1;
                }
                const double stepped = (double)cx + 1.0f;     // 0x55986B-6F
                cx = (float)stepped;                     // fst
                if (stepped >= outer_right)              // 0x559879-82 (fcomp var_84 NO-POP; test ah,1; jz - the >= MATCH row)
                    break;                               // -> side B
            }
        }
    }
    {
        // side B: the x=outer_right walk, y from outer_top-1 stepping -1 (0x5598AF-937)
        const double start = (double)outer_top - 1.0f;   // 0x5598AF-B3 (fld var_74 - the TOP_OUT COPY slot)
        float cy = (float)start;                         // fst
        if (start > outer_bottom) {                      // 0x5598BD-C6 (fcomp var_94; test ah,41h; jnz -> side C - the {>} MATCH row)
            for (;;) {
                if (!unload_master->vfptr->check_placement(   // 0x5598CC-EC (the fixed x = outer_right, ebx = var_84)
                        unload_master, (RGE_Player *)this->owner, outer_right, cy,
                        0, 1, 1, 1, 0, 0, 1, 0, 0)) {
                    *unload_x = outer_right;             // loc_55990E -> the merged 559912 write
                    *unload_y = cy;
                    return 1;
                }
                const double stepped = (double)cy - 1.0f;     // 0x5598F3-F7
                cy = (float)stepped;                     // fst
                if (X87_LE_NAN(stepped, outer_bottom))   // 0x559901-0A (fcomp var_94 NO-POP; test ah,41h; jnz - {<=,NaN} -> side C)
                    break;
            }
        }
    }
    {
        // side C: the y=outer_bottom walk, x from outer_right-1 stepping -1 (0x559937-9BF)
        const double start = (double)outer_right - 1.0f; // 0x559937-3B (fld var_78 - the RIGHT_OUT COPY slot)
        float cx = (float)start;                         // fst
        if (start > outer_left) {                        // 0x559945-4E (fcomp var_98; test ah,41h; jnz -> side D - the {>} MATCH row)
            for (;;) {
                if (!unload_master->vfptr->check_placement(   // 0x559954-74 (the fixed y = outer_bottom, ebx = var_94)
                        unload_master, (RGE_Player *)this->owner, cx, outer_bottom,
                        0, 1, 1, 1, 0, 0, 1, 0, 0)) {
                    *unload_x = cx;                      // loc_559996
                    *unload_y = outer_bottom;
                    return 1;
                }
                const double stepped = (double)cx - 1.0f;     // 0x55997B-7F
                cx = (float)stepped;                     // fst
                if (X87_LE_NAN(stepped, outer_left))     // 0x559987-92 (fcomp var_98 NO-POP; test ah,41h; jnz)
                    break;                               // -> side D
            }
        }
    }
    {
        // side D: the x=outer_left walk, y from outer_bottom+1 stepping +1 (0x5599BF-A22)
        const double start = (double)outer_bottom + 1.0f;     // 0x5599BF-C3 (fld var_70; fadd const_f_one)
        float cy = (float)start;                         // fst
        if (X87_LT_NAN(start, outer_top)) {              // 0x5599CD-D6 (fcomp test_pt_y; test ah,1; jz -> the inner ring - the body on {<,NaN})
            for (;;) {
                if (!unload_master->vfptr->check_placement(   // 0x5599DC-FC (the fixed x = outer_left, ebx = var_98)
                        unload_master, (RGE_Player *)this->owner, outer_left, cy,
                        0, 1, 1, 1, 0, 0, 1, 0, 0)) {
                    *unload_x = outer_left;              // loc_559A1E -> the merged 559912 write
                    *unload_y = cy;
                    return 1;
                }
                const double stepped = (double)cy + 1.0f;     // 0x559A03-07
                cy = (float)stepped;                     // fst
                if (stepped >= outer_top)                // 0x559A11-1A (fcomp test_pt_y NO-POP; test ah,1; jz - the >= MATCH row)
                    break;                               // -> the inner ring
            }
        }
    }

    // ---- S16: the 1-tile-IN ring via find_unload_position (0x559A27-9C42) ----
    int last_num = 255;                                  // 0x559A3F (mov ecx,0FFh)
    int num_objects_on_tile = 255;                       // 0x559A44 (mov [esp+num_objects_on_tile], ecx)
    const float half_span_shrink = (float)((double)bldg_rx - 0.5f);   // 0x559A2D-48 (fld var_88; fsub const_f_half; fstp var_7C)
    const float inner_left = (float)((double)outer_wx - (double)half_span_shrink);   // 0x559A4C-52 (fld st(1); fsub var_7C; fstp var_9C)
    const double ry_minus_half = (double)bldg_ry - 0.5f;   // 0x559A56-5A (fld var_90; fsub const_f_half - the st value NEVER stored)
    const float inner_top = (float)((double)outer_wy + ry_minus_half);   // 0x559A5C-6C (fld st(1); fadd st,st(1); fstp test_pt_y)
    const float inner_right = (float)((double)half_span_shrink + (double)outer_wx);   // 0x559A70-76 (fld var_7C; fadd st,st(3); fst var_84 + var_78)
    const float inner_bottom = (float)((double)outer_wy - ry_minus_half);   // 0x559A7A-9C (fxch; fsub st,st(1); fst var_94 + var_70)
    {
        // inner side A: the y=inner_top walk, x from inner_left stepping +1 (0x559AA0-B01)
        float cx = inner_left;                           // 0x559A64-68 (mov test_pt_x, var_9C)
        if (cx <= inner_right) {                         // 0x559AA0-AD (fld var_9C; fcomp var_84; test ah,41h; jz -> side B - the {<=,NaN} body, the literal <= MATCH row)
            double stepped;
            do {
                const unsigned __int8 found = TRIBE_Building_Object::find_unload_position(unload_master, cx, inner_top, object_radius_x,
                    object_radius_y, &num_objects_on_tile, unload_x, unload_y);
                last_num = num_objects_on_tile;          // 0x559AD8 (mov ecx, [esp+num_objects_on_tile])
                if (found)
                {
                    if (!num_objects_on_tile)            // 0x559AE0-E2 (test ecx,ecx; jz 5598A0)
                        return 1;                        // loc_5598A0 (the shared return-1 epilogue)
                }
                stepped = (double)cx + 1.0f;             // 0x559AE8-EC
                cx = (float)stepped;                     // fst
            } while (X87_LE_NAN(stepped, inner_right));  // 0x559AF6-FF (fcomp var_84 NO-POP; test ah,41h; jnz - the {<=,NaN} continue)
        }
    }
    {
        // inner side B: the x=inner_left walk, y from inner_top-1 stepping -1 (0x559B01-9B6C)
        const double start = (double)inner_top - 1.0f;   // 0x559B01-0B (fld test_pt_y; fsub const_f_one)
        float cy = (float)start;                         // fst
        if (start >= inner_bottom) {                     // 0x559B0F-18 (fcomp var_70; test ah,1; jnz -> side C - the >= MATCH row)
            double stepped;
            do {
                const unsigned __int8 found = TRIBE_Building_Object::find_unload_position(unload_master, inner_left, cy, object_radius_x,
                    object_radius_y, &num_objects_on_tile, unload_x, unload_y);
                last_num = num_objects_on_tile;          // 0x559B43
                if (found)
                {
                    if (!num_objects_on_tile)            // 0x559B4B-4D
                        return 1;
                }
                stepped = (double)cy - 1.0f;             // 0x559B53-5D
                cy = (float)stepped;                     // fst
            } while (stepped >= inner_bottom);           // 0x559B61-6A (fcomp var_70 NO-POP; test ah,1; jz - the >= MATCH row)
        }
    }
    {
        // inner side C: the x=inner_right walk, y from inner_top-1 stepping -1 (0x559B6C-9BD7)
        const double start = (double)inner_top - 1.0f;   // 0x559B6C-76 (fld var_74 - the TOP_IN COPY slot)
        float cy = (float)start;                         // fst
        if (start >= inner_bottom) {                     // 0x559B7A-83 (fcomp var_94; test ah,1; jnz -> side D - the >= MATCH row)
            double stepped;
            do {
                const unsigned __int8 found = TRIBE_Building_Object::find_unload_position(unload_master, inner_right, cy, object_radius_x,
                    object_radius_y, &num_objects_on_tile, unload_x, unload_y);
                last_num = num_objects_on_tile;          // 0x559BAE
                if (found)
                {
                    if (!num_objects_on_tile)            // 0x559BB6-B8
                        return 1;
                }
                stepped = (double)cy - 1.0f;             // 0x559BBE-C8
                cy = (float)stepped;                     // fst
            } while (stepped >= inner_bottom);           // 0x559BD2-D5 (test ah,1; jz - the >= MATCH row)
        }
    }
    {
        // inner side D: the y=inner_bottom walk, x from inner_left+1 stepping +1 (0x559BD7-9C40)
        const double start = (double)inner_left + 1.0f;  // 0x559BD7-DB (fld var_98; fadd const_f_one)
        float cx = (float)start;                         // fst
        if (start <= inner_right) {                      // 0x559BE5-EE (fcomp var_78; test ah,41h; jz -> the tail - the literal <= MATCH row)
            for (;;) {
                const unsigned __int8 found = TRIBE_Building_Object::find_unload_position(unload_master, cx, inner_bottom, object_radius_x,
                    object_radius_y, &num_objects_on_tile, unload_x, unload_y);
                last_num = num_objects_on_tile;          // 0x559C19
                if (found)
                {
                    if (!num_objects_on_tile)            // 0x559C21-23 (test ecx,ecx; jz 5598A0 - the break)
                        break;
                }
                const double stepped = (double)cx + 1.0f;     // 0x559C29-33
                cx = (float)stepped;                     // fst
                if (stepped > inner_right)               // 0x559C3B-40 (fcomp var_78 NO-POP; test ah,41h; jnz - the {>} MATCH row)
                    return last_num < 255;               // 0x559C42-4B (cmp ecx,0FFh; setl al - the SIGNED int compare)
            }
            return 1;                                    // the break lands here (loc_5598A0)
        }
    }
    return last_num < 255;                               // 0x559C42-55 (the all-sides-exhausted tail)
#pragma float_control(pop)
}


// ----------------------------------------------------------------------------
// TRIBE_Building_Object::calc_sprite_frame - the slot-249 OVERRIDE of the
// base calc_sprite_frame. THE FORWARDER: the DD target renders
// j_nullsub_5 @0x00557260 (the 5-byte jmp-thunk to a nullsub; the base
// slot-249 forwarder target was the "function" @0x0060F920 debug proc) -
// NEVER reimplemented; the forwarder preserves the observable behavior by
// construction and the vtable gate follows it to the exact DD address.

static void (__thiscall *const tbo_calc_sprite_frame_orig)(TRIBE_Building_Object*) =
    (void (__thiscall *)(TRIBE_Building_Object*))0x00557260;

void TRIBE_Building_Object::calc_sprite_frame()
{
    tbo_calc_sprite_frame_orig(this);
}


// ---- the trampolines (the ::new global form for the ctors per the
// ---- migration doc 15.3; the qualified-call form per sec 5 - the
// ---- recursion trap; the slot-0 scalar thunk = the EXPLICIT verbatim
// ---- form per sec 16.1 - never the qualified deleting-destructor call) ----
// 0x005531A0 <- TRIBE_Building_Object
static TRIBE_Building_Object* __fastcall TRIBE_Building_Object_TRIBE_Building_Object_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner, float x, float y, float z, int uID, int do_setup)
{ return ::new (this_) TRIBE_Building_Object(tobj, obj_owner, x, y, z, uID, do_setup); }
// 0x005533F0 <- scalar_deleting_destructor
static void* __fastcall TRIBE_Building_Object_scalar_deleting_destructor_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, unsigned int flags)
{ this_->~TRIBE_Building_Object(); if (flags & 1) operator_delete_internal(this_); return this_; }
// 0x00553410 <- TRIBE_Building_Object2
static TRIBE_Building_Object* __fastcall TRIBE_Building_Object_TRIBE_Building_Object2_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner, float x, float y, float z, int do_setup)
{ return ::new (this_) TRIBE_Building_Object(tobj, obj_owner, x, y, z, do_setup); }
// 0x00553640 <- TRIBE_Building_Object3
static TRIBE_Building_Object* __fastcall TRIBE_Building_Object_TRIBE_Building_Object3_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int infile, RGE_Game_World* gworld, int do_setup)
{ return ::new (this_) TRIBE_Building_Object(infile, gworld, do_setup); }
// 0x00553830 <- destructor
static void __fastcall TRIBE_Building_Object_destructor_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ this_->~TRIBE_Building_Object(); }
// 0x00553AA0 <- recycle_out_of_game
static void __fastcall TRIBE_Building_Object_recycle_out_of_game_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::recycle_out_of_game(); }
// 0x00553150 <- is_powered
static unsigned __int8 __fastcall TRIBE_Building_Object_is_powered_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, unsigned __int8 flag)
{ return  this_->TRIBE_Building_Object::is_powered(flag); }
// 0x00553180 <- do_i_care_about_power
static unsigned __int8 __fastcall TRIBE_Building_Object_do_i_care_about_power_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::do_i_care_about_power(); }
// 0x005533E0 <- getGateLocked
static int __fastcall TRIBE_Building_Object_getGateLocked_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::getGateLocked(); }
// 0x005544B0 <- give_building_attribute_to_owner
static void __fastcall TRIBE_Building_Object_give_building_attribute_to_owner_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::give_building_attribute_to_owner(); }
// 0x00554510 <- destroy_obj
static void __fastcall TRIBE_Building_Object_destroy_obj_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::destroy_obj(); }
// 0x00555F40 <- modify
static void __fastcall TRIBE_Building_Object_modify_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, float amount, unsigned __int8 flag)
{  this_->TRIBE_Building_Object::modify(amount, flag); }
// 0x00555F70 <- transform
static void __fastcall TRIBE_Building_Object_transform_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Master_Static_Object* obj)
{  this_->TRIBE_Building_Object::transform(obj); }
// 0x00556250 <- cancel_object
static void __fastcall TRIBE_Building_Object_cancel_object_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::cancel_object(); }
// 0x005567C0 <- set_angle
static void __fastcall TRIBE_Building_Object_set_angle_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::set_angle(); }
// 0x00557ED0 <- extra_arrow_count
static int __fastcall TRIBE_Building_Object_extra_arrow_count_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::extra_arrow_count(); }
// 0x005582A0 <- garrisoned_count
static int __fastcall TRIBE_Building_Object_garrisoned_count_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::garrisoned_count(); }
// 0x005582C0 <- have_action
static unsigned __int8 __fastcall TRIBE_Building_Object_have_action_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::have_action(); }
// 0x005582F0 <- isGateOpenable
static int __fastcall TRIBE_Building_Object_isGateOpenable_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int playerID)
{ return  this_->TRIBE_Building_Object::isGateOpenable(playerID); }
// 0x00558360 <- setGateLocked
static void __fastcall TRIBE_Building_Object_setGateLocked_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int v)
{  this_->TRIBE_Building_Object::setGateLocked(v); }
// 0x005586B0 <- getLinkedChild
static int __fastcall TRIBE_Building_Object_getLinkedChild_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int childNumber)
{ return  this_->TRIBE_Building_Object::getLinkedChild(childNumber); }
// 0x00559DF0 <- new_sprite
static void __fastcall TRIBE_Building_Object_new_sprite_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Sprite* nsprite)
{  this_->TRIBE_Building_Object::new_sprite(nsprite); }
// 0x00554410 <- take_building_attribute_from_owner
static void __fastcall TRIBE_Building_Object_take_building_attribute_from_owner_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::take_building_attribute_from_owner(); }
// 0x00557270 <- add_to_production_queue
static void __fastcall TRIBE_Building_Object_add_to_production_queue_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, __int16 master_id, __int16 unit_count)
{  this_->TRIBE_Building_Object::add_to_production_queue(master_id, unit_count); }
// 0x00557440 <- remove_from_production_queue
static void __fastcall TRIBE_Building_Object_remove_from_production_queue_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, __int16 master_id, __int16 unit_count)
{  this_->TRIBE_Building_Object::remove_from_production_queue(master_id, unit_count); }
// 0x005575A0 <- remove_from_production_queue2
static void __fastcall TRIBE_Building_Object_remove_from_production_queue2_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int position)
{  this_->TRIBE_Building_Object::remove_from_production_queue2(position); }
// 0x005576E0 <- unit_in_production_queue
static __int16 __fastcall TRIBE_Building_Object_unit_in_production_queue_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int position)
{ return  this_->TRIBE_Building_Object::unit_in_production_queue(position); }
// 0x00557740 <- advance_production_queue
static void __fastcall TRIBE_Building_Object_advance_production_queue_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::advance_production_queue(); }
// 0x005577F0 <- empty_production_queue
static void __fastcall TRIBE_Building_Object_empty_production_queue_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::empty_production_queue(); }
// 0x005578C0 <- update_production_queue
static void __fastcall TRIBE_Building_Object_update_production_queue_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::update_production_queue(); }
// 0x00557B20 <- production_queue_status
static int __fastcall TRIBE_Building_Object_production_queue_status_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, __int16* master_id, __int16* progress)
{ return  this_->TRIBE_Building_Object::production_queue_status(master_id, progress); }
// 0x00557040 <- teleport
static double __fastcall TRIBE_Building_Object_teleport_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, float x, float y, float z)
{ return  this_->TRIBE_Building_Object::teleport(x, y, z); }
// 0x00556270 <- cancel_build
static void __fastcall TRIBE_Building_Object_cancel_build_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::cancel_build(); }
// 0x00555F80 <- check
static int __fastcall TRIBE_Building_Object_check_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TRIBE_Building_Object** checks)
{ return  this_->TRIBE_Building_Object::check(checks); }
// 0x00556C30 <- unload_object
static int __fastcall TRIBE_Building_Object_unload_object_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Static_Object *unit, float x, float y)
{ return  this_->TRIBE_Building_Object::unload_object(unit, x, y); }
// 0x00556820 <- damage
static void __fastcall TRIBE_Building_Object_damage_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int weapon_num, RGE_Armor_Weapon_Info *damage, float attack_modifier, RGE_Player *attacking_player, RGE_Static_Object *attacking_object, int first_call)
{  this_->TRIBE_Building_Object::damage(weapon_num, damage, attack_modifier, attacking_player, attacking_object, first_call); }
// 0x005559E0 <- save
static void __fastcall TRIBE_Building_Object_save_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int outfile)
{  this_->TRIBE_Building_Object::save(outfile); }
// 0x00555C90 <- change_ownership
static void __fastcall TRIBE_Building_Object_change_ownership_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Player *new_owner)
{  this_->TRIBE_Building_Object::change_ownership(new_owner); }
// 0x00553C40 <- setup
static int __fastcall TRIBE_Building_Object_setup_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TRIBE_Master_Building_Object *tobj, RGE_Player *obj_owner, float x, float y, float z)
{ return  this_->TRIBE_Building_Object::setup(tobj, obj_owner, x, y, z); }
// 0x00554090 <- setup_read
static int __fastcall TRIBE_Building_Object_setup_read_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int infile, RGE_Game_World *gworld)
{ return  this_->TRIBE_Building_Object::setup_read(infile, gworld); }
// 0x00557F60 <- draw
static void __fastcall TRIBE_Building_Object_draw_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TDrawArea *render_area, __int16 x, __int16 y, RGE_Color_Table *draw_color)
{  this_->TRIBE_Building_Object::draw(render_area, x, y, draw_color); }
// 0x00558000 <- shadow_draw
static void __fastcall TRIBE_Building_Object_shadow_draw_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TDrawArea *render_area, __int16 x, __int16 y, unsigned __int8 flag)
{  this_->TRIBE_Building_Object::shadow_draw(render_area, x, y, flag); }
// 0x00558080 <- normal_draw
static void __fastcall TRIBE_Building_Object_normal_draw_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, TDrawArea *render_area, __int16 x, __int16 y)
{  this_->TRIBE_Building_Object::normal_draw(render_area, x, y); }
// 0x005566E0 <- get_construction_progress
static __int16 __fastcall TRIBE_Building_Object_get_construction_progress_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::get_construction_progress(); }
// 0x005567D0 <- rotate
static void __fastcall TRIBE_Building_Object_rotate_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int amount)
{  this_->TRIBE_Building_Object::rotate(amount); }
// 0x005586E0 <- set_being_worked_on
static void __fastcall TRIBE_Building_Object_set_being_worked_on_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Action_Object *work_obj, __int16 action_type, unsigned __int8 attack_flag)
{  this_->TRIBE_Building_Object::set_being_worked_on(work_obj, action_type, attack_flag); }
// 0x00559D90 <- set_semi_asleep
static void __fastcall TRIBE_Building_Object_set_semi_asleep_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, unsigned __int8 val)
{  this_->TRIBE_Building_Object::set_semi_asleep(val); }
// 0x00557F00 <- stop
static void __fastcall TRIBE_Building_Object_stop_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::stop(); }
// 0x00555980 <- unexplore_terrain
static void __fastcall TRIBE_Building_Object_unexplore_terrain_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Player *whos, unsigned __int8 explore_type, int Override_LOS, int Square)
{  this_->TRIBE_Building_Object::unexplore_terrain(whos, explore_type, Override_LOS, Square); }
// 0x00557BA0 <- calc_attack_modifier
static double __fastcall TRIBE_Building_Object_calc_attack_modifier_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Static_Object *target)
{ return  this_->TRIBE_Building_Object::calc_attack_modifier(target); }
// 0x00555910 <- explore_terrain
static int __fastcall TRIBE_Building_Object_explore_terrain_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Player *whos, unsigned __int8 explore_type, int Override_LOS, int Square)
{ return  this_->TRIBE_Building_Object::explore_terrain(whos, explore_type, Override_LOS, Square); }
// 0x00556B30 <- add_obj
static void __fastcall TRIBE_Building_Object_add_obj_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Static_Object *obj)
{  this_->TRIBE_Building_Object::add_obj(obj); }
// 0x00556BB0 <- remove_obj
static void __fastcall TRIBE_Building_Object_remove_obj_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Static_Object *obj)
{  this_->TRIBE_Building_Object::remove_obj(obj); }
// 0x00556E80 <- notify_of_relation
static void __fastcall TRIBE_Building_Object_notify_of_relation_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int player_id, unsigned __int8 relation)
{  this_->TRIBE_Building_Object::notify_of_relation(player_id, relation); }
// 0x00554570 <- heal2
static unsigned __int8 __fastcall TRIBE_Building_Object_heal2_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, float healing)
{ return  this_->TRIBE_Building_Object::heal2(healing); }
// 0x005545F0 <- heal_other
static unsigned __int8 __fastcall TRIBE_Building_Object_heal_other_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, float healing, RGE_Player *payor, int first_call)
{ return  this_->TRIBE_Building_Object::heal_other(healing, payor, first_call); }
// 0x00554ED0 <- rehook
static void __fastcall TRIBE_Building_Object_rehook_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::rehook(); }
// 0x00554F70 <- gbg_is_regenerating_bldg
static unsigned __int8 __fastcall TRIBE_Building_Object_gbg_is_regenerating_bldg_trampoline(
    TRIBE_Building_Object* this_)
{ return  this_->TRIBE_Building_Object::gbg_is_regenerating_bldg(); }
// 0x005563E0 <- solidifyBuildingBeingConstructed
static void __fastcall TRIBE_Building_Object_solidifyBuildingBeingConstructed_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::solidifyBuildingBeingConstructed(); }
// 0x00556600 <- work_status
static int __fastcall TRIBE_Building_Object_work_status_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, __int16 *work_type, __int16 *work_target, __int16 *progress, char *name, __int16 name_size)
{ return  this_->TRIBE_Building_Object::work_status(work_type, work_target, progress, name, name_size); }
// 0x00556730 <- copy_obj
static void __fastcall TRIBE_Building_Object_copy_obj_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Master_Static_Object *source)
{  this_->TRIBE_Building_Object::copy_obj(source); }
// 0x005571C0 <- research_tech
static unsigned __int8 __fastcall TRIBE_Building_Object_research_tech_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int tech_id, int unique_id)
{ return  this_->TRIBE_Building_Object::research_tech(tech_id, unique_id); }
// 0x00558730 <- getTradeAmount
static double __fastcall TRIBE_Building_Object_getTradeAmount_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, float pickupX, float pickupY, float workRate, float speed)
{ return  this_->TRIBE_Building_Object::getTradeAmount(pickupX, pickupY, workRate, speed); }
// 0x00557C10 <- change_terrain
static void __fastcall TRIBE_Building_Object_change_terrain_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, unsigned __int8 terrain_type)
{  this_->TRIBE_Building_Object::change_terrain(terrain_type); }
// 0x00556160 <- connect
static void __fastcall TRIBE_Building_Object_connect_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int others_connect)
{  this_->TRIBE_Building_Object::connect(others_connect); }
// 0x00555030 <- gbg_do_regenerate
static void __fastcall TRIBE_Building_Object_gbg_do_regenerate_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::gbg_do_regenerate(); }
// 0x00559C60 <- find_unload_position
static unsigned __int8 __fastcall TRIBE_Building_Object_find_unload_position_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Master_Static_Object *unload_master, float test_pt_x, float test_pt_y, float object_radius_x, float object_radius_y, int *num_objects_on_tile, float *unload_x, float *unload_y)
{ return  this_->TRIBE_Building_Object::find_unload_position(unload_master, test_pt_x, test_pt_y, object_radius_x, object_radius_y, num_objects_on_tile, unload_x, unload_y); }
// 0x005564C0 <- build
static unsigned __int8 __fastcall TRIBE_Building_Object_build_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, float build_amount)
{ return  this_->TRIBE_Building_Object::build(build_amount); }
// 0x00556F00 <- spawn_death_obj
static RGE_Static_Object * __fastcall TRIBE_Building_Object_spawn_death_obj_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Building_Object::spawn_death_obj(); }
// 0x00557CF0 <- set_terrain
static void __fastcall TRIBE_Building_Object_set_terrain_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, unsigned __int8 terrain_type)
{  this_->TRIBE_Building_Object::set_terrain(terrain_type); }
// 0x00558100 <- cancel_desolid_buildings_under_building
static void __fastcall TRIBE_Building_Object_cancel_desolid_buildings_under_building_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::cancel_desolid_buildings_under_building(); }
// 0x00554710 <- set_object_state
static void __fastcall TRIBE_Building_Object_set_object_state_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, char new_object_state)
{  this_->TRIBE_Building_Object::set_object_state(new_object_state); }
// 0x00555130 <- update
static unsigned __int8 __fastcall TRIBE_Building_Object_update_trampoline(
    TRIBE_Building_Object* this_)
{ return  this_->TRIBE_Building_Object::update(); }
// 0x00558520 <- findUnitsUnderGate
static void __fastcall TRIBE_Building_Object_findUnitsUnderGate_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, int *units, int *numberUnits, int maxNumberUnits, int *numberAlliedUnits)
{  this_->TRIBE_Building_Object::findUnitsUnderGate(units, numberUnits, maxNumberUnits, numberAlliedUnits); }
// 0x00558390 <- updateGate
static void __fastcall TRIBE_Building_Object_updateGate_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy)
{  this_->TRIBE_Building_Object::updateGate(); }
// 0x00558810 <- get_unload_position
static unsigned __int8 __fastcall TRIBE_Building_Object_get_unload_position_trampoline(
    TRIBE_Building_Object* this_, DWORD dummy, RGE_Master_Static_Object *unload_master, float *unload_x, float *unload_y)
{ return  this_->TRIBE_Building_Object::get_unload_position(unload_master, unload_x, unload_y); }

// ============ THE INSTALLER (the same 76 addresses; the trampoline targets) ============
void install_TRIBE_Building_Object()
{
    setHook((void*)0x005531A0, TRIBE_Building_Object_TRIBE_Building_Object_trampoline);
    setHook((void*)0x005533F0, TRIBE_Building_Object_scalar_deleting_destructor_trampoline);
    setHook((void*)0x00553410, TRIBE_Building_Object_TRIBE_Building_Object2_trampoline);
    setHook((void*)0x00553640, TRIBE_Building_Object_TRIBE_Building_Object3_trampoline);
    setHook((void*)0x00553830, TRIBE_Building_Object_destructor_trampoline);
    setHook((void*)0x00553AA0, TRIBE_Building_Object_recycle_out_of_game_trampoline);
    setHook((void*)0x00553150, TRIBE_Building_Object_is_powered_trampoline);
    setHook((void*)0x00553180, TRIBE_Building_Object_do_i_care_about_power_trampoline);
    setHook((void*)0x005533E0, TRIBE_Building_Object_getGateLocked_trampoline);
    setHook((void*)0x005544B0, TRIBE_Building_Object_give_building_attribute_to_owner_trampoline);
    setHook((void*)0x00554510, TRIBE_Building_Object_destroy_obj_trampoline);
    setHook((void*)0x00555F40, TRIBE_Building_Object_modify_trampoline);
    setHook((void*)0x00555F70, TRIBE_Building_Object_transform_trampoline);
    setHook((void*)0x00556250, TRIBE_Building_Object_cancel_object_trampoline);
    setHook((void*)0x005567C0, TRIBE_Building_Object_set_angle_trampoline);
    setHook((void*)0x00557ED0, TRIBE_Building_Object_extra_arrow_count_trampoline);
    setHook((void*)0x005582A0, TRIBE_Building_Object_garrisoned_count_trampoline);
    setHook((void*)0x005582C0, TRIBE_Building_Object_have_action_trampoline);
    setHook((void*)0x005582F0, TRIBE_Building_Object_isGateOpenable_trampoline);
    setHook((void*)0x00558360, TRIBE_Building_Object_setGateLocked_trampoline);
    setHook((void*)0x005586B0, TRIBE_Building_Object_getLinkedChild_trampoline);
    setHook((void*)0x00559DF0, TRIBE_Building_Object_new_sprite_trampoline);
    setHook((void*)0x00554410, TRIBE_Building_Object_take_building_attribute_from_owner_trampoline);
    setHook((void*)0x00557270, TRIBE_Building_Object_add_to_production_queue_trampoline);
    setHook((void*)0x00557440, TRIBE_Building_Object_remove_from_production_queue_trampoline);
    setHook((void*)0x005575A0, TRIBE_Building_Object_remove_from_production_queue2_trampoline);
    setHook((void*)0x005576E0, TRIBE_Building_Object_unit_in_production_queue_trampoline);
    setHook((void*)0x00557740, TRIBE_Building_Object_advance_production_queue_trampoline);
    setHook((void*)0x005577F0, TRIBE_Building_Object_empty_production_queue_trampoline);
    setHook((void*)0x005578C0, TRIBE_Building_Object_update_production_queue_trampoline);
    setHook((void*)0x00557B20, TRIBE_Building_Object_production_queue_status_trampoline);
    setHook((void*)0x00557040, TRIBE_Building_Object_teleport_trampoline);
    setHook((void*)0x00556270, TRIBE_Building_Object_cancel_build_trampoline);
    setHook((void*)0x00555F80, TRIBE_Building_Object_check_trampoline);
    setHook((void*)0x00556C30, TRIBE_Building_Object_unload_object_trampoline);
    setHook((void*)0x00556820, TRIBE_Building_Object_damage_trampoline);
    setHook((void*)0x005559E0, TRIBE_Building_Object_save_trampoline);
    setHook((void*)0x00555C90, TRIBE_Building_Object_change_ownership_trampoline);
    setHook((void*)0x00553C40, TRIBE_Building_Object_setup_trampoline);
    setHook((void*)0x00554090, TRIBE_Building_Object_setup_read_trampoline);
    setHook((void*)0x00557F60, TRIBE_Building_Object_draw_trampoline);
    setHook((void*)0x00558000, TRIBE_Building_Object_shadow_draw_trampoline);
    setHook((void*)0x00558080, TRIBE_Building_Object_normal_draw_trampoline);
    setHook((void*)0x005566E0, TRIBE_Building_Object_get_construction_progress_trampoline);
    setHook((void*)0x005567D0, TRIBE_Building_Object_rotate_trampoline);
    setHook((void*)0x005586E0, TRIBE_Building_Object_set_being_worked_on_trampoline);
    setHook((void*)0x00559D90, TRIBE_Building_Object_set_semi_asleep_trampoline);
    setHook((void*)0x00557F00, TRIBE_Building_Object_stop_trampoline);
    setHook((void*)0x00555980, TRIBE_Building_Object_unexplore_terrain_trampoline);
    setHook((void*)0x00557BA0, TRIBE_Building_Object_calc_attack_modifier_trampoline);
    setHook((void*)0x00555910, TRIBE_Building_Object_explore_terrain_trampoline);
    setHook((void*)0x00556B30, TRIBE_Building_Object_add_obj_trampoline);
    setHook((void*)0x00556BB0, TRIBE_Building_Object_remove_obj_trampoline);
    setHook((void*)0x00556E80, TRIBE_Building_Object_notify_of_relation_trampoline);
    setHook((void*)0x00554570, TRIBE_Building_Object_heal2_trampoline);
    setHook((void*)0x005545F0, TRIBE_Building_Object_heal_other_trampoline);
    setHook((void*)0x00554ED0, TRIBE_Building_Object_rehook_trampoline);
    setHook((void*)0x00554F70, TRIBE_Building_Object_gbg_is_regenerating_bldg_trampoline);
    setHook((void*)0x005563E0, TRIBE_Building_Object_solidifyBuildingBeingConstructed_trampoline);
    setHook((void*)0x00556600, TRIBE_Building_Object_work_status_trampoline);
    setHook((void*)0x00556730, TRIBE_Building_Object_copy_obj_trampoline);
    setHook((void*)0x005571C0, TRIBE_Building_Object_research_tech_trampoline);
    setHook((void*)0x00558730, TRIBE_Building_Object_getTradeAmount_trampoline);
    setHook((void*)0x00557C10, TRIBE_Building_Object_change_terrain_trampoline);
    setHook((void*)0x00556160, TRIBE_Building_Object_connect_trampoline);
    setHook((void*)0x00555030, TRIBE_Building_Object_gbg_do_regenerate_trampoline);
    setHook((void*)0x00559C60, TRIBE_Building_Object_find_unload_position_trampoline);
    setHook((void*)0x005564C0, TRIBE_Building_Object_build_trampoline);
    setHook((void*)0x00556F00, TRIBE_Building_Object_spawn_death_obj_trampoline);
    setHook((void*)0x00557CF0, TRIBE_Building_Object_set_terrain_trampoline);
    setHook((void*)0x00558100, TRIBE_Building_Object_cancel_desolid_buildings_under_building_trampoline);
    setHook((void*)0x00554710, TRIBE_Building_Object_set_object_state_trampoline);
    setHook((void*)0x00555130, TRIBE_Building_Object_update_trampoline);
    setHook((void*)0x00558520, TRIBE_Building_Object_findUnitsUnderGate_trampoline);
    setHook((void*)0x00558390, TRIBE_Building_Object_updateGate_trampoline);
    setHook((void*)0x00558810, TRIBE_Building_Object_get_unload_position_trampoline);
}
#pragma float_control(pop)                     // the file-wide precise bracket end