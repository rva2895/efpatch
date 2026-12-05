// ----------------------------------------------------------------------------
// UnitAIModule - the per-unit tactical-AI module (the base class).
//
// THE FAMILY: one module instance per Combat+ unit (the unit's unitAIValue
// @+0x7C = 124; allocated by the OWNED TRIBE_Combat_Object::initUnitAI
// group switch - 14 derived Tribe*UnitAIModule classes, ctor range
// 0x5B1BC0-0x5B8710, the allocation sizes 416/420/428 walked at the
// initUnitAI decode). The module runs the per-unit order/notify state
// machine: the queue pairs (@+0x10-0x24), the current order/action/target
// block (@+0x28-0x5C), the timers, the patrol block (@+0x180-0x184), the
// process* dispatch family. THIS FILE = the micro tier: batch A1 (the
// field getters/setters and the trivial overrides) + batch A2 (the
// queue/target/patrol/timer micro-set + the two notify forwarders + the
// visibility probe + the stateName switch). The vftable-slot
// functions (owner/convertToLOSResourceType/canAttackUnitAtNeutrality/
// processIdle_do_nothing/notifyCommander*/importantWhenDead/stateName)
// carry DATA XREFs from the base AND derived
// vftables - the entry hook covers every dispatch through them.
//
// STRUCT GROUNDINGS (struct UnitAIModule @idb_types.h:4438; vfptr line
// 4439 = +0x00, the line arithmetic per member):
//   objectValue @+0x04 (RGE_Combat_Object* - the module's unit),
//   orderQueueSizeValue @+0x10, currentOrderValue @+0x28,
//   currentActionValue @+0x30, currentTargetValue @+0x34,
//   currentTargetTypeValue @+0x38, lastActionValue @+0x54,
//   lastTargetTypeValue @+0x5C, mPatrolPath @+0x180 (BPath*; corroborated
//   by the Move_To decode's verified mPatrolCurrentWaypoint @+0x184
//   immediately after).
// THE ABI: __fastcall per the project convention - the DWORD dummy only on
// the originals carrying stack args (the 2026-11-21 ruling).
// ----------------------------------------------------------------------------
#include "stdafx.h"
#include "../object/RGE_Action_Types.h"       // the RGE_UNITAI_ACTION registry (the actionRequiresLiveTarget decode)
#include "airtoair.h"                          // get_adjusted_target_type_id (the air-to-air bake in canAttackUnit_new)
#include "groundtoair.h"                       // is_ground_to_air_unit (the ground-to-air bake in canAttackUnit_new)
#pragma float_control(precise, on, push)   // the file-wide x87 53-bit model (the precision census 2026-12-05)

// ----------------------------------------------------------------------------
// currentAction @0x005F4D70 [0x5F4D70,0x5F4D74) - the currentActionValue
// getter. The live-cited consumers (our owned Explore/attack decodes) call
// the idb :5586 constant - it routes here once owned.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__currentAction_new(UnitAIModule* this_)
{
    return this_->currentActionValue;   // asm 0x5F4D70 (mov eax,[ecx+30h])
}

// ----------------------------------------------------------------------------
// convertToLOSResourceType @0x0041E4A0 [0x41E4A0,0x41E4A4) - the BASE
// always-fails form: -1 regardless of the type arg (the derived overrides
// - Civilian 0x5B2FF0, FishingShip 0x5B62A0 - consume the arg and are
// separate decodes). Vftable-slotted (base + HuntedAnimal + ...).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__convertToLOSResourceType_new(
    UnitAIModule* this_, DWORD dummy, int type)
{
    (void)this_;
    (void)type;
    return -1;                          // asm 0x41E4A2 (or eax,0FFFFFFFFh); 0x41E4A3 retn 4
}

// ----------------------------------------------------------------------------
// currentOrder @0x00419160 [0x419160,0x419164) - the currentOrderValue
// getter (@+0x28). The live-cited consumer: RGE_Action_Attack__update.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__currentOrder_new(UnitAIModule* this_)
{
    return this_->currentOrderValue;    // asm 0x419160 (mov eax,[ecx+28h])
}

// ----------------------------------------------------------------------------
// currentTarget @0x00419220 [0x419220,0x419224) - the currentTargetValue
// getter (@+0x34).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__currentTarget_new(UnitAIModule* this_)
{
    return this_->currentTargetValue;   // asm 0x419220 (mov eax,[ecx+34h])
}

// ----------------------------------------------------------------------------
// currentTargetType @0x00419230 [0x419230,0x419234) - the
// currentTargetTypeValue getter (@+0x38).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__currentTargetType_new(UnitAIModule* this_)
{
    return this_->currentTargetTypeValue;   // asm 0x419230 (mov eax,[ecx+38h])
}

// ----------------------------------------------------------------------------
// lastTargetType @0x00419240 [0x419240,0x419244) - the lastTargetTypeValue
// getter (@+0x5C).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__lastTargetType_new(UnitAIModule* this_)
{
    return this_->lastTargetTypeValue;  // asm 0x419240 (mov eax,[ecx+5Ch])
}

// ----------------------------------------------------------------------------
// canAttackUnitAtNeutrality @0x005B2910 [0x5B2910,0x5B2916) - the BASE
// always-true form (1 regardless of oID). Vftable-slotted (base + Lion +
// ...). The derived overrides (Priest 0x5B4D80, Soldier 0x5B7D70 - shared
// by Tower, Siege 0x5B8440) are separate decodes.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__canAttackUnitAtNeutrality_new(
    UnitAIModule* this_, DWORD dummy, int oID)
{
    (void)this_;
    (void)oID;
    return 1;                           // asm 0x5B2910 (mov eax,1); 0x5B2915 retn 4
}

// ----------------------------------------------------------------------------
// processIdle_do_nothing @0x005B3DC0 [0x5B3DC0,0x5B3DC6) - the shared
// processIdle override that does nothing and returns the module state 5
// (the process* family's next-state code - the registry candidate).
// Vftable-slotted (Civilian, TransportShip, TradeShip, ...). The two
// stack args are the processIdle family form (doSearch, ...) - both
// unconsumed by the base body.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__processIdle_do_nothing_new(
    UnitAIModule* this_, DWORD dummy, int, int)
{
    (void)this_;
    return 5;                           // asm 0x5B3DC0 (mov eax,5); 0x5B3DC5 retn 8
}

// ----------------------------------------------------------------------------
// owner @0x00419140 [0x419140,0x419147) - the module's unit's owner:
// objectValue (@+0x04) then the object's owner field (@+0x18, the
// RGE_Static_Object census pin). NO null guard on objectValue - faithful
// (the asm dereferences unguarded). Vftable-slotted (base + derived).
// ----------------------------------------------------------------------------
RGE_Player* __fastcall UnitAIModule__owner_new(UnitAIModule* this_)
{
    return (RGE_Player*)this_->objectValue->owner;   // asm 0x419140 (mov eax,[ecx+4]); 0x419143 (mov eax,[eax+18h]) - the TRIBE_Player*/RGE_Player* dual-naming cast (the C2 precedent)
}

// ----------------------------------------------------------------------------
// setTaskedByPlayer @0x0041E490 [0x41E490,0x41E498) - purges the notify
// queue at uTime 0 (the purgeNotifyQueue call is the idb :527 constant -
// hook-routed once that function is owned). The live-cited consumers: our
// owned setUnitAIAction/attack2 decodes.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setTaskedByPlayer_new(UnitAIModule* this_)
{
    UnitAIModule__purgeNotifyQueue(this_, 0);   // asm 0x41E490 (push 0); 0x41E492 (call); 0x41E497 retn
}

// ----------------------------------------------------------------------------
// purgeOrderQueue @0x00413000 [0x413000,0x413008) - the order queue count
// clear: orderQueueSizeValue (@+0x10) = 0 ONLY (the queue pointer and the
// items untouched - the vanilla semantics; size=0 makes them unreachable).
// The live-cited consumers: our owned enter/move_to decodes.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__purgeOrderQueue_new(UnitAIModule* this_)
{
    this_->orderQueueSizeValue = 0;     // asm 0x413000 (mov dword ptr [ecx+10h],0)
}

// ----------------------------------------------------------------------------
// hasPatrolInformation @0x00422080 [0x422080,0x42208E) - the mPatrolPath
// non-null test (@+0x180). The xor/test/setnz al form = the != 0 int
// return - the AL read IS the mask's result (the mask-fold documentation;
// the C `!= 0` compiles to the identical setnz form).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__hasPatrolInformation_new(UnitAIModule* this_)
{
    return this_->mPatrolPath != 0;     // asm 0x422080 (mov edx,[ecx+180h]); 0x422086-0x42208C (xor/test/setnz)
}

// ----------------------------------------------------------------------------
// setCurrentAction @0x00419210 [0x419210,0x41921E) - the action setter
// with the last-action mirror: lastActionValue (@+0x54) = the OLD
// currentActionValue, then currentActionValue (@+0x30) = v (the asm store
// order). The live-cited consumers: our owned setUnitAIAction decodes.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setCurrentAction_new(
    UnitAIModule* this_, DWORD dummy, int v)
{
    this_->lastActionValue = this_->currentActionValue;   // asm 0x419210/0x419217
    this_->currentActionValue = v;                        // asm 0x41921A
}

// ----------------------------------------------------------------------------
// vector_deleting_destructor @0x004185A0 [0x4185A0,0x4185BB) - the standard
// scalar delete-thunk (the sec-8 verbatim form): the dtor body call, the
// flags&1 heap free through the game's operator_delete_internal, this
// returned. Vftable slot 0.
// ----------------------------------------------------------------------------
void* __fastcall UnitAIModule__vector_deleting_destructor_new(
    UnitAIModule* this_, DWORD dummy, unsigned int flags)
{
    this_->~UnitAIModule();                             // asm 0x4185A3 (call UnitAIModule__destructor)
    if (flags & 1)                                      // asm 0x4185A8 (test byte ptr [esp+4+flags], 1)
        operator_delete_internal(this_);                // asm 0x4185AF-0x4185B0 (push esi; call operator_delete)
    return this_;                                       // asm 0x4185B8-0x4185BA (mov eax, esi)
}

// ----------------------------------------------------------------------------
// notifyCommander @0x00419E10 [0x419E10,0x419E32) - the NotifyEvent
// unpacker: the 6 event dwords pushed right-to-left (the last push =
// e->caller) into the vfptr slot 6 dispatch (call [edx+18h] = slot 6 =
// notifyCommander_2 per the UnitAIModuleVtbl @idb_types.h:7643). The
// callee's return passes through in eax. Vftable-slotted (base + derived).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__notifyCommander_new(
    UnitAIModule* this_, DWORD dummy, NotifyEvent* nEvent)
{
    return this_->vfptr->notifyCommander_2(this_,       // asm 0x419E2E (call dword ptr [edx+18h] - the explicit-this __fastcall form)
        nEvent->caller,                                 // asm 0x419E2A-0x419E2D (mov eax,[eax]; push)
        nEvent->recipient,                              // asm 0x419E27-0x419E2A ([eax+4])
        nEvent->mType,                                  // asm 0x419E23-0x419E26 ([eax+8])
        nEvent->p1,                                     // asm 0x419E1F-0x419E22 ([eax+0Ch])
        nEvent->p2,                                     // asm 0x419E1B-0x419E1E ([eax+10h])
        nEvent->p3);                                    // asm 0x419E17-0x419E1A ([eax+14h])
}

// ----------------------------------------------------------------------------
// notifyCommander2 @0x00419E40 [0x419E40,0x00419E71) - the owner-notify
// forwarder: objectValue (@+0x04) -> the unit's owner (@+0x18, the
// RGE_Static_Object census pin) -> the owner vtbl slot 76 (call
// [edx+12Ch]; TRIBE_PlayerVtbl slot 76 = notify - the game-facts "the
// owner vtbl notify" chain). THE RETURN = the literal 1 - the callee's
// return is discarded (asm 0x419E6C mov eax, 1). retn 18h = 6 stack args.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__notifyCommander2_new(
    UnitAIModule* this_, DWORD dummy, int callerID, int recipientID,
    int mType, int p1, int p2, int p3)
{
    TRIBE_Player* owner = this_->objectValue->owner;    // asm 0x419E40 (mov eax,[ecx+4]); 0x419E43 (mov ecx,[eax+18h])
    owner->vfptr->notify(owner,                         // asm 0x419E66 (call dword ptr [edx+12Ch] - slot 76; the explicit-this form)
        callerID,                                       // asm 0x419E61-0x419E65
        recipientID,                                    // asm 0x419E5C-0x419E60
        mType,                                          // asm 0x419E57-0x419E5B
        p1,                                             // asm 0x419E50-0x419E54
        p2,                                             // asm 0x419E4B-0x419E4F
        p3);                                            // asm 0x419E46-0x419E4A
    return 1;                                           // asm 0x419E6C (mov eax, 1 - the callee's return discarded)
}

// ----------------------------------------------------------------------------
// importantWhenDead @0x0041A0C0 [0x41A0C0,0x41A0F1) - the gatherable-group
// predicate: the jz chain (0x41A0C4-0x41A0E5) over the OBJECT_GROUP
// registry (DECOMP_GAME_FACTS.md) = {4 Wild Animal, 5 Monster/Trouble,
// 27 Fruit Bush, 29 Nova, 30 Ore, 31 Tree/Carbon, 60 Dangerous Animal}
// -> 1; default 0. The switch rewrite = the pure-function-of-id
// restructure (the chain order 27,4,60,5,31,30,29 preserved in the asm).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__importantWhenDead_new(
    UnitAIModule* this_, DWORD dummy, int objectType)
{
    (void)this_;
    switch (objectType) {                               // asm 0x41A0C4-0x41A0E5 (the cmp/jz chain)
    case 4:                                             // asm 0x41A0C9 (cmp eax, 4 - Wild Animal)
    case 5:                                             // asm 0x41A0D3 (cmp eax, 5 - Monster/Trouble)
    case 27:                                            // asm 0x41A0C4 (cmp eax, 1Bh - Fruit Bush)
    case 29:                                            // asm 0x41A0D8 (cmp eax, 1Fh - Nova)
    case 30:                                            // asm 0x41A0DD (cmp eax, 1Eh - Ore)
    case 31:                                            // asm 0x41A0E2 (cmp eax, 1Dh - Tree/Carbon)
    case 60:                                            // asm 0x41A0CE (cmp eax, 3Ch - Dangerous Animal)
        return 1;                                       // asm 0x41A0EC (mov eax, 1)
    default:
        return 0;                                       // asm 0x41A0E7 (xor eax, eax)
    }
}

// ----------------------------------------------------------------------------
// removeCurrentTarget @0x0041E2D0 [0x41E2D0,0x41E2F7) - the current-target
// block reset: the -1 guard on currentTargetValue (@+0x34), then the
// lastTarget mirror (lastTargetValue @+0x58 / lastTargetTypeValue @+0x5C
// = the old current values) and the block cleared: the id/type = -1, the
// x/y/z = -1.0f (mov eax, -1.0 = BF800000, the bit-pattern constant).
// The live-cited consumers: RGE_Action_Attack__update.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__removeCurrentTarget_new(UnitAIModule* this_)
{
    if (this_->currentTargetValue == -1)                // asm 0x41E2D0-0x41E2D8 (cmp [ecx+34h],-1; jz ret)
        return;
    this_->lastTargetValue = this_->currentTargetValue;         // asm 0x41E2DA-0x41E2DC
    this_->lastTargetTypeValue = this_->currentTargetTypeValue; // asm 0x41E2DD-0x41E2E2
    this_->currentTargetValue = -1;                     // asm 0x41E2E8 ([ecx+34h] = edx)
    this_->currentTargetTypeValue = -1;                 // asm 0x41E2EB ([ecx+38h] = edx)
    this_->currentTargetXValue = -1.0f;                 // asm 0x41E2EE ([ecx+3Ch] = eax)
    this_->currentTargetYValue = -1.0f;                 // asm 0x41E2F1 ([ecx+40h] = eax)
    this_->currentTargetZValue = -1.0f;                 // asm 0x41E2F4 ([ecx+44h] = eax)
}

// ----------------------------------------------------------------------------
// setCurrentTarget2 @0x0041E350 [0x41E350,0x41E37F) - the 5-arg target
// setter (retn 14h): the lastTarget mirror first (the asm store order),
// then the five current-target stores. The live-cited consumers:
// RGE_Action_Object__setUnitAIAction.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setCurrentTarget2_new(
    UnitAIModule* this_, DWORD dummy, int o, int t, float x, float y, float z)
{
    this_->lastTargetValue = this_->currentTargetValue;         // asm 0x41E350-0x41E356
    this_->lastTargetTypeValue = this_->currentTargetTypeValue; // asm 0x41E353-0x41E35D
    this_->currentTargetValue = o;                              // asm 0x41E359-0x41E364 ([esp+o])
    this_->currentTargetTypeValue = t;                          // asm 0x41E360-0x41E36B ([esp+t])
    this_->currentTargetXValue = x;                             // asm 0x41E367-0x41E372 ([esp+x])
    this_->currentTargetYValue = y;                             // asm 0x41E36E-0x41E379 ([esp+y])
    this_->currentTargetZValue = z;                             // asm 0x41E375-0x41E37C ([esp+z])
}

// ----------------------------------------------------------------------------
// importantObject @0x0041E390 [0x41E390,0x41E3BF) - the linear scan of the
// importantObjects int array (@+0x160, count @+0x164): the first
// unitType match -> 1; exhausted -> 0. Vftable-slotted (base + derived).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__importantObject_new(
    UnitAIModule* this_, DWORD dummy, int unitType)
{
    if (this_->numberImportantObjects > 0) {            // asm 0x41E396-0x41E39B (test edx,edx; jle)
        int* p = this_->importantObjects;               // asm 0x41E39D (mov ecx,[ecx+160h])
        for (int i = 0; i < this_->numberImportantObjects; i++, p++) {
            if (*p == unitType)                         // asm 0x41E3A7 (cmp [ecx], esi; jz)
                return 1;                               // asm 0x41E3B9 (mov eax, 1)
        }
    }
    return 0;                                           // asm 0x41E3B3 (xor eax, eax)
}

// ----------------------------------------------------------------------------
// visibleStatus @0x0041E3D0 [0x41E3D0,0x41E409) - the tile-visibility
// status probe: the unified visibility map row (unified_map_offsets[y],
// the MAP_SIZE-family global - common.h:136) indexed by the column, the
// tile dword tested against the OWNER's two mask fields
// (TRIBE_Player::mutualVisibleMask @+0x130 -> 0x0F fully visible;
// TRIBE_Player::mutualExploredMask @+0x12C -> 0x80 explored-only; else 0;
// the compiler-proven offsets, the A2 static_assert probe). The vMap arg
// is UNCONSUMED by the body (the asm never reads [esp+4] - the stale
// prototype arg, kept for the ABI). The neg/sbb/and 80h form = the
// branchless (mask & bits) ? 0x80 : 0.
// ----------------------------------------------------------------------------
unsigned __int8 __fastcall UnitAIModule__visibleStatus_new(
    UnitAIModule* this_, DWORD dummy, RGE_Visible_Map* vMap, int x, int y)
{
    (void)vMap;
    TRIBE_Player* owner = this_->objectValue->owner;    // asm 0x41E3D4 (mov ecx,[ecx+4]); 0x41E3E2 (mov ecx,[ecx+18h])
    unsigned int tileBits = (unsigned int)unified_map_offsets[y][x];   // asm 0x41E3D7+0x41E3E5 (mov edx,unified_map_offsets[eax*4]; mov eax,[edx+ecx*4]... the row/col forms) // MAP_SIZE: the original's disp32 here (0x41E3DA) was remapped to mapptr by mapsize.cpp:1728 - the owned read stays on the unified_map_offsets base per the owner-directed MAP_SIZE rule
    if ((owner->mutualVisibleMask & tileBits) != 0)     // asm 0x41E3E8 (test [ecx+130h], eax; jz)
        return 0x0F;                                    // asm 0x41E3F0 (mov al, 0Fh)
    return (owner->mutualExploredMask & tileBits) != 0 ? 0x80 : 0;   // asm 0x41E3FB-0x41E407 (and/neg/sbb/and 80h)
}

// ----------------------------------------------------------------------------
// setAdjustedIdleTimeout @0x0041E410 [0x41E410,0x41E449) - the idle
// timeout re-roll: idleTimeoutValue (@+0x13C) == 0 -> the adjusted field
// zeroed; else adjustedIdleTimeoutValue (@+0x138) =
// idleTimeout + rand()%(idleTimeout/2) (the unsigned div form: xor
// edx,edx; shr ecx,1; div) + idleTimeout*3/4 (lea [edi+edi*2]; shr 2).
// void - no stack args (retn).
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setAdjustedIdleTimeout_new(UnitAIModule* this_)
{
    if (this_->idleTimeoutValue == 0) {                 // asm 0x41E413-0x41E41B (mov eax,[esi+13Ch]; test; jbe)
        this_->adjustedIdleTimeoutValue = 0;            // asm 0x41E43E (mov dword ptr [esi+138h], 0)
        return;
    }
    unsigned int t = this_->idleTimeoutValue;           // asm 0x41E41E (mov edi, eax)
    unsigned int rem = (unsigned int)rand_internal() % (t >> 1);   // asm 0x41E420-0x41E42B (call _rand - the game CRT rand_internal; shr ecx,1; div ecx - edx = the remainder)
    this_->adjustedIdleTimeoutValue = rem + ((t * 3) >> 2);   // asm 0x41E42D-0x41E436 (lea eax,[edi+edi*2]; shr eax,2; add edx,eax)
}

// ----------------------------------------------------------------------------
// setRandomizedRetargetTimer @0x0041E450 [0x41E450,0x41E482) - the
// retarget timer roll: baseTime clamped to >= 1000 (cmp esi,3E8h; jnb),
// then mRandomizedRetargetTimer (@+0x188) =
// clamped + rand()%(clamped/2) + clamped*3/4 (the same unsigned div +
// lea/shr forms as setAdjustedIdleTimeout). One stack arg (retn 4).
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setRandomizedRetargetTimer_new(
    UnitAIModule* this_, DWORD dummy, unsigned int baseTime)
{
    (void)this_;
    unsigned int t = baseTime;                          // asm 0x41E451 (mov esi, [esp+4+baseTime])
    if (t < 1000)                                       // asm 0x41E456-0x41E460 (cmp esi, 3E8h; jnb)
        t = 1000;                                       // asm 0x41E460 (mov esi, 3E8h)
    unsigned int rem = (unsigned int)rand_internal() % (t >> 1);   // asm 0x41E465-0x41E470 (call _rand - the game CRT rand_internal; shr ecx,1; div ecx)
    this_->mRandomizedRetargetTimer = rem + ((t * 3) >> 2);   // asm 0x41E472-0x41E47A (lea eax,[esi+esi*2]; shr eax,2; add edx,eax)
}

// ----------------------------------------------------------------------------
// hasOrderOnQueue @0x0041E7F0 [0x41E7F0,0x41E81C) - the order-queue scan:
// the events at orderQueueValue (@+0x18), the sizeof(OrderEvent) = 36 =
// 0x24 stride (the idb OrderEvent @idb_types.h:7701), each event's
// orderType (@+4) compared against the arg; the first match -> 1.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__hasOrderOnQueue_new(
    UnitAIModule* this_, DWORD dummy, int orderNumber)
{
    for (int i = 0; i < this_->orderQueueSizeValue; i++) {      // asm 0x41E7F4-0x41E80E (the [+10h] count; the 24h stride)
        if (this_->orderQueueValue[i].orderType == orderNumber) // asm 0x41E801-0x41E806 (add eax,4; cmp [eax],[esp+4+orderNumber]; jz)
            return 1;                                           // asm 0x41E816 (mov eax, 1)
    }
    return 0;                                           // asm 0x41E810 (xor eax, eax)
}

// ----------------------------------------------------------------------------
// stateName @0x0041EB20 [0x41EB20,0x41EB55) - the state-name strings: the
// 4-case jump table (off_41EB58; the byte comparison owed at the gate):
// 0 -> "Aggressive", 1 -> "Defend", 2 -> "StandGround", 3 -> "NoAttack",
// default -> "Unknown" (the .data literals: 006893A4/0068952C/00689520/
// 00689514/006890E0). Vftable-slotted (base + HuntedAnimal + ...).
// ----------------------------------------------------------------------------
char* __fastcall UnitAIModule__stateName_new(
    UnitAIModule* this_, DWORD dummy, int n)
{
    (void)this_;
    switch (n) {                                        // asm 0x41EB24-0x41EB29 (cmp eax,3; ja default; jmp off_41EB58[eax*4])
    case 0:
        return "Aggressive";                            // asm 0x41EB30 (offset aAggressive)
    case 1:
        return "Defend";                                // asm 0x41EB38 (offset aDefend)
    case 2:
        return "StandGround";                           // asm 0x41EB40 (offset aStandground)
    case 3:
        return "NoAttack";                              // asm 0x41EB48 (offset aNoattack)
    default:
        return "Unknown";                               // asm 0x41EB50 (offset aUnknown)
    }
}

// ----------------------------------------------------------------------------
// alertMode @0x0041EB70 [0x41EB70,0x41EB91) - the alert-mode predicate:
// alertModeValue (@+0x178, u8) == 1 AND the attacking-units array empty
// (attackingUnitsValue.numberValue @+0xA0, the ManagedArray_int_ count)
// AND currentActionValue (@+0x30) == -1 -> 1; else 0. The live-cited
// consumers: our owned update/setUnitAIAction decodes.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__alertMode_new(UnitAIModule* this_)
{
    if (this_->alertModeValue != 1)                     // asm 0x41EB70-0x41EB7D (mov dl,[ecx+178h]; mov eax,1; cmp dl,al; jnz)
        return 0;
    if (this_->attackingUnitsValue.numberValue != 0)    // asm 0x41EB7F-0x41EB87 (mov edx,[ecx+0A0h]; test edx,edx; jnz)
        return 0;
    return this_->currentActionValue == -1 ? 1 : 0;     // asm 0x41EB89-0x41EB91 (cmp [ecx+30h],-1; jz -> 1; xor eax,eax)
}

// ----------------------------------------------------------------------------
// lookupObject @0x00422000 [0x422000,0x422029) - the id -> object lookup:
// the three null guards (objectValue @+0x04, the unit's owner @+0x18, the
// owner's world @+0x8C - the compiler-proven offset), then the
// RGE_Game_World__object tail call (the idb :6277 constant @0x00623DB0).
// The TRIBE_World*/RGE_Game_World* dual-naming cast per the C2 precedent.
// ----------------------------------------------------------------------------
RGE_Static_Object* __fastcall UnitAIModule__lookupObject_new(
    UnitAIModule* this_, DWORD dummy, int id)
{
    if (this_->objectValue == 0)                        // asm 0x422000-0x422005 (mov eax,[ecx+4]; test; jz)
        return 0;
    if (this_->objectValue->owner == 0)                 // asm 0x422007-0x42200C (mov eax,[eax+18h]; test; jz)
        return 0;
    if (this_->objectValue->owner->world == 0)          // asm 0x42200E-0x422016 (mov eax,[eax+8Ch]; test; jz)
        return 0;
    return RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, id);   // asm 0x422018-0x422024 (push id; mov ecx,eax; call; retn 4)
}

// ----------------------------------------------------------------------------
// getPatrolOneWay @0x00422280 [0x422280,0x42229C) - the one-way-patrol
// query: mPatrolPath (@+0x180) non-null AND the path's flags bit 0x20
// set. THE CONSTANTS (owner-directed 2026-12-05: the .rdata config dwords
// written as the literal constants): dword_656484 = 0x20 = the BPath
// one-way-patrol flag selector (bit 5 of the BBitVector dword
// @BPath+0x20) - the inferred meaning: the path created by a ONE-WAY
// patrol order (the walk-the-waypoints-once mode); the linear sibling
// selector = 0x2 in getPatrolLinear, and restorePatrolInformation
// re-checks the same 0x20 bit (asm +E7). The unsigned __int8 return =
// the asm AL form (mov al,1 / xor al,al).
// ----------------------------------------------------------------------------
unsigned __int8 __fastcall UnitAIModule__getPatrolOneWay_new(UnitAIModule* this_)
{
    return this_->mPatrolPath != 0
        && (this_->mPatrolPath->flags.valueValue & 0x20) != 0;   // asm 0x422280-0x422295 (mov eax,[ecx+180h]; test eax,eax; jz; mov ecx,ds:dword_656484; mov edx,[eax+20h]; test ecx,edx; jbe -> 0; mov al,1)
}

// ----------------------------------------------------------------------------
// getPatrolLinear @0x004222A0 [0x4222A0,0x4222BF) - the linear-patrol
// query: mPatrolPath non-null AND the path's flags bit 0x2 set. THE
// CONSTANTS: dword_656474 = 2 = the BPath linear-patrol flag selector
// (bit 1 of the BBitVector dword) - the inferred meaning: the path
// created by a LINEAR (back-and-forth / ping-pong) patrol order; the
// one-way sibling selector = 0x20 in getPatrolOneWay. The int return =
// the asm EAX form (mov eax,1 / xor eax,eax).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__getPatrolLinear_new(UnitAIModule* this_)
{
    return this_->mPatrolPath != 0
        && (this_->mPatrolPath->flags.valueValue & 2) != 0;      // asm 0x4222A0-0x4222B5 (mov eax,[ecx+180h]; test eax,eax; jz; mov ecx,ds:dword_656474; mov edx,[eax+20h]; test ecx,edx; jbe -> 0; mov eax,1)
}

// ----------------------------------------------------------------------------
// zeroPatrolInformation @0x004222C0 [0x4222C0,0x4222F4) - the patrol
// block reset: the mPatrolPath (@+0x180) BPath destructor (the idb
// constant) + the game-heap free + the null store, then
// mPatrolCurrentWaypoint (@+0x184) = 0. The live-cited consumers:
// RGE_Command__do_command_order.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__zeroPatrolInformation_new(UnitAIModule* this_)
{
    if (this_->mPatrolPath != 0) {                      // asm 0x4222C4-0x4222CC (mov edi,[esi+180h]; test; jz)
        BPath__destructor(this_->mPatrolPath);          // asm 0x4222CE-0x4222D0 (mov ecx,edi; call BPath__destructor)
        operator_delete_internal(this_->mPatrolPath);   // asm 0x4222D5-0x4222D6 (push edi; call operator_delete)
        this_->mPatrolPath = 0;                         // asm 0x4222DE (mov dword ptr [esi+180h], 0)
    }
    this_->mPatrolCurrentWaypoint = 0;                  // asm 0x4222E8 (mov dword ptr [esi+184h], 0)
}

// ----------------------------------------------------------------------------
// findOrderTarget @0x004228D0 [0x4228D0,0x0042290E) - the own-order scan:
// the order queue walked (the sizeof(OrderEvent) = 36 stride); the first
// event with a non-negative target ISSUED BY THIS UNIT (the event issuer
// @+0x00 == objectValue->id @+0x10) yields its target (@+0x0C); none ->
// -1. The leading count<=0 guard collapses into the loop condition (the
// redundant-guard elimination; asm 0x4228D9-0x4228DB).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__findOrderTarget_new(UnitAIModule* this_)
{
    for (int i = 0; i < this_->orderQueueSizeValue; i++) {      // asm 0x4228D3-0x4228F9 (mov esi,[ecx+10h]; the 24h stride)
        OrderEvent* e = &this_->orderQueueValue[i];
        if (e->target < 0)                                      // asm 0x4228E2-0x4228E7 (mov ebx,[eax+0Ch]; test ebx,ebx; jl)
            continue;
        if (e->issuer == this_->objectValue->id)                // asm 0x4228E9-0x4228F1 (mov ebx,[ecx+4]; mov ebp,[eax]; cmp ebp,[ebx+10h]; jz)
            return e->target;                                   // asm 0x422903-0x42290A (lea eax,[edx+edx*8]; mov eax,[edi+eax*4+0Ch])
    }
    return -1;                                          // asm 0x4228FE (or eax, 0FFFFFFFFh)
}

// ----------------------------------------------------------------------------
// actionRequiresLiveTarget @0x0041A100 [0x41A100,0x41A141) - the
// live-target predicate: stopAfterTargetKilledValue (@+0x168, u8) == 1,
// or the action id in the LIVE-TARGET set (the cmp/jz chain
// 0x41A109-0x41A135): 600 attack / 601 defend / 603 heal / 604 convert /
// 612 follow / 618 repair = the RGE_UNITAI_ACTION registry
// (DECOMP_GAME_FACTS.md; the enum applied per the standing rule).
// Vftable-slotted (base + HuntedAnimal + ...). The switch rewrite = the
// pure-function-of-id restructure (the chain order preserved in the asm).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__actionRequiresLiveTarget_new(
    UnitAIModule* this_, DWORD dummy, int aID)
{
    if (this_->stopAfterTargetKilledValue == 1)         // asm 0x41A100-0x41A107 (cmp byte ptr [ecx+168h], 1; jz)
        return 1;
    switch (aID) {                                      // asm 0x41A109-0x41A135
    case RGE_UNITAI_ACTION_ATTACK:                      // asm 0x41A0D (cmp eax, 258h = 600)
    case RGE_UNITAI_ACTION_DEFEND:                      // asm 0x41A114 (cmp eax, 259h = 601)
    case RGE_UNITAI_ACTION_HEAL:                        // asm 0x41A11B (cmp eax, 25Bh = 603)
    case RGE_UNITAI_ACTION_CONVERT:                     // asm 0x41A122 (cmp eax, 25Ch = 604)
    case RGE_UNITAI_ACTION_REPAIR:                      // asm 0x41A129 (cmp eax, 26Ah = 618)
    case RGE_UNITAI_ACTION_FOLLOW:                      // asm 0x41A130 (cmp eax, 264h = 612)
        return 1;                                       // asm 0x41A13C (mov eax, 1)
    default:
        return 0;                                       // asm 0x41A137 (xor eax, eax)
    }
}

// ----------------------------------------------------------------------------
// addToWaypointQueue @0x0041C4E0 [0x41C4E0,0x41C52C) - the circular
// 8-slot waypoint append: waypointQueueSizeValue (@+0x12C) wrapped to 0
// at 8, the int args converted to float (fild) stored into
// waypointQueue[size] (the 16-byte Waypoint stride: the x @+0, the y
// @+4 - the asm's (size+11)*16 form = the +4 within the stride), the
// size incremented, 1 returned.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__addToWaypointQueue_new(
    UnitAIModule* this_, DWORD dummy, int x, int y)
{
    if (this_->waypointQueueSizeValue >= 8)             // asm 0x41C4E0-0x41C4E7 (cmp [ecx+12Ch], 8; jl skips)
        this_->waypointQueueSizeValue = 0;              // asm 0x41C4E9 (mov dword ptr [ecx+12Ch], 0)
    Waypoint* w = &this_->waypointQueue[this_->waypointQueueSizeValue];   // asm 0x41C4F3-0x41C500 (eax = size; shl 4; the [eax+ecx+0ACh] base)
    w->x = (float)x;                                    // asm 0x41C4F9-0x41C500 (fild [esp+x]; fstp)
    w->y = (float)y;                                    // asm 0x41C50D-0x41C517 (fild [esp+y]; the (size+11)*16 form; fstp)
    this_->waypointQueueSizeValue++;                    // asm 0x41C51A-0x41C521
    return 1;                                           // asm 0x41C527 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// setCurrentTarget @0x0041E300 [0x41E300,0x41E34C) - the 4-arg target
// setter WITH the group fetch (the A2 setCurrentTarget2 = the raw 5-arg
// sibling): the lastTarget mirror, the four stores, then the target's
// master group read through the world lookup (owner->world ->
// RGE_Game_World__object(world, o) -> master_obj @+0x14 ->
// object_group @+0x1E = 30, the registry field; the movsx word). The
// group fetch skipped when the lookup returns null.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setCurrentTarget_new(
    UnitAIModule* this_, DWORD dummy, int o, float x, float y, float z)
{
    this_->lastTargetValue = this_->currentTargetValue;         // asm 0x41E307-0x41E30D
    this_->lastTargetTypeValue = this_->currentTargetTypeValue; // asm 0x41E30A-0x41E314
    this_->currentTargetValue = o;                              // asm 0x41E310-0x41E31B ([esp+4+oID])
    this_->currentTargetXValue = x;                             // asm 0x41E31E ([esp+x])
    this_->currentTargetYValue = y;                             // asm 0x41E317-0x41E329 ([esp+4+y])
    this_->currentTargetZValue = z;                             // asm 0x41E321-0x41E32C ([esp+4+z])
    RGE_Game_World* world = (RGE_Game_World*)this_->objectValue->owner->world;   // asm 0x41E326-0x41E332 ([esi+4]; [eax+18h]; [ecx+8Ch] - the compiler-proven offsets)
    RGE_Static_Object* obj = RGE_Game_World__object(world, o);  // asm 0x41E325-0x41E338 (push eax - oID; call RGE_Game_World__object)
    if (obj != 0) {                                             // asm 0x41E33D-0x41E33F (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41E341-0x41E348 (mov edx,[eax+14h] - the census pin; movsx eax, word ptr [edx+1Eh] - object_group @+30, the registry field)
    }
}

// ----------------------------------------------------------------------------
// notifyGroup @0x00419E80 [0x419E80,0x419ED0) - the group-notify
// forwarder: the unit's mGroupID (@+0x88, the census pin) -1 guard, the
// group fetched through the world (owner->world ->
// RGE_Game_World__getUnitGroup), then THE CUMULATIVE MEMBERSHIP CHAIN
// (asm 0x419EAB-0x419EB6: sub 1F4h; jz; sub 1Bh; jnz -> out) = the
// mType set {500, 527} (the game-facts notify registry: the own-notify
// gate + the attack4 target-side under-attack) forwarded to the group as
// notify(unitID = the unit's id @+0x10, notifyType = 0, p1 = the event
// caller, p2 = 0, p3 = 0). The mGroupID == -1 and the group == 0 arms
// return silently.
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__notifyGroup_new(
    UnitAIModule* this_, DWORD dummy, NotifyEvent* nEvent)
{
    int groupID = this_->objectValue->mGroupID;         // asm 0x419E83-0x419E86 (mov eax,[esi+4]; mov ecx,[eax+88h])
    if (groupID == -1)                                  // asm 0x419E8C-0x419E8F (cmp ecx, 0FFFFFFFFh; jz)
        return;
    RGE_Game_World* world = (RGE_Game_World*)this_->objectValue->owner->world;   // asm 0x419E91 (mov eax,[eax+18h]); 0x419E95 (mov ecx,[eax+8Ch])
    BUnitGroup* group = RGE_Game_World__getUnitGroup(world, groupID);   // asm 0x419E94-0x419E9B (push ecx - groupID; call RGE_Game_World__getUnitGroup)
    if (group == 0)                                     // asm 0x419EA0-0x419EA2 (test eax, eax; jz)
        return;
    if (nEvent->mType == 500 || nEvent->mType == 527) { // asm 0x419EA8-0x419EB6 (mov ecx,[edx+8]; sub ecx,1F4h; jz; sub ecx,1Bh; jnz - THE CUMULATIVE CHAIN)
        BUnitGroup__notify(group,                       // asm 0x419EC8-0x419ECA (mov ecx,eax; call BUnitGroup__notify)
            this_->objectValue->id,                     // asm 0x419EBA-0x419EC7 (mov edx,[esi+4]; mov ecx,[edx+10h]; push ecx - unitID)
            0,                                          // asm 0x419EC5 (push 0 - notifyType)
            nEvent->caller,                             // asm 0x419EB8-0x419EC1 (mov ecx,[edx]; push ecx - p1)
            0,                                          // asm 0x419EBF (push 0 - p2)
            0);                                         // asm 0x419EBD (push 0 - p3)
    }
}

// ----------------------------------------------------------------------------
// setState @0x0041EAB0 [0x41EAB0,0x41EB1A) - the state entry: stateValue
// (@+0x169) = v, the position snapshot (statePositionX/Y @+0x16C/0x170 =
// the unit's world_x/world_y), and when v == 3 (the NoAttack state - the
// stateName case 3 pairing): if the unit was attacking (the current
// order == 700 attack-order or the current action == 600 attack) ->
// stopObject(1) (the vfptr slot 21 - OWNED + HOOKED, the dispatch
// routes) and
// the current-target reset (the same block as removeCurrentTarget,
// guarded by the currentTargetValue != -1).
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__setState_new(UnitAIModule* this_, DWORD dummy, unsigned __int8 v)
{
    this_->stateValue = v;                                  // asm 0x41EABA (mov [esi+169h], cl)
    this_->statePositionXValue = (float)this_->objectValue->world_x;   // asm 0x41EAC3-0x41EAC6 (mov edx,[eax+48h]; mov [esi+16Ch],edx)
    this_->statePositionYValue = (float)this_->objectValue->world_y;   // asm 0x41EACC-0x41EACF (mov eax,[eax+4Ch]; mov [esi+170h],eax)
    if (v == 3) {                                           // asm 0x41EAC0-0x41EAD5 (cmp cl, 3; jnz)
        if (this_->currentOrderValue == RGE_UNITAI_ORDER_ATTACK || this_->currentActionValue == RGE_UNITAI_ACTION_ATTACK) {   // asm 0x41EAD7-0x41EAE7 (cmp [esi+28h],2BCh = 700 the attack order; jz; cmp [esi+30h],258h = 600; jnz)
            this_->vfptr->stopObject(this_, 1);             // asm 0x41EAE9-0x41EAEF (mov edx,[esi]; push 1; call [edx+54h] - slot 21, UNOWNED)
            if (this_->currentTargetValue != -1) {          // asm 0x41EAF2-0x41EAFA (mov eax,[esi+34h]; cmp eax,-1; jz)
                this_->lastTargetValue = this_->currentTargetValue;         // asm 0x41EAFC
                this_->lastTargetTypeValue = this_->currentTargetTypeValue; // asm 0x41EAFF-0x41EB02
                this_->currentTargetValue = -1;             // asm 0x41EB0A
                this_->currentTargetTypeValue = -1;         // asm 0x41EB0D
                this_->currentTargetXValue = -1.0f;         // asm 0x41EB10 (mov eax, -1.0)
                this_->currentTargetYValue = -1.0f;         // asm 0x41EB13
                this_->currentTargetZValue = -1.0f;         // asm 0x41EB16
            }
        }
    }
}

// ----------------------------------------------------------------------------
// processRetryableOrder @0x00421A50 [0x421A50,0x421ABB) - the retry
// machine: retryableOrder(lastOrderValue) (the vfptr slot 10 - UNOWNED)
// must return 1; then closestObject(lastTargetType, -1, -1, -1, -1, 0)
// (the vfptr slot 15 - UNOWNED; the trailing int* arg = NULL) must not
// return -1; then THE CUMULATIVE ORDER CHAIN (asm 0x421A80-0x421A8B: sub
// 2C5h; jz; sub 4; jnz) = the lastOrder set {709, 713} (the game-facts
// ORDER registry: the gather order / the hunt order) -> the issue via
// the vfptr slots 25/24 (gatherObject/huntObject - OWNED + HOOKED, the
// dispatch routes), and the
// branchless dec/neg/sbb/+8 form = 8 when the issue returned 1, else 7
// (the process-family next-state codes - the registry candidate).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__processRetryableOrder_new(UnitAIModule* this_)
{
    if (this_->vfptr->retryableOrder(this_, this_->lastOrderValue) != 1)   // asm 0x421A53-0x421A61 (slot 10 = [eax+28h])
        return 7;                                           // asm 0x421AB5 (mov eax, 7)
    int target = this_->vfptr->closestObject(this_,         // asm 0x421A63-0x421A77 (slot 15 = [edx+3Ch])
        this_->lastTargetTypeValue, -1, -1, -1, -1, 0);     // asm 0x421A68-0x421A72 (push 0/-1/-1/-1/-1/lastTargetType)
    if (target == -1)                                       // asm 0x421A78-0x421A7B (cmp eax, -1; jz)
        return 7;
    if (this_->lastOrderValue == RGE_UNITAI_ORDER_GATHER) {     // asm 0x421A7D-0x421A86 (sub ecx, 2C5h = 709 the gather order; jz)
        return this_->vfptr->gatherObject(this_, target, 0) == 1 ? 8 : 7;   // asm 0x421AA1-0x421AB4 (slot 25 = [edx+64h]; the dec/neg/sbb/add 8 form)
    }
    if (this_->lastOrderValue == RGE_UNITAI_ORDER_HUNT) {       // asm 0x421A88-0x421A8B (sub ecx, 4 - 709+4 = 713 the hunt order; jnz)
        return this_->vfptr->huntObject(this_, target, 0) == 1 ? 8 : 7;     // asm 0x421A8D-0x421AA0 (slot 24 = [edx+60h]; the same form)
    }
    return 7;                                               // asm 0x421AB5
}

// ----------------------------------------------------------------------------
// defendPosition @0x0041E110 [0x41E110,0x41E190) - the position-defend
// setter: the gate (unconditional || the current action == -1), then the
// lastAction mirror, the current action = DEFEND (601), the lastTarget
// mirror, the target block = the POSITION form (the id = -1, x/y = the
// args, z = the unit's world_z), defendTargetValue (@+0x4C) = -1,
// desiredTargetDistanceValue (@+0x48) = the arg. The shared group-fetch
// shape runs with the oID = -1 (the fetch returns null, the group store
// skipped - kept faithful).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__defendPosition_new(
    UnitAIModule* this_, DWORD dummy, float targetX, float targetY,
    float desiredDistance, int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41E110-0x41E124 (test eax,eax; jnz; cmp [esi+30h],-1; jz -> proceed)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41E127-0x41E130 (mov [esi+54h], eax)
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41E12A-0x41E133 (mov [esi+58h], ecx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41E12D-0x41E14C (mov [esi+5Ch], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_DEFEND;   // asm 0x41E136 (mov dword ptr [esi+30h], 259h)
    this_->currentTargetZValue = this_->objectValue->world_z;   // asm 0x41E13F-0x41E149 (fld dword ptr [eax+50h]; fstp [esi+44h])
    this_->currentTargetValue = -1;                         // asm 0x41E153 (mov dword ptr [esi+34h], 0FFFFFFFFh)
    this_->currentTargetXValue = targetX;                   // asm 0x41E145-0x41E15A
    this_->currentTargetYValue = targetY;                   // asm 0x41E14F-0x41E15D
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, -1);   // asm 0x41E160-0x41E169 (push 0FFFFFFFFh - the oID = -1; the shared template fetch, null in practice)
    if (obj != 0) {                                         // asm 0x41E16E-0x41E170 (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41E172-0x41E179 (mov ecx,[eax+14h]; movsx edx,word [ecx+1Eh] - the unreachable arm, kept faithful)
    }
    this_->desiredTargetDistanceValue = desiredDistance;    // asm 0x41E17C-0x41E187 (mov [esi+48h], eax)
    this_->defendTargetValue = -1;                          // asm 0x41E180 (mov dword ptr [esi+4Ch], 0FFFFFFFFh)
    return 1;                                               // asm 0x41E18A (mov eax, 1)
}

// ----------------------------------------------------------------------------
// enterObject @0x0041D070 [0x41D070,0x41D0F0) - the enter-object order:
// the gate, the action issue via the unit virtual enter(targetID,
// unconditional) (the vfptr slot 134 = [edx+218h]; the RGE_Combat_Object
// override) must return 1, then the lastAction mirror, the current
// action = ENTER (617), the x/y/z = -1.0f, the lastTarget mirror, the
// currentTargetValue = targetID, and the target's master group fetched
// through the world lookup.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__enterObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41D070-0x41D080 (test eax,eax; jnz; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    if (this_->objectValue->enter(targetID, unconditional) != 1)   // asm 0x41D082-0x41D096 (push eax/push edi; call [edx+218h] - slot 134; cmp eax,1; jnz)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41D098-0x41D0A1 (mov [esi+54h], eax)
    this_->currentActionValue = RGE_UNITAI_ACTION_ENTER;    // asm 0x41D0A9 (mov dword ptr [esi+30h], 269h = 617)
    this_->currentTargetXValue = -1.0f;                     // asm 0x41D0A4-0x41D0B0 (mov eax, -1.0)
    this_->currentTargetYValue = -1.0f;                     // asm 0x41D0B3
    this_->currentTargetZValue = -1.0f;                     // asm 0x41D0B6
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41D0B9-0x41D0BC (mov [esi+58h], ecx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41D0BF (mov [esi+5Ch], edx)
    this_->currentTargetValue = targetID;                   // asm 0x41D0C2 (mov [esi+34h], edi)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41D0C5-0x41D0CF (push edi - oID; call)
    if (obj != 0) {                                         // asm 0x41D0D4-0x41D0D6 (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41D0D8-0x41D0DF (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    }
    return 1;                                               // asm 0x41D0E3 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// explore @0x0041CFD0 [0x41CFD0,0x41D05E) - the explore order: the gate,
// the action issue via the unit virtual explore(tX, tY, unconditional)
// (the vfptr slot 133 = [edx+214h]; the RGE_Combat_Object override) must
// return 1, then the current action = EXPLORE (605), the lastAction and
// the lastTarget mirrors, the target block = the position form (x/y =
// the fild-converted args, z = 1.0f, the id = -1), and the shared
// group-fetch shape with the oID = -1 (null, skipped).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__explore_new(
    UnitAIModule* this_, DWORD dummy, int tX, int tY, int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41CFD0-0x41CFDF (test eax,eax; jnz -> proceed; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    if (this_->objectValue->explore(tX, tY, unconditional) != 1)   // asm 0x41CFE1-0x41CFFA (push unconditional/tY/tX; call [edx+214h] - slot 133; cmp eax,1; jnz)
        return 0;
    this_->currentTargetXValue = (float)tX;                 // asm 0x41CFFC-0x41D00C (fild [esp+4+tX]; fstp [esi+3Ch])
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41D000-0x41D009 (mov [esi+54h], ecx)
    this_->currentTargetYValue = (float)tY;                 // asm 0x41D00F-0x41D023 (fild [esp+4+tY]; fstp [esi+40h])
    this_->currentActionValue = RGE_UNITAI_ACTION_EXPLORE;  // asm 0x41D016 (mov dword ptr [esi+30h], 25Dh = 605)
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41D01D (mov [esi+58h], edx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41D020 (mov [esi+5Ch], eax)
    this_->currentTargetValue = -1;                         // asm 0x41D026 (mov dword ptr [esi+34h], 0FFFFFFFFh)
    this_->currentTargetZValue = 1.0f;                      // asm 0x41D02D (mov dword ptr [esi+44h], 1.0)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, -1);   // asm 0x41D034-0x41D03F (push 0FFFFFFFFh - the oID = -1; call)
    if (obj != 0) {                                         // asm 0x41D044-0x41D046 (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41D048-0x41D04F (mov eax,[eax+14h]; movsx ecx,word [eax+1Eh])
    }
    return 1;                                               // asm 0x41D052 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// transportObject @0x0041D100 [0x41D100,0x41D193) - the transport order:
// the gate, the action issue via the unit virtual transport(tX, tY, tZ,
// unconditional) (the vfptr slot 136 = [edx+220h]; the
// RGE_Combat_Object override) must return 1, then the lastAction/lastTarget
// mirrors, the current action = TRANSPORT (614), the target block = the
// position form (the id = -1, x/y/z = the args), and the shared
// group-fetch shape with the oID = -1 (null, skipped).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__transportObject_new(
    UnitAIModule* this_, DWORD dummy, float tX, float tY, float tZ,
    int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41D100-0x41D10F (test eax,eax; jnz; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    if (this_->objectValue->transport(tX, tY, tZ, unconditional) != 1)   // asm 0x41D111-0x41D12F (push unconditional/tZ/tY/tX; call [edx+220h] - slot 136; cmp eax,1; jnz)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41D131-0x41D13A (mov [esi+54h], ecx)
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41D141-0x41D148 (mov [esi+58h], edx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41D148-0x41D14B (mov [esi+5Ch], eax)
    this_->currentTargetXValue = tX;                        // asm 0x41D13D-0x41D14F ([esp+4+tX])
    this_->currentTargetYValue = tY;                        // asm 0x41D144-0x41D163 ([esp+4+tY])
    this_->currentTargetZValue = tZ;                        // asm 0x41D14B-0x41D166 ([esp+4+tZ])
    this_->currentActionValue = RGE_UNITAI_ACTION_TRANSPORT;   // asm 0x41D155 (mov dword ptr [esi+30h], 266h = 614)
    this_->currentTargetValue = -1;                         // asm 0x41D15C (mov dword ptr [esi+34h], 0FFFFFFFFh)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, -1);   // asm 0x41D169-0x41D174 (push 0FFFFFFFFh - the oID = -1; call)
    if (obj != 0) {                                         // asm 0x41D179-0x41D17B (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41D17D-0x41D184 (mov eax,[eax+14h]; movsx ecx,word [eax+1Eh])
    }
    return 1;                                               // asm 0x41D187 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// defendObject @0x0041E070 [0x41E070,0x41E107) - the target-defend
// setter: the gate, then the TARGET FETCH (RGE_Game_World__object(world,
// targetID) - null -> return 0; the defend requires the existing
// target), the lastAction mirror, the current action = DEFEND (601), the
// target block = the TARGET position form (x/y/z = the target's
// world_x/y/z @+0x48/0x4C/0x50; the x87 fld-z/fld-y/fld-x order
// degenerates to the three direct stores), the lastTarget mirror, the
// currentTargetValue = targetID, the SECOND target fetch (faithful - the
// original re-fetches for the group), the desiredTargetDistanceValue =
// the arg, defendTargetValue (@+0x4C) = targetID (the struct pairing
// with desiredTargetDistanceValue @+0x48).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__defendObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, float desiredDistance,
    int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41E070-0x41E086 (test eax,eax; jnz; cmp [esi+30h],-1; jz -> proceed)
        return 0;
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41E089-0x41E09F (push edi - oID; call; the FIRST fetch)
    if (obj == 0)                                           // asm 0x41E09F-0x41E0A1 (test eax, eax; jnz)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41E0A8-0x41E0B2 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_DEFEND;   // asm 0x41E0AB (mov dword ptr [esi+30h], 259h)
    this_->currentTargetXValue = obj->world_x;              // asm 0x41E0BE-0x41E0C7 (fld dword ptr [eax+48h]; fstp [esi+3Ch])
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41E0C1-0x41E0CA (mov eax,[esi+34h]; mov [esi+58h], eax)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41E0B5-0x41E0CD (mov ecx,[esi+38h]; mov [esi+5Ch], ecx)
    this_->currentTargetYValue = obj->world_y;              // asm 0x41E0BB-0x41E0D0 (fld dword ptr [eax+4Ch]; fstp [esi+40h])
    this_->currentTargetValue = targetID;                   // asm 0x41E0D3 (mov [esi+34h], edi)
    this_->currentTargetZValue = obj->world_z;              // asm 0x41E0B8-0x41E0D7 (fld dword ptr [eax+50h]; fstp [esi+44h])
    RGE_Static_Object* obj2 = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41E0D6-0x41E0E3 (push edi - oID; call - the SECOND fetch, faithful)
    if (obj2 != 0) {                                        // asm 0x41E0E8-0x41E0EA (test eax, eax; jz)
        this_->currentTargetTypeValue = obj2->master_obj->object_group;   // asm 0x41E0EC-0x41E0F3 (mov ecx,[eax+14h]; movsx edx,word [ecx+1Eh])
    }
    this_->desiredTargetDistanceValue = desiredDistance;    // asm 0x41E0F6-0x41E0FD (mov [esi+48h], eax)
    this_->defendTargetValue = targetID;                    // asm 0x41E0FA (mov [esi+4Ch], edi)
    return 1;                                               // asm 0x41E101 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// moveTo3 @0x0041D480 [0x41D480,0x41D523) - the 6-arg move order: the
// gate, the action issue via the unit virtual moveTo(targetX, targetY,
// targetZ, range, unconditional, walk) (the vfptr slot 123 =
// [edx+1ECh]) must return 1, then the lastAction/lastTarget mirrors, the
// current action = MOVE (610), the target block = the position form (the
// id = -1, x/y/z = the args), and the shared group-fetch shape with the
// oID = -1 (null, skipped).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__moveTo3_new(
    UnitAIModule* this_, DWORD dummy, float targetX, float targetY,
    float targetZ, float range, int unconditional, int walk)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41D480-0x41D48F (test eax,eax; jnz; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    if (this_->objectValue->moveTo(targetX, targetY, targetZ, range, unconditional, walk) != 1)   // asm 0x41D495-0x41D4BE (push walk/unconditional/range/targetZ/targetY/targetX; call [edx+1ECh] - slot 123; cmp eax,1; jnz)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41D4C1-0x41D4CA (mov [esi+54h], ecx)
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41D4D1-0x41D4D8 (mov [esi+58h], edx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41D4D4-0x41D4D8 (mov [esi+5Ch], eax)
    this_->currentTargetXValue = targetX;                   // asm 0x41D4CD-0x41D4DF ([esp+4+targetX])
    this_->currentTargetYValue = targetY;                   // asm 0x41D4D4-0x41D4F3 ([esp+4+targetY])
    this_->currentTargetZValue = targetZ;                   // asm 0x41D4DB-0x41D4F6 ([esp+4+targetZ])
    this_->currentActionValue = RGE_UNITAI_ACTION_MOVE;     // asm 0x41D4E5 (mov dword ptr [esi+30h], 262h = 610)
    this_->currentTargetValue = -1;                         // asm 0x41D4EC (mov dword ptr [esi+34h], 0FFFFFFFFh)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, -1);   // asm 0x41D4F9-0x41D504 (push 0FFFFFFFFh - the oID = -1; call)
    if (obj != 0) {                                         // asm 0x41D509-0x41D50B (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41D50D-0x41D514 (mov eax,[eax+14h]; movsx ecx,word [eax+1Eh])
    }
    return 1;                                               // asm 0x41D517 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// purgeNotifyQueue @0x00421F50 [0x421F50,0x421FF7) - the notify-queue
// purge: the events walked (the sizeof(NotifyEvent) = 24 stride); the
// event mType == 506 (the .rdata literal 1FAh = 506 - the game-facts mType
// registry PARTIAL) purges the module when the CURRENT ACTION MATCHES THE
// EVENT's p1 (the edx register compare - NOT the MOVE constant): the
// p1 == MOVE path passes only with the current action == MOVE or ==
// EVASIVE_MOVE (616); the p1 != MOVE path passes with the current action
// == p1 directly; both then require currentOrderValue == -1. The purge =
// the current-target reset (guarded by the currentTargetValue != -1) +
// stopObject(1) (the vfptr slot 21) + the LOOP EXIT (the single purge).
// The tail: notifyQueueSizeValue (@+0x1C) = 0, lastUpdateTimeValue
// (@+0x130) = uTime (both arms).
// ----------------------------------------------------------------------------
void __fastcall UnitAIModule__purgeNotifyQueue_new(
    UnitAIModule* this_, DWORD dummy, unsigned int uTime)
{
    int n = this_->notifyQueueSizeValue;                    // asm 0x421F58 (mov ebx, [esi+1Ch])
    if (n > 0) {                                            // asm 0x421F5B-0x421F5D (cmp ebx, edi; jle)
        NotifyEvent* e = this_->notifyQueueValue;           // asm 0x421F63 (mov ecx, [esi+24h])
        for (int i = 0; i < n; i++, e++) {                  // asm 0x421F97-0x421F9D (inc edi; add ecx, 18h; cmp/jl)
            if (e->mType != 506)                            // asm 0x421F6C (cmp [ecx-4], 1FAh; jnz - the event mType @+8)
                continue;
            if (e->p1 == RGE_UNITAI_ACTION_MOVE) {          // asm 0x421F7D (cmp edx, 262h; jnz 421F8D - the p1 == MOVE path)
                if (this_->currentActionValue != e->p1      // asm 0x421F7F-0x41F84 (cmp eax, edx; jz 421F8D)
                    && this_->currentActionValue != RGE_UNITAI_ACTION_EVASIVE_MOVE)   // asm 0x41F86-0x41F8B (cmp eax, 268h; jnz 421F97)
                    continue;
                if (this_->currentOrderValue != -1)         // asm 0x421F8D-0x421F90 (cmp [esi+28h], ebp(-1); jnz)
                    continue;                               // asm -> 421F97
                if (this_->currentActionValue == e->p1) {   // asm 0x421F92-0x41F95 (cmp [esi+30h], edx; jz 421FA1)
                    if (this_->currentTargetValue != -1) {  // asm 0x41FA1-0x41FA6 (mov eax,[esi+34h]; cmp eax, ebp; jz)
                        this_->lastTargetValue = this_->currentTargetValue;         // asm 0x41FA8-0x41FAB
                        this_->lastTargetTypeValue = this_->currentTargetTypeValue; // asm 0x41FB3-0x41FB3
                        this_->currentTargetValue = -1;     // asm 0x41FB6
                        this_->currentTargetTypeValue = -1; // asm 0x41FB9
                        this_->currentTargetXValue = -1.0f; // asm 0x41FBC (mov eax, -1.0)
                        this_->currentTargetYValue = -1.0f; // asm 0x41FBF
                        this_->currentTargetZValue = -1.0f; // asm 0x41FC2
                    }
                    this_->vfptr->stopObject(this_, 1);     // asm 0x41FC5-0x41FCB (push 1; call [edx+54h] - slot 21)
                    break;                                  // asm 0x41FCE (jmp - the single purge)
                }
                continue;                                   // asm 0x421F97 (the next event)
            }
            if (this_->currentOrderValue != -1)             // asm 0x421F8D-0x421F90 (the p1 != MOVE path: edx = p1)
                continue;                                   // asm -> 421F97
            if (this_->currentActionValue == e->p1) {       // asm 0x421F92-0x41F95 (cmp [esi+30h], edx; jz 421FA1)
                if (this_->currentTargetValue != -1) {      // asm 0x41FA1-0x41FA6
                    this_->lastTargetValue = this_->currentTargetValue;         // asm 0x41FA8-0x41FAB
                    this_->lastTargetTypeValue = this_->currentTargetTypeValue; // asm 0x41FB3
                    this_->currentTargetValue = -1;         // asm 0x41FB6
                    this_->currentTargetTypeValue = -1;     // asm 0x41FB9
                    this_->currentTargetXValue = -1.0f;     // asm 0x41FBC
                    this_->currentTargetYValue = -1.0f;     // asm 0x41FBF
                    this_->currentTargetZValue = -1.0f;     // asm 0x41FC2
                }
                this_->vfptr->stopObject(this_, 1);         // asm 0x41FC5-0x41FCB
                break;                                      // asm 0x41FCE
            }
        }
    }
    this_->notifyQueueSizeValue = 0;                        // asm 0x41FD2 (mov dword ptr [esi+1Ch], 0)
    this_->lastUpdateTimeValue = uTime;                     // asm 0x41FD9 (mov [esi+130h], eax)
}

// ----------------------------------------------------------------------------
// THE ORDER-DISPATCH FAMILY (the 7x196B siblings, the uniform template):
// the "already doing it" gate (the unconditional || the current action !=
// ownCode - the jz to the fail), the action issue via the unit virtual
// (the targetID/unconditional) must return 1, then the lastAction
// mirror, the current action = the own code, and the CONDITIONAL target
// block: the fetched target null -> the type = -1 and the position = 0.0;
// else the group (the master object_group) and the position = the
// target's world_x/y/z. The lastTarget mirrors run in both arms.
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
// attackObject @0x0041C880 [0x41C880,0x41C939) - the ATTACK (600) variant,
// the PRE-GUARDED form: the autoAttackOrderFlag (@+0x191) cleared
// UNCONDITIONALLY before the gate (the game-facts registry field), the
// target fetch fails -> 0, the canAttackUnit pre-check (the vfptr slot
// 19) fails -> 0, then the issue via the unit virtual attack2(targetID,
// unconditional) (the vfptr slot 122 - routes into the OWNED attack2
// replacement), and the UNCONDITIONAL target block (the fetched target
// guaranteed non-null).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__attackObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    this_->autoAttackOrderFlag = 0;                         // asm 0x41C88C (mov byte ptr [esi+191h], 0 - before the gate)
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41C88A-0x41C899 (test ebp,ebp; jnz; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41C89F-0x41C8B5 (push ebx - oID; call)
    if (target == 0)                                        // asm 0x41C8B7-0x41C8B9 (test edi, edi; jz)
        return 0;
    if (this_->vfptr->canAttackUnit(this_, target) == 0)    // asm 0x41C8BB-0x41C8C5 (push edi; call [edx+4Ch] - slot 19; test eax,eax; jz)
        return 0;
    if (this_->objectValue->attack2(targetID, unconditional) != 1)   // asm 0x41C8C7-0x41C8D7 (push ebp/push ebx; call [eax+1E8h] - slot 122; cmp eax,1; jnz)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41C8D9-0x41C8E3 (mov ecx,[esi+30h]; mov [esi+54h], ecx)
    this_->currentActionValue = RGE_UNITAI_ACTION_ATTACK;   // asm 0x41C8DC (mov dword ptr [esi+30h], 258h = 600)
    this_->currentTargetZValue = target->world_z;           // asm 0x41C8E9-0x41C8F8 (fld [edi+50h]; fstp [esi+3Ch]... the fld z/y/x order -> the fstp x/y/z)
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41C8E6-0x41C8FB (mov edx,[esi+34h]; mov [esi+58h], edx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41C8F2-0x41C8FE (mov eax,[esi+38h]; mov [esi+5Ch], eax)
    this_->currentTargetYValue = target->world_y;           // asm 0x41C8EC-0x41C901 (fstp [esi+40h])
    this_->currentTargetValue = targetID;                   // asm 0x41C904 (mov [esi+34h], ebx)
    this_->currentTargetXValue = target->world_x;           // asm 0x41C8EF-0x41C908 (fstp [esi+3Ch])
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41C907-0x41C914 (push ebx - oID; call)
    if (obj != 0) {                                         // asm 0x41C919-0x41C91B (test eax, eax; jz)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41C91D-0x41C924 (mov eax,[eax+14h]; movsx ecx,word [eax+1Eh])
    }
    return 1;                                               // asm 0x41C92A (mov eax, 1)
}

// ----------------------------------------------------------------------------
// convertObject @0x0041CAF0 [0x41CAF0,0x41CBB4) - the CONVERT (604)
// family variant: the issue via the unit virtual convert(targetID,
// unconditional) (the vfptr slot 129 = [edx+204h]).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__convertObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_CONVERT)   // asm 0x41CAFA-0x41CB03 (test eax,eax; jnz; cmp [esi+30h],25Ch; jz -> fail)
        return 0;
    if (this_->objectValue->convert(targetID, unconditional) != 1)   // asm 0x41CB09-0x41CB1D (push eax/push edi; call [edx+204h] - slot 129; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CB23-0x41CB30 (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CB35-0x41CB41 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_CONVERT;  // asm 0x41CB38 (mov dword ptr [esi+30h], 25Ch)
    int oldType = this_->currentTargetTypeValue;            // asm 0x41CB49 (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm 0x41CB46 (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CB4C (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41CB3F-0x41CB44 (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CB87-0x41CB8E (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm 0x41CB7E-0x41CB91 (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm 0x41CB7B-0x41CB9A (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CB81-0x41CBA3 (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CB55 (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CB5C (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CB63 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CB6A (mov dword ptr [esi+44h], 0)
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41CB4F (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CB52 (mov [esi+5Ch], ecx)
    return 1;                                               // asm 0x41CB72 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// healObject @0x0041CBC0 [0x41CBC0,0x41CC80) - the HEAL (603) variant:
// the issue via the unit virtual heal(targetID, unconditional) (the
// vfptr slot 64 = [edx+100h]).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__healObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_HEAL)   // asm 0x41CBCA-0x41CBD3 (test; jnz; cmp [esi+30h],25Bh; jz -> fail)
        return 0;
    if (this_->objectValue->heal(targetID, unconditional) != 1)   // asm 0x41CBxx-0x41CBED (push eax/push edi; call [edx+100h] - slot 64; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CBF2-0x41CBFE (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CC03-0x41CC08 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_HEAL;     // asm 0x41CC08 (mov dword ptr [esi+30h], 25Bh)
    int oldType = this_->currentTargetTypeValue;            // asm 0x41CC14's block (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CC67 (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41CC14-0x41CC1A (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CC2x-0x41CC5E (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CC4x-0x41CC73 (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CC25 (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CC2C (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CC33 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CC3A (mov dword ptr [esi+44h], 0)
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41CC5x (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CC64 (mov [esi+5Ch], edx)
    return 1;                                               // asm 0x41CC7x (mov eax, 1)
}

// ----------------------------------------------------------------------------
// gatherObject @0x0041CC90 [0x41CC90,0x41CD54) - the GATHER (609)
// variant: the issue via the unit virtual gather(targetID,
// unconditional) (the vfptr slot 128 = [edx+200h]).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__gatherObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_GATHER)   // asm 0x41CC9A-0x41CCA3 (test; jnz; cmp [esi+30h],261h; jz -> fail)
        return 0;
    if (this_->objectValue->gather(targetID, unconditional) != 1)   // asm 0x41CCA9-0x41CCBD (push eax/push edi; call [edx+200h] - slot 128; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CCC3-0x41CCD0 (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CCD5-0x41CCE1 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_GATHER;   // asm 0x41CCD8 (mov dword ptr [esi+30h], 261h)
    int oldType = this_->currentTargetTypeValue;            // asm 0x41CCE9 (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm 0x41CCE6 (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CCEC (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41CCDF-0x41CCE4 (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CD27-0x41CD2E (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm 0x41CD1E-0x41CD31 (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm 0x41CD1B-0x41CD3A (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CD21-0x41CD43 (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CCF5 (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CCFC (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CD03 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CD0A (mov dword ptr [esi+44h], 0)
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41CCEF (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CCF2 (mov [esi+5Ch], ecx)
    return 1;                                               // asm 0x41CD12 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// repairObject @0x0041CD60 [0x41CD60,0x41CDB4) - the REPAIR (618)
// variant: the issue via the unit virtual repair(targetID,
// unconditional) (the vfptr slot 130 = [edx+208h]).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__repairObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_REPAIR)   // asm 0x41CD6A-0x41CD73 (test; jnz; cmp [esi+30h],26Ah; jz -> fail)
        return 0;
    if (this_->objectValue->repair(targetID, unconditional) != 1)   // asm 0x41CD79-0x41CD8D (push eax/push edi; call [edx+208h] - slot 130; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CD92-0x41CD9E (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CDA3-0x41CDA8 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_REPAIR;   // asm 0x41CDA8 (mov dword ptr [esi+30h], 26Ah)
    int oldType = this_->currentTargetTypeValue;            // asm (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CE07 (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41CDA1-0x41CDA6 (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CDF1-0x41CDFE (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CDEC-0x41CDFA (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CDC5 (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CDCC (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CDD3 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CDDA (mov dword ptr [esi+44h], 0)
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41CDFF (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CE04 (mov [esi+5Ch], edx)
    return 1;                                               // asm 0x41CE1x (mov eax, 1)
}

// ----------------------------------------------------------------------------
// buildObject @0x0041CE30 [0x41CE30,0x41CEDF) - the BUILD (602) variant:
// the issue via the unit virtual build(targetID, unconditional) (the
// vfptr slot 131 = [edx+20Ch]).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__buildObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_BUILD)   // asm 0x41CE3A-0x41CE43 (test; jnz; cmp [esi+30h],25Ah; jz -> fail)
        return 0;
    if (this_->objectValue->build(targetID, unconditional) != 1)   // asm 0x41CE49-0x41CE5D (push eax/push edi; call [edx+20Ch] - slot 131; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CE62-0x41CE6E (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CE73-0x41CE78 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_BUILD;    // asm 0x41CE78 (mov dword ptr [esi+30h], 25Ah)
    int oldType = this_->currentTargetTypeValue;            // asm (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CED7 (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41CE6F-0x41CE74 (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CEC1-0x41CECE (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CEBC-0x41CECA (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CE95 (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CE9C (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CEA3 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CEAA (mov dword ptr [esi+44h], 0)
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41CEDF (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CED4 (mov [esi+5Ch], edx)
    return 1;                                               // asm 0x41CEEx (mov eax, 1)
}

// ----------------------------------------------------------------------------
// tradeWithObject @0x0041CF00 [0x41CF00,0x41CFBA) - the TRADE (615)
// variant: the issue via the unit virtual trade(targetID,
// unconditional) (the vfptr slot 132 = [edx+210h]).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__tradeWithObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_TRADE)   // asm 0x41CF0A-0x41CF13 (test; jnz; cmp [esi+30h],267h; jz -> fail)
        return 0;
    if (this_->objectValue->trade(targetID, unconditional) != 1)   // asm 0x41CF19-0x41CF2D (push eax/push edi; call [edx+210h] - slot 132; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CF32-0x41CF3E (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CF43-0x41CF48 (mov edx,[esi+30h]; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_TRADE;    // asm 0x41CF48 (mov dword ptr [esi+30h], 267h)
    int oldType = this_->currentTargetTypeValue;            // asm (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CFA7 (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41CF41-0x41CF46 (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CF91-0x41CF9E (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CF8D-0x41CF9A (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CF65 (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CF6C (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CF73 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CF7A (mov dword ptr [esi+44h], 0)
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41CF9F (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CFA4 (mov [esi+5Ch], edx)
    return 1;                                               // asm 0x41CFBx (mov eax, 1)
}

// ----------------------------------------------------------------------------
// stopObject @0x0041C790 [0x41C790,0x41C878) - the stop. TWO paths:
// the FULL STOP (checkOrderAndAction != 0, the order is live, and it is
// neither the action's own pair action+100 nor RESTORE_PATROL 733 /
// PATROL 711): ONLY the unit's stopAction() + the actionless state -
// the order fields and the position snapshot UNTOUCHED (asm 0x41C7B9
// jnz loc_41C859). The SOFT STOP (everything else): the timer block
// (the adjustedIdleTimeout re-roll + the secondaryTimer clamp)
// whenever the current order is 711/733, then lastOrder = order,
// order/priority = -1, the non-Jedi position snapshot (the master
// group != 50), stopAction() (slot 137), the current action = -1,
// stopAfterTargetKilled (@+0x168) = 0.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__stopObject_new(
    UnitAIModule* this_, DWORD dummy, int checkOrderAndAction)
{
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41C797-0x41C79C (mov eax,[esi+30h]; mov [esi+54h],eax)
    int order = this_->currentOrderValue;                   // asm 0x41C7A1 (mov ecx,[esi+28h]; the two asm reads of +28h are call-free - one local is provably identical)
    if (checkOrderAndAction != 0                            // asm 0x41C79F (test ecx,ecx; jz soft)
        && this_->currentActionValue + 100 != order         // asm 0x41C7A4-0x41C7A9 (add eax,64h; cmp eax,ecx; jz soft - the derived pair rule)
        && order != RGE_UNITAI_ORDER_PATROL                 // asm 0x41C7AB-0x41C7B1 (cmp ecx,2C7h = 711; jz soft)
        && order != RGE_UNITAI_ORDER_RESTORE_PATROL) {      // asm 0x41C7B3-0x41C7B9 (cmp ecx,2DDh = 733; jnz FULL - the restorePatrolInformation order; NOT the CONTROL order 731)
        this_->objectValue->stopAction();                   // asm 0x41C7B9 (jnz loc_41C859) -> 0x41C859-0x41C85E (mov ecx,[esi+4]; mov eax,[ecx]; call [eax+224h] - slot 137)
        this_->currentActionValue = -1;                     // asm 0x41C864 (mov dword ptr [esi+30h],0FFFFFFFFh)
        this_->stopAfterTargetKilledValue = 0;              // asm 0x41C86B (mov byte ptr [esi+168h],0)
        return 1;                                           // asm 0x41C872-0x41C878 (mov eax,1; pop esi; retn 4)
    }
    if (order == RGE_UNITAI_ORDER_PATROL || order == RGE_UNITAI_ORDER_RESTORE_PATROL) {   // asm 0x41C7BF-0x41C7CE (mov eax,[esi+28h]; cmp eax,2C7h; jz; cmp eax,2DDh; jnz skip)
        if (this_->adjustedIdleTimeoutValue == 10000) {     // asm 0x41C7D0-0x41C7DA (cmp dword ptr [esi+138h],2710h; jnz - the ADJUSTED field, not the idle field)
            unsigned int t = this_->idleTimeoutValue;       // asm 0x41C7DC-0x41C7E4 (mov eax,[esi+13Ch] - the IDLE TIMEOUT field; test eax,eax; jbe -> zero)
            if (t != 0) {
                unsigned int r = (unsigned int)rand_internal();   // asm 0x41C7E9 (call _rand - the game CRT rand = rand_internal, the A2 rule)
                this_->adjustedIdleTimeoutValue = (r % (t >> 1)) + ((t * 3) >> 2);   // asm 0x41C7EE-0x41C7FF (mov ecx,edi; xor edx,edx; shr ecx,1; div ecx; lea eax,[edi+edi*2]; shr eax,2; add edx,eax; mov [esi+138h],edx)
            } else {
                this_->adjustedIdleTimeoutValue = 0;            // asm 0x41C807 (mov dword ptr [esi+138h],0)
            }
        }
        if ((int)this_->secondaryTimerValue > 2000)         // asm 0x41C811-0x41C81E (mov ecx,[esi+140h]; mov eax,7D0h; cmp ecx,eax; jle - the SIGNED compare)
            this_->secondaryTimerValue = 2000;              // asm 0x41C820 (mov [esi+140h],eax)
    }
    this_->lastOrderValue = this_->currentOrderValue;       // asm 0x41C826-0x41C82C (mov ecx,[esi+28h]; mov [esi+50h],ecx - the SAVE direction)
    this_->currentOrderValue = -1;                          // asm 0x41C82F (mov dword ptr [esi+28h],0FFFFFFFFh)
    this_->currentOrderPriorityValue = -1;                  // asm 0x41C836 (mov dword ptr [esi+2Ch],0FFFFFFFFh)
    if (this_->objectValue->master_obj->object_group != 50) {   // asm 0x41C83D-0x41C845 (mov edx,[eax+14h]; cmp word ptr [edx+1Eh],32h = 50; jz skips - the Jedi skip)
        this_->statePositionXValue = this_->objectValue->world_x;   // asm 0x41C847-0x41C84A (mov ecx,[eax+48h]; mov [esi+16Ch],ecx)
        this_->statePositionYValue = this_->objectValue->world_y;   // asm 0x41C850-0x41C853 (mov edx,[eax+4Ch]; mov [esi+170h],edx)
    }
    this_->objectValue->stopAction();                       // asm 0x41C859-0x41C85E (call [eax+224h] - slot 137)
    this_->currentActionValue = -1;                         // asm 0x41C864
    this_->stopAfterTargetKilledValue = 0;                  // asm 0x41C86B
    return 1;                                               // asm 0x41C872
}


// ----------------------------------------------------------------------------
// attackRoundupObject @0x0041C940 [0x41C940,0x41CA1C) - the attack
// roundup (the ATTACK_ROUNDUP 629 order issue): the same-target skip,
// the target fetch, the canAttackUnit pre-check (the module vfptr
// slot 19); a BUSY module (the current action != -1) must also prove
// the quick-path: weaponRange (the unit vfptr slot 101 - the master
// weapon_range float @+324 returned as 53-bit st0 by a bare-retn
// callee) feeds canPath (the unit vfptr slot 139, retn 18h = 6 stack
// args) as (targetID, range, NULL pathDistance, -1 player, -1 group,
// false hulled). The issue = attack2(targetID, unconditional=1)
// (slot 122) must return 1; then the ATTACK (600) target block (the
// position snapshot from the FIRST fetch; the SECOND fetch for the
// group).
// DECODE GROUNDING: the .c-unreliability override - transcribed from
// the .lst/binary ONLY (lst :51685-:51780); the .c was not opened.
// THE MIDDLE-BLOCK PROOF (the previously-unsettled argument mapping):
// the four staged pushes 0/-1/-1/0 (0x41C988-0x41C990) survive the
// zero-pop weaponRange call (its whole body: mov eax,[ecx+14h]; fld
// [eax+144h]; retn - lst :121804-:121809) and are canPath's args 3-6,
// completed by the float slot (push ecx = the dead-value reservation,
// fstp [esp] = the m32 store) and targetID (push edi). canPath
// @0x004A1DD0 ends retn 18h = the 6-arg pop (int targetID, float
// range, float* pathDistance, int unobstructiblePlayerID, int
// unobstructibleGroupID, bool useHulledArea - idb_functions.h:2147).
// The IDA esp anchor at the fstp ([esp+14h+var_14]) encoded a 16-byte
// pop for slot 101 - contradicted by the callee's own retn; that
// esp-walk error is the root of the poisoned .c render (the
// "weaponRange"/"canQuickPath" argument grouping).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__attackRoundupObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID)
{
    if (this_->currentTargetValue == targetID)              // asm 0x41C945-0x41C94C (mov edi,[esp+0Ch+targetID]; cmp [esi+34h],edi; jz fail)
        return 0;                                            // asm loc_41CA17
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41C952-0x41C95F (mov eax,[esi+4]; mov ecx,[eax+18h]; mov ecx,[ecx+8Ch]; push edi; call RGE_Game_World__object - the FIRST fetch)
    if (target == 0)                                         // asm 0x41C964-0x41C968 (mov ebx,eax; test ebx,ebx; jz fail)
        return 0;
    if (this_->vfptr->canAttackUnit(this_, target) == 0)     // asm 0x41C96E-0x41C978 (mov edx,[esi]; push ebx; mov ecx,esi; call [edx+4Ch] - slot 19; test eax,eax; jz fail)
        return 0;
    if (this_->currentActionValue != -1) {                   // asm 0x41C97E-0x41C982 (cmp dword ptr [esi+30h],0FFFFFFFFh; jz skip the probe)
        float range = (float)this_->objectValue->weaponRange();   // asm 0x41C984-0x41C99C (mov ecx,[esi+4]; mov ebp,[ecx]; call [ebp+194h] - slot 101; push ecx = the dead-value slot; fstp [esp] - the m32 store ROUNDS the 53-bit st0: the explicit (float) replicates it, rule (e))
        if (this_->objectValue->canPath(targetID, range, NULL, -1, -1, false) == 0)   // asm 0x41C988-0x41C9A0 (the staged pushes 0/-1/-1/0 + push edi; call [ebp+22Ch] - slot 139; the .c-misattribution site - the mapping in the header)
            return 0;                                        // asm 0x41CA08-0x41CA09 (pop ebp; test eax,eax; jz fail)
    }
    if (this_->objectValue->attack2(targetID, 1) != 1)       // asm 0x41C9AB-0x41C9BC (push 1; push edi; call [eax+1E8h] - slot 122; cmp eax,1; jnz fail; unconditional = 1)
        return 0;
    this_->lastActionValue = this_->currentActionValue;      // asm 0x41C9BE-0x41C9C8 (mov ecx,[esi+30h] - the FRESH re-read after the probe calls; mov dword ptr [esi+30h],258h; mov [esi+54h],ecx)
    this_->currentActionValue = RGE_UNITAI_ACTION_ATTACK;    // asm 0x41C9C1 (258h = 600 - the registry)
    this_->lastTargetValue = this_->currentTargetValue;      // asm 0x41C9CB+0x41C9E0 (mov edx,[esi+34h] - fresh after attack2; mov [esi+58h],edx)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41C9D7+0x41C9E3 (mov eax,[esi+38h]; mov [esi+5Ch],eax)
    this_->currentTargetXValue = target->world_x;            // asm 0x41C9D4+0x41C9DD (fld [ebx+48h]; fstp [esi+3Ch])
    this_->currentTargetYValue = target->world_y;            // asm 0x41C9D1+0x41C9E6 (fld [ebx+4Ch]; fstp [esi+40h])
    this_->currentTargetZValue = target->world_z;            // asm 0x41C9CE+0x41C9ED (fld [ebx+50h]; fstp [esi+44h])
    this_->currentTargetValue = targetID;                    // asm 0x41C9E9 (mov [esi+34h],edi)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41C9DA-0x41C9F9 (mov ecx,[esi+4]; mov edx,[ecx+18h]; mov ecx,[edx+8Ch]; push edi; call - the SECOND fetch, faithful)
    if (obj != 0) {                                          // asm 0x41C9FE-0x41CA00 (test eax,eax; jz skip)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41CA02-0x41CA09 (mov eax,[eax+14h]; movsx ecx,word ptr [eax+1Eh]; mov [esi+38h],ecx)
    }
    return 1;                                                // asm 0x41CA0C-0x41CA14 (pop edi; pop esi; mov eax,1; pop ebx; retn 4)
}

// ----------------------------------------------------------------------------
// huntObject @0x0041CA20 [0x41CA20,0x41CAED) - the hunt order: the
// already-hunting gate (the current action == HUNT 613), stopObject(1)
// FIRST (the vfptr slot 21), the issue via the unit virtual
// hunt(targetID, unconditional) (the vfptr slot 127) must return 1, then
// the two-arm target block (the null -> the type = -1 and the position
// 0.0; else the group + the target's world_x/y/z).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__huntObject_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue == RGE_UNITAI_ACTION_HUNT)   // asm 0x41CA2A-0x41CA33 (cmp [esi+30h], 265h; jz -> 0)
        return 0;
    this_->vfptr->stopObject(this_, 1);                     // asm 0x41CA39-0x41CA3F (push 1; call [edx+54h] - slot 21)
    if (this_->objectValue->hunt(targetID, unconditional) != 1)   // asm 0x41CA42-0x41CA56 (push edi/push unconditional; call [edx+1FCh] - slot 127; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41CA5C-0x41CA69 (push edi - oID; call)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41CA6E-0x41CA7A (mov edx,[esi+30h]; mov [esi+30h], 265h; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_HUNT;     // asm 0x41CA71 (265h = 613)
    int oldType = this_->currentTargetTypeValue;            // asm 0x41CA82 (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm 0x41CA7F (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41CA85 (mov [esi+34h], edi)
    this_->lastTargetValue = oldTarget;                     // asm 0x41CA88 (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41CA8B (mov [esi+5Ch], ecx)
    if (target != 0) {                                      // asm 0x41CA7A-0x41CA7D (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41CAC0-0x41CAC7 (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm 0x41CAB7-0x41CACA (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm 0x41CAB4-0x41CAD3 (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = target->master_obj->object_group;   // asm 0x41CABA-0x41CAD6 (mov edx,[eax+14h]; movsx eax,word [edx+1Eh])
    } else {
        this_->currentTargetTypeValue = -1;                 // asm 0x41CA8E (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41CA95 (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41CA9C (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41CAA3 (mov dword ptr [esi+44h], 0)
    }
    return 1;                                               // asm 0x41CAAB (mov eax, 1)
}

// ----------------------------------------------------------------------------
// unload @0x0041D1A0 [0x41D1A0,0x41D27C) - the transport unload: the
// gate, the garrisoned_count probe (the unit vtbl slot 162 - the unit
// must be garrisoned), the play_unload_sound side-effect (the unit vtbl
// slot 1 - the game-facts play_unload_sound registry hit), the issue via
// the unit virtual unload(unconditional, x, y, world_z) (the vfptr slot
// 135 - the z = the unit's own world_z @+0x50), and the target block =
// THE UNIT ITSELF (the id/group/position = its own - the transport
// unloads at its own position; the current action = 621, the literal per
// the registry).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__unload_new(
    UnitAIModule* this_, DWORD dummy, int unconditional, float x, float y)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41D1A2-0x41D1B0 (test edi,edi; jnz; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    if (this_->objectValue->garrisoned_count() == 0)        // asm 0x41D1B6-0x41D1C3 (call [eax+288h] - slot 162; test eax,eax; jz -> fail)
        return 0;
    if (this_->objectValue->unload(unconditional, x, y, this_->objectValue->world_z) != 1)   // asm 0x41D1C9-0x41D1E6 (push world_z/y/x/unconditional; call [edx+21Ch] - slot 135; cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* self = this_->objectValue;           // asm 0x41D1EC-0x41D1F4 (mov ecx,[esi+4]...; mov eax,[esi+4])
    this_->objectValue->play_unload_sound();                // asm 0x41D1EF-0x41D1F1 (mov ecx = objectValue; call [edx+4] - slot 1; the return discarded)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41D1F7-0x41D1FC (mov ecx,[esi+30h]; mov [esi+54h],ecx)
    this_->currentActionValue = 621;                        // asm 0x41D1FF (mov dword ptr [esi+30h], 26Dh - the literal per the registry)
    if (self != 0) {                                        // asm 0x41D1FA-0x41D206 (test eax,eax; jnz -> the position arm)
        this_->currentTargetXValue = self->world_x;         // asm 0x41D240-0x41D257 (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = self->world_y;         // asm 0x41D243-0x41D260 (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = self->world_z;         // asm 0x41D240-0x41D269 (fld [eax+50h]; fstp [esi+44h])
        this_->currentTargetTypeValue = self->master_obj->object_group;   // asm 0x41D246-0x41D26C (mov edx,[eax+14h]; movsx ecx,word [edx+1Eh])
        this_->lastTargetValue = this_->currentTargetValue; // asm 0x41D254-0x41D25A (mov edx,[esi+34h]; mov [esi+58h],edx)
        this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41D25D-0x41D263 (mov edx,[esi+38h]; mov [esi+5Ch],edx)
        this_->currentTargetValue = self->id;               // asm 0x41D251-0x41D266 (mov eax,[eax+10h]; mov [esi+34h],eax)
    } else {                                                // asm 0x41D208 (the unreachable arm: the id read through the null objectValue - the crash form, kept faithful)
        this_->lastTargetValue = this_->currentTargetValue; // asm 0x41D20B-0x41D211 (mov edx,[esi+34h]; mov ecx,[esi+38h]; mov [esi+58h],edx; mov [esi+5Ch],ecx)
        this_->lastTargetTypeValue = this_->currentTargetTypeValue;
        this_->currentTargetValue = self->id;               // asm 0x41D208 (mov eax,[eax+10h] - the crash form)
        this_->currentTargetTypeValue = -1;                 // asm 0x41D21A (mov dword ptr [esi+38h], 0FFFFFFFFh)
        this_->currentTargetXValue = 0.0f;                  // asm 0x41D221 (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41D228 (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41D22F (mov dword ptr [esi+44h], 0)
    }
    return 1;                                               // asm 0x41D237/0x41D26F (mov eax, 1)
}

// ----------------------------------------------------------------------------
// moveTo @0x0041D280 [0x41D280,0x41D36F) - the id-based move: the gate,
// the issue via the unit virtual moveTo2(targetID, unconditional) (the
// vfptr slot 125 = [edx+1F4h]) must return 1, then the TWO-ARM target
// block with the DOUBLE target fetch (the faithful form): the fetched
// target non-null -> the position = the target's world_x/y/z; null ->
// the position = 0.0; the type = the master group via the SECOND fetch;
// the id = targetID. The current action = MOVE (610).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__moveTo_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41D280-0x41D290 (test eax,eax; jnz; cmp [esi+30h],-1; jnz -> fail)
        return 0;
    if (this_->objectValue->moveTo3(targetID, unconditional) != 1)   // asm 0x41D296-0x41D2AA (push eax/push edi; call [edx+1F4h] - slot 125 = the unit's moveTo3(int, int); cmp eax,1; jnz)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41D2B0-0x41D2BD (push edi - oID; call - the FIRST fetch)
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41D2C2-0x41D2CE (mov edx,[esi+30h]; mov [esi+30h], 262h; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_MOVE;     // asm 0x41D2C5 (262h = 610)
    int oldType = this_->currentTargetTypeValue;            // asm 0x41D2D6 (mov ecx, [esi+38h])
    int oldTarget = this_->currentTargetValue;              // asm 0x41D2D3 (mov eax, [esi+34h])
    this_->currentTargetValue = targetID;                   // asm 0x41D2E2 (mov [esi+34h], edi)
    if (target != 0) {                                      // asm 0x41D2CE-0x41D2D1 (test eax, eax; jnz -> the position arm)
        this_->currentTargetXValue = target->world_x;       // asm 0x41D327-0x41D330 (fld [eax+48h]; fstp [esi+3Ch])
        this_->currentTargetYValue = target->world_y;       // asm 0x41D324-0x41D339 (fld [eax+4Ch]; fstp [esi+40h])
        this_->currentTargetZValue = target->world_z;       // asm 0x41D321-0x41D342 (fld [eax+50h]; fstp [esi+44h])
    } else {
        this_->currentTargetXValue = 0.0f;                  // asm 0x41D2E5 (mov dword ptr [esi+3Ch], 0)
        this_->currentTargetYValue = 0.0f;                  // asm 0x41D2EC (mov dword ptr [esi+40h], 0)
        this_->currentTargetZValue = 0.0f;                  // asm 0x41D2F3 (mov dword ptr [esi+44h], 0)
    }
    RGE_Static_Object* obj2 = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41D2FA-0x41D304 (push edi - oID; call - the SECOND fetch)
    if (obj2 != 0) {                                        // asm 0x41D309-0x41D30B (test eax, eax; jz)
        this_->currentTargetTypeValue = obj2->master_obj->object_group;   // asm 0x41D30D-0x41D31A (mov ecx,[eax+14h]; movsx edx,word [ecx+1Eh])
    }
    this_->lastTargetValue = oldTarget;                     // asm 0x41D2DC-0x41D2DF (mov [esi+58h], eax)
    this_->lastTargetTypeValue = oldType;                   // asm 0x41D2DF (mov [esi+5Ch], ecx)
    return 1;                                               // asm 0x41D363 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// followObject @0x0041DFA0 [0x41DFA0,0x41E068) - the follow order: the
// gate, the target fetch (null -> 0), the current action = FOLLOW (612),
// the target block (the id = oID, the position = the target's
// world_x/y/z, the group via the SECOND fetch), the
// desiredTargetDistanceValue = the arg, then the distance probe
// (RGE_Static_Object__distance_to_object): the target within the
// desired distance (the x87 test ah,41h jnz-skip form = the
// unordered-inclusive <= - the X87_LE_NAN macro) -> 1 WITHOUT the
// re-issue; else the re-issue of THIS MODULE's moveTo2(oID,
// desiredDistance, 1) (the vfptr slot 36 - the module's own moveTo2,
// UNOWNED - the dispatch stays).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__followObject_new(
    UnitAIModule* this_, DWORD dummy, int oID, float desiredDistance,
    int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)  // asm 0x41DFA7-0x41DFB1 (test eax,eax; jnz; cmp [esi+30h],-1; jz -> proceed)
        return 0;
    RGE_Static_Object* target = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, oID);   // asm 0x41DFBB-0x41DFCC (push ebx - oID; call)
    if (target == 0)                                        // asm 0x41DFD3-0x41DFD5 (test edi, edi; jnz skips)
        return 0;
    this_->lastActionValue = this_->currentActionValue;     // asm 0x41DFDD-0x41DFE7 (mov edx,[esi+30h]; mov [esi+30h], 264h; mov [esi+54h], edx)
    this_->currentActionValue = RGE_UNITAI_ACTION_FOLLOW;   // asm 0x41DFE0 (264h = 612)
    this_->currentTargetZValue = target->world_z;           // asm 0x41DFED-0x41DFFC (fld [edi+50h]; fstp [esi+3Ch]... the fld z/y/x order -> the fstp x/y/z)
    this_->lastTargetValue = this_->currentTargetValue;     // asm 0x41DFEA-0x41DFFF (mov eax,[esi+34h]; mov [esi+58h], eax)
    this_->lastTargetTypeValue = this_->currentTargetTypeValue;   // asm 0x41DFF6-0x41E002 (mov ecx,[esi+38h]; mov [esi+5Ch], ecx)
    this_->currentTargetYValue = target->world_y;           // asm 0x41DFF0-0x41E005 (fstp [esi+40h])
    this_->currentTargetValue = oID;                        // asm 0x41E008 (mov [esi+34h], ebx)
    this_->currentTargetXValue = target->world_x;           // asm 0x41DFF3-0x41E00C (fstp [esi+3Ch])
    RGE_Static_Object* obj2 = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, oID);   // asm 0x41E00F-0x41E018 (push ebx - oID; call - the SECOND fetch)
    if (obj2 != 0) {                                        // asm 0x41E01D-0x41E01F (test eax, eax; jz)
        this_->currentTargetTypeValue = obj2->master_obj->object_group;   // asm 0x41E021-0x41E028 (mov ecx,[eax+14h]; movsx edx,word [ecx+1Eh])
    }
    this_->desiredTargetDistanceValue = desiredDistance;    // asm 0x41E02B-0x41E033 (mov [esi+48h], eax)
    const double dist = RGE_Static_Object__distance_to_object(this_->objectValue, target);   // asm 0x41E02F-0x41E03B (mov ecx = the unit; push edi = the target; call - the double in st0)
    if (X87_LE_NAN(dist, (double)desiredDistance))          // asm 0x41E042-0x41E04B (fcomp [esp+0Ch+unconditional-spill]; fnstsw; test ah,41h; jnz skips - the target within the desired distance)
        return 1;                                           // asm 0x41E060 (the skip arm: pop edi/esi; mov eax, 1)
    this_->vfptr->moveTo_2(this_, oID, desiredDistance, 1);   // asm 0x41E04D-0x41E05A (push 1/push desiredDistance/push oID; call [edx+90h] - the module slot 36 = moveTo_2; the unconditional = 1)
    return 1;                                               // asm 0x41E062 (mov eax, 1)
}

// ----------------------------------------------------------------------------
// seekAndDestroy @0x0041E1A0 [0x41E1A0,0x41E227) - the seek-and-destroy
// issue: the "already attacking" gate (skipped when unconditional), the
// attack2 issue (the unit vfptr slot 122 - routes into the OWNED
// attack2) must return 1; then the SEEK_AND_DESTROY (622) target block:
// the position from the CALLER's tX/tY (the fild/fstp int->float forms),
// the z = the literal 1.0f dword store, the lastAction/lastTarget/
// lastTargetType saves (the fresh reads after the issue call), and the
// master group from the world fetch.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__seekAndDestroy_new(
    UnitAIModule* this_, DWORD dummy, int targetID, int tX, int tY,
    int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)   // asm 0x41E1A5-0x41E1B0 (test eax,eax; jnz skip; cmp dword ptr [esi+30h],0FFFFFFFFh; jnz fail)
        return 0;                                            // asm loc_41E223
    if (this_->objectValue->attack2(targetID, unconditional) != 1)   // asm 0x41E1B2-0x41E1C6 (push eax/push edi; call [edx+1E8h] - slot 122; cmp eax,1; jnz fail)
        return 0;
    int oldAction = this_->currentActionValue;               // asm 0x41E1CC (mov eax,[esi+30h] - the fresh read after the issue call)
    int oldTarget = this_->currentTargetValue;               // asm 0x41E1CF (mov ecx,[esi+34h])
    int oldType = this_->currentTargetTypeValue;             // asm 0x41E1D2 (mov edx,[esi+38h])
    this_->lastActionValue = oldAction;                      // asm 0x41E1D5 (mov [esi+54h],eax)
    this_->currentTargetXValue = (float)tX;                  // asm 0x41E1C8+0x41E1D8 (fild [esp+8+tX]; fstp dword ptr [esi+3Ch] - the exact-53-bit int->double then the m32 store = one int->float rounding)
    this_->currentActionValue = RGE_UNITAI_ACTION_SEEK_AND_DESTROY;   // asm 0x41E1E2 (mov dword ptr [esi+30h],26Eh = 622)
    this_->lastTargetValue = oldTarget;                      // asm 0x41E1E9 (mov [esi+58h],ecx)
    this_->lastTargetTypeValue = oldType;                    // asm 0x41E1EC (mov [esi+5Ch],edx)
    this_->currentTargetYValue = (float)tY;                  // asm 0x41E1DB+0x41E1EF (fild [esp+8+tY]; fstp dword ptr [esi+40h])
    this_->currentTargetValue = targetID;                    // asm 0x41E1F2 (mov [esi+34h],edi)
    this_->currentTargetZValue = 1.0f;                       // asm 0x41E1F5 (mov dword ptr [esi+44h],1.0 - the literal dword store)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, targetID);   // asm 0x41E1FC-0x41E206 (mov ecx,[eax+18h]; push edi; mov ecx,[ecx+8Ch]; call RGE_Game_World__object)
    if (obj != 0) {                                          // asm 0x41E20B-0x41E20D (test eax,eax; jz skip)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41E20F-0x41E216 (mov edx,[eax+14h]; movsx eax,word ptr [edx+1Eh]; mov [esi+38h],eax)
    }
    return 1;                                                // asm 0x41E219-0x41E220 (pop edi; mov eax,1; pop esi; retn 10h)
}

// ----------------------------------------------------------------------------
// exploreAndDestroy @0x0041E230 [0x41E230,0x41E2BE) - the
// explore-and-destroy issue: the "already attacking" gate (skipped when
// unconditional), the explore issue (the unit vfptr slot 133 - the
// (tX, tY, unconditional) virtual) must return 1; then the
// EXPLORE_AND_DESTROY (623) target block: the position from the
// CALLER's tX/tY, the z = 1.0f, NO target (currentTargetValue = -1 -
// the explore wanders), and the group from the oID = -1 world fetch
// (the shared-template fetch - null in practice, faithful).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__exploreAndDestroy_new(
    UnitAIModule* this_, DWORD dummy, int tX, int tY, int unconditional)
{
    if (!unconditional && this_->currentActionValue != -1)   // asm 0x41E235-0x41E23F (test eax,eax; jnz skip; cmp dword ptr [esi+30h],0FFFFFFFFh; jnz fail)
        return 0;                                            // asm loc_41E2BB
    if (this_->objectValue->explore(tX, tY, unconditional) != 1)   // asm 0x41E241-0x41E25A (push unconditional/push tY/push tX; call [edx+214h] - slot 133; cmp eax,1; jnz fail)
        return 0;
    int oldAction = this_->currentActionValue;               // asm 0x41E260 (mov ecx,[esi+30h])
    int oldTarget = this_->currentTargetValue;               // asm 0x41E263 (mov edx,[esi+34h])
    int oldType = this_->currentTargetTypeValue;             // asm 0x41E266 (mov eax,[esi+38h])
    this_->lastActionValue = oldAction;                      // asm 0x41E269 (mov [esi+54h],ecx)
    this_->currentTargetXValue = (float)tX;                  // asm 0x41E25C+0x41E26C (fild [esp+4+tX]; fstp dword ptr [esi+3Ch])
    this_->currentActionValue = RGE_UNITAI_ACTION_EXPLORE_AND_DESTROY;   // asm 0x41E276 (mov dword ptr [esi+30h],26Fh = 623)
    this_->lastTargetValue = oldTarget;                      // asm 0x41E27D (mov [esi+58h],edx)
    this_->lastTargetTypeValue = oldType;                    // asm 0x41E280 (mov [esi+5Ch],eax)
    this_->currentTargetYValue = (float)tY;                  // asm 0x41E26F+0x41E283 (fild [esp+4+tY]; fstp dword ptr [esi+40h])
    this_->currentTargetValue = -1;                          // asm 0x41E286 (mov dword ptr [esi+34h],0FFFFFFFFh - NO target)
    this_->currentTargetZValue = 1.0f;                       // asm 0x41E28D (mov dword ptr [esi+44h],1.0)
    RGE_Static_Object* obj = RGE_Game_World__object((RGE_Game_World*)this_->objectValue->owner->world, -1);   // asm 0x41E294-0x41E29F (push 0FFFFFFFFh - the oID = -1; mov ecx,[edx+8Ch]; call - the shared-template fetch, null in practice)
    if (obj != 0) {                                          // asm 0x41E2A4-0x41E2A6 (test eax,eax; jz skip)
        this_->currentTargetTypeValue = obj->master_obj->object_group;   // asm 0x41E2A8-0x41E2AF (mov eax,[eax+14h]; movsx ecx,word ptr [eax+1Eh]; mov [esi+38h],ecx)
    }
    return 1;                                                // asm 0x41E2B2-0x41E2B8 (mov eax,1; pop esi; retn 0Ch)
}

// ----------------------------------------------------------------------------
// processIdle @0x00420D60 [0x420D60,0x420E10) - the idle tick: the
// retry-order gate (checkRetryableOrder == 1 and the retry machine
// re-issued the order -> yield 6); the NoAttack state (stateValue == 3)
// arm re-searches at the unit's position and yields 5; the scan arm:
// position(&reference) -> bestUnitToAttack(*rec, 0.0f, idleCheck=true,
// checkPathing=true, NULL, 0, canAttackBuildings=true,
// inAttackWorkState=false, excludeStructures=0 - this implementation
// IGNORES its own excludeStructures param and hardcodes 0 = walls (6)
// and gates (8) are candidates; bestUnitToAttack maps the arg to
// var_44 = (param == 0) and rejects 6/8 candidates when 0); best == -1
// -> 5; attackObject(best, 1) must return 1 -> autoAttackOrderFlag =
// AL (= 1) and 6, else 5. The trailing args are staged across the
// position() call (it pops only its own 4 bytes - the same staging
// pattern attackRoundupObject established).
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__processIdle_new(
    UnitAIModule* this_, DWORD dummy, int checkRetryableOrder,
    int excludeStructures)
{
    if (checkRetryableOrder == 1                                 // asm 0x420D60-0x420D6D (mov eax,[esp+checkRetryableOrder]; cmp eax,1; jnz skip)
        && this_->vfptr->processRetryableOrder(this_) == 8) {    // asm 0x420D6F-0x420D7A (mov eax,[esi]; call [eax+0E8h] - slot 58, OWNED, routes; cmp eax,8; jnz)
        return 6;                                                // asm 0x420D7C-0x420D85 (mov eax,6; add esp,0Ch; retn 8)
    }
    if (this_->stateValue == 3) {                                // asm 0x420D88-0x420D8F (cmp byte ptr [esi+169h],3; jnz - the NoAttack state)
        this_->vfptr->search(this_, this_->objectValue->world_x, this_->objectValue->world_y, 1);   // asm 0x420D91-0x420DA2 (mov eax,[esi+4]; mov edx,[esi]; push 1; mov ecx,[eax+4Ch]; mov eax,[eax+48h]; push ecx; push eax; mov ecx,esi; call [edx+20h] - slot 8)
        return 5;                                                // asm 0x420DA5-0x420DAE
    }
    BVector reference;                                           // asm var_C (0x420DC4 lea eax,[esp+2Ch+var_C])
    BVector* rec = this_->objectValue->position(&reference);     // asm 0x420DB1-0x420DCB (mov ecx,[esi+4] = the unit this; mov edx,[ecx]; push 0/push 0/push 1/push 0/push 0/push 1/push 1 = the staged trailing args; lea eax; push 0; push eax; call [edx+2ACh] - the unit slot 171, 1 stack arg, pops 4)
    int best = UnitAIModule__bestUnitToAttack(this_, *rec, 0.0f, true, true, NULL, 0, true, false, 0);   // asm 0x420DD1-0x420DE8 (sub esp,0Ch; the three dword copies off the returned record = the by-value referencePosition, idb-verified against retn 2Ch; excludeStructures = 0 hardcoded)
    if (best == -1)                                              // asm 0x420DED-0x420DF0 (cmp eax,0FFFFFFFFh; jz)
        return 5;                                                // asm loc_420DA5
    int issued = this_->vfptr->attackObject(this_, best, 1);     // asm 0x420DF2-0x420DF9 (push 1; push eax; call [edx+58h] - slot 22, OWNED, routes)
    if (issued != 1)                                             // asm 0x420DFC-0x420DFF (cmp eax,1; jnz)
        return 5;                                                // asm loc_420DA5
    this_->autoAttackOrderFlag = (unsigned __int8)issued;        // asm 0x420E01 (mov [esi+191h],al - AL of the attackObject return; == 1 on this path)
    return 6;                                                    // asm 0x420E07-0x420E10 (mov eax,6; pop esi; add esp,0Ch; retn 8)
}

// ----------------------------------------------------------------------------
// order @0x00419BB0 [0x419BB0,0x419D49) - the order entry: the dead-unit
// gate (the unit's object_state > ACTIVE -> 0); immediate == 0 -> the
// queued path: all 10 args forward verbatim to addToOrderQueue,
// return 1; the IMMEDIATE path: inFront == 1 first RE-QUEUES the
// CURRENT order (orderType = currentOrderValue, target =
// currentTargetValue, targetOwner = -1, the position = the current
// target snapshot, range = desiredTargetDistanceValue, priority =
// currentOrderPriorityValue, inFront = 1 - the resume-after record;
// the issuer = the unit's id), then the new order itself queues with
// inFront forced 1; the teardown (skipped entirely for orderType
// ATTACK_ROUNDUP 729): the enter order (ENTER 717) also skips it when
// the unit has a Gather or Hunt action in state 0xF4/0xF7, or a Build
// action in state 0xF4 (the two actionState() calls per check are the
// asm's faithful re-reads); the target block clears (-1 / -1.0f) ONLY
// when a current target exists - the stopObject(1) then runs on BOTH
// paths (the shared join at loc_419D1F); the tail: purgeNotifyQueue(0) +
// processOrder(orderQueueValue, 0), return 1.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__order_new(
    UnitAIModule* this_, DWORD dummy, int issuer, int orderType, int target,
    int targetOwner, float targetX, float targetY, float targetZ,
    float range, int immediate, int inFront, int priority)
{
    if (this_->objectValue->object_state > RGE_OBJECT_STATE_ACTIVE)   // asm 0x419BB3-0x419BBF (mov eax,[esi+4]; cmp byte ptr [eax+58h],2; jbe proceed; xor eax,eax; retn 2Ch - the dead/dying unit)
        return 0;
    if (immediate == 0) {                                        // asm 0x419C0C-0x419C0E (mov ecx,[esp+4+immediate]; test ecx,ecx; jnz immediate)
        UnitAIModule__addToOrderQueue(this_, issuer, orderType, target, targetOwner, targetX, targetY, targetZ, range, inFront, priority);   // asm 0x419BD6-0x419BFE (the 10-arg verbatim forward, right-to-left)
        return 1;                                                // asm 0x419C03-0x419C09 (mov eax,1; pop esi; retn 2Ch)
    }
    if (inFront == 1) {                                          // asm 0x419C0C-0x419C11 (cmp [esp+4+inFront],1; jnz skip)
        UnitAIModule__addToOrderQueue(this_, this_->objectValue->id, this_->currentOrderValue, this_->currentTargetValue, -1, this_->currentTargetXValue, this_->currentTargetYValue, this_->currentTargetZValue, this_->desiredTargetDistanceValue, 1, this_->currentOrderPriorityValue);   // asm 0x419C13-0x419C39 (the CURRENT order re-queued in front: issuer = the unit id [eax+10h]; owner = -1; the resume-after record)
    }
    UnitAIModule__addToOrderQueue(this_, issuer, orderType, target, targetOwner, targetX, targetY, targetZ, range, 1, priority);   // asm 0x419C3E-0x419C71 (the new order; inFront forced 1 for immediates)
    bool skipTeardown = false;
    if (orderType != RGE_UNITAI_ORDER_ATTACK_ROUNDUP) {          // asm 0x419C76-0x419C7C (cmp ebx,2D9h = 729; jz tail)
        RGE_Combat_Object* unit = this_->objectValue;
        if (orderType == RGE_UNITAI_ORDER_ENTER) {               // asm 0x419C85-0x419C8B (cmp ebx,2CDh = 717)
            if ((unit->hasActionOfType(RGE_ACTION_TYPE_GATHER) != 0 || unit->hasActionOfType(RGE_ACTION_TYPE_HUNT) != 0)   // asm 0x419C8D-0x419CA1 (push 5/push 6Eh; call [edx+2B8h] - slot 174 hasActionOfType)
                && (unit->actionState() == 0xF4 || unit->actionState() == 0xF7)) {   // asm 0x419CAD-0x419CC7 (call [edx+1C0h] TWICE - slot 112 actionState, the faithful re-reads; cmp al,0F4h/0F7h)
                skipTeardown = true;
            }
            if (unit->hasActionOfType(RGE_ACTION_TYPE_BUILD) != 0   // asm 0x419CD4-0x419CE2 (push 65h; hasActionOfType)
                && unit->actionState() == 0xF4) {                // asm 0x419CE4-0x419CF0 (actionState; cmp al,0F4h)
                skipTeardown = true;
            }
        }
        if (!skipTeardown) {                                         // asm 0x419CF2-0x419D25 (the -1 check skips ONLY the clear - the stopObject runs on BOTH paths: the 0x419CF8 jz lands PAST the clear, at the shared loc_419D1F)
            if (this_->currentTargetValue != -1) {                   // asm 0x419CF2-0x419CF8 (mov eax,[esi+34h]; cmp eax,-1; jz past-the-clear)
                this_->lastTargetValue = this_->currentTargetValue;          // asm 0x419CFA-0x419CA0 (mov ecx,[esi+38h]; mov [esi+58h],eax)
                this_->lastTargetTypeValue = this_->currentTargetTypeValue;  // asm 0x419D00 (mov [esi+5Ch],ecx)
                this_->currentTargetValue = -1;                      // asm 0x419D08
                this_->currentTargetTypeValue = -1;                  // asm 0x419D0F
                this_->currentTargetXValue = -1.0f;                  // asm 0x419D16 (mov eax,-1.0; mov [esi+3Ch],eax)
                this_->currentTargetYValue = -1.0f;                  // asm 0x419D19 (mov [esi+40h],eax)
                this_->currentTargetZValue = -1.0f;                  // asm 0x419D1C (mov [esi+44h],eax)
            }
            this_->vfptr->stopObject(this_, 1);                      // asm 0x419D1F-0x419D25 (push 1; call [edx+54h] - slot 21, OWNED, routes - the SHARED JOIN INSTRUCTION: both the == -1 jump and the clear fall-through converge here)
        }
    }
    UnitAIModule__purgeNotifyQueue(this_, 0);                    // asm 0x419D28-0x419D2C (mov ecx,esi; push 0; call UnitAIModule__purgeNotifyQueue - the DIRECT call, OWNED, routes via the idb constant)
    this_->vfptr->processOrder(this_, this_->orderQueueValue, 0);   // asm 0x419D31-0x419D3B (mov ecx,[esi+18h]; push 0; push ecx; call [eax+0D4h] - module slot 53, the (OrderEvent*, int) form)
    return 1;                                                    // asm 0x419D41-0x419D48 (pop edi; pop ebx; mov eax,1; pop esi; retn 2Ch)
}

// ----------------------------------------------------------------------------
// canAttackUnit @0x0041C530 [0x41C530,0x41C6EF) - the attack-candidate
// pre-check: the cloak gate (the target's is_invisible(owner id) vtbl
// slot 18); the wild-animal attacker reject (the unit master group 4);
// the unattackable targets (the target master id 696 - UNKNOWN, the
// game-facts registry; the target master groups 21 Command Base / 28
// Holocron); the GROUND-TO-AIR BAKE (is_ground_to_air_unit(unit master
// id) -> 1 - the semantic replacement of the legacy .patch chunk
// 0x007B2170/0x007B2232, installed at 0x41C593 by legacypatch.cpp and
// fed by ground-to-air.txt); the AT-AT A-A admits (owner attributes[31]
// Enable A-A Attack for AT-AT > 0 and the unit master id 500/603 -
// UNKNOWN, the registry); the attacker-class category switch (the
// group -> category map); the AIR-TO-AIR BAKE (is_id_in_list -> the
// category forced 4 - the semantic replacement of the 0x41C658
// onAirTarget hook, which dies inside the replaced function); the
// verdict switch: category 4 = air-only targets; 3/15 = always; the
// rest = ground-only (the air set rejected); -1/out-of-range -> 0. The
// dead original block at 0x41C598-0x41C5AE (the hardcoded id admits the
// ground-to-air patch orphaned) is dropped as unreachable. THE
// CARGOTRADER BAKE (the cargotrader.cpp:127/128 mid-function hooks at
// 0x41C687/0x41C6AF, retired): the cargo freighter masters {4069, 4778,
// 5904} join the air set in BOTH verdict arms (the AA arm admits them,
// the ground arms reject them - unconditional, no version gate in the
// stubs), matching the gbg_is_aircraft_new freighter set.
// ----------------------------------------------------------------------------
int __fastcall UnitAIModule__canAttackUnit_new(
    UnitAIModule* this_, DWORD dummy, RGE_Static_Object* target)
{
    RGE_Combat_Object* unit = this_->objectValue;
    if (target->is_invisible(unit->owner->id) != 0)              // asm 0x41C53B-0x41C54E (mov edx,[ecx+18h]; mov ecx,[edx+0A0h] = the owner id; push ecx; mov ecx,edi; call [eax+48h] - the target slot 18; test al,al; jnz fail)
        return 0;
    int unitGroup = unit->master_obj->object_group;              // asm 0x41C554-0x41C55A (mov esi,[esi+4]; mov eax,[esi+14h]; mov cx,[eax+1Eh])
    if (unitGroup == 4)                                          // asm 0x41C55E-0x41C562 (cmp cx,4; jz fail - the Wild Animal attacker)
        return 0;
    if (target->master_obj->id == 696)                           // asm 0x41C568-0x41C571 (cmp word ptr [edx+18h],2B8h = 696; jz fail - UNKNOWN, game-facts registry)
        return 0;
    int targetGroup = target->master_obj->object_group;          // asm 0x41C577 (mov di,[edx+1Eh])
    if (targetGroup == 21 || targetGroup == 28)                  // asm 0x41C57B-0x41C589 (cmp di,15h = Command Base; cmp di,1Ch = Holocron; jz fail)
        return 0;
    short unitMasterId = (short)unit->master_obj->id;            // asm 0x41C58F (mov dx,[eax+18h])
    if (is_ground_to_air_unit(unitMasterId))                     // THE GROUND-TO-AIR BAKE (asm 0x41C593 jmp .patch:007B2170 - the flag-gated lazy init + the ground_to_air_ptr..last id scan -> return 1 at .patch:007B2232; semantically replaced per the airtoair pattern, owner-directed)
        return 1;
    if (unit->owner->attributes[RGE_PLAYER_ATTRIBUTE_ENABLE_AA_ATTACK_FOR_ATAT] > 0.0f) {   // asm 0x41C5B4-0x41C5CB (mov eax,[eax+0ACh]; fld dword ptr [eax+7Ch]; fcomp zero; fnstsw; test ah,41h; jnz skip - the literal > form, NaN-false matches)
        if (unitMasterId == 500 || unitMasterId == 603)          // asm 0x41C5CD-0x41C5DD (cmp dx,1F4h/25Bh; jz pass - UNKNOWN, game-facts registry)
            return 1;                                            // asm jz loc_41C6E1
    }
    int category;
    switch (unitGroup) {                                         // asm 0x41C5E3-0x41C5F6 (movsx cx; the switch on the group, the cases 5..64; the byte_41C72C + jpt_41C5F6 indirection - the emitted table must equal byte_41C72C byte-for-byte)
    case 6: case 7: case 8: case 10: case 18:
        category = 0; break;                                     // asm loc_41C604 - the structures (Wall/Farm/Gate/Turret/Building)
    case 50: case 51:
        category = 1; break;                                     // asm loc_41C61D - the Jedi
    case 47: case 53:
        category = 2; break;                                     // asm loc_41C624 - Scout/War Machine
    case 48: case 62: case 63: case 64:
        category = 3; break;                                     // asm loc_41C62B - the air
    case 9: case 16: case 33: case 40: case 55:
        category = 4; break;                                     // asm loc_41C5FD - the AA groups (Fortress/AA Destroyer 1/AA Mobile/AA Destroyer 2/AA Trooper)
    case 5: case 11: case 13: case 15: case 37: case 38: case 39: case 52: case 60:
        category = 5; break;                                     // asm loc_41C640 - the ships/animals (Wild Animal/Cruiser/Destroyer/Frigate 1/Frigate 2/Trooper/Dangerous Animal)
    case 56:
        category = 6; break;                                     // asm loc_41C639 - the mounted trooper
    case 49:
        category = 7; break;                                     // asm loc_41C647 - the grenade trooper
    case 43:
        category = 9; break;                                     // asm loc_41C632 - the bomber
    case 32: case 34: case 35: case 36:
        category = 10; break;                                    // asm loc_41C608 - the cannons (Artillery/Undeployed Cannon/Pummel/Cannon)
    case 58:
        category = 12; break;                                    // asm loc_41C60F - the worker
    case 44:
        category = 13; break;                                    // asm loc_41C616 - the bounty hunter
    case 57:
        category = 15; break;                                    // asm loc_41C64E - the fambaa shield generator
    default:
        category = -1; break;                                    // asm def_41C5F6 (or ecx, -1)
    }
    category = get_adjusted_target_type_id(category, unitMasterId);   // THE AIR-TO-AIR BAKE (asm: the 0x41C658 onAirTarget hook -> get_adjusted_target_type_id - the category forced 4 for the air-to-air-listed units; the hook target dies inside the replaced function)
    switch (category) {                                          // asm 0x41C658-0x41C66C (cmp ecx,0Fh; ja fail; the byte_41C778 + jpt_41C66C indirection)
    case 0: case 1: case 2: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14:
        if (targetGroup == 43 || targetGroup == 48 || targetGroup == 59 || targetGroup == 62 || targetGroup == 63 || targetGroup == 64
            || target->master_obj->id == 4069 || target->master_obj->id == 4778 || target->master_obj->id == 5904)
            return 0;                                            // asm loc_41C69B/loc_41C6C3 (the air set {43 Bomber,48 Fighter,59 Air Transport,62 Air Cruiser,63 Geonosian Warrior,64 Jedi Starfighter} + the CARGOTRADER freighters {4069,4778,5904} rejected - the onTarget_ground bake)
        return 1;
    case 4:
        if (targetGroup == 43 || targetGroup == 48 || targetGroup == 59 || targetGroup == 62 || targetGroup == 63 || targetGroup == 64
            || target->master_obj->id == 4069 || target->master_obj->id == 4778 || target->master_obj->id == 5904)
            return 1;                                            // asm loc_41C673/onTarget_air - the AA category: air-ONLY targets, extended with the CARGOTRADER freighters
        return 0;
    case 3: case 15:
        return 1;                                                // asm loc_41C6E1 (the air units themselves / the fambaa shield generator)
    default:
        return 0;                                                // asm def_41C66C
    }
}


// ----------------------------------------------------------------------------
// the installer
// ----------------------------------------------------------------------------
void install_UnitAIModule()
{
    setHook((void*)0x005F4D70, UnitAIModule__currentAction_new);
    setHook((void*)0x0041E4A0, UnitAIModule__convertToLOSResourceType_new);
    setHook((void*)0x00419160, UnitAIModule__currentOrder_new);
    setHook((void*)0x00419220, UnitAIModule__currentTarget_new);
    setHook((void*)0x00419230, UnitAIModule__currentTargetType_new);
    setHook((void*)0x00419240, UnitAIModule__lastTargetType_new);
    setHook((void*)0x005B2910, UnitAIModule__canAttackUnitAtNeutrality_new);
    setHook((void*)0x005B3DC0, UnitAIModule__processIdle_do_nothing_new);
    setHook((void*)0x00419140, UnitAIModule__owner_new);
    setHook((void*)0x0041E490, UnitAIModule__setTaskedByPlayer_new);
    setHook((void*)0x00413000, UnitAIModule__purgeOrderQueue_new);
    setHook((void*)0x00422080, UnitAIModule__hasPatrolInformation_new);
    setHook((void*)0x00419210, UnitAIModule__setCurrentAction_new);
    setHook((void*)0x004185A0, UnitAIModule__vector_deleting_destructor_new);
    setHook((void*)0x00419E10, UnitAIModule__notifyCommander_new);
    setHook((void*)0x00419E40, UnitAIModule__notifyCommander2_new);
    setHook((void*)0x0041A0C0, UnitAIModule__importantWhenDead_new);
    setHook((void*)0x0041E2D0, UnitAIModule__removeCurrentTarget_new);
    setHook((void*)0x0041E350, UnitAIModule__setCurrentTarget2_new);
    setHook((void*)0x0041E390, UnitAIModule__importantObject_new);
    setHook((void*)0x0041E3D0, UnitAIModule__visibleStatus_new);
    setHook((void*)0x0041E410, UnitAIModule__setAdjustedIdleTimeout_new);
    setHook((void*)0x0041E450, UnitAIModule__setRandomizedRetargetTimer_new);
    setHook((void*)0x0041E7F0, UnitAIModule__hasOrderOnQueue_new);
    setHook((void*)0x0041EB20, UnitAIModule__stateName_new);
    setHook((void*)0x0041EB70, UnitAIModule__alertMode_new);
    setHook((void*)0x00422000, UnitAIModule__lookupObject_new);
    setHook((void*)0x004222C0, UnitAIModule__zeroPatrolInformation_new);
    setHook((void*)0x00422280, UnitAIModule__getPatrolOneWay_new);
    setHook((void*)0x004222A0, UnitAIModule__getPatrolLinear_new);
    setHook((void*)0x004228D0, UnitAIModule__findOrderTarget_new);
    setHook((void*)0x0041A100, UnitAIModule__actionRequiresLiveTarget_new);
    setHook((void*)0x0041C4E0, UnitAIModule__addToWaypointQueue_new);
    setHook((void*)0x0041E300, UnitAIModule__setCurrentTarget_new);
    setHook((void*)0x00419E80, UnitAIModule__notifyGroup_new);
    setHook((void*)0x0041EAB0, UnitAIModule__setState_new);
    setHook((void*)0x00421A50, UnitAIModule__processRetryableOrder_new);
    setHook((void*)0x0041E110, UnitAIModule__defendPosition_new);
    setHook((void*)0x0041D070, UnitAIModule__enterObject_new);
    setHook((void*)0x0041CFD0, UnitAIModule__explore_new);
    setHook((void*)0x0041D100, UnitAIModule__transportObject_new);
    setHook((void*)0x0041E070, UnitAIModule__defendObject_new);
    setHook((void*)0x0041D480, UnitAIModule__moveTo3_new);
    setHook((void*)0x00421F50, UnitAIModule__purgeNotifyQueue_new);
    setHook((void*)0x0041C880, UnitAIModule__attackObject_new);
    setHook((void*)0x0041CAF0, UnitAIModule__convertObject_new);
    setHook((void*)0x0041CBC0, UnitAIModule__healObject_new);
    setHook((void*)0x0041CC90, UnitAIModule__gatherObject_new);
    setHook((void*)0x0041CD60, UnitAIModule__repairObject_new);
    setHook((void*)0x0041CE30, UnitAIModule__buildObject_new);
    setHook((void*)0x0041CF00, UnitAIModule__tradeWithObject_new);
    setHook((void*)0x0041C790, UnitAIModule__stopObject_new);
    setHook((void*)0x0041C940, UnitAIModule__attackRoundupObject_new);
    setHook((void*)0x0041CA20, UnitAIModule__huntObject_new);
    setHook((void*)0x0041E1A0, UnitAIModule__seekAndDestroy_new);
    setHook((void*)0x0041E230, UnitAIModule__exploreAndDestroy_new);
    setHook((void*)0x00420D60, UnitAIModule__processIdle_new);
    setHook((void*)0x00419BB0, UnitAIModule__order_new);
    setHook((void*)0x0041C530, UnitAIModule__canAttackUnit_new);
    setHook((void*)0x0041D1A0, UnitAIModule__unload_new);
    setHook((void*)0x0041D280, UnitAIModule__moveTo_new);
    setHook((void*)0x0041DFA0, UnitAIModule__followObject_new);
}
#pragma float_control(pop)                     // the file-wide precise bracket end
