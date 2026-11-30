#include "stdafx.h"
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

// ============ THE INSTALLER ============
void install_RGE_Player_Object_List()
{
    setHook((void*)0x004AF080, RGE_Player_Object_List__Load_new);
}
