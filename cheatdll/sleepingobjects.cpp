#include "stdafx.h"
#include "sleepingobjects.h"
#include "harbor.h"

extern int current_loaded_version;

bool __fastcall is_sleeping_object(TRIBE_Building_Object* obj)
{
    if (current_loaded_version < 9)
        return obj->master_obj->id == 72;   //light wall
    else
        return obj->master_obj->id == 70 || obj->master_obj->object_group == 6;
}

__declspec(naked) void on_sleep() //00554C17
{
    __asm
    {
        mov     ecx, esi
        call    is_sleeping_object
        test    al, al
        jnz     set_sleep

        mov     eax, 00554E00h
        jmp     eax

set_sleep:
        mov     edx, 00554C25h
        jmp     edx
    }
}

// tombstoned 2026-12-03: VERBATIM-ADOPTED into
// src/engine/object/TRIBE_Building_Object.cpp (the collision-audit rule
// (iii) - the live full reimplementation; the adoption mapping in the
// class file header: the version>=9 arm = the mod semantics, the <9
// switch = the vanilla 26-cmp chain 1:1 + HARBOR_ID_COMPLETE (7353));
// the setHook below retired with it.

void __stdcall do_sleeping_objects_update(RGE_Player* player)
{
    if (current_loaded_version >= 9)
    {
        for (int i = 0; i < player->sleeping_objects->Number_of_objects; i++)
        {
            RGE_Static_Object* obj = (RGE_Static_Object *)player->sleeping_objects->List[i];
            if (obj->type == 80 && obj->object_state == 2)
            {
                //shields
                if (obj->is_shielded() && obj->master_obj->hp >= obj->sp)
                {
                    obj->gbg_doShieldRecharge();
                }
                else if (obj->sp > 0.0f)
                {
                    obj->gbg_doShieldDropoff();
                }

                //regeneration
                if (obj->owner->culture == 2)
                    TRIBE_Building_Object__gbg_do_regenerate((TRIBE_Building_Object*)obj);
            }
        }
    }
}

__declspec(naked) void on_player_update_list() //004C1985
{
    __asm
    {
        call    RGE_Player_Object_List__Update
        push    esi
        call    do_sleeping_objects_update

        mov     eax, 004C198Ah
        jmp     eax
    }
}

#pragma optimize( "s", on )
void setSleepingObjectsHooks()
{
    // retired 2026-12-03: baked into TRIBE_Building_Object__set_object_state_
    // new (the vanilla id==72 sleep gate replaced by is_sleeping_object at the
    // scenario-sleep gate; see the // ON_SLEEP marker in the class file).
    //setHook((void*)0x00554C17, on_sleep);
    setHook((void*)0x004C1985, on_player_update_list);

    // retired 2026-12-03: the gbg_is_regenerating_bldg replacement was
    // VERBATIM-ADOPTED into src/engine/object/TRIBE_Building_Object.cpp
    // (the collision-audit rule (iii)); the entry hook is owned by the
    // engine installer now.
    //setHook((void*)0x00554F70, TRIBE_Building_Object__gbg_is_regenerating_bldg_new);
}
#pragma optimize( "", on )
