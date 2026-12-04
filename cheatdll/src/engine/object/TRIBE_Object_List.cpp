#include "stdafx.h"
#include "RGE_Master_Static_Object.h"

extern void __stdcall readUnitExtra(RGE_Static_Object* unit, int stream);
extern void __stdcall writeUnitExtra(RGE_Static_Object* unit, int stream);

// ============================================================================
// TRIBE_Object_List.cpp - the TRIBE-tier save-game factory (the loader
// decode batch, 2026-11-30). The class is a one-member Vtbl wrapper over
// the RGE_Player_Object_List layout (idb_types.h:27647-27665: identical
// fields; the Vtbl carries exactly Load) - the TRIBE_Player ctor builds
// its lists through TRIBE_Object_List__TRIBE_Object_List (base list ctor
// + the TRIBE vftable store, asm 0x5CD5B4), so the save/load loop's
// virtual slot-0 dispatch lands here for TRIBE lists and handles the two
// TRIBE-only runtime tiers itself.
// ============================================================================

// ----------------------------------------------------------------------------
// TRIBE_Object_List::Load - the TRIBE tier factory. Original: @ 0x005CD5C0
// (idb_functions.h:5180). Range [0x5CD5C0, 0x5CD681) + the SEH funclet
// chunk 0x646900 (2 operator_delete folds), void, retn 0Ch (3 stack args),
// ABI __thiscall. Decode (asm 0x5CD5D9-0x5CD681): type 70 ->
// operator_new(0x1C4) + TRIBE_Combat_Object3(obj, infile, world, 1)
// (owned/hooked, batch 1b-5); type 80 -> operator_new(0x278) +
// TRIBE_Building_Object3(obj, infile, world, 1) (owned/hooked, batch 1b-6);
// every other type falls through to RGE_Player_Object_List::Load via the
// asm's DIRECT call @0x5CD5EC (the hooked constant -> routes per the
// hook-routing ruling; the cross-class cast - the list structs are
// unrelated C++ types with identical layouts). this_ is never
// dereferenced (the registration happens in the ctor_read/setup_read
// chain, asm 0x54C7AB). Allocation-unwind folds written as scoped
// __try/__except per arm (the addMove precedent). Exit-path inventory:
// ONE asm epilogue (retn 0Ch @0x5CD681); every written path reaches the
// function end. Both allocation sizes = the DECOMP_HIERARCHY runtime
// sizeofs (452 = 0x1C4, 632 = 0x278).
// ----------------------------------------------------------------------------
void __fastcall TRIBE_Object_List__Load_new(TRIBE_Object_List* this_, DWORD dummy,
                                            unsigned __int8 object_type, int infile,
                                            RGE_Game_World* world)
{
    (void)this_;   // the original never dereferences its list
    (void)dummy;   // __fastcall register-arg absorb (the original carries 3 stack args)

    switch (object_type)
    {
        case RGE_MASTER_TYPE_COMBAT:   // 70
        {
            TRIBE_Combat_Object* obj = (TRIBE_Combat_Object*)operator_new_internal(sizeof(TRIBE_Combat_Object));   // asm 0x5CD643 push 1C4h
            __try {
                if (obj != 0)   // asm 0x5CD654 test eax,eax; jz epilogue
                {
                    TRIBE_Combat_Object__TRIBE_Combat_Object3(obj, infile, world, 1);   // asm 0x5CD66E (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_BUILDING:   // 80
        {
            TRIBE_Building_Object* obj = (TRIBE_Building_Object*)operator_new_internal(sizeof(TRIBE_Building_Object));   // asm 0x5CD602 push 278h
            __try {
                if (obj != 0)
                {
                    TRIBE_Building_Object__TRIBE_Building_Object3(obj, infile, world, 1);   // asm 0x5CD62D (hooked, routes)
                    readUnitExtra((RGE_Static_Object*)obj, infile);
                }
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        default:
            RGE_Player_Object_List__Load((RGE_Player_Object_List*)this_, object_type, infile, world);   // asm 0x5CD5EC (hooked constant -> routes)
            break;
    }
}

// ============================================================================
// BATCH N4 (2026-12-04): THE CTOR - THE TIER COMPLETE (2/2). The derived
// ctor over the identical flat layout: the base RGE_Player_Object_List ctor
// (HOOKED - routes per the hook-routing ruling) then the vfptr swap. The
// callers: TRIBE_Player__TRIBE_Player2+1C0/+1FD (unowned - the entry-hook
// coverage); the constructed lists carry the TRIBE vtable, so the save/load
// loop's virtual slot-0 dispatch lands in the owned Load_new (the type-70/80
// factory). The two-pass bar: 29 B, single-pass.
// ============================================================================

// the game's own vftable (.rdata:006677FC; slot 0 = the original Load entry)
static TRIBE_Object_ListVtbl* const rge_tribe_object_list_vftable = (TRIBE_Object_ListVtbl*)0x006677FC;

// ----------------------------------------------------------------------------
// ctor - original @ 0x005CD5A0 (idb_functions.h:5178-region). Range
// [0x5CD5A0,0x5CD5BD), 29 B, __thiscall, 2 stack args, retn 8, returns this.
// The base RGE_Player_Object_List ctor (asm 0x5CD5AF - HOOKED, routes; the
// cross-class cast: the unrelated C++ types with the identical layouts) then
// the vfptr store (asm 0x5CD5B4 - the swap AFTER the base ctor, the
// derived-ctor form). No field work of its own - the base ctor inits the
// whole block.
// ----------------------------------------------------------------------------
TRIBE_Object_List* __fastcall TRIBE_Object_List__TRIBE_Object_List_new(
    TRIBE_Object_List* this_, DWORD dummy, int InitialSize, int growSize)
{
    (void)dummy;   // __fastcall register-arg absorb (the original carries 2 stack args)

    RGE_Player_Object_List__RGE_Player_Object_List(
        (RGE_Player_Object_List*)this_, InitialSize, growSize);        // asm 0x5CD5A7-0x5CD5AF (HOOKED - routes)
    this_->vfptr = rge_tribe_object_list_vftable;                      // asm 0x5CD5B4 (the vfptr swap)
    return this_;                                                      // asm 0x5CD5BA-0x5CD5BC
}

// ============ THE INSTALLER ============
void install_TRIBE_Object_List()
{
    setHook((void*)0x005CD5C0, TRIBE_Object_List__Load_new);
    setHook((void*)0x005CD5A0, TRIBE_Object_List__TRIBE_Object_List_new);
}
