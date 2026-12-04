#include "stdafx.h"
#pragma float_control(precise, on, push)   // the file-wide x87 53-bit model (the precision census 2026-12-05)
#include "RGE_Master_Static_Object.h"

extern void __stdcall readUnitExtra(RGE_Static_Object* unit, int stream);
extern void __stdcall writeUnitExtra(RGE_Static_Object* unit, int stream);

// ============================================================================
// RGE_Player_Object_List.cpp - the save-game per-object factory (the
// loader decode batch, 2026-11-30). The list classes are unconverted IDB
// structs; the loaders decode as free functions (the decode-then-convert
// route). The loader pair consumes ZERO stream bytes: load_list
// (@0x004AEE80, unowned) reads the ListSize/GrowSize frame and loops
// reading one type byte per object (0 = the terminator), dispatching the
// virtual slot 0 (this Load) with (type, infile, world); the ctor_read /
// setup_read chain consumes the object record and registers the object
// into the owner player's list as a construction side effect (setup_read
// Add_node, asm 0x54C7AB), so this_ is deliberately untouched by the
// original. Save symmetry: RGE_Player_Object_List__Save writes ListSize(4)
// + GrowSize(4) + per-object vfptr->save() + the zero terminator, and the
// runtime save's FIRST write is the type byte ([esi+5Eh], asm 0x54F55D) -
// the exact value space this switch dispatches on.
// ============================================================================

// ----------------------------------------------------------------------------
// RGE_Player_Object_List::Load - the tier factory. Original: @ 0x004AF080
// (idb_functions.h:2295). Range [0x4AF080, 0x4AF291) + the SEH funclet
// chunk 0x642AD0 (7 operator_delete folds), void, retn 0Ch (3 stack args),
// ABI __thiscall. Decode (asm 0x4AF09E-0x4AF283): switch (type - 10) over
// the 51-entry byte table byte_4AF2B4 (types 10/20/25/30/40/50/60 ->
// indices 0-6, everything else -> 7 = the default epilogue def_4AF0B2
// @0x4AF283); each arm operator_new(sizeof(tier)) -> null-check -> the
// tier's ctor_read(obj, infile, gworld, 1) (push order 1/gworld/infile,
// ecx = obj). The seven allocation sizes are the DECOMP_HIERARCHY runtime
// sizeofs (walked in their owning batches). All seven ctor_read constants
// are OWNED + HOOKED - the calls route into the replacements. The
// allocation-unwind folds are written as scoped __try/__except per arm
// (the addMove / Missile setup_read precedent), freeing the raw
// allocation with operator_delete_internal on the ctor path. Exit-path
// inventory: ONE asm epilogue (retn 0Ch @0x4AF291); every written path
// reaches the function end. Store-and-read diff: the object-store sets
// are empty on both sides (the asm's only [esp] writes are the SEH state
// var and the object_type arg-slot reuse for the allocated pointer -
// dissolved into the dedicated obj locals, the Static draw precedent).
// THE SWITCH-TABLE BYTE COMPARISON at the /Fa gate: the emitted
// case-indirection table must equal byte_4AF2B4
// (0,7 x9,1,7 x4,2,7 x4,3,7 x9,4,7 x9,5,7 x9,6) byte-for-byte.
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__Load_new(RGE_Player_Object_List* this_, DWORD dummy,
                                                 unsigned __int8 object_type, int infile,
                                                 RGE_Game_World* world)
{
    (void)this_;   // the original never dereferences its list
    (void)dummy;   // __fastcall register-arg absorb (the original carries 3 stack args)

    switch (object_type)
    {
        case RGE_MASTER_TYPE_STATIC:   // 10 - the Static mirror tier (Trees included)
        {
            RGE_Static_Object* obj = (RGE_Static_Object*)operator_new_internal(sizeof(RGE_Static_Object));   // asm 0x4AF0B9 push 0B4h
            __try {
                if (obj != 0)   // asm 0x4AF0CA test eax,eax; jz default
                {
                    RGE_Static_Object__RGE_Static_Object_read(obj, infile, world, 1);   // asm 0x4AF0E8 (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_ANIMATED:   // 20
        {
            RGE_Animated_Object* obj = (RGE_Animated_Object*)operator_new_internal(sizeof(RGE_Animated_Object));   // asm 0x4AF0FE push 0B8h
            __try {
                if (obj != 0)
                {
                    RGE_Animated_Object__RGE_Animated_Object_read(obj, infile, world, 1);   // asm 0x4AF12D (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_DOPPELGANGER:   // 25
        {
            RGE_Doppleganger_Object* obj = (RGE_Doppleganger_Object*)operator_new_internal(sizeof(RGE_Doppleganger_Object));   // asm 0x4AF143 push 0DCh
            __try {
                if (obj != 0)
                {
                    RGE_Doppleganger_Object__RGE_Doppleganger_Object_read(obj, infile, world, 1);   // asm 0x4AF172 (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_MOVING:   // 30
        {
            RGE_Moving_Object* obj = (RGE_Moving_Object*)operator_new_internal(sizeof(RGE_Moving_Object));   // asm 0x4AF188 push 13Ch
            __try {
                if (obj != 0)
                {
                    RGE_Moving_Object__RGE_Moving_Object_read(obj, infile, world, 1);   // asm 0x4AF1B7 (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_ACTION:   // 40
        {
            RGE_Action_Object* obj = (RGE_Action_Object*)operator_new_internal(sizeof(RGE_Action_Object));   // asm 0x4AF212 push 144h
            __try {
                if (obj != 0)
                {
                    RGE_Action_Object__RGE_Action_Object_read(obj, infile, world, 1);   // asm 0x4AF23D (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_COMBAT_BASE:   // 50
        {
            RGE_Combat_Object* obj = (RGE_Combat_Object*)operator_new_internal(sizeof(RGE_Combat_Object));   // asm 0x4AF253 push 17Ch
            __try {
                if (obj != 0)
                {
                    RGE_Combat_Object__RGE_Combat_Object_read(obj, infile, world, 1);   // asm 0x4AF27E (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_MISSILE:   // 60
        {
            RGE_Missile_Object* obj = (RGE_Missile_Object*)operator_new_internal(sizeof(RGE_Missile_Object));   // asm 0x4AF1CD push 18Ch
            __try {
                if (obj != 0)
                {
                    RGE_Missile_Object__RGE_Missile_Object_read(obj, infile, world, 1);   // asm 0x4AF1FC (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        default:
            break;   // asm def_4AF0B2 @0x4AF283: return, nothing consumed
    }
}

// ============================================================================
// BATCH N3 (2026-12-04): THE REMAINING 14 EXPORTS. The flat-array player
// object list (vfptr @0 + the New_Object_List field block; 1-slot vtable).
// The per-object virtuals = the named dispatches through the converted class
// (the line-arith slots: is_powered 21/+0x54, recycle_out_of_game 30/+0x78,
// update 37/+0x94, rehook 39/+0x9C, save 40/+0xA0 - all HOOKED, the calls
// route). The player_object_node back-pointer (@+0x68, the runtime struct)
// tracks each object's list slot - Add_node's grow and Remove_node's swaps
// re-stamp it. THE BAKES (the step-3b sweep): SAVE_UNIT_EXTRA
// (casts.cpp:606 writeSaveHook @0x4AF323 - the loop appends
// writeUnitExtra(obj, outfile); the site retired) and COUNT_OBJECTS_LIMIT
// (conditions.cpp:912 count_objects_limit_normal @0x4AFAA9 - the
// 5400-result cap; the site retired). TRADE (trade.cpp:153/177 @0x4AF596/
// 0x4AF5EE) = THE DEAD MODULE (setTradeHooks commented at dllmain:344) - no
// bake, the vanilla semantics. The code-copy machinery (conditions.cpp
// :970-991) snapshots the Count entry at dllmain :325 - BEFORE install_engine
// (:765) - so the copies hold the vanilla body, preserved; the reloc
// dispatcher (0x5F207E) routes its default arm INTO the Count entry (the E9
// - no entry fight). The two-pass bar: all 14 single-pass (max 549 B).
// ============================================================================

// the game's own vftable (.rdata:0065C4A8; slot 0 = the original Load entry)
static RGE_Player_Object_ListVtbl* const rge_player_object_list_vftable = (RGE_Player_Object_ListVtbl*)0x0065C4A8;

// ----------------------------------------------------------------------------
// ctor - original @ 0x004AEE40 (idb_functions.h:2290). Range
// [0x4AEE40,0x4AEE75), 53 B, __thiscall, 2 stack args, retn 8. The store
// order per asm 0x4AEE4A-0x4AEE63: vfptr, ListSize, GrowSize, operator_new,
// List, Number_of_objects, DeletingAll (byte).
// ----------------------------------------------------------------------------
RGE_Player_Object_List* __fastcall RGE_Player_Object_List__RGE_Player_Object_List_new(
    RGE_Player_Object_List* this_, DWORD dummy, int InitialSize, int growSize)
{
    (void)dummy;   // __fastcall register-arg absorb (the original carries 2 stack args)

    this_->vfptr = rge_player_object_list_vftable;                         // asm 0x4AEE4A
    this_->ListSize = InitialSize;                                         // asm 0x4AEE4F
    this_->GrowSize = growSize;                                            // asm 0x4AEE52
    this_->List = (RGE_Static_Object**)operator_new_internal(              // asm 0x4AEE47 lea edx,ds:0[eax*4]; 0x4AEE55 call; 0x4AEE59 store
        sizeof(RGE_Static_Object*) * InitialSize);
    this_->Number_of_objects = 0;                                          // asm 0x4AEE5F
    this_->DeletingAll = 0;                                                // asm 0x4AEE63 (mov [esi+14h], al)
    return this_;                                                          // asm 0x4AEE66
}

// ----------------------------------------------------------------------------
// load_list - original @ 0x004AEE80 (idb_functions.h:2291). Range
// [0x4AEE80,0x4AEEF7), 119 B, __thiscall, 2 stack args, retn 0Ch. The save
// loader driver: the ListSize/GrowSize frame reads, the old array freed, the
// new array allocated, then the type-byte loop dispatching the slot-0 Load
// virtual (HOOKED - routes into Load_new). The 1-byte read reuses the infile
// ARG SLOT (the asm's lea edx,[esp+0Ch+Buffer]) - dissolved into the
// dedicated local.
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__load_list_new(
    RGE_Player_Object_List* this_, DWORD dummy, int infile, RGE_Game_World* world)
{
    (void)dummy;

    rge_read(infile, &this_->ListSize, sizeof(this_->ListSize));           // asm 0x4AEE8C-0x4AEE91
    rge_read(infile, &this_->GrowSize, sizeof(this_->GrowSize));           // asm 0x4AEE94-0x4AEE98
    if (this_->List != 0)                                                  // asm 0x4AEE9C-0x4AEE9E
        operator_delete_internal(this_->List);                             // asm 0x4AEEA1
    this_->List = (RGE_Static_Object**)operator_new_internal(              // asm 0x4AEEA3 shl eax,2; 0x4AEEA7 call; 0x4AEEB0 store
        sizeof(RGE_Static_Object*) * this_->ListSize);
    this_->DeletingAll = 0;                                                // asm 0x4AEEC9
    this_->Number_of_objects = 0;                                          // asm 0x4AEECD

    while (1)
    {
        unsigned __int8 type = 0;
        rge_read(infile, &type, sizeof(type));                             // asm 0x4AEED4-0x4AEEDB (the 1-byte read)
        if (type == 0)                                                     // asm 0x4AEEDC test al,al (the terminator)
            break;
        this_->vfptr->Load(this_, type, infile, world);                    // asm 0x4AEEE1-0x4AEEE8 (the slot-0 dispatch - HOOKED, routes)
    }
}

// ----------------------------------------------------------------------------
// destructor - original @ 0x004AEF00 (idb_functions.h:2292). Range
// [0x4AEF00,0x4AEF48), 72 B, __thiscall, this-only. The vfptr store FIRST
// (asm 0x4AEF0C), DeletingAll = 1 (asm 0x4AEF13), the delete walk (the slot-0
// virtual per object, asm 0x4AEF22-0x4AEF25; the count LIVE-RELOADED per
// iteration, asm 0x4AEF2F), then DeletingAll = 0, Number_of_objects = 0, and
// the array freed (asm 0x4AEF34-0x4AEF3B).
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__destructor_new(RGE_Player_Object_List* this_)
{
    this_->vfptr = rge_player_object_list_vftable;                         // asm 0x4AEF0C
    this_->DeletingAll = 1;                                                // asm 0x4AEF13

    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AEF17-0x4AEF2D (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AEF1A-0x4AEF1D
        if (obj != 0)                                                      // asm 0x4AEF20 test ecx,ecx
            obj->vector_deleting_destructor(1);                            // asm 0x4AEF22-0x4AEF25 (push 1; call [vfptr+0])
    }

    RGE_Static_Object** list = this_->List;                                // asm 0x4AEF2F
    this_->DeletingAll = 0;                                                // asm 0x4AEF34
    this_->Number_of_objects = 0;                                          // asm 0x4AEF3B
    operator_delete_internal(list);                                        // asm 0x4AEF37-0x4AEF3A
}

// ----------------------------------------------------------------------------
// Add_node - original @ 0x004AEF50 (idb_functions.h:2293). Range
// [0x4AEF50,0x4AEFE0), 144 B, __thiscall, 1 stack arg, retn 4, returns the
// ADDRESS of the stored slot. The grow arm's copy loop RE-STAMPS each moved
// object's player_object_node back-pointer (@+0x68) when it still points at
// the old slot (asm 0x4AEF97-0x4AEFA1; the field = the runtime struct's
// RGE_Static_Object** player_object_node). No SEH (the plain null check).
// ----------------------------------------------------------------------------
RGE_Static_Object** __fastcall RGE_Player_Object_List__Add_node_new(
    RGE_Player_Object_List* this_, DWORD dummy, RGE_Static_Object* obj)
{
    (void)dummy;

    if (this_->Number_of_objects == this_->ListSize)                       // asm 0x4AEF5F-0x4AEF67
    {
        int newSize = this_->ListSize + this_->GrowSize;                   // asm 0x4AEF6C-0x4AEF6F
        RGE_Static_Object** newList = (RGE_Static_Object**)operator_new_internal(
            sizeof(RGE_Static_Object*) * newSize);                         // asm 0x4AEF73 lea/push; 0x4AEF7B call
        for (int i = 0; i < this_->Number_of_objects; ++i)                 // asm 0x4AEF83-0x4AEFA5 (the live reload)
        {
            RGE_Static_Object* moved = this_->List[i];                     // asm 0x4AEF8A
            newList[i] = moved;                                            // asm 0x4AEF8D
            if (moved->player_object_node == &this_->List[i])              // asm 0x4AEF97-0x4AEF9F (cmp [ecx+68h], ebp)
                moved->player_object_node = &newList[i];                   // asm 0x4AEFA1 (mov [ecx+68h], edx)
        }
        operator_delete_internal(this_->List);                           // asm 0x4AEFB0-0x4AEFB3
        this_->ListSize = newSize;                                       // asm 0x4AEFBF
        this_->List = newList;                                           // asm 0x4AEFC2
    }

    RGE_Static_Object** slot = &this_->List[this_->Number_of_objects];     // asm 0x4AEFC8-0x4AEFD2
    *slot = obj;                                                           // asm 0x4AEFD5
    ++this_->Number_of_objects;                                            // asm 0x4AEFDA-0x4AEFDE
    return slot;                                                           // asm eax = the slot address
}

// ----------------------------------------------------------------------------
// Remove_node - original @ 0x004AEFF0 (idb_functions.h:2294). Range
// [0x4AEFF0,0x4AF070), 128 B, __thiscall, 2 stack args (obj, node), retn 8.
// The DeletingAll guard (asm 0x4AEFF0-0x4AEFF8). The GIVEN-NODE path: node
// = a SLOT POINTER (the Add_node return) - the element index via the pointer
// difference (asm 0x4AF002-0x4AF006 sub + sar 2). The SEARCH path: the linear
// scan. Both removals: the swap-with-last + THE MOVED OBJECT'S back-pointer
// re-stamp through the re-read list (asm 0x4AF01D-0x4AF02B /
// 0x4AF061-0x4AF06B - the .c's second access form).
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__Remove_node_new(
    RGE_Player_Object_List* this_, DWORD dummy, RGE_Static_Object* obj, RGE_Static_Object** node)
{
    (void)dummy;

    if (this_->DeletingAll)                                                // asm 0x4AEFF0-0x4AEFF8
        return;

    if (node != 0)                                                         // asm 0x4AEFFB-0x4AEFFE
    {
        int index = (int)(node - this_->List);                             // asm 0x4AF002-0x4AF006 (sub; sar eax,2 - the element index)
        int newCount = this_->Number_of_objects - 1;                       // asm 0x4AF009-0x4AF00B
        this_->Number_of_objects = newCount;                               // asm 0x4AF00D
        if (index < newCount)                                              // asm 0x4AF010-0x4AF012
        {
            this_->List[index] = this_->List[newCount];                    // asm 0x4AF019
            this_->List[index]->player_object_node = &this_->List[index];  // asm 0x4AF01D-0x4AF02B (the list re-read per the .c/asm)
        }
        return;                                                            // asm 0x4AF02C
    }

    int count = this_->Number_of_objects;                                  // asm 0x4AF030
    if (count <= 0)                                                        // asm 0x4AF035-0x4AF037
        return;
    RGE_Static_Object** list = this_->List;                                // asm 0x4AF039

    int index = 0;
    while (list[index] != obj)                                             // asm 0x4AF043-0x4AF04E
    {
        ++index;
        if (index >= count)                                                // asm 0x4AF04C-0x4AF04E
            return;                                                        // asm 0x4AF04E-0x4AF051 (not found)
    }

    int newCount = count - 1;                                              // asm 0x4AF053
    this_->Number_of_objects = newCount;                                   // asm 0x4AF058
    if (index < newCount)                                                  // asm 0x4AF055-0x4AF05A
    {
        this_->List[index] = this_->List[newCount];                        // asm 0x4AF05D-0x4AF060
        this_->List[index]->player_object_node = &this_->List[index];      // asm 0x4AF064-0x4AF06B (the list re-read)
    }
}

// ----------------------------------------------------------------------------
// Save - original @ 0x004AF2F0 (idb_functions.h:2296). Range
// [0x4AF2F0,0x4AF348), 88 B, __thiscall, 1 stack arg, retn 4. The save
// symmetry with load_list: ListSize (4) / GrowSize (4) / per-object the
// save virtual (slot 40 = +0xA0, HOOKED - routes) / the 0 terminator byte.
// SAVE_UNIT_EXTRA BAKE: casts.cpp:606 writeSaveHook @0x4AF323 (the loop
// head) appended writeUnitExtra(obj, outfile) after each save call - the
// UNIT_EXTRA save-stream extension (the loader batch's readUnitExtra twin);
// the site retired in place. The count is LIVE-RELOADED per iteration.
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__Save_new(
    RGE_Player_Object_List* this_, DWORD dummy, int outfile)
{
    (void)dummy;

    char terminator = 0;                                                   // asm 0x4AF30B
    rge_write(outfile, &this_->ListSize, sizeof(this_->ListSize));         // asm 0x4AF303-0x4AF309
    rge_write(outfile, &this_->GrowSize, sizeof(this_->GrowSize));         // asm 0x4AF30D-0x4AF316

    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF320-0x4AF336 (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF324
        obj->save(outfile);                                                // asm 0x4AF329 (the slot-40 virtual - HOOKED, routes)
        writeUnitExtra(obj, outfile);                                      // SAVE_UNIT_EXTRA bake (casts.cpp:606 writeSaveHook @0x4AF323; the site retired)
    }

    rge_write(outfile, &terminator, sizeof(terminator));                   // asm 0x4AF337-0x4AF340 (the 0 type byte)
}

// ----------------------------------------------------------------------------
// rehook_list - original @ 0x004AF350 (idb_functions.h:2297). Range
// [0x4AF350,0x4AF375), 37 B, __thiscall, this-only. The rehook virtual walk
// (slot 39 = +0x9C, HOOKED - routes). The count LIVE-RELOADED per iteration.
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__rehook_list_new(RGE_Player_Object_List* this_)
{
    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF35D-0x4AF370 (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF361-0x4AF364
        obj->rehook();                                                     // asm 0x4AF366-0x4AF369 (the slot-39 virtual - HOOKED, routes)
    }
}

// ----------------------------------------------------------------------------
// Update - original @ 0x004AF380 (idb_functions.h:2298). Range
// [0x4AF380,0x4AF3D0), 80 B, __thiscall, this-only. The update virtual walk
// (slot 37 = +0x94, HOOKED - routes): TRUE -> recycle_out_of_game (slot 30 =
// +0x78, HOOKED - routes) and --i (the recycled object removed itself from
// the list, sliding the next element into slot i). The MouseSystem poll
// every 90 ITERATIONS (the counter increments per object, not per recycle).
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__Update_new(RGE_Player_Object_List* this_)
{
    int polled = 0;                                                        // asm ebx
    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF391-0x4AF3CB (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF394-0x4AF397
        if (obj->update())                                                 // asm 0x4AF399-0x4AF39C (the slot-37 virtual; test al,al)
        {
            obj->recycle_out_of_game();                                    // asm 0x4AF3A1-0x4AF3A4 (the slot-30 virtual)
            --i;                                                           // asm 0x4AF3A6 (the list shrank)
        }

        if (++polled > 90)                                                 // asm 0x4AF3AD-0x4AF3B1 (cmp ebx, 5Ah)
        {
            polled = 0;                                                    // asm 0x4AF3B6
            TMousePointer* mouse = *MouseSystem;                           // asm 0x4AF3B3 (the pointer-to-slot read)
            if (mouse != 0)                                                // asm 0x4AF3BB test ecx,ecx
                TMousePointer__Poll(mouse);                                // asm 0x4AF3BE (unowned - executes the original)
        }
    }
}

// ----------------------------------------------------------------------------
// find_by_master_ids - original @ 0x004AF3E0 (idb_functions.h:2299). Range
// [0x4AF3E0,0x4AF605), 549 B, __thiscall, 7 stack args, retn 1Ch. The
// two-master-id proximity query: the zone init (x/y > -1.0f ordered + the
// zone_obj non-null - the literal > MATCH rows, test ah,41h jnz targets the
// skip) via the u8 lookupZone constant; per object the two-id gate (movsx
// word @0x18), the certain_state gate (u8 @0x58), the AND-FORM SENTINEL PAIR
// (both x and y == -1.0f/NaN -> the immediate return - the y test only runs
// when x is the sentinel; asm 0x4AF4A7-0x4AF4B5 -> 0x4AF603; the X87_EQ_NAN
// forms - the .c's literal == renders diverge on NaN), the zone filter (the
// masked u8 lookupZone), the find_path REACHABILITY PROBE (the
// map_analysis_system @+0x74 via owner->world @+0x8C; the
// dest_target_radius = the two masters' radius_x @+0x3C sum, m32
// store-rounded; the u8 result - 0/1 = reachable), and the 53-bit scoring.
// THE SEH: the BPath unwind chunk 0x642B30 - the scoped __try/__except per
// the M11 form; BOTH arms destroy the path once. THE SCORING: dy*dy + dx*dx
// at 53-bit (the widen-before-op), compared UNROUNDED against the best; the
// best stored as FLOAT (the m32 store-round, rule (e)); the update gate =
// X87_EQ_NAN(best, -1.0f) || best > dist2 (the literal > MATCH row). The
// best/bestDist locals dissolve the asm's zone_obj ARG-SLOT reuse
// (0x4AF44A mov [zone_obj], -1.0). TRADE (trade.cpp:153/177 @0x4AF596/
// 0x4AF5EE) = THE DEAD MODULE (setTradeHooks commented at dllmain:344) - no
// bake, the vanilla semantics rule.
// ----------------------------------------------------------------------------
RGE_Static_Object* __fastcall RGE_Player_Object_List__find_by_master_ids_new(
    RGE_Player_Object_List* this_, DWORD dummy,
    int id1, int id2, float x, float y,
    unsigned __int8 certain_state, unsigned __int8 object_state,
    RGE_Static_Object* zone_obj)
{
    (void)dummy;

    int zone = -1;                                                         // asm 0x4AF454 or ebx,-1
    if (zone_obj != 0 && x > -1.0f && y > -1.0f)                           // asm 0x4AF3F1-0x4AF415 (the literal > MATCH rows)
        zone = RGE_Static_Object__lookupZone(zone_obj, (int)x, (int)y);    // asm 0x4AF421-0x4AF429 (the u8 constant - the zero-extend is the declared return)

    RGE_Static_Object* best = 0;                                           // asm var_48
    float bestDist = -1.0f;                                                // asm 0x4AF44A (the zone_obj arg-slot reuse dissolved)

    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF473-0x4AF5E4 (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF476-0x4AF47B
        int masterId = obj->master_obj->id;                                // asm 0x4AF47F-0x4AF484 (movsx word @0x18)
        if (masterId != id1 && masterId != id2)                            // asm 0x4AF486-0x4AF48D
            continue;
        if (certain_state != 0 && obj->object_state != object_state)       // asm 0x4AF490-0x4AF4A2 (the u8 object_state @0x58)
            continue;
        if (X87_EQ_NAN(x, -1.0f) && X87_EQ_NAN(y, -1.0f))                  // asm 0x4AF4A7-0x4AF4B5 (the ah,40h tests - the AND-form: the y test only runs when x is the sentinel)
            return obj;                                                    // asm 0x4AF603 (the immediate return)
        if (zone > -1)                                                     // asm 0x4AF4CD-0x4AF4CF
        {
            if (RGE_Static_Object__lookupZone(zone_obj, (int)obj->world_x, (int)obj->world_y) != zone)   // asm 0x4AF4D1-0x4AF4F2 (the u8 constant)
                continue;
        }

        bool reachable = true;                                             // the no-probe paths score (asm 0x4AF4FC/0x4AF511 jz -> the scoring)
        if (zone_obj != 0)                                                 // asm 0x4AF4FC-0x4AF4FE
        {
            RGE_Map_Analysis* ma = RGE_Map_Analysis_System__get_map_analysis(
                zone_obj->owner->world->map_analysis_system,               // asm 0x4AF506 (owner @0x18; world @+0x8C; map_analysis_system @+0x74)
                zone_obj->master_obj);                                     // asm 0x4AF4FF (master @0x14)
            if (ma != 0)                                                   // asm 0x4AF511
            {
                // the BPath raw-storage pattern (the canQuickPath precedent; the const member deletes the default ctor)
                alignas(alignof(BPath)) unsigned char pathStorage[sizeof(BPath)];
                BPath* path = (BPath*)pathStorage;
                BPath__BPath(path, -1);                                    // asm 0x4AF522-0x4AF527
                unsigned __int8 reach = 0;
                __try {
                    float destTargetRadius = (float)(obj->master_obj->radius_x + zone_obj->master_obj->radius_x);   // asm 0x4AF52F-0x4AF53D (fld/fadd; the m32 store-round)
                    reach = RGE_Map_Analysis__find_path(
                        ma, path,
                        zone_obj->world_x, zone_obj->world_y,              // asm 0x4AF548/0x4AF551 (sx/sy @0x48/0x4C)
                        obj->world_x, obj->world_y,                        // asm 0x4AF544/0x4AF54B (dx/dy @0x48/0x4C)
                        destTargetRadius,
                        0.0f, 0, 0, 0);                                    // asm 0x4AF530-0x4AF543 (the dest_radius float bits / player / exclusion_num / the NULL exclusion)
                }
                __except (BPath__destructor(path), EXCEPTION_CONTINUE_SEARCH) {
                }
                BPath__destructor(path);                                   // asm 0x4AF585/0x4AF58F-0x4AF591 (BOTH arms destroy once)
                reachable = (reach == 0 || reach == 1);                    // asm 0x4AF559-0x4AF561 (the u8 result; jz/cmp 1/jz)
            }
        }

        if (!reachable)
            continue;                                                      // asm 0x4AF598 jmp loc_4AF5DC (the unreachable probe skips the scoring)

        double dy = (double)y - obj->world_y;                              // asm 0x4AF59D fld y/fsub [esi+4Ch] (the 53-bit)
        double dx = (double)x - obj->world_x;                              // asm 0x4AF593 fld x/fsub [esi+48h]
        double dist2 = dy * dy + dx * dx;                                  // asm 0x4AF5A5-0x4AF5B3 (the dy-square first, then the dx-square add)
        if (X87_EQ_NAN(bestDist, -1.0f) || bestDist > dist2)               // asm 0x4AF5B7-0x4AF5C9 (the ah,40h {==,NaN} update arm; the fcomp st(1) ah,41h jnz = the skip - the literal > MATCH row)
        {
            bestDist = (float)dist2;                                       // asm 0x4AF5D0 fstp (the m32 store-round, rule (e))
            best = obj;                                                    // asm 0x4AF5D5
        }
    }

    return best;                                                           // asm 0x4AF5EA mov eax,[var_48]
}

// ----------------------------------------------------------------------------
// find_by_master_id - original @ 0x004AF610 (idb_functions.h:2300). Range
// [0x4AF610,0x4AF781), 369 B, __thiscall, 7 stack args, retn 1Ch. The single
// master-id variant + THE SKIP-ID EXCLUSION (skipId == -1 passes, skipId ==
// the object's runtime id @0x10 skips - asm 0x4AF6B5-0x4AF6C3) + THE OR-FORM
// SENTINEL (x == -1.0f/NaN -> the immediate return UNYONGLING the y test;
// asm 0x4AF6C5-0x4AF6DE -> 0x4AF778) + the zone filter + the same scoring
// chain (no probe, no BPath).
// ----------------------------------------------------------------------------
RGE_Static_Object* __fastcall RGE_Player_Object_List__find_by_master_id_new(
    RGE_Player_Object_List* this_, DWORD dummy,
    int id, float x, float y,
    unsigned __int8 certain_state, unsigned __int8 object_state,
    RGE_Static_Object* zone_obj, int skipId)
{
    (void)dummy;

    int zone = -1;                                                         // asm 0x4AF667
    if (zone_obj != 0 && x > -1.0f && y > -1.0f)                           // asm 0x4AF611-0x4AF635
        zone = RGE_Static_Object__lookupZone(zone_obj, (int)x, (int)y);    // asm 0x4AF641-0x4AF649 (the u8 constant)

    RGE_Static_Object* best = 0;                                           // asm var_4
    float bestDist = -1.0f;                                                // asm var_8 (0x4AF65E)

    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF683-0x4AF76C (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF686-0x4AF689
        if (obj->master_obj->id != id)                                     // asm 0x4AF68B-0x4AF692 (movsx word @0x18)
            continue;
        if (certain_state != 0 && obj->object_state != object_state)       // asm 0x4AF694-0x4AF6A6
            continue;
        if (skipId != -1 && skipId == obj->id)                             // asm 0x4AF6B5-0x4AF6C3 (the runtime id @0x10 dword cmp; the exclusion)
            continue;
        if (X87_EQ_NAN(x, -1.0f))                                          // asm 0x4AF6C5-0x4AF6D1 (the ah,40h jnz -> the return - the OR-form)
            return obj;                                                    // asm 0x4AF778
        if (X87_EQ_NAN(y, -1.0f))                                          // asm 0x4AF6D2-0x4AF6DE
            return obj;                                                    // asm 0x4AF778
        if (zone > -1)                                                     // asm 0x4AF6E0-0x4AF6E2
        {
            if (RGE_Static_Object__lookupZone(zone_obj, (int)obj->world_x, (int)obj->world_y) != zone)
                continue;                                                  // asm 0x4AF712-0x4AF716
        }

        double dy = (double)y - obj->world_y;                              // asm 0x4AF71D-0x4AF720
        double dx = (double)x - obj->world_x;                              // asm 0x4AF718-0x4AF71B
        double dist2 = dy * dy + dx * dx;                                  // asm 0x4AF723-0x4AF731
        if (X87_EQ_NAN(bestDist, -1.0f) || bestDist > dist2)               // asm 0x4AF735-0x4AF747
        {
            bestDist = (float)dist2;                                       // asm 0x4AF752 fstp (the store-round)
            best = obj;                                                    // asm 0x4AF757
        }
    }

    return best;                                                           // asm 0x4AF76A mov eax,[var_4]
}

// ----------------------------------------------------------------------------
// find_by_id - original @ 0x004AF790 (idb_functions.h:2301). Range
// [0x4AF790,0x4AF7C2), 50 B, __thiscall, 1 stack arg, retn 4. The runtime-id
// scan (dword cmp @0x10). THE ONLY WALK THAT SNAPSHOTTS THE COUNT at the
// head (asm 0x4AF793 mov edx,[ecx+8], NOT re-read per iteration - the
// snapshot local is faithful).
// ----------------------------------------------------------------------------
RGE_Static_Object* __fastcall RGE_Player_Object_List__find_by_id_new(
    RGE_Player_Object_List* this_, DWORD dummy, int id)
{
    (void)dummy;

    int count = this_->Number_of_objects;                                  // asm 0x4AF793 (SNAPSHOTTED - not re-read)
    RGE_Static_Object** list = this_->List;                                // asm 0x4AF79E

    for (int i = 0; i < count; ++i)                                        // asm 0x4AF7A5-0x4AF7B2
    {
        RGE_Static_Object* obj = list[i];                                  // asm 0x4AF7A5 mov ebx,[ecx]
        if (obj->id == id)                                                 // asm 0x4AF7AC (cmp [ebx+10h], edi - the dword)
            return obj;                                                    // asm 0x4AF7BC-0x4AF7C0
    }
    return 0;                                                              // asm 0x4AF7B4-0x4AF7B6
}

// ----------------------------------------------------------------------------
// find_by_group - original @ 0x004AF7D0 (idb_functions.h:2302). Range
// [0x4AF7D0,0x4AF937), 359 B, __thiscall, 6 stack args, retn 18h. The
// object_group variant (movsx word @0x1E) + THE NULL-OBJECT SKIP (only this
// find has it, asm 0x4AF84B test esi,esi) + THE OR-FORM SENTINEL (x == -1.0f
// returns IMMEDIATELY without the y test; asm 0x4AF87B-0x4AF894) + the zone
// filter + the same 53-bit scoring chain (no probe).
// ----------------------------------------------------------------------------
RGE_Static_Object* __fastcall RGE_Player_Object_List__find_by_group_new(
    RGE_Player_Object_List* this_, DWORD dummy,
    int group, float x, float y,
    unsigned __int8 certain_state, unsigned __int8 object_state,
    RGE_Static_Object* zone_obj)
{
    (void)dummy;

    int zone = -1;                                                         // asm 0x4AF827
    if (zone_obj != 0 && x > -1.0f && y > -1.0f)                           // asm 0x4AF7D0-0x4AF7F4
        zone = RGE_Static_Object__lookupZone(zone_obj, (int)x, (int)y);    // asm 0x4AF800-0x4AF808 (the u8 constant)

    RGE_Static_Object* best = 0;                                           // asm var_4
    float bestDist = -1.0f;                                                // asm var_8 (0x4AF83F)

    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF843-0x4AF91B (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF846-0x4AF849
        if (obj == 0)                                                      // asm 0x4AF84B (THE NULL-OBJECT SKIP - only this find)
            continue;
        if (obj->master_obj->object_group != group)                        // asm 0x4AF84D-0x4AF859 (movsx word @0x1E)
            continue;
        if (certain_state != 0 && obj->object_state != object_state)       // asm 0x4AF85B-0x4AF873 (the u8 forms)
            continue;
        if (X87_EQ_NAN(x, -1.0f))                                          // asm 0x4AF87B-0x4AF887 (the ah,40h jnz -> the return - the OR-form, the y untested)
            return obj;                                                    // asm 0x4AF92E
        if (X87_EQ_NAN(y, -1.0f))                                          // asm 0x4AF888-0x4AF894
            return obj;                                                    // asm 0x4AF92E
        if (zone > -1)                                                     // asm 0x4AF896-0x4AF898
        {
            if (RGE_Static_Object__lookupZone(zone_obj, (int)obj->world_x, (int)obj->world_y) != zone)
                continue;                                                  // asm 0x4AF8C8-0x4AF8CC
        }

        double dy = (double)y - obj->world_y;                              // asm 0x4AF8D1-0x4AF8D4
        double dx = (double)x - obj->world_x;                              // asm 0x4AF8CC-0x4AF8CF
        double dist2 = dy * dy + dx * dx;                                  // asm 0x4AF8D7-0x4AF8E5
        if (X87_EQ_NAN(bestDist, -1.0f) || bestDist > dist2)               // asm 0x4AF8E9-0x4AF8FB
        {
            bestDist = (float)dist2;                                       // asm 0x4AF908 fstp (the store-round)
            best = obj;                                                    // asm 0x4AF90D
        }
    }

    return best;                                                           // asm 0x4AF920 mov eax,[var_4]
}

// ----------------------------------------------------------------------------
// RemoveAllObjects - original @ 0x004AF940 (idb_functions.h:2303). Range
// [0x4AF940,0x4AF975), 53 B, __thiscall, this-only. DeletingAll = 1, the
// delete walk (the count LIVE-RELOADED per iteration, asm 0x4AF962), then
// DeletingAll = 0 and Number_of_objects = 0. NO array free, NO vfptr store
// (the faithful asymmetry vs the destructor).
// ----------------------------------------------------------------------------
void __fastcall RGE_Player_Object_List__RemoveAllObjects_new(RGE_Player_Object_List* this_)
{
    this_->DeletingAll = 1;                                                // asm 0x4AF951
    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF954-0x4AF96B (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF957-0x4AF95A
        if (obj != 0)                                                      // asm 0x4AF95C cmp ecx, ebx(0)
            obj->vector_deleting_destructor(1);                            // asm 0x4AF95E-0x4AF961
    }
    this_->DeletingAll = 0;                                                // asm 0x4AF96C
    this_->Number_of_objects = 0;                                          // asm 0x4AF971
}

// ----------------------------------------------------------------------------
// Count - original @ 0x004AF980 (idb_functions.h:2304). Range
// [0x4AF980,0x4AFAD7), 343 B, __thiscall, 10 stack args, retn 2Ch. The New
// Object_List Count twin (the same state/id/group/type compound - the dead
// id re-test at 0x4AF9F9 per the IDA note) plus: THE INSIDE_OBJ BRANCH (the
// rect reads the CONTAINER's world_x/world_y @0x48/0x4C when the object is
// garrisoned - asm 0x4AFA1C-0x4AFA4F; x1 < 0 skips the rect in both
// branches) and THE IS_POWERED GATE (the slot-21 virtual, arg 1, the u8
// result - asm 0x4AFA82-0x4AFA8E - HOOKED, routes). COUNT_OBJECTS_LIMIT
// BAKE: conditions.cpp:912 count_objects_limit_normal @0x4AFAA9 - the
// 5400-result cap (cmp ecx, 5400; jge stop = the epilogue with the current
// result); the site retired in place. RESTRUCTURE (rule-permitted): the
// entry guard Number <= 0 -> return 0 (asm 0x4AF9A2 jle) is subsumed by the
// loop condition; collapsed. The count is LIVE-RELOADED per iteration.
// ----------------------------------------------------------------------------
int __fastcall RGE_Player_Object_List__Count_new(
    RGE_Player_Object_List* this_, DWORD dummy,
    int id, int group, int state, int x1, int y1, int x2, int y2, int type,
    RGE_Static_Object** object1, char unk)
{
    (void)dummy;

    int found = 0;                                                         // asm result (0x4AF99B)
    RGE_Static_Object** cursor = object1;                                  // asm vector_ptr (0x4AF9AE)

    for (int i = 0; i < this_->Number_of_objects; ++i)                     // asm 0x4AF9AE-0x4AFAB2 (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                           // asm 0x4AF9AF-0x4AF9B4

        if (state >= 0 && obj->object_state != state)                      // asm 0x4AF9B8-0x4AF9C6 (the u8 object_state @0x58)
            continue;

        if (id >= 0)                                                       // asm 0x4AF9C9-0x4AF9D0
        {
            if (obj->master_obj->id != id)                                 // asm 0x4AF9D3-0x4AF9DA (movsx word @0x18)
                continue;
        }
        else
        {
            if (group >= 0 && obj->master_obj->object_group != group)      // asm 0x4AF9E2-0x4AF9F2 (movsx word @0x1E)
                continue;
            if (group < 0 && type >= 0                                     // asm 0x4AF9F9-0x4AFA18 (the OR-term compound; combat_level u8 @0x9C)
                && obj->master_obj->combat_level != type)
                continue;
        }

        RGE_Static_Object* container = obj->inside_obj;                    // asm 0x4AFA1C (inside_obj @0x2C)
        int fx;
        int fy;
        bool inRect;
        if (container != 0)                                                // asm 0x4AFA1F-0x4AFA21 (the rect reads the CONTAINER's coords)
        {
            fx = (int)container->world_x;                                  // asm 0x4AFA28-0x4AFA2B (fld [edi+48h]; __ftol)
            fy = (int)container->world_y;                                  // asm 0x4AFA33-0x4AFA36 (fld [edi+4Ch]; __ftol)
            inRect = (fx >= x1 && fy >= y1 && fx <= x2 && fy <= y2);       // asm 0x4AFA2F-0x4AFA4D (the jl/jl/jg skips + the jle match)
        }
        else
        {
            fx = (int)obj->world_x;                                        // asm 0x4AFA56-0x4AFA59
            fy = (int)obj->world_y;                                        // asm 0x4AFA61-0x4AFA64
            inRect = (fx >= x1 && fy >= y1 && fx <= x2 && fy <= y2);       // asm 0x4AFA5B-0x4AFA7B
        }
        if (x1 >= 0 && !inRect)                                            // asm 0x4AFA24/0x4AFA53 (the x1 < 0 skip in BOTH branches)
            continue;

        if (unk != 0)                                                      // asm 0x4AFA7D-0x4AFA80 (the byte arg)
        {
            if (!obj->is_powered(1))                                       // asm 0x4AFA82-0x4AFA8E (the slot-21 virtual, push 1; the u8 result - HOOKED, routes)
                continue;
        }

        if (object1 != 0)                                                  // asm 0x4AFA92-0x4AFA98
            *cursor = obj;                                                 // asm 0x4AFA9A-0x4AFA9E (through the cursor)
        ++found;                                                           // asm 0x4AFAA4-0x4AFAAC
        ++cursor;                                                          // asm 0x4AFAA9
        if (found >= 5400)                                                 // COUNT_OBJECTS_LIMIT bake (conditions.cpp:912 @0x4AFAA9 - cmp ecx, 5400; jge stop; the site retired)
            break;                                                          // asm -> 0x004AFACC (the epilogue with the current result)
    }

    return found;                                                           // asm 0x4AFAC6 mov eax,[result]
}

// ============ THE INSTALLER ============
void install_RGE_Player_Object_List()
{
    setHook((void*)0x004AF080, RGE_Player_Object_List__Load_new);          // the loader batch (2026-11-30)
    setHook((void*)0x004AEE40, RGE_Player_Object_List__RGE_Player_Object_List_new);
    setHook((void*)0x004AEE80, RGE_Player_Object_List__load_list_new);
    setHook((void*)0x004AEF00, RGE_Player_Object_List__destructor_new);
    setHook((void*)0x004AEF50, RGE_Player_Object_List__Add_node_new);
    setHook((void*)0x004AEFF0, RGE_Player_Object_List__Remove_node_new);
    setHook((void*)0x004AF2F0, RGE_Player_Object_List__Save_new);
    setHook((void*)0x004AF350, RGE_Player_Object_List__rehook_list_new);
    setHook((void*)0x004AF380, RGE_Player_Object_List__Update_new);
    setHook((void*)0x004AF3E0, RGE_Player_Object_List__find_by_master_ids_new);
    setHook((void*)0x004AF610, RGE_Player_Object_List__find_by_master_id_new);
    setHook((void*)0x004AF790, RGE_Player_Object_List__find_by_id_new);
    setHook((void*)0x004AF7D0, RGE_Player_Object_List__find_by_group_new);
    setHook((void*)0x004AF940, RGE_Player_Object_List__RemoveAllObjects_new);
    setHook((void*)0x004AF980, RGE_Player_Object_List__Count_new);
}
#pragma float_control(pop)                     // the file-wide precise bracket end