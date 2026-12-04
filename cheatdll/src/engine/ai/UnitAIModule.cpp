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
// process* dispatch family. THIS FILE = the MICRO tier (batch A1): the
// field getters/setters and the trivial overrides. The vftable-slot
// functions (owner/convertToLOSResourceType/canAttackUnitAtNeutrality/
// processIdle_do_nothing) carry DATA XREFs from the base AND derived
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
}
#pragma float_control(pop)                     // the file-wide precise bracket end