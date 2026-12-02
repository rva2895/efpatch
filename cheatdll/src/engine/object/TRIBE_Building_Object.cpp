#include "stdafx.h"
#include "RGE_Action_Types.h"           // the RGE_ACTION_TYPE registry (the production-queue type gates)

// .rdata vftable of TRIBE_Building_Object (lst :994974)
static TRIBE_Building_ObjectVtbl* const rge_tribe_building_object_vftable =
    (TRIBE_Building_ObjectVtbl*)0x00663110;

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
TRIBE_Building_Object* __fastcall TRIBE_Building_Object__TRIBE_Building_Object_new(
    TRIBE_Building_Object* this_, DWORD dummy,
    TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner,
    float x, float y, float z, int uID, int do_setup)
{
    TRIBE_Building_Object* result = this_;
    __try
    {
        TRIBE_Combat_Object__TRIBE_Combat_Object(
            (TRIBE_Combat_Object*)this_, (TRIBE_Master_Combat_Object*)tobj, obj_owner, x, y, z, 0);
        this_->save_damage_percent = 0;                     // asm 0x5531E3 (byte @+0x1CC)
        this_->captured_unit_count = 0;                     // asm 0x5531E9 (byte @+0x1CD)
        this_->extra_actions = 0;                           // asm 0x5531EF (@+0x1D0)
        this_->research_actions = 0;                        // asm 0x5531F5 (@+0x1D4)
        this_->villager_count = 0;                          // asm 0x5531FB (@+0x1D8)
        this_->linked_owner = 0;                            // asm 0x553201 (@+0x1DC)
        this_->production_queue = 0;                        // asm 0x553207 (@+0x1F4)
        this_->production_queue_size = 0;                   // asm 0x55320D (WORD @+0x1F8)
        this_->production_queue_count = 0;                  // asm 0x55321C (WORD @+0x1FA)
        this_->production_queue_total_units = 0;            // asm 0x553223 (WORD @+0x1FC)
        this_->production_queue_enabled = 1;                // asm 0x553227-0x55322A (byte @+0x1FE)
        this_->production_queue_actions = 0;                // asm 0x553230 (@+0x200)
        this_->production_queue_change_flag = 0;            // asm 0x553236 (byte @+0x204)
        this_->production_queue_auto_paused = 0;            // asm 0x55323C (byte @+0x205)
        this_->production_queue_need_attr = -1;             // asm 0x553242 (WORD @+0x206)
        this_->relic_count = 0;                             // asm 0x553249 (@+0x208)
        this_->specific_relic_count = 0;                    // asm 0x55324F (@+0x20C)
        this_->raider_transform_count = 0;                  // asm 0x553255 (@+0x210)
        this_->wonder_node = 0;                             // asm 0x5532B5-region (@+0x22C)
        this_->default_frame = 0;                           // asm 0x553261 (byte @+0x234)
        this_->desolid_flag = 0;                            // asm 0x553267 (byte @+0x235)
        this_->pending_order = 0;                           // asm 0x55326D (@+0x238)
        this_->snow_flag = 0;                               // asm 0x553273 (byte @+0x23C)
        this_->mEndpoint1.x = 0.0f;                         // asm 0x553279 (@+0x240)
        this_->mEndpoint1.y = 0.0f;                         // asm 0x55327F (@+0x244)
        this_->mEndpoint1.z = 0.0f;                         // asm 0x553285 (@+0x248)
        this_->mEndpoint2.x = 0.0f;                         // asm 0x55328B (@+0x24C)
        this_->mEndpoint2.y = 0.0f;                         // asm 0x553291 (@+0x250)
        this_->mEndpoint2.z = 0.0f;                         // asm 0x553297 (@+0x254)
        this_->mGateLocked = 0;                             // asm 0x5532A9 (@+0x258)
        this_->mCloseTimer = 0.0f;                          // asm 0x5532AF (@+0x260)
        this_->building_terrain_type = 0xFF;                // asm 0x5532B5 (byte @+0x264; the -1 store)
        this_->semi_asleep = 0;                             // asm 0x5532BC (byte @+0x265)
        this_->unique_build_id = uID;                       // asm 0x5532C2 (@+0x268; ctor2 stores -1, ctor3 none)
        this_->DoppleInstalled = 0;                         // asm 0x5532C8-region (@+0x270)
        this_->vfptr = rge_tribe_building_object_vftable;   // asm 0x5532CE (after the field block)
        for (size_t i = 0; i < _countof(this_->linked_child); ++i)   // asm 0x5532D4-0x5532EA (@+0x1E0..0x1EC)
            this_->linked_child[i] = 0;
        this_->gather_point_target = -1;                    // asm 0x5532F0 (@+0x224)
        this_->gather_point_target_master = -1;             // asm 0x5532F6 (WORD @+0x228)
        this_->gather_point_exists = 0;                     // asm 0x553303 (@+0x214)
        this_->gather_point_x = 0;                          // asm 0x553318 (@+0x218)
        this_->gather_point_y = 0;                          // asm 0x55330F (@+0x21C)
        this_->gather_point_z = 0;                          // asm 0x553309 (@+0x220)
        if (do_setup != 0)
            TRIBE_Building_Object__setup(this_, tobj, obj_owner, x, y, z);   // asm 0x553330 (:3915)
        if (this_->master_obj->id == 276)                   // asm 0x553335-0x55333E (word @+0x18; 276 = Monument)
            RGE_Action_Object__set_task((RGE_Action_Object*)this_,
                this_->master_obj->default_task);           // asm 0x553338-0x55334A (:139; default_task @+0x108)
        TRIBE_Master_Building_Object* master = this_->master_obj;
        __int16 object_group = master->object_group;        // asm 0x55334F-0x553352 (word @+0x1E)
        if (object_group != 34 && object_group != 36        // asm 0x553356-0x553360 (0x22 Undeployed Cannon /
            && this_->desolid_flag == 0                     // 0x24 Cannon; asm jz skip both)
            && (master->object_flags & 4) == 0              // asm 0x55336A-0x553371 (byte @+0xAC, bit 4)
            && (this_->linked_owner == 0 || object_group == 8))   // asm 0x553373-0x55337F (@+0x1DC; 8 = Gate)
        {
            // MAP_SIZE: mapsize.cpp:1749 re-points the tile-table disp32
            // (0x553396) at mapptr when setMapSizeHooks runs. NOT baked
            // (owner-directed MAP_SIZE rule): the replacement keeps the
            // original's unified_map_offsets base - under the big-map mod
            // the dopple tile intentionally diverges from the patched
            // original.
            this_->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(
                this_->owner->doppleganger_creator,         // asm 0x55339D-0x5533A2 (@+0x90)
                (RGE_Static_Object*)this_,
                (unsigned int*)((int)unified_map_offsets[(int)this_->world_y]   // MAP_SIZE - asm 0x553381-0x55339A:
                    + 4 * (int)this_->world_x));            // ftol(world_y @0x4C) row, + ftol(world_x @0x48)*4
        }
        result = this_;
    }
    __except (TRIBE_Combat_Object__destructor((TRIBE_Combat_Object*)this_), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x6448F0
    {
    }
    return result;
}

// Replacement for TRIBE_Building_Object::scalar_deleting_destructor.
// Original: @ 0x005533F0 (idb_functions.h:3910). Range [0x5533F0,
// 0x55340B) (lst :566469/:566487, retn 4), void* result. ABI:
// __thiscall. Virtual: vftable slot 0 (lst :566470). Body: the Building
// destructor (IN BATCH - the direct call routes into
// TRIBE_Building_Object__destructor_new per the hook-routing ruling),
// then flags & 1 -> operator_delete, return this. No SEH.
void* __fastcall TRIBE_Building_Object__scalar_deleting_destructor_new(
    TRIBE_Building_Object* this_, DWORD dummy, unsigned int flags)
{
    TRIBE_Building_Object__destructor(this_);
    if (flags & 1)
        operator_delete_internal(this_);
    return this_;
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
TRIBE_Building_Object* __fastcall TRIBE_Building_Object__TRIBE_Building_Object2_new(
    TRIBE_Building_Object* this_, DWORD dummy,
    TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner,
    float x, float y, float z, int do_setup)
{
    TRIBE_Building_Object* result = this_;
    __try
    {
        TRIBE_Combat_Object__TRIBE_Combat_Object(
            (TRIBE_Combat_Object*)this_, (TRIBE_Master_Combat_Object*)tobj, obj_owner, x, y, z, 0);
        this_->save_damage_percent = 0;                     // asm 0x553453
        this_->captured_unit_count = 0;                     // asm 0x553459
        this_->extra_actions = 0;                           // asm 0x55345F
        this_->research_actions = 0;                        // asm 0x553465
        this_->villager_count = 0;                          // asm 0x55346B
        this_->linked_owner = 0;                            // asm 0x553471
        this_->production_queue = 0;                        // asm 0x553477
        this_->production_queue_size = 0;                   // asm 0x55347D (WORD)
        this_->production_queue_count = 0;                  // asm 0x55348C (WORD)
        this_->production_queue_total_units = 0;            // asm 0x55348C-0x553493 (WORD)
        this_->production_queue_enabled = 1;                // asm 0x55349A
        this_->production_queue_actions = 0;                // asm 0x5534A0
        this_->production_queue_change_flag = 0;            // asm 0x5534A6
        this_->production_queue_auto_paused = 0;            // asm 0x5534AC
        this_->production_queue_need_attr = -1;             // asm 0x5534B2 (WORD)
        this_->relic_count = 0;                             // asm 0x5534B9
        this_->specific_relic_count = 0;                    // asm 0x5534BF
        this_->raider_transform_count = 0;                  // asm 0x5534C5
        this_->wonder_node = 0;                             // asm 0x5534CB-region
        this_->default_frame = 0;                           // asm 0x5534D1
        this_->desolid_flag = 0;                            // asm 0x5534D7
        this_->pending_order = 0;                           // asm 0x5534DD
        this_->snow_flag = 0;                               // asm 0x5534E3
        this_->mEndpoint1.x = 0.0f;                         // asm 0x5534E9-0x5534F5
        this_->mEndpoint1.y = 0.0f;
        this_->mEndpoint1.z = 0.0f;
        this_->mEndpoint2.x = 0.0f;
        this_->mEndpoint2.y = 0.0f;
        this_->mEndpoint2.z = 0.0f;
        this_->mGateLocked = 0;                             // asm 0x553515
        this_->mCloseTimer = 0.0f;                          // asm 0x55351B
        this_->building_terrain_type = 0xFF;                // asm 0x553521
        this_->semi_asleep = 0;                             // asm 0x553528
        this_->unique_build_id = -1;                        // asm 0x55352E (eax from or eax, -1)
        this_->DoppleInstalled = 0;                         // asm 0x553534-region
        this_->vfptr = rge_tribe_building_object_vftable;   // asm 0x55353A
        for (size_t i = 0; i < _countof(this_->linked_child); ++i)   // asm 0x553540-0x553556
            this_->linked_child[i] = 0;
        this_->gather_point_target = -1;                    // asm 0x55355C
        this_->gather_point_target_master = -1;             // asm 0x553562 (WORD)
        this_->gather_point_exists = 0;                     // asm 0x553587-region (@+0x214)
        this_->gather_point_x = 0;                          // asm 0x553575-region (@+0x218)
        this_->gather_point_y = 0;                          // asm 0x55357B-region (@+0x21C)
        this_->gather_point_z = 0;                          // asm 0x553581-region (@+0x220)
        if (do_setup != 0)
            TRIBE_Building_Object__setup(this_, tobj, obj_owner, x, y, z);   // asm 0x55359C (:3915)
        if (this_->master_obj->id == 276)                   // asm 0x5535A1-0x5535AA (Monument)
            RGE_Action_Object__set_task((RGE_Action_Object*)this_,
                this_->master_obj->default_task);           // asm 0x5535AC-0x5535B6 (:139)
        TRIBE_Master_Building_Object* master = this_->master_obj;
        __int16 object_group = master->object_group;        // asm 0x5535BB-0x5535BE
        if (object_group != 34 && object_group != 36        // asm 0x5535C2-0x5535CC
            && this_->desolid_flag == 0                     // asm 0x5535CE-0x5535D4
            && (master->object_flags & 4) == 0              // asm 0x5535D6-0x5535DD
            && (this_->linked_owner == 0 || object_group == 8))   // asm 0x5535DF-0x5535EB
        {
            // MAP_SIZE: mapsize.cpp:1750 re-points the tile-table disp32
            // (0x553602) at mapptr when setMapSizeHooks runs. NOT baked
            // (owner-directed MAP_SIZE rule): the replacement keeps the
            // original's unified_map_offsets base.
            this_->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(
                this_->owner->doppleganger_creator,         // asm 0x553609-0x55360E (@+0x90)
                (RGE_Static_Object*)this_,
                (unsigned int*)((int)unified_map_offsets[(int)this_->world_y]   // MAP_SIZE - asm 0x5535ED-0x553606
                    + 4 * (int)this_->world_x));
        }
        result = this_;
    }
    __except (TRIBE_Combat_Object__destructor((TRIBE_Combat_Object*)this_), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644910
    {
    }
    return result;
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
TRIBE_Building_Object* __fastcall TRIBE_Building_Object__TRIBE_Building_Object3_new(
    TRIBE_Building_Object* this_, DWORD dummy, int infile, RGE_Game_World* gworld, int do_setup)
{
    TRIBE_Building_Object* result = this_;
    __try
    {
        TRIBE_Combat_Object__TRIBE_Combat_Object3((TRIBE_Combat_Object*)this_, infile, gworld, 0);
        this_->save_damage_percent = 0;                     // asm 0x553672
        this_->captured_unit_count = 0;                     // asm 0x553678
        this_->extra_actions = 0;                           // asm 0x55367E
        this_->research_actions = 0;                        // asm 0x553684
        this_->villager_count = 0;                          // asm 0x55368A
        this_->linked_owner = 0;                            // asm 0x553690
        this_->production_queue = 0;                        // asm 0x553696
        this_->production_queue_size = 0;                   // asm 0x5536A4 (WORD)
        this_->production_queue_count = 0;                  // asm 0x5536AB (WORD)
        this_->production_queue_total_units = 0;            // asm 0x5536B2 (WORD)
        this_->production_queue_enabled = 1;                // asm 0x5536B9
        this_->production_queue_actions = 0;                // asm 0x5536BF
        this_->production_queue_change_flag = 0;            // asm 0x5536C5
        this_->production_queue_auto_paused = 0;            // asm 0x5536CB
        this_->production_queue_need_attr = -1;             // asm 0x5536D1 (WORD)
        this_->relic_count = 0;                             // asm 0x5536D8
        this_->specific_relic_count = 0;                    // asm 0x5536DE
        this_->raider_transform_count = 0;                  // asm 0x5536E4
        this_->wonder_node = 0;                             // asm 0x5536EA-region
        this_->default_frame = 0;                           // asm 0x5536F0
        this_->desolid_flag = 0;                            // asm 0x5536F6
        this_->pending_order = 0;                           // asm 0x5536FC
        this_->snow_flag = 0;                               // asm 0x553702
        this_->mEndpoint1.x = 0.0f;                         // asm 0x553708-0x553726
        this_->mEndpoint1.y = 0.0f;
        this_->mEndpoint1.z = 0.0f;
        this_->mEndpoint2.x = 0.0f;
        this_->mEndpoint2.y = 0.0f;
        this_->mEndpoint2.z = 0.0f;
        this_->mGateLocked = 0;                             // asm 0x553734
        this_->mCloseTimer = 0.0f;                          // asm 0x55373A
        this_->building_terrain_type = 0xFF;                // asm 0x553740
        this_->semi_asleep = 0;                             // asm 0x553747
        this_->DoppleInstalled = 0;                         // asm 0x55374D-region
        this_->vfptr = rge_tribe_building_object_vftable;   // asm 0x553753
        for (size_t i = 0; i < _countof(this_->linked_child); ++i)   // asm 0x553759-0x55376F
            this_->linked_child[i] = 0;
        this_->gather_point_target = -1;                    // asm 0x553775
        this_->gather_point_target_master = -1;             // asm 0x55377B (WORD)
        this_->gather_point_exists = 0;                     // asm 0x553788 (@+0x214)
        this_->gather_point_x = 0;                          // asm 0x55379A (@+0x218)
        this_->gather_point_y = 0;                          // asm 0x553794 (@+0x21C)
        this_->gather_point_z = 0;                          // asm 0x55378E (@+0x220)
        if (do_setup != 0)
            TRIBE_Building_Object__setup_read(this_, infile, gworld);   // asm 0x5537A6 (:3916)
        TRIBE_Master_Building_Object* master = this_->master_obj;
        __int16 object_group = master->object_group;        // asm 0x5537AB-0x5537AE
        if (object_group != 34 && object_group != 36        // asm 0x5537B2-0x5537BC
            && this_->desolid_flag == 0                     // asm 0x5537BE-0x5537C4
            && (master->object_flags & 4) == 0              // asm 0x5537C6-0x5537CD
            && (this_->linked_owner == 0 || object_group == 8))   // asm 0x5537CF-0x5537DB
        {
            // MAP_SIZE: mapsize.cpp:1751 re-points the tile-table disp32
            // (0x5537F2) at mapptr when setMapSizeHooks runs. NOT baked
            // (owner-directed MAP_SIZE rule): the replacement keeps the
            // original's unified_map_offsets base.
            this_->DoppleInstalled = RGE_Doppleganger_Creator__add_doppleganger_check(
                this_->owner->doppleganger_creator,         // asm 0x5537F6-0x553804 (@+0x90)
                (RGE_Static_Object*)this_,
                (unsigned int*)((int)unified_map_offsets[(int)this_->world_y]   // MAP_SIZE - asm 0x5537DD-0x5537FF
                    + 4 * (int)this_->world_x));
        }
        result = this_;
    }
    __except (TRIBE_Combat_Object__destructor((TRIBE_Combat_Object*)this_), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644930
    {
    }
    return result;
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
void __fastcall TRIBE_Building_Object__destructor_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    __try
    {
        this_->vfptr = rge_tribe_building_object_vftable;    // asm 0x553851
        RGE_Doppleganger_Creator__remove_doppleganger_check(
            this_->owner->doppleganger_creator,              // asm 0x553857-0x553861 (@+0x90)
            (RGE_Static_Object*)this_);
        if (this_->semi_asleep != 0)                         // asm 0x55386C-0x553874 (byte @+0x265)
        {
            RGE_Visible_Object_Updator__RemoveObject(        // :1125
                this_->owner->visible_object_updator,        // asm 0x553876-0x55387A (@+0x94)
                (RGE_Combat_Object*)this_);
            this_->semi_asleep = 0;                          // asm 0x553885
        }
        for (size_t i = 0; i < _countof(this_->linked_child); ++i)   // asm 0x55388B-0x5538A6
        {
            if (this_->linked_child[i] != 0)                 // asm 0x553896-0x55389A
                this_->linked_child[i]->linked_owner = 0;    // asm 0x55389C (child @+0x1DC)
        }
        if (this_->linked_owner != 0)                        // asm 0x5538A8-0x5538B0 (@+0x1DC)
        {
            size_t index = 0;                                // asm 0x5538B2-0x5538C5
            while (index < _countof(this_->linked_owner->linked_child)
                && this_->linked_owner->linked_child[index] != this_)
                ++index;
            if (index < _countof(this_->linked_owner->linked_child))
                this_->linked_owner->linked_child[index] = 0;   // asm 0x5538C9
        }
        if (this_->extra_actions != 0)                       // asm 0x5538D0-0x5538D8 (@+0x1D0)
        {
            this_->extra_actions->vfptr->__vecDelDtor(this_->extra_actions, 1);   // asm 0x5538DA-0x5538DE (slot 0)
            this_->extra_actions = 0;                        // asm 0x5538E0
        }
        if (this_->research_actions != 0)                    // asm 0x5538E6-0x5538EE (@+0x1D4)
        {
            this_->research_actions->vfptr->__vecDelDtor(this_->research_actions, 1);   // asm 0x5538F0-0x5538F4
            this_->research_actions = 0;                     // asm 0x5538F6
        }
        TRIBE_Building_Object__empty_production_queue(this_);   // asm 0x5538FE (:3957, unhooked)
        if (this_->production_queue_actions != 0)            // asm 0x553903-0x55390B (@+0x200)
        {
            this_->production_queue_actions->vfptr->__vecDelDtor(this_->production_queue_actions, 1);   // asm 0x55390D-0x553911
            this_->production_queue_actions = 0;             // asm 0x553913
        }
        if (this_->production_queue != 0)                    // asm 0x553919-0x553921 (@+0x1F4)
        {
            free_internal(this_->production_queue);          // asm 0x553924 call _free (CRT rule: game-heap pairing)
            this_->production_queue = 0;                     // asm 0x55392C
        }
        if (this_->wonder_node != 0)                         // asm 0x553932-0x553938 (@+0x22C)
        {
            RGE_Object_List* wonders = this_->owner->world->wonders;   // asm 0x55393A-0x55393D (world @+0x8C, wonders @+0x2C0)
            if (wonders != 0
                && RGE_Object_List__find_by_id(wonders, this_->id)   // asm 0x55394D-0x553956 (:2288, id @+0x10)
                    == (RGE_Static_Object*)this_)                // asm 0x553956-0x553958
                RGE_Object_List__remove_node(wonders, (RGE_Static_Object*)this_, 0);   // asm 0x55395A-0x55396B (:2287)
            this_->wonder_node = 0;                          // asm 0x553970-0x553938
        }
        __int16 master_id = this_->master_obj->id;           // asm 0x553976-0x553979 (word @+0x18)
        TRIBE_World* world = this_->owner->world;            // asm @+0x8C (game_state @+0x29, map @+0x34)
        int do_change = 0;
        if (master_id == 357)                                // asm 0x55397D (0x165 = Depleted Farm)
            do_change = (world->game_state == 0);            // asm 0x553947-0x553991 (byte @+0x29)
        else if (master_id == 50 && world->game_state == 0)  // asm 0x553993-0x5539A7 (0x32 = Farm)
        {
            unsigned __int8 terrain = RGE_Map__get_terrain(  // asm 0x5539A9-0x5539BE (:1994; map @+0x34)
                world->map, (int)this_->world_x, (int)this_->world_y);   // ftol; push order mapcol=x, maprow=y
            do_change = (terrain != 8 && terrain != 31
                && terrain != 228);                          // FARM_DEAD: baked from terrain_gen.cpp:271
                                                             // (onFarmDead3 hooked @0x5539C8 - extends the
                                                             // skip set with terrain 228); patch site retired
        }
        if (do_change != 0)
            TRIBE_Building_Object__change_terrain(this_, 27);// asm 0x5539D2-0x5539D6 (:3961, 0x1B)
        if (this_->mROOAlreadyCalled == 0 && this_->tile != 0 && this_->linked_owner == 0)   // asm 0x5539DB-0x5539F0
        {
            TRIBE_Master_Building_Object* master = this_->master_obj;   // asm 0x5539F2
            RGE_Map__clear_map_area_reference(               // :1954
                this_->owner->world->map,                    // asm 0x553A3F-0x553A47 (world @+0x8C, map @+0x34)
                (int)(this_->world_x - master->radius_x),    // asm 0x5539F6-0x5539FC (radius_x @+0x3C)
                (int)(this_->world_y - master->radius_y),    // asm 0x553A01-0x553A09 (radius_y @+0x40)
                (int)(master->radius_x + this_->world_x - 0.01f),   // asm 0x553A0E-0x553A1C (flt_654978 = float32 0.01)
                (int)(master->radius_y + this_->world_y - 0.01f));  // asm 0x553A21-0x553A31
        }
        if (this_->snow_flag == 1)                           // asm 0x553A50-0x553A57 (byte @+0x23C)
        {
            RGE_Active_Sprite_List__remove_sprite(           // :564
                this_->sprite_list,                          // asm 0x553A62 (@+0x24)
                this_->master_obj->snow_sprite);             // asm 0x553A59-0x553A5C (master @+0x1D0 = 464)
            this_->snow_flag = 0;                            // asm 0x553A6B
        }
        RGE_Combat_Object__destructor((RGE_Combat_Object*)this_);   // asm 0x553A7C - HOOKED, routes
    }
    __except (TRIBE_Combat_Object__destructor((TRIBE_Combat_Object*)this_), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644950
    {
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
void __fastcall TRIBE_Building_Object__recycle_out_of_game_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    if (this_->extra_actions != 0)                       // asm 0x553AA6-0x553AAE (@+0x1D0)
        RGE_Action_List__delete_list(this_->extra_actions);           // asm 0x553AB0 (:62)
    if (this_->research_actions != 0)                    // asm 0x553AB5-0x553ABD (@+0x1D4)
        RGE_Action_List__delete_list(this_->research_actions);        // asm 0x553ABF (:62)
    TRIBE_Building_Object__empty_production_queue(this_);             // asm 0x553AC6 (:3957, unhooked)
    if (this_->production_queue_actions != 0)            // asm 0x553ACB-0x553AD3 (@+0x200)
        RGE_Action_List__delete_list(this_->production_queue_actions);// asm 0x553AD5 (:62)
    if (this_->production_queue != 0)                    // asm 0x553ADA-0x553AE2 (@+0x1F4)
    {
        free_internal(this_->production_queue);          // asm 0x553AE5 (CRT rule: game-heap pairing)
        this_->production_queue = 0;                     // asm 0x553AED
        this_->production_queue_size = 0;                // asm 0x553AF3 (WORD @+0x1F8)
        this_->production_queue_count = 0;               // asm 0x553AFA (WORD @+0x1FA)
        this_->production_queue_total_units = 0;         // asm 0x553B01 (WORD @+0x1FC)
        this_->production_queue_enabled = 1;             // asm 0x553B08 (byte @+0x1FE)
        this_->production_queue_change_flag = 0;         // asm 0x553B0F (byte @+0x204)
        this_->production_queue_auto_paused = 0;         // asm 0x553B15 (byte @+0x205)
        this_->production_queue_need_attr = -1;          // asm 0x553B1B (WORD @+0x206)
    }
    if (this_->wonder_node != 0)                         // asm 0x553B24-0x553B2A (@+0x22C)
    {
        RGE_Object_List* wonders = this_->owner->world->wonders;   // asm 0x553B2C-0x553B2F
        if (wonders != 0
            && RGE_Object_List__find_by_id(wonders, this_->id)       // asm 0x553B3F-0x553B43 (:2288)
                == (RGE_Static_Object*)this_)                        // asm 0x553B48-0x553B4A
            RGE_Object_List__remove_node(wonders, (RGE_Static_Object*)this_, 0);   // asm 0x553B4C-0x553B5D (:2287)
        this_->wonder_node = 0;                          // asm 0x553B62-0x553B14
    }
    __int16 master_id = this_->master_obj->id;           // asm 0x553B68-0x553B6C (word @+0x18)
    TRIBE_World* world = this_->owner->world;            // asm @+0x8C
    int do_change = 0;
    if (master_id == 357)                                // asm 0x553B70 (Depleted Farm)
        do_change = (world->game_state == 0);            // asm 0x553B76-0x553B82 (byte @+0x29)
    else if (master_id == 50 && world->game_state == 0)  // asm 0x553B84-0x553B93 (Farm)
    {
        unsigned __int8 terrain = RGE_Map__get_terrain(  // asm 0x553B98-0x553BAD (:1994)
            world->map, (int)this_->world_x, (int)this_->world_y);
        do_change = (terrain != 8 && terrain != 31
            && terrain != 228);                          // FARM_DEAD: baked from terrain_gen.cpp:270
                                                         // (onFarmDead2 hooked @0x553BB7 - extends the
                                                         // skip set with terrain 228); patch site retired
    }
    if (do_change != 0)
        TRIBE_Building_Object__change_terrain(this_, 27);// asm 0x553BC1-0x553BC5 (:3961, 0x1B)
    this_->mEndpoint1.x = 0.0f;                          // asm 0x553BCA-0x553BE8 (@+0x240..0x254)
    this_->mEndpoint1.y = 0.0f;
    this_->mEndpoint1.z = 0.0f;
    this_->mEndpoint2.x = 0.0f;
    this_->mEndpoint2.y = 0.0f;
    this_->mEndpoint2.z = 0.0f;
    unsigned __int8 snow = this_->snow_flag;             // asm 0x553BEE (read BEFORE the resets, byte @+0x23C)
    this_->mGateLocked = 0;                              // asm 0x553BF4 (@+0x258)
    this_->mFirstUpdate = 1;                             // asm 0x553BFC (@+0x25C)
    this_->mCloseTimer = 0.0f;                           // asm 0x553C06 (@+0x260)
    this_->building_terrain_type = 0xFF;                 // asm 0x553C0C (@+0x264)
    if (snow == 1)                                       // asm 0x553BFA-0x553C14 (saved flags)
    {
        RGE_Active_Sprite_List__remove_sprite(           // :564
            this_->sprite_list,                          // asm 0x553C1F (@+0x24)
            this_->master_obj->snow_sprite);             // asm 0x553C16-0x553C19 (@+0x1D0)
        this_->snow_flag = 0;                            // asm 0x553C28
    }
    RGE_Action_Object__recycle_out_of_game((RGE_Action_Object*)this_);   // asm 0x553C30 (:122 - HOOKED, routes)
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
unsigned __int8 __fastcall TRIBE_Building_Object__is_powered_new(TRIBE_Building_Object* this_, DWORD dummy,
    unsigned __int8 flag)
{
    TRIBE_Building_Object* linked = this_->linked_owner;              // asm 0x553150 (mov eax,[ecx+1DCh] = 476)
    if (linked != 0)                                                   // asm 0x553156-0x553158 (test eax,eax; jz)
        return linked->vfptr->is_powered(linked, flag);                // asm 0x55315A-0x553166 (slot 21 = +0x54; the member's int flag = the promoted stack slot)
    return RGE_Static_Object__is_powered((RGE_Static_Object *)this_, flag);   // asm 0x553169-0x553173 (the base constant; ecx = this untouched)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::do_i_care_about_power. Original: @ 0x00553180
// [0x553180, 0x553191), u8 __thiscall (retn 0 - both exits are the tail
// forms), idb :3906. Slot 22 = +0x58.
// ----------------------------------------------------------------------------
unsigned __int8 __fastcall TRIBE_Building_Object__do_i_care_about_power_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    TRIBE_Building_Object* linked = this_->linked_owner;              // asm 0x553180
    if (linked != 0)                                                   // asm 0x553186-0x553188
        return linked->vfptr->do_i_care_about_power(linked);           // asm 0x55318A-0x55318E (slot 22 = +0x58; the TAIL dispatch, eax = the u8 result)
    return RGE_Static_Object__do_i_care_about_power((RGE_Static_Object *)this_);   // asm 0x553191 (the tail-jmp constant)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::getGateLocked. Original: @ 0x005533E0
// [0x5533E0, 0x5533E6), int __thiscall (retn 0), idb :3909.
// ----------------------------------------------------------------------------
int __fastcall TRIBE_Building_Object__getGateLocked_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    return this_->mGateLocked;                                         // asm 0x5533E0 (mov eax,[ecx+258h] = 600)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::give_building_attribute_to_owner. Original:
// @ 0x005544B0 [0x5544B0, 0x554505), void __thiscall (retn 0), idb :3918.
// The build-completion refund: for each of the three attribute slots, if the
// master flags the attribute mode >= 4 and the id is non-negative, bank the
// amount into the owner via the PLAYER vtbl slot 32 (add_attribute_num).
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__give_building_attribute_to_owner_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    TRIBE_Building_Object* this_local = this_;                         // asm 0x5544B5 (the ecx spill var_4)
    for (size_t i = 0; i < _countof(this_local->master_obj->attribute_flag); ++i)   // asm 0x5544C5-0x5544FE (edi; ebp = 122+2i; esi = 128+4i; until esi >= 140 - the declared [3] dimension)
    {
        TRIBE_Master_Building_Object* master = this_local->master_obj;   // asm 0x5544C5 (mov eax,[ecx+14h]; the per-iteration re-read)
        if (master->attribute_flag[i] < 4)                             // asm 0x5544C8 (cmp byte ptr [eax+edi+98h], 4; jb - u8 UNSIGNED)
            continue;                                                  // asm loc_5544F1
        __int16 attr_id = master->attribute_type_held[i];              // asm 0x5544D2 (mov dx,[eax+ebp]; the i16 @122+2i)
        if (attr_id < 0)                                               // asm 0x5544D6 (test dx,dx; jl - SIGNED)
            continue;
        TRIBE_Player* owner = this_local->owner;                       // asm 0x5544DB (mov ecx,[ecx+18h])
        float amount = master->attribute_amount_held[i];               // asm 0x5544DE (mov eax,[esi+eax]; the float dword @128+4i)
        owner->vfptr->add_attribute_num(owner, attr_id, amount, 0);    // asm 0x5544E1-0x5544E7 (slot 32 = +0x80, the TC10 map; the member: i16, float, u8)
        this_local = this_;                                            // asm 0x5544ED (the ecx restore)
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::destroy_obj. Original: @ 0x00554510
// [0x554510, 0x55456B), void __thiscall (retn 0), idb :3919.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__destroy_obj_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    if (this_->semi_asleep != 0)                                       // asm 0x554513-0x55451B (+0x265 = 613)
    {
        this_->semi_asleep = 0;                                        // asm 0x55451F
        RGE_Static_Object__set_sleep_flag((RGE_Static_Object *)this_, 0);   // asm 0x55451D-0x554526 (the flag pushed before the store - the scheduled order, value-identical)
        RGE_Visible_Object_Updator__RemoveObject(this_->owner->visible_object_updator,
            (RGE_Combat_Object *)this_);                               // asm 0x55452B-0x554535 (owner+0x94)
    }
    if (this_->object_state == 2)                                      // asm 0x55453A-0x55453E (+0x58 == 2)
        this_->vfptr->take_building_attribute_from_owner(this_);       // asm 0x554540-0x554544 (slot 256 = +0x400, the named dispatch; the vtbl has 258 slots)
    RGE_Action_Object__destroy_obj((RGE_Action_Object *)this_);        // asm 0x55454C (the base constant; ecx = this)
    RGE_Doppleganger_Creator__remove_doppleganger_check(this_->owner->doppleganger_creator,
        (RGE_Static_Object *)this_);                                   // asm 0x554551-0x55455B (owner+0x90)
    this_->DoppleInstalled = 0;                                        // asm 0x554560 (+0x270 = 624)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::modify. Original: @ 0x00555F40
// [0x555F40, 0x555F67), void __thiscall + 2 stack args (retn 8), idb :3931.
// flag 17 = the facet store; everything else delegates to the Combat base.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__modify_new(TRIBE_Building_Object* this_, DWORD dummy,
    float amount, unsigned __int8 flag)
{
    if (flag == 17)                                                    // asm 0x555F45-0x555F49 (cmp al,11h; jz)
        this_->facet = (unsigned __int8)(int)amount;                   // asm 0x555F5A-0x555F63 (fld; __ftol = float->int32; mov [esi+45h],al - the byte store; the .c's (__int64) = the known ftol rendering artifact)
    else
        TRIBE_Combat_Object__modify((TRIBE_Combat_Object *)this_, amount, flag);   // asm 0x555F4B-0x555F51 (the base constant - unowned, routes)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::transform. Original: @ 0x00555F70
// [0x555F70, 0x555F7A), void __thiscall + 1 stack arg (retn 4), idb :3932.
// The pure forwarder.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__transform_new(TRIBE_Building_Object* this_, DWORD dummy,
    RGE_Master_Static_Object* obj)
{
    TRIBE_Combat_Object__transform((TRIBE_Combat_Object *)this_, obj);   // asm 0x555F74-0x555F75 (ecx = this untouched)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::cancel_object. Original: @ 0x00556250
// [0x556250, 0x556260), void __thiscall (retn 0), idb :3935.
// Stashes the current build progress, flags the user release, and tails into
// cancel_build. Both percent fields = u8 (curr_damage_percent@68,
// save_damage_percent@460) - the 1-byte asm copy = the plain field copy.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__cancel_object_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    unsigned __int8 v = this_->curr_damage_percent;                    // asm 0x556250 (mov al,[ecx+44h] = 68)
    this_->user_released = 1;                                          // asm 0x556253 (+0x1BC = 444)
    this_->save_damage_percent = v;                                    // asm 0x55625A (+0x1CC = 460)
    TRIBE_Building_Object__cancel_build((TRIBE_Building_Object *)this_);   // asm 0x556260 (the tail-jmp constant; ecx = this)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::set_angle. Original: @ 0x005567C0
// [0x5567C0, 0x5567CF), void __thiscall (retn 0), idb :3936.
// Walls (group 6) never rotate; everything else takes the Moving ancestor.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__set_angle_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    if (this_->master_obj->object_group == 6)                          // asm 0x5567C0-0x5567C8 (cmp word ptr [eax+1Eh],6 - group 6 = WALL, the registry)
        return;                                                        // asm locret_5567CF
    RGE_Moving_Object__set_angle((RGE_Moving_Object *)this_);          // asm 0x5567CA (the ancestor constant)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::extra_arrow_count. Original: @ 0x00557ED0
// [0x557ED0, 0x557EF7), int __thiscall (retn 0), idb :3937.
// The UI's extra-arrows count: the volley progress minus one, clamped to the
// master's volley capacity. Caller: TRIBE_Panel_Object::draw (the .lst XREF).
// ----------------------------------------------------------------------------
int __fastcall TRIBE_Building_Object__extra_arrow_count_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    int fired = (int)this_->current_volley_fire_amount;                // asm 0x557ED3-0x557ED9 (fld [esi+1B0h] = 432; __ftol)
    TRIBE_Master_Building_Object* master = this_->master_obj;          // asm 0x557EDE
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
int __fastcall TRIBE_Building_Object__garrisoned_count_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    int n = TRIBE_Combat_Object__garrisoned_count((TRIBE_Combat_Object *)this_);   // asm 0x5582A3 (the base constant - unowned, routes)
    return n - this_->raider_transform_count;                          // asm 0x5582A8-0x5582AF (+0x210 = 528)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::have_action. Original: @ 0x0055582C0
// [0x5582C0, 0x5582E7), u8 __thiscall (retn 0), idb :3970.
// ----------------------------------------------------------------------------
unsigned __int8 __fastcall TRIBE_Building_Object__have_action_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    if (RGE_Action_List__have_action(this_->actions))                  // asm 0x5582C3-0x5582D0 (actions @+0x13C = 316)
        return 1;                                                      // asm 0x5582D2
    return (unsigned __int8)(RGE_Action_List__have_action(this_->production_queue_actions) != 0);   // asm 0x5582D6-0x5582E3 (+0x200 = 512; setnz)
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
int __fastcall TRIBE_Building_Object__isGateOpenable_new(TRIBE_Building_Object* this_, DWORD dummy, int playerID)
{
    TRIBE_Master_Building_Object* master = this_->master_obj;          // asm 0x5582F4
    if (master->object_group != 8)                                     // asm 0x5582F7-0x5582FC (group 8 = GATE, the registry)
        return 0;
    if (master->open_close_id == -1)                                   // asm 0x5582FE-0x558306 (i16 @+0x20E = 526; == 0xFFFF)
        return 0;
    if (this_->mGateLocked == 1)                                       // asm 0x558308-0x55830F (@+0x258 = 600)
        return 0;
    TRIBE_Player* owner = this_->owner;                                // asm 0x558311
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
void __fastcall TRIBE_Building_Object__setGateLocked_new(TRIBE_Building_Object* this_, DWORD dummy, int v)
{
    this_->mGateLocked = v;                                            // asm 0x558364-0x558367 (@+0x258 = 600)
    if (v == 1)                                                        // asm 0x558364 (cmp eax,1; jnz skips)
        this_->lastMoveTimeValue = (*base_game)->world->world_time;    // asm 0x55836F-0x55837D (base_game -> world @+0x420 -> world_time @+0x10, the TC10 map; this+0x124 = 292)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::getLinkedChild. Original: @ 0x005586B0
// [0x5586B0, 0x5586D1), int __thiscall + 1 stack arg (retn 4), idb :3975.
// ----------------------------------------------------------------------------
int __fastcall TRIBE_Building_Object__getLinkedChild_new(TRIBE_Building_Object* this_, DWORD dummy, int childNumber)
{
    if (childNumber < 0 || childNumber >= (int)_countof(this_->linked_child))   // asm 0x5586B4-0x5586BB (jl / cmp eax,4 / jge - the declared linked_child[4] dimension)
        return -1;                                                     // asm loc_5586CE (or eax,-1)
    TRIBE_Building_Object* child = this_->linked_child[childNumber];   // asm 0x5586BD (+0x1E0 = 480)
    if (child == 0)                                                    // asm 0x5586C6
        return -1;
    return child->id;                                                  // asm 0x5586C8 (mov eax,[eax+10h] - id @+0x10 = 16, the object id offset)
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::new_sprite. Original: @ 0x00559DF0
// [0x559DF0, 0x559DFA), void __thiscall + 1 stack arg (retn 4), idb :3981.
// The pure forwarder.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__new_sprite_new(TRIBE_Building_Object* this_, DWORD dummy, RGE_Sprite* nsprite)
{
    TRIBE_Combat_Object__new_sprite((TRIBE_Combat_Object *)this_, nsprite);   // asm 0x559DF4-0x559DF5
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
void __fastcall TRIBE_Building_Object__take_building_attribute_from_owner_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    for (size_t i = 0; i < _countof(this_->master_obj->attribute_flag); ++i)   // asm 0x554426-0x554468 (edi; ebp = 122+2i; esi = 128+4i; until esi >= 140 - the declared [3] dimension)
    {
        TRIBE_Master_Building_Object* master = this_->master_obj;              // asm 0x554426 (mov eax,[edi+14h]; the per-iteration re-read)
        if (master->attribute_flag[i] < 4 || master->attribute_flag[i] == 8)   // asm 0x554429-0x554431 (cmp byte ptr [eax+ebp+98h], 4; jb - u8 UNSIGNED; the == 8 arm = the storemode patch folded)
            continue;                                                          // asm loc_554457
        __int16 attr_id = master->attribute_type_held[i];                      // asm 0x554433-0x554437 (mov dx,[ecx+eax]; the i16 @122+2i)
        if (attr_id < 0)                                                       // asm 0x55443B-0x55443E (test dx,dx; jl - SIGNED)
            continue;
        TRIBE_Player* owner = this_->owner;                                    // asm 0x554440
        owner->vfptr->add_attribute_num(owner, attr_id,
            -master->attribute_amount_held[i], 0);                             // asm 0x554443-0x554451 (slot 32 = +0x80; the float @128+4i; fchs = the exact sign flip, the m32 store-round identity)
    }
    if (this_->attribute_type_held == 4)                                       // asm 0x55446E-0x554473 (the i16 @+0x5C = 92)
    {
        TRIBE_Player* owner = this_->owner;                                    // asm 0x554475
        owner->vfptr->add_attribute_num(owner, 4,
            -this_->attribute_amount_held, 0);                                 // asm 0x554478-0x554487 (the float @+0x54 = 84)
        this_->vfptr->set_attribute(this_, -1, 0);                             // asm 0x55448D-0x554495 (slot 62 = +0xF8)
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
void __fastcall TRIBE_Building_Object__add_to_production_queue_new(TRIBE_Building_Object* this_, DWORD dummy,
    __int16 master_id, __int16 unit_count)
{
    if (this_->production_queue_total_units >= 15)                     // asm 0x557276-0x557281 (cmp ax,0Fh; jl proceeds)
    {
        (*base_game)->vfptr->notification(*base_game, 132, this_->owner->id, master_id, 0, 0);   // asm 0x557283-0x5572A4 (the base_game slot 17 = +0x44; 132 = the queue-full)
        return;                                                        // asm 0x5572A7-0x5572AB
    }
    __int16 count = unit_count;                                        // asm 0x5572AE
    if (unit_count + this_->production_queue_total_units > 15)          // asm 0x5572B2-0x5572BD (the movsx pair; the SIGNED sum/jle)
        count = (__int16)(15 - this_->production_queue_total_units);    // asm 0x5572BF-0x5572C4 (edi = 0Fh - eax)
    __int16 paid = 0;
    int paid_ok = 0;
    while (1)                                                          // asm 0x5572D1-0x557315 (the pay-retry: the first attempt charges `count`, the failures decrement and retry)
    {
        if (TRIBE_Player__pay_obj_cost(this_->owner, master_id, (float)count, 1))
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
    TRIBE_Player* owner = this_->owner;                                // asm 0x55731E/0x55733A
    float queued_pop = TRIBE_Player__unit_pop_count(owner, master_id) * (float)count;   // asm 0x557321-0x55733D (unit_pop_count; fimul count - the integer operand at 53-bit; the double form = bit-identical)
    owner->vfptr->add_attribute_num(owner, 80, queued_pop, 0);         // asm 0x557340-0x557342 (slot 32 = +0x80; 80 = Queued Units, the registry)
    __int16 n = this_->production_queue_count;                         // asm 0x557348 ([esi+1FAh])
    if (n > 0 && this_->production_queue[n - 1].master_id == master_id)   // asm 0x55734F-0x557365 (the same-master tail merge)
    {
        this_->production_queue[n - 1].unit_count = (__int16)(this_->production_queue[n - 1].unit_count + count);   // asm 0x557367 (add [ecx-2],di)
        this_->production_queue_total_units = (__int16)(this_->production_queue_total_units + count);               // asm 0x55736B
        ++this_->production_queue_change_flag;                          // asm loc_55742F
        return;
    }
    if (n == this_->production_queue_size)                             // asm 0x557377-0x557381 (cmp ax,cx)
    {
        Production_Queue_Record* grown = (Production_Queue_Record*)calloc_internal(
            this_->production_queue_size + 10, sizeof(Production_Queue_Record));   // asm 0x557383-0x557393 (the +10 slots; the 4-byte records)
        if (grown == 0)                                                 // asm 0x557396-0x557398
            return;                                                    // asm loc_557435
        if (this_->production_queue != 0)                              // asm 0x55739E-0x5573A6
        {
            for (__int16 j = 0; j < this_->production_queue_size; ++j)  // asm 0x5573A8-0x5573DF (the i16 counter; the pair copy)
            {
                grown[j].master_id = this_->production_queue[j].master_id;           // asm 0x5573B3-0x5573C4
                grown[j].unit_count = this_->production_queue[j].unit_count;         // asm 0x5573C8-0x5573D3
            }
            free_internal(this_->production_queue);                     // asm 0x5573E1-0x5573ED
        }
        this_->production_queue_size = (__int16)(this_->production_queue_size + 10);   // asm 0x5573F0
        this_->production_queue = grown;                                // asm 0x5573F8
    }
    this_->production_queue[n].master_id = master_id;                   // asm 0x5573FE-0x55740B
    this_->production_queue[n].unit_count = count;                      // asm 0x55740F-0x55741C
    this_->production_queue_total_units = (__int16)(this_->production_queue_total_units + count);           // asm 0x557421
    this_->production_queue_count = (__int16)(n + 1);                   // asm 0x557428 (inc word)
    ++this_->production_queue_change_flag;                              // asm 0x55742F (inc byte [esi+204h])
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::remove_from_production_queue. Original: @ 0x00557440
// [0x557440, 0x557593), void __thiscall + 2 stack args (retn 8), idb :3953.
// The tail-first master_id scan, the per-unit reimburse, the Queued-Units
// revocation, the entry decrement, the exhausted-entry shift, and the
// position-0 block (the notify 125 + need_attr = -1 + the action list
// delete). Caller: TRIBE_Command__do_command_queue.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__remove_from_production_queue_new(TRIBE_Building_Object* this_, DWORD dummy,
    __int16 master_id, __int16 unit_count)
{
    __int16 n = this_->production_queue_count;                         // asm 0x557445
    if (n == 0)                                                        // asm 0x55744C-0x55744F
        return;                                                        // asm loc_557590
    __int16 idx = (__int16)(n - 1);                                    // asm 0x557455-0x557459 (dec; js)
    if (idx < 0)
        return;
    Production_Queue_Record* queue = this_->production_queue;          // asm 0x55745F (the asm pointer-walk - sub eax,4 - transcribed as the indexed form; the element = the verified {i16,i16} record)
    while (queue[idx].master_id != master_id)                          // asm 0x557468-0x557470
    {
        if (--idx < 0)                                                 // asm 0x557472-0x557478
            return;
    }
    __int16 remove_n = unit_count;                                     // asm 0x557485-0x55748E (the clamp)
    if (remove_n > queue[idx].unit_count)
        remove_n = queue[idx].unit_count;
    for (int j = remove_n; j > 0; --j)                                 // asm 0x557490-0x5574AC (ebp; the per-unit reimburse)
        TRIBE_Player__reimburse_obj_cost(this_->owner, master_id, 1);  // asm 0x55749C-0x5574A6
    TRIBE_Player* owner = this_->owner;                                // asm 0x5574AE-0x5574B3
    float refund_pop = -(TRIBE_Player__unit_pop_count(owner, master_id) * (float)remove_n);   // asm 0x5574B9-0x5574CA (fimul; fchs)
    owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);         // asm 0x5574CD-0x5574CF (slot 32)
    queue[idx].unit_count = (__int16)(queue[idx].unit_count - remove_n);   // asm 0x5574D5-0x5574DB
    ++this_->production_queue_change_flag;                             // asm 0x5574E0-0x5574F3 (the cl/inc interleaved with the total store)
    this_->production_queue_total_units = (__int16)(this_->production_queue_total_units - remove_n);       // asm 0x5574E6
    if (queue[idx].unit_count > 0)                                     // asm 0x557500-0x557506
        return;                                                        // asm loc_557590
    this_->production_queue_count = (__int16)(this_->production_queue_count - 1);   // asm 0x55750C
    for (__int16 j = idx; j < this_->production_queue_count; ++j)      // asm 0x557521-0x55754C (the shift-left; the i16 counter)
    {
        queue[j].master_id = queue[j + 1].master_id;                   // asm 0x557521-0x557534
        queue[j].unit_count = queue[j + 1].unit_count;                 // asm 0x557534-0x557547
    }
    if (idx == 0)                                                      // asm 0x55754E-0x557550
    {
        if (this_->production_queue_need_attr != -1)                   // asm 0x557552-0x55755D
        {
            (*base_game)->vfptr->notification(*base_game, 125, this_->owner->id,
                this_->production_queue_need_attr, 0, 0);              // asm 0x55755F-0x557579 (slot 17; 125 = the need-attr cleared)
            this_->production_queue_need_attr = -1;                    // asm 0x55757C
        }
        RGE_Action_List__delete_list(this_->production_queue_actions);   // asm 0x557585-0x55758B
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::remove_from_production_queue2. Original: @ 0x005575A0
// [0x5575A0, 0x5576DD), void __thiscall + 1 stack arg (retn 4), idb :3954.
// The flattened-unit-index walk (the per-entry counts) locates the entry; a
// single unit is reimbursed and revoked; the position-0 block as above.
// Caller: TRIBE_Command__do_command_unit_order.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__remove_from_production_queue2_new(TRIBE_Building_Object* this_, DWORD dummy,
    int position)
{
    __int16 n = this_->production_queue_count;                         // asm 0x5575A6
    if (n == 0)                                                        // asm 0x5575AD-0x5575B0
        return;                                                        // asm loc_5576D9
    int flat = 0;                                                      // asm 0x5575BE (ecx)
    __int16 entry = 0;                                                 // asm 0x5575BC (edi)
    int in_entry = 0;                                                  // asm 0x5575C0 (eax)
    while (position != flat)                                           // asm 0x5575C0-0x5575E3
    {
        if (++in_entry >= this_->production_queue[entry].unit_count)   // asm 0x5575C4-0x5575D2
        {
            if (++entry >= n)                                          // asm 0x5575D4-0x5575DA
                return;                                                // asm loc_5576D9
            in_entry = 0;                                              // asm 0x5575E0
        }
        ++flat;                                                        // asm 0x5575E2
    }
    TRIBE_Player__reimburse_obj_cost(this_->owner,
        this_->production_queue[entry].master_id, 1);                  // asm 0x5575E5-0x5575F5 (bx = [ecx+edi*4])
    TRIBE_Player* owner = this_->owner;                                // asm 0x5575FA/0x557613
    float refund_pop = -TRIBE_Player__unit_pop_count(owner,
        this_->production_queue[entry].master_id);                     // asm 0x5575FD-0x557618 (fchs; NO count multiply = the single unit)
    owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);         // asm 0x55761B-0x55761D (slot 32)
    this_->production_queue[entry].unit_count--;                       // asm 0x557623-0x557629
    ++this_->production_queue_change_flag;                             // asm 0x55762E-0x557641
    this_->production_queue_total_units--;                             // asm 0x557634
    if (this_->production_queue[entry].unit_count <= 0)                // asm 0x557647-0x557653
    {
        this_->production_queue_count = (__int16)(this_->production_queue_count - 1);   // asm 0x557655
        for (__int16 j = entry; j < this_->production_queue_count; ++j)   // asm 0x55766A-0x557695 (the shift-left)
        {
            this_->production_queue[j].master_id = this_->production_queue[j + 1].master_id;   // asm 0x55766A-0x557679
            this_->production_queue[j].unit_count = this_->production_queue[j + 1].unit_count;   // asm 0x55767D-0x55768A
        }
    }
    if (position == 0)                                                 // asm 0x557697-0x557699 (test ebp,ebp; jnz skips)
    {
        if (this_->production_queue_need_attr != -1)                   // asm 0x55769B-0x5576A6
        {
            (*base_game)->vfptr->notification(*base_game, 125, this_->owner->id,
                this_->production_queue_need_attr, 0, 0);              // asm 0x5576A8-0x5576C2 (slot 17)
            this_->production_queue_need_attr = -1;                    // asm 0x5576C5
        }
        RGE_Action_List__delete_list(this_->production_queue_actions);   // asm 0x5576CE-0x5576D4
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::unit_in_production_queue. Original: @ 0x005576E0
// [0x5576E0, 0x557734), i16 __thiscall + 1 stack arg (retn 4), idb :3955.
// The flattened walk; the entry's master_id at the position, else -1.
// Caller: TRIBE_Panel_Object::draw_prod_queue.
// ----------------------------------------------------------------------------
__int16 __fastcall TRIBE_Building_Object__unit_in_production_queue_new(TRIBE_Building_Object* this_, DWORD dummy,
    int position)
{
    __int16 n = this_->production_queue_count;                         // asm 0x5576E4
    if (n == 0)                                                        // asm 0x5576EB-0x5576EE
        return -1;                                                     // asm loc_55772C
    int flat = 0;                                                      // asm 0x5576F6
    __int16 entry = 0;                                                 // asm 0x5576F4 (edx)
    int in_entry = 0;                                                  // asm 0x5576F8
    while (position != flat)                                           // asm 0x5576FA-0x557719
    {
        if (++in_entry >= this_->production_queue[entry].unit_count)   // asm 0x5576FE-0x55770C
        {
            if (++entry >= n)                                          // asm 0x55770E-0x557714
                return -1;                                             // asm loc_55772C
            in_entry = 0;                                              // asm 0x557716
        }
        ++flat;                                                        // asm 0x557718
    }
    return this_->production_queue[entry].master_id;                   // asm 0x55771B-0x557724 (mov ax,[ecx+edx*4])
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::advance_production_queue. Original: @ 0x00557740
// [0x557740, 0x5577E9), void __thiscall (retn 0), idb :3956.
// The front-entry completion: the Queued-Units pop revocation, the unit
// count decrement, the change_flag, the exhausted-entry shift-left. Called
// by update_production_queue.
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__advance_production_queue_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    if (this_->production_queue_count == 0)                            // asm 0x557743-0x55774B
        return;                                                        // asm loc_5577E8
    TRIBE_Player* owner = this_->owner;                                // asm 0x557757
    float refund_pop = -TRIBE_Player__unit_pop_count(owner,
        this_->production_queue[0].master_id);                         // asm 0x55775D-0x557582 (movsx edx,word ptr [eax]; fchs; NO count multiply)
    owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);         // asm 0x557571-0x557773 (slot 32)
    this_->production_queue[0].unit_count--;                           // asm 0x557779-0x557780
    ++this_->production_queue_change_flag;                             // asm 0x557784-0x557792
    this_->production_queue_total_units--;                             // asm 0x55778A
    if (this_->production_queue[0].unit_count > 0)                     // asm 0x557791-0x55779F
        return;                                                        // asm loc_5577E8
    this_->production_queue_count--;                                   // asm 0x5577A6
    for (__int16 i = 0; i < this_->production_queue_count; ++i)        // asm 0x5577AD-0x5577E6 (the shift-left)
    {
        this_->production_queue[i].master_id = this_->production_queue[i + 1].master_id;   // asm 0x5577BB-0x5577C6
        this_->production_queue[i].unit_count = this_->production_queue[i + 1].unit_count;   // asm 0x5577CA-0x5577D9
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Building_Object::empty_production_queue. Original: @ 0x005577F0
// [0x5577F0, 0x5578BE), void __thiscall (retn 0), idb :3957.
// The full reimburse + the pop revocation per entry, the notify 125 +
// need_attr = -1, the list delete, the counters. Called by the destructor/
// recycle (owned, route) and by update_production_queue (the AI path).
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Building_Object__empty_production_queue_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    for (int i = 0; i < this_->production_queue_count; ++i)            // asm 0x5577F7-0x557857 (ebx, the int counter vs the movsx'd count)
    {
        int master_id = this_->production_queue[i].master_id;          // asm 0x557802-0x557808 (movsx edi)
        int units = this_->production_queue[i].unit_count;             // asm 0x55780C-0x557815
        for (int j = units; j > 0; --j)                                // asm 0x557819-0x557829 (ebp; the do-while form)
            TRIBE_Player__reimburse_obj_cost(this_->owner, master_id, 1);   // asm 0x55781D-0x557823
        TRIBE_Player* owner = this_->owner;                            // asm 0x55782B
        float refund_pop = -(TRIBE_Player__unit_pop_count(owner, master_id) * (float)units);   // asm 0x55782E-0x557842 (fimul; fchs)
        owner->vfptr->add_attribute_num(owner, 80, refund_pop, 0);     // asm 0x557845-0x557847 (slot 32)
    }
    if (this_->production_queue_need_attr != -1)                       // asm 0x55785B-0x557866
    {
        (*base_game)->vfptr->notification(*base_game, 125, this_->owner->id,
            this_->production_queue_need_attr, 0, 0);                  // asm 0x557868-0x557884 (slot 17; the arg4 = 0, the arg5 = 0)
        this_->production_queue_need_attr = -1;                        // asm 0x557887
    }
    this_->production_queue_count = 0;                                 // asm 0x557890-0x557895
    RGE_Action_List__delete_list(this_->production_queue_actions);     // asm 0x557896-0x55789F
    this_->production_queue_total_units = 0;                           // asm 0x5578A4-0x5578AA
    ++this_->production_queue_change_flag;                             // asm 0x5578A7-0x5578B5 (al; inc)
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
void __fastcall TRIBE_Building_Object__update_production_queue_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    if (this_->production_queue_enabled == 0 || this_->production_queue_count == 0)   // asm 0x5578DC-0x5578F2 ([esi+1FEh]; [esi+1FAh])
        return;
    __int16 ws_type = 0;
    __int16 ws_a = 0;
    __int16 ws_b = 0;
    if (this_->vfptr->work_status(this_, &ws_type, &ws_a, &ws_b, 0, 0))   // asm 0x5578F8-0x557915 (slot 252 = +0x3F0; the 3 i16 out-params)
    {
        if (ws_type == RGE_ACTION_TYPE_MAKE_UNIT                       // asm 0x557919-0x557922 (cmp ax,66h - Make unit)
            && this_->owner->vfptr->computerPlayer(this_->owner) == 0)   // asm 0x557924-0x55792E (the PLAYER vtbl slot 7 = +0x1C)
        {
            this_->production_queue_auto_paused = 1;                   // asm 0x55794D-0x557970 ([esi+205h] = 517)
            return;
        }
        if (ws_type == RGE_ACTION_TYPE_MAKE_TECH || ws_type == RGE_ACTION_TYPE_HOUSING
            || ws_type == RGE_ACTION_TYPE_PACK || ws_type == RGE_ACTION_TYPE_UNPACK)   // asm 0x557935-0x55794B (67h Make tech / 7Bh Housing / 7Ch Pack / 7Dh Unpack)
        {
            this_->production_queue_auto_paused = 1;
            return;
        }
    }
    this_->production_queue_auto_paused = 0;                           // asm 0x557965-0x557970
    RGE_Action_List* actions = this_->production_queue_actions;
    if (actions->list == 0)                                            // asm 0x55796B-0x557977 ([eax+8]; test; jnz skips the make)
    {
        double pop_count = TRIBE_Player__unit_pop_count(this_->owner,
            this_->production_queue[0].master_id);                     // asm 0x55797D-0x55798A (the double-return constant; the original consumes it on the x87 stack with NO m32 store - the double local = the 53-bit capture)
        float* attributes = this_->owner->attributes;                  // asm 0x55798F-0x557992 (+0xAC = 172)
        __int16 need = 0;
        if (!X87_LE_NAN((double)attributes[11] + (double)attributes[81] + pop_count,
                (double)attributes[32]))                               // asm 0x557993-0x5579AF (fld [edx+2Ch] = 11 Current Population; fadd [edx+144h] = 81 Training Count; fadd st,st(1) = pop; fcomp [edx+80h] = 32 Bonus Population Cap; test ah,41h = the LE-taken set)
            need = 32;                                                 // asm 0x5579B0-0x5579B2 (fstp st; edi = 20h)
        else if (X87_LT_NAN((double)attributes[4] - (double)attributes[81] - pop_count, 0.0f))   // asm 0x5579B9-0x5579D1 (fld [edx+10h] = 4 Population Headroom; fsub [edx+144h]; fsub st,st(1); fcomp const_f_zero; test ah,1 = the C0-only {<, NaN} set)
            need = 4;                                                  // asm 0x5579D7 (edi = 4)
        if (need != 0)                                                 // asm 0x5579DC (the converge)
        {
            if (this_->owner->vfptr->computerPlayer(this_->owner) != 0)   // asm 0x5579DC-0x5579E3 (slot 7)
            {
                TRIBE_Building_Object__empty_production_queue_new(this_, 0);   // asm 0x5579E5-0x5579FC (this batch - routes)
            }
            else
            {
                if (this_->production_queue_need_attr != need)          // asm 0x5579FD-0x557A07 (cmp ax,di; jz out)
                {
                    if (this_->production_queue_need_attr != -1)        // asm 0x557A0D-0x557A11
                        (*base_game)->vfptr->notification(*base_game, 125, this_->owner->id,
                            this_->production_queue_need_attr, 0, 0);   // asm 0x557A13-0x557A2F (slot 17; 125)
                    this_->production_queue_need_attr = need;           // asm 0x557A35-0x557A3D
                    (*base_game)->vfptr->notification(*base_game, 124, this_->owner->id, need, 0, 0);   // asm 0x557A44-0x557A55 (124 = the need-attr set)
                }
            }
            return;                                                    // asm 0x557A58-0x557A68
        }
        if (this_->production_queue_need_attr != -1)                   // asm 0x557A69-0x557A76 (cmp dx,-1; jz skips)
        {
            (*base_game)->vfptr->notification(*base_game, 125, this_->owner->id,
                this_->production_queue_need_attr, 0, 0);              // asm 0x557A78-0x557A93 (slot 17)
            this_->production_queue_need_attr = -1;                    // asm 0x557A96
        }
        void* mem = NULL;
        TRIBE_Action_Make_Obj* mk = NULL;
        __try
        {
            mem = operator_new_internal(sizeof(TRIBE_Action_Make_Obj));   // asm 0x557A9E-0x557AA5 (push 50h = 80 = sizeof walked: the base RGE_Action 64 + the obj_id/work_done/unique_id/side_switch tail)
            if (mem != 0)                                               // asm 0x557AAC-0x557AB6
                mk = TRIBE_Action_Make_Obj__TRIBE_Action_Make_Obj2((TRIBE_Action_Make_Obj *)mem,
                    (RGE_Action_Object *)this_, this_->production_queue[0].master_id, -1, 0);   // asm 0x557AB8-0x557ACD (uniqueID = -1, paid = 0)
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
        TRIBE_Building_Object__advance_production_queue_new(this_, 0);   // asm 0x557B03-0x557B05 (this batch - routes)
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
int __fastcall TRIBE_Building_Object__production_queue_status_new(TRIBE_Building_Object* this_, DWORD dummy,
    __int16* master_id, __int16* progress)
{
    *master_id = -1;                                                   // asm 0x557B2D (mov word ptr [edi],0FFFFh)
    *progress = 0;                                                     // asm 0x557B32
    TRIBE_Action_Make_Obj* mk = (TRIBE_Action_Make_Obj*)RGE_Action_List__get_action(this_->production_queue_actions);   // asm 0x557B37-0x557B42
    if (mk != 0 && mk->action_type == RGE_ACTION_TYPE_MAKE_UNIT)       // asm 0x557B44-0x557B4B (cmp word ptr [eax+4],66h - Make unit)
    {
        TRIBE_Action_Make_Obj__get_info(mk, master_id, progress, 0, 0);   // asm 0x557B4D-0x557B55
        return 1;                                                      // asm 0x557B5C-0x557B5E
    }
    if (this_->production_queue_count <= 0)                            // asm 0x557B65-0x557B6D
        return 0;                                                      // asm loc_557B8B
    *master_id = this_->production_queue[0].master_id;                 // asm 0x557B6F-0x557B7D ([eax])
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
double __fastcall TRIBE_Building_Object__teleport_new(TRIBE_Building_Object* this_, DWORD dummy,
    float x, float y, float z)
{
    if (this_->tile != 0 && this_->linked_owner == 0)                  // asm 0x557045-0x557054 (tile@40; linked_owner@476)
    {
        RGE_Map__clear_map_area_reference(this_->owner->world->map,   // asm 0x557056-0x5570A1 (master@20; the OLD-position footprint cleared BEFORE the move)
            (int)((double)this_->world_x - (double)this_->master_obj->radius_x),
            (int)((double)this_->world_y - (double)this_->master_obj->radius_y),
            (int)((double)this_->world_x + (double)this_->master_obj->radius_x - 0.01f),
            (int)((double)this_->master_obj->radius_y + (double)this_->world_y - 0.01f));
    }
    // THE BASE RESULT: the original materializes it DIRECTLY as the 24-bit
    // float (fst DWORD var_4 - the single 80->24 round). The C-form below
    // captures it as the double first (the 80->53->24 double-round) - the
    // documented deviation (the MSVC long double = double; the direct store
    // inexpressible; the hazard ~2^-29 per call).
    double base_result = RGE_Combat_Object__teleport((RGE_Combat_Object *)this_, x, y, z);   // asm 0x5570B7 (the double-return base @0x4461E0; routes)
    float volatile var_4 = (float)base_result;                     // asm 0x5570BF (fst DWORD var_4 - the m32 side-store, st0 preserved; the volatile pins the direct 80->24 round - the fp:fast copy-prop elided it into the 80->53->24 double-round)
    if (this_->tile == 0 || this_->linked_owner != 0)              // asm 0x5570C3-0x5570D3 (the tile/linked RE-READS - the base call may modify them)
        return base_result;                                        // asm loc_5571AC (the epilogue; the st0 = the base result - the caller reads st0 as the double)
    int cx_tile = (int)this_->world_x;                                 // asm 0x5570DB-0x5570E0 (world_x @72)
    int cy_tile = (int)this_->world_y;                                 // asm 0x5570E5-0x5570EA (world_y @76)
    int x1 = (int)((double)this_->world_x - (double)this_->master_obj->radius_x);             // asm 0x5570EF-0x5570FA (radius_x @60)
    int y1 = (int)((double)this_->world_y - (double)this_->master_obj->radius_y);             // asm 0x5570FF-0x557105 (radius_y @64)
    int x2 = (int)((double)this_->world_x + (double)this_->master_obj->radius_x - (double)0.01f);     // asm 0x557109-0x557118 (fsub flt_654978 = the widened 0.01f bits - the floor trick on the inclusive upper edge)
    int y2 = (int)((double)this_->master_obj->radius_y + (double)this_->world_y - (double)0.01f);     // asm 0x557123-0x557133
    RGE_Map__set_map_area_reference(this_->owner->world->map, cx_tile, cy_tile, x1, y1, x2, y2);   // asm 0x557146-0x55715B (map@+0x34; the bool result discarded per the asm)
    // THE GET_UMV PROTOTYPE (the IDB corrected per the IR, the 2026-12-02 regen):
    // the args 4-7 = the four corner tile ints (the asm pushes the ftol values;
    // the callee returns the UMV index byte in al - no pointer derefs).
    this_->Multi_Unified_Points = RGE_Map__get_UMV_data_index(this_->owner->world->map,
        cx_tile, cy_tile, x1, y1, x2, y2);                         // asm 0x557169-0x557180 (mov [esi+16Ch],al = +364; the four corner tile ints)
    this_->Large_Object_Radius = (unsigned __int8)(int)(((double)this_->master_obj->radius_x
        + (double)this_->master_obj->radius_y) * 0.5 + 0.5);           // asm 0x557186-0x5571A5 (+365; const_f_half fmul + fadd)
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
void __fastcall TRIBE_Building_Object__cancel_build_new(TRIBE_Building_Object* this_, DWORD dummy)
{
    RGE_Static_Object__set_sleep_flag((RGE_Static_Object *)this_, 0);   // asm 0x556276-0x556278
    if ((this_->selected & 1) != 0)                                    // asm 0x55627D-0x556281 (selected@70; test byte [esi+46h],1)
        RGE_Player__unselect_one_object((RGE_Player *)this_->owner, (RGE_Static_Object *)this_);   // asm 0x556283-0x556287 (:2619; the TRIBE_Player/RGE_Player boundary cast)
    float fraction = 0.0f;                                             // asm loc_556301 (object_state >= 2 -> 0.0; cmp/jnb = the u8 unsigned)
    if (this_->object_state < 2
        && !X87_LT_NAN(this_->hp, 1.0f))                               // asm 0x556292-0x5562A0 (fld hp@60; fcomp const_f_one; test ah,1 = the C0-only {<, NaN} - the update_new drain precedent)
    {
        fraction = (float)(((double)this_->master_obj->build_pts_required - (double)this_->build_pts)
            / (double)this_->master_obj->build_pts_required);          // asm 0x5562A2-0x5562C4 (fild pts@398; fld st; fsub build_pts@560; fdiv st,st(1); fstp m32 - the ONE store-round; the 53-bit difference divides UNROUNDED)
        if (!X87_LE_NAN(fraction, 1.0f))                               // asm 0x5562C8-0x5562D3 (test ah,41h; jnz skips the clamp)
            fraction = 1.0f;                                           // asm 0x5562D5
    }
    // THE DESOLID OVERRIDE + THE TAKE-BACK: the original's sequential form -
    // the override sets fraction = 1.0, then the fraction > 0 gates the
    // take-back (the asm: loc_5562DD var_8 = 1.0 -> jmp loc_55631C; the
    // loc_55630B fraction <= 0 check -> loc_55636B skip).
    if (this_->desolid_flag != 0 && this_->hp > 0.0f)                  // asm 0x5562DD-0x5562FF ([esi+235h] = 565; the hp > 0 = test ah,41h; jnz -> loc_55630B)
        fraction = 1.0f;                                               // asm 0x5562F7
    if (!X87_LE_NAN(fraction, 0.0f))                                   // asm 0x55630B-0x55631A (fld fraction; fcomp const_f_zero; test ah,41h; jnz -> loc_55636B skip)
    {
        for (size_t i = 0; i < _countof(this_->master_obj->build_inventory); ++i)   // asm 0x556320-0x556367 (edi = 0,6,12; cmp 12h - the 6-byte Attribute_Cost records, the declared [3])
        {
            __int16 attr_type = this_->master_obj->build_inventory[i].type;   // asm 0x556323-0x55632B (+380+i*6; test dx,dx; jl = the SIGNED < 0 skips)
            if (attr_type >= 0 && this_->master_obj->build_inventory[i].flag != 0)   // asm 0x556330-0x556339 (the u8 flag @+4 = 384)
            {
                float refund = (float)this_->master_obj->build_inventory[i].amount * fraction;   // asm 0x55633B-0x556357 (fild amount; fmul fraction; fstp m32 - the arg)
                TRIBE_Player* owner = this_->owner;
                owner->vfptr->add_attribute_num(owner, attr_type, refund, 0);   // asm 0x55634E-0x55635B (slot 32 = +0x80; the reserved-slot staging)
            }
        }
    }
    if (this_->semi_asleep != 0)                                       // asm 0x55636B-0x556373 (+0x265 = 613)
    {
        this_->semi_asleep = 0;                                        // asm 0x556379
        RGE_Static_Object__set_sleep_flag((RGE_Static_Object *)this_, 0);   // asm 0x556375-0x556380
        RGE_Visible_Object_Updator__RemoveObject(this_->owner->visible_object_updator,
            (RGE_Combat_Object *)this_);                               // asm 0x556385-0x55638F (owner+0x94)
    }
    unsigned __int8 old_state = this_->object_state;                   // asm 0x556394
    this_->hp = 0.0f;                                                  // asm 0x556397-0x55639E (+0x3C = 60 - the construction progress)
    if (old_state < 2 && this_->desolid_flag != 0)                     // asm 0x55639E-0x5563AA (cmp al,2; jnb skips; [esi+235h]; jz skips)
        this_->vfptr->destroy_obj(this_);                              // asm 0x5563AC-0x5563B0 (slot 56 = +0xE0 - destroy_obj, the vtbl walk member)
    this_->owner->vfptr->cancelBuild(this_->owner, 6, -1, 0,
        this_->world_x, this_->world_y, this_->unique_build_id, -1);   // asm 0x5563B6-0x5563D2 (the PLAYER vtbl slot 92 = +0x170; unique_build_id@616)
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
int __fastcall TRIBE_Building_Object__check_new(TRIBE_Building_Object* this_, DWORD dummy,
    TRIBE_Building_Object** checks)
{
    RGE_Map* map = this_->owner->world->map;                           // asm 0x555F8D-0x555F99 (owner@24, world@140, map@+0x34)
    __int16 x_tile = (__int16)(int)this_->world_x;                     // asm 0x555F90-0x555FAA (fld world_x@72; __ftol; the ftol = int, the 16-bit low-word tests)
    __int16 y_tile = (__int16)(int)this_->world_y;                     // asm 0x555FA5-0x555FC7 (fld world_y@76; __ftol)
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
        case 1: cx = x_tile; cy = y_tile; break;                       // asm loc_555FFD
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
                this_->master_obj->id, -1.0f, -1.0f, 0, 0, 0);          // asm 0x556050-0x55608D (the prototype: theTile, id, x, y, certain_state, object_state, zone_obj)
            if (hit == 0 && this_->master_obj->id == 117)               // asm 0x556091-0x55609D (id@24; 117 = the gate-pair master - the registry candidate)
                hit = RGE_Map__OL_Find_by_group(map, tile, 8);          // asm 0x55609F-0x5560B1 (group 8 = GATE, the registry)
            else if (hit == 0 && this_->master_obj->object_group == 8)   // asm 0x5560B8-0x5560CF (the group @30)
                hit = RGE_Map__OL_Find_by_master_id(map, tile, 117, -1.0f, -1.0f, 0, 0, 0);   // asm 0x5560C3-0x5560E1 (the partner lookup)
            if (hit != 0 && hit->owner == this_->owner)                 // asm 0x5560EA-0x5560F4 (the ownership gate)
            {
                checks[slot] = (TRIBE_Building_Object *)hit;            // asm 0x5560F6-0x5560FE (checks[slot], NOT the compacted index - the gaps keep their slots; the idb->class result cast)
                ++found;                                                // asm 0x556101-0x556106
            }
        }
    }
    return found;                                                       // asm 0x556124 (var_C)
}

void install_TRIBE_Building_Object()
{
    setHook((void*)0x005531A0, TRIBE_Building_Object__TRIBE_Building_Object_new);
    setHook((void*)0x005533F0, TRIBE_Building_Object__scalar_deleting_destructor_new);
    setHook((void*)0x00553410, TRIBE_Building_Object__TRIBE_Building_Object2_new);
    setHook((void*)0x00553640, TRIBE_Building_Object__TRIBE_Building_Object3_new);
    setHook((void*)0x00553830, TRIBE_Building_Object__destructor_new);
    setHook((void*)0x00553AA0, TRIBE_Building_Object__recycle_out_of_game_new);
    // BD1' batch (2026-12-02): the power/gate/getter family - 16 functions.
    setHook((void*)0x00553150, TRIBE_Building_Object__is_powered_new);
    setHook((void*)0x00553180, TRIBE_Building_Object__do_i_care_about_power_new);
    setHook((void*)0x005533E0, TRIBE_Building_Object__getGateLocked_new);
    setHook((void*)0x005544B0, TRIBE_Building_Object__give_building_attribute_to_owner_new);
    setHook((void*)0x00554510, TRIBE_Building_Object__destroy_obj_new);
    setHook((void*)0x00555F40, TRIBE_Building_Object__modify_new);
    setHook((void*)0x00555F70, TRIBE_Building_Object__transform_new);
    setHook((void*)0x00556250, TRIBE_Building_Object__cancel_object_new);
    setHook((void*)0x005567C0, TRIBE_Building_Object__set_angle_new);
    setHook((void*)0x00557ED0, TRIBE_Building_Object__extra_arrow_count_new);
    setHook((void*)0x005582A0, TRIBE_Building_Object__garrisoned_count_new);
    setHook((void*)0x005582C0, TRIBE_Building_Object__have_action_new);
    setHook((void*)0x005582F0, TRIBE_Building_Object__isGateOpenable_new);
    setHook((void*)0x00558360, TRIBE_Building_Object__setGateLocked_new);
    setHook((void*)0x005586B0, TRIBE_Building_Object__getLinkedChild_new);
    setHook((void*)0x00559DF0, TRIBE_Building_Object__new_sprite_new);
    // BD2' batch (2026-12-02): the production-queue family + the attribute take-back - 9 functions.
    setHook((void*)0x00554410, TRIBE_Building_Object__take_building_attribute_from_owner_new);
    setHook((void*)0x00557270, TRIBE_Building_Object__add_to_production_queue_new);
    setHook((void*)0x00557440, TRIBE_Building_Object__remove_from_production_queue_new);
    setHook((void*)0x005575A0, TRIBE_Building_Object__remove_from_production_queue2_new);
    setHook((void*)0x005576E0, TRIBE_Building_Object__unit_in_production_queue_new);
    setHook((void*)0x00557740, TRIBE_Building_Object__advance_production_queue_new);
    setHook((void*)0x005577F0, TRIBE_Building_Object__empty_production_queue_new);
    setHook((void*)0x005578C0, TRIBE_Building_Object__update_production_queue_new);
    setHook((void*)0x00557B20, TRIBE_Building_Object__production_queue_status_new);
    // BD3'a batch (2026-12-02): teleport / cancel_build / check.
    setHook((void*)0x00557040, TRIBE_Building_Object__teleport_new);
    setHook((void*)0x00556270, TRIBE_Building_Object__cancel_build_new);
    setHook((void*)0x00555F80, TRIBE_Building_Object__check_new);
}
