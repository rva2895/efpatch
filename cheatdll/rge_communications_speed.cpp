#include "stdafx.h"
#include "rge_communications_speed.h"

// S4+S5 stream mode (docs ยง9): defined in serverrelay.cpp. The engine
// hooks here gate on these at runtime - declared before every user so the
// inline asm in each naked hook resolves them.
extern volatile LONG g_sr_serverTurns;
extern volatile LONG g_sr_catchUp;

__declspec(naked) void onBufferTimeToUse() //00447B79
{
    __asm
    {
        // S4+S5 stream mode + catch-up (docs ยง9): while the grant frontier is
        // more than one turn ahead of the engine (a recovery burst, the
        // match-start schedule adoption), grant every frame unconditionally -
        // the metering wait is skipped, the budget accounting is preserved
        // (TotalBufferFramesRemaining decrements, LastFrameHadTime=1, the turn
        // ends at BF frames), so the backlog drains at the loop rate and the
        // game-time converges to the field's from below (never exceeds 1:1).
        // Vanilla path: the patched budget shape ((frames_run+1) x G) as before.
        cmp     dword ptr [g_sr_serverTurns], 0
        je      vanilla_bttu
        cmp     dword ptr [g_sr_catchUp], 0
        je      vanilla_bttu
        sub     ecx, edx                           ; the native budget compute
        inc     ecx                                ; (00447B79..7D, replayed)
        imul    ecx, eax
        mov     [esi+22Ch], ecx                    ; BufferTimePassed = budget (00447B91)
        dec     edx                                ; the native granted path (00447BCB):
        mov     dword ptr [esi+23Ch], 1            ;   LastFrameHadTime = 1
        mov     [esi+124h], edx                    ;   the new remaining
        pop     esi
        retn    4                                  ; eax = [esi+12Ch]: the frame time
                                                   ; step - the native return contract
    vanilla_bttu:
        sub     ecx, edx
        inc     ecx
        imul    ecx, eax
        push    00447B7Eh
        ret
    }
}

int dword_7A5390[9] = { 0 };
int dword_7A53B4 = 0;
int dword_7A53B8 = 0;

// S4+S5 stream mode (docs ยง9): the server owns pacing - the host's
// AnalyzeGameSpeed heuristic is NEUTERED while stream mode is active (no
// client-side pace decisions, no competing 'S' originator; the schedule
// changes ride the per-window RELEASE instead). Defined in serverrelay.cpp.
extern volatile LONG g_sr_serverTurns;
extern volatile LONG g_sr_catchUp;   // S4+S5: the grant-backlog flag (serverrelay.cpp)
extern volatile LONG g_sr_catchUp;   // S4+S5: the grant-backlog flag (serverrelay.cpp)

// S4+S5 Form C (docs \): the server-granted schedule change request mailbox
// (defined in serverrelay.cpp; set by the pump on a RELEASE carrying changed
// {BF, G}). The emission handler below consumes it on the game thread and
// emits the native 'S' through the real SendSpeedChange with these values -
// CommOut performs the NATIVE serial stamping (GTDSerialNo++ and
// PlayerHighSerialNumber[Me] at 004395CE), the engine's own bookkeeping.
extern volatile LONG g_sr_schedReqPending;
extern volatile LONG g_sr_schedReqBF;
extern volatile LONG g_sr_schedReqG;
extern void* g_sr_SendSpeedChange;   // 004383B0, the native emission entry

__declspec(naked) void onAnalyzeGameSpeed() //00448036
{
    __asm
    {
        // Form C (docs ?ง9): the emission-arm handler. Stream mode: the
        // schedule is the server's; the only emission happens when the
        // server has granted a schedule change (the pending request carried
        // in the release's {BF, G}). The emission calls the NATIVE
        // SendSpeedChange (004383B0): its MeHost/Multiplayer gates run, it
        // builds the {BF, G, ExecTurn = current_turn + inc} content and
        // emits through CommOut with the NATIVE serial stamping
        // (GTDSerialNo++ and PlayerHighSerialNumber[Me] at 004395CE) - the
        // engine's own serial bookkeeping, untouched by the shim. The
        // emitted 'S' is diverted (H1, 'S' in the divert set) to the server,
        // which re-stamps ExecTurn with the window turn and relays to ALL
        // members including the origin - the host applies via its own echo,
        // like every client. No request means no emission (the server is
        // the schedule authority). Vanilla: the trampoline replays the
        // stolen bytes and continues the native body.
        cmp     dword ptr [g_sr_serverTurns], 0
        je      vanilla_analyze
        cmp     dword ptr [g_sr_schedReqPending], 0
        je      analyze_noemit
        mov     ecx, [esi + 108h]           ; this = the comm handler (SendSpeedChange's this)
        push    0                           ; turn = 0: the native ExecTurn auto-fill current_turn + inc
        push    dword ptr [g_sr_schedReqG]
        push    dword ptr [g_sr_schedReqBF]
        call    dword ptr [g_sr_SendSpeedChange]
        and     dword ptr [g_sr_schedReqPending], 0    ; consumed
        mov     eax, 1                      ; changed
        jmp     ag_ret1

analyze_noemit:
        xor     eax, eax                    ; not changed - no emission without the server request
        jmp     ag_ret1

ag_ret1:
        pop     edi
        pop     esi
        pop     ebp
        pop     ebx
        add     esp, 10h
        retn    0Ch

    vanilla_analyze:
        mov     edx, [esi + 11Ch]
        cmp     eax, 5
        jnb     short loc_7EA902
        push    0044803Bh
        ret

loc_7EA902:
        mov     ebx, 11h
        mov     edi, 1
        mov     ebp, ebx
        add     esi, 1E8h

loc_7EA914:
        mov     eax, [esp + 10h]
        push    edi; PlayerNo
        mov     ecx, [eax + 108h]; this
        mov     eax, 0043B000h
        call    eax //TCommunications_Handler::IsPlayerHuman(uint)
        test    eax, eax
        jz      short loc_7EA939
        mov     eax, [esi - 28h]
        cmp     ebx, eax
        ja      short loc_7EA931
        mov     ebx, eax

loc_7EA931:
        mov     eax, [esi]
        cmp     ebp, eax
        ja      short loc_7EA939
        mov     ebp, eax

loc_7EA939:
        inc     edi
        add     esi, 4
        cmp     edi, 9
        jle     short loc_7EA914
        mov     edx, 1Eh
        xor     ecx, ecx

loc_7EA949:
        cmp     ebp, edx
        jbe     short loc_7EA956
        inc     ecx
        add     edx, 1Eh
        cmp     ecx, 8
        jl      short loc_7EA949

loc_7EA956:
        mov     eax, dword_7A5390[ecx * 4]
        shr     edx, 2
        inc     eax
        cmp     edx, 64h; 'd'
        jbe     short loc_7EA96B
        mov     edx, 64h; 'd'

loc_7EA96B:
        mov     dword_7A5390[ecx * 4], eax
        mov     dword_7A53B4, ebp
        mov     dword_7A53B8, edx
        mov     esi, ebx
        cmp     esi, 96h; '–'
        jbe     short loc_7EA98D
        mov     esi, 96h; '–'

loc_7EA98D:
        mov     ecx, [esp + 10h]
        mov     eax, esi
        mov     ecx, [ecx + 12Ch]
        sub     eax, ecx
        cdq
        xor     eax, edx
        sub     eax, edx
        mov     eax, ebp
        cmp     esi, 11h
        jnb     short loc_7EA9AC
        mov     esi, 11h

loc_7EA9AC:
        add     eax, dword_7A53B8
        xor     edx, edx
        div     esi
        xor     edx, edx
        mov     edi, eax
        mov     eax, 7D0h
        div     esi
        xor     edx, edx
        mov     ecx, eax
        mov     eax, 11h
        div     esi
        mov     [esp + 18h], ecx
        mov     ebx, eax
        inc     ebx
        cmp     ebx, 2
        ja      short loc_7EA9DD
        mov     ebx, 2

loc_7EA9DD:
        cmp     edi, ecx
        jb      short loc_7EA9E3
        mov     edi, ecx

loc_7EA9E3:
        cmp     edi, ebx
        ja      short loc_7EA9E9
        mov     edi, ebx

loc_7EA9E9:
        push    00448104h
        ret
    }
}

__declspec(naked) void onDoCycleCallBufferTimeToUse() //00432E46
{
    __asm
    {
        mov     eax, 00447AF0h
        call    eax //RGE_Communications_Speed::BufferTimeToUse(ulong)
        mov     esi, [ebp + 15FCh]
        test    eax, eax
        jz      loc_5D2E9F
        mov     cl, [esi + 124h]
        mov     dl, [ebp + 10C8h]
        test    cl, cl
        jnz     loc_5D2E9F
        xor     eax, eax

loc_5D2E9F:
        mov     ecx, 004336F8h
        jmp     ecx
    }
}

#pragma optimize( "s", on )
void setRGECommunicationsSpeedHooks()
{
    writeByte(0x00448129, 0xEB);
    writeByte(0x00447A13, 0x11);
    writeByte(0x00447947, 0x11);
    writeByte(0x0044794B, 0x11);
    writeByte(0x004474E4, 0x1E);

    setHook((void*)0x00447B79, onBufferTimeToUse);
    setHook((void*)0x00448036, onAnalyzeGameSpeed);

    //on evaluate player message
    writeByte(0x0043589E, 0x90);
    writeByte(0x004383EE, 0x90);
    writeByte(0x004383FA, 8);

    setHook((void*)0x00432E46, onDoCycleCallBufferTimeToUse);

    //rge communications synchronize
    writeByte(0x004494BA, 0x3C);

    writeByte(0x00432D50, 4);
    writeByte(0x00434D9B, 4);
    writeByte(0x004350FD, 4);
    writeByte(0x004332FC, 3);
}
#pragma optimize( "", on )
