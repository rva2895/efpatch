#include "stdafx.h"
#include "expldroid.h"

__int16* expl_list = NULL;
int expl_n = 0;
bool expl_installed = false;

bool __fastcall is_not_expl(__int16 id)
{
    return !is_id_in_list(id, expl_list, expl_n);
}

__declspec(naked) void expl1() //0040215F
{
    __asm
    {
        mov     cx, [eax + 18h]
        call    is_not_expl
        test    al, al
        mov     eax, 00402165h
        jmp     eax
    }
}

__declspec(naked) void expl2() //0055A881
{
    __asm
    {
        mov     cx, [ecx + 18h]
        call    is_not_expl
        test    al, al
        mov     eax, 0055A887h
        jmp     eax
    }
}

__declspec(naked) void expl3() //0055BE40
{
    __asm
    {
        push    ecx
        push    edx
        mov     cx, [ebp + 18h]
        call    is_not_expl
        test    al, al
        pop     edx
        pop     ecx
        mov     eax, 0055BE46h
        jmp     eax
    }
}

__declspec(naked) void expl4() //005B6DF2
{
    __asm
    {
        mov     cx, [eax + 18h]
        call    is_not_expl
        test    al, al
        mov     eax, 005B6DF8h
        jmp     eax
    }
}

void __cdecl expl_droid_hooks_atexit()
{
    free(expl_list);
}

#pragma optimize( "s", on )
void __cdecl expl_droid_hooks()
{
    // retired 2026-11-26: baked into RGE_Action_Attack__update_new
    // (cheatdll/src/engine/action/RGE_Action_Attack.cpp), see 0x0040215F -
    // the WORK_2 immediate-fire gate now tests expl_list membership in the
    // replacement (conditional on expl_installed; // <EXPL_DROID> markers).
    //setHook((void*)0x0040215F, &expl1);
    // retired 2026-12-01: baked into TRIBE_Combat_Object__update_new
    // (cheatdll/src/engine/object/TRIBE_Combat_Object.cpp), see 0x0055A881 -
    // the suicide gate now tests expl_list membership in the replacement
    // (conditional on expl_installed; the EXPL_DROID markers).
    //setHook((void*)0x0055A881, &expl2);
    // retired 2026-11-30: baked into TRIBE_Combat_Object__attack3_new
    // (cheatdll/src/engine/object/TRIBE_Combat_Object.cpp), see 0x0055BE40 -
    // the suicide gate now tests expl_list membership in the replacement
    // (conditional on expl_installed; // <EXPL_DROID> markers).
    //setHook((void*)0x0055BE40, &expl3);
    setHook((void*)0x005B6DF2, &expl4);

    efpatch_atexit(expl_droid_hooks_atexit);
}
#pragma optimize( "", on )

void initExplDroid(const wchar_t* prefix, const wchar_t* filename)
{
    load_ids_from_txt(
        prefix,
        filename,
        &expl_list,
        &expl_n,
        &expl_installed,
        expl_droid_hooks,
        L"Loading suicide attack unit list"
    );
}
