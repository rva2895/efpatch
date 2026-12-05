#include "stdafx.h"
#include "miscbugfix.h"
#include "rmslog.h"
#include "casts.h"

__declspec(naked) void annex_unit_crash_mitigation() //00555640
{
    __asm
    {
        mov     ecx, [esi + 1Ch]
        test    ecx, ecx
        jz      mitigate_annex_crash
        movsx   eax, ax
        mov     edx, 00555646h
        jmp     edx

mitigate_annex_crash:
        mov     edx, 005556C9h
        jmp     edx
    }
}

__declspec(naked) void darkside_cheat_fix() //0060429C
{
    __asm
    {
        xor     eax, eax
        mov     ax, [esi + 48h]
        cmp     edi, eax
        jge     darkside_cheat_bad_player
        mov     eax, [esi + 4Ch]
        mov     ecx, [eax + edi * 4]
        mov     eax, 006042A2h
        jmp     eax

darkside_cheat_bad_player:
        mov     eax, 006044CAh
        jmp     eax
    }
}

__declspec(naked) void error_txt_fopen_fix() //0048F7BD
{
    __asm
    {
        add     esp, 8
        test    eax, eax
        jz      skip_error_txt_write
        mov     esi, eax
        mov     eax, 0048F7C2h
        jmp     eax

skip_error_txt_write:
        mov     eax, 0048F7D7h
        jmp     eax
    }
}

__declspec(naked) void chat_stutter_fix() //004CD00A
{
    __asm
    {
        cmp     byte ptr [eax], 0
        jz      no_streaming_sound
        mov     ecx, 004CD012h
        jmp     ecx

no_streaming_sound:
        mov     ecx, 004CD192h
        jmp     ecx
    }
}

__declspec(naked) void random_sound_start() //00517484
{
    __asm
    {
        cmp     eax, 1Eh
        jz      random_sound_start_rnd
        cmp     eax, 1Fh
        jz      random_sound_start_rnd
        mov     ecx, 0051749Dh
        jmp     ecx

random_sound_start_rnd:
        mov     ecx, 00517489h
        jmp     ecx
    }
}

__declspec(naked) void random_sound_countdown() //0051B2A1
{
    __asm
    {
        cmp     eax, 1Eh
        jz      random_sound_countdown_rnd
        cmp     eax, 1Fh
        jz      random_sound_countdown_rnd
        mov     ecx, 0051B2BAh
        jmp     ecx

random_sound_countdown_rnd:
        mov     ecx, 0051B2A6h
        jmp     ecx
    }
}

void __stdcall minimap_terrain_do_switch(TRIBE_Screen_Game* game_screen)
{
    game_screen->vfptr->set_redraw(game_screen, 1);
    game_screen->map_view->vfptr->set_redraw(game_screen->map_view, 2);
}

__declspec(naked) void minimap_terrain_1() //004FA199
{
    __asm
    {
        pop     eax
        push    ebp
        call    minimap_terrain_do_switch
        mov     eax, 004FA1A1h
        jmp     eax
    }
}

__declspec(naked) void minimap_terrain_2() //004FC12E
{
    __asm
    {
        pop     eax
        push    esi
        call    minimap_terrain_do_switch
        mov     eax, 004FC135h
        jmp     eax
    }
}

void __stdcall do_set_view_loc_minimap_update()
{
    TRIBE_Screen_Game* game_screen = ((TRIBE_Game*)(*base_game))->game_screen;
    if (game_screen)
        game_screen->map_view->vfptr->set_redraw(game_screen->map_view, 1);
}

__declspec(naked) void set_view_loc_minimap_update() //004C21A2
{
    __asm
    {
        mov     [edx + 178h], eax
        call    do_set_view_loc_minimap_update
        ret     0Ch
    }
}

unsigned int idle_found_timer = 0;
bool idle_button_blink_state = false;
bool idle_button_blinking = false;

void __stdcall do_handle_idle_button(TRIBE_Screen_Game* game_screen, unsigned int t, unsigned int wt_delta)
{
    bool set_active = false;
    bool reset_blink_timer = false;
    if (wt_delta)
    {
        RGE_Player_Object_List* list = RGE_Base_Game__get_player(*base_game)->objects;
        bool idle_found = false;
        for (int i = 0; i < list->Number_of_objects; i++)
        {
            RGE_Static_Object* obj = (RGE_Static_Object *)list->List[i];
            if (obj && obj->gbg_isCivilianUnit() && obj->is_idle())
            {
                idle_found = true;
                break;
            }
        }
        if (idle_found)
        {
            if (t - idle_found_timer > 500)
            {
                set_active = true;
                if (!idle_button_blinking)
                {
                    idle_button_blinking = true;
                    reset_blink_timer = true;
                }
            }
        }
        else
        {
            idle_found_timer = t;
            set_active = false;
            if (idle_button_blinking)
            {
                idle_button_blinking = false;
                reset_blink_timer = true;
            }
        }
    }
    if (reset_blink_timer || t - game_screen->gbg_last_unknown_time >= game_screen->gbg_unknown_interval)
    {
        if (idle_button_blinking)
            idle_button_blink_state = !idle_button_blink_state;
        else
            idle_button_blink_state = false;

        short button_pic_index = idle_button_blink_state ? 16 : 12;
        TButtonPanel__set_picture((TButtonPanel*)game_screen->buttons[25], 0, game_screen->game_icon_pic, button_pic_index);

        game_screen->gbg_last_unknown_time = t;
    }
}

__declspec(naked) void on_handle_idle_button() //004F8AEB
{
    __asm
    {
        mov     ecx, [esp + 18h]
        mov     [esp + 10h], eax
        push    ecx
        push    eax
        push    esi
        call    do_handle_idle_button

        mov     eax, [esp + 18h]
        mov     ecx, 004F8AF3h
        jmp     ecx
    }
}

extern int current_loaded_version;

__declspec(naked) void on_shipyard_target_task() //005F7D1E
{
    __asm
    {
        push    eax
        mov     eax, current_loaded_version
        cmp     eax, 6
        pop     eax
        jge     on_shipyard_target_task_good

        cmp     eax, 9
        jz      on_shipyard_target_task_good
        cmp     eax, 11h
        jz      on_shipyard_target_task_good

        mov     eax, 005F7E1Bh
        jmp     eax

on_shipyard_target_task_good:
        mov     eax, 005F7D2Ch
        jmp     eax
    }
}

bool random_map_def_included = false;

__declspec(naked) void include_random_map_def_1() //004E27D4
{
    __asm
    {
        mov     edx, [ebp + 4667Ch]
        add     esp, 10h
        cmp     edx, 54000
        jnz     include_random_map_def_1_cont
        mov     al, random_map_def_included
        test    al, al
        mov     random_map_def_included, 1
        jz      include_random_map_def_1_cont

        mov     eax, 004E27FDh
        jmp     eax

include_random_map_def_1_cont:
        mov     eax, 004E27DDh
        jmp     eax
    }
}

__declspec(naked) void include_random_map_def_2() //004E1664
{
    __asm
    {
        sub     esp, 108h
        cmp     edx, 54000
        jnz     include_random_map_def_2_cont
        mov     al, random_map_def_included
        test    al, al
        mov     random_map_def_included, 1
        jz      include_random_map_def_2_cont

        mov     eax, 004E1693h
        jmp     eax

include_random_map_def_2_cont:
        mov     eax, 004E166Ah
        jmp     eax
    }
}

__declspec(naked) void include_random_map_def_setup() //005CA812
{
    __asm
    {
        mov     random_map_def_included, 0
        push    edx
        call    setup_rms_log
        pop     edx
        mov     ecx, edi
        call    dword ptr [edx + 4]
        mov     eax, 005CA817h
        jmp     eax
    }
}

// TOMBSTONED 2026-11-28 (the owner-approved adoption, the get_weapon
// precedent): the owned replacement TRIBE_Combat_Object__useSameZoneDropsite_new
// (src/engine/object/TRIBE_Combat_Object.cpp) carries this handler's code
// verbatim - the canonical class-prefixed name transfers; the entry collision
// at 0x55D410 is resolved by the adoption. Former body:
//     unsigned __int8 __fastcall useSameZoneDropsite_new(TRIBE_Combat_Object* obj)
//     {
//         if (current_loaded_version >= 6)
//             return 1;
//         else
//             return obj->master_obj->object_group != 12 && obj->master_obj->object_group != 14;
//     }

void __stdcall do_rec_header_pos_fix(TCommCommandLog* log)
{
    if (log->mFileHandle)
    {
        int pos = tell_internal(log->mFileHandle);
        lseek_internal(log->mFileHandle, 0, 0);
        write_internal(log->mFileHandle, &log->mHeaderPosition, sizeof(log->mHeaderPosition));
        lseek_internal(log->mFileHandle, pos, 0);
    }
}

__declspec(naked) void rec_header_pos_fix() //0042F0B6
{
    __asm
    {
        push    ebx
        call    do_rec_header_pos_fix
        mov     ecx, esi
        xor eax, eax
        repne scasb
        mov     edx, 0042F0BCh
        jmp     edx
    }
}

void __stdcall append_hotkey_text(char* dest, const char* hotkey_str, const char* hotkey, const char* tooltip_text)
{
    std::string s(tooltip_text);
    size_t pos = s.find('\n');
    if (pos == std::string::npos)
        pos = s.length();

    char b[0x100];
    snprintf(b, _countof(b), hotkey_str, hotkey);

    s.insert(pos, " ");
    s.insert(pos + 1, b);

    strlcpy(dest, s.c_str(), POINT_AT_TEXT_BUFFER_SIZE);
}

__declspec(naked) void on_hotkey_text() //00501132
{
    __asm
    {
        lea     eax, [esp + 20h]    //hotkey
        lea     ecx, [esp + 120h]   //hotkey_str
        mov     edx, [esp + 10h]    //dest
        push    edi
        push    eax
        push    ecx
        push    edx
        call    append_hotkey_text

        mov     ecx, 0050116Ah
        jmp     ecx
    }
}

bool __fastcall RGE_Static_Object__gbg_isMilitaryUnit_new(RGE_Static_Object* obj)
{
    switch (obj->master_obj->object_group)
    {
    case 11:
    case 13:
    case 15:
    case 16:
    case 17:
    case 32:
    case 33:
    case 34:
    case 35:
    case 36:
    case 37:
    case 38:
    case 39:
    case 40:
    case 43:
    case 44:
    case 46:
    case 47:
    case 48:
    case 49:
    case 50:
    case 51:
    case 52:
    case 53:
    case 54:
    case 55:
    case 56:
    case 57:
    case 59:
    case 62:
    case 63:
    case 64:
        return true;
    case 61:
        return current_loaded_version < 8 || obj->master_obj->id != 4798;
    default:
        return false;
    }
}

__declspec(naked) void on_player_update_game_screen() //005CEBBE
{
    __asm
    {
        test    eax, eax
        jz      short loc_5CEBD8
        mov     eax, [eax + 10C0h]
        test    eax, eax
        jz      short loc_5CEBD8
        mov     ecx, 005CEBC8h
        jmp     ecx

loc_5CEBD8:
        mov     eax, 005CEBD8h
        jmp     eax
    }
}

bool dbl_click_picked_sleeping = false;

__declspec(naked) void on_dbl_click_sleeping_objects() //005FBDC3
{
    __asm
    {
        mov     al, dbl_click_picked_sleeping
        test    al, al
        jnz     dbl_click_skip_sleeping

        inc     eax
        mov     dbl_click_picked_sleeping, al
        mov     eax, [esi + 10Ch]
        mov     eax, [eax + 7Ch]
        mov     ecx, 005FBD4Eh
        jmp     ecx

dbl_click_skip_sleeping:
        xor     eax, eax
        mov     dbl_click_picked_sleeping, al
        mov     eax, [esp + 18h]
        mov     ecx, [esi + 10Ch]
        
        mov     edx, 005FBDCDh
        jmp     edx
    }
}

void* cmd_buf = NULL;
size_t cmd_buf_size = 0;

void* __fastcall do_cmd_buf(size_t size)
{
    if (size > cmd_buf_size)
    {
        free(cmd_buf);
        cmd_buf_size += 128;
        cmd_buf = malloc(cmd_buf_size);
        memset(cmd_buf, 0, cmd_buf_size);
    }
    return cmd_buf;
}

__declspec(naked) void on_get_next_logged_command() //0042F4B4
{
    __asm
    {
        mov     ecx, eax
        call    do_cmd_buf

        mov     ecx, 0042F4BCh
        jmp     ecx
    }
}

void __fastcall do_on_unit_group_destructor(BUnitGroup* g)
{
    if (g->mSecondsSinceAttacking)
    {
        operator_delete_internal(g->mSecondsSinceAttacking);
        g->mSecondsSinceAttacking = NULL;
    }
}

__declspec(naked) void on_unit_group_destructor() //0047E0E6
{
    __asm
    {
        mov     ecx, esi
        call    do_on_unit_group_destructor
        mov     eax, [esi + 0E4h]
        mov     ecx, 0047E0ECh
        jmp     ecx
    }
}

void __fastcall do_on_info_ai_destructor(TribeInformationAIModule* info_ai)
{
    UnitDeathMemory* dm = info_ai->mUnitDeaths.mNext;
    while (dm != &info_ai->mUnitDeaths)
    {
        dm = dm->mNext;
        operator_delete_internal(dm->mPrev);
    }

    for (int i = 0; i < _countof(info_ai->mPerimeterWall); i++)
        if (info_ai->mPerimeterWall[i].wallLine)
        {
            operator_delete_internal(info_ai->mPerimeterWall[i].wallLine);
            info_ai->mPerimeterWall[i].wallLine = NULL;
        }
}

__declspec(naked) void on_info_ai_destructor() //00585496
{
    __asm
    {
        mov     ecx, esi
        call    do_on_info_ai_destructor
        mov     ecx, esi
        mov     [esi + 0F4h], ebp
        mov     eax, 0058549Eh
        jmp     eax
    }
}

void __fastcall do_on_tech_tree_destructor(TribeTechHelpScreen* techtree)
{
    if (techtree->scroll_left_button_render_area)
    {
        TDrawArea__destructor(techtree->scroll_left_button_render_area);
        operator_delete_internal(techtree->scroll_left_button_render_area);
        techtree->scroll_left_button_render_area = NULL;
    }

    if (techtree->scroll_right_button_render_area)
    {
        TDrawArea__destructor(techtree->scroll_right_button_render_area);
        operator_delete_internal(techtree->scroll_right_button_render_area);
        techtree->scroll_right_button_render_area = NULL;
    }

    if (techtree->other_button_pic)
    {
        TShape__destructor(techtree->other_button_pic);
        operator_delete_internal(techtree->other_button_pic);
        techtree->other_button_pic = NULL;
    }
}

__declspec(naked) void on_tech_tree_destructor() //0046405C
{
    __asm
    {
        mov     ecx, esi
        call    do_on_tech_tree_destructor
        mov     edi, [esi + 820h]
        mov     eax, 00464062h
        jmp     eax
    }
}

// RETIRED (batch N2, the RGE_Object_List.cpp bake): the canonical
// RGE_Object_List__removeAllObjects_new now lives in
// src/engine/object/RGE_Object_List.cpp with this handler's node-free
// behavior folded in (the REMOVEALL_FREE_NODES marker there). The body is
// tombstoned per the collision naming rule; the hook site below retired.
//void __fastcall RGE_Object_List__removeAllObjects_new(RGE_Object_List* ol)
//{
//    RGE_Object_Node* node = ol->list;
//    RGE_Object_Node* node_cur;
//
//    while (node)
//    {
//        if (node->node)
//            node->node->__vecDelDtor( 1);
//        node_cur = node;
//        node = node->next;
//        free_internal(node_cur);
//    }
//
//    ol->list = NULL;
//    ol->number_of_objects = 0;
//    ol->next_node = NULL;
//}

__declspec(naked) void on_game_id_of_resource_object() //00586F15
{
    __asm
    {
        cmp     edx, 3
        ja      bad_rtype
        mov     eax, [edi + edx * 4 + 1F34h]
        mov     ecx, 00586F1Ch
        jmp     ecx

bad_rtype:
        mov     ecx, 0058745Ah
        jmp     ecx
    }
}

__declspec(naked) void on_stop_sound_system_sound_num() //00427AD4
{
    __asm
    {
        mov     dword ptr [esi + 8Ch], 0
        mov     word ptr [esi + 88h], 0
        mov     eax, 00427ADEh
        jmp     eax
    }
}

bool __fastcall is_building_target_class(int object_group)
{
    switch (object_group)
    {
    case 11:    //cruiser
    case 34:    //undeployed cannon
    case 35:    //pummel
    case 36:    //cannon
        return true;
    case 32:    //artillery
    case 43:    //bomber
        return current_loaded_version < 9;
    default:
        return false;
    }
}

__declspec(naked) void targeting_classes_sort_buildings() //0041AAFE
{
    __asm
    {
        push    ecx
        mov     ecx, eax
        call    is_building_target_class
        test    al, al
        pop     ecx
        jz      set_buildings_last
        mov     eax, 0041AB2Bh
        jmp     eax

set_buildings_last:
        mov     eax, 0041AB1Ch
        jmp     eax
    }
}

void __stdcall on_setup_replay_controls_player_drop_do(TRIBE_Screen_Game* game_screen)
{
    RGE_Player* player = RGE_Base_Game__get_player(*base_game);
    TDropDownPanel__set_line_by_id(
        game_screen->watching_player_drop,
        player ? player->id : (*comm)->mCommandLog->mRecordedPlayer);
}

__declspec(naked) void on_setup_replay_controls_player_drop() //00502C34
{
    __asm
    {
        push    esi
        call    on_setup_replay_controls_player_drop_do
        mov     ecx, 00502C52h
        jmp     ecx
    }
}

TRIBE_Building_Object* cancel_exception_obj = NULL;

void __stdcall construction_cancel_desolid_fix_do(TRIBE_Building_Object* obj)
{
    if (current_loaded_version >= 9)    //1.5.5
    {
        UNIT_EXTRA* ud = createUnitExtra((RGE_Static_Object*)obj);
        if (ud->solidifyCounter <= 0)
        {
            cancel_exception_obj = obj;
            TRIBE_Building_Object__cancel_desolid_buildings_under_building(obj);
            cancel_exception_obj = NULL;
            ud->solidifyCounter++;
            ud->keepUnitExtra = true;
        }
    }
    else
    {
        TRIBE_Building_Object__solidifyBuildingBeingConstructed(obj);
        TRIBE_Building_Object__cancel_desolid_buildings_under_building(obj);
    }
}

__declspec(naked) void construction_cancel_desolid_fix() //00556511
{
    __asm
    {
        push    esi
        call    construction_cancel_desolid_fix_do
        mov     eax, 0055651Fh
        jmp     eax
    }
}

void __fastcall TRIBE_Building_Object__cancel_build_exception(TRIBE_Building_Object* obj)
{
    if (obj != cancel_exception_obj)
        TRIBE_Building_Object__cancel_build(obj);
}

bool __fastcall cross_check_info_check_range(int rangeX, int rangeY)
{
    return (rangeX >= 3 || rangeY >= 3);
}

__declspec(naked) void cross_check_info_fix() //004E00E6
{
    __asm
    {
        jle     cross_check_info_loop_exit //004E00EC
        push    eax
        push    edx
        push    ecx
        mov     ecx, ebp
        mov     edx, edi
        call    cross_check_info_check_range
        pop     ecx
        pop     edx
        test    al, al
        pop     eax
        jz      cross_check_info_loop_exit
        mov     eax, 004DFFA8h
        jmp     eax

cross_check_info_loop_exit:
        cmp     eax, 0FFFFFFFFh
        mov     eax, 004E00EFh
        jmp     eax
    }
}

#pragma optimize( "s", on )
void setMiscBugfixHooks(int ver)
{
    //read-only fix for data\*.dat
    writeDword(0x004D5B62, GENERIC_READ);

    //darkside cheat crash
    setHook((void*)0x0060429C, darkside_cheat_fix);

    //error.txt fix
    writeData(0x0068F14C, "error.txt", 10);
    setHook((void*)0x0048F7BD, error_txt_fopen_fix);

    //renderer fix (THIS_COD)
    writeNops(0x0064DC8D, 25);

    //workaround for annex unit crash from state 0
    // retired 2026-12-03: baked into the owned TRIBE_Building_Object__update
    // (the state-0 facet arm's sprite null guard - the // ANNEX_CRASH marker
    // in src/engine/object/TRIBE_Building_Object.cpp).
    //setHook((void*)0x00555640, annex_unit_crash_mitigation);

    //MP mouse lag
    writeByte(0x0049F686, 0x0C);
    writeWord(0x0049F906, 0x9090);
    writeByte(0x00429541, 0xEB);

    //wndproc loop delay
    writeDword(0x00425EA6, 0x0674023C);
    writeDword(0x00425EAA, 0x013C042C);
    writeByte(0x00425EAE, 0x77);

    //one player in MP
    writeByte(0x005154D9, 0xEB);
    writeByte(0x00519A06, 0xEB);

    //disabled ungrouped AI alliance
    writeByte(0x0061E2EB, 0xEB);

    //from old patch:
    //full map print ratios
    writeByte(0x0045D4BD, 8);
    writeByte(0x0045D4CA, 1);
    writeByte(0x0045D4DC, 0xFF);

    //post game view for sp
    writeByte(0x004F87AD, 0x4C);
    writeByte(0x004F89CE, 0xEB);
    writeByte(0x004F89CF, 0x1F);
    writeByte(0x004F89E1, 0xEB);
    writeByte(0x004F8A13, 0x66);
    writeByte(0x004F8A14, 0x90);

    //remove high graphics fambaa ring
    writeByte(0x0061F4A4, 0xEB);
    
    //chat stutter
    setHook((void*)0x004CD00A, chat_stutter_fix);

    //high civ UI fix
    writeByte(0x004FDB68, 0);

    //timeGetTime unsigned
    writeByte(0x004CD8EE, 0x72);
    writeByte(0x004F9980, 0x84);

    //chat display time
    writeDword(0x004CCAD0, 15000);

    //mirror random sound fix
    setHook((void*)0x00517484, random_sound_start);
    setHook((void*)0x0051B2A1, random_sound_countdown);

    //minimap terrain toggle
    setHook((void*)0x004FA199, minimap_terrain_1);
    setHook((void*)0x004FC12E, minimap_terrain_2);

    //minimap scroll update
    setHook((void*)0x004C21A2, set_view_loc_minimap_update);

    //remove forced map redraw
    writeNops(0x0061F04E, 7);

    //map redraw on pause
    writeByte(0x004F8E0B, 0xEB);

    //remove GetMessage loop
    writeByte(0x00425EC1, 0xEB);

    //new idle worker button handling
    setHook((void*)0x004F8AFB, (void*)0x004F8C78);
    setHook((void*)0x004F8AEB, on_handle_idle_button);

    //#include_drs
    writeNops(0x004E27A6, 6);

    //#include
    writeNops(0x004E2773, 6);

    //#include_drs random_map.def 54000
    setHook((void*)0x004E27D4, include_random_map_def_1);
    setHook((void*)0x004E1664, include_random_map_def_2);
    setHook((void*)0x005CA812, include_random_map_def_setup);

    //num resource lists
    writeByte(0x005CDDDD, 16);

    if (ver == VER_EF)
    {
        //trawler right click shipyard
        setHook((void*)0x005F7D1E, on_shipyard_target_task);

        //trawler dropsite zone
        // retired 2026-11-28: baked into TRIBE_Combat_Object__useSameZoneDropsite_new
        // (src/engine/object/TRIBE_Combat_Object.cpp - the verbatim adoption),
        // see 0x0055D410. The owned replacement hooks the entry; re-enabling this
        // line would overwrite the owned E9 (the entry-fight class).
        //setHook((void*)0x0055D410, useSameZoneDropsite_new);

        //exclude rs fort annex power droid
        // BAKED 2026-12-05 (owner-directed): the handler's group-61 gate
        // (current_loaded_version < 8 || id != 4798) is now inside the owned
        // RGE_Static_Object::gbg_isMilitaryUnit member body
        // (src/engine/object/RGE_Static_Object.cpp). The earlier retirement
        // claim "the handler's group switch = the same predicate" was WRONG -
        // the vanilla (and the owned body until the bake) returns 1 for
        // group 61 unconditionally, so the exclusion was dead since the
        // Static conversion owned the entry. STAYS RETIRED (the entry-fight
        // class - re-enabling would overwrite the owned E9).
        //setHook((void*)0x0054B4E0, RGE_Static_Object__gbg_isMilitaryUnit_new);

        //artillery and bomber building targeting
        setHook((void*)0x0041AAFE, targeting_classes_sort_buildings);

        //construction cancel obstruction error
        // retired 2026-12-03: baked into the owned
        // TRIBE_Building_Object__build_new (the
        // // CONSTRUCTION_CANCEL_DESOLID_FIX block - the version-gated
        // UNIT_EXTRA-guarded cancel_desolid with the shared
        // cancel_exception_obj marker; after hooking the build entry this
        // mid-function setHook is dead code, the target 0x00556511 inside
        // its range).
        //setHook((void*)0x00556511, construction_cancel_desolid_fix);
        // retired 2026-12-03: baked into TRIBE_Building_Object__cancel_desolid_
        // buildings_under_building_new (the call-redirect folded - the owned
        // body calls the :727 guard at the 0x55824D site; the marker armed by
        // build_new's CONSTRUCTION_CANCEL_DESOLID_FIX block).
        //setHookCall((void*)0x0055824D, TRIBE_Building_Object__cancel_build_exception);
    }

    //rec header fix
    setHook((void*)0x0042F0B6, rec_header_pos_fix);

    //tooltip hotkey text position
    setHook((void*)0x00501132, on_hotkey_text);

    //wall double click
    writeNops(0x005FBCF1, 6);

    //double click pick sleeping objects
    setHook((void*)0x005FBDC3, on_dbl_click_sleeping_objects);

    //game screen nullptr player update
    setHook((void*)0x005CEBBE, on_player_update_game_screen);

    //MP setup screen scenario name
    writeNops(0x005219BD, 0x17);

    //get next logged command memory leak
    setHook((void*)0x0042F4B7, on_get_next_logged_command);
    writeNops(0x0042F4DA, 9);
    writeNops(0x0042F50F, 9);

    //airspace manager memory leak
    writeNops(0x00414103, 2);
    writeNops(0x0041410D, 2);

    //unit group memory leak
    setHook((void*)0x0047E0E6, on_unit_group_destructor);

    //info ai memory leak
    setHook((void*)0x00585496, on_info_ai_destructor);

    //tech tree memory leak
    setHook((void*)0x0046405C, on_tech_tree_destructor);

    //object list memory leak
    // RETIRED (batch N2): the target is owned - install_object's
    // RGE_Object_List__removeAllObjects_new carries this handler's node-free
    // behavior baked (the REMOVEALL_FREE_NODES marker in RGE_Object_List.cpp).
    //setHook((void*)0x004AEA70, RGE_Object_List__removeAllObjects_new);

    //game id of resource object bad rtype
    setHook((void*)0x00586F15, on_game_id_of_resource_object);

    //sound crash on host migration
    setHook((void*)0x00427AD4, on_stop_sound_system_sound_num);

    //watching player dropdown
    setHook((void*)0x00502C34, on_setup_replay_controls_player_drop);

    //cross check info loop fix
    //setHook((void*)0x004E00E6, cross_check_info_fix);
}
#pragma optimize( "", on )
