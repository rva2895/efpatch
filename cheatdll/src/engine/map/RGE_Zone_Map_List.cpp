#include "stdafx.h"
#pragma float_control(precise, on, push)   // the file-wide x87 53-bit model (the precision census 2026-12-05)
#include "../object/RGE_Master_Static_Object.h"

// ============================================================================
// RGE_Zone_Map_List.cpp - the zone-map registry (batch BN1). The class =
// {RGE_Zone_Map **zone_maps; int zone_map_num; RGE_Map *map;} (12 B, no
// virtuals). The zone family the owned lookupZone/currentZone chain reads
// (the zoneMapIndex cache @RGE_Static_Object+0x80). sizeof(RGE_Zone_Map) =
// 1324 = 0x52C (asm-pin: operator_new(0x52C); the walk: numberTiles[257]@0,
// zone_map @0x404, rows @0x408, zone_info[257] @0x40C, rules @0x510,
// rules_num @0x514, map @0x518, mNumberZones @0x51C). The save stream
// truncates 255-of-257 (zone_info 0xFF + the struct head 0x3FC) - the
// FAITHFUL format, the load twin (RGE_Zone_Map2) reads the same. The
// two-pass bar: all 7 single-pass (max 324 B).
// ============================================================================

// ----------------------------------------------------------------------------
// ctor2 (the stream ctor) - original @ 0x00625B30. Range
// [0x625B30,0x625BE3), 179 B, __thiscall, 2 stack args, retn 0Ch, returns
// this. The SEH chunk 0x647D20 = the allocation-unwind fold (the M11 form).
// The count is LIVE-RELOADED per iteration (asm 0x625BC1).
// ----------------------------------------------------------------------------
RGE_Zone_Map_List* __fastcall RGE_Zone_Map_List__RGE_Zone_Map_List2_new(
    RGE_Zone_Map_List* this_, DWORD dummy, int infile, RGE_Map* in_map)
{
    (void)dummy;

    this_->zone_maps = 0;                                              // asm 0x625B5A
    this_->map = in_map;                                               // asm 0x625B62
    rge_read(infile, &this_->zone_map_num, sizeof(this_->zone_map_num));   // asm 0x625B5D-0x625B65

    if (this_->zone_map_num > 0)                                       // asm 0x625B6C-0x625B6E
    {
        this_->zone_maps = (RGE_Zone_Map**)calloc_internal(
            this_->zone_map_num, sizeof(RGE_Zone_Map*));               // asm 0x625B70-0x625B78 (push 4; push num)

        for (int i = 0; i < this_->zone_map_num; ++i)                   // asm 0x625B85-0x625BC5 (the live reload)
        {
            RGE_Zone_Map* zm = (RGE_Zone_Map*)operator_new_internal(sizeof(RGE_Zone_Map));   // asm 0x625B85-0x625B8F (push 52Ch)
            if (zm != 0)                                               // asm 0x625B96-0x625BA0
            {
                __try {
                    RGE_Zone_Map__RGE_Zone_Map2(zm, infile, this_->map);   // asm 0x625BA2-0x625BA9 (unowned - executes the original)
                }
                __except (operator_delete_internal(zm), EXCEPTION_CONTINUE_SEARCH) {
                }
            }
            this_->zone_maps[i] = zm;                                  // asm 0x625BBD (the inc-then-[edi*4-4] form = the indexed store)
        }
    }
    else
    {
        this_->zone_maps = 0;                                          // asm 0x625BC9
    }

    return this_;                                                      // asm 0x625BD3
}

// ----------------------------------------------------------------------------
// ctor - original @ 0x00625BF0. Range [0x625BF0,0x625C06), 22 B,
// __thiscall, 1 stack arg, retn 4. The store order per asm 0x625BF2-0x625BFF:
// map, zone_maps, zone_map_num.
// ----------------------------------------------------------------------------
RGE_Zone_Map_List* __fastcall RGE_Zone_Map_List__RGE_Zone_Map_List_new(
    RGE_Zone_Map_List* this_, DWORD dummy, RGE_Map* in_map)
{
    (void)dummy;

    this_->map = in_map;                                               // asm 0x625BF6
    this_->zone_maps = 0;                                              // asm 0x625BF9
    this_->zone_map_num = 0;                                           // asm 0x625BFF
    return this_;                                                      // asm eax = this
}

// ----------------------------------------------------------------------------
// destructor - original @ 0x00625C10. Range [0x625C10,0x625C63), 83 B,
// __thiscall, this-only. The walk: RGE_Zone_Map::destructor (unowned) +
// operator_delete per non-null zone (asm 0x625C32-0x625C3D), then the array
// free (asm 0x625C4C) + the two clears. The count LIVE-RELOADED per
// iteration (asm 0x625C40-0x625C44).
// ----------------------------------------------------------------------------
void __fastcall RGE_Zone_Map_List__destructor_new(RGE_Zone_Map_List* this_)
{
    if (this_->zone_maps != 0 && this_->zone_map_num > 0)              // asm 0x625C13-0x625C1D
    {
        for (int i = 0; i < this_->zone_map_num; ++i)                   // asm 0x625C27-0x625C46 (the live reload)
        {
            RGE_Zone_Map* zm = this_->zone_maps[i];                    // asm 0x625C29
            if (zm != 0)                                               // asm 0x625C2E
            {
                RGE_Zone_Map__destructor(zm);                          // asm 0x625C32 (unowned - executes the original)
                operator_delete_internal(zm);                          // asm 0x625C38
            }
        }
        free_internal(this_->zone_maps);                               // asm 0x625C4C
        this_->zone_maps = 0;                                          // asm 0x625C54
        this_->zone_map_num = 0;                                       // asm 0x625C5A
    }
}

// ----------------------------------------------------------------------------
// save - original @ 0x00625C70. Range [0x625C70,0x625D37), 199 B,
// __thiscall, 1 stack arg, retn 4. THE STREAM (asm-exact):
//   zone_map_num w4; per zone: zone_info 255 B (0xFF - the FAITHFUL
//   255-of-257 truncation, the load twin reads the same), the struct HEAD
//   1020 B (0x3FC - the same truncation), zone_map w*h (the RGE_Map pins
//   map_width @+8 / map_height @+0xC), terrain_passability_rules_num w4,
//   rules w*n (if n > 0), mNumberZones w4. The numeric widths = the stream
//   format literals per the structured-I/O rule's documented literal+citation
//   form. The count LIVE-RELOADED per iteration (asm 0x625D2A-0x625D2C).
// ----------------------------------------------------------------------------
void __fastcall RGE_Zone_Map_List__save_new(
    RGE_Zone_Map_List* this_, DWORD dummy, int outfile)
{
    (void)dummy;

    rge_write(outfile, &this_->zone_map_num, sizeof(this_->zone_map_num));   // asm 0x625C7E-0x625C88

    for (int i = 0; i < this_->zone_map_num; ++i)                       // asm 0x625CA7-0x625D2C (the live reload)
    {
        RGE_Zone_Map* zm = this_->zone_maps[i];                        // asm 0x625CB0
        rge_write(outfile, &zm->zone_info, 0xFF);                      // asm 0x625CA9-0x625CB9 (zone_info @0x40C; the 255-of-257 truncation)
        rge_write(outfile, zm, 0x3FC);                                 // asm 0x625CBE-0x625CC7 (the struct head; the same truncation)
        rge_write(outfile, zm->zone_map, zm->map->map_width * zm->map->map_height);   // asm 0x625CCC-0x625CE2 (the RGE_Map pins +8/+0xC)
        rge_write(outfile, &zm->terrain_passability_rules_num, sizeof(zm->terrain_passability_rules_num));   // asm 0x625CE7-0x625CF3 (rules_num @0x514)
        if (zm->terrain_passability_rules_num > 0)                     // asm 0x625CFA-0x625CFC
            rge_write(outfile, zm->terrain_passability_rules, sizeof(float) * zm->terrain_passability_rules_num);   // asm 0x625CFE-0x625D0E (rules @0x510)
        rge_write(outfile, &zm->mNumberZones, sizeof(zm->mNumberZones));   // asm 0x625D13-0x625D1D (mNumberZones @0x51C)
    }
}

// ----------------------------------------------------------------------------
// create_zone_map - original @ 0x00625D40. Range [0x625D40,0x625E7C), 316 B,
// __thiscall, 2 stack args, retn 8. The rules-sign-bucket match: per zone,
// rules_num == new_num, then per rule the SIGN CLASS must match (the new >
// 0 ordered vs the old {<=0, NaN}; the new <=0/NaN vs the old <=0/NaN - the
// asm's fcomp/fnstsw test ah,41h pairs). The found zone: do_zone_map (the
// u8 - unowned, executes the original) -> i or -1. The append: the SEH
// chunk 0x647D40 = the alloc fold (the M11 form); the store order per asm
// 0x625E58-0x625E60: zone_maps[num] = zm (via the new array), THEN
// zone_maps = the new array, THEN num++. Returns the new index (the old
// num) or -1.
// ----------------------------------------------------------------------------
int __fastcall RGE_Zone_Map_List__create_zone_map_new(
    RGE_Zone_Map_List* this_, DWORD dummy, float* new_terrain_rules, int new_terrain_rules_num)
{
    (void)dummy;

    for (int i = 0; i < this_->zone_map_num; ++i)                       // asm 0x625D71-0x625DCF (the live reload)
    {
        RGE_Zone_Map* zm = this_->zone_maps[i];                        // asm 0x625D71
        if (new_terrain_rules_num == zm->terrain_passability_rules_num)   // asm 0x625D77-0x625D7F (rules_num @0x514)
        {
            bool allMatch = true;
            for (int r = 0; r < new_terrain_rules_num; ++r)             // asm 0x625D87-0x625DBB
            {
                float oldRule = zm->terrain_passability_rules[r];      // asm 0x625D99-0x625DA2 (rules @0x510)
                if (new_terrain_rules[r] > 0.0f)                       // asm 0x625D8B-0x625D96 (fld new/fcomp/test ah,41h jz - the literal > MATCH row)
                {
                    if (X87_LE_NAN(oldRule, 0.0f))                     // asm 0x625DAA-0x625DAF (the ah,41h jnz -> the mismatch)
                    {
                        allMatch = false;
                        break;
                    }
                }
                else
                {
                    if (!X87_LE_NAN(oldRule, 0.0f))                    // asm 0x625DB3-0x625DB6 (the ah,41h jz -> the mismatch)
                    {
                        allMatch = false;
                        break;
                    }
                }
            }
            if (allMatch && zm != 0)                                   // asm 0x625DBD-0x625DBF (the zone non-null gate)
            {
                if (RGE_Zone_Map__do_zone_map(zm))                     // asm 0x625E3A-0x625E46 (the u8 - unowned, executes the original)
                    return i;                                          // asm 0x625E4A
                return -1;                                             // asm 0x625E4E (or eax,-1)
            }
        }
    }

    // the append: the SEH chunk 0x647D40 = the alloc fold (the M11 form)
    RGE_Zone_Map** newList = (RGE_Zone_Map**)calloc_internal(
        this_->zone_map_num + 1, sizeof(RGE_Zone_Map*));               // asm 0x625DD1-0x625DD5 (inc edi; push 4; push edi)
    if (this_->zone_maps != 0)                                         // asm 0x625DDF-0x625DE3
    {
        memcpy(newList, this_->zone_maps, sizeof(RGE_Zone_Map*) * this_->zone_map_num);   // asm 0x625DEA-0x625DF9 (rep movsd + movsb)
        free_internal(this_->zone_maps);                               // asm 0x625DFB-0x625DFE
    }
    RGE_Zone_Map* zm = (RGE_Zone_Map*)operator_new_internal(sizeof(RGE_Zone_Map));   // asm 0x625E06-0x625E10 (push 52Ch)
    if (zm != 0)                                                       // asm 0x625E17-0x625E21
    {
        __try {
            RGE_Zone_Map__RGE_Zone_Map(zm, this_->map, new_terrain_rules, new_terrain_rules_num);   // asm 0x625E23-0x625E33 (unowned)
        }
        __except (operator_delete_internal(zm), EXCEPTION_CONTINUE_SEARCH) {
        }
    }
    newList[this_->zone_map_num] = zm;                                 // asm 0x625E58 (mov [ebp+edx*4], eax - THE STORE VIA THE NEW ARRAY LOCAL)
    this_->zone_maps = newList;                                        // asm 0x625E60 (the swap AFTER the append store)
    this_->zone_map_num = this_->zone_map_num + 1;                     // asm 0x625E5C-0x625E5F
    return this_->zone_map_num - 1;                                    // asm 0x625E65-0x625E67 (lea eax,[ebx-1])
}

// ----------------------------------------------------------------------------
// get_zone_map - original @ 0x00625E80. Range [0x625E80,0x625FC4), 324 B,
// __thiscall, 3 stack args, retn 10h. The create twin + the *zoneMapIndex
// out-param. THE FAITHFUL DIFFERENCES vs create_zone_map: the
// `zone_maps = 0` store AFTER the free (asm 0x625F48 - absent in create),
// and the new-array store BEFORE the zone allocation (asm 0x625F53 vs
// create's 0x625E60 after). The SEH chunk 0x647D60.
// ----------------------------------------------------------------------------
RGE_Zone_Map* __fastcall RGE_Zone_Map_List__get_zone_map_new(
    RGE_Zone_Map_List* this_, DWORD dummy, float* new_terrain_rules, int new_terrain_rules_num, int* zoneMapIndex)
{
    (void)dummy;

    int num = this_->zone_map_num;                                     // asm 0x625E9E (the SNAPSHOT - the loop bound + the alloc size)
    for (int i = 0; i < num; ++i)                                       // asm 0x625EAB-0x625F11
    {
        RGE_Zone_Map* zm = this_->zone_maps[i];                        // asm 0x625EAB-0x625EB3
        if (new_terrain_rules_num == zm->terrain_passability_rules_num)   // asm 0x625EAF-0x625EBD (rules_num @0x514)
        {
            bool allMatch = true;
            for (int r = 0; r < new_terrain_rules_num; ++r)             // asm 0x625EC5-0x625EF9
            {
                float oldRule = zm->terrain_passability_rules[r];      // asm 0x625ED7-0x625EE0 (rules @0x510)
                if (new_terrain_rules[r] > 0.0f)                       // asm 0x625EC9-0x625ED4 (the literal > MATCH row)
                {
                    if (X87_LE_NAN(oldRule, 0.0f))                     // asm 0x625EE8-0x625EED (the ah,41h jnz -> the mismatch)
                    {
                        allMatch = false;
                        break;
                    }
                }
                else
                {
                    if (!X87_LE_NAN(oldRule, 0.0f))                    // asm 0x625EF1-0x625EF4 (the ah,41h jz -> the mismatch)
                    {
                        allMatch = false;
                        break;
                    }
                }
            }
            if (allMatch && zm != 0)                                   // asm 0x625EFB-0x625EFD
            {
                *zoneMapIndex = i;                                     // asm 0x625F84-0x625F88
                return this_->zone_maps[i];                            // asm 0x625F8A-0x625F8F
            }
        }
    }

    // the append: the SEH chunk 0x647D60 = the alloc fold (the M11 form)
    RGE_Zone_Map** newList = (RGE_Zone_Map**)calloc_internal(
        num + 1, sizeof(RGE_Zone_Map*));                               // asm 0x625F13-0x625F17 (inc edi; the SNAPSHOT + 1)
    if (this_->zone_maps != 0)                                         // asm 0x625F21-0x625F25
    {
        memcpy(newList, this_->zone_maps, sizeof(RGE_Zone_Map*) * this_->zone_map_num);   // asm 0x625F2A-0x625F3B (rep movsd + movsb)
        free_internal(this_->zone_maps);                               // asm 0x625F3D-0x625F40
        this_->zone_maps = 0;                                          // asm 0x625F48 (THE FAITHFUL ZERO STORE - absent in create_zone_map)
    }
    this_->zone_maps = newList;                                        // asm 0x625F53 (the swap BEFORE the zone allocation)
    RGE_Zone_Map* zm = (RGE_Zone_Map*)operator_new_internal(sizeof(RGE_Zone_Map));   // asm 0x625F4E-0x625F5A (push 52Ch)
    if (zm != 0)                                                       // asm 0x625F61-0x625F6B
    {
        __try {
            RGE_Zone_Map__RGE_Zone_Map(zm, this_->map, new_terrain_rules, new_terrain_rules_num);   // asm 0x625F6D-0x625F7D (unowned)
        }
        __except (operator_delete_internal(zm), EXCEPTION_CONTINUE_SEARCH) {
        }
    }
    this_->zone_maps[this_->zone_map_num] = zm;                        // asm 0x625F93-0x625F98 (the append store via the swapped list)
    this_->zone_map_num = this_->zone_map_num + 1;                     // asm 0x625F9B-0x625FA3
    *zoneMapIndex = this_->zone_map_num - 1;                           // asm 0x625FA6-0x625FA7 (dec eax)
    return this_->zone_maps[this_->zone_map_num - 1];                  // asm 0x625FA9-0x625FAE (mov eax,[eax+edx*4-4])
}

// ----------------------------------------------------------------------------
// get_zone_map2 - original @ 0x00625FD0. Range [0x625FD0,0x625FE9), 25 B,
// __thiscall, 1 stack arg, retn 4.
// ----------------------------------------------------------------------------
RGE_Zone_Map* __fastcall RGE_Zone_Map_List__get_zone_map2_new(
    RGE_Zone_Map_List* this_, DWORD dummy, int id)
{
    (void)dummy;

    if (id >= this_->zone_map_num || id < 0)                           // asm 0x625FD4-0x625FDD (the jge/jl pair)
        return 0;                                                      // asm 0x625FE7 xor eax,eax
    return this_->zone_maps[id];                                       // asm 0x625FDF-0x625FE1
}

// ============ THE INSTALLER ============
void install_RGE_Zone_Map_List()
{
    setHook((void*)0x00625B30, RGE_Zone_Map_List__RGE_Zone_Map_List2_new);
    setHook((void*)0x00625BF0, RGE_Zone_Map_List__RGE_Zone_Map_List_new);
    setHook((void*)0x00625C10, RGE_Zone_Map_List__destructor_new);
    setHook((void*)0x00625C70, RGE_Zone_Map_List__save_new);
    setHook((void*)0x00625D40, RGE_Zone_Map_List__create_zone_map_new);
    setHook((void*)0x00625E80, RGE_Zone_Map_List__get_zone_map_new);
    setHook((void*)0x00625FD0, RGE_Zone_Map_List__get_zone_map2_new);
}
#pragma float_control(pop)                     // the file-wide precise bracket end