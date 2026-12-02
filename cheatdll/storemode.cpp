#include "stdafx.h"

#include "storemode.h"

__declspec(naked) void onBuildingDestruction() //00554429
{
    __asm
    {
        cmp     byte ptr [eax + ebp + 98h], 4
        jb      short loc_554457
        cmp     byte ptr[eax + ebp + 98h], 8
        jz      short loc_554457
        mov     ecx, 00554433h
        jmp     ecx
loc_554457:
        mov     ecx, 00554457h
        jmp     ecx
    }
}

void setStoreModeHooks()
{
    // retired 2026-12-02: TRIBE_Building_Object::take_building_attribute_from_owner
    // is now OWNED (TRIBE_Building_Object__take_building_attribute_from_owner_new,
    // hooked at the function entry 0x00554410). The interior stub at 0x554429
    // goes dead under the entry hook; its gate (the attribute mode 8 = "stored"
    // keeps the attribute on destruction) is baked into the replacement
    // (the `attribute_flag[i] == 8` skip arm).
    //setHook((void*)0x00554429, onBuildingDestruction);
}
