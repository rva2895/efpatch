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

// S4+S5 Form C, FINAL: the schedule rides the release - the shim writes it
// into the speed object (Future{BF,G} + NextLatencyChangeTurn) and the
// engine's own turn-indexed reload applies it. This arm emits nothing in
// stream mode: the native 'S' path (SendSpeedChange -> CommOut -> server
// collection -> 1-slot SetFutureSpeedChange mailbox) raced each client's
// local application timing - one client applied what another dropped -
// and is retired. Vanilla mode: the trampoline replays the stolen bytes
// into the native AnalyzeGameSpeed body unchanged.

__declspec(naked) void onAnalyzeGameSpeed() //00448036
{
    __asm
    {
        // Form C, FINAL: the emission arm. Stream mode: NO emission - the
        // schedule rides the release (the shim writes Future{BF,G} +
        // NextLatencyChangeTurn into the speed object; the engine's own
        // reload applies it). The native 'S' path is retired - it raced
        // each client's local application timing. Vanilla: the trampoline
        // replays the stolen bytes into the native body.
        cmp     dword ptr [g_sr_serverTurns], 0
        je      vanilla_analyze
        xor     eax, eax                    ; not changed - the schedule
        jmp     ag_ret1                     ; rides the release (shim-applied);
                                            ; the engine never originates an 'S'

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

// The grant-decision helper (the 0x432E46 call-site wrapper's tail).
// S4+S5 stream mode makes the WORLD CLOCK TURN-DETERMINED:
//   1. the surplus clamp - the vanilla refill can exceed BF per turn (the
//      catch-up); that surplus granted extra frames whose wall slice
//      inflated the world clock 2x+ on bursting clients - every executed
//      turn now grants exactly BF frames;
//   2. the constant slice - a granted frame advances exactly G of game
//      time (world_time_delta = CurrentBufferGranularity), replacing the
//      wall frame interval - world_time = SUM(applied BF*G) over executed
//      turns, a pure function of the server stream, identical on every
//      client (WT@turn equality - the 'M' WTime checksum becomes sound).
// The fast-forward is untouched: the bypass grants at loop rate, the drain
// is still BF frames per turn - the clock advances schedule-time during
// the burst and lands exactly on the field's SUM. Vanilla mode: frameTime
// != 0 AND the budget remaining != 0, unchanged.
static int __fastcall sr_bttu_grant(int frameTime, RGE_Communications_Speed* sp)
{
    if (!InterlockedCompareExchange(&g_sr_serverTurns, 0, 0)) {
        if (frameTime != 0 && sp && sp->TotalBufferFramesRemaining != 0)
            return frameTime;
        return 0;
    }
    if (!sp || frameTime == 0)
        return 0;
    if (sp->TotalBufferFramesRemaining > sp->CurrentBufferFrames)
        sp->TotalBufferFramesRemaining = sp->CurrentBufferFrames;
    if (!sp->TotalBufferFramesRemaining)
        return 0;
    if (base_game && *base_game && (*base_game)->world)
        (*base_game)->world->world_time_delta = sp->CurrentBufferGranularity;
    return frameTime;
}

__declspec(naked) void onDoCycleCallBufferTimeToUse() //00432E46
{
    __asm
    {
        mov     eax, 00447AF0h
        call    eax //RGE_Communications_Speed::BufferTimeToUse(ulong) - eax = frameTime
        mov     edx, [ebp + 15FCh]          ; the Speed object
        mov     ecx, eax                    ; frameTime
        call    sr_bttu_grant               ; the schedule-clock grant decision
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
