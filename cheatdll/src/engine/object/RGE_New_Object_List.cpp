#include "stdafx.h"
#include "RGE_Master_Static_Object.h"

// ============================================================================
// RGE_New_Object_List.cpp - the runtime-object registration list (batch N1).
// The class = the flat growable array each runtime object holds as its
// `objects` member (idb_types.h:4246: List / Number_of_objects / ListSize /
// GrowSize / DeletingAll - NO vtable). Layout sibling of
// RGE_Player_Object_List (identical field block behind that class's vfptr);
// unrelated to the linked-node RGE_Object_List. The registration machinery:
// create_object_list news it (ctor (8,8)); add_obj / the destructors /
// recycle_out_of_game call Add_node / Remove_node (asm XREFs - all OWNED
// callers route through the idb constants per the hook-routing ruling);
// Count is the view/AI census query (TRIBE_Screen_Game__command_building_
// basic+C6C, TRIBE_Diamond_Map_View__draw_objects+65F - unowned callers hit
// the entry hooks). Decode-then-convert route: free functions under the
// per-function battery; the class converts at surface completion.
// ============================================================================

// ----------------------------------------------------------------------------
// ctor - original @ 0x004AFAE0 (idb_functions.h:2305). Range
// [0x4AFAE0,0x4AFB0E), 46 B, __thiscall, 2 stack args, retn 8. Store order
// per asm 0x4AFAF3-0x4AFB08: ListSize, GrowSize, operator_new, List,
// Number_of_objects, DeletingAll (byte).
// ----------------------------------------------------------------------------
RGE_New_Object_List* __fastcall RGE_New_Object_List__RGE_New_Object_List_new(
    RGE_New_Object_List* this_, DWORD dummy, int InitialSize, int growSize)
{
    (void)dummy;   // __fastcall register-arg absorb (the original carries 2 stack args)

    this_->ListSize = InitialSize;                                            // asm 0x4AFAF3
    this_->GrowSize = growSize;                                               // asm 0x4AFAF6
    this_->List = (RGE_Static_Object**)operator_new_internal(                 // asm 0x4AFAEB lea edx,ds:0[eax*4]; 0x4AFAF9 call; 0x4AFAFE store
        sizeof(RGE_Static_Object*) * InitialSize);
    this_->Number_of_objects = 0;                                             // asm 0x4AFB05
    this_->DeletingAll = 0;                                                   // asm 0x4AFB08 (mov [esi+10h], al)
    return this_;                                                             // asm 0x4AFB0B mov eax,esi
}

// ----------------------------------------------------------------------------
// destructor - original @ 0x004AFB20 (idb_functions.h:2306). Range
// [0x4AFB20,0x4AFB29), 9 B, __thiscall, this-only (no dummy per the owner
// ruling). Frees the array only - the elements are the game's objects.
// ----------------------------------------------------------------------------
void __fastcall RGE_New_Object_List__destructor_new(RGE_New_Object_List* this_)
{
    operator_delete_internal(this_->List);                                    // asm 0x4AFB20-0x4AFB23
}

// ----------------------------------------------------------------------------
// Add_node - original @ 0x004AFB30 (idb_functions.h:2307). Range
// [0x4AFB30,0x4AFB9D), 109 B, __thiscall, 1 stack arg, retn 4, returns the
// ADDRESS of the stored slot (asm eax = &List[Number] at the tail). Grow
// arm: newSize = ListSize + GrowSize (0x4AFB3F-42); the qmemcpy is the asm's
// rep movsd + rep movsb tail (0x4AFB58-0x4AFB6D); the old array is freed
// AFTER the copy (0x4AFB6F-72); ListSize then List (0x4AFB7E/0x4AFB81).
// ----------------------------------------------------------------------------
RGE_Static_Object** __fastcall RGE_New_Object_List__Add_node_new(
    RGE_New_Object_List* this_, DWORD dummy, RGE_Static_Object* obj)
{
    (void)dummy;

    if (this_->Number_of_objects == this_->ListSize)                          // asm 0x4AFB34-0x4AFB3C
    {
        int newSize = this_->ListSize + this_->GrowSize;                      // asm 0x4AFB3F-0x4AFB42
        RGE_Static_Object** newList = (RGE_Static_Object**)operator_new_internal(
            sizeof(RGE_Static_Object*) * newSize);                            // asm 0x4AFB46 lea eax,ds:0[ebp*4]; 0x4AFB4E call
        memcpy(newList, this_->List,                                          // asm 0x4AFB58-0x4AFB6D (rep movsd + movsb tail = qmemcpy; bare memcpy = the heap-neutral exception)
               sizeof(RGE_Static_Object*) * this_->Number_of_objects);
        operator_delete_internal(this_->List);                                // asm 0x4AFB6F-0x4AFB72
        this_->ListSize = newSize;                                            // asm 0x4AFB7E
        this_->List = newList;                                                // asm 0x4AFB81
    }

    RGE_Static_Object** slot = &this_->List[this_->Number_of_objects];        // asm 0x4AFB86-0x4AFB8F
    *slot = obj;                                                              // asm 0x4AFB92
    ++this_->Number_of_objects;                                               // asm 0x4AFB94-0x4AFB98
    return slot;                                                              // asm eax = the slot address
}

// ----------------------------------------------------------------------------
// Remove_node - original @ 0x004AFBA0 (idb_functions.h:2308). Range
// [0x4AFBA0,0x4AFBDE), 62 B, __thiscall, 1 stack arg, retn 4. The
// DeletingAll guard (0x4AFBA0-0x4AFBA8), the count gate (0x4AFBAF-0x4AFBB1),
// the linear scan (not-found exits at 0x4AFBC7-0x4AFBCA), then the
// swap-with-last removal: Number-1 stored (0x4AFBD0) and
// list[index] = list[newCount] iff index < newCount (0x4AFBCE-0x4AFBD8).
// ----------------------------------------------------------------------------
void __fastcall RGE_New_Object_List__Remove_node_new(
    RGE_New_Object_List* this_, DWORD dummy, RGE_Static_Object* obj)
{
    (void)dummy;

    if (this_->DeletingAll)                                                   // asm 0x4AFBA0-0x4AFBA8
        return;
    int count = this_->Number_of_objects;                                     // asm 0x4AFBAA
    if (count <= 0)                                                           // asm 0x4AFBAF-0x4AFBB1
        return;
    RGE_Static_Object** list = this_->List;                                   // asm 0x4AFBB3

    int index = 0;
    while (list[index] != obj)                                                // asm 0x4AFBBB-0x4AFBC5
    {
        ++index;
        if (index >= count)
            return;                                                           // asm 0x4AFBC7-0x4AFBCA (not found)
    }

    int newCount = count - 1;                                                 // asm 0x4AFBCD
    this_->Number_of_objects = newCount;                                      // asm 0x4AFBD0
    if (index < newCount)                                                     // asm 0x4AFBCE-0x4AFBD3
        list[index] = list[newCount];                                         // asm 0x4AFBD5-0x4AFBD8 (swap-with-last)
}

// ----------------------------------------------------------------------------
// Count - original @ 0x004AFBF0 (idb_functions.h:2309). Range
// [0x4AFBF0,0x4AFCE7), 247 B, __thiscall, 9 stack args, retn 24h. The census
// query: per object, the state filter (u8 object_state @0x58 vs the int
// state, skipped when state < 0 - 0x4AFC1B-0x4AFC29), then the id/group/type
// ladder: id >= 0 -> master id @0x18 (movsx, 0x4AFC37-0x4AFC40); id < 0 ->
// the group check (object_group @0x1E movsx, 0x4AFC48-0x4AFC59) + the type
// check. THE TYPE-CHECK COMPOUND (0x4AFC5B-0x4AFC78, three jccs to the same
// rect target = OR-terms): proceed iff (id >= 0) || (group >= 0) ||
// (type < 0) || (master combat_level == type); reached only with id < 0, so
// the skip = group < 0 && type >= 0 && combat_level != type (truth table
// 4/4 rows verified against the asm; IDA's own note at 0x4AFC5D confirms the
// dead id re-test). Rect: x1 < 0 skips (0x4AFC7E); else ftol(world_x)/
// ftol(world_y) - direct field loads, no arithmetic upstream (rule (f)
// clean) - then fx >= x1, fy >= y1, fx <= x2, fy <= y2 (0x4AFC90-0x4AFCAC).
// Matches store through the ADVANCING cursor (var_8 +4 per match,
// 0x4AFCC5), never the raw param. The count is LIVE-RELOADED per iteration
// (0x4AFCD0 mov eax,[ebp+4] in-loop) - the written loop condition re-reads
// the field (the body's pointer stores block the CSE).
// RESTRUCTURE (rule-permitted): the entry guard `Number_of_objects <= 0 ->
// return 0` (asm 0x4AFC02-0x4AFC04 jle) is subsumed by the loop condition
// (count <= 0 = zero iterations = found 0 = the same return); collapsed to
// the loop-only form.
// ----------------------------------------------------------------------------
int __fastcall RGE_New_Object_List__Count_new(
    RGE_New_Object_List* this_, DWORD dummy,
    int id, int group, int state, int x1, int y1, int x2, int y2, int type,
    RGE_Static_Object** object1)
{
    (void)dummy;

    int found = 0;                                                            // asm var_4 (0x4AFBFB)
    RGE_Static_Object** cursor = object1;                                     // asm var_8 (0x4AFC0A-0x4AFC10)

    for (int i = 0; i < this_->Number_of_objects; ++i)                        // asm 0x4AFC14 head / 0x4AFCD0-0x4AFCD6 tail (the live reload)
    {
        RGE_Static_Object* obj = this_->List[i];                              // asm 0x4AFC14-0x4AFC1D

        if (state >= 0 && obj->object_state != state)                         // asm 0x4AFC17-0x4AFC29
            continue;

        if (id >= 0)                                                          // asm 0x4AFC2F-0x4AFC35
        {
            if (obj->master_obj->id != id)                                    // asm 0x4AFC37-0x4AFC40 (movsx word @0x18)
                continue;
        }
        else
        {
            if (group >= 0 && obj->master_obj->object_group != group)         // asm 0x4AFC48-0x4AFC59 (movsx word @0x1E)
                continue;
            if (group < 0 && type >= 0                                        // asm 0x4AFC5B-0x4AFC78 (the OR-term compound; combat_level u8 @0x9C)
                && obj->master_obj->combat_level != type)
                continue;
        }

        if (x1 >= 0)                                                          // asm 0x4AFC7A-0x4AFC80
        {
            int fx = (int)obj->world_x;                                       // asm 0x4AFC82 fld [esi+48h]; 0x4AFC85 call __ftol
            int fy = (int)obj->world_y;                                       // asm 0x4AFC94 fld [esi+4Ch]; 0x4AFC97 call __ftol
            if (fx < x1 || fy < y1 || fx > x2 || fy > y2)                     // asm 0x4AFC90-0x4AFCAC
                continue;
        }

        if (object1 != 0)                                                     // asm 0x4AFCAE-0x4AFCB4
            *cursor = obj;                                                    // asm 0x4AFB6-0x4AFBA (through the cursor)
        ++found;                                                              // asm 0x4AFCC4
        ++cursor;                                                             // asm 0x4AFCC5 (add eax,4)
    }

    return found;                                                             // asm 0x4AFCDC mov eax,[var_4]
}

// ============ THE INSTALLER ============
void install_RGE_New_Object_List()
{
    setHook((void*)0x004AFAE0, RGE_New_Object_List__RGE_New_Object_List_new);
    setHook((void*)0x004AFB20, RGE_New_Object_List__destructor_new);
    setHook((void*)0x004AFB30, RGE_New_Object_List__Add_node_new);
    setHook((void*)0x004AFBA0, RGE_New_Object_List__Remove_node_new);
    setHook((void*)0x004AFBF0, RGE_New_Object_List__Count_new);
}
