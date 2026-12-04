#include "stdafx.h"
#include "../object/RGE_Master_Static_Object.h"

// the distance-table grid view (the field type = unsigned __int8 (*)[32][32],
// idb_types.h:6193 - the owner-corrected 32x32 [y-delta][x-delta] grid)
typedef unsigned __int8 Distance_Grid[32][32];

// ============================================================================
// Visible_Unit_Manager.cpp - the visible-unit registry (batch BN1, REWRITTEN
// per the owner's decode review). The class = {VISIBLE_UNIT_PTR
// **PlayerDataPtrs; VISIBLE_UNIT_REC *Return_Buffer[5]; int Player_Count;
// int Category_Count; unsigned __int8 (*distanceTable)[32][32];} (36 B, no
// virtuals - THE OWNER-CORRECTED FIELD TYPE, idb_types.h:6193: the 32x32
// [y-delta][x-delta] grid -> the first LOS-table slot id claiming the cell;
// sizeof = 1024 = 0x400, the asm pin).
// VISIBLE_UNIT_PTR = {unit_list, list_size i16, used i16} (8 B);
// VISIBLE_UNIT_REC = {object_id int, distance/player/pos_x/pos_y u8} (8 B).
// THE GLOBALS (the owner-approved bindings, common.h/cpp - the types
// corrected in the rewrite):
//   VisibleUnitList_Size (0x7A1C8C, int[5]) - the per-player result counts;
//   VisibleUnitList (0x7A1CA0, VISIBLE_UNIT_REC*[5]) - the per-player
//     result RECORD buffers (the pointer array - the ctor stamps the
//     malloc'd blocks, GetVisibleUnits fills the records);
//   VisibleUnitManager (0x7A1CB8, Visible_Unit_Manager*) - the singleton;
//   VIS_UNIT_objects (0x7A1CB4, RGE_Static_Object***) - THE WORLD'S
//     id->object registry: the SLOT holds the RGE_Static_Object** array
//     base (the RGE_Game_World ctor 0x61AD15 binds it to world+0xAC;
//     addObject 0x623F4B reassigns on the growth; the VRM AddResource
//     0x614F22 reads the object pointer) - Update_Unit_Info resolves the
//     record's OWNER OBJECT from its id. THE ACCESS = the asm's TWO-LOAD
//     form: mov esi,[0x7A1CB4] then [esi+id*4] (asm 0x614920/0x614926) -
//     written (*VIS_UNIT_objects)[id]; the .c's "VIS_UNIT_objects[Obj_Id]"
//     render is BY-VALUE global notation, NOT a literal transcription
//     (the desync root cause, corrected);
//   NormalLOS/off_69E46C (0x69E41C/0x69E46C, int*[21] - the LOS
//     descriptor-slot array + the INCLUSIVE walk end; the records = the
//     {los, colLo, colHi} dword triples, the 999 terminator).
// THE CALLERS: Update_Unit_Info <- the OWNED Combat destructor/transform/
// enter_obj (the &obj->VUR_Ptrs[0] arg = obj+0x144); GetVisibleUnits <-
// UnitAIModule__search (unowned - the entry coverage). The two-pass bar:
// all 5 single-pass (max 419 B).
// ============================================================================

// ----------------------------------------------------------------------------
// ctor - original @ 0x00614590 (idb_functions.h:5925). Range
// [0x614590,0x614651), 193 B, __thiscall, 2 stack args, retn 8. The nested
// calloc cascade: the per-player 8-byte VISIBLE_UNIT_PTRs, per category the
// list_size = 64 (the game's default record capacity, asm 0x6145E4 word
// 40h) / used = 0 / unit_list = calloc(64, sizeof(VISIBLE_UNIT_REC)); the
// 5 Return_Buffers = 256 records each (0x800 = 256 * sizeof
// (VISIBLE_UNIT_REC); the 256 = the GetVisibleUnits store cap); the
// globals stamped; Build_Distance_Table (HOOKED - routes);
// VisibleUnitManager = this. The counts LIVE-RELOADED per iteration.
// ----------------------------------------------------------------------------
Visible_Unit_Manager* __fastcall Visible_Unit_Manager__Visible_Unit_Manager_new(
    Visible_Unit_Manager* this_, DWORD dummy, int Num_Players, int Num_Categories)
{
    (void)dummy;

    this_->Player_Count = Num_Players;                                 // asm 0x6145A4 (Player_Count @+0x18)
    this_->Category_Count = Num_Categories + 1;                        // asm 0x6145A0/0x6145A7 (inc ecx; @+0x1C)
    this_->distanceTable = 0;                                          // asm 0x6145AA (distanceTable @+0x20)
    this_->PlayerDataPtrs = (VISIBLE_UNIT_PTR**)calloc_internal(
        Num_Players, sizeof(VISIBLE_UNIT_PTR*));                       // asm 0x6145A1-0x6145AD (push 4; push num)

    for (int p = 0; p < this_->Player_Count; ++p)                       // asm 0x6145BE-0x61460D (the live reload)
    {
        this_->PlayerDataPtrs[p] = (VISIBLE_UNIT_PTR*)calloc_internal(
            this_->Category_Count, sizeof(VISIBLE_UNIT_PTR));           // asm 0x6145BE-0x6145C9 (push 8; push count)
        VISIBLE_UNIT_PTR* cats = this_->PlayerDataPtrs[p];              // asm 0x6145D3-0x6145D8
        for (int c = 0; c < this_->Category_Count; ++c)                 // asm 0x6145E2-0x614605 (the live reload)
        {
            cats[c].list_size = 64;                                    // asm 0x6145E4 (the default record capacity, word 40h)
            cats[c].used = 0;                                          // asm 0x6145EC
            cats[c].unit_list = (VISIBLE_UNIT_REC*)calloc_internal(
                64, sizeof(VISIBLE_UNIT_REC));                         // asm 0x6145E6-0x6145F1 (push 8; push 40h - the 64 records)
        }
    }

    for (int i = 0; i < 5; ++i)                                        // asm 0x614614-0x61463C (cmp edi, 14h - the 5 buffers)
    {
        this_->Return_Buffer[i] = (VISIBLE_UNIT_REC*)malloc_internal(
            256 * sizeof(VISIBLE_UNIT_REC));                           // asm 0x614614-0x614619 (push 800h = 256 records)
        VisibleUnitList[i] = this_->Return_Buffer[i];                   // asm 0x614620 (the pointer into the registry array)
        VisibleUnitList_Size[i] = 0;                                   // asm 0x614626
    }

    Visible_Unit_Manager__Build_Distance_Table(this_);                 // asm 0x61463E-0x614640 (HOOKED - routes)
    *VisibleUnitManager = this_;                                       // asm 0x614645 (the singleton store)
    // MAP_SIZE: mapsize.cpp:1855 writeDword re-pointed this store's disp32
    // to the mod's relocated slot (retired; the game's original slot rules)
    return this_;                                                      // asm 0x61464B
}

// ----------------------------------------------------------------------------
// destructor - original @ 0x00614660 (idb_functions.h:5926). Range
// [0x614660,0x614716), 182 B, __thiscall, this-only. The full reverse: the
// per-category/per-player frees, the PlayerDataPtrs free, the 5
// Return_Buffer frees + the VisibleUnitList/Size zeroing (asm 0x6146E4/
// 0x6146EA), the distanceTable free, VisibleUnitManager = 0 (asm
// 0x61470B). The counts LIVE-RELOADED per iteration.
// ----------------------------------------------------------------------------
void __fastcall Visible_Unit_Manager__destructor_new(Visible_Unit_Manager* this_)
{
    if (this_->PlayerDataPtrs != 0)                                    // asm 0x614667-0x61466D
    {
        for (int p = 0; p < this_->Player_Count; ++p)                   // asm 0x61467C-0x6146C1 (the live reload)
        {
            VISIBLE_UNIT_PTR* cats = this_->PlayerDataPtrs[p];          // asm 0x61467E
            if (cats != 0)                                             // asm 0x614681-0x614683
            {
                for (int c = 0; c < this_->Category_Count; ++c)         // asm 0x614690-0x6146A8 (the live reload)
                {
                    if (cats[c].unit_list != 0)                        // asm 0x614690-0x614694
                        free_internal(cats[c].unit_list);              // asm 0x614696-0x61469C
                }
                free_internal(cats);                                   // asm 0x6146AA-0x6146AB
            }
        }
        free_internal(this_->PlayerDataPtrs);                          // asm 0x6146C5-0x6146C8
    }

    for (int i = 0; i < 5; ++i)                                        // asm 0x6146D5-0x6146F6 (cmp esi, 14h)
    {
        if (this_->Return_Buffer[i] != 0)                              // asm 0x6146D5-0x6146D9
            free_internal(this_->Return_Buffer[i]);                    // asm 0x6146DB-0x6146DC
        VisibleUnitList[i] = 0;                                        // asm 0x6146E4
        VisibleUnitList_Size[i] = 0;                                   // asm 0x6146EA
    }

    if (this_->distanceTable != 0)                                     // asm 0x6146FB-0x6146FE
        free_internal(this_->distanceTable);                           // asm 0x614702-0x614703
    *VisibleUnitManager = 0;                                           // asm 0x61470B (the singleton clear)
    // MAP_SIZE: mapsize.cpp:1856 writeDword re-pointed this clear's disp32
    // to the mod's relocated slot (retired; the game's original slot rules)
}

// ----------------------------------------------------------------------------
// Build_Distance_Table - original @ 0x00614720 (idb_functions.h:5927). Range
// [0x614720,0x614838), 280 B, __thiscall, this-only. The 32x32 distance
// table malloc(32*32) memset 0xFF; the LOS-descriptor walk (the slot array
// NormalLOS..off_69E46C INCLUSIVE, asm 0x614761/0x6147CC-0x6147D6; the
// records = the {los, colLo, colHi} int triples, the 999 terminator, the
// stride 3 ints); the fill = the table index byte per cell if still 0xFF;
// the distance pass = (u8)(int)(sqrt((double)(row*row + col*col)) + 0.5) -
// the asm's fsqrt + fadd dbl_654DC0 (dq 0.5) + __ftol (asm 0x614811-0x614822);
// the written sqrt(double) emits sqrtsd - the value-identical for this
// range (the truncation boundary needs sqrt within 2^-40 of x.5,
// impossible for integer inputs; documented at the site).
// ----------------------------------------------------------------------------
void __fastcall Visible_Unit_Manager__Build_Distance_Table_new(Visible_Unit_Manager* this_)
{
    if (this_->distanceTable != 0)                                     // asm 0x614728-0x61472E
        free_internal(this_->distanceTable);                           // asm 0x614734-0x614735
    this_->distanceTable = (Distance_Grid*)malloc_internal(sizeof(*this_->distanceTable));   // asm 0x61473D-0x614742 (push 400h - the whole 32x32 grid, 1024 = sizeof(*distanceTable))
    memset(this_->distanceTable, 0xFF, sizeof(*this_->distanceTable));     // asm 0x61474C-0x614757 (mov ecx,100h; or eax,-1; rep stosd)
    Distance_Grid& grid = *this_->distanceTable;

    int tableIdx = 0;                                                  // asm var_8
    for (int** slot = NormalLOS; slot <= off_69E46C; ++slot)            // asm 0x614761/0x6147C8-0x6147D6 (the INCLUSIVE end)
    {
        int* rec = *slot;                                              // asm 0x614766 mov esi,[ebp] (the record = the int triples)
        for (int los = rec[0]; los != 999; rec += 3)                    // asm 0x614769-0x6147C2 (the 3-int stride; the next los = rec[3])
        {
            int colLo = rec[1];                                        // asm 0x614772
            int colHi = rec[2];                                        // asm 0x614775
            if (los >= 0 && los <= 31)                                  // asm 0x614778-0x61477F (the 32-row bound)
            {
                if (colLo < 0)                                         // asm 0x614781-0x614785
                    colLo = 0;
                if (colHi > 31)                                        // asm 0x614787-0x61478C
                    colHi = 31;
                if (colLo <= colHi)                                    // asm 0x614796-0x614798
                {
                    for (int col = colLo; col <= colHi; ++col)          // asm 0x61479F-0x6147B5 (the idx++ walk = the typed col loop; the idx = los*32+col via the shl 5)
                    {
                        if (grid[los][col] == 0xFF)                    // asm 0x6147A5-0x6147AB
                            grid[los][col] = (unsigned __int8)tableIdx;   // asm 0x6147AD-0x6147B1
                    }
                }
            }
            los = rec[3];                                              // asm 0x6147B7 (the next record's los)
        }
        ++tableIdx;                                                    // asm 0x6147CB
    }

    for (int row = 0; row < 32; ++row)                                  // asm 0x6147D8-0x61482F
    {
        for (int col = 0; col < 32; ++col)                               // asm 0x6147F4-0x614829
        {
            unsigned __int8* cell = &grid[row][col];                    // asm 0x6147F4-0x6147FA (shl edi,5)
            if (*cell == 0xFF)                                         // asm 0x6147FD-0x6147FF
            {
                int r2c2 = row * row + col * col;                       // asm 0x614801-0x61480D (imul; imul; add - the row-square first)
                *cell = (unsigned __int8)(int)(sqrt((double)r2c2) + 0.5);   // asm 0x614811-0x614822 (fild; fsqrt; fadd dbl_654DC0; __ftol; mov [ebx],al)
            }
        }
    }
}

// ----------------------------------------------------------------------------
// Update_Unit_Info - original @ 0x00614840 (idb_functions.h:5928). Range
// [0x614840,0x6149F9), 441 B, __thiscall, 9 stack args, retn 28h. The XOR
// delta mask (u16); the bit-per-player walk (the count LIVE-RELOADED per
// iteration, asm 0x6149DA-0x6149E2); the growth (calloc(2*size,
// sizeof(VISIBLE_UNIT_REC)) + the full-block copy + the back-patch walk -
// the used read per iteration, asm 0x61493A-0x614942); the append (the
// record fields: id dword @+0, distance @+4, player @+5, pos_x @+6,
// pos_y @+7; used++ WORD; *ptrs = the record); the remove (the last
// record's 8 bytes copied over *ptrs - asm 0x61499B-0x6149A2 - the
// back-patch, *ptrs = 0, used--).
// THE BACK-PATCH (asm 0x61491E-0x614937 / 0x6149A5-0x6149BA):
//   ecx = record->object_id; the owner = (*VIS_UNIT_objects)[ecx] - the
//   asm's TWO-LOAD form: mov esi, VIS_UNIT_objects (the slot load, asm
//   0x614920/0x6149A7) then mov ecx,[esi+ecx*4] (the 4-scaled array read,
//   0x614926/0x6149AD - THE WORLD'S id->object registry, the
//   RGE_Static_Object*); if non-null:
//   owner->VUR_Ptrs[p] = the record (the VUR_Ptrs @+0x144 = 324 = the
//   RGE_Combat_Object field; the asm writes [obj+144h+4*p] via the
//   reg+reg form - the game's own efficient encoding; p = the LOOP
//   index, not the player arg). THE TIER NOTE: the
//   asm's write is UNCONDITIONAL on the non-null owner - the +0x144 field
//   requires the Combat+ tier layout; the downcast carries that runtime
//   constraint (the game's own; the C2 Combat-tier identity precedent).
// ----------------------------------------------------------------------------
void __fastcall Visible_Unit_Manager__Update_Unit_Info_new(
    Visible_Unit_Manager* this_, DWORD dummy,
    int Object_Id, int player_id, int Xpos, int Ypos, int Radius, int Category,
    unsigned int PriorUnifiedMap, unsigned int NewUnifiedMap,
    VISIBLE_UNIT_REC** ObjectPtrs)
{
    (void)dummy;

    unsigned int delta = (unsigned __int16)(NewUnifiedMap ^ PriorUnifiedMap);   // asm 0x614843-0x614864 (xor; and 0FFFFh)

    if (Category < this_->Category_Count)                              // asm 0x61485D-0x614868 (Category_Count @+0x1C)
    {
        if (this_->Player_Count > 0)                                   // asm 0x61486E-0x614879 (Player_Count @+0x18)
        {
            VISIBLE_UNIT_REC** ptrs = ObjectPtrs;                       // asm 0x61487F-0x61488A (the per-player slot walk)

            for (int p = 0; p < this_->Player_Count; ++p)               // asm 0x614892-0x6149EC (the live reload)
            {
                if (delta == 0)                                         // asm 0x614892-0x614894
                    break;
                if ((delta & 1) == 1)                                   // asm 0x61489A-0x6148A1
                {
                    VISIBLE_UNIT_PTR* cat = &this_->PlayerDataPtrs[p][Category];   // asm 0x6148A7-0x6148B0 (lea ebp,[eax+ebx*8])
                    if ((NewUnifiedMap & 1) == 1)                       // asm 0x6148B3-0x6148BC
                    {
                        if (cat->used == cat->list_size)                // asm 0x6148C2-0x6148CA (the i16 pair)
                        {
                            int oldSize = cat->list_size;               // asm 0x6148D0 (movsx ebx, ax)
                            VISIBLE_UNIT_REC* grown = (VISIBLE_UNIT_REC*)calloc_internal(
                                oldSize * 2, sizeof(VISIBLE_UNIT_REC)); // asm 0x6148D3-0x6148D9 (push 8; push 2*size)
                            memcpy(grown, cat->unit_list, oldSize * sizeof(VISIBLE_UNIT_REC));   // asm 0x6148E1-0x6148FA (rep movsd + movsb = the full block)
                            free_internal(cat->unit_list);              // asm 0x6148FC-0x614900
                            cat->unit_list = grown;                     // asm 0x614915
                            cat->list_size = (unsigned __int16)(oldSize * 2);   // asm 0x614918 (mov [ebp+4], cx)
                            for (int k = 0; k < cat->used; ++k)          // asm 0x61491E-0x614944 (the used read per iteration)
                            {
                                RGE_Combat_Object* owner = (RGE_Combat_Object*)(*VIS_UNIT_objects)[grown[k].object_id];   // asm 0x614920/0x614926 (the slot load + the 4-scaled array read - the two-load form)
                                if (owner != 0)                         // asm 0x614929-0x61492B
                                    owner->VUR_Ptrs[p] = &grown[k];     // asm 0x61492D-0x614937 (mov [esi+ecx],eax - obj+144h+4*p = the VUR_Ptrs[p] slot)
                            }
                        }
                        VISIBLE_UNIT_REC* rec = &cat->unit_list[cat->used];   // asm 0x614956-0x61495D (movsx used; lea eax,[ebx+eax*8])
                        rec->object_id = Object_Id;                     // asm 0x614960-0x614964
                        rec->player = (unsigned __int8)player_id;       // asm 0x614966-0x61496A (+5)
                        rec->pos_x = (unsigned __int8)Xpos;             // asm 0x61496D-0x614971 (+6)
                        rec->pos_y = (unsigned __int8)Ypos;             // asm 0x614974-0x614978 (+7)
                        rec->distance = (unsigned __int8)Radius;        // asm 0x61497B-0x61497F (+4)
                        // MAP_SIZE: the packed player/x/y write (visible_unit_managerUpdate @0x614966 - retired; the vanilla byte stores rules)
                        ++cat->used;                                    // asm 0x614982 (inc word ptr [ebp+6])
                        *ptrs = rec;                                    // asm 0x614986 (mov [esi],eax)
                    }
                    else                                                // asm 0x61498A (the remove path)
                    {
                        VISIBLE_UNIT_REC* slotRec = *ptrs;              // asm 0x614991 mov eax,[esi]
                        VISIBLE_UNIT_REC* last = &cat->unit_list[cat->used - 1];   // asm 0x61498A-0x614993 (lea edx,[ebx+edx*8-8])
                        if (last != slotRec)                            // asm 0x614997-0x614999
                        {
                            *slotRec = *last;                           // asm 0x61499B-0x6149A2 (mov ebx,[edx]; mov [eax],ebx; mov edx,[edx+4]; mov [eax+4],edx - the 8-byte record copy)
                            RGE_Combat_Object* owner = (RGE_Combat_Object*)(*VIS_UNIT_objects)[slotRec->object_id];   // asm 0x6149A7/0x6149AD (the slot load + the 4-scaled array read - the two-load form)
                            if (owner != 0)                             // asm 0x6149B0-0x6149B2
                                owner->VUR_Ptrs[p] = slotRec;           // asm 0x6149B4-0x6149BA (obj+144h+4*p = the VUR_Ptrs[p] slot)
                        }
                        *ptrs = 0;                                      // asm 0x6149C1
                        --cat->used;                                    // asm 0x6149C7 (dec word ptr [ebp+6])
                    }
                }
                ++ptrs;                                                 // asm 0x6149CF (add esi,4)
                delta >>= 1;                                            // asm 0x6149D4
                NewUnifiedMap >>= 1;                                    // asm 0x6149D2
            }
        }
    }
}

// ----------------------------------------------------------------------------
// GetVisibleUnits - original @ 0x00614A00 (idb_functions.h:5929). Range
// [0x614A00,0x614BA3), 419 B, __thiscall, 7 stack args, retn 1Ch. The LOS
// clamp (> 15 -> 15, the LOCAL mutated - asm 0x614A35-0x614A42); the FIVE
// dword zero-stores = the VisibleUnitList_Size[5] clear (asm 0x614A53-
// 0x614A6B); the +/- (LOS+7) scan rect; the per-type walk (the used WORD
// read - the asm renders the dword load + the 0FFFFh mask, asm 0x614AAF-
// 0x614AB2; the i16 typed read = the same value, the render difference
// documented); the four-band abs ladder (the u8 zero-extended pos reads,
// asm 0x614AC1-0x614B14) + the & 0x1F clamps; the distance-table lookup =
// distTable[(dy&31)*32 + (dx&31)] (asm 0x614B16-0x614B26); THE FALLOFF
// BRANCH TANGLE (asm-exact): dist <= LOS -> v23 = dist; else diff = dist -
// rec.distance: <= 0 -> v23 = 1, > LOS -> skip, else v23 = diff (asm
// 0x614B29-0x614B43); the match: the SIZE index = PlayerListMap[rec->
// player] (asm 0x614B43-0x614B4B), the 256 cap, the 8-byte store with the
// distance byte REPLACED by v23 (asm 0x614B72-0x614B7A - mov eax,[esi+4];
// mov al,dl), found++. The record walk = the USED SNAPSHOT (asm var_1C set
// once per type).
// ----------------------------------------------------------------------------
int __fastcall Visible_Unit_Manager__GetVisibleUnits_new(
    Visible_Unit_Manager* this_, DWORD dummy,
    int Xpos, int Ypos, int LOS, int player,
    int* DesiredTypes, int DesiredCount, int* PlayerListMap)
{
    (void)dummy;

    int found = 0;                                                     // asm var_4
    if (DesiredCount <= 0)                                             // asm 0x614A06-0x614A13
        return 0;
    if (player >= this_->Player_Count)                                 // asm 0x614A20-0x614A32 (Player_Count @+0x18)
        return 0;
    if (LOS > 15)                                                      // asm 0x614A35-0x614A42
        LOS = 15;

    Distance_Grid& grid = *this_->distanceTable;                        // asm 0x614A45-0x614A4A (the arg-slot reuse dissolved)
    VISIBLE_UNIT_PTR* cats = this_->PlayerDataPtrs[player];             // asm 0x614A4D-0x614A50

    for (int s = 0; s < 5; ++s)                                        // asm 0x614A53-0x614A6B (the five label stores)
        VisibleUnitList_Size[s] = 0;

    int maxX = Xpos + LOS + 7;                                         // asm 0x614A73-0x614A79 (var_14)
    int minX = Xpos - LOS - 7;                                         // asm 0x614A77-0x614A82 (var_10)
    int maxY = Ypos + LOS + 7;                                         // asm 0x614A89-0x614A96 (var_C)
    int minY = Ypos - LOS - 7;                                         // asm 0x614A7F-0x614A93 (var_8)

    for (int t = 0; t < DesiredCount; ++t)                              // asm 0x614A9C-0x614B91 (dec DesiredCount; jnz)
    {
        int type = DesiredTypes[t];                                    // asm 0x614A9C-0x614AA4 (the pointer walk)
        VISIBLE_UNIT_REC* rec = cats[type].unit_list;                   // asm 0x614AA7-0x614AAD
        int used = cats[type].used;                                    // asm 0x614AAF-0x614AB2 (the dword-load+0FFFFh-mask render; the i16 typed read = the same value)
        if (used == 0)                                                 // asm 0x614AB8
            continue;

        for (int k = 0; k < used; ++k, ++rec)                           // asm 0x614AC1-0x614B88 (the USED SNAPSHOT - var_1C; the 8-byte stride)
        {
            int px = rec->pos_x;                                       // asm 0x614AC1-0x614AC6 (mov al,[esi+6]; the u8 zero-extend)
            // MAP_SIZE: the big-map mod packed the {player,x} pair here
            // (mapsize.cpp visible_unit_managerOnX @0x614AC1 - retired; the
            // vanilla u8 read rules)
            if (px > maxX)                                             // asm 0x614AC9-0x614ACC (jg skip)
                continue;
            int dxIdx;
            if (px >= Xpos)                                            // asm 0x614AD2-0x614AD5
                dxIdx = px - Xpos;                                     // asm 0x614AE7-0x614AEA
            else
            {
                if (px < minX)                                         // asm 0x614AD7-0x614ADA (jl skip)
                    continue;
                dxIdx = Xpos - px;                                     // asm 0x614AE0-0x614AE3
            }
            dxIdx &= 0x1F;                                             // asm 0x614AF1 (and edx,1Fh)
            int py = rec->pos_y;                                       // asm 0x614AF4-0x614AF7 (mov al,[esi+7])
            // MAP_SIZE: the packed-y read (visible_unit_managerOnY @0x614AEC - retired; the vanilla u8 read rules)
            if (py > maxY)                                             // asm 0x614AF7-0x614AFA (jg skip)
                continue;
            int dyIdx;
            if (py >= Ypos)                                            // asm 0x614B00-0x614B03
                dyIdx = py - Ypos;                                     // asm 0x614B11-0x614B14
            else
            {
                if (py < minY)                                         // asm 0x614B05-0x614B08 (jl skip)
                    continue;
                dyIdx = Ypos - py;                                     // asm 0x614B0A-0x614B0D
            }
            dyIdx &= 0x1F;                                             // asm 0x614B16
            int dist = grid[dyIdx & 0x1F][dxIdx & 0x1F];                  // asm 0x614B1E-0x614B26 (shl ecx,5; add edx,ecx; mov al,[ebx+edx])
            unsigned __int8 losValue;
            if (dist <= LOS)                                           // asm 0x614B29-0x614B2C (jle -> the match, v23 = dist)
            {
                losValue = (unsigned __int8)dist;
            }
            else
            {
                int diff = dist - rec->distance;                        // asm 0x614B2E-0x614B33 (mov dl,[esi+4]; sub eax,edx)
                if (diff <= 0)                                         // asm 0x614B35 (jle -> v23 = 1)
                    losValue = 1;
                else
                {
                    if (diff > LOS)                                    // asm 0x614B37-0x614B3A (jg skip)
                        continue;
                    losValue = (unsigned __int8)diff;                   // asm the fall-through (v23 = the diff)
                }
            }
            int mapIdx = PlayerListMap[rec->player];                    // asm 0x614B43-0x614B4B (mov al,[esi+5]; the SIZE index)
            // MAP_SIZE: the 4-bit player mask (visible_unit_managerOnPlayer @0x614B43 - retired; the vanilla byte rules)
            int count = VisibleUnitList_Size[mapIdx];                   // asm 0x614B4E (mov ecx, VisibleUnitList_Size[eax*4])
            if (count >= 256)                                          // asm 0x614B55-0x614B5B (the cap)
                continue;
            VISIBLE_UNIT_REC* dest = VisibleUnitList[mapIdx] + count;   // asm 0x614B5D-0x614B67 (mov edi, VisibleUnitList[eax*4]; lea edi,[edi+ecx*8])
            VisibleUnitList_Size[mapIdx] = count + 1;                  // asm 0x614B6A-0x614B6B
            *dest = *rec;                                              // asm 0x614B72-0x614B7A (mov ecx,[esi]; mov [edi],ecx; mov eax,[esi+4]; mov [edi+4],eax - the 8-byte record copy)
            dest->distance = losValue;                                 // asm 0x614B77 (mov al,dl - THE DISTANCE BYTE REPLACED)
            ++found;                                                   // asm 0x614B79-0x614B7F (var_4)
        }
    }
    return found;                                                      // asm 0x614B9A mov eax,[var_4]
}

// ============ THE INSTALLER ============
void install_Visible_Unit_Manager()
{
    setHook((void*)0x00614590, Visible_Unit_Manager__Visible_Unit_Manager_new);
    setHook((void*)0x00614660, Visible_Unit_Manager__destructor_new);
    setHook((void*)0x00614720, Visible_Unit_Manager__Build_Distance_Table_new);
    setHook((void*)0x00614840, Visible_Unit_Manager__Update_Unit_Info_new);
    setHook((void*)0x00614A00, Visible_Unit_Manager__GetVisibleUnits_new);
}
