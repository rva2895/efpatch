#include "stdafx.h"
#include "RGE_Master_Static_Object.h"

// ============================================================================
// RGE_Object_List.cpp - the world-side linked-node object list (batch N2).
// The class = {vfptr, RGE_Object_Node *list, __int16 number_of_objects,
// RGE_Object_Node *next_node} (idb_types.h:2354) over the node struct
// {node, next, prev, centered} (:4942, 16 B) - UNRELATED to the flat-array
// RGE_New_Object_List family. The world-level lists: the RGE_Game_World
// reusable_*_objects recycle pools (operator_new(0x10) each, the world ctor),
// wonders (+0x2C0), relic_list, gate_list, TRIBE_Gaia creatures[5]. The
// callers: add_node/remove_node/find_by_id from the OWNED Building tier
// (setup/setup_read/destructor/recycle - the wonder machinery, the idb
// constants route per the hook-routing ruling); the ctor/dtor from the
// unowned TRIBE_Player ctor/destructor (entry-hook coverage); load = the
// vtable slot 0 dispatched by the world loader. Decode-then-convert route:
// free functions under the per-function battery; the class converts at
// surface completion. The vftable stored by the ctor/dtor = the GAME'S OWN
// table (.rdata:0065C4A4) as the cpp-local typed constant - the slot-0 E9
// hook lives at the load entry, the mixed-phase neutrality holds (this class
// is unconverted; the emitted-vftable step belongs to its conversion).
// ============================================================================

// the game's own vftable (.rdata:0065C4A4; slot 0 = the original load entry)
static RGE_Object_ListVtbl* const rge_object_list_vftable = (RGE_Object_ListVtbl*)0x0065C4A4;

// ----------------------------------------------------------------------------
// ctor - original @ 0x004AEA00 (idb_functions.h:2282 - the owner-corrected
// prototype: returns this, RGE_Object_List*; the asm's mov eax,ecx at the
// head + the bare retn leave eax = this at the exit). Range
// [0x4AEA00,0x4AEA14), 20 B, __thiscall, this-only, retn 0. Four stores per
// asm 0x4AEA06-0x4AEA11: vfptr, list = 0, number_of_objects (WORD) = 0,
// next_node = 0.
// ----------------------------------------------------------------------------
RGE_Object_List* __fastcall RGE_Object_List__RGE_Object_List_new(RGE_Object_List* this_)
{
    this_->vfptr = rge_object_list_vftable;                    // asm 0x4AEA06
    this_->list = 0;                                           // asm 0x4AEA0B
    this_->number_of_objects = 0;                              // asm 0x4AEA0D (word ptr [eax+8], cx)
    this_->next_node = 0;                                      // asm 0x4AEA11
    return this_;                                              // asm 0x4AEA14 retn (eax = this)
}

// ----------------------------------------------------------------------------
// destructor - original @ 0x004AEA20 (idb_functions.h:2283). Range
// [0x4AEA20,0x4AEA6D), 77 B, __thiscall, this-only. The vfptr store FIRST
// (asm 0x4AEA2A), then walk 1 deletes every node's object through the slot-0
// virtual (asm 0x4AEA3C call dword ptr [edx], flags = 1 - the named virtual
// form, the sanctioned 16.1a dispatch). Walk 2 frees the node AFTER the head
// each iteration and re-reads this->list fresh per loop (asm 0x4AEA4F-
// 0x4AEA5B) - THE ORIGINAL'S OWN SHAPE: the head node's block is never freed
// here (faithful quirk, the .c agrees). Tail: number_of_objects (WORD) = 0.
// ----------------------------------------------------------------------------
void __fastcall RGE_Object_List__destructor_new(RGE_Object_List* this_)
{
    this_->vfptr = rge_object_list_vftable;                    // asm 0x4AEA2A

    for (RGE_Object_Node* n = this_->list; n != 0; n = n->next)   // asm 0x4AEA2D-0x4AEA46
    {
        if (n->node != 0)                                      // asm 0x4AEA36 test eax,eax
            n->node->vector_deleting_destructor(1);            // asm 0x4AEA3B-0x4AEA3E (push 1; call [vfptr+0])
    }

    while (this_->list != 0)                                   // asm 0x4AEA48-0x4AEA4E
    {
        RGE_Object_Node* next = this_->list->next;             // asm 0x4AEA4F-0x4AEA52 (the head->next; NOT the head)
        free_internal(next);                                   // asm 0x4AEA55 call _free (the game's free -> the wrapper)
        this_->list = next;                                    // asm 0x4AEA5B
    }

    this_->number_of_objects = 0;                              // asm 0x4AEA65 (word ptr [edi+8], 0)
}

// ----------------------------------------------------------------------------
// removeAllObjects - original @ 0x004AEA70 (idb_functions.h:2284). Range
// [0x4AEA70,0x4AEAA8), 56 B, __thiscall, this-only. The object-deletion walk
// (the vanilla deletes each node's object through the slot-0 virtual, asm
// 0x4AEA76-0x4AEA90, and does NOT free the node blocks - no _free in the
// range; the vfptr is not re-stored either). REMOVEALL_FREE_NODES BAKE:
// miscbugfix.cpp:592 (hooked at :946, retired in place) is a full
// reimplementation that ALSO frees every node block in the same walk - the
// shipped behavior folds the patch (the mandatory-bake rule; the vanilla
// leak was the patch's fix target). The clears: list / number_of_objects /
// next_node = 0.
// ----------------------------------------------------------------------------
void __fastcall RGE_Object_List__removeAllObjects_new(RGE_Object_List* this_)
{
    for (RGE_Object_Node* n = this_->list; n != 0; )              // asm 0x4AEA76-0x4AEA90 (the delete walk)
    {
        if (n->node != 0)                                      // asm 0x4AEA80 test eax,eax
            n->node->vector_deleting_destructor(1);            // asm 0x4AEA85-0x4AEA88 (push 1; call [vfptr+0])
        RGE_Object_Node* cur = n;
        n = n->next;
        free_internal(cur);                                    // REMOVEALL_FREE_NODES bake (miscbugfix.cpp:592; the vanilla does NOT free the node blocks)
    }

    this_->list = 0;                                           // asm 0x4AEA93
    this_->number_of_objects = 0;                              // asm 0x4AEA98
    this_->next_node = 0;                                      // asm 0x4AEA9D
}

// ----------------------------------------------------------------------------
// empty_list - original @ 0x004AEAB0 (idb_functions.h:2285). Range
// [0x4AEAB0,0x4AEAE3), 51 B, __thiscall, this-only. Frees EVERY NODE ITSELF
// while walking (asm 0x4AEABB-0x4AEBE: next read first, the CURRENT node
// freed - the destructor's head-leak quirk does NOT exist here), then the
// three clears. No vfptr store, no object deletes.
// ----------------------------------------------------------------------------
void __fastcall RGE_Object_List__empty_list_new(RGE_Object_List* this_)
{
    for (RGE_Object_Node* n = this_->list; n != 0; )              // asm 0x4AEABB-0x4AEBCC
    {
        RGE_Object_Node* next = n->next;                       // asm 0x4AEABB mov esi,[eax+4]
        free_internal(n);                                      // asm 0x4AEB1D call _free (the CURRENT node)
        n = next;                                              // asm 0x4AEBE mov eax,esi
    }

    this_->list = 0;                                           // asm 0x4AEACE
    this_->number_of_objects = 0;                              // asm 0x4AEAD3
    this_->next_node = 0;                                      // asm 0x4AEAD8
}

// ----------------------------------------------------------------------------
// add_node - original @ 0x004AEAF0 (idb_functions.h:2286). Range
// [0x4AEAF0,0x4AEB2C), 60 B, __thiscall, 1 stack arg, retn 4. calloc(1, 16)
// = one RGE_Object_Node -> the wrapper (asm 0x4AEAFC call _calloc); null ->
// return null (asm 0x4AEB05 retn 4). The prepend: prev = 0 (asm [eax+8]),
// next = list (asm [eax+4]), the old head's prev back-link (guarded,
// asm 0x4AEB15), node = obj (asm 0x4AEB1E), number++ (WORD, asm 0x4AEB28
// inc word ptr [esi+8]), list = the new node. NO SEH (the plain null check).
// ----------------------------------------------------------------------------
RGE_Object_Node* __fastcall RGE_Object_List__add_node_new(
    RGE_Object_List* this_, DWORD dummy, RGE_Static_Object* obj)
{
    (void)dummy;

    RGE_Object_Node* node = (RGE_Object_Node*)calloc_internal(1, sizeof(RGE_Object_Node));   // asm 0x4AEAF6 push 10h/1; 0x4AEAFF call _calloc
    if (node == 0)                                             // asm 0x4AEB03 test eax,eax
        return 0;                                              // asm 0x4AEB05

    node->prev = 0;                                            // asm 0x4AEB0D (dword [eax+8], 0)
    node->next = this_->list;                                  // asm 0x4AEB0A
    if (this_->list != 0)                                      // asm 0x4AEB12 test ecx,ecx
        this_->list->prev = node;                              // asm 0x4AEB15
    node->node = obj;                                          // asm 0x4AEB1E-0x4AEB21
    ++this_->number_of_objects;                                // asm 0x4AEB28 (inc word ptr [esi+8])
    this_->list = node;                                        // asm 0x4AEB2A
    return node;                                               // asm eax = the node
}

// ----------------------------------------------------------------------------
// remove_node - original @ 0x004AEB30 (idb_functions.h:2287). Range
// [0x4AEB30,0x4AEB96), 102 B, __thiscall, 2 stack args (obj, node), retn 8.
// The empty-list exit (asm 0x4AEB3C); a GIVEN node skips the search
// (asm 0x4AEB43-0x4AEB46 jnz loc_4AEB59); else the head compare then the
// next-chain walk (asm 0x4AEB4C-0x4AEB58, not-found exits). The unlink at
// loc_4AEB5B-0x4AEB8D: the iterator fix (target == next_node -> next_node =
// target->next), the prev->next / list head fix, the next->prev back-link,
// free(target), number-- (WORD).
// ----------------------------------------------------------------------------
void __fastcall RGE_Object_List__remove_node_new(
    RGE_Object_List* this_, DWORD dummy, RGE_Static_Object* obj, RGE_Object_Node* node)
{
    (void)dummy;

    RGE_Object_Node* walk = this_->list;                       // asm 0x4AEB37
    if (walk == 0)                                             // asm 0x4AEB3A-0x4AEB3C
        return;

    if (node != 0)                                             // asm 0x4AEB40-0x4AEB46 (the given node skips the search)
    {
        walk = node;                                           // asm 0x4AEB59
    }
    else
    {
        while (walk->node != obj)                              // asm 0x4AEB49 (the head compare) + 0x4AEB53 (the chain compare)
        {
            walk = walk->next;                                 // asm 0x4AEB4C
            if (walk == 0)                                     // asm 0x4AEB4F-0x4AEB51
                return;                                        // asm 0x4AEB51 (not found)
        }
    }

    if (walk == this_->next_node)                              // asm 0x4AEB5B-0x4AEB5D (the iterator fix)
        this_->next_node = walk->next;                         // asm 0x4AEB5F-0x4AEB64
    if (walk->prev != 0)                                       // asm 0x4AEB66-0x4AEB69
        walk->prev->next = walk->next;                         // asm 0x4AEB6B-0x4AEB6E
    else
        this_->list = walk->next;                              // asm 0x4AEB75-0x4AEB78
    if (walk->next != 0)                                       // asm 0x4AEB7B-0x4AEB7E
        walk->next->prev = walk->prev;                         // asm 0x4AEB80-0x4AEB83
    free_internal(walk);                                       // asm 0x4AEB88 call _free
    --this_->number_of_objects;                                // asm 0x4AEB90 (dec word ptr [esi+8])
}

// ----------------------------------------------------------------------------
// find_by_id - original @ 0x004AEBA0 (idb_functions.h:2288). Range
// [0x4AEBA0,0x4AEBC4), 36 B, __thiscall, 1 stack arg, retn 4. The walk skips
// null objects and compares the RUNTIME id (@0x10, INT - dword cmp, asm
// 0x4AEBB0 cmp [ecx+10h], edx) against the id arg; the null-next exit
// returns 0 (asm 0x4AEBBD xor eax,eax).
// ----------------------------------------------------------------------------
RGE_Static_Object* __fastcall RGE_Object_List__find_by_id_new(
    RGE_Object_List* this_, DWORD dummy, int id)
{
    (void)dummy;

    for (RGE_Object_Node* n = this_->list; n != 0; n = n->next)   // asm 0x4AEBAB-0x4AEBBC
    {
        if (n->node == 0)                                      // asm 0x4AEBAD test ecx,ecx
            continue;
        if (n->node->id == id)                                 // asm 0x4AEBB0 (dword cmp [ecx+10h], edx)
            return n->node;                                    // asm 0x4AEBBE-0x4AEBC2 (loc_4AEBC2 mov eax,[eax])
    }
    return 0;                                                  // asm 0x4AEBBD
}

// ----------------------------------------------------------------------------
// load - original @ 0x004AEBD0 (idb_functions.h:2289). Range
// [0x4AEBD0,0x4AEDE1), 529 B, __thiscall, 3 stack args (type, infile,
// world), retn 0Ch. The world-side tier factory - the vftable slot 0
// dispatched by the world loader. Dispatch: switch(type - 10) over the
// 51-case byte table byte_4AEE04 + jpt_4AEC02 (asm 0x4AEBF7-0x4AEC02); the
// seven arms in the asm order 10/20/25/30/60/40/50 (the C case order is
// semantics-free; THE SWITCH-TABLE BYTE COMPARISON at the /Fa gate pins the
// partition). Each arm: operator_new(sizeof(tier)) -> the null check (jz the
// shared default) -> the tier's ctor_read(obj, infile, world, 1) - ALL SEVEN
// CONSTANTS HOOKED, the calls route (asm 0x4AEC30/0x4AEC75/0x4AECBA/
// 0x4AECFF/0x4AED44/0x4AED89/0x4AEACE). NO readUnitExtra in any arm
// (asm-verified - the recycle-pool loader consumes no UNIT_EXTRA bytes; the
// REAL semantic contrast with the owned Player::Load). THE SEH: the
// allocation-unwind chunk 0x642A70 (0x57 bytes; the asm's var_4 state 0..6
// selects the arm's allocation) - written as the scoped __try/__except per
// arm (the M11 form, the state machine collapsed, documented; the owned
// Player::Load file is the same-family precedent).
// ----------------------------------------------------------------------------
void __fastcall RGE_Object_List__load_new(
    RGE_Object_List* this_, DWORD dummy,
    unsigned __int8 object_type, int infile, RGE_Game_World* world)
{
    (void)this_;   // the original never dereferences its list
    (void)dummy;   // __fastcall register-arg absorb (the original carries 3 stack args)

    switch (object_type)
    {
        case RGE_MASTER_TYPE_STATIC:   // 10
        {
            RGE_Static_Object* obj = (RGE_Static_Object*)operator_new_internal(sizeof(RGE_Static_Object));   // asm 0x4AEC09 push 0B4h
            __try {
                if (obj != 0)                                  // asm 0x4AEC16 test eax,eax; jz default
                    RGE_Static_Object__RGE_Static_Object_read(obj, infile, world, 1);   // asm 0x4AEC30 (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_ANIMATED:   // 20
        {
            RGE_Animated_Object* obj = (RGE_Animated_Object*)operator_new_internal(sizeof(RGE_Animated_Object));   // asm 0x4AEC4E push 0B8h
            __try {
                if (obj != 0)
                    RGE_Animated_Object__RGE_Animated_Object_read(obj, infile, world, 1);   // asm 0x4AEC75 (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_DOPPELGANGER:   // 25
        {
            RGE_Doppleganger_Object* obj = (RGE_Doppleganger_Object*)operator_new_internal(sizeof(RGE_Doppleganger_Object));   // asm 0x4AEC93 push 0DCh
            __try {
                if (obj != 0)
                    RGE_Doppleganger_Object__RGE_Doppleganger_Object_read(obj, infile, world, 1);   // asm 0x4AECBA (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_MOVING:   // 30
        {
            RGE_Moving_Object* obj = (RGE_Moving_Object*)operator_new_internal(sizeof(RGE_Moving_Object));   // asm 0x4AECD8 push 13Ch
            __try {
                if (obj != 0)
                    RGE_Moving_Object__RGE_Moving_Object_read(obj, infile, world, 1);   // asm 0x4AECFF (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_MISSILE:   // 60
        {
            RGE_Missile_Object* obj = (RGE_Missile_Object*)operator_new_internal(sizeof(RGE_Missile_Object));   // asm 0x4AED1D push 18Ch
            __try {
                if (obj != 0)
                    RGE_Missile_Object__RGE_Missile_Object_read(obj, infile, world, 1);   // asm 0x4AED44 (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_ACTION:   // 40
        {
            RGE_Action_Object* obj = (RGE_Action_Object*)operator_new_internal(sizeof(RGE_Action_Object));   // asm 0x4AED62 push 144h
            __try {
                if (obj != 0)
                    RGE_Action_Object__RGE_Action_Object_read(obj, infile, world, 1);   // asm 0x4AED89 (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        case RGE_MASTER_TYPE_COMBAT_BASE:   // 50
        {
            RGE_Combat_Object* obj = (RGE_Combat_Object*)operator_new_internal(sizeof(RGE_Combat_Object));   // asm 0x4AEDA3 push 17Ch
            __try {
                if (obj != 0)
                    RGE_Combat_Object__RGE_Combat_Object_read(obj, infile, world, 1);   // asm 0x4AEACA-region (hooked, routes)
            }
            __except (operator_delete_internal(obj), EXCEPTION_CONTINUE_SEARCH) {
            }
            break;
        }
        default:
            break;   // asm def_4AEC02: the shared epilogue, nothing consumed
    }
}

// ============ THE INSTALLER ============
void install_RGE_Object_List()
{
    setHook((void*)0x004AEA00, RGE_Object_List__RGE_Object_List_new);
    setHook((void*)0x004AEA20, RGE_Object_List__destructor_new);
    setHook((void*)0x004AEA70, RGE_Object_List__removeAllObjects_new);
    setHook((void*)0x004AEAB0, RGE_Object_List__empty_list_new);
    setHook((void*)0x004AEAF0, RGE_Object_List__add_node_new);
    setHook((void*)0x004AEB30, RGE_Object_List__remove_node_new);
    setHook((void*)0x004AEBA0, RGE_Object_List__find_by_id_new);
    setHook((void*)0x004AEBD0, RGE_Object_List__load_new);
}
