#include "stdafx.h"
#pragma float_control(precise, on, push)   // the file-wide x87 53-bit model (the precision census 2026-12-05)
#include "RGE_Master_Static_Object.h"   // the RGE_MASTER_TYPE registry (the produceWhenKilledBy gate)
#include "RGE_Action_Types.h"           // the RGE_ACTION_TYPE registry (the work_status/moveTo2 gates)

extern int current_loaded_version;   // dataload.cpp:14 - the DAT/save version (the useSameZoneDropsite bake gate)
// ============ THE CONVERSION-ERA A/B INFRASTRUCTURE (the Static pilot
// model, the sec-14 owner rulings): NO pre-made _orig forms. The coarse ORIG
// leg = git revert of the conversion commit. The per-method apparatus is
// added ON DEMAND - one DIAG-marked gated edit per addition; the interior
// patch sites' leg-gating lines land with the owning method's _orig form.
//
// THE SITE->METHOD TABLE (the retired patch call sites inside the owned
// ranges; ALL INTERIOR per the re-enable audit - none in the first 5 bytes;
// the leg-gating lines land with each method's _orig addition):
//   expldroid.cpp       0x0055A881 (expl2, interior of update)
//     - leg-gate on g_origTRIBECombat (the bake rides update(): the
//     is_not_expl gate + the master-id list form)
//   processunit.cpp:167 0x0055A974 (regenFix, interior of update)
//     - leg-gate on g_origTRIBECombat (the bake rides update(): the
//     air-groups 43/48/59 x attributes[212] extension joining the [49] ladder)
//   expldroid.cpp       0x0055BE40 (expl3, interior of attack3)
//     - leg-gate on g_origTRIBECombat (the bake rides attack3())
//   harbor.cpp          0x0055F15E / 0x0055F198 (the work2 pair, interior)
//     - leg-gate on g_origTRIBECombat (the bakes ride work2(): the
//     back_to_work_3 gate + the back_to_work_4 alarm set)
//   casts.cpp:913       0x0055B4F0 (on_unit_killed, interior of damage)
//     - leg-gate on g_origTRIBECombat (the bake rides damage(): the
//     increment_units_killed UNIT_EXTRA kill credit)
bool g_origTRIBECombat = false;

// ---- THE DELETE-TRIPWIRE BODIES (the sec-8 documented flip: the functional
// private form; the external delete-expressions still fire C2248; the
// game-heap pairing holds) ----
void TRIBE_Combat_Object::operator delete(void* p) { operator_delete_internal(p); }
void TRIBE_Combat_Object::operator delete[](void* p) { operator_delete_internal(p); }

// Replacement for TRIBE_Combat_Object::TRIBE_Combat_Object (runtime
// ctor). Original: @ 0x00559E00 (idb_functions.h:3982). Range
// [0x559E00, 0x559F00) (lst :577341/:577435, retn 18h = 6 stack args),
// returns this. ABI: __thiscall - this_ in ECX. Callers: the
// TRIBE_Building_Object runtime ctors +3E (the runtime ladder,
// lst :577342/:577343) and TRIBE_Master_Combat_Object__make_new_master
// (owned, hook-routed).
// Decode (asm 0x559E00-0x559F00): base runtime Combat ctor with
// do_setup = 0 (hooked -> routes), then the TRIBE_Combat(70) extension
// init in asm order 0x559E4C-0x559EB4 (all fields census-cited
// idb_types.h :16441-16458): town_bell_target_id/type/action/id2
// @+0x194/198/19C/1A0 = -1, decay_timer @+0x188 (WORD) = 0,
// town_bell_target_x/y @+0x1A4/1A8 = -1.0f, raider_build_countdown
// @+0x18C = 0, inside_garrison_count @+0x190 (byte) = 0, town_bell_flag
// @+0x191 (byte) = 0, num_builders/num_healers/own_master @+0x1AC/1AD/
// 1AE (bytes) = 0, current_volley_fire_amount @+0x1B0 = 0, next_volley/
// using_special_attack_animation @+0x1B4/1B5 (bytes) = 0,
// locked_down_count @+0x1B8 = 0. THEN the vfptr store (asm 0x559EBA,
// after the field block) and attr_amt[6] @+0x17C cleared (three dword
// stores = the 6 i16 elements, asm 0x559EC0-0x559EC9 via ecx =
// esi+17Ch). user_released @444 and berserker_timer @448 are NOT
// stored by the original (faithful). IF do_setup: the derived
// TRIBE_Combat setup (:3986, same-class call).
// SEH fold: chunk 0x6449B0 = mov ecx, [ebp-10h] / jmp
// RGE_Combat_Object__destructor (0x443B10 - HOOKED -> routes; the
// IMMEDIATE base level - runtime ladder evidence).
TRIBE_Combat_Object::TRIBE_Combat_Object(
    TRIBE_Master_Combat_Object* tobj, RGE_Player* obj_owner, float x, float y, float z, int do_setup)
    : RGE_Combat_Object((RGE_Master_Combat_Object*)tobj, obj_owner, x, y, z, 0)
{
        this->town_bell_target_id = -1;                    // asm 0x559E4C (@+0x194)
    this->town_bell_target_type = -1;                  // asm 0x559E52 (@+0x198)
    this->town_bell_action = -1;                       // asm 0x559E58 (@+0x19C)
    this->town_bell_target_id2 = -1;                   // asm 0x559E5E (@+0x1A0)
    this->decay_timer = 0;                             // asm 0x559E69 (WORD store, @+0x188)
    this->town_bell_target_x = -1.0f;                  // asm 0x559E70 (@+0x1A4)
    this->town_bell_target_y = -1.0f;                  // asm 0x559E76 (@+0x1A8)
    this->raider_build_countdown = 0;                  // asm 0x559E7E (@+0x18C)
    this->inside_garrison_count = 0;                   // asm 0x559E84 (byte, @+0x190)
    this->town_bell_flag = 0;                          // asm 0x559E8A (byte, @+0x191)
    this->num_builders = 0;                            // asm 0x559E90 (byte, @+0x1AC)
    this->num_healers = 0;                             // asm 0x559E96 (byte, @+0x1AD)
    this->own_master = 0;                              // asm 0x559E9C (byte, @+0x1AE)
    this->current_volley_fire_amount = 0.0f;           // asm 0x559EA2 (@+0x1B0)
    this->next_volley = 0;                             // asm 0x559EA8 (byte, @+0x1B4)
    this->using_special_attack_animation = 0;          // asm 0x559EAE (byte, @+0x1B5)
    this->locked_down_count = 0;                       // asm 0x559EB4 (@+0x1B8)
    for (size_t i = 0; i < _countof(this->attr_amt); ++i)   // asm 0x559EC0-0x559EC9 (3 dword stores)
        this->attr_amt[i] = 0;
    if (do_setup != 0)
        TRIBE_Combat_Object::setup(tobj, obj_owner, x, y, z);   // asm 0x559EE7 (:3986)
}

// Replacement for TRIBE_Combat_Object::vector_deleting_destructor.
// Original: @ 0x00559F10 (idb_functions.h:3983). Range [0x559F10,
// 0x559F2B) (lst :577444/:577462, retn 4), void* result. ABI:
// __thiscall. Virtual: vftable slot 0 (lst :577445). Body: the
// TRIBE_Combat destructor (IN BATCH - the direct call routes into
// TRIBE_Combat_Object__destructor_new per the hook-routing ruling),
// then flags & 1 -> operator_delete, return this. No SEH.
void* TRIBE_Combat_Object::vector_deleting_destructor(unsigned int flags)
{

    this->~TRIBE_Combat_Object();
    if (flags & 1)
        operator_delete_internal(this);
    return this;
}

// Replacement for TRIBE_Combat_Object::TRIBE_Combat_Object3 (runtime
// ctor_read; the IDA name is numbered, the signature is the ctor_read
// shape). Original: @ 0x00559F30 (idb_functions.h:3984). Range
// [0x559F30, 0x55A03B) (lst :577471/:577563, retn 0Ch = 3 stack args),
// returns this. ABI: __thiscall - this_ in ECX. Callers: the
// TRIBE_Building_Object runtime read +2D (the ladder) and
// TRIBE_Object_List__Load +AE (lst :577472/:577473).
// Decode (asm 0x559F30-0x55A03B): base runtime Combat ctor_read with
// do_setup = 0 (hooked -> routes), the SAME extension init block (asm
// 0x559F6B-0x559FD3, identical store set), vfptr, attr_amt clear, IF
// do_setup the derived TRIBE_Combat setup_read (:3987, same-class
// call), THEN the own-master speed resync: if own_master @+0x1AE != 0
// AND master_obj->object_group (word @+0x1E) == 35 -> master_obj->speed
// @+0xD0 = owner->master_objects[master_obj->id]->speed @+0xD0 (asm
// 0x559FFC-0x55A021; the pseudocode's master_objects[id][1].vfptr
// rendering = +0xD0 = the master's speed field, byte-offset verified).
// SEH fold: chunk 0x6449D0 -> RGE_Combat_Object__destructor (HOOKED,
// routes).
TRIBE_Combat_Object::TRIBE_Combat_Object(
    int infile, RGE_Game_World* gworld, int do_setup)
    : RGE_Combat_Object(infile, gworld, 0)
{
        this->town_bell_target_id = -1;                    // asm 0x559F6B (@+0x194)
    this->town_bell_target_type = -1;                  // asm 0x559F71 (@+0x198)
    this->town_bell_action = -1;                       // asm 0x559F77 (@+0x19C)
    this->town_bell_target_id2 = -1;                   // asm 0x559F7D (@+0x1A0)
    this->decay_timer = 0;                             // asm 0x559F88 (WORD store, @+0x188)
    this->town_bell_target_x = -1.0f;                  // asm 0x559F8F (@+0x1A4)
    this->town_bell_target_y = -1.0f;                  // asm 0x559F95 (@+0x1A8)
    this->raider_build_countdown = 0;                  // asm 0x559F9D (@+0x18C)
    this->inside_garrison_count = 0;                   // asm 0x559FA3 (byte, @+0x190)
    this->town_bell_flag = 0;                          // asm 0x559FA9 (byte, @+0x191)
    this->num_builders = 0;                            // asm 0x559FAF (byte, @+0x1AC)
    this->num_healers = 0;                             // asm 0x559FB5 (byte, @+0x1AD)
    this->own_master = 0;                              // asm 0x559FBB (byte, @+0x1AE)
    this->current_volley_fire_amount = 0.0f;           // asm 0x559FC1 (@+0x1B0)
    this->next_volley = 0;                             // asm 0x559FC7 (byte, @+0x1B4)
    this->using_special_attack_animation = 0;          // asm 0x559FCD (byte, @+0x1B5)
    this->locked_down_count = 0;                       // asm 0x559FD3 (@+0x1B8)
    for (size_t i = 0; i < _countof(this->attr_amt); ++i)   // asm 0x559FDF-0x559FE8
        this->attr_amt[i] = 0;
    if (do_setup != 0)
        TRIBE_Combat_Object::setup_read(infile, gworld);   // asm 0x559FF7 (:3987)
    if (this->own_master != 0)                         // asm 0x559FFC (byte @+0x1AE)
    {
        TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;
        if (master->object_group == 35)                 // asm 0x55A007 (word @+0x1E, 0x23)
        {
            TRIBE_Master_Combat_Object* own =
                (TRIBE_Master_Combat_Object*)this->owner->master_objects[master->id];   // asm 0x55A011-0x55A018
            master->speed = own->speed;                 // asm 0x55A01B-0x55A021 (+0xD0 <-> +0xD0)
        }
    }
}

// Replacement for TRIBE_Combat_Object::destructor. Original:
// @ 0x0055A040 (idb_functions.h:3985). Range [0x55A040, 0x55A105)
// (lst :577572/:577651), void, no stack args. ABI: __thiscall. Callers:
// the vdel above and the TRIBE_Building_Object destructor +24C (the
// runtime ladder, hook-routed; lst :577573/:577574).
// Decode (asm 0x55A040-0x55A105): vfptr store, THEN the own-master
// teardown: if own_master @+0x1AE != 0: own = master_obj @+0x14;
// own_master = 0 (asm 0x55A086); master_obj = owner->master_objects
// [own->id] (asm 0x55A07C-0x55A08C - id read movsx word @+0x18,
// master_objects @+0x74); if (own != 0) own->vfptr->__vecDelDtor(own, 1)
// (TRIBE_Master_Combat vtbl slot 5 = +0x14, asm 0x55A092-0x55A096 - the
// OWN master object is DELETED). THEN the population-counter block:
// if vfptr->gbg_isCivilianUnit (slot 9 = +0x24, :16477, asm call
// 0x55A09D): owner->attributes[37] -= 1.0f (attributes float* @+0xAC on
// TRIBE_Player, [37] = +0x94, asm 0x55A0A4-0x55A0B9); else if
// vfptr->gbg_isMilitaryUnit (slot 8 = +0x20, :16476, asm call
// 0x55A0C5): owner->attributes[40] -= 1.0f ([40] = +0xA0, asm
// 0x55A0CC-0x55A0E1). Then the runtime Combat destructor (HOOKED ->
// routes).
// SEH fold: chunk 0x6449F0 -> RGE_Combat_Object__destructor (HOOKED,
// routes) - the throw-during-destruction unwind runs the FULL base
// destructor, immediate base level.
TRIBE_Combat_Object::~TRIBE_Combat_Object()
{
    if (this->own_master != 0)                          // asm 0x55A063-0x55A071 (byte @+0x1AE)
    {
        TRIBE_Master_Combat_Object* own = (TRIBE_Master_Combat_Object*)this->master_obj;   // asm 0x55A073
        this->own_master = 0;                           // asm 0x55A086
        this->master_obj =
            (RGE_Master_Static_Object*)this->owner->master_objects[own->id];
        if (own != 0)                                    // asm 0x55A07A/0x55A090 (saved flags)
            own->vfptr->__vecDelDtor(own, 1);            // asm 0x55A092-0x55A096 (slot 5 = +0x14)
    }
    if (gbg_isCivilianUnit())         // asm 0x55A09D (slot 9 = +0x24)
    {
        this->owner->attributes[37] = this->owner->attributes[37] - 1.0f;   // asm 0x55A0A4-0x55A0B9
    }
    else if (gbg_isMilitaryUnit())    // asm 0x55A0C5 (slot 8 = +0x20)
    {
        this->owner->attributes[40] = this->owner->attributes[40] - 1.0f;   // asm 0x55A0CC-0x55A0E1
    }
    // the base destruction: the compiler appends the implicit ~RGE_Combat_Object() call (the same direct implementation the original's routed call at 0x55A0F1 reached) - the explicit call here ran the base body TWICE (the owner debugger catch 2026-12-04)
}

// ===================================================================
// BATCH TC1 - the TRIBE_Combat_Object micro tier (17 hooks, 2026-11-28).
// All single-pass (the two-pass bar verified mechanically: the largest
// function in the whole remaining tier is 658 B < 4096; the
// gotos>=12 AND back-edges>=12 conjunction fails everywhere).
// Field groundings: locked_down_count @+0x1B8 (int),
// current_volley_fire_amount @+0x1B0 (float), user_released @+0x1BC
// (u8), inside_garrison_count @+0x190 (u8), own_master @+0x1AE (u8)
// (idb_types.h:16478-16493); master_obj @+0x14, object_group i16
// @+0x1E (the master @30), master_type u8 @+4, attribute_amount_held
// @+0x54. Vtbl: TRIBE_Combat_ObjectVtbl::die_die_die member 57 =
// +0xE4 (idb_types.h:16559; line-arith 16559-16502 = 57).
// ===================================================================

// Pure jmp thunk -> RGE_Moving_Object::spawn_death_obj (asm 0x55F820;
// vftable-slotted + a direct caller in TRIBE_Building_Object__spawn_
// death_obj+11F). The thunk has no body of its own (4 bytes); the
// constant call routes (the hook-routing ruling; the constant is
// hooked -> the Moving member).
RGE_Static_Object* TRIBE_Combat_Object::spawn_death_obj()
{

    // asm 0x55F820 jmp RGE_Moving_Object__spawn_death_obj
    return RGE_Moving_Object::spawn_death_obj();
}

// asm 0x55533D0: mov eax, [ecx+1B8h]; retn
int TRIBE_Combat_Object::get_locked_down_count()
{

    return this->locked_down_count;                                          // asm 0x55533D0
}

// asm 0x55F390: xor eax,eax; mov al, [ecx+1AEh]; retn (the u8 zero-extended).
int TRIBE_Combat_Object::get_own_master()
{

    return this->own_master;                                                 // asm 0x55F392
}

// The lock gate: a locked unit's speed is forced to 0.
// asm 0x55F460: mov eax,[ecx+1B8h]; test eax,eax; jle -> the Moving
// tail-jmp; fall-through (count > 0): fld ds:const_f_zero; retn.
// The jle targets the call path - the literal <= form matches the
// branch (a signed int test, no float).
double TRIBE_Combat_Object::maximumSpeed()
{

    if (this->locked_down_count <= 0)                                            // asm 0x55F466 test eax,eax; 0x55F468 jle
        return RGE_Moving_Object::maximumSpeed();        // asm 0x55F471 jmp (HOOKED -> routes)
    return 0.0;                                                                   // asm 0x55F46A fld ds:const_f_zero
}

// asm 0x55F420: mov eax,[ecx+1B8h]; inc eax; mov [ecx+1B8h],eax; mov eax,1; retn
int TRIBE_Combat_Object::lock_down()
{

    ++this->locked_down_count;                                               // asm 0x55F420-0x55F427
    return 1;                                                                 // asm 0x55F42D
}

// The garrisoned head-count = the base count + this tier's inside byte.
// asm 0x560180: push esi; esi=ecx; call RGE_Static_Object__garrisoned_
// count (HOOKED -> routes); xor ecx,ecx; mov cl,[esi+190h]; pop esi;
// add eax,ecx; retn (the u8 zero-extended).
int TRIBE_Combat_Object::garrisoned_count()
{

    int base = RGE_Static_Object::garrisoned_count(); // asm 0x560183 (HOOKED -> routes)
    return base + this->inside_garrison_count;                               // asm 0x56018A/0x560191
}

// VERBATIM ADOPTION of the miscbugfix handler (owner-approved batch item;
// the entry-fight collision at 0x55D410 - the handler is a full
// reimplementation, adopted per the get_weapon precedent; the old copy is
// tombstoned in miscbugfix.cpp and the setHook retired there).
unsigned __int8 TRIBE_Combat_Object::useSameZoneDropsite()
{

    // baked: miscbugfix.cpp:316-322 @ 0x55D410 - the v>=6 gate returns 1
    // (the same-zone dropsites behavior); the else arm = the vanilla body.
    if (current_loaded_version >= 6)
        return 1;
    // asm 0x55D410: mov eax,[ecx+14h]; movsx eax, word ptr [eax+1Eh];
    // the two jz-to-return arms (cmp 0Eh / cmp 0Ch).
return this->master_obj->object_group != 12 && this->master_obj->object_group != 14;
}

// asm 0x55F440: mov eax,[ecx+1B8h]; cmp eax,1; jge loc (dec; store;
// return 1); else xor eax,eax; retn (the signed jge = v >= 1).
int TRIBE_Combat_Object::unlock_down()
{

    int v = this->locked_down_count;                                         // asm 0x55F440
    if (v < 1)
        return 0;                                                             // asm 0x55F44B
    this->locked_down_count = v - 1;                                         // asm 0x55F44E dec; 0x55F44F store
    return 1;                                                                 // asm 0x55F455
}

// The gather-keep gate: the drop-target type set {50 Farm, 45 UNKNOWN,
// 199 Aqua Harvester} (the master_id/target-type namespace - the
// registry candidates). The three jz share the return-1 target = the
// OR form (the multi-jcc rule).
unsigned __int8 TRIBE_Combat_Object::keepGatheringWhenObjectIsOut(int oType)
{

    // asm 0x55D3B4/0x55D3B9/0x55D3BE: cmp 32h/2Dh/0C7h; jz loc_55D3CA (return 1)
    return oType == 50 || oType == 45 || oType == 199;
}

// The volley flag 'f' (102) rides the volley amount on top of the base
// modify. asm 0x55AB70: cmp al,66h; jnz past; mov edx,[esp+amount];
// mov [ecx+1B0h],edx (a raw dword copy = the float bits - no
// arithmetic); then the unconditional base call.
void TRIBE_Combat_Object::modify(float amount, unsigned __int8 flag)
{

    if (flag == 102)                                                          // asm 0x55AB74 cmp al,66h
        this->current_volley_fire_amount = amount;                           // asm 0x55AB7C (dword bits copy)
    RGE_Static_Object::modify(amount, flag);       // asm 0x55AB88 (HOOKED -> routes)
}

// asm 0x55AB90: cmp al,66h; fld [esp+amount]; fadd [ecx+1B0h];
// fstp [ecx+1B0h] (one 53-bit add, one store-round = rule (d)
// float-safe); the unconditional base call.
void TRIBE_Combat_Object::modify_delta(float amount, unsigned __int8 flag)
{

    if (flag == 102)                                                          // asm 0x55AB94 cmp al,66h
        this->current_volley_fire_amount = amount + this->current_volley_fire_amount; // asm 0x55AB98-0x55ABA2
    RGE_Static_Object::modify_delta(amount, flag); // asm 0x55ABAE (HOOKED -> routes)
}

// asm 0x55ABC0: cmp al,66h; fld [esp+amount]; fmul [ecx+1B0h]; fstp
// (rule (d) float-safe); the unconditional base call.
void TRIBE_Combat_Object::modify_percent(float amount, unsigned __int8 flag)
{

    if (flag == 102)                                                          // asm 0x55ABC4 cmp al,66h
        this->current_volley_fire_amount = amount * this->current_volley_fire_amount; // asm 0x55ABC8-0x55ABD2
    RGE_Static_Object::modify_percent(amount, flag); // asm 0x55ABDE (HOOKED -> routes)
}

// Holocrons (28) never die; Herd Animals (1) die only when their
// carried food is exhausted. The x87 gate: fld [ecx+54h] (attribute_
// amount_held); fcomp const_f_zero; test ah,41h; jz -> the SKIP path -
// the jz targets the skip, so the skip set is {> 0 ordered} and the
// die set is {<=, NaN} = the X87_LE_NAN macro (a NaN-held herd animal
// dies, matching the original).
void TRIBE_Combat_Object::die_die_die()
{

    short grp = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                              // asm 0x55F483 mov ax,[eax+1Eh] (word)
    if (grp != 28 && (grp != 1 || X87_LE_NAN(this->attribute_amount_held, 0.0f))) // asm 0x55F487/0x55F48D; 0x55F49E-0x55F4A1
        RGE_Static_Object::die_die_die();            // asm 0x55F4A3 jmp (HOOKED -> routes)
}

// Cancel = the release mark + the die dispatch, unless the target class
// is exempt (1 Herd Animal / 21 Command Base / 28 Holocron - the three
// jz share the bare return = the OR form). The die call is a VTABLE
// dispatch (jmp dword ptr [edx+0E4h], slot 57) - the named virtual per
// the virtual-dispatch fidelity rule.
void TRIBE_Combat_Object::cancel_object()
{

    short grp = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                              // asm 0x55B213 mov ax,[eax+1Eh]
    if (grp == 1 || grp == 21 || grp == 28)                                   // asm 0x55B217/0x55B21D/0x55B223 jz locret
        return;                                                               // asm loc_55B238 retn
    this->user_released = 1;                                                 // asm 0x55B22B mov byte ptr [ecx+1BCh], 1
    die_die_die();                                         // asm 0x55B232 jmp [edx+0E4h] (slot 57)
}

// The order purge rides the enter: clear the unit's queued AI orders,
// then the base Combat enter (the garrison builder). The unitAI getter
// is called TWICE on the unitAI-present path (asm 0x55F1F3 the test,
// 0x55F1FE the re-fetch for the purge) - faithful.
int TRIBE_Combat_Object::enter(int targetID, int unconditional)
{

    if (RGE_Static_Object::unitAI())                 // asm 0x55F1F3 test eax,eax
    {
        UnitAIModule* ai = RGE_Static_Object::unitAI(); // asm 0x55F1FE (the second call)
        UnitAIModule__purgeOrderQueue(ai);                                    // asm 0x55F205
    }
    return RGE_Combat_Object::enter(targetID, unconditional);          // asm 0x55F216 (HOOKED -> routes)
}

// The produce-when-killed gate. The asm's four jz share the stage-2
// target = the in-set OR {4 Wild Animal, 60 Dangerous Animal,
// 5 Monster, 1 Herd Animal}; the miss returns 1. Stage 2: the killer
// is a Worker (58) or the victim's master is a missile (master_type
// 60) -> 1, else 0.
unsigned __int8 TRIBE_Combat_Object::produceWhenKilledBy(int oGroup)
{

    int grp = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                                // asm 0x55D3D3 movsx word
    if (!(grp == 4 || grp == 60 || grp == 5 || grp == 1))                     // asm 0x55D3D7-0x55D3E9 the jz chain
        return 1;                                                             // asm loc_55D3FD
    if (oGroup == 58)                                                         // asm 0x55D3EB cmp [esp+oGroup],3Ah
        return 1;                                                             // asm 0x55D3F0 jz loc_55D3FD
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->master_type == RGE_MASTER_TYPE_MISSILE)            // asm 0x55D3F2 cmp byte ptr [ecx+4],3Ch
        return 1;                                                             // asm 0x55D3F6 jz loc_55D3FD
    return 0;                                                                 // asm 0x55D3F8 xor al,al
}

// The attribute-id remap {0->4, 1->1, 2->0, 3->3, default -1} (the cmp
// ja + the DD-indirect table off_55E654; the switch-table byte
// comparison owed at the /Fa gate - if the compiler emits the
// compare-chain the partition is verified state-by-state per the
// Gather set_state precedent).
int TRIBE_Combat_Object::obj_attr_id(int attr_id)
{

    switch (attr_id)                                                          // asm 0x55E624 cmp eax,3; 0x55E629 jmp ds:off_55E654[eax*4]
    {
        case 0: return 4;                                                     // asm loc_55E645
        case 1: return 1;                                                     // asm loc_55E635
        case 2: return 0;                                                     // asm loc_55E630 xor eax,eax
        case 3: return 3;                                                     // asm loc_55E63D
        default: return -1;                                                   // asm loc_55E64D or eax,-1
    }
}

// ===================================================================
// BATCH TC2 - the TRIBE_Combat_Object 60-120B tier (12 hooks).
// All single-pass (the measured table: max 118 B in this tier).
// ===================================================================

// The repair-availability gate. modifier = the damage fraction * 0.5
// (0.0 undamaged -> 0.5 at near-zero hp). asm 0x55E1A6-0x55E1BB: fild
// master->hp / fld st / fsub this->hp / FDIVRP st(1),st = st(0)/st(1)
// (the dividend in st(0) selects the reversed form - the second-pass
// verification note: the .c's division render is CORRECT; the original
// decode flipped the fdivrp semantics) / fmul const_f_half; the fstp m32
// store-round (rule (e) - the callee reads the rounded bits). The result
// = the neg/sbb/neg (x != 0) idiom. The function is linear (no jcc).
int TRIBE_Combat_Object::canRepair()
{

    float modifier = (float)(((double)((TRIBE_Master_Combat_Object*)this->master_obj)->hp                 // asm 0x55E1A6 fild (hp i16 @+0x32 exact)
        - (double)this->hp)                                                // asm 0x55E1AD fsub [ecx+3Ch]
        / (double)((TRIBE_Master_Combat_Object*)this->master_obj)->hp                                     // asm 0x55E1B3 fdivrp st(1),st = st(0)/st(1)
        * 0.5f);                                                            // asm 0x55E1B5 fmul ds:const_f_half; fstp 0x55E1BB
    return TRIBE_Player__check_obj_cost(this->owner,                       // asm 0x55E1C1 (unowned original; :5216)
        ((TRIBE_Master_Combat_Object*)this->master_obj)->id, 0, modifier, 0, 0, 0) != 0;                  // asm 0x55E1C6-0x55E1CA (neg/sbb/neg = != 0; id word @+0x18)
}

// The move order: the town-bell flag clears, the queued AI orders purge,
// the base Action move. asm 0x55F220-0x55F25D: the byte store 0x55F223;
// the unitAI double-call (0x55F22A the test, 0x55F235 the re-fetch -
// faithful, the enter twin); the tail 0x55F257 (HOOKED -> routes).
unsigned __int8 TRIBE_Combat_Object::move_to(RGE_Static_Object* target, float x, float y, float z)
{

    this->town_bell_flag = 0;                                              // asm 0x55F223 (byte @+0x191)
    if (RGE_Static_Object::unitAI())               // asm 0x55F22A
    {
        UnitAIModule* ai = RGE_Static_Object::unitAI();   // asm 0x55F235 (the second call)
        UnitAIModule__purgeOrderQueue(ai);                                  // asm 0x55F23C
    }
    return RGE_Action_Object::move_to(target, x, y, z);   // asm 0x55F257 (HOOKED -> routes)
}

// The transform: the own-master teardown (the destructor's in-file shape -
// the restore to owner->master_objects[id], the vecDelDtor slot 5 = +0x14),
// then the base Combat transform. asm 0x55ABF0-0x55AC1F; the tail 0x55AC29
// (HOOKED -> routes).
void TRIBE_Combat_Object::transform(RGE_Master_Static_Object* obj)
{

    if (this->own_master != 0)                                             // asm 0x55ABF3-0x55ABFB (byte @+0x1AE)
    {
        TRIBE_Master_Combat_Object* own = (TRIBE_Master_Combat_Object*)this->master_obj;                // asm 0x55ABFD
        this->own_master = 0;                                              // asm 0x55AC0F
        this->master_obj =                                                 // asm 0x55AC16
            (RGE_Master_Static_Object*)this->owner->master_objects[own->id];   // asm 0x55AC05-0x55AC0C (id word @+0x18; master_objects @+0x74)
        if (own != 0)                                                       // asm 0x55AC19 (the saved test flags)
            own->vfptr->__vecDelDtor(own, 1);                               // asm 0x55AC1B-0x55AC1F (slot 5 = +0x14)
    }
    RGE_Combat_Object::transform(obj);           // asm 0x55AC29 (HOOKED -> routes)
}

// The sprite swap: the special-attack sprite de-registration rides it (the
// master's special_attack_sprite_id -> world->sprites[] removed from the
// sprite list; the flag clears), the base Moving new_sprite runs, and the
// facet is saved/restored around it (the base set_facet clobbers it).
// asm 0x55EE60-0x55EEB1.
void TRIBE_Combat_Object::new_sprite(RGE_Sprite* nsprite)
{

    if (this->sprite != nsprite)                                           // asm 0x55EE68 (@+0x1C)
    {
        if (this->using_special_attack_animation)                          // asm 0x55EE6D-0x55EE75 (byte @+0x1B5)
        {
            RGE_Active_Sprite_List__remove_sprite(this->sprite_list,       // asm 0x55EE93 (unowned original :564; sprite_list @+0x24)
                this->owner->world->sprites[                               // asm 0x55EE83-0x55EE8C (world @+0x8C; sprites @+0x44)
                    ((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_sprite_id]);          // asm 0x55EE7D (int @+0x1BC = 444, idb_types.h:15887)
            this->using_special_attack_animation = 0;                      // asm 0x55EE98
        }
        unsigned __int8 facet = this->facet;                               // asm 0x55EEA0 (byte @+0x45)
        RGE_Moving_Object::new_sprite(nsprite);  // asm 0x55EEA6 (HOOKED -> routes)
        this->facet = facet;                                               // asm 0x55EEAB (the restore)
    }
}

// The garrison entry: the base Combat enter_obj, then the post-gates (each
// re-tests inside_obj == target - the asm's three re-checks are load-bearing,
// the skimmed-locus class). Gate 1 (master_type >= 70 COMBAT): the named
// garrisoned_count dispatch (slot 162 = +0x288, idb_types.h:16664) adds into
// the target's inside byte (inside_garrison_count @+0x190 - the .c's
// target[2].tile render = the base-pointer artifact, 2*180+0x28 = 400;
// the downcast carries the master_type gate as the runtime-type evidence).
// Gate 2 (master_type == 80 BUILDING): the named explore_terrain dispatch
// (slot 88 = +0x160, idb_types.h:16590) explores for the owner. The owner
// cast = the TRIBE_Player* -> RGE_Player* dual-naming (the C2 class).
// asm 0x55C920-0x55C97A; retn 8.
void TRIBE_Combat_Object::enter_obj(RGE_Static_Object* target, unsigned __int8 force_entry)
{


    if (this->inside_obj != target)                                    // asm 0x55C928 (@+0x2C)
    {
        RGE_Combat_Object::enter_obj(target, force_entry);   // asm 0x55C933 (HOOKED -> routes)
        if (this->inside_obj == target)                                // asm 0x55C938-0x55C93B (the re-test)
        {
            if (target->master_obj->master_type >= RGE_MASTER_TYPE_COMBAT)  // asm 0x55C940 cmp byte ptr,46h; jb skips
                ((TRIBE_Combat_Object*)target)->inside_garrison_count +=    // asm 0x55C950 add [esi+190h], al (the BYTE add; @+0x190 = 400)
                    (unsigned __int8)garrisoned_count(); // asm 0x55C94A call [edx+288h] (slot 162)
            if (this->inside_obj == target)                            // asm 0x55C956-0x55C959 (the re-test)
            {
                if (target->master_obj->master_type == RGE_MASTER_TYPE_BUILDING)   // asm 0x55C95E cmp byte ptr,50h
                    ((TRIBE_Combat_Object*)target)->explore_terrain(// asm 0x55C972 call [edx+160h] (slot 88)
                        (RGE_Player*)this->owner, 0, 5, 0);               // asm 0x55C964-0x55C970 (the push order: 0/5/0/owner)
            }
        }
    }
}

// The action-list factory: operator_new_internal(sizeof(TRIBE_Action_List))
// (the walk: vfptr/obj/list = 12 = 0xC, idb_types.h:20900-20905) + the TRIBE
// list ctor; the null-alloc path returns 0. The SEH allocation-unwind chunk
// 0x644A30 = operator_delete on the raw alloc (the A3 create_action_list
// shape). asm 0x55A580-0x55A5DC.
RGE_Action_List* TRIBE_Combat_Object::create_action_list()
{

    void* node = 0;
    RGE_Action_List* result = 0;
    __try
    {
        node = operator_new_internal(sizeof(TRIBE_Action_List));            // asm 0x55A599-0x55A5A3 (push 0Ch)
        if (node != 0)
            result = (RGE_Action_List*)TRIBE_Action_List__TRIBE_Action_List(  // asm 0x55A5B6 (:4182; the .c's own mirror cast)
                (TRIBE_Action_List*)node, (RGE_Action_Object*)this);
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644A30
    {
    }
    return result;                                                          // asm loc_55A5CB returns 0 on the null-alloc path
}

// The armor getter: base_armor seeds, the LAST type-4 match wins (no break -
// the loop runs all entries), orig_armor out. The master re-reads live per
// iteration (the asm's mov eax,[ecx+14h] inside the loop). The table element
// = RGE_Armor_Weapon_Info (stride 4: type @+0 word, value @+2 word).
// asm 0x55C450-0x55C4B4; retn 8.
void TRIBE_Combat_Object::get_armor(__int16* cur_armor_in, __int16* orig_armor_in)
{

    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                 // asm 0x55C450
    *cur_armor_in = master->base_armor;                                     // asm 0x55C458-0x55C45F (word @+0x130 = 304)
    if (master->armor != 0)                                                 // asm 0x55C465-0x55C46D (@+0x134 = 308)
    {
        for (int i = 0; i < master->armor_num; ++i)                         // asm 0x55C471-0x55C478 (@+0x132 = 306 i16; the live re-reads 0x55C492/0x55C4A1)
        {
            if (master->armor[i].type == 4)                                 // asm 0x55C481 (word cmp)
                *cur_armor_in = master->armor[i].value;                     // asm 0x55C48B-0x55C48F (word @+2)
        }
    }
    *orig_armor_in = ((TRIBE_Master_Combat_Object*)this->master_obj)->orig_armor;                         // asm 0x55C4AA-0x55C4B1 (@+0x16C = 364)
}

// The pierce-armor getter: -1 seeds, the LAST type-3 match, the -1 fallback
// to base_armor, orig_pierce_armor out. asm 0x55C4C0-0x55C52F; retn 8.
void TRIBE_Combat_Object::get_pierce_armor(__int16* cur_armor_in, __int16* orig_armor_in)
{

    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;
    *cur_armor_in = -1;                                                     // asm 0x55C4C5 (word 0FFFFh)
    if (master->armor != 0)
    {
        for (int i = 0; i < master->armor_num; ++i)
        {
            if (master->armor[i].type == 3)                                 // asm 0x55C4E9
                *cur_armor_in = master->armor[i].value;                     // asm 0x55C4F3-0x55C4F7
        }
    }
    if (*cur_armor_in == -1)                                                // asm 0x55C50A-0x55C50E (the word compare)
        *cur_armor_in = ((TRIBE_Master_Combat_Object*)this->master_obj)->base_armor;                      // asm 0x55C510-0x55C51A
    *orig_armor_in = ((TRIBE_Master_Combat_Object*)this->master_obj)->orig_pierce_armor;                  // asm 0x55C525 (@+0x194 = 404)
}

// The attack-height modifier (double return). The named higher_than_target
// dispatch (slot 251 = +0x3EC, idb_types.h:16753 - the audit's append slot).
// The z gate: fcomp [edi+50h]; test ah,1; jz -> skip - the fall-through set
// is {<, NaN} = X87_LT_NAN (a NaN world_z takes the 0.75 penalty in the
// original; the literal < would skip = divergent). The special doubling:
// special_attack_flag == 3 (byte @+0x1C0 = 448) && have_action2(actions, 133)
// -> fadd st,st = the unrounded double (corollary (h): the widened local +
// itself; no store). asm 0x55BBC0-0x55BC30; retn 4.
double TRIBE_Combat_Object::calc_attack_modifier(RGE_Static_Object* target)
{

    float modifier = 1.0f;                                                  // asm 0x55BBCC (the m32 store)
    if (higher_than_target((RGE_Static_Object*)target))   // asm 0x55BBD4-0x55BBDC (slot 251; the class->idb arg cast)
        modifier = 1.25f;                                                   // asm 0x55BBDE
    else if (X87_LT_NAN(this->world_z, (double)target->world_z))           // asm 0x55BBE8-0x55BBF3 (fld/fcomp [edi+50h]; test ah,1)
        modifier = 0.75f;                                                   // asm 0x55BBF5
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_flag == 3                         // asm 0x55BC00 (byte cmp 3)
        && RGE_Action_List__have_action2(this->actions, 133) != 0)         // asm 0x55BC14 (:73; push 85h)
        return modifier + modifier;                                         // asm 0x55BC1D-0x55BC23 (fld var_4; fadd st,st - the unrounded double)
    return modifier;                                                        // asm 0x55BC29-0x55BC30 (fld var_4 - the st0 passthrough)
}

// The volley bookkeeping accumulate. The speed gate: fcomp const_f_zero;
// test ah,41h; jnz -> EXIT - the jnz targets the skip, so the proceed set is
// {> ordered} and the literal > is the MATCH row (a NaN speed_of_attack
// exits in both). The base value: calc_volley_base_info returns double;
// fst m32 store-rounds the DIVISOR (rule (e) float local) while the GATE
// compares the UNROUNDED st0 - the divisor float + the gate double split.
// The loop live re-reads objects per iteration (asm 0x55EE47). The master
// type gate = 70 (RGE_MASTER_TYPE_COMBAT, byte cmp 46h). The accumulate:
// fdiv by the rounded m32 divisor at 53-bit, fadd the float field, one fstp
// store-round. asm 0x55EDE0-0x55EE53.
void TRIBE_Combat_Object::add_volley_info()
{

    if (this->objects != 0)                                                // asm 0x55EDE5-0x55EDEA (@+0x30)
    {
        if (((TRIBE_Master_Combat_Object*)this->master_obj)->speed_of_attack > 0.0f)                      // asm 0x55EDEF-0x55EE00 (@+0x150 = 336; the literal > MATCH row)
        {
            double base = TRIBE_Combat_Object::calc_volley_base_info();   // asm 0x55EE02 (UNOWNED -> the original; routes at its own batch)
            float divisor = (float)base;                                    // asm 0x55EE07 fst m32 (rule (e))
            if (base > 0.0)                                                 // asm 0x55EE0B-0x55EE16 (the UNROUNDED st0 gate)
            {
                RGE_New_Object_List* list = this->objects;
                for (int i = 0; i < list->Number_of_objects; ++i)           // asm 0x55EE1D-0x55EE22 (@+4; the live re-read 0x55EE47)
                {
                    TRIBE_Combat_Object* unit = (TRIBE_Combat_Object*)list->List[i];   // asm 0x55EE24-0x55EE26
                    if (unit->master_obj->master_type == RGE_MASTER_TYPE_COMBAT)   // asm 0x55EE2C-0x55EE30
                        this->current_volley_fire_amount =                 // asm 0x55EE41 fstp m32 (the one store-round)
                            this->current_volley_fire_amount
                            + unit->calc_volley_base_info() / divisor;   // asm 0x55EE32-0x55EE37 (call; fdiv m32)
                }
            }
        }
    }
}

// The volley bookkeeping retire - the accumulate twin with fsubr (current -
// quotient). asm 0x55ED60-0x55EDD3.
void TRIBE_Combat_Object::remove_volley_info()
{

    if (this->objects != 0)                                                // asm 0x55ED65-0x55ED6A
    {
        if (((TRIBE_Master_Combat_Object*)this->master_obj)->speed_of_attack > 0.0f)                      // asm 0x55ED6F-0x55ED80 (the literal > MATCH row)
        {
            double base = TRIBE_Combat_Object::calc_volley_base_info();   // asm 0x55ED82
            float divisor = (float)base;                                    // asm 0x55ED87 fst m32 (rule (e))
            if (base > 0.0)                                                 // asm 0x55ED8B-0x55ED96
            {
                RGE_New_Object_List* list = this->objects;
                for (int i = 0; i < list->Number_of_objects; ++i)           // asm 0x55ED9D-0x55EDA2
                {
                    TRIBE_Combat_Object* unit = (TRIBE_Combat_Object*)list->List[i];   // asm 0x55EDA4-0x55EDA6
                    if (unit->master_obj->master_type == RGE_MASTER_TYPE_COMBAT)   // asm 0x55EDAC-0x55EDB0
                        this->current_volley_fire_amount =                 // asm 0x55EDC1 fstp m32
                            this->current_volley_fire_amount
                            - unit->calc_volley_base_info() / divisor;   // asm 0x55EDB2-0x55EDB7 (call; fdiv m32; fsubr = current - quotient)
                }
            }
        }
    }
}

// The unit-transform order: the action list clears, the Unit_Transform
// action allocates (operator_new(0x44) = the walk: 68 = sizeof(TRIBE_Action_
// Unit_Transform), idb_types.h:20472-20493 - vfptr@0/action_type@4/obj@8/
// state@12/target_obj@16/target_obj2@20/targetID@24/target2ID@28/target_x/y/z
// @32-40/timer@44/task@48/sub_actions@52/sprite@56/subActionValue@60/
// mTargetMovedState@61/gap@62/transform_id@64) and constructs (Transform2
// :4290), and lands via add_action if non-null. The SEH allocation-unwind
// chunk 0x644C00 = operator_delete on the raw alloc (the A3/M12a shape).
// asm 0x55F3A0-0x55F416; retn 4.
void TRIBE_Combat_Object::unit_transform(int transform_id)
{

    void* node = 0;
    __try
    {
        RGE_Action_List__delete_list(this->actions);                       // asm 0x55F3BF (:62; actions @+0x13C = 316)
        node = operator_new_internal(sizeof(TRIBE_Action_Unit_Transform));  // asm 0x55F3C4-0x55F3CE (push 44h)
        RGE_Action* action = 0;
        if (node != 0)
            action = (RGE_Action*)TRIBE_Action_Unit_Transform__TRIBE_Action_Unit_Transform2(   // asm 0x55F3E6 (:4290)
                (TRIBE_Action_Unit_Transform*)node, (RGE_Action_Object*)this, transform_id);
        if (action != 0)                                                    // asm 0x55F3EF-0x55F3F9
            RGE_Action_List__add_action(this->actions, action);            // asm 0x55F402 (:67)
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644C00
    {
    }
}

// ===================================================================
// BATCH TC3 - the TRIBE_Combat_Object mid tier (7 hooks).
// All single-pass (the measured table: max 243 B in this tier).
// ===================================================================

// The garrison-capacity gate. The strategic-number capacity override:
// obj_max * SN(6) / 100 when the arriving unit is a Herd Animal (group 1)
// and SN 6 is in [0,100]. The THREE strategicNumber calls are faithful
// (the asm's three dispatches - no CSE). The /100 = the imul 51EB851F
// + sar 5 + the sign-correction idiom = the written / 100.
// asm 0x55C880-0x55C912; retn 4; the setle value form.
unsigned __int8 TRIBE_Combat_Object::more_room(RGE_Static_Object* obj)
{

    int arriving = 1;                                                       // asm 0x55C88C (ebp = 1)
    if (obj != 0)                                                           // asm 0x55C88A-0x55C891
        arriving = obj->garrisoned_count() + 1;                             // asm 0x55C897 (the class virtual, slot 162 - HOOKED -> routes)
    int capacity = ((TRIBE_Master_Combat_Object*)this->master_obj)->obj_max;                              // asm 0x55C8A7 (u8 @+0x38 = 56, the census pin)
    if (obj != 0
        && obj->master_obj->object_group == 1                               // asm 0x55C8AF-0x55C8B4 (word @+0x1E; 1 = Herd Animal - the object_group registry)
        && this->owner->vfptr->strategicNumber(this->owner, 6) >= 0       // asm 0x55C8BD-0x55C8C2 (slot 17 = +0x44; SN 6 - the registry candidate)
        && this->owner->vfptr->strategicNumber(this->owner, 6) <= 100)    // asm 0x55C8CB-0x55C8D1 (cmp 64h; jg skips)
    {
        capacity = ((TRIBE_Master_Combat_Object*)this->master_obj)->obj_max                               // asm 0x55C8E4 (u8 zero-extended)
            * this->owner->vfptr->strategicNumber(this->owner, 6)         // asm 0x55C8DA (the THIRD faithful call)
            / 100;                                                          // asm 0x55C8EA-0x55C8FB (imul 51EB851F; sar 5)
    }
    return arriving + garrisoned_count() <= capacity;    // asm 0x55C901-0x55C90F (slot 162; setle - the value form)
}

// The unit removal: the volley retire for the ONE target (the no-loop twin
// of remove_volley_info - the divisor-float/gate-double split, rule (e)),
// the garrison-sprite strip (the last-unit gate, master id 319 exempt - the
// registry candidate), the base Static remove_obj (UNOWNED -> the original),
// and the empty-list volley reset to the master's volley_fire_amount.
// asm 0x55ECC0-0x55ED56; retn 4.
void TRIBE_Combat_Object::remove_obj(RGE_Static_Object* target)
{

    if (target->master_obj->master_type == RGE_MASTER_TYPE_COMBAT)          // asm 0x55ECCB (byte cmp 46h)
    {
        double base = TRIBE_Combat_Object::calc_volley_base_info();    // asm 0x55ECD3 (ecx = this)
        float divisor = (float)base;                                        // asm 0x55ECD8 fst m32 (rule (e))
        if (base > 0.0)                                                     // asm 0x55ECDC-0x55ECE7 (the UNROUNDED st0 gate)
            this->current_volley_fire_amount =                             // asm 0x55ECFA fstp m32 (the one store-round)
                this->current_volley_fire_amount
                - ((TRIBE_Combat_Object*)target)->calc_volley_base_info() / divisor;   // asm 0x55ECEB-0x55ECF0 (ecx = target; fdiv m32; fsubr = current - quotient; the cast carries the master_type gate as the runtime evidence)
    }
    RGE_Sprite* garrison = ((TRIBE_Master_Combat_Object*)this->master_obj)->garrison_sprite;              // asm 0x55ED03 (@+0x1C4 = 452)
    if (garrison != 0)                                                      // asm 0x55ED09
    {
        RGE_New_Object_List* list = this->objects;                         // asm 0x55ED0D (@+0x30)
        if (list != 0 && list->Number_of_objects == 1                       // asm 0x55ED15-0x55ED1C (cmp ebx,1)
            && ((TRIBE_Master_Combat_Object*)this->master_obj)->id != 319)                                // asm 0x55ED1E-0x55ED24 (word cmp 13Fh - the registry candidate)
            RGE_Active_Sprite_List__remove_sprite(this->sprite_list, garrison);   // asm 0x55ED2A (:564)
    }
    RGE_Static_Object::remove_obj(target);       // asm 0x55ED32 (UNOWNED -> the original)
    RGE_New_Object_List* after = this->objects;                            // asm 0x55ED37 (the LIVE re-read)
    if (after == 0 || after->Number_of_objects == 0)                        // asm 0x55ED3A-0x55ED43
        this->current_volley_fire_amount = ((TRIBE_Master_Combat_Object*)this->master_obj)->volley_fire_amount;   // asm 0x55ED48-0x55ED4E (@+0x1A4 = 420)
}

// The paid mechanical heal (the proc at 0x55E000 = the .lst proc "heal";
// the idb constant name is heal2 - the heal/heal2 alias, the recount entry).
// Ships (object_flags bit 1 = SHIP UNIT, the owner-supplied registry) and
// non-biological units pay for healing; the heal amount caps at the missing
// hp, the cost = healing / (2*master hp) via pay_obj_cost(ignore_pop = 1);
// the refusal = 2, the payment = the base heal with the CAPPED amount. The
// plain path uses the ORIGINAL healing (the arg slot never rewritten on
// that path). The healing local = the arg slot reused (the fst m32 stores,
// rule (e)); the cap compares the UNROUNDED v5 (the literal > MATCH row:
// NaN skips the cap in both). asm 0x55E000-0x55E0A9; retn 4.
unsigned __int8 TRIBE_Combat_Object::heal2(float healing)
{

    if ((((TRIBE_Master_Combat_Object*)this->master_obj)->object_flags & 2) == 0                          // asm 0x55E007-0x55E00E (byte @+0xAC; jz -> the plain path)
        || gbg_isBiological())                           // asm 0x55E018-0x55E01D (slot 24 = +0x60; jnz -> the plain path)
        return RGE_Static_Object::heal2(healing); // asm 0x55E0A2 (HOOKED -> routes)
    double hp_m = (double)((TRIBE_Master_Combat_Object*)this->master_obj)->hp;                            // asm 0x55E031 fild (i16 @+0x32)
    double v5 = hp_m * healing / ((TRIBE_Master_Combat_Object*)this->master_obj)->build_pts_required;     // asm 0x55E037-0x55E03F (fld st; fmul; fidiv the i32 @+0x18E = 398)
    healing = (float)v5;                                                    // asm 0x55E043 fst m32 (rule (e))
    if (v5 + this->hp > hp_m)                                              // asm 0x55E047-0x55E051 (fadd; fcomp st(1) vs the hp_m copy; test ah,41h; jnz skips)
        healing = (float)(hp_m - this->hp);                                // asm 0x55E053-0x55E056 (fsub; fstp m32)
    float modifier = (float)(healing / (double)(2 * ((TRIBE_Master_Combat_Object*)this->master_obj)->hp));   // asm 0x55E05E-0x55E076 (add edx,edx; fild; fdivr m32 - the dividend from memory; fstp)
    if (TRIBE_Player__pay_obj_cost(this->owner,                            // asm 0x55E07A (:5217; the char return)
        ((TRIBE_Master_Combat_Object*)this->master_obj)->id, modifier, 1) == 0)                           // asm 0x55E07F-0x55E081 (ignore_pop = 1)
        return 2;                                                           // asm 0x55E094
    return RGE_Static_Object::heal2(healing);     // asm 0x55E08A (HOOKED -> routes; the CAPPED healing)
}

// The production-status query. The switch partition = the raw tables
// (byte_55F330 24 entries: 0,1,5x19,2,3,4; off_55F318 6 rows; the index =
// work_type - 102 per add eax,0FFFFFF9Ah): 102 Make-unit / 103 Make-tech /
// 123 Housing / 124-125 Unpack, else 0. The name/name_size params are
// never read (the get_info name args = 0/0 - faithful). The switch-table
// byte comparison owed at the /Fa gate (the 24-byte DB + the 6 DD rows).
// asm 0x55F260-0x55F313; retn 14h = 5 stack args.
int TRIBE_Combat_Object::work_status(__int16* work_type, __int16* work_target, __int16* progress, char* name, __int16 name_size)
{

    *work_target = -1;                                                      // asm 0x55F26A (word 0FFFFh)
    *progress = 0;                                                          // asm 0x55F26F
    TRIBE_Action_Make_Obj* action =                                         // asm 0x55F27A (:78; actions @+0x13C)
        (TRIBE_Action_Make_Obj*)RGE_Action_List__get_action(this->actions);
    if (action != 0)
        *work_type = action->action_type;                                   // asm 0x55F289 (word @+4)
    else
        *work_type = 0;                                                     // asm 0x55F296
    switch (*work_type)                                                     // asm 0x55F29B-0x55F2A4 (movsx; sub 102; cmp 17h; the byte table)
    {
        case RGE_ACTION_TYPE_MAKE_UNIT:                                     // 102 'f' - Make unit
            TRIBE_Action_Make_Obj__get_info(action, work_target, progress, 0, 0);   // asm 0x55F2BB (:4205)
            return 1;
        case RGE_ACTION_TYPE_MAKE_TECH:                                     // 103 'g' - Make tech
            TRIBE_Action_Make_Tech__get_info((TRIBE_Action_Make_Tech*)action, work_target, progress, 0, 0);   // asm 0x55F2D0 (:4265)
            return 1;
        case RGE_ACTION_TYPE_HOUSING:                                       // 123 '{' - Housing
            TRIBE_Action_Housing__get_info((TRIBE_Action_Housing*)action, progress);   // asm 0x55F2E0 (:4181)
            return 1;
        case RGE_ACTION_TYPE_PACK:                                          // 124 '|' - Pack (owner-supplied)
        case RGE_ACTION_TYPE_UNPACK:                                        // 125 '}' - Unpack
            TRIBE_Action_Unpack__get_info((TRIBE_Action_Unpack*)action, progress);     // asm 0x55F2F0/0x55F300 (:4287)
            return 1;
        default:
            return 0;                                                       // asm loc_55F30F
    }
}

// The paid OTHER-unit heal: ships and the 12 mechanical groups (53/43/62/
// 48/63/64/59/32/35/34/36/33 - the object_group registry's mechanical set)
// pay via the payor's account; biologicals and the rest heal free. The
// first_call param is never read (faithful - kept for the ABI). retn 0Ch.
// asm 0x55E0B0-0x55E17F.
unsigned __int8 TRIBE_Combat_Object::heal_other(float healing, RGE_Player* payor, int first_call)
{

    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                 // asm 0x55E0B4
    short grp = master->object_group;                                       // asm 0x55E0C0 (word @+0x1E)
    if ((master->object_flags & 2) != 0                                     // asm 0x55E0B7-0x55E0BE (SHIP UNIT - the paid path)
        || grp == 53 || grp == 43 || grp == 62 || grp == 48                 // asm 0x55E0C4-0x55E10A (the 12-jz chain = the OR form; the mechanical set)
        || grp == 63 || grp == 64 || grp == 59 || grp == 32
        || grp == 35 || grp == 34 || grp == 36 || grp == 33)
    {
        double hp_m = (double)master->hp;                                   // asm 0x55E125 fild
        if (healing + this->hp > hp_m)                                     // asm 0x55E12D-0x55E137 (the literal > MATCH row)
            healing = (float)(hp_m - this->hp);                            // asm 0x55E139-0x55E13C
        float modifier = (float)(healing / (double)(2 * master->hp));       // asm 0x55E144-0x55E15D (fdivr m32 - the dividend from memory)
        if (TRIBE_Player__pay_obj_cost((TRIBE_Player*)payor,                // asm 0x55E161 (the C2 dual-naming cast)
            master->id, modifier, 1) == 0)                                  // asm 0x55E166-0x55E168
            return 2;                                                       // asm 0x55E17B
        return RGE_Static_Object::heal2(healing); // asm 0x55E171 (HOOKED -> routes)
    }
    return RGE_Static_Object::heal2(healing);     // asm 0x55E113 (the FREE heal)
}

// The cannon move override: only Cannons (36) and Undeployed Cannons (34)
// divert; an in-progress Pack/Unpack action (124/125) blocks the reorder
// (return 0); the Cannon packs (the Pack action via set_only_action, slot
// 231 = +0x39C, return 0); THE UNDEPLOYED CANNON (34) FALLS THROUGH TO THE
// BASE moveTo3 (asm 0x55FD05 jnz loc_55FD5F - the group != 36 check after
// the gate; the TC3-era missing fall-through desync, restored; moveTo3
// C1-OWNED -> routes). The SEH allocation-unwind chunk 0x644C60 (the Pack
// alloc, 0x48 = 72 = sizeof(TRIBE_Action_Pack), the walk
// idb_types.h:20205-20227). asm 0x55FCA0-0x55FD7F; retn 8.
int TRIBE_Combat_Object::moveTo3(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        short grp = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                        // asm 0x55FCBB (word @+0x1E)
        if (grp != 36 && grp != 34)                                         // asm 0x55FCBF-0x55FCC9 (36 Cannon; 34 Undeployed Cannon)
        {
            result = RGE_Combat_Object::moveTo3(targetID, unconditional);   // asm 0x55FD6B (HOOKED -> routes)
        }
        else
        {
            RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55FCD5 (:78)
            if (current != 0
                && (current->action_type == RGE_ACTION_TYPE_UNPACK          // 125 '}' - asm 0x55FCE2 cmp 7Dh
                    || current->action_type == RGE_ACTION_TYPE_PACK))       // 124 '|' - Pack (owner-supplied) - asm 0x55FCE8 cmp 7Ch
            {
                result = 0;                                                 // asm loc_55FCEE
            }
            else if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 36)                         // asm 0x55FD05 (the Cannon-only pack; word cmp; jnz -> the base - THE GROUP-34 FALL-THROUGH)
            {
                result = 0;                                                         // asm loc_55FD4B (0 on every pack path)
                node = operator_new_internal(sizeof(TRIBE_Action_Pack));            // asm 0x55FD0E (push 48h; the walk = 72)
                RGE_Action* action = 0;
                if (node != 0)
                    action = (RGE_Action*)TRIBE_Action_Pack__TRIBE_Action_Pack2(    // asm 0x55FD2B (:4225 -> 0x0056F7C0; uID = -1)
                        (TRIBE_Action_Pack*)node, (RGE_Action_Object*)this, -1);
                if (action != 0)                                                    // asm 0x55FD34-0x55FD3E
                    set_only_action(action);                   // asm 0x55FD45 (slot 231 = +0x39C)
            }
            else
            {
                result = RGE_Combat_Object::moveTo3(targetID, unconditional);   // asm 0x55FD05 jnz -> loc_55FD5F (the Undeployed Cannon 34 falls to the base moveTo3)
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644C60
    {
    }
    return result;                                                          // asm retn 8 on every path
}

// The copy: the volley bookkeeping rides it (current += source.volley -
// own.volley - the .c's *(float*)&source[2].master_type render = the
// base-pointer artifact @420); the Pummel (35) own-master teardown (the
// transform twin) arms the post-copy rebuild; the garrison-sprite swap
// (remove this master's, add the source's, order 90 - the original's
// master_obj store-pair written faithfully, restored before any read);
// the base Combat copy_obj (C2-OWNED -> routes); the rebuild: the saved
// own master's id clones onto the restored/built master (the WORD id
// copy @+0x18). make_new_master = the master vtbl slot 13 = +0x34.
// asm 0x55AC40-0x55AD2D; retn 4.
void TRIBE_Combat_Object::copy_obj(RGE_Master_Static_Object* source)
{

    TRIBE_Master_Combat_Object* source_c = (TRIBE_Master_Combat_Object*)source;   // the extension-field downcast (garrison_sprite/volley_fire_amount @452/420 - the ladder prefix)
    int pummel_reset = 0;                                                   // asm 0x55AC4A (ebp)
    TRIBE_Master_Combat_Object* own = (TRIBE_Master_Combat_Object*)this->master_obj;                    // asm 0x55AC4C
    this->current_volley_fire_amount =                                     // asm 0x55AC61 fstp m32
        (float)((double)source_c->volley_fire_amount                        // asm 0x55AC4F fld [edi+1A4h]
            - (double)own->volley_fire_amount                               // asm 0x55AC55 fsub
            + (double)this->current_volley_fire_amount);                   // asm 0x55AC5B fadd
    if (own->object_group == 35 && this->own_master != 0)                  // asm 0x55AC67-0x55AC76 (35 = Pummel; word cmp)
    {
        TRIBE_Master_Combat_Object* fresh =                                 // asm 0x55AC7B-0x55AC84
            (TRIBE_Master_Combat_Object*)this->owner->master_objects[own->id];   // asm 0x55AC7F-0x55AC82 (id word @+0x18; master_objects @+0x74)
        this->own_master = 0;                                              // asm 0x55AC87
        this->master_obj = (RGE_Master_Static_Object*)fresh;
        if (own != 0)                                                       // asm 0x55AC91 (the saved test flags)
            own->vfptr->__vecDelDtor(own, 1);                               // asm 0x55AC95-0x55AC97 (slot 5 = +0x14)
        pummel_reset = 1;                                                   // asm 0x55AC9A
    }
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->garrison_sprite != 0)                            // asm 0x55ACA2-0x55ACAA (@+0x1C4 = 452)
    {
        RGE_New_Object_List* list = this->objects;                         // asm 0x55ACAC
        if (list != 0 && list->Number_of_objects > 0)                       // asm 0x55ACB3-0x55ACB8 (the signed > 0)
        {
            RGE_Active_Sprite_List__remove_sprite(this->sprite_list,       // asm 0x55ACBE
                ((TRIBE_Master_Combat_Object*)this->master_obj)->garrison_sprite);                        // asm 0x55ACBD
            TRIBE_Master_Combat_Object* saved = (TRIBE_Master_Combat_Object*)this->master_obj;          // asm 0x55ACC3
            this->master_obj = (RGE_Master_Static_Object*)source_c;
            RGE_Active_Sprite_List__add_sprite(this->sprite_list,          // asm 0x55ACDB (:563)
                source_c->garrison_sprite,                                  // asm 0x55ACCB ([edi+1C4h] - the .c's source[2].sprite2 render = the artifact)
                90, 0, 0, 0);                                               // asm 0x55ACD1-0x55ACD7 (order 5Ah = 90; x/y/facet = 0)
            this->master_obj = (RGE_Master_Static_Object*)saved;
        }
    }
    RGE_Combat_Object::copy_obj(source);         // asm 0x55ACE6 (HOOKED -> routes)
    if (pummel_reset != 0)                                                  // asm 0x55ACED
    {
        unsigned __int8 own_flag = this->own_master;                       // asm 0x55ACEF
        TRIBE_Master_Combat_Object* saved = (TRIBE_Master_Combat_Object*)this->master_obj;              // asm 0x55ACF5
        this->master_obj = (RGE_Master_Static_Object*)source_c;
        if (own_flag != 0)                                                  // asm 0x55ACFA-0x55ACFD
        {
            ((TRIBE_Master_Combat_Object*)this->master_obj)->id = saved->id;                              // asm 0x55AD17-0x55AD1E (the WORD id clone @+0x18)
            return;                                                         // asm 0x55AD23
        }
        TRIBE_Master_Combat_Object* built =                                 // asm 0x55AD01-0x55AD03
            (TRIBE_Master_Combat_Object*)source->vfptr->make_new_master(source);   // asm 0x55AD03 (slot 13 = +0x34)
        if (built != 0)                                                     // asm 0x55AD06-0x55AD08
        {
            this->master_obj = (RGE_Master_Static_Object*)built;
            this->own_master = 1;                                          // asm 0x55AD0D
            ((TRIBE_Master_Combat_Object*)this->master_obj)->id = saved->id;                              // asm 0x55AD14-0x55AD1E (LABEL_14)
            return;
        }
        this->master_obj = (RGE_Master_Static_Object*)saved;
    }
}

// ===================================================================
// BATCH TC4 - the TRIBE_Combat_Object mid tier II (5 hooks).
// All single-pass (the measured table: max 323 B in this tier).
// ===================================================================

// The cannon move override - the moveTo2 twin with the full 7-arg float
// form. Only Cannons (36) and Undeployed Cannons (34) divert; the
// Pack/Unpack in-progress gate (124/125) returns 0; the Cannon-only pack
// (Pack2 uID = -1, set_only_action slot 231) returns 0; THE UNDEPLOYED
// CANNON (34) FALLS THROUGH TO THE BASE (asm 0x55FDF5 jnz loc_55FE4F -
// the group != 36 check after the gate; the TC4-era missing fall-through
// desync, restored); the non-cannon groups fall to the base Combat
// moveTo (the QUALIFIED member call - the asm's direct call, the
// internal-call fidelity rule; the shipped Combat member routes). The SEH
// allocation-unwind chunk 0x644C80. asm 0x55FD90-0x55FE83; retn 18h.
int TRIBE_Combat_Object::moveTo(float x, float y, float z, float minRange, int unconditional, int walk)
{

    void* node = 0;
    int result = 0;
    __try
    {
        short grp = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                        // asm 0x55FDAB (word @+0x1E)
        if (grp != 36 && grp != 34)                                         // asm 0x55FDAF-0x55FDB9 (36 Cannon; 34 Undeployed Cannon)
        {
            result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::moveTo(x, y, z, minRange, unconditional, walk);   // asm 0x55FE6F (the qualified member - HOOKED -> routes)
        }
        else
        {
            RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55FDC5 (:78)
            if (current != 0
                && (current->action_type == RGE_ACTION_TYPE_UNPACK          // 125 '}' - asm 0x55FDD2 cmp 7Dh
                    || current->action_type == RGE_ACTION_TYPE_PACK))       // 124 '|' - asm 0x55FDD8 cmp 7Ch
            {
                result = 0;                                                 // asm loc_55FDDE
            }
            else if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 36)                         // asm 0x55FDF5 (the Cannon-only pack; word cmp; jnz -> the base - THE GROUP-34 FALL-THROUGH)
            {
                result = 0;                                                         // asm loc_55FE3B (0 on every pack path)
                node = operator_new_internal(sizeof(TRIBE_Action_Pack));            // asm 0x55FDFE (push 48h; sizeof walked = 72 exact)
                RGE_Action* action = 0;
                if (node != 0)
                    action = (RGE_Action*)TRIBE_Action_Pack__TRIBE_Action_Pack2(    // asm 0x55FE1B (:4225 -> 0x0056F7C0; uID = -1)
                        (TRIBE_Action_Pack*)node, (RGE_Action_Object*)this, -1);
                if (action != 0)                                                    // asm 0x55FE24-0x55FE2E
                    set_only_action(action);                   // asm 0x55FE35 (slot 231 = +0x39C)
            }
            else
            {
                result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::moveTo(x, y, z, minRange, unconditional, walk);   // asm 0x55FDF5 jnz -> loc_55FE4F (the Undeployed Cannon 34 falls to the base)
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644C80
    {
    }
    return result;                                                          // asm retn 18h on every path
}

// The town-bell snapshot. flag == 0 (or the first arm while the flag is
// clear) snaps the alarm target: the unit's get_target_obj (the runtime
// slot 82 = +0x148, idb_types.h:16584 line-arith 16584-16502 = 82), else
// the unitAI findOrderTarget -> RGE_Game_World__object chain (the
// TRIBE_World family cast); the miss stores the unit's OWN position with
// the id = -1. The id2 = the current action's get_target_obj2 (the action
// vtbl slot 21 = +0x54) -> its id. The type = the action-type
// Gather(5)/Hunt(110) switch reading the derived-action extension dword
// @+0x40 (the .c's v14[1].vfptr render - the polymorphic subclass offset:
// the Gather targetType / the Hunt equivalent). The currentAction last.
// The flag != 0 path: the level upgrades only (flag > current, the u8
// compare) and returns 0. The ARG (not 0) stores into town_bell_flag on
// the snapshot path. asm 0x55F830-0x55F954; retn 4.
unsigned __int8 TRIBE_Combat_Object::save_alarm_info(unsigned __int8 flag)
{

    unsigned __int8 current = this->town_bell_flag;                        // asm 0x55F833 (byte @+0x191)
    if (current != 0)                                                       // asm 0x55F839-0x55F83B
    {
        if (flag > current)                                                 // asm 0x55F83D-0x55F843 (cmp cl,al; jbe skips)
            this->town_bell_flag = flag;                                   // asm 0x55F845
        return 0;                                                           // asm 0x55F84B-0x55F84E
    }
    this->town_bell_flag = flag;                                           // asm 0x55F855-0x55F859 (the ARG stores)
    RGE_Static_Object* target = (RGE_Static_Object*)get_target_obj();   // asm 0x55F85F (slot 82; the idb->class result cast)
    if (target == 0)                                                        // asm 0x55F865-0x55F867
    {
        if (RGE_Static_Object::unitAI() != 0)      // asm 0x55F86B-0x55F872
        {
            UnitAIModule* ai = RGE_Static_Object::unitAI();   // asm 0x55F876 (the second call)
            int order_id = UnitAIModule__findOrderTarget(ai);               // asm 0x55F87D (:536)
            target = (RGE_Static_Object*)RGE_Game_World__object((RGE_Game_World*)this->owner->world, order_id);   // asm 0x55F88C (:6086; the TRIBE_World family cast + the idb->class result cast)
        }
    }
    if (target != 0)                                                        // asm 0x55F891-0x55F893 (jnz)
    {
        this->town_bell_target_id = target->id;                            // asm 0x55F8B3-0x55F8B6 (id @+0x10; @+0x194)
        this->town_bell_target_x = target->world_x;                        // asm 0x55F8BC-0x55F8BF (@+0x48; @+0x1A4)
        this->town_bell_target_y = target->world_y;                        // asm 0x55F8C5-0x55F8C8 (@+0x4C; @+0x1A8)
    }
    else
    {
        this->town_bell_target_id = -1;                                    // asm 0x55F89B
        this->town_bell_target_x = this->world_x;                         // asm 0x55F895-0x55F8A5 (@+0x48)
        this->town_bell_target_y = this->world_y;                         // asm 0x55F898-0x55F8AB (@+0x4C)
    }
    RGE_Action* action = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55F8D4 (:78)
    RGE_Static_Object* target2 = 0;
    if (action != 0)                                                        // asm 0x55F8DB
        target2 = (RGE_Static_Object*)action->vfptr->get_target_obj2(action);   // asm 0x55F8E1 (the action vtbl slot 21 = +0x54; the idb->class result cast)
    if (target2 != 0)                                                       // asm 0x55F8E4-0x55F8E6
        this->town_bell_target_id2 = target2->id;                          // asm 0x55F8F4-0x55F8F7 (@+0x10; @+0x1A0)
    else
        this->town_bell_target_id2 = -1;                                   // asm 0x55F8E8
    action = (RGE_Action*)RGE_Action_List__get_action(this->actions);      // asm 0x55F904 (the SECOND get_action - faithful)
    int bell_type = -1;                                                     // asm 0x55F933 (or edi,-1)
    if (action != 0)                                                        // asm 0x55F90B-0x55F90D
    {
        if (action->vfptr->type(action) == RGE_ACTION_TYPE_GATHER)          // asm 0x55F913-0x55F91A (slot 6 = +0x18; cmp ax,5)
            bell_type = ((RGE_Action_Gather*)action)->targetType;           // asm 0x55F91C ([edi+40h] - the Gather targetType @+0x40, idb_types.h:28775)
        else if (action->vfptr->type(action) == RGE_ACTION_TYPE_HUNT)       // asm 0x55F925-0x55F92C (slot 6; cmp ax,6Eh = 110)
            bell_type = ((TRIBE_Action_Hunt*)action)->targetType;           // asm 0x55F92E ([edi+40h] - the Hunt targetType @+0x40, idb_types.h:34221)
    }
    this->town_bell_target_type = bell_type;                               // asm 0x55F938 (@+0x198)
    UnitAIModule* ai = RGE_Static_Object::unitAI();// asm 0x55F93E
    this->town_bell_action = UnitAIModule__currentAction(ai);              // asm 0x55F945 (:5586; @+0x19C)
    return 1;                                                               // asm 0x55F951
}

// The cliff-height comparator for the volley arc. The map bounds (width/
// height @+8/+0xC), the tile walk (count @+0xD, list @+0x14, the 32-byte
// stride), the group-22 Cliff scan with the LastCliffObject exemption.
// The -1.0f angle sentinel (the raw-bit compare - the Explore precedent,
// value-identical universally); the atan2 chain widens before the
// subtracts (rule (j); the fpatan order = atan2(dy, dx)); the negative
// wrap = X87_LT_NAN (the {<, NaN} fall -> +2pi via const_f_2pi; the fst
// m32 store-round BEFORE the compare - the stored copy feeds every later
// compare reload). The facet tables flt_6924E8 (two min/max pairs per
// facet, the 32-byte stride, the facet-25 split): the gate order = the
// min1 LT_NAN -> pair 2, the max1 LE_NAN -> INC, the min2 LT_NAN -> DEC,
// the max2 LE_NAN -> INC (the {>} -> DEC). asm 0x55D8D0-0x55DA05;
// retn 2Ch = 12 stack args.
static float const* const tribe_facet_angle_pairs = (float const*)0x006924E8;   // the .c's flt_6924E8 render (the .rdata table)

int TRIBE_Combat_Object::higher_check_for_cliff(RGE_Static_Object* target, int XTileInt, int YTileInt, float StartX, float StartY, float DestX, float DestY, RGE_Map* Map, RGE_Static_Object* LastCliffObject, float* AngleToTarget, int* HigherCalc)
{

    if (YTileInt < 0)                                                       // asm 0x55D8D8-0x55D8DE (test esi,esi; jl)
        return 0;                                                           // asm loc_55D9FF
    if (YTileInt >= Map->map_height)                                        // asm 0x55D8E4-0x55D8EB (cmp [eax+0Ch])
        return 0;
    if (XTileInt < 0)                                                       // asm 0x55D8F1-0x55D8F7
        return 0;
    if (XTileInt >= Map->map_width)                                         // asm 0x55D8FD-0x55D900 (cmp [eax+8])
        return 0;
    RGE_Tile* tile = &Map->map_row_offset[YTileInt][XTileInt];              // asm 0x55D906-0x55D914 (map_row_offset @+0xBF18; shl 5)
    int count = tile->TileObject_Count;                                     // asm 0x55D918 (byte @+0xD)
    if (count <= 0)                                                         // asm 0x55D91D-0x55D91F (jle)
        return 0;
    RGE_Static_Object* cliff = 0;
    for (int i = 0; i < count; ++i)                                         // asm 0x55D92C-0x55D948 (the indexed walk - the original's eax+=4 form)
    {
        RGE_Static_Object* unit = (RGE_Static_Object*)tile->Object_List[i]; // asm 0x55D92C (the idb->class result cast - the idb-typed Object_List element)
        if (unit->master_obj->object_group == 22 && unit != LastCliffObject)// asm 0x55D931-0x55D93A (22 = Cliff - the registry)
        {
            cliff = unit;                                                   // asm 0x55D93A jnz -> loc_55D94A
            break;
        }
    }
    if (cliff == 0)                                                         // asm 0x55D942-0x55D948 (the loop exhaustion -> loc_55D9FF)
        return 0;
    if (*AngleToTarget == -1.0f)                                            // asm 0x55D94E (the raw-bit sentinel)
    {
        double angle = atan2((double)target->world_y - (double)this->world_y,
                             (double)target->world_x - (double)this->world_x);   // asm 0x55D95E-0x55D96A (fpatan)
        *AngleToTarget = (float)angle;                                      // asm 0x55D972 fst m32 (rule (e) - st0 stays UNROUNDED)
        if (X87_LT_NAN(angle, 0.0))                                         // asm 0x55D96C-0x55D979 (fcom const_f_zero; test ah,1; jz -> the keep)
            *AngleToTarget = (float)(angle + 6.2831855f);                   // asm 0x55D97B-0x55D981 (fadd const_f_2pi; fstp m32)
    }
    int facet = cliff->facet;                                               // asm 0x55D989 (u8 @+0x45 - THE CLIFF's facet)
    int higher;
    if (facet >= 25)                                                        // asm 0x55D98C-0x55D98F (cmp 19h; jge -> pair 2)
    {
        higher = -1;                                                        // -> pair 2
    }
    else if (!X87_LT_NAN(*AngleToTarget, tribe_facet_angle_pairs[facet * 8]))          // asm 0x55D991-0x55D9A3 (the min1: {<, NaN} -> pair 2)
    {
        if (X87_LE_NAN(*AngleToTarget, tribe_facet_angle_pairs[facet * 8 + 1]))        // asm 0x55D9A5-0x55D9B2 (the max1: {<=, NaN} -> INC)
            higher = 1;                                                     // asm loc_55D9D5
        else
            higher = -1;                                                    // asm 0x55D9B4 (-> pair 2)
    }
    else
        higher = -1;
    if (higher < 0)                                                         // asm loc_55D9B4 (the 2-inbound join - the amendment A single-emission form)
    {
        if (X87_LT_NAN(*AngleToTarget, tribe_facet_angle_pairs[facet * 8 + 2]))        // asm 0x55D9B9-0x55D9C4 (the min2: {<, NaN} -> DEC)
            higher = 0;                                                     // asm loc_55D9EA
        else if (X87_LE_NAN(*AngleToTarget, tribe_facet_angle_pairs[facet * 8 + 3]))   // asm 0x55D9C6-0x55D9D3 (the max2: {<=, NaN} -> INC)
            higher = 1;                                                     // asm loc_55D9D5
        else
            higher = 0;                                                     // asm loc_55D9EA (the {>} -> DEC)
    }
    if (higher != 0)                                                        // asm loc_55D9D5 (inc)
        ++*HigherCalc;                                                      // asm 0x55D9DC-0x55D9DF
    else                                                                    // asm loc_55D9EA (dec)
        --*HigherCalc;                                                      // asm 0x55D9F1-0x55D9F4
    return 1;                                                               // asm 0x55D9E1/0x55D9F6
}

// The volley-damage calculator (double return, rule (h)) - the callee the
// TC2/TC3 volley arms live-cite. The accumulator = st0 from entry (0.0).
// The gates (speed > 0 / range > 1.0 - the literal > MATCH rows); the
// volley_missile_id @+0x1B8 validity vs master_object_num @+0x70; the
// three group switches (byte_55E9E0/E9F4/EA08 + the DD tables, the offset
// -49 per 0FFFFFFCFh, the 10-case range = groups 49-58) over the
// volley-capable set {49, 50, 55, 56, 58} -> the 2.5f constant
// (flt_6639CC - the dd rule); the weapon-sum loops (type 4/3 on the own
// master; type 3 or group 58 = ALL values on the volley master); the
// fiadd accumulator; / speed_of_attack. The switch #2's in-set
// re-dispatch into switch #3 collapses to the direct 2.5 (the same
// group + the same table = the same arm - the exhaustive case analysis).
// asm 0x55E8A0-0x55E9D6; bare retn.
static float const tribe_volley_constant = 2.5f;                            // asm 0x55E98D fld ds:flt_6639CC (the .rdata dd)

double TRIBE_Combat_Object::calc_volley_base_info()
{

    double result = 0.0;                                                    // asm 0x55E8A1 (the st0 accumulator)
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                 // asm 0x55E8AA
    int group = master->object_group;                                       // asm 0x55E8D3/0x55E904/0x55E970 (the switch key)
    if (master->speed_of_attack > 0.0f && master->weapon_range > 1.0f)      // asm 0x55E8AD-0x55E8D1 (the literal > MATCH rows)
    {
        if (master->volley_missile_id < 0                                   // asm 0x55E8F8-0x55E8FA (@+0x1B8 = 440)
            || master->volley_missile_id >= this->owner->master_object_num)// asm 0x55E8FF-0x55E902 (@+0x70 = 112)
        {
            switch (group)                                             // asm 0x55E970-0x55E984 (byte_55EA08/off_55EA00)
            {
                case 49: case 50: case 55: case 56: case 58:                // the object_group registry: 49 Grenadier Trooper / 50 Jedi / 55 AA Trooper / 56 Mounted Trooper / 58 Worker
                    return tribe_volley_constant;                           // asm loc_55E98B (fstp st; fld flt_6639CC)
                default:                                                    // asm loc_55E998 (the weapon-sum: type 4/3)
                    if (master->weapon_num > 0)                             // asm 0x55E99F-0x55E9A1 (movsx @+0x138 = 312)
                    {
                        for (int i = 0; i < master->weapon_num; ++i)        // asm 0x55E9AB-0x55E9CA
                            if (master->weapon[i].type == 4                 // asm 0x55E9AE (word cmp)
                                || master->weapon[i].type == 3)             // asm 0x55E9B4
                                result += master->weapon[i].value;          // asm 0x55E9BA-0x55E9C2 (fiadd the i16)
                    }
                    return result / master->speed_of_attack;                // asm 0x55E9CC fdiv [edi+150h]
            }
        }
        switch (group)                                                 // asm 0x55E90B-0x55E91B (byte_55E9F4/off_55E9EC)
        {
            case 49: case 50: case 55: case 56: case 58:                    // the volley-capable set (the .c's goto LABEL_15 re-dispatch)
                return tribe_volley_constant;                               // asm 0x55E970 -> loc_55E98B
            default:                                                        // asm loc_55E922 (the volley-master weapon loop: type 3 or group 58)
            {
                TRIBE_Master_Combat_Object* volley_master =                 // asm 0x55E920-0x55E925 (master_objects @+0x74)
                    (TRIBE_Master_Combat_Object*)this->owner->master_objects[master->volley_missile_id];
                if (volley_master->weapon != 0                              // asm 0x55E928-0x55E930 (@+0x13C = 316)
                    && volley_master->weapon_num > 0)                       // asm 0x55E936-0x55E93F (movsx @+0x138)
                {
                    for (int i = 0; i < volley_master->weapon_num; ++i)     // asm 0x55E947-0x55E963
                        if (volley_master->weapon[i].type == 3              // asm 0x55E947 (word cmp)
                            || group == 58)                                 // asm 0x55E94D-0x55E951 (cmp bp,3Ah - the Worker takes ALL values)
                            result += volley_master->weapon[i].value;       // asm 0x55E953-0x55E95B (fiadd)
                }
                return result / master->speed_of_attack;                    // asm 0x55E965 fdiv
            }
        }
    }
    switch (group)                                                     // asm 0x55E8D3-0x55E8EB (byte_55E9E0/off_55E9D8)
    {
        case 49: case 50: case 55: case 56: case 58:                        // the volley-capable set (the .c's goto LABEL_4)
        {
            if (master->volley_missile_id < 0
                || master->volley_missile_id >= this->owner->master_object_num)
            {
                switch (group)                                         // asm 0x55E970-0x55E984
                {
                    case 49: case 50: case 55: case 56: case 58:            // the volley-capable set
                        return tribe_volley_constant;
                    default:                                                // asm loc_55E998 (unreachable for the in-set groups)
                        break;
                }
                return result / master->speed_of_attack;                    // asm 0x55E9CC (the weapon-sum skipped: the in-set groups never reach the default loop)
            }
            switch (group)                                             // asm 0x55E90B-0x55E91B
            {
                case 49: case 50: case 55: case 56: case 58:                // the volley-capable set
                    return tribe_volley_constant;                           // asm 0x55E970 -> loc_55E98B
                default:                                                    // asm loc_55E922
                {
                    TRIBE_Master_Combat_Object* volley_master =             // asm 0x55E920-0x55E925
                        (TRIBE_Master_Combat_Object*)this->owner->master_objects[master->volley_missile_id];
                    if (volley_master->weapon != 0 && volley_master->weapon_num > 0)
                    {
                        for (int i = 0; i < volley_master->weapon_num; ++i)
                            if (volley_master->weapon[i].type == 3 || group == 58)
                                result += volley_master->weapon[i].value;
                    }
                    return result / master->speed_of_attack;                // asm 0x55E965
                }
            }
        }
        default:
            return result;                                                  // asm loc_55E9D2 (st0 = 0.0 - the gates failed and the group is not volley-capable)
    }
}

// The Jedi conversion order (the group-50 gate). The Convert-task scan over
// master->tasks (the indexed walk - the original's ecx+=4 form); the
// re-drive arm (get_task == the found task && action_work) refreshes the
// type; the create arm (delete_list + the list-vtbl create_task_action
// slot 2 = +0x8, the IR#3 6-arg form with the gather_flag = 0 +
// set_only_action slot 231); the UnitAI block: the CONVERT order/action
// pair (704/604), setCurrentOrder(saveLast = 1)/setCurrentAction/
// setCurrentTarget2 (the 5-arg form: id, group, x, y, z)/
// setTaskedByPlayer. asm 0x55E370-0x55E4B3; retn 4.
void TRIBE_Combat_Object::do_convert(RGE_Static_Object* obj)
{

    if (obj == 0 || obj == (RGE_Static_Object*)this)                       // asm 0x55E37A-0x55E384 (the raw-pointer compares)
        return;
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                 // asm 0x55E38A
    if (master->object_group != 50)                                         // asm 0x55E38D-0x55E392 (word cmp 32h = 50 Jedi)
        return;
    RGE_Task_List* tasks = master->tasks;                                   // asm 0x55E398 (@+0x104 = 260)
    if (tasks == 0)                                                         // asm 0x55E39E-0x55E3A0
        return;
    RGE_Task* convert_task = 0;                                             // asm 0x55E3AA (esi)
    int count = tasks->list_num;                                            // asm 0x55E3A6 (i16 @+8)
    if (count > 0)                                                          // asm 0x55E3AE-0x55E3B0
    {
        for (int i = 0; i < count; ++i)                                     // asm 0x55E3B5-0x55E3CA (the indexed walk - the original's ecx+=4 form)
        {
            convert_task = tasks->list[i];                                  // asm 0x55E3B5 (the list @+4)
            if (convert_task != 0                                           // asm 0x55E3B7
                && convert_task->action_type == RGE_ACTION_TYPE_CONVERT)    // asm 0x55E3BB-0x55E3C0 (word @+6; cmp 68h = 104)
                break;                                                      // asm 0x55E3C0 (jz -> the KEEP)
            convert_task = 0;                                               // asm 0x55E3C2 (the reset)
        }
    }
    RGE_Task* current = RGE_Action_List__get_task(this->actions);          // asm 0x55E3D2 (:80)
    short new_type = 0;                                                     // asm 0x55E457 (ebp)
    if (current != 0 && current == convert_task                             // asm 0x55E3D9-0x55E3DD
        && RGE_Action_List__action_work(this->actions, obj,                // asm 0x55E3F2 (:77)
            obj->world_x, obj->world_y, obj->world_z) != 0)                 // asm 0x55E3DF-0x55E3F0 (the raw-dword x/y/z pushes)
    {
        RGE_Action* action = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55E401
        new_type = (short)action->vfptr->type(action);                      // asm 0x55E40A (slot 6 = +0x18)
    }
    else if (convert_task != 0)                                             // asm 0x55E411-0x55E413
    {
        RGE_Action_List__delete_list(this->actions);                       // asm 0x55E41B (:62)
        RGE_Action* action = this->actions->vfptr->create_task_action(     // asm 0x55E438 (the list vtbl slot 2 = +0x8; the IR#3 form)
            this->actions, convert_task, (RGE_Static_Object*)obj,      // asm 0x55E429-0x55E437 (the class->idb arg cast)
            obj->world_x, obj->world_y, obj->world_z,
            0);                                                             // asm 0x55E429 (the gather_flag = 0)
        if (action != 0)                                                    // asm 0x55E43D-0x55E43F
        {
            new_type = (short)action->vfptr->type(action);                  // asm 0x55E445 (slot 6)
            set_only_action(action);                   // asm 0x55E44F (slot 231 = +0x39C)
        }
    }
    UnitAIModule* ai = this->unitAIValue;                                  // asm 0x55E459 (@+0x7C = 124)
    if (ai == 0)                                                            // asm 0x55E45C-0x55E45E
        return;
    int order = -1;                                                         // asm 0x55E460
    int act = -1;                                                           // asm 0x55E463
    if (new_type == RGE_ACTION_TYPE_CONVERT)                                // asm 0x55E466-0x55E46A (cmp bp,68h)
    {
        act = RGE_UNITAI_ACTION_CONVERT;                                    // asm 0x55E46C (604 = 25Ch)
        order = RGE_UNITAI_ORDER_CONVERT;                                   // asm 0x55E471 (704 = 2C0h)
    }
    UnitAIModule__setCurrentOrder(ai, order, 1);                            // asm 0x55E476-0x55E479 (:449; saveLast = 1)
    UnitAIModule__setCurrentAction(ai, act);                                // asm 0x55E47E-0x55E482 (:450)
    UnitAIModule__setCurrentTarget2(ai,                                     // asm 0x55E4A2 (:503; the 5-arg form)
        obj->id, obj->master_obj->object_group,                             // asm 0x55E491-0x55E49D (id @+0x10; the movsx group @+0x1E)
        obj->world_x, obj->world_y, obj->world_z);                          // asm 0x55E487-0x55E490
    UnitAIModule__setTaskedByPlayer(ai);                                    // asm 0x55E4AA (:508)
}

// ===================================================================
// BATCH TC5 - the TRIBE_Combat_Object mid tier III (8 hooks).
// All single-pass (the measured table: max 406 B in this tier).
// ===================================================================

// The Capture special (the armed-worker order). The task scan gates
// cmd_action == 2 && task action_type == 135 (CAPTURE) && the task's own
// object_group == 58 (the Worker-typed capture task, @+8); the null-task
// check leads the .c form (the asm defers it past the field reads - the
// task-list invariant: the live entries are never null). The re-drive/
// create arms + the -1/-1 UnitAI block (the do_convert twin without the
// order/action pair). The two DEAD type() virtual calls = the original's
// real instructions, the results discarded - written faithfully.
// asm 0x55E4C0-0x55E61A; retn 8.
void TRIBE_Combat_Object::do_special(RGE_Static_Object* obj, unsigned __int8 cmd_action)
{

    if (obj == (RGE_Static_Object*)this)                                   // asm 0x55E4CB-0x55E4CD (the raw-pointer compare)
        return;
    RGE_Task_List* tasks = ((RGE_Master_Action_Object*)this->master_obj)->tasks;                        // asm 0x55E4D3-0x55E4D8 (@+0x104 = 260)
    int count = tasks->list_num;                                            // asm 0x55E4DE (i16 @+8)
    if (count <= 0)                                                         // asm 0x55E4E2-0x55E4E8
        return;
    int cmd = cmd_action;                                                   // asm 0x55E4F5 (and ebp,0FFh)
    RGE_Task* capture_task = 0;                                             // asm 0x55E4D6 (ebx)
    for (int i = 0; i < count; ++i)                                         // asm 0x55E4FF-0x55E52B (the indexed walk - the original's edx+=4 form)
    {
        RGE_Task* task = tasks->list[i];
        if (task != 0                                                       // asm 0x55E517 (the deferred test - the invariant)
            && cmd == 2                                                     // asm 0x55E501-0x55E506 (sub ecx,2)
            && task->action_type == RGE_ACTION_TYPE_CAPTURE                 // asm 0x55E508 (word @+6; cmp 87h = 135)
            && task->object_group == 58)                                    // asm 0x55E510 (word @+8; cmp 3Ah = Worker)
        {
            capture_task = task;                                            // asm 0x55E519
            break;                                                          // asm 0x55E51B jnz -> loc_55E535
        }
    }
    if (capture_task == 0)                                                  // asm 0x55E52D-0x55E532 (the exhaustion -> the bare return)
        return;
    RGE_Task* selected = capture_task;                                      // asm 0x55E55F
    if (cmd != 2)                                                           // asm 0x55E53F-0x55E541 (jnz -> get_task)
        selected = (RGE_Task*)RGE_Action_List__get_task(this->actions);    // asm 0x55E563 (:80)
    else
    {
        RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55E543 (:78)
        if (current != 0                                                    // asm 0x55E548-0x55E54A
            && current->action_type == RGE_ACTION_TYPE_CAPTURE)             // asm 0x55E557-0x55E55D (word @+4)
            selected = capture_task;                                        // asm 0x55E55F
    }
    if (selected != 0 && capture_task == selected                           // asm 0x55E568-0x55E56E (cmp ebp,eax)
        && RGE_Action_List__action_work(this->actions, obj,                // asm 0x55E583 (:77)
            obj->world_x, obj->world_y, obj->world_z) != 0)                 // asm 0x55E570-0x55E582
    {
        RGE_Action* action = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55E592
        action->vfptr->type(action);                                        // asm 0x55E59B (slot 6 = +0x18 - the DEAD call, the result discarded - faithful)
    }
    else
    {
        RGE_Action* action = this->actions->vfptr->create_task_action(     // asm 0x55E5B8 (the list vtbl slot 2 = +0x8; the IR#3 form)
            this->actions, capture_task, (RGE_Static_Object*)obj,      // asm 0x55E5A9-0x55E5B7 (the class->idb arg cast)
            obj->world_x, obj->world_y, obj->world_z,
            0);                                                             // asm 0x55E5A9 (the gather_flag = 0)
        if (action != 0)                                                    // asm 0x55E5BD-0x55E5BF
        {
            action->vfptr->type(action);                                    // asm 0x55E5C5 (the DEAD call - faithful)
            set_only_action(action);                   // asm 0x55E5CD (slot 231 = +0x39C)
        }
    }
    UnitAIModule* ai = this->unitAIValue;                                  // asm 0x55E5D3 (@+0x7C)
    if (ai == 0)                                                            // asm 0x55E5D6-0x55E5D8
        return;
    UnitAIModule__setCurrentOrder(ai, -1, 1);                               // asm 0x55E5DA-0x55E5DE (:449; saveLast = 1)
    UnitAIModule__setCurrentAction(ai, -1);                                 // asm 0x55E5E3-0x55E5E8 (:450)
    UnitAIModule__setCurrentTarget2(ai,                                     // asm 0x55E608 (:503; the 5-arg form)
        obj->id, obj->master_obj->object_group,                             // asm 0x55E5FF (id @+0x10; the movsx group @+0x1E)
        obj->world_x, obj->world_y, obj->world_z);                          // asm 0x55E5ED-0x55E604
    UnitAIModule__setTaskedByPlayer(ai);                                    // asm 0x55E610 (:508)
}

// ===================================================================
// BATCH TC5b - the mission-builder family (convert/build/trade/
// shepherd/hunt - the shared already-check -> re-target -> ctor
// skeleton; the per-function deltas per the decode records).
// ===================================================================

// The Convert order. The already-check (the target matches && the type ==
// 104 -> return 1); the re-target arm (the current convert action -> work
// slot 13); the create arm (getTask slot 233 -> Convert2, alloc 0x60 =
// 96 = sizeof walked -> delete_list + set_only_action). The SEH chunk
// 0x644A70. asm 0x55CBA0-0x55CD26; retn 8.
int TRIBE_Combat_Object::convert(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55CBC8 (:6086; the family cast + the idb->class result cast)
            (RGE_Game_World*)this->owner->world, targetID);
        if (target == 0)                                                    // asm 0x55CBCF-0x55CBD1
            result = 0;                                                     // asm 0x55CBE4 (retn 8)
        else
        {
            int matched = 0;
            if (unconditional == 0                                          // asm 0x55CBEB-0x55CBED
                && RGE_Action_List__have_action(this->actions) == 1)       // asm 0x55CBF5-0x55CBFC (:76; cmp al,1)
            {
                RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CC04
                if (current->vfptr->get_target_obj(current) == (RGE_Static_Object*)target   // asm 0x55CC0D (slot 20 = +0x50; the class->idb compare cast)
                    && current->vfptr->type(current) == RGE_ACTION_TYPE_CONVERT)   // asm 0x55CC23-0x55CC2A (slot 6; cmp ax,68h)
                    matched = 1;
            }
            if (matched != 0)
                result = 1;                                                 // asm loc_55CD10 (the already-active)
            else
            {
                int have_convert = 0;                                       // asm 0x55CC30-0x55CC55 (the block's own re-test)
                RGE_Action* current = 0;
                if (RGE_Action_List__have_action(this->actions) == 1)      // asm 0x55CC36-0x55CC3D
                {
                    current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CC45
                    if (current->vfptr->type(current) == RGE_ACTION_TYPE_CONVERT)   // asm 0x55CC4E-0x55CC55
                        have_convert = 1;
                }
                if (have_convert != 0)
                {
                    current->vfptr->work(current, (RGE_Static_Object*)target,   // asm 0x55CC73 (slot 13 = +0x34)
                        target->world_x, target->world_y, target->world_z); // asm 0x55CC62-0x55CC70 (@+0x48/4C/50)
                    result = 1;                                             // asm 0x55CC76 jmp loc_55CD10 (the common tail: result = 1)
                }
                else
                {
                    RGE_Task* task = (RGE_Task*)getTask(// asm 0x55CC8E (slot 233 = +0x3A4)
                        (RGE_Static_Object*)target,                     // asm 0x55CC7B-0x55CC8C (the class->idb arg cast)
                        target->world_x, target->world_y, target->world_z, -1);   // asm 0x55CC83-0x55CC8B
                    if (task == 0)                                          // asm 0x55CC96-0x55CC98
                        result = 0;                                         // asm 0x55CCAB
                    else
                    {
                        node = operator_new_internal(sizeof(TRIBE_Action_Convert));   // asm 0x55CCB0 (push 60h; the walk = 96)
                        RGE_Action* action = 0;
                        if (node != 0)                                      // asm 0x55CCBC-0x55CCBE
                            action = (RGE_Action*)TRIBE_Action_Convert__TRIBE_Action_Convert2(   // asm 0x55CCCD (:4120)
                                (TRIBE_Action_Convert*)node, (RGE_Action_Object*)this, task,
                                target);                                    // asm 0x55CCC8-0x55CCCA (the ctor declares the class form)
                        if (action == 0)                                    // asm 0x55CCD8-0x55CCE2
                            result = 0;                                     // asm 0x55CCE4-0x55CCF7
                        else
                        {
                            RGE_Action_List__delete_list(this->actions);   // asm 0x55CD00 (:62)
                            set_only_action(action);   // asm 0x55CD0A (slot 231)
                            result = 1;                                     // asm loc_55CD10
                        }
                    }
                }
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644A70
    {
    }
    return result;                                                          // asm retn 8 on every path
}

// The Build order - the convert twin: the 101 BUILD discriminator, the
// Build2 ctor, alloc 0x44 = 68 = sizeof walked. The SEH chunk 0x644AD0.
// asm 0x55D090-0x55D216; retn 8.
int TRIBE_Combat_Object::build(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55D0B8 (:6086)
            (RGE_Game_World*)this->owner->world, targetID);
        if (target == 0)                                                    // asm 0x55D0BF-0x55D0C1
            result = 0;                                                     // asm 0x55D0D4
        else
        {
            int matched = 0;
            if (unconditional == 0                                          // asm 0x55D0DB-0x55D0DD
                && RGE_Action_List__have_action(this->actions) == 1)       // asm 0x55D0E5-0x55D0EC
            {
                RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55D0F4
                if (current->vfptr->get_target_obj(current) == (RGE_Static_Object*)target   // asm 0x55D0FD (slot 20)
                    && current->vfptr->type(current) == RGE_ACTION_TYPE_BUILD)   // asm 0x55D116-0x55D11A (cmp ax,65h = 101)
                    matched = 1;
            }
            if (matched != 0)
                result = 1;                                                 // asm loc_55D200
            else
            {
                int have_build = 0;                                         // asm 0x55D120-0x55D145
                RGE_Action* current = 0;
                if (RGE_Action_List__have_action(this->actions) == 1)      // asm 0x55D126-0x55D12D
                {
                    current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55D135
                    if (current->vfptr->type(current) == RGE_ACTION_TYPE_BUILD)   // asm 0x55D13E-0x55D145
                        have_build = 1;
                }
                if (have_build != 0)
                {
                    current->vfptr->work(current, (RGE_Static_Object*)target,   // asm 0x55D163 (slot 13)
                        target->world_x, target->world_y, target->world_z); // asm 0x55D152-0x55D160
                    result = 1;                                             // asm 0x55D166 jmp loc_55D200 (the common tail: result = 1)
                }
                else
                {
                    RGE_Task* task = (RGE_Task*)getTask(// asm 0x55D17E (slot 233)
                        (RGE_Static_Object*)target,
                        target->world_x, target->world_y, target->world_z, -1);   // asm 0x55D173-0x55D17B
                    if (task == 0)                                          // asm 0x55D186-0x55D188
                        result = 0;                                         // asm 0x55D19B
                    else
                    {
                        node = operator_new_internal(sizeof(TRIBE_Action_Build));   // asm 0x55D1A0 (push 44h; the walk = 68)
                        RGE_Action* action = 0;
                        if (node != 0)                                      // asm 0x55D1AC-0x55D1AE
                            action = (RGE_Action*)TRIBE_Action_Build__TRIBE_Action_Build2(   // asm 0x55D1BD (:4099)
                                (TRIBE_Action_Build*)node, (RGE_Action_Object*)this, task,
                                target);                                    // asm 0x55D1B8-0x55D1BA (the ctor declares the class form)
                        if (action == 0)                                    // asm 0x55D1C8-0x55D1D2
                            result = 0;                                     // asm 0x55D1D4-0x55D1E7
                        else
                        {
                            RGE_Action_List__delete_list(this->actions);   // asm 0x55D1F0 (:62)
                            set_only_action(action);   // asm 0x55D1FA (slot 231)
                            result = 1;                                     // asm loc_55D200
                        }
                    }
                }
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644AD0
    {
    }
    return result;
}

// The Trade order - the twin: the 111 TRADE discriminator, the Trade2
// ctor, alloc 0x54 = 84 = sizeof walked. The SEH chunk 0x644AF0.
// asm 0x55D220-0x55D3A6; retn 8.
int TRIBE_Combat_Object::trade(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55D248 (:6086)
            (RGE_Game_World*)this->owner->world, targetID);
        if (target == 0)                                                    // asm 0x55D24F-0x55D251
            result = 0;                                                     // asm 0x55D264
        else
        {
            int matched = 0;
            if (unconditional == 0                                          // asm 0x55D26B-0x55D26D
                && RGE_Action_List__have_action(this->actions) == 1)       // asm 0x55D275-0x55D27C
            {
                RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55D284
                if (current->vfptr->get_target_obj(current) == (RGE_Static_Object*)target   // asm 0x55D28D (slot 20)
                    && current->vfptr->type(current) == RGE_ACTION_TYPE_TRADE)   // asm 0x55D2A3-0x55D2AA (cmp ax,6Fh = 111)
                    matched = 1;
            }
            if (matched != 0)
                result = 1;                                                 // asm loc_55D390
            else
            {
                int have_trade = 0;                                         // asm 0x55D2B0-0x55D2D5
                RGE_Action* current = 0;
                if (RGE_Action_List__have_action(this->actions) == 1)      // asm 0x55D2B6-0x55D2BD
                {
                    current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55D2C5
                    if (current->vfptr->type(current) == RGE_ACTION_TYPE_TRADE)   // asm 0x55D2CE-0x55D2D5
                        have_trade = 1;
                }
                if (have_trade != 0)
                {
                    current->vfptr->work(current, (RGE_Static_Object*)target,   // asm 0x55D2F3 (slot 13)
                        target->world_x, target->world_y, target->world_z); // asm 0x55D2E2-0x55D2F0
                    result = 1;                                             // asm 0x55D2F6 jmp loc_55D390 (the common tail: result = 1)
                }
                else
                {
                    RGE_Task* task = (RGE_Task*)getTask(// asm 0x55D30E (slot 233)
                        (RGE_Static_Object*)target,
                        target->world_x, target->world_y, target->world_z, -1);   // asm 0x55D303-0x55D30B
                    if (task == 0)                                          // asm 0x55D316-0x55D318
                        result = 0;                                         // asm 0x55D32B
                    else
                    {
                        node = operator_new_internal(sizeof(TRIBE_Action_Trade));   // asm 0x55D330 (push 54h; the walk = 84)
                        RGE_Action* action = 0;
                        if (node != 0)                                      // asm 0x55D33C-0x55D33E
                            action = (RGE_Action*)TRIBE_Action_Trade__TRIBE_Action_Trade2(   // asm 0x55D34D (:4270)
                                (TRIBE_Action_Trade*)node, (RGE_Action_Object*)this, task,
                                target);                                    // asm 0x55D348-0x55D34A (the ctor declares the class form)
                        if (action == 0)                                    // asm 0x55D358-0x55D362
                            result = 0;                                     // asm 0x55D364-0x55D377
                        else
                        {
                            RGE_Action_List__delete_list(this->actions);   // asm 0x55D380 (:62)
                            set_only_action(action);   // asm 0x55D38A (slot 231)
                            result = 1;                                     // asm loc_55D390
                        }
                    }
                }
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644AF0
    {
    }
    return result;
}

// The Shepherd order - the skeleton + the INSIDE_OBJ gate (a target
// already inside something returns 0 - asm [esi+2Ch]); the 149
// SHEPHERD discriminator; the Shepherd2 ctor, alloc 0x40 = 64 = the pure
// mirror walk. The SEH chunk 0x644C20. asm 0x55F4B0-0x55F646; retn 8.
int TRIBE_Combat_Object::shepherd(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55F4D8 (:6086)
            (RGE_Game_World*)this->owner->world, targetID);
        if (target == 0 || target->inside_obj != 0)                         // asm 0x55F4DF-0x55F4EC (@+0x2C - the gate)
            result = 0;                                                     // asm loc_55F633
        else
        {
            int matched = 0;
            if (unconditional == 0                                          // asm 0x55F4F6-0x55F4F8
                && RGE_Action_List__have_action(this->actions) == 1)       // asm 0x55F500-0x55F507
            {
                RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55F50F
                if (current->vfptr->get_target_obj(current) == (RGE_Static_Object*)target   // asm 0x55F518 (slot 20)
                    && current->vfptr->type(current) == RGE_ACTION_TYPE_SHEPHERD)   // asm 0x55F52E-0x55F535 (cmp ax,95h = 149)
                    matched = 1;
            }
            if (matched != 0)
                result = 1;                                                 // asm 0x55F537-0x55F54D
            else
            {
                int have_shepherd = 0;                                      // asm 0x55F550-0x55F575
                RGE_Action* current = 0;
                if (RGE_Action_List__have_action(this->actions) == 1)      // asm 0x55F556-0x55F55D
                {
                    current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55F565
                    if (current->vfptr->type(current) == RGE_ACTION_TYPE_SHEPHERD)   // asm 0x55F56E-0x55F575
                        have_shepherd = 1;
                }
                if (have_shepherd != 0)
                {
                    current->vfptr->work(current, (RGE_Static_Object*)target,   // asm 0x55F593 (slot 13)
                        target->world_x, target->world_y, target->world_z); // asm 0x55F582-0x55F590
                    result = 1;                                             // asm 0x55F596-0x55F5AC
                }
                else
                {
                    RGE_Task* task = (RGE_Task*)getTask(// asm 0x55F5C2 (slot 233)
                        (RGE_Static_Object*)target,
                        target->world_x, target->world_y, target->world_z, -1);   // asm 0x55F5B7-0x55F5C0
                    if (task == 0)                                          // asm 0x55F5CA-0x55F5CC
                        result = 0;                                         // asm loc_55F633
                    else
                    {
                        node = operator_new_internal(sizeof(TRIBE_Action_Shepherd));   // asm 0x55F5D0 (push 40h; the walk = 64 - the pure mirror)
                        RGE_Action* action = 0;
                        if (node != 0)                                      // asm 0x55F5DC-0x55F5DE
                            action = (RGE_Action*)TRIBE_Action_Shepherd__TRIBE_Action_Shepherd2(   // asm 0x55F5ED (:4246)
                                (TRIBE_Action_Shepherd*)node, (RGE_Action_Object*)this, task,
                                target);                                    // asm 0x55F5E8-0x55F5EA (the ctor declares the class form)
                        if (action == 0)                                    // asm 0x55F5F8-0x55F602
                            result = 0;                                     // asm loc_55F633
                        else
                        {
                            RGE_Action_List__delete_list(this->actions);   // asm 0x55F60A (:62)
                            set_only_action(action);   // asm 0x55F614 (slot 231)
                            result = 1;                                     // asm 0x55F61A-0x55F630
                        }
                    }
                }
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644C20
    {
    }
    return result;
}

// The Hunt order - the shepherd twin: the inside_obj gate, the 110 HUNT
// discriminator, the Hunt2 ctor, alloc 0x58 = 88 = sizeof walked. The SEH
// chunk 0x644A50. asm 0x55CA00-0x55CB96; retn 8.
int TRIBE_Combat_Object::hunt(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55CA28 (:6086)
            (RGE_Game_World*)this->owner->world, targetID);
        if (target == 0 || target->inside_obj != 0)                         // asm 0x55CA2F-0x55CA3C (@+0x2C - the gate)
            result = 0;                                                     // asm loc_55CB83
        else
        {
            int matched = 0;
            if (unconditional == 0                                          // asm 0x55CA42-0x55CA48
                && RGE_Action_List__have_action(this->actions) == 1)       // asm 0x55CA4A-0x55CA57
            {
                RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CA5F
                if (current->vfptr->get_target_obj(current) == (RGE_Static_Object*)target   // asm 0x55CA68 (slot 20 = +0x50)
                    && current->vfptr->type(current) == RGE_ACTION_TYPE_HUNT)   // asm 0x55CA7E-0x55CA85 (slot 6; cmp ax,6Eh = 110)
                    matched = 1;
            }
            if (matched != 0)
                result = 1;                                                 // asm 0x55CA87-0x55CA9D
            else
            {
                int have_hunt = 0;                                          // asm 0x55CAA0-0x55CAC5
                RGE_Action* current = 0;
                if (RGE_Action_List__have_action(this->actions) == 1)      // asm 0x55CAA6-0x55CAAD
                {
                    current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CAB5
                    if (current->vfptr->type(current) == RGE_ACTION_TYPE_HUNT)   // asm 0x55CABE-0x55CAC5
                        have_hunt = 1;
                }
                if (have_hunt != 0)
                {
                    current->vfptr->work(current, (RGE_Static_Object*)target,   // asm 0x55CAE3 (slot 13 = +0x34)
                        target->world_x, target->world_y, target->world_z); // asm 0x55CAD2-0x55CAE0
                    result = 1;                                             // asm 0x55CAE6-0x55CAFC
                }
                else
                {
                    RGE_Task* task = (RGE_Task*)getTask(// asm 0x55CB12 (slot 233 = +0x3A4)
                        (RGE_Static_Object*)target,
                        target->world_x, target->world_y, target->world_z, -1);   // asm 0x55CB07-0x55CB10
                    if (task == 0)                                          // asm 0x55CB1A-0x55CB1C
                        result = 0;                                         // asm loc_55CB83
                    else
                    {
                        node = operator_new_internal(sizeof(TRIBE_Action_Hunt));   // asm 0x55CB20 (push 58h; the walk = 88)
                        RGE_Action* action = 0;
                        if (node != 0)                                      // asm 0x55CB2C-0x55CB2E
                            action = (RGE_Action*)TRIBE_Action_Hunt__TRIBE_Action_Hunt2(   // asm 0x55CB3D (:4159)
                                (TRIBE_Action_Hunt*)node, (RGE_Action_Object*)this, task,
                                target);                                    // asm 0x55CB38-0x55CB3A (the ctor declares the class form)
                        if (action == 0)                                    // asm 0x55CB48-0x55CB52
                            result = 0;                                     // asm loc_55CB83
                        else
                        {
                            RGE_Action_List__delete_list(this->actions);   // asm 0x55CB5A (:62)
                            set_only_action(action);   // asm 0x55CB64 (slot 231)
                            result = 1;                                     // asm 0x55CB6A-0x55CB80
                        }
                    }
                }
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644A50
    {
    }
    return result;
}

// The town-bell resume: the flag clears FIRST. The three arms: the saved
// target-id -> object() -> work2(target, x, y, 0, 1, 0, -1); the id2 arm
// with the type/action >= 0 gate -> work2 + setCurrentAction(town_bell_
// action) + the 514/609 notify (the gather re-target; 609 = the
// RGE_UNITAI_ACTION_GATHER enum, 514 = the 5xx registry literal); the
// position arm gated on x/y > -1.0f (flt_6545C8 - the literal > MATCH
// rows) -> work2(NULL, x, y, ...) - the position-only move. All three
// work2 dispatches = slot 227 = +0x38C, the 7-stack-arg form (work_flag
// 1, gather_flag 0, certain_action -1 per the IR#2 member).
// asm 0x55F960-0x55FAD2; bare retn.
void TRIBE_Combat_Object::alarm_resume_work()
{

    if (this->town_bell_flag == 0)                                         // asm 0x55F967-0x55F96F (byte @+0x191)
        return;                                                             // asm loc_55FACD
    int target_id = this->town_bell_target_id;                             // asm 0x55F975 (@+0x194)
    this->town_bell_flag = 0;                                              // asm 0x55F97B (the clear FIRST)
    RGE_Static_Object* target = 0;
    if (target_id >= 0)                                                     // asm 0x55F982-0x55F984 (jl)
        target = (RGE_Static_Object*)RGE_Game_World__object(                // asm 0x55F990 (:6086; the family cast + the idb->class result cast)
            (RGE_Game_World*)this->owner->world, target_id);
    if (target != 0)                                                        // asm 0x55F995-0x55F997
    {
        work2((RGE_Static_Object*)target,          // asm 0x55F9B4 (slot 227 = +0x38C)
            this->town_bell_target_x, this->town_bell_target_y,           // asm 0x55F9A9-0x55F9B0 (@+0x1A4/@+0x1A8)
            0.0f, 1, 0, -1);                                                // asm 0x55F9A1-0x55F9A7 (the 7-arg form)
        return;                                                             // asm 0x55F9BF
    }
    RGE_Static_Object* target2 = 0;
    if (this->town_bell_target_id2 >= 0)                                   // asm 0x55F9C0-0x55F9C8 (@+0x1A0; jl)
        target2 = (RGE_Static_Object*)RGE_Game_World__object(               // asm 0x55F9D8
            (RGE_Game_World*)this->owner->world, this->town_bell_target_id2);
    if (target2 != 0)                                                       // asm 0x55F9DF-0x55F9E1
    {
        if (this->town_bell_target_type > -1                               // asm 0x55F9E7-0x55F9F2 (cmp -1; jle -> the plain work2)
            && this->town_bell_action > -1)                                // asm 0x55F9F4-0x55F9FA (the SIGNED compares)
        {
            work2((RGE_Static_Object*)target2,     // asm 0x55FA16
                this->town_bell_target_x, this->town_bell_target_y,
                0.0f, 1, 0, -1);                                            // asm 0x55FA04-0x55FA14
            UnitAIModule* ai = RGE_Static_Object::unitAI();   // asm 0x55FA25
            UnitAIModule__setCurrentAction(ai, this->town_bell_action);    // asm 0x55FA2C (:450; @+0x19C)
            notify(this->id, this->id, 514,          // asm 0x55FA4F (slot 120 = +0x1E0; 514 = the gather re-target mType - the registry literal)
                RGE_UNITAI_ACTION_GATHER,                                   // asm 0x55FA41 (push 261h = 609)
                this->town_bell_target_type, target2->id);                 // asm 0x55FA31-0x55FA3A (target2->id @+0x10)
            return;                                                         // asm 0x55FA5A
        }
        work2((RGE_Static_Object*)target2,         // asm 0x55FA75 (both gate-skip paths)
            this->town_bell_target_x, this->town_bell_target_y,
            0.0f, 1, 0, -1);                                                // asm 0x55FA63-0x55FA73
        return;                                                             // asm 0x55FA80
    }
    if (this->town_bell_target_x > -1.0f                                   // asm 0x55FA81-0x55FA9A (fcomp flt_6545C8 = -1.0f; test ah,41h; jnz -> the exit - the literal > MATCH row)
        && this->town_bell_target_y > -1.0f)                               // asm 0x55FA9C-0x55FAB1 (the m32 scratch store - value-identical)
    {
        work2(0,                                       // asm 0x55FAC7 (slot 227; the NULL target - the position-only move)
            this->town_bell_target_x, this->town_bell_target_y,
            0.0f, 1, 0, -1);                                                // asm 0x55FAB9-0x55FAC5
    }
}

// The save stream: the base Combat save (HOOKED -> routes) + the 20-write
// ladder, every width sizeof(target) per the structured-I/O rule. The
// own-master save dispatch (slot 11 = +0x2C) gated on own_master; the
// attr_amt[6] loop (w2 x6, the indexed form - the original's ebx+=2 walk);
// the unitAI presence INT (the M11 precedent - the asm materializes 1/0)
// + the slot-1 save dispatch; the town-bell block (b1 + six w4);
// berserker_timer w4 @+0x1C0 = 448; the builder/healer bytes.
// asm 0x55A5E0-0x55A75B; retn 4.
void TRIBE_Combat_Object::save(int outfile)
{

    RGE_Combat_Object::save(outfile);            // asm 0x55A5EB (HOOKED -> routes)
    rge_write(outfile, &this->next_volley, sizeof(this->next_volley));                        // asm 0x55A5FA (b1 @+0x1B4)
    rge_write(outfile, &this->using_special_attack_animation, sizeof(this->using_special_attack_animation));   // asm 0x55A609 (b1 @+0x1B5)
    rge_write(outfile, &this->own_master, sizeof(this->own_master));      // asm 0x55A61A (b1 @+0x1AE)
    if (this->own_master != 0)                                             // asm 0x55A61F-0x55A622
        ((TRIBE_Master_Combat_Object*)this->master_obj)->vfptr->save(((TRIBE_Master_Combat_Object*)this->master_obj), outfile);         // asm 0x55A62A (slot 11 = +0x2C)
    for (size_t i = 0; i < _countof(this->attr_amt); ++i)                  // asm 0x55A638-0x55A647 (w2 x6 - the indexed form)
        rge_write(outfile, &this->attr_amt[i], sizeof(this->attr_amt[i]));
    rge_write(outfile, &this->decay_timer, sizeof(this->decay_timer));    // asm 0x55A653 (w2 @+0x188)
    rge_write(outfile, &this->raider_build_countdown, sizeof(this->raider_build_countdown));   // asm 0x55A662 (w4 @+0x18C)
    rge_write(outfile, &this->locked_down_count, sizeof(this->locked_down_count));             // asm 0x55A671 (w4 @+0x1B8)
    rge_write(outfile, &this->inside_garrison_count, sizeof(this->inside_garrison_count));     // asm 0x55A680 (b1 @+0x190)
    int ai_present = this->unitAIValue != 0;                               // asm 0x55A685-0x55A694 (the INT presence - the M11 form)
    rge_write(outfile, &ai_present, sizeof(ai_present));                    // asm 0x55A69C/0x55A6BC (w4)
    if (ai_present != 0)
        this->unitAIValue->vfptr->save(this->unitAIValue, outfile);       // asm 0x55A6A7 (slot 1 = +0x4)
    rge_write(outfile, &this->town_bell_flag, sizeof(this->town_bell_flag));                   // asm 0x55A6CB (b1 @+0x191)
    rge_write(outfile, &this->town_bell_target_id, sizeof(this->town_bell_target_id));         // asm 0x55A6DA (w4 @+0x194)
    rge_write(outfile, &this->town_bell_target_x, sizeof(this->town_bell_target_x));           // asm 0x55A6E9 (w4 @+0x1A4)
    rge_write(outfile, &this->town_bell_target_y, sizeof(this->town_bell_target_y));           // asm 0x55A6F8 (w4 @+0x1A8)
    rge_write(outfile, &this->town_bell_target_id2, sizeof(this->town_bell_target_id2));       // asm 0x55A707 (w4 @+0x1A0)
    rge_write(outfile, &this->town_bell_target_type, sizeof(this->town_bell_target_type));     // asm 0x55A716 (w4 @+0x198)
    rge_write(outfile, &this->town_bell_action, sizeof(this->town_bell_action));               // asm 0x55A725 (w4 @+0x19C)
    rge_write(outfile, &this->berserker_timer, sizeof(this->berserker_timer));                 // asm 0x55A734 (w4 @+0x1C0 = 448)
    rge_write(outfile, &this->num_builders, sizeof(this->num_builders));  // asm 0x55A743 (b1 @+0x1AC)
    rge_write(outfile, &this->num_healers, sizeof(this->num_healers));    // asm 0x55A752 (b1 @+0x1AD)
}

// ===================================================================
// BATCH TC6 - the TRIBE_Combat_Object mid tier IV (5 hooks).
// All single-pass (the measured table: max 445 B in this tier).
// ===================================================================

// The repair order. The self-repair transform: the own master id in
// {156, 222, 13} passes; else the task_by_group (u8 @+0x11C = 284) != 1
// selects master_objects[222] vs [156] -> non-null -> transform (slot 51 =
// +0xCC) -> the post-transform id re-check (156/222). The Repair-task scan
// (type 106 + the task object_group == -1 @+8); the re-drive/create arms
// (the create_task_action slot 2, the gather_flag = 0 + set_only_action
// 231); the UnitAI block with the 718/618 REPAIR order/action pair (the
// RGE_UNITAI enums) and the setCurrentTarget2 5-arg form.
// asm 0x55E1D0-0x55E36B; retn 4.
void TRIBE_Combat_Object::do_repair(RGE_Static_Object* obj)
{

    if (obj == 0 || obj == (RGE_Static_Object*)this)                       // asm 0x55E1DA-0x55E1E4 (the raw-pointer compare)
        return;
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                 // asm 0x55E1EA
    short id = master->id;                                                  // asm 0x55E1ED (word @+0x18)
    if (id != 156 && id != 222 && id != 13)                                 // asm 0x55E1F1-0x55E203 (cmp 9Ch/0DEh/0Dh; the three jz -> the pass)
    {
        RGE_Master_Static_Object* repair_master;                            // asm 0x55E205-0x55E228 (the task_by_group select)
        if (master->task_by_group == 1)                                     // asm 0x55E205 (cmp byte ptr [eax+11Ch],1; jnz -> the 222 form)
            repair_master = (RGE_Master_Static_Object*)this->owner->master_objects[156];   // asm 0x55E214 ([ecx+270h] = 156*4)
        else
            repair_master = (RGE_Master_Static_Object*)this->owner->master_objects[222];   // asm 0x55E222 ([eax+378h] = 222*4)
        if (repair_master == 0)                                             // asm 0x55E228-0x55E22A
            return;
        transform(repair_master);                      // asm 0x55E235 (slot 51 = +0xCC)
        master = (TRIBE_Master_Combat_Object*)this->master_obj;                                         // asm 0x55E23B (the re-read)
        id = master->id;                                                    // asm 0x55E23E
        if (id != 156 && id != 222)                                         // asm 0x55E242-0x55E24E (the post-transform re-check)
            return;
    }
    RGE_Task_List* tasks = master->tasks;                                   // asm 0x55E254 (@+0x104)
    if (tasks == 0)                                                         // asm 0x55E25A-0x55E25C
        return;
    RGE_Task* repair_task = 0;                                              // asm 0x55E266 (esi)
    int count = tasks->list_num;                                            // asm 0x55E262 (i16 @+8)
    if (count > 0)
    {
        for (int i = 0; i < count; ++i)                                     // asm 0x55E271-0x55E28D (the indexed walk - the original's edx+=4 form)
        {
            repair_task = tasks->list[i];
            if (repair_task != 0                                            // asm 0x55E273-0x55E275
                && repair_task->action_type == RGE_ACTION_TYPE_REPAIR       // asm 0x55E277-0x55E27C (word @+6; cmp 6Ah = 106)
                && repair_task->object_group == -1)                         // asm 0x55E27E-0x55E283 (word @+8; cmp 0FFFFh)
                break;                                                      // asm 0x55E283 (jz -> the KEEP)
            repair_task = 0;                                                // asm 0x55E285 (the reset)
        }
    }
    RGE_Task* current = RGE_Action_List__get_task(this->actions);          // asm 0x55E295 (:80)
    short new_type = 0;                                                     // asm 0x55E30F (ebp)
    if (current != 0 && current == repair_task                              // asm 0x55E29C-0x55E2A0
        && RGE_Action_List__action_work(this->actions, obj,                // asm 0x55E2B5 (:77)
            obj->world_x, obj->world_y, obj->world_z) != 0)                 // asm 0x55E2A2-0x55E2B5
    {
        RGE_Action* action = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55E2C4
        new_type = (short)action->vfptr->type(action);                      // asm 0x55E2CD (slot 6 = +0x18)
    }
    else if (repair_task != 0)                                              // asm 0x55E2D4-0x55E2D6
    {
        RGE_Action* action = this->actions->vfptr->create_task_action(     // asm 0x55E2F0 (the list vtbl slot 2 = +0x8; the IR#3 form)
            this->actions, repair_task, (RGE_Static_Object*)obj,       // asm 0x55E2E1-0x55E2EF (the class->idb arg cast)
            obj->world_x, obj->world_y, obj->world_z,
            0);                                                             // asm 0x55E2E1 (the gather_flag = 0)
        if (action != 0)                                                    // asm 0x55E2F5-0x55E2F7
        {
            new_type = (short)action->vfptr->type(action);                  // asm 0x55E2FD (slot 6)
            set_only_action(action);                   // asm 0x55E307 (slot 231 = +0x39C)
        }
    }
    UnitAIModule* ai = this->unitAIValue;                                  // asm 0x55E311 (@+0x7C)
    if (ai == 0)                                                            // asm 0x55E314-0x55E316
        return;
    int order = -1;                                                         // asm 0x55E318
    int act = -1;                                                           // asm 0x55E31B
    if (new_type == RGE_ACTION_TYPE_REPAIR)                                 // asm 0x55E31E-0x55E322 (cmp bp,6Ah = 106)
    {
        act = RGE_UNITAI_ACTION_REPAIR;                                     // asm 0x55E324 (618 = 26Ah)
        order = RGE_UNITAI_ORDER_REPAIR;                                    // asm 0x55E329 (718 = 2CEh)
    }
    UnitAIModule__setCurrentOrder(ai, order, 1);                            // asm 0x55E32E-0x55E331 (:449; saveLast = 1)
    UnitAIModule__setCurrentAction(ai, act);                                // asm 0x55E336-0x55E33A (:450)
    UnitAIModule__setCurrentTarget2(ai,                                     // asm 0x55E35A (:503; the 5-arg form)
        obj->id, obj->master_obj->object_group,                             // asm 0x55E34E-0x55E355 (id @+0x10; the movsx group @+0x1E)
        obj->world_x, obj->world_y, obj->world_z);                          // asm 0x55E33F-0x55E34D
    UnitAIModule__setTaskedByPlayer(ai);                                    // asm 0x55E362 (:508)
}

// The attack execution. The quick_build instant-kill: quick_build && the
// own master id 122/123 -> the 512/600 notify + the target die_die_die
// (slot 57 = +0xE4). The area-attack split (asm 0x55C318-0x55C343): the
// single-target arm iff X87_LE_NAN(area_effect_range, 0.0f) (test ah,41h;
// jnz -> the single-target arm - the {<=, NaN} taken set = the macro) ||
// weapon_range >= 0.99f (flt_6639C8 = 0.99; test ah,1; jz -> the
// single-target arm - the {>= ordered} taken set = the literal >= MATCH
// row; a NaN weapon_range falls through to the area arm). The area arm:
// area_attack (slot 237 = +0x3B4) + the notify + the hit roll
// ((rand * 100) / RAND_MAX_INTERNAL - the 80010003h magic-imul + sar 0Eh
// idiom = /32767, scripted-exact) vs base_hit_chance (i16 @+0x156
// = 342; the literal <= MATCH row: jg skips) -> the calc_attack_modifier
// (slot 95 = +0x17C, the double return) * damage_mod (the m32 store-round,
// rule (e)) -> the damage dispatch (slot 58 = +0xE8); result = 1. The
// single-target arm: the base RGE do_attack (the QUALIFIED member call -
// HOOKED -> routes) + the killed-cannon attribute drain (target hp < 1.0f -
// the X87_LT_NAN macro (test ah,1; jz skips - the {<, NaN} fall) && the own
// group 36 -> set_attribute_amount(0, 0, 1) slot 63 = +0xFC); result = the
// base return.
// asm 0x55C2B0-0x55C44D; retn 18h.
unsigned __int8 TRIBE_Combat_Object::do_attack(RGE_Static_Object* target, RGE_Combat_Object* attacker, float x, float y, float z, float damage_mod)
{

    if (target == 0)                                                        // asm 0x55C2B7-0x55C2B9
        return 0;                                                           // asm 0x55C2BD-0x55C2C2
    if ((*base_game)->quick_build                                           // asm 0x55C2C5-0x55C2D2 (+0x9E0 = 2528, the pointer-to-slot deref)
        && (((TRIBE_Master_Combat_Object*)this->master_obj)->id == 122 || ((TRIBE_Master_Combat_Object*)this->master_obj)->id == 123))  // asm 0x55C2D7-0x55C2E5 (cmp 7Ah/7Bh)
    {
        notify(this->id, this->id, 512,              // asm 0x55C300 (slot 120 = +0x1E0; 512 = the issued-action mType)
            RGE_UNITAI_ACTION_ATTACK, target->id, 0);                       // asm 0x55C2F2-0x55F6FC-family (600 = 258h; target->id @+0x10)
        target->die_die_die();                                              // asm 0x55C30A (slot 57 = +0xE4; the named virtual on the converted class)
        return 1;                                                           // asm 0x55C312-0x55C315
    }
    unsigned __int8 result;
    if (X87_LE_NAN(((TRIBE_Master_Combat_Object*)this->master_obj)->area_effect_range, 0.0f)              // asm 0x55C31B-0x55C32C (fld [ecx+148h]; fcomp const_f_zero; test ah,41h; jnz -> the single-target arm - the {<=, NaN} taken set = the macro)
        || ((TRIBE_Master_Combat_Object*)this->master_obj)->weapon_range >= 0.99f)                        // asm 0x55C332-0x55C343 (fld [ecx+144h]; fcomp flt_6639C8 = 0.99 (dd, .rdata:006639C8, XREF do_attack+88); test ah,1; jz -> the single-target arm - the {>= ordered} taken set = the literal >= MATCH row; a NaN weapon_range falls through to the area arm)
    {
        result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::do_attack( // asm 0x55C417 (the QUALIFIED member - HOOKED -> routes)
            target, attacker, x, y, z, damage_mod);                         // asm 0x55C3FB-0x55C415 (the raw-dword arg pushes)
        if (X87_LT_NAN(target->hp, 1.0f))                                   // asm 0x55C41C-0x55C42C (fld target hp @+0x3C; fcomp const_f_one; test ah,1; jz skips - the {<, NaN} fall)
        {
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 36)                      // asm 0x55C42E-0x55C436 (cmp 24h = 36 Cannon)
                target->set_attribute_amount(0, 0, 1);                      // asm 0x55C442 (slot 63 = +0xFC; the named virtual on the converted class)
        }
    }
    else
    {
        area_attack(x, y, z,                           // asm 0x55C364 (slot 237 = +0x3B4; the raw-dword pushes - the stale "slot 253" arithmetic corrected 2026-12-01)
            (RGE_Combat_Object*)attacker, (RGE_Static_Object*)target, 0);   // asm 0x55C35A-0x55C362 (the class->idb arg casts)
        notify(this->id, this->id, 512,              // asm 0x55C383 (slot 120)
            RGE_UNITAI_ACTION_ATTACK, target->id, 0);                       // asm 0x55C375-0x55C37F (600 = 258h)
        if ((rand_internal() * 100) / RAND_MAX_INTERNAL                     // asm 0x55C389-0x55C3AD (the 80010003h imul + sar 0Eh = /32768; the shl x2 + lea x2 = *20 pre-scale)
            <= ((TRIBE_Master_Combat_Object*)this->master_obj)->base_hit_chance)                          // asm 0x55C3AD-0x55C3B6 (movsx [ecx+156h] = 342; cmp; jg skips - the literal <= MATCH row)
        {
            float modifier = (float)((double)calc_attack_modifier((RGE_Static_Object*)target)   // asm 0x55C3BD (slot 95 = +0x17C; the double return; the class->idb arg cast)
                * (double)damage_mod);                                      // asm 0x55C3C9 fmul; fstp m32 @0x55C3D3 (the store-round, rule (e))
            target->damage(                                                 // asm 0x55C3ED (slot 58 = +0xE8; the named virtual on the converted class)
                ((TRIBE_Master_Combat_Object*)this->master_obj)->weapon_num,                              // asm 0x55C3E2 (movsx @+0x138 = 312)
                ((TRIBE_Master_Combat_Object*)this->master_obj)->weapon,                                  // asm 0x55C3DC (@+0x13C = 316)
                modifier, (RGE_Player*)this->owner,                        // asm 0x55C3D0 (the C2 dual-naming cast: TRIBE_Player* -> RGE_Player*)
                attacker, 1);                                               // asm 0x55C3CF (the attacker upcast: the derived->base implicit)
        }
        result = 1;                                                         // asm 0x55C3F5
    }
    return result;                                                          // asm retn 18h on every path
}

// The garrison-entry permission (the check_placement gate callee). The
// player gate: the entering player == the owner passes; else allow_ally
// == 1 && isAlly(owner, entering id) == 1 && isAlly(entering, owner id)
// (both slot 9 = +0x24). Arm 1 (state 2 + the garrisonable master:
// object_flags bit 1 = SHIP UNIT && the entering master_type == 70):
// canPlayerObjectDoTask(world, player, id, 3, the own object group) == 1
// -> more_room(this, 0) != 0 (slot 83 = +0x14C). Arm 2 (state 2 && the
// entering type 70 && the own type 80 BUILDING): the linked_owner
// fallback (the TRIBE_Building_Object downcast; @+0x1DC -> else this),
// the hp*0.2 >= hp gate (FCOMPP = ST(0) vs ST(1): C0 = hp_m*0.2 < hp;
// the jz -> return 0 on the {hp_m*0.2 >= hp ordered} - the literal >=
// MATCH row; a NaN product falls through = the proceed), obj_max > 0
// (the u8 jbe), canPlayerObjectDoTask(3, 0x12 = 18 Build), the 61-case
// garrison-type switch (byte_55EBDC/off_55EBC4, the index = the entering
// group - 1; the 5 masks vs the garrison_units byte @+0x214 = 532: bit 16
// = group 1, bit 8 = 28/51, bit 4 = 47/56, bit 2 = 44/46/49/50/52/55,
// bit 1 = 54/58/61; the byte read off the LINKED-OWNER fallback base) ->
// more_room(v9, 0) == 1.
// The StartX/Y/DestX/DestY params are never read (faithful - the tail
// args). asm 0x55EA20-0x55EBBE; retn 0Ch = 12 stack args.
int TRIBE_Combat_Object::canPlayerObjectBeEntered(TRIBE_Player* entering_player, int entering_object_master_id, int allow_ally)
{

    if (entering_player == 0)                                               // asm 0x55EA2A-0x55EA2C
        return 0;                                                           // asm loc_55EBB8
    TRIBE_Player* owner = this->owner;                                     // asm 0x55EA32
    if (entering_player != owner                                            // asm 0x55EA35-0x55EA37 (the pointer compare)
        && (allow_ally != 1                                                 // asm 0x55EA39-0x55EA3E
            || owner->vfptr->isAlly(owner, entering_player->id) != 1        // asm 0x55EA4D (slot 9 = +0x24; entering id @+0xA0)
            || entering_player->vfptr->isAlly(entering_player, owner->id) == 0))   // asm 0x55EA67 (owner id @+0xA0)
        return 0;
    int higher = -1;                                                        // the staged arm result (the join form)
    unsigned __int8 state = this->object_state;                            // asm 0x55EA72 (u8 @+0x58)
    if (state == 2                                                          // asm 0x55E79-0x55EA7C (cmp cl,2)
        && (((TRIBE_Master_Combat_Object*)this->master_obj)->object_flags & 1) != 0                       // asm 0x55EA83 (byte @+0xAC; bit 1 = SHIP UNIT - jz -> arm 2)
        && entering_player->master_objects[entering_object_master_id]->master_type == RGE_MASTER_TYPE_COMBAT)   // asm 0x55EA92 (cmp dl = 46h; the master_objects @+0x74)
    {
        if (TRIBE_World__canPlayerObjectDoTask((TRIBE_World*)owner->world,  // asm 0x55EAAE (:5766; the TRIBE_World family cast)
                entering_player->id, entering_object_master_id,
                3, ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group) == 1)                   // asm 0x55EAA3-0x55EAA6 (action_type 3; the movsx group)
            higher = (more_room(0) != 0);              // asm 0x55EAC2 (slot 83 = +0x14C; the neg/sbb/neg form)
        else
            higher = 0;
        return higher;                                                      // asm 0x55EAD2
    }
    if (state != 2                                                          // asm 0x55EAD5-0x55EAD8
        || entering_player->master_objects[entering_object_master_id]->master_type != RGE_MASTER_TYPE_COMBAT   // asm 0x55EAE1-0x55EAE7
        || ((TRIBE_Master_Combat_Object*)this->master_obj)->master_type != RGE_MASTER_TYPE_BUILDING)      // asm 0x55EAF0-0x55EAF4 (cmp 50h = 80)
        return 0;
    TRIBE_Building_Object* base = (TRIBE_Building_Object*)this;            // asm 0x55EAFA-0x55EB04 (the .c's this[1].owner render = the base-pointer artifact: the Building-extension linked_owner @+0x1DC = 476 per idb_types.h:9862; the runtime evidence = the own master_type == 80 gate; the M12 resolveCollisions precedent)
    if (base->linked_owner != 0)                                            // asm 0x55EB00-0x55EB02
        base = (TRIBE_Building_Object*)base->linked_owner;                  // asm 0x55EB04 (the fallback)
    if (base->master_obj->hp * 0.2 >= base->hp                              // asm 0x55EB09-0x55EB25 (fld base hp @+0x3C; fild master hp @+0x32; fmul dbl_65E3A8 = the 0.2 qword; fcompp = ST(0) vs ST(1); test ah,1; jz -> return 0 - the literal >= MATCH row; a NaN product falls through = the proceed)
        || base->master_obj->obj_max == 0)                                  // asm 0x55EB2B-0x55EB30 (u8 @+0x38 = 56; jbe)
        return 0;
    if (TRIBE_World__canPlayerObjectDoTask((TRIBE_World*)owner->world,      // asm 0x55EB4B (:5766)
        entering_player->id, entering_object_master_id,
        3, 18) != 1)                                                        // asm 0x55EB3F-0x55EB43 (action_type 3; object_group_type 12h = 18 Build)
        return 0;
    unsigned __int8 garrison_mask = ((TRIBE_Master_Building_Object*)base->master_obj)->garrison_units;       // asm 0x55EB5B (byte @+0x214 = 532; the derived-master downcast per the conversion)
    int entering_group = entering_player->master_objects[entering_object_master_id]->object_group;   // asm 0x55EB64 (movsx @+0x1E)
    switch (entering_group)                                                 // asm 0x55EB68-0x55EB76 (the byte_55EBDC remap[61] -> off_55EBC4[6]; the table index = the group - 1)
    {
        case 1:                                                             // Herd Animal (byte[0] = 0)
            if ((garrison_mask & 0x10) == 0)                                // asm loc_55EB99 (test cl,10h)
                return 0;
            break;
        case 28:                                                            // Holocron (byte[27] = 1)
        case 51:                                                            // Jedi w/Holocron (byte[50] = 1)
            if ((garrison_mask & 0x08) == 0)                                // asm loc_55EB92 (test cl,8)
                return 0;
            break;
        case 47:                                                            // Scout (byte[46] = 3)
        case 56:                                                            // Mounted Trooper (byte[55] = 3)
            if ((garrison_mask & 0x04) == 0)                                // asm loc_55EB8B (test cl,4)
                return 0;
            break;
        case 44:                                                            // Bounty Hunter (byte[43] = 2)
        case 46:                                                            // Commander (byte[45] = 2)
        case 49:                                                            // Grenadier Trooper (byte[48] = 2)
        case 50:                                                            // Jedi (byte[49] = 2)
        case 52:                                                            // Trooper (byte[51] = 2)
        case 55:                                                            // AA Trooper (byte[54] = 2)
            if ((garrison_mask & 0x02) == 0)                                // asm loc_55EB84 (test cl,2)
                return 0;
            break;
        case 54:                                                            // Medic (byte[53] = 4)
        case 58:                                                            // Worker (byte[57] = 4)
        case 61:                                                            // Power Droid (byte[60] = 4)
            if ((garrison_mask & 0x01) == 0)                                // asm loc_55EB7D (test cl,1)
                return 0;
            break;
        default:
            return 0;                                                       // asm loc_55EBB8 (the byte-table 5 rows)
    }
    return base->more_room(0) == 1;                            // asm 0x55EBA4 (slot 83 on the FALLBACK base v9; the dec/neg/sbb/inc form = == 1; the named virtual = the conversion form)
}

// The UnitAI order dispatch (the 18-case switch: byte_55F800/off_55F7F4,
// the offset = -132 per add eax,0FFFFFF84h; the sub-arms: the 132/135/136
// Pickup/Capture/Deliver + the 149 Shepherd cases -> the CONTROL 631/731
// or SHEPHERD 632/732 order/action pairs; the default -> the base
// RGE_Action_Object::setUnitAIAction (the A8-OWNED -> routes)). The obj
// arm: the DOUBLE setCurrentTarget2 + the copy-out position fetch (slot
// 171 = +0x2AC) staged into the addOrderToHistory by-value BVector args
// (the compiler's own staging slots); the no-obj arm stages the raw x/y/z.
// The switch-table byte comparison owed at the /Fa gate. The own-position
// fetch (slot 171) feeds the tail. asm 0x55F650-0x55F7EF; retn 14h.
void TRIBE_Combat_Object::setUnitAIAction(int actionType, RGE_Static_Object* obj, float x, float y, float z)
{

    UnitAIModule* ai = this->unitAIValue;                                  // asm 0x55F659-0x55F65E (@+0x7C)
    if (ai == 0)                                                            // asm 0x55F65C-0x55F65E
        return;
    int order;
    int act;
    switch (actionType)                                                     // asm 0x55F668-0x55F67F (sub 132; cmp 17h; the byte table)
    {
        case RGE_ACTION_TYPE_PICKUP_UNIT:                                   // 132
        case RGE_ACTION_TYPE_CAPTURE:                                       // 135
        case RGE_ACTION_TYPE_DELIVER_UNIT:                                  // 136
            act = RGE_UNITAI_ACTION_CONTROL;                                // asm 0x55F692 (631 = 277h)
            order = RGE_UNITAI_ORDER_CONTROL;                               // asm 0x55F697 (731 = 2DBh)
            break;
        case RGE_ACTION_TYPE_SHEPHERD:                                      // 149 (byte[17] = 0)
            act = RGE_UNITAI_ACTION_SHEPHERD;                               // asm 0x55F686 (632 = 278h)
            order = RGE_UNITAI_ORDER_SHEPHERD;                              // asm 0x55F68B (732 = 2DCh)
            break;
        default:
            ((RGE_Action_Object*)this)->RGE_Action_Object::setUnitAIAction(actionType, obj, x, y, z);   // asm 0x55F7E3 (the A8-OWNED -> routes; the QUALIFIED member)
            return;                                                         // asm loc_55F7E8
    }
    UnitAIModule__setCurrentOrder(ai, order, 1);                            // asm 0x55F69F (:449; saveLast = 1)
    UnitAIModule__setCurrentAction(ai, act);                                // asm 0x55F6A8 (:450)
    BVector own_position;
    BVector target_position;
    BVector staged_target;
    int staged_id;
    if (obj != 0)                                                           // asm 0x55F6B1-0x55F6B3
    {
        UnitAIModule__setCurrentTarget2(ai,                                 // asm 0x55F6D3 (:503; the DOUBLE - the first of two)
            obj->id, obj->master_obj->object_group, x, y, z);               // asm 0x55F6C1-0x55F6D2
        UnitAIModule__setCurrentTarget2(ai,                                 // asm 0x55F6F6 (:503; the second - faithful)
            obj->id, obj->master_obj->object_group, x, y, z);
        BVector* fetched = obj->position(&target_position);                 // asm 0x55F704 (slot 171 = +0x2AC; the copy-out getter - the named virtual on the converted class)
        staged_target = *fetched;                                           // asm 0x55F70A-0x55F71F (the 12-byte stage; the identity in the corrected {x, z, y} names)
        staged_id = obj->id;                                                // asm 0x55F721 (v13 = obj->id)
    }
    else
    {
        UnitAIModule__setCurrentTarget2(ai, -1, -1, x, y, z);               // asm 0x55F741 (:503; the -1/-1 pair - the FIRST)
        UnitAIModule__setCurrentTarget2(ai, -1, -1, x, y, z);               // asm 0x55F758 (the SECOND - faithful)
        target_position.x = x;                                              // asm 0x55F761-0x55F780 (the {x, z, y} BVector slots: var_18 = x, var_14 = z, var_10 = y - the identity in the corrected names)
        target_position.z = z;
        target_position.y = y;
        staged_target = target_position;                                    // asm 0x55F79A-0x55F7AC (the same values staged)
        staged_id = -1;                                                     // asm 0x55F784 (push 0FFFFFFFFh)
    }
    own_position = *position(&own_position);           // asm 0x55F795 (slot 171 = +0x2AC; the OWN position - the .c's v12)
    UnitAIModule__addOrderToHistory(ai, order, act, own_position,           // asm 0x55F7B5 (:534; the by-value BVectors)
        staged_id, staged_target);
    UnitAIModule__setTaskedByPlayer(ai);                                    // asm 0x55F7BD (:508)
}

// The cannon attack order - the moveTo2/attack2 state machine: the cannon
// gate (34/36); the Pack/Unpack in-progress block (return 0); the object
// resolve; the Cannon work2 arm (slot 227, the 7-arg form, return 1); the
// computerPlayer check (slot 7 = +0x1C) -> the inAttackRange2 probe (slot
// 245 = +0x3D4) -> the Undeployed Cannon unpack (Unpack2 with (target, x,
// y, -1), alloc 0x4C = 76 = sizeof walked) vs the base attack2 (the
// QUALIFIED member - HOOKED -> routes); the out-of-range Cannon -> Pack2
// (-1) (0x48 = 72); the non-cannon -> attack2. The SEH chunk 0x644C40.
// asm 0x55FAE0-0x55FC9D; retn 8.
int TRIBE_Combat_Object::attack2(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        short grp = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                        // asm 0x55FB01-0x55FB0F (word @+0x1E)
        if (grp != 36 && grp != 34)                                         // asm 0x55FB05-0x55FB0F (36 Cannon; 34 Undeployed Cannon)
        {
            result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::attack2(targetID, unconditional);   // asm 0x55FC87 (the QUALIFIED member - HOOKED -> routes)
        }
        else
        {
            RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55FB1B (:78)
            if (current != 0)
            {
                if (current->action_type == RGE_ACTION_TYPE_UNPACK          // asm 0x55FB28 (cmp 7Dh = 125)
                    || current->action_type == RGE_ACTION_TYPE_PACK)        // asm 0x55FB30 (cmp 7Ch = 124)
                {
                    result = 0;                                             // asm loc_55FB38 (return 0 - the in-progress block)
                }
                else
                {
                    result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::attack2(targetID, unconditional);   // asm 0x55FC87 (the attack2 tail - the same qualified member)
                }
            }
            else
            {
                RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55FB58 (:6086)
                    (RGE_Game_World*)this->owner->world, targetID);
                if (target == 0)                                            // asm 0x55FB5F-0x55FB61
                {
                    result = 0;                                             // asm 0x55FB74
                }
                else if (grp == 36)                                         // asm 0x55FB7A-0x55FB7F (the Cannon work2 arm)
                {
                    work2((RGE_Static_Object*)target,   // asm 0x55FB98 (slot 227 = +0x38C)
                        target->world_x, target->world_y, target->world_z,
                        1, 0, -1);                                          // asm 0x55FB81-0x55FB96 (the 7-arg form)
                    result = 1;                                             // asm 0x55FB9E-0x55FBB4
                }
                else if (this->owner->vfptr->computerPlayer(this->owner) != 0)   // asm 0x55FBBC (slot 7 = +0x1C)
                {
                    int in_range = 0;                                       // asm 0x55FBD1 ([esp+oID] = 0 pre-set)
                    if (inAttackRange((RGE_Static_Object*)target, &in_range))   // asm 0x55FBD9 (slot 245 = +0x3D4; the class->idb arg cast)
                    {
                        if (grp == 34)                                      // asm 0x55FBE6-0x55FBEB (the Undeployed Cannon unpack)
                        {
                            node = operator_new_internal(sizeof(TRIBE_Action_Unpack));   // asm 0x55FBF3 (push 4Ch; the walk = 76)
                            RGE_Action* action = 0;
                            if (node != 0)
                                action = (RGE_Action*)TRIBE_Action_Unpack__TRIBE_Action_Unpack2(   // asm 0x55FC49 (:4287-family; the ctor declares the class form)
                                    (TRIBE_Action_Unpack*)node, (RGE_Action_Object*)this,
                                    target,                                 // asm 0x55FC45-0x55FC46 (the target_in push)
                                    this->world_x, this->world_y, -1);    // asm 0x55FC3B-0x55FC44 (uID = -1)
                            if (action != 0)                                // asm 0x55FC52-0x55FC54
                            {
                                RGE_Action_List__delete_list(this->actions);   // asm 0x55FC5A (:62)
                                set_only_action(action);   // asm 0x55FC63 (slot 231)
                                result = 0;                                 // asm 0x55FC69-0x55FC7C
                            }
                            else
                                result = 0;                                 // asm 0x55FC50-0x55FC69 (the null path)
                        }
                        else
                        {
                            result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::attack2(targetID, unconditional);   // asm 0x55FC87 (the in-range non-34 -> attack2)
                        }
                    }
                    else if (grp == 36)                                     // asm 0x55FC7F-family (the out-of-range Cannon -> Pack2)
                    {
                        node = operator_new_internal(sizeof(TRIBE_Action_Pack));   // asm 0x55FBF3-family (push 48h)
                        RGE_Action* action = 0;
                        if (node != 0)
                            action = (RGE_Action*)TRIBE_Action_Pack__TRIBE_Action_Pack2(   // asm (the Pack2 constant)
                                (TRIBE_Action_Pack*)node, (RGE_Action_Object*)this, -1);
                        if (action != 0)
                        {
                            RGE_Action_List__delete_list(this->actions);
                            set_only_action(action);
                        }
                        result = 0;
                    }
                    else
                    {
                        result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::attack2(targetID, unconditional);   // asm 0x55FC87 (the out-of-range non-cannon -> attack2)
                    }
                }
                else
                {
                    result = ((RGE_Combat_Object*)this)->RGE_Combat_Object::attack2(targetID, unconditional);   // asm 0x55FC87 (the human player -> attack2)
                }
            }
        }
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)    // SEH chunk 0x644C40
    {
    }
    return result;                                                          // asm retn 8 on every path
}

// ===================================================================
// BATCH TC7 - the remaining TRIBE_Combat_Object runtime hooks (7):
// repair 452 / attack2 470 / volley_attack 490 / setup 526 /
// canAttackUnit 534 / notify_of_relation 553 / setup_read 584.
// All single-pass (the measured extents 452-584 B).
// ===================================================================

// The repair order - the builder-family skeleton (the repair flavor).
// Arms: no-target->0; the already-check (the same-target same-type
// re-target)->1; the in-progress work arm->1; the self-repair-transform
// (task_by_group 1 -> master_objects[156] / 2 -> master_objects[222] -
// the registry candidates - non-null -> transform, falls through);
// getTask (slot 233) -> 0 on null; the Repair action create (Repair2,
// operator_new 0x48 = 72 = sizeof walked) -> 0 on null; delete_list +
// set_only_action (slot 231) -> 1. The .c's tail `return result` render
// = the artifact (the asm's task-null path returns eax = 0: no eax set
// at 0x55CFF8-0x55D009). Exit paths: 0x55CF04 (0), 0x55D009 (0),
// 0x55D055 (0), 0x55D084 (1). The SEH chunk 0x644AB0 (the alloc unwind).
// asm 0x55CEC0-0x55D084; retn 8.
int TRIBE_Combat_Object::repair(int targetID, int unconditional)
{

    void* node = 0;
    int result = 0;
    __try
    {
        RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object(   // asm 0x55CEE8 (:6086)
            (RGE_Game_World*)this->owner->world, targetID);                      // asm 0x55CEDF-0x55CEE2
        if (target == 0)                                                          // asm 0x55CEEF-0x55CEF1
            return 0;                                                             // asm 0x55CF04
        if (unconditional == 0                                                    // asm 0x55CF0B-0x55CF0D
            && RGE_Action_List__have_action(this->actions) == 1)                 // asm 0x55CF0F-0x55CF1C (cmp al,1)
        {
            RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CF24 (:78)
            if (current->vfptr->get_target_obj(current) == (RGE_Static_Object *)target   // asm 0x55CF2D (slot 20 = +0x50)
                && current->vfptr->type(current) == RGE_ACTION_TYPE_REPAIR)       // asm 0x55CF43-0x55CF4A (slot 6 = +0x18; cmp ax,6Ah)
                return 1;                                                         // asm jz loc_55D06E
        }
        if (RGE_Action_List__have_action(this->actions) == 1)                    // asm 0x55CF50-0x55CF5D
        {
            RGE_Action* current = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CF65
            if (current->vfptr->type(current) == RGE_ACTION_TYPE_REPAIR)          // asm 0x55CF6E-0x55CF75
            {
                RGE_Action* in_progress = (RGE_Action*)RGE_Action_List__get_action(this->actions);   // asm 0x55CF7D
                in_progress->vfptr->work(in_progress, (RGE_Static_Object *)target,   // asm 0x55CF93 (slot 13 = +0x34)
                    target->world_x, target->world_y, target->world_z);           // asm 0x55CF82-0x55CF90 (@+72/76/80)
                return 1;                                                         // asm 0x55CF96 jmp loc_55D06E
            }
        }
        unsigned __int8 task_by_group = ((TRIBE_Master_Combat_Object*)this->master_obj)->task_by_group;         // asm 0x55CF9E (@+284, byte)
        RGE_Master_Static_Object* transform_target = 0;
        if (task_by_group == 1)                                                   // asm 0x55CFA4-0x55CFA7
            transform_target = this->owner->master_objects[156];                 // asm 0x55CFAF ([edx+270h] = [156]; the registry candidate)
        else if (task_by_group == 2)                                              // asm 0x55CFB9-0x55CFBC
            transform_target = this->owner->master_objects[222];                 // asm 0x55CFC4 ([ecx+378h] = [222]; the registry candidate)
        if (transform_target != 0)                                                // asm 0x55CFB5-0x55CFCC
            transform(transform_target);                     // asm 0x55CFD3 (slot 51 = +0xCC; the fall-through - NOT a return)
        RGE_Task* task = getTask((RGE_Static_Object *)target,   // asm 0x55CFEC (slot 233 = +0x3A4)
            target->world_x, target->world_y, target->world_z,                    // asm 0x55CFD9-0x55CFE8
            RGE_ACTION_TYPE_REPAIR);                                              // asm 0x55CFE1 (push 6Ah; the __int16 arg)
        if (task == 0)                                                            // asm 0x55CFF4-0x55CFF6
            return 0;                                                             // asm 0x55D009 (eax = 0 - the getTask result)
        node = operator_new_internal(sizeof(TRIBE_Action_Repair));                // asm 0x55D00C-0x55D013 (push 48h; sizeof walked = 72)
        RGE_Action* action = 0;
        if (node != 0)                                                            // asm 0x55D01A-0x55D024
            action = (RGE_Action*)TRIBE_Action_Repair__TRIBE_Action_Repair2(      // asm 0x55D02B (:4232 -> 0x56FB10)
                (TRIBE_Action_Repair*)node, (RGE_Action_Object*)this,
                task, target);                                                    // asm 0x55D026-0x55D029 (obj_in, task_in, target_obj_in)
        if (action == 0)                                                          // asm 0x55D036-0x55D040
            return 0;                                                             // asm 0x55D055
        RGE_Action_List__delete_list(this->actions);                             // asm 0x55D05E (:62)
        set_only_action(action);                             // asm 0x55D068 (slot 231 = +0x39C)
        result = 1;                                                               // asm 0x55D074 (loc_55D06E)
    }
    __except (operator_delete_internal(node), EXCEPTION_CONTINUE_SEARCH)          // SEH chunk 0x644AB0
    {
    }
    return result;
}

// flt_654CC8 = float32(1/32767) (.rdata:00654CC8, bytes 00 01 00 38) - the
// attack2/attack3 fan divisor (the dd-constant mandate: the consumed value
// = THIS float's widened double 3F00002000000000). THE FOLD HAZARD: the
// expression 1.0f/32767.0f folds to the EXACT double 3F00002000400080 in
// the front end - under /fp:fast AND under float_control(precise) alike
// (the folding precedes the pragmas) - so the value is written as the
// EXACT hex-float 0x1.0002p-15f = (1 + 2^-15)*2^-15 = 2^-15 + 2^-30, the
// float's own bits; no rounding exists for the fold to skip. The /Fa pool
// check caught the folded form in BOTH attack2_new's shipped emission and
// the attack3 Pass-1 gate (~4 float-ULP per fan product).
static const float flt_654CC8 = 0x1.0002p-15f;

// THE PRECISE BRACKETS (rule (k)): the /fp:fast license folds the float
// division 1.0f/32767.0f in double (skipping the float rounding the
// original's m32 constant carries) even through a named float const -
// precise semantics restore the float value and the widened pool. The
// brackets also pin the fan chains to the uniform PC53 model (the
// capstone precedent; the pragma only - control flow unchanged).

#pragma float_control(precise, on, push)
// The volley/attack gate (attack_new's base arm): the missile gating
// (missile_id @+340 word < 0 -> the volley_missile check @+440 vs
// owner->master_object_num @+112), the volley count machinery
// (max_attacks_in_volley @+424 u8, current_volley_fire_amount @+432 float
// -> __ftol, next_volley @+436 u8), the no-spread groups {32 Artillery,
// 49 Grenadier Trooper}, the spread roll (rand*2)/RAND_MAX_INTERNAL + 1,
// attack_timer @+372 = 0.05f (the immediate float store), the volley fan
// (offset_x/y = rand*spread*(1/32767) - spread*0.5 per volley_attack -
// flt_654CC8 = 00 01 00 38 = the float 1/32767), the tail gates
// (!v20 -> 0; missile_id < 0 -> 0) and the base RGE attack3 @0x004443C0
// (the UNOWNED RGE fire function - the direct idb-constant call, the
// .c's tail render CORRECT). Exit paths: loc_55BE0E (0, 4 inbounds) and
// 0x55BE0B (the attack3 passthrough). asm 0x55BC40-0x55BE16; retn 10h.
unsigned __int8 TRIBE_Combat_Object::attack3(float target_x, float target_y, float target_z, RGE_Combat_Object* attacker)
{

    unsigned __int8 first_shot = 0;                                        // asm 0x55BC48 (var_9 = 0)
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                // asm 0x55BC4D
    if (master->missile_id >= 0)                                           // asm 0x55BC50-0x55BC58 (word, jge -> the volley block)
    {
        // fall through to the volley block
    }
    else if (master->volley_missile_id < 0                                 // asm 0x55BC5A-0x55BC62
        || master->volley_missile_id >= this->owner->master_object_num)   // asm 0x55BC68-0x55BC6E (@+112)
        return 0;                                                          // asm loc_55BE0E
    if (master->max_attacks_in_volley != 0)                                // asm 0x55BC74-0x55BC7C (u8)
    {
        int count = (int)this->current_volley_fire_amount;                // asm 0x55BC82-0x55BC88 (__ftol)
        unsigned __int8 next_volley = this->next_volley;                  // asm 0x55BC8D (@+436)
        if (next_volley == 0)                                              // asm 0x55BC93-0x55BC95
            first_shot = 1;                                                // asm 0x55BC97
        if (count > master->max_attacks_in_volley)                         // asm 0x55BC9C-0x55BCA4 (the u8 and)
            count = master->max_attacks_in_volley;                         // asm 0x55BCA6
        count -= next_volley;                                              // asm 0x55BCAE
        short group = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                     // asm 0x55BCB2 (@+30, word)
        int shots;
        if (group == 32 || group == 49)                                    // asm 0x55BCB6-0x55BCC0 (Artillery / Grenadier Trooper)
            shots = count;                                                 // asm 0x55BD11 via jz (count >= count always)
        else if (master->volley_x_spread > 0.0f || master->volley_y_spread > 0.0f)   // asm 0x55BCC2-0x55BCE6 (the two test ah,41h; jz -> the roll)
            shots = (rand_internal() * 2) / RAND_MAX_INTERNAL + 1;         // asm 0x55BCEF-0x55BD09 (the /32767 magic, x2 via shl)
        else
            shots = 1;                                                     // asm 0x55BCE8
        if (shots >= count)                                                // asm 0x55BD0D-0x55BD0F (the group path: always)
        {
            shots = count;                                                 // asm 0x55BD11 (mov eax, ebx)
            this->next_volley = 0;                                        // asm 0x55BD13
        }
        else
        {
            this->attack_timer = 0.050000001f;                            // asm 0x55BD22 (the immediate float store @+372)
            this->next_volley = (unsigned __int8)(next_volley + shots);   // asm 0x55BD2C-0x55BD2E (the u8 add)
        }
        if (first_shot)                                                    // asm 0x55BD34-0x55BD3A
            --shots;                                                       // asm 0x55BD3C
        if (shots > 0)                                                     // asm 0x55BD3D-0x55BD3F
        {
            int n = shots;                                                 // asm 0x55BD46 (ebp)
            do
            {
                TRIBE_Master_Combat_Object* m = (TRIBE_Master_Combat_Object*)this->master_obj;         // asm 0x55BD48 (the re-read)
                int r1 = rand_internal();                                  // asm 0x55BD4B
                float offset_x = (float)((double)r1 * (double)m->volley_x_spread * (double)flt_654CC8   // asm 0x55BD54-0x55BD5E (fild/fmul/fmul flt_654CC8)
                    - (double)m->volley_x_spread * 0.5);                   // asm 0x55BD64-0x55BD73; the store-round @0x55BD75 (rule (e))
                int r2 = rand_internal();                                  // asm 0x55BD79
                float offset_y = (float)((double)r2 * (double)m->volley_y_spread * (double)flt_654CC8   // asm 0x55BD86-0x55BD98
                    - (double)m->volley_y_spread * 0.5);                   // asm 0x55BD9E-0x55BDAA; the store-round @0x55BDAC
                TRIBE_Combat_Object::volley_attack(target_x, target_y, target_z,   // asm 0x55BDC8
                    attacker, offset_x, offset_y, 0.0f, 0);                // asm 0x55BD8E-0x55BDC5 (offset_z = the 0.0f bits; target = 0)
                --n;                                                       // asm 0x55BDCD
            } while (n != 0);                                              // asm 0x55BDCE
        }
        if (!first_shot)                                                   // asm 0x55BDD5-0x55BDDB
            return 0;                                                      // asm loc_55BE0E
    }
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->missile_id < 0)                                 // asm 0x55BDDD-0x55BE08 (the final gate)
        return 0;                                                          // asm loc_55BE0E
    return RGE_Combat_Object::attack3(target_x, target_y, target_z, (RGE_Combat_Object *)attacker);   // asm 0x55BE00 (the UNOWNED RGE fire fn @0x4443C0)
}
#pragma float_control(pop)

// The volley shot: the facing rotation (cos/sin of angle @+200 - the
// <=1-ulp CRT-vs-fcos accepted class), the target-shift (x/y/z), the
// muzzle offset (volley_start_spread_adjustment @+436 > 0 -> the
// offset/adj + the weapon offsets @348/352/356; else the raw), the muzzle
// world position (the rotation applied + world_x/y/z @+72/76/80),
// in_range = sqrt(rx^2+ry^2) + weapon_range @+324 + 6.0f (flt_659F3C =
// 00 00 C0 40), the two-missile ladder (the volley master
// master_objects[volley_missile_id @+440] -> make_new_obj slot 12 at the
// muzzle -> init_missile2(missile, 0, ...) - the volley launcher NULL;
// the fallback master_objects[missile_id @+340 movsx] -> init_missile2
// (missile, attacker, ...); the creation failure -> straight to the
// notify), fired_from_id @+388 = id, the notify (512/600/-1, slot 120),
// ONE return site: always 1 (all paths converge at 0x55C2A3). The .c's
// frame labels (in_range @ebp+14h = offset_x etc.) = the IDA label
// inheritance - the asm is the authority. asm 0x55C0C0-0x55C2AA;
// retn 20h.
unsigned __int8 TRIBE_Combat_Object::volley_attack(float target_x, float target_y, float target_z, RGE_Combat_Object* attacker, float offset_x, float offset_y, float offset_z, RGE_Static_Object* target)
{

    double cs = cos((double)this->angle);                                 // asm 0x55C0C7-0x55C0CD (fld/fcos; the <=1-ulp class)
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                // asm 0x55C0CF
    double sn = sin((double)this->angle);                                 // asm 0x55C0D2-0x55C0D8 (fld/fsin)
    float x = (float)(-sn * (double)offset_x + cs * (double)offset_y + (double)target_x);    // asm 0x55C0DA-0x55C0F2 (the unrounded chain, ONE store-round)
    float y = (float)(cs * (double)offset_x + sn * (double)offset_y + (double)target_y);     // asm 0x55C0F6-0x55C108
    float z = (float)((double)target_z + (double)offset_z);                // asm 0x55C10C-0x55C114
    double x_offset_sum;
    double y_offset_sum;
    float z_offset_sum;                                                    // BOTH arms land in a FLOAT slot: the divide arm's fstp m32 @0x55C173 rounds; the raw arm's dword mov @0x55C131/0x55C13D bit-copies; the join RELOADS the slot (fld @0x55C1A7) - rule (e) store-round
    float neg_sn = (float)(-sn);                                           // the var4 slot: fst m32 @0x55C0DE rounds -sin to float, no pop; ONLY the muzzle_x chain reloads it (fld @0x55C177, fmul @0x55C17B); the target-shift x chain (0x55C0DA-0x55C0E2) uses the UNROUNDED x87 -sin (fld st dup) - keep sn there
    if (master->volley_start_spread_adjustment > 0.0f)                     // asm 0x55C118-0x55C129 (test ah,41h; jz -> the divide arm)
    {
        x_offset_sum = (double)offset_x / (double)master->volley_start_spread_adjustment + (double)master->weapon_offset_x;   // asm 0x55C143-0x55C14D (fdiv/fadd; consumed OFF THE X87 STACK at the join - stays double, NO store-round)
        y_offset_sum = (double)offset_y / (double)master->volley_start_spread_adjustment + (double)master->weapon_offset_y;   // asm 0x55C153-0x55C15D (same x87 class)
        z_offset_sum = (float)((double)offset_z / (double)master->volley_start_spread_adjustment + (double)master->weapon_offset_z);   // asm 0x55C163-0x55C16D; the fstp m32 @0x55C173 = the intermediate float round
    }
    else
    {
        x_offset_sum = master->weapon_offset_x;                            // asm 0x55C12B ([ecx+15Ch] = @348; the raw x87 copy - stays double)
        y_offset_sum = master->weapon_offset_y;                            // asm 0x55C137 ([ecx+160h] = @352)
        z_offset_sum = master->weapon_offset_z;                            // asm 0x55C131/0x55C13D ([ecx+164h] = @356; the dword mov = the bit copy)
    }
    float muzzle_x = (float)(neg_sn * x_offset_sum + cs * y_offset_sum + (double)this->world_x);   // asm 0x55C177-0x55C186 (+@72; neg_sn = the float-rounded -sin per the var4 slot reload)
    float muzzle_y = (float)(cs * x_offset_sum + sn * y_offset_sum + (double)this->world_y);    // asm 0x55C18A-0x55C19D (+@76; cs/sn = the UNROUNDED x87 values - fxch/fmul off the stack, no reload)
    float muzzle_z = (float)((double)z_offset_sum + (double)this->world_z);       // asm 0x55C1A7-0x55C1B2 (+@80; the fld m32 @0x55C1A7 reloads the ROUNDED z_offset_sum)
    double in_range = sqrt((double)master->radius_x * (double)master->radius_x                  // asm 0x55C1B6-0x55C1C6 (rx^2+ry^2, fsqrt)
        + (double)master->radius_y * (double)master->radius_y)
        + (double)master->weapon_range + 6.0;                              // asm 0x55C1CC (+@324) / 0x55C1DA (+flt_659F3C = 6.0f); the store @0x55C1E0
    RGE_Missile_Object* missile = 0;
    if (master->volley_missile_id >= 0                                     // asm 0x55C1D2-0x55C1E4 (the flags persist across the fadd - test BEFORE)
        && master->volley_missile_id < this->owner->master_object_num)    // asm 0x55C1E6-0x55C1EC
    {
        RGE_Master_Static_Object* volley_master = this->owner->master_objects[master->volley_missile_id];   // asm 0x55C1F7 ([edx+ecx*4])
        missile = (RGE_Missile_Object*)volley_master->vfptr->make_new_obj(volley_master,   // asm 0x55C1FE (slot 12 = +0x30)
            (RGE_Player*)this->owner, muzzle_x, muzzle_y, muzzle_z);      // asm 0x55C1F1-0x55C1FB
        if (missile != 0)                                                  // asm 0x55C203-0x55C205
        {
            missile->RGE_Missile_Object::init_missile2(0, x, y, z, in_range,          // asm 0x55C207-0x55C278 (:2104 OWNED -> routes)
                this->attack_count, target);                              // asm 0x55C207-0x55C227 (the launcher = 0; attack_count @+368)
            missile->fired_from_id = this->id;                            // asm 0x55C27D-0x55C280 (@+388)
        }
    }
    if (missile == 0)                                                      // asm 0x55C22B (the 3-inbound fallback)
    {
        RGE_Master_Static_Object* normal_master = this->owner->master_objects[(unsigned __int16)master->missile_id];   // asm 0x55C235-0x55C242 (movsx word @+340)
        missile = (RGE_Missile_Object*)normal_master->vfptr->make_new_obj(normal_master,   // asm 0x55C248 (slot 12)
            (RGE_Player*)this->owner, muzzle_x, muzzle_y, muzzle_z);      // asm 0x55C23F-0x55C245
        if (missile != 0)                                                  // asm 0x55C24D-0x55C24F
            missile->RGE_Missile_Object::init_missile2(attacker, x, y, z, in_range,   // asm 0x55C251-0x55C278 (the launcher = the attacker arg)
                this->attack_count, target);                              // asm 0x55C251-0x55C275
    }
    notify(this->id, this->id, 512,                 // asm 0x55C29D (slot 120 = +0x1E0)
        RGE_UNITAI_ACTION_ATTACK, -1, 0);                                  // asm 0x55C28B-0x55C29A (p2 = -1 - the volley variant)
    return 1;                                                              // asm 0x55C2A3-0x55C2AA (the single return site)
}

// The TRIBE setup: the 5 extension clears (unitAIValue @+124,
// locked_down_count @+440, inside_garrison_count @+400 byte,
// user_released @+444 byte, berserker_timer @+448 float), the base Combat
// setup (HOOKED -> routes), the capture gate (owner->id @+160 == 0 AND
// the group not in {28 Holocron, 1 Herd, 42 Bridge, 20 Other, 21 Command
// Base, 0, 4 Wild Animal, 60 Dangerous Animal, 5 Monster} AND master id
// != 826 -> capture_flag @+376 = 1), type @+94 = 70, raider_build_countdown
// @+396 = 0, initUnitAI (slot 254 = +0x3F8), own_master @+430 = 0,
// current_volley_fire_amount @+432 = master's @+420, next_volley @+436 = 0,
// using_special_attack_animation @+437 = 0, the population attrs
// (gbg_isCivilianUnit slot 9 -> attributes[37] += 1.0f; else
// gbg_isMilitaryUnit slot 8 -> attributes[40] += 1.0f), the Jedi seed
// (group 50 -> attribute_amount_held @+84 = 100.0, attribute_type_held
// @+92 = 34 Force), attr_amt[0..5] = 0 (the 3 dword stores), decay_timer
// @+392 WORD = (WORD)__ftol(attributes[65] x 1000.0f) (flt_662B80 =
// 00 00 7A 44; the .c's (__int64) = the artifact - the asm stores AX),
// the town-bell inits (id/type/action/id2 = -1, flag = 0, x/y = -1.0f),
// the Building early-out (master_type 80 -> return 1), the build-cost sum
// (the inventory: id >= 0 signed word && flag == 1 -> += count, x3) ->
// add_attribute_num(owner, 98, za, 0) + (owner, 164, za, 0) (slot 32 =
// +0x80; za = the float). return 1. asm 0x55A110-0x55A31E; retn 14h.
int TRIBE_Combat_Object::setup(TRIBE_Master_Combat_Object* tobj, RGE_Player* obj_owner, float x, float y, float z)
{

    this->unitAIValue = 0;                                                // asm 0x55A132 (@+124)
    this->locked_down_count = 0;                                          // asm 0x55A135 (@+440)
    this->inside_garrison_count = 0;                                      // asm 0x55A13B (byte @+400)
    this->user_released = 0;                                              // asm 0x55A141 (byte @+444)
    this->berserker_timer = 0.0f;                                         // asm 0x55A147 (float @+448)
    RGE_Combat_Object::setup((RGE_Master_Combat_Object *)tobj, (RGE_Player *)obj_owner, x, y, z);   // asm 0x55A14D (HOOKED -> routes)
    if (this->owner->id == 0)                                             // asm 0x55A155-0x55A15B (@+160)
    {
        short group = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;                     // asm 0x55A160 (@+30)
        if (group != 28 && group != 1 && group != 42 && group != 20        // asm 0x55A164-0x55A180 (the jz chain -> the skip)
            && group != 21 && group != 0 && group != 4 && group != 60
            && group != 5 && ((TRIBE_Master_Combat_Object*)this->master_obj)->id != 826)                 // asm 0x55A199 (cmp word,33Ah = 826)
            this->capture_flag = 1;                                       // asm 0x55A1A1 (@+376)
    }
    this->type = 70;                                                      // asm 0x55A1AC (@+94 = 0x46)
    this->raider_build_countdown = 0;                                     // asm 0x55A1B0 (@+396)
    initUnitAI();                                       // asm 0x55A1B6 (slot 254 = +0x3F8)
    this->own_master = 0;                                                 // asm 0x55A1C1 (@+430)
    this->current_volley_fire_amount = ((TRIBE_Master_Combat_Object*)this->master_obj)->volley_fire_amount;   // asm 0x55A1C7-0x55A1CF (@+420)
    this->next_volley = 0;                                                // asm 0x55A1D5 (@+436)
    this->using_special_attack_animation = 0;                             // asm 0x55A1DB (@+437)
    if (gbg_isCivilianUnit())                           // asm 0x55A1E1 (slot 9 = +0x24)
        this->owner->attributes[37] += 1.0f;                              // asm 0x55A1F1-0x55A1FD ([eax+94h])
    else if (gbg_isMilitaryUnit())                      // asm 0x55A205-0x55A20E (slot 8 = +0x20)
        this->owner->attributes[40] += 1.0f;                              // asm 0x55A219-0x55A225 ([eax+0A0h])
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 50)                             // asm 0x55A22E-0x55A233 (Jedi)
    {
        this->attribute_amount_held = 100.0f;                             // asm 0x55A235 (@+84)
        this->attribute_type_held = 34;                                   // asm 0x55A23C (@+92 = 0x22)
    }
    this->attr_amt[0] = 0;                                                // asm 0x55A244-0x55A250 (the 3 dword stores @+380/384/388)
    this->attr_amt[1] = 0;
    this->attr_amt[2] = 0;
    this->attr_amt[3] = 0;
    this->attr_amt[4] = 0;
    this->attr_amt[5] = 0;
    this->decay_timer = (unsigned __int16)(int)((double)this->owner->attributes[65] * (double)1000.0f);   // asm 0x55A25F-0x55A270 (fld [eax+104h]; fmul flt_662B80 = 00 00 7A 44; __ftol; mov [esi+188h], ax)
    this->town_bell_target_id = -1;                                       // asm 0x55A27A (@+404)
    this->town_bell_target_type = -1;                                     // asm 0x55A280 (@+408)
    this->town_bell_action = -1;                                          // asm 0x55A286 (@+412)
    this->town_bell_target_id2 = -1;                                      // asm 0x55A28C (@+416)
    this->town_bell_flag = 0;                                             // asm 0x55A297 (byte @+401)
    this->town_bell_target_x = -1.0f;                                     // asm 0x55A29D (@+412)
    this->town_bell_target_y = -1.0f;                                     // asm 0x55A2A3 (@+416)
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->master_type == RGE_MASTER_TYPE_BUILDING)        // asm 0x55A2AC-0x55A2B0 (cmp byte 50h)
        return 1;                                                          // asm loc_55A316
    int cost = 0;                                                          // asm 0x55A2B2 (edx)
    for (size_t i = 0; i < _countof(((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory); ++i)   // asm 0x55A2BE-0x55A2D8 (ecx = 3; the stride 6)
    {
        if (((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].type >= 0                  // asm 0x55A2C3 (cmp [eax-4], bx; jl - the signed word)
            && ((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].flag == 1)            // asm 0x55A2C9 (cmp byte,1)
            cost += ((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].amount;           // asm 0x55A2CE-0x55A2D2 (movsx the amount word)
    }
    float za = (float)cost;                                                // asm 0x55A2DA-0x55A2E7 (fild/fstp)
    this->owner->vfptr->add_attribute_num(this->owner, 98, za, 0);       // asm 0x55A2EF-0x55A2F2 (slot 32 = +0x80)
    this->owner->vfptr->add_attribute_num(this->owner, 164, za, 0);      // asm 0x55A2FB-0x55A304 (slot 32)
    return 1;                                                              // asm 0x55A30D-0x55A313
}

// The attack-capability gate: !unit -> 1; the id ladder = the scan-set
// membership (the area-effect attackers: the three byte-indexed jump
// tables [192..277] / [603..633] / [637..700] + the outlier chains -
// byte_5600B4[86] / byte_560114[31] / byte_56013C[64], the scan bytes 0
// = jpt entry loc_55FF6B) -> the ally-blast scan; the default -> 1. THE
// SWITCH-TABLE BYTE COMPARISON at the /Fa gate: the rebuilt tables vs the
// originals. The scan = +(area_effect_range @+328 + 0.5f) around the
// unit (the ftol pairs, the map clamps - the check_placement_for_units
// form): the tile walk; per object: != this && master_type 70|80 &&
// object_state < RGE_OBJECT_STATE_KILLED && isAlly(owner, obj->owner->id) -> return 0; the
// exhausted scan -> 1. Exit paths: 0x5600A0 (1 - the def), 0x56009A (0 -
// the ally-blast). asm 0x55FE90-0x5600A6; retn 4.
unsigned __int8 TRIBE_Combat_Object::canAttackUnit(RGE_Static_Object* unit)
{

    if (unit == 0)                                                         // asm 0x55FE9D-0x55FE9F
        return 1;                                                          // asm def_55FEE1 (the jz target)
    switch (((TRIBE_Master_Combat_Object*)this->master_obj)->id)                                         // asm 0x55FEA4-0x55FF69 (the ladder)
    {
        case 192: case 203: case 249: case 277:                            // byte_5600B4[0, 11, 57, 85]
        case 500:                                                          // asm 0x55FEC9 (jz)
        case 502: case 508: case 514:                                      // asm 0x55FEE8-0x55FEF7 (the chains)
        case 517:                                                          // asm 0x55FEBC (jz)
        case 603: case 622: case 624: case 626: case 629: case 631: case 633:   // byte_560114[0, 19, 21, 23, 26, 28, 30]
        case 635:                                                          // asm 0x55FEBC region (jz)
        case 637: case 639:                                                // the loc_55FF40 chains
        case 691: case 693: case 695: case 698: case 700:                  // byte_56013C (the scan bytes)
        case 919:                                                          // asm 0x55FF25 (jz)
        case 923: case 989: case 991:                                      // asm 0x55FF49-0x55FF58 (the chains)
        case 1539: case 1541: case 1551: case 1553:                        // asm 0x55FF5A-0x55FF69 (the chains)
            break;                                                         // -> loc_55FF6B (the scan)
        default:
            return 1;                                                      // asm def_55FEE1
    }
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;
    double half_range = (double)master->area_effect_range + 0.5;           // asm 0x55FF6B-0x55FF71 (fld aer; fadd const_f_half)
    int scan_x0 = (int)((double)unit->world_x - half_range);               // asm 0x55FF77-0x55FF7C (fsub/__ftol)
    int scan_y0 = (int)((double)unit->world_y - half_range);               // asm 0x55FF81-0x55FF84
    int scan_x1 = (int)((double)unit->world_x + half_range);               // asm 0x55FF8D-0x55FF92 (fadd/__ftol)
    int scan_y1 = (int)((double)unit->world_y + half_range);               // asm 0x55FF9B-0x55FFA0
    RGE_Map* map = this->owner->world->map;                               // asm 0x55FFB0-0x55FFBA (world @+0x8C; map @+0x34)
    if (scan_x0 < 0)                                                       // asm 0x55FFC1-0x55FFC9
        scan_x0 = 0;
    if (scan_y0 < 0)                                                       // asm 0x55FFC5-region
        scan_y0 = 0;
    if (scan_x1 >= map->map_width)                                         // asm 0x55FFD5-0x55FFDD ([edx+8])
        scan_x1 = map->map_width - 1;
    if (scan_y1 >= map->map_height)                                        // asm 0x55FFE3-0x55FFEB ([edx+0Ch])
        scan_y1 = map->map_height - 1;
    if (scan_x0 > scan_x1)                                                 // asm 0x55FFF1-0x55FFF7
        return 1;                                                          // asm loc_56009D
    for (int tx = scan_x0; tx <= scan_x1; ++tx)                            // asm 0x560080-0x56008B (the OUTER walk = the columns)
    {
        for (int ty = scan_y0; ty <= scan_y1; ++ty)                        // asm 0x55FFFD-0x560012 (the inner walk = the rows)
        {
            RGE_Tile& tile = map->map_row_offset[ty][tx];                  // asm 0x560012 ([edx+0BF18h] + the stride 32)
            for (unsigned i = 0; i < tile.TileObject_Count; ++i)           // asm 0x560023/0x560064 ([esi+ecx+0Dh]; TileObject_Count @+13 - RE-READ per iteration)
            {
                RGE_Static_Object* obj = (RGE_Static_Object *)tile.Object_List[i];   // asm 0x560018 ([eax+ebx*4]; Object_List @tile+20, RGE_Static_Object **
                if (obj == (RGE_Static_Object *)this)                     // asm 0x56002E-0x560031
                    continue;
                unsigned __int8 obj_master_type = obj->master_obj->master_type;   // asm 0x560038 ([edx+4])
                if ((obj_master_type == RGE_MASTER_TYPE_COMBAT              // asm 0x56003B (cmp cl,46h)
                    || obj_master_type == RGE_MASTER_TYPE_BUILDING)         // asm 0x560040 (cmp cl,50h)
                    && obj->object_state < RGE_OBJECT_STATE_KILLED                                // asm 0x560045 (cmp byte [eax+58h],3; jnb -> skip)
                    && this->owner->vfptr->isAlly(this->owner, obj->owner->id))   // asm 0x560057-0x56005A (slot 9 = +0x24)
                    return 0;                                              // asm 0x56005F (jnz loc_56009D)
            }
        }
    }
    return 1;                                                              // asm loc_56009D-region (the exhausted scan)
}

// The owner-change notify (the capture-eject / gather-drop machinery).
// VOID; relation == 0 -> return; nullsub_1(player_id, relation) kept
// faithful (the ABI verified at the write gate). The garrison eject:
// inside_obj @+44 owned by player_id -> Building(80):
// unload_object(inside_obj, this, -1.0, -1.0); group 53: find_drop_location
// -> set_location + exit_obj (slot 85 = +0x154) + teleport (slot 42 =
// +0xA8, the double discarded) + the unitAI setState (slot +0xC4,
// stateValue byte @+361) + removeCurrentTarget; then exit_obj +
// destroy_obj (slot 56 = +0xE0) while inside_obj persists. The gather-drop:
// the master group == 53 -> the DOWNWARD objects loop (count-1 -> 0): the
// owner match -> find_drop_location -> found: the settle arm; not-found:
// exit_obj + destroy_obj. VOID return. asm 0x55E670-0x55E899; retn 8.
void TRIBE_Combat_Object::notify_of_relation(int player_id, unsigned __int8 relation)
{

    static void (__stdcall *const combat_nullsub_1)(int, unsigned __int8) = (void (__stdcall *)(int, unsigned __int8))0x00408FC0;
    combat_nullsub_1(player_id, relation);                                 // asm 0x55E681 (the faithful no-op; nullsub_1 @0x408FC0 = retn 8)
    if (relation == 0)                                                     // asm 0x55E686-0x55E688
        return;
    TRIBE_Building_Object* inside = (TRIBE_Building_Object*)this->inside_obj;   // asm 0x55E68E (@+44)
    if (inside != 0 && inside->owner->id == player_id)                     // asm 0x55E69E-0x55E6A7 (@+160)
    {
        if (inside->master_obj->master_type == RGE_MASTER_TYPE_BUILDING)   // asm 0x55E6AD-0x55E6B4 (cmp byte 50h)
            TRIBE_Building_Object__unload_object((TRIBE_Building_Object *)inside, (RGE_Static_Object *)this, -1.0f, -1.0f);   // asm 0x55E6C3 (the direct call)
        else if (inside->master_obj->object_group == 53)                   // asm 0x55E6CD-0x55E6D1 (cmp bx = 53)
        {
            float drop_x = 0.0f;
            float drop_y = 0.0f;
            if (RGE_Static_Object__find_drop_location((RGE_Static_Object *)inside, -1,   // asm 0x55E6FD (:2212 OWNED -> routes)
                    &drop_x, &drop_y, (RGE_Master_Static_Object *)this->master_obj, (RGE_Static_Object *)this,
                    inside->world_x, inside->world_y,                      // asm 0x55E6E0-0x55E6EC (@+72/76)
                    inside->master_obj->radius_x, inside->master_obj->radius_y))   // asm 0x55E6DA-0x55E6E3 (@+60/64)
            {
                RGE_Static_Object::set_location(inside->world_x,    // asm 0x55E714 (:2216)
                    inside->world_y, inside->world_z);                     // asm 0x55E706-0x55E712 (@+72/76/80)
                exit_obj();                             // asm 0x55E71D (slot 85 = +0x154)
                teleport(drop_x, drop_y,              // asm 0x55E735 (slot 42 = +0xA8; the double discarded; the .c's player_id/relation render = the find_drop_location out-buffer slot labels - the arg-slot reuse artifact)
                    inside->world_z);                                      // asm 0x55E723-0x55E732 (@+80)
                if (RGE_Static_Object::unitAI())   // asm 0x55E743-0x55E746
                {
                    unsigned __int8 state = RGE_Static_Object::unitAI()->stateValue;   // asm 0x55E74F (byte @+361)
                    RGE_Static_Object::unitAI()->vfptr->setState(   // asm 0x55E769 (slot +0xC4)
                        RGE_Static_Object::unitAI(), state);
                    UnitAIModule__removeCurrentTarget(RGE_Static_Object::unitAI());   // asm 0x55E778 (:501)
                }
            }
        }
        if (this->inside_obj != 0)                                        // asm 0x55E77D-0x55E782 (the persist check)
        {
            exit_obj();                                 // asm 0x55E788 (slot 85)
            destroy_obj();                              // asm 0x55E792 (slot 56 = +0xE0)
        }
    }
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 53)                             // asm 0x55E79B-0x55E79F (the gather-drop)
    {
        RGE_New_Object_List* list = this->objects;                        // asm 0x55E7A5 (@+48)
        int count = 0;
        if (list != 0)                                                     // asm 0x55E7A8-0x55E7AC
            count = list->Number_of_objects;                               // asm 0x55E7AC (@+4)
        for (int i = count - 1; i >= 0; --i)                               // asm 0x55E7AF-0x55E7B4 (the DOWNWARD walk)
        {
            RGE_Static_Object* obj = this->objects->List[i];          // asm 0x55E7BF ([edx+ebx*4])
            if (obj->owner->id != player_id)                               // asm 0x55E7C5-0x55E7CB (@+160)
                continue;
            float drop_x = 0.0f;
            float drop_y = 0.0f;
            if (RGE_Static_Object::find_drop_location(-1,   // asm 0x55E7F7 (:2212)
                    &drop_x, &drop_y, (RGE_Master_Static_Object *)obj->master_obj, (RGE_Static_Object *)obj,
                    this->world_x, this->world_y,                        // asm 0x55E7D4-0x55E7DE (@+72/76)
                    ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_x, ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_y))   // asm 0x55E7D7-0x55E7DD (@+60/64)
            {
                RGE_Static_Object__set_location((RGE_Static_Object *)obj, this->world_x,   // asm 0x55E80E (:2216)
                    this->world_y, this->world_z);                       // asm 0x55E800-0x55E80C
                obj->exit_obj();                                 // asm 0x55E817 (slot 85)
                obj->teleport( drop_x, drop_y,                  // asm 0x55E82F (slot 42; the .c's player_id/relation render = the out-buffer slot labels)
                    this->world_z);                                       // asm 0x55E81D-0x55E82C (@+80)
                if (RGE_Static_Object__unitAI((RGE_Static_Object *)obj))     // asm 0x55E839-0x55E840
                {
                    unsigned __int8 state = RGE_Static_Object__unitAI((RGE_Static_Object *)obj)->stateValue;   // asm 0x55E849
                    RGE_Static_Object__unitAI((RGE_Static_Object *)obj)->vfptr->setState(   // asm 0x55E863
                        RGE_Static_Object__unitAI((RGE_Static_Object *)obj), state);
                    UnitAIModule__removeCurrentTarget(RGE_Static_Object__unitAI((RGE_Static_Object *)obj));   // asm 0x55E872 (:501)
                }
            }
            else                                                           // asm 0x55E879
            {
                obj->exit_obj();                                 // asm 0x55E87D (slot 85)
                obj->destroy_obj();                              // asm 0x55E887 (slot 56)
            }
        }
    }
}

// The TRIBE setup_read: the two clears only (unitAIValue @+124,
// user_released @+444 - vs setup's five, faithful); the base Combat
// setup_read (HOOKED -> routes); type @+94 = 70; current_volley_fire_amount
// @+432 = master's @+420; the stream: next_volley(1)/using_special(1)/
// own_master(1) -> IF own_master: the tier byte -> 70: operator_new(0x1C8) +
// TRIBE_Master_Combat_Object2(infile, sprites, sounds, 1) (the push labels =
// the right-to-left artifact; the census order sprites @+44/sounds @+3C) /
// 80: operator_new(0x228) + TRIBE_Master_Building_Object2(...) / the alloc
// fail -> master_obj = 0 faithful; else master_obj unchanged. attr_amt 6x(2);
// decay_timer(2); raider_build_countdown(4); locked_down_count(4);
// inside_garrison_count(1); the scratch(4) == 1 -> initUnitAI (slot 254) +
// unitAI->load (the UnitAIModule slot 2); the town-bell ladder
// flag(1)/id(4)/x(4)/y(4)/id2(4)/type(4)/action(4); berserker_timer(4
// float); num_builders(1)/num_healers(1). All widths sizeof-exact. The SEH
// chunk 0x644A10 (the own-master alloc unwind). return 1.
// asm 0x55A330-0x55A578; retn 8.
int TRIBE_Combat_Object::setup_read(int infile, RGE_Game_World* gworld)
{

    this->unitAIValue = 0;                                                // asm 0x55A358 (@+124)
    this->user_released = 0;                                              // asm 0x55A35B (byte @+444)
    RGE_Combat_Object::setup_read(infile, gworld);   // asm 0x55A361 (HOOKED -> routes)
    this->type = 70;                                                      // asm 0x55A369 (@+94)
    this->current_volley_fire_amount = ((TRIBE_Master_Combat_Object*)this->master_obj)->volley_fire_amount;   // asm 0x55A36D-0x55A377 (@+420)
    rge_read(infile, &this->next_volley, sizeof(this->next_volley));     // asm 0x55A37D-0x55A383 (1)
    rge_read(infile, &this->using_special_attack_animation, sizeof(this->using_special_attack_animation));   // asm 0x55A388-0x55A392 (1)
    rge_read(infile, &this->own_master, sizeof(this->own_master));       // asm 0x55A397-0x55A3A3 (1)
    if (this->own_master != 0)                                            // asm 0x55A3A8-0x55A3AC
    {
        unsigned __int8 tier = 0;                                          // asm 0x55A3B2-0x55A3BA (the gworld scratch reuse)
        rge_read(infile, &tier, sizeof(tier));                             // asm 0x55A3B4-0x55A3BA (1)
        if (tier == 70)                                                    // asm 0x55A3C3-0x55A3C5 (cmp 46h)
        {
            TRIBE_Master_Combat_Object* built = (TRIBE_Master_Combat_Object*)operator_new_internal(sizeof(TRIBE_Master_Combat_Object));   // asm 0x55A3C7-0x55A3D1 (push 1C8h; sizeof = 456 walked)
            if (built != 0)                                                // asm 0x55A3D8-0x55A3DA
                TRIBE_Master_Combat_Object__TRIBE_Master_Combat_Object2(built, infile,   // asm 0x55A3F6 (:4227-region)
                    this->owner->world->sprites, this->owner->world->sounds, 1);   // asm 0x55A3E0-0x55A3F4 (sprites @+44/sounds @+3C; do_setup = 1)
            else
                built = 0;                                                 // asm 0x55A43B path
            this->master_obj = (RGE_Master_Static_Object*)built;
        }
        else if (tier == 80)                                               // asm 0x55A3FD-0x55A3FF (cmp 50h)
        {
            TRIBE_Master_Building_Object* built = (TRIBE_Master_Building_Object*)operator_new_internal(sizeof(TRIBE_Master_Building_Object));   // asm 0x55A401-0x55A40B (push 228h; sizeof = 552 walked)
            if (built != 0)                                                // asm 0x55A412-0x55A414
                TRIBE_Master_Building_Object__TRIBE_Master_Building_Object2(built, infile,   // asm 0x55A434
                    this->owner->world->sprites, this->owner->world->sounds, 1);   // asm 0x55A41E-0x55A432
            else
                built = 0;                                                 // asm 0x55A43B path
            this->master_obj = (RGE_Master_Static_Object*)built;
        }
    }
    for (size_t i = 0; i < _countof(this->attr_amt); ++i)                 // asm 0x55A448-0x55A462 (6 x the stride 2)
        rge_read(infile, &this->attr_amt[i], sizeof(this->attr_amt[i])); // (2)
    rge_read(infile, &this->decay_timer, sizeof(this->decay_timer));     // asm 0x55A464-0x55A46E (2 @+392)
    rge_read(infile, &this->raider_build_countdown, sizeof(this->raider_build_countdown));   // asm 0x55A473-0x55A47D (4 @+396)
    rge_read(infile, &this->locked_down_count, sizeof(this->locked_down_count));   // asm 0x55A482-0x55A48C (4 @+440)
    rge_read(infile, &this->inside_garrison_count, sizeof(this->inside_garrison_count));   // asm 0x55A491-0x55A49B (1 @+400)
    int init_ai = 0;                                           // asm 0x55A4A0-0x55A4A8 (the infile-scratch reuse)
    rge_read(infile, &init_ai, sizeof(init_ai));                           // asm 0x55A4A0-0x55A4A8 (4)
    if (init_ai == 1)                                                      // asm 0x55A4AD-0x55A4B2
    {
        initUnitAI();                                   // asm 0x55A4B8 (slot 254 = +0x3F8)
        if (this->unitAIValue != 0)                                       // asm 0x55A4BE-0x55A4C3 (@+124)
            this->unitAIValue->vfptr->load(this->unitAIValue, infile);   // asm 0x55A4C8 (the UnitAIModule slot 2 = +8)
    }
    rge_read(infile, &this->town_bell_flag, sizeof(this->town_bell_flag));   // asm 0x55A4CB-0x55A4D5 (1 @+401)
    rge_read(infile, &this->town_bell_target_id, sizeof(this->town_bell_target_id));   // asm 0x55A4DA-0x55A4E4 (4 @+404)
    rge_read(infile, &this->town_bell_target_x, sizeof(this->town_bell_target_x));   // asm 0x55A4E9-0x55A4F3 (4 @0x1A4 = +420)
    rge_read(infile, &this->town_bell_target_y, sizeof(this->town_bell_target_y));   // asm 0x55A4F8-0x55A502 (4 @0x1A8 = +424)
    rge_read(infile, &this->town_bell_target_id2, sizeof(this->town_bell_target_id2));   // asm 0x55A507-0x55A511 (4 @+416)
    rge_read(infile, &this->town_bell_target_type, sizeof(this->town_bell_target_type));   // asm 0x55A516-0x55A520 (4 @0x198 = +408)
    rge_read(infile, &this->town_bell_action, sizeof(this->town_bell_action));   // asm 0x55A525-0x55A52F (4 @0x19C = +412)
    rge_read(infile, &this->berserker_timer, sizeof(this->berserker_timer));   // asm 0x55A534-0x55A53E (4 float @+448)
    rge_read(infile, &this->num_builders, sizeof(this->num_builders));   // asm 0x55A543-0x55A54D (1 @+428)
    rge_read(infile, &this->num_healers, sizeof(this->num_healers));     // asm 0x55A552-0x55A55C (1 @+429)
    return 1;                                                              // asm 0x55A568-0x55A575
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::create_own_master - the own-master factory.
// Original: @ 0x0055F350 (idb_functions.h:4043). Range [0x55F350,
// 0x55F390), int, __thiscall this-only. Decode (asm 0x55F350-0x55F384):
// if own_master (@+430, u8) -> 1; the master_obj->vfptr->make_new_master
// dispatch (the MASTER vtbl slot 13 = +0x34 - the sec 15.2 master-tier
// vtbl; the idb member returns RGE_Master_Static_Object* - the pointer
// form, NO int pun); null -> return 0; else master_obj = the new master
// (the base->derived downcast: the factory identity - make_new_master
// called on the Combat-tier master returns the same-tier own-master),
// own_master = 1, return 1. Exit paths: 0x55F363 (1 - the already),
// 0x55F371 (0 - the make's null), 0x55F384 (1). Callers:
// TRIBE_Player__open_and_close_gates, TRIBE_Trigger_Effect__update.
// ----------------------------------------------------------------------------
int TRIBE_Combat_Object::create_own_master()
{

    if (this->own_master != 0)                                                  // asm 0x55F353-0x55F35B
        return 1;                                                                // asm 0x55F35D-0x55F363
    RGE_Master_Static_Object* created = ((TRIBE_Master_Combat_Object*)this->master_obj)->vfptr->make_new_master(((TRIBE_Master_Combat_Object*)this->master_obj));   // asm 0x55F364-0x55F36D (slot 13 = +0x34; the idb member = the RGE_Master_Static_Object* return)
    if (created == 0)                                                            // asm 0x55F36C-0x55F371
        return 0;
    this->master_obj = (RGE_Master_Static_Object*)created;
    this->own_master = 1;                                                       // asm 0x55F37A
    return 1;                                                                    // asm 0x55F375-0x55F384
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::exit_obj - the garrison-exit bookkeeping.
// Original: @ 0x0055C980 (idb_functions.h:4010). Range [0x55C980,
// 0x55C9FC), void, __thiscall this-only. DATA XREF: BOTH the
// TRIBE_Combat and TRIBE_Building vftables - the hook covers the
// Building-tier dispatch. Decode: inside_obj @+44; remove_obj (the
// Static vtbl slot 87 = +0x15C); the THREE inside_obj re-read gates
// (the container may release during the call); the master_type >= 70
// branch: garrisoned_count (slot 162 = +0x288 - OUR hook routes; the AL
// read = the u8 truncation) vs the container's inside_garrison_count
// @+400 (the .c's v2[2].tile render = the base-pointer artifact; the asm
// pins [esi+190h]): count > inside -> inside = 0, else inside -= count;
// the master_type == 80 branch: unexplore_terrain (slot 89 = +0x164,
// idb_types.h:4049 arg-for-arg); raider_build_countdown @+396 = 0.
// Exit paths: ONE shared epilogue (0x55C9FA).
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::exit_obj()
{

    RGE_Static_Object* inside = (RGE_Static_Object*)this->inside_obj;           // asm 0x55C984 (@+44; the idb->class result cast)
    if (inside == 0)                                                             // asm 0x55C987-0x55C989
        return;
    inside->remove_obj((RGE_Static_Object*)this);                                // asm 0x55C98B-0x55C990 (slot 87 = +0x15C; the named virtual on the converted base)
    if ((RGE_Static_Object*)this->inside_obj == inside)                                             // asm 0x55C996-0x55C999 (the re-read gate 1)
        return;
    if (inside->master_obj->master_type >= RGE_MASTER_TYPE_COMBAT)               // asm 0x55C99E-0x55C9A2 (jb skips < 70)
    {
        TRIBE_Combat_Object* container = (TRIBE_Combat_Object*)inside;            // the downcast - the master_type >= 70 gate = the runtime evidence
        unsigned __int8 garrisoned = (unsigned __int8)garrisoned_count();   // asm 0x55C9A4-0x55C9AE (slot 162 = +0x288; the AL read)
        if (garrisoned > container->inside_garrison_count)                        // asm 0x55C9AE-0x55C9B4 (cmp al, cl; jbe -> the subtract arm)
            container->inside_garrison_count = 0;                                 // asm 0x55C9B8-0x55C9BB
        else
            container->inside_garrison_count -= garrisoned;                       // asm 0x55C9C1-0x55C9C3 (sub cl, al)
    }
    if ((RGE_Static_Object*)this->inside_obj == inside)                                             // asm 0x55C921-0x55C9CC (the re-read gate 2)
        return;
    if (inside->master_obj->master_type == RGE_MASTER_TYPE_BUILDING)             // asm 0x55C9CE-0x55C9D5 (cmp 50h)
        inside->unexplore_terrain((RGE_Player*)this->owner, 0, 5, 0);            // asm 0x55C9D7-0x55C9E5 (slot 89 = +0x164; (owner, u8 0, int 5, int 0) arg-for-arg; the dual-naming owner cast)
    if ((RGE_Static_Object*)this->inside_obj == inside)                                             // asm 0x55C936-0x55C9EE (the re-read gate 3)
        return;
    this->raider_build_countdown = 0;                                           // asm 0x55C9F0 (@+396)
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::add_obj - the volley balance + the garrison-sprite
// swap. Original: @ 0x0055EC20 (idb_functions.h:4034). Range [0x55EC20,
// 0x55ECC0), void, __thiscall + 1 stack arg. DATA XREF: both vftables +
// the Building add_obj forwarder. Decode: if the TARGET's master_type ==
// 70: the volley balance (the add_volley_info twin - the divisor-float/
// gate-double split: calc_volley_base_info(this) fst m32 store-rounds the
// DIVISOR (rule (e)) while the gate fcomp's the UNROUNDED st0 - test
// ah,41h; jnz skips {<=0,NaN}, the literal > MATCH row); the target's
// calc fdiv by the rounded m32 divisor, fadd the float field @+432, ONE
// fstp store-round. The base RGE_Static_Object::add_obj (OWNED - the
// qualified member routes). The garrison-sprite swap: master->garrison_
// sprite @+452, objects @+48 Number_of_objects == 1, the master id !=
// 319 (the exemption - the registry candidate), remove_sprite, then
// add_sprite with the FRESH garrison_sprite re-read (asm 0x55EC9C) and
// order 90 (0x5A). Exit paths: ONE shared epilogue (0x55ECAD).
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::add_obj(RGE_Static_Object* target)
{

    if (target->master_obj->master_type == RGE_MASTER_TYPE_COMBAT)               // asm 0x55EC28-0x55EC2F (cmp 46h)
    {
        double ownBase = TRIBE_Combat_Object::calc_volley_base_info();       // asm 0x55EC31-0x55EC38 (the constant - routes into calc_volley_base_info_new)
        float divisor = (float)ownBase;                                           // asm 0x55EC38 fst m32 (rule (e) - the divisor)
        if (ownBase > 0.0)                                                        // asm 0x55EC3C-0x55EC47 (the UNROUNDED st0 gate; the literal > MATCH row)
            this->current_volley_fire_amount =                                   // asm 0x55EC4B-0x55EC5A (fdiv m32; fadd m32; the ONE fstp store-round)
                this->current_volley_fire_amount
                + ((TRIBE_Combat_Object*)target)->calc_volley_base_info() / divisor;   // the cast carries the master_type gate as the runtime evidence
    }
    ((RGE_Static_Object*)this)->RGE_Static_Object::add_obj(target);              // asm 0x55EC60-0x55EC63 (the QUALIFIED member - HOOKED -> routes)
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;                        // asm 0x55EC68 (@+20)
    RGE_Sprite* garrisonSprite = master->garrison_sprite;                          // asm 0x55EC6B (@+452; the Building census)
    if (garrisonSprite != 0)                                                      // asm 0x55EC6E-0x55EC73
    {
        RGE_New_Object_List* objects = this->objects;                             // asm 0x55EC75 (@+48)
        if (objects != 0 && objects->Number_of_objects == 1                        // asm 0x55EC7A-0x55EC80 (@+4)
            && master->id != 319)                                                  // asm 0x55EC82-0x55EC88 (cmp 13Fh - the exemption; the registry candidate)
        {
            RGE_Active_Sprite_List__remove_sprite(this->sprite_list, garrisonSprite);   // asm 0x55EC8A-0x55EC8E (the DIRECT proc - the constant form)
            RGE_Active_Sprite_List__add_sprite(this->sprite_list, master->garrison_sprite, 90, 0, 0, 0);   // asm 0x55EC93-0x55ECA8 (the FRESH garrison_sprite re-read at 0x55EC9C; order 90 = 0x5A)
        }
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::heal - the re-target/aware heal builder (the
// builder-family skeleton). Original: @ 0x0055CD30 (idb_functions.h:4013;
// the .lst proc NAMED heal2 - the idb name = heal, the heal/heal2 alias
// per the recount; heal2_new owns the OTHER body @0x55E000). Range
// [0x55CD30, 0x55CEB6), int, __thiscall + 2 stack args. DATA XREF: both
// vftables. The SEH chunk 0x644A90 = the allocation-unwind fold (the
// Heal alloc). Decode: the target = RGE_Game_World::object(owner->world
// @+0x8C, oID); null -> return 0 (the eax passthrough). THE ACCEPTED
// NO-OP: !unconditional && have_action (@+0x13C) == 1 && get_target_obj
// (slot 20 = +0x50) == target && type (slot 6 = +0x18) == 105
// RGE_ACTION_TYPE_HEAL -> return 1, nothing done (loc_55CEA0). The
// re-drive: have_action + type RE-READ fresh (the list-update semantics):
// both -> the work arm (the third get_action re-read; the work slot 13 =
// +0x34, (target, world_x/y/z @+72/76/80)) -> return 1; else the create
// arm: getTask (slot 233 = +0x3A4, (target, x, y, z, -1)) -> null ->
// return 0; operator_new(sizeof(TRIBE_Action_Heal) = 64 walked,
// idb_types.h:34144-34164 - the base Action mirror, zero extension) +
// the guarded TRIBE_Action_Heal2 ctor (the idb :4149, arg-for-arg;
// UNOWNED - the original executes); the alloc/ctor fail -> return 0;
// delete_list + set_only_action (slot 231 = +0x39C) -> return 1. Exit
// paths: 0x55CD74 (0), 0x55CE3B (0), 0x55CE87 (0), 0x55CEB6 (1).
// ----------------------------------------------------------------------------
int TRIBE_Combat_Object::heal(int oID, int unconditional)
{

    RGE_Static_Object* target = (RGE_Static_Object*)RGE_Game_World__object((RGE_Game_World*)this->owner->world, oID);   // asm 0x55CD4F-0x55CD58 (world @+0x8C; the idb->class result cast)
    if (target == 0)                                                             // asm 0x55CD5F-0x55CD61
        return 0;                                                                // asm 0x55CD74 (the eax passthrough = 0)
    if (unconditional == 0                                                       // asm 0x55CD7B-0x55CD7D
        && RGE_Action_List__have_action(this->actions) == 1                      // asm 0x55CD7F-0x55CD8C (actions @+0x13C)
        && RGE_Action_List__get_action(this->actions)->vfptr->get_target_obj(RGE_Action_List__get_action(this->actions)) == (RGE_Static_Object*)target   // asm 0x55CD8E-0x55CDA2 (slot 20 = +0x50; the get_action re-read; the class->idb compare cast - the shipped builder-family form)
        && RGE_Action_List__get_action(this->actions)->vfptr->type(RGE_Action_List__get_action(this->actions)) == RGE_ACTION_TYPE_HEAL)   // asm 0x55CDA4-0x55CDBA (slot 6 = +0x18; 105)
        return 1;                                                                // asm loc_55CEA0 (the accepted no-op - nothing done)
    if (RGE_Action_List__have_action(this->actions) == 1                         // asm 0x55CDC3-0x55CDCD (the FRESH re-read)
        && RGE_Action_List__get_action(this->actions)->vfptr->type(RGE_Action_List__get_action(this->actions)) == RGE_ACTION_TYPE_HEAL)   // asm 0x55CDCF-0x55CDE5 (the fresh re-read)
    {
        RGE_Action* action = RGE_Action_List__get_action(this->actions);          // asm 0x55CDED-0x55CDF5 (the third re-read)
        action->vfptr->work(action, (RGE_Static_Object*)target,                // asm 0x55CDF7-0x55CE03 (slot 13 = +0x34; the class->idb arg cast)
            target->world_x, target->world_y, target->world_z);                    // (@+72/76/80)
        return 1;                                                                // asm 0x55CE06 -> loc_55CEA0
    }
    RGE_Task* task = getTask((RGE_Static_Object*)target, // asm 0x55CE0B-0x55CE1E (slot 233 = +0x3A4; the class->idb arg cast)
        target->world_x, target->world_y, target->world_z, -1);
    if (task == 0)                                                               // asm 0x55CE26-0x55CE28
        return 0;                                                                // asm 0x55CE3B (the eax passthrough = 0)
    TRIBE_Action_Heal* heal = (TRIBE_Action_Heal*)operator_new_internal(sizeof(TRIBE_Action_Heal));   // asm 0x55CE3E-0x55CE45 (push 40h = 64 walked)
    __try
    {
        if (heal != 0)                                                           // asm 0x55CE4C-0x55CE56
            heal = (TRIBE_Action_Heal*)TRIBE_Action_Heal__TRIBE_Action_Heal2(heal, (RGE_Action_Object*)this, task, target);   // asm 0x55CE58-0x55CE5D (the idb :4149, arg-for-arg; the verified-ladder obj cast; UNOWNED - the original executes)
        else
            heal = 0;                                                            // asm 0x55CE66
    }
    __except (operator_delete_internal(heal), EXCEPTION_CONTINUE_SEARCH)          // asm the chunk 0x644A90
    {
    }
    if (heal == 0)                                                               // asm 0x55CE68-0x55CE72
        return 0;                                                                // asm 0x55CE87
    RGE_Action_List__delete_list(this->actions);                                 // asm 0x55CE8A-0x55CE90
    set_only_action((RGE_Action*)heal);                       // asm 0x55CE95-0x55CE9A (slot 231 = +0x39C)
    return 1;                                                                    // asm loc_55CEA0-0x55CEB6
}

// THE EXPL_DROID BAKE externs (expldroid.cpp - the suicide-attack-unit list
// loaded from the txt; the AT1 form)
extern bool expl_installed;
extern bool __fastcall is_not_expl(__int16 id);
extern void __stdcall increment_units_killed(RGE_Static_Object* obj);   // casts.cpp:826 - the UNIT_EXTRA kills++ (the on_unit_killed bake)

#pragma float_control(precise, on, push)
// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::attack3 - the volley orchestrator. PASS 2 - THE
// RESTRUCTURE on the suite-verified Pass-1 baseline (the .c-unreliability
// override: the decode = the .lst/binary ONLY, the .c disabled; the Pass-1
// aligned transcription = the VCS diff reference). Original:
// @ 0x0055BE20 [0x55BE20, 0x55C0B2), u8, __thiscall + 2 stack
// args (retn 8). DATA XREF: both TRIBE vftables.
// Decode: the suicide gate (the EXPL3 bake - <EXPL_DROID>) -> the slot-45
// flash (THIS->owner, 112, the result DISCARDED) + the slot-57 die_die_die
// -> 0; the missile gating -> the attack4 CONSTANT (the entry -> E9 -> the
// trampoline -> the member); the volley bookkeeping (the cvf ftol, the
// firstShot flag on next_volley == 0, the signed min-clamp, the count, the
// {32,49} DIRECT jumps to the count arm - NO roll, NO compare; the
// spread-gate roll ((rand*2)/RAND_MAX_INTERNAL + 1 - the magic-imul
// 80010003h form, the scripted-exact /32767; the literal > MATCH rows -
// the jz arms fire on the ordered >0, NaN falls to the roll-1 arm), the
// count arm (shots = count, next_volley = 0) vs the partial arm
// (attack_timer = 0.05f, next_volley += roll byte-wrap, shots = roll), the
// firstShot shots-1); the fire block (THE RECEIVER = TARGET->
// OWNER - asm 0x55BFA3, vs the suicide flash's THIS->owner at 0x55BE51;
// the make_new_object(112) flash CAPTURED, the group-36 Cannon double-hold
// on the created object's attribute_amount_held @+84 - the exact x87
// doubling; the fan: the two 53-bit rand chains (rand x spread x
// flt_654CC8 - spread x 0.5, the fsubp roll-minus-half order, ONE fstp m32
// store-round; flt_654CC8 = float32 1/32767, bytes 00 01 00 38),
// target_z = the target master radius_z * 0.5 + world_z) -> the
// volley_attack CONSTANT (8 stack args, idb_functions.h:4003; the .lst
// frame label 'in_range' = IDA's mislabel of arg5 offset_x); the tail:
// !firstShot || missile_id < 0 -> 0 (the shared exit = the OR form), else
// the attack4 CONSTANT.
// Exit paths: loc_55BE73 (0 - shared, 4 inbounds), 0x55BEAD (the early
// attack4), 0x55C0B2 (the tail attack4).
// THE STAGE MAP (each stage = an asm dispatch region; the brace depth at
// every stage boundary = the function depth 1):
//   S0 [0x55BE20-0x55BE3B] the head: the scratch inits + the null check
//   S1 [0x55BE3D-0x55BE73] the suicide gate -> the flash/die -> 0
//   S2 [0x55BE7E-0x55BEAD] the missile gating -> the early attack4
//   S3 [0x55BEB0-0x55BF86] the bookkeeping: the arms + the firstShot dec
//   S4 [0x55BF8A-0x55BF9D] the fire gate
//   S5 [0x55BFA3-0x55BFDC] the flash block
//   S6 [0x55BFDE-0x55C07B] the fan loop
//   S7 [0x55C081-0x55C0B2] the tail -> the attack4
// THE RESTRUCTURES (the truth-table-proven joins; the value semantics
// UNCHANGED from Pass 1 - the receivers, the chains, the constants, the
// bake byte-identical source):
//   R1 (S2): the mixed-target jumps (BE86 jge -> continue; BE90 jl ->
//      attack4; BE98 jl -> continue; the >= fall -> attack4) merged into
//      the negative compound. THE 4-ROW TRUTH TABLE:
//        mi >= 0               -> continue (asm: BE86 jge)
//        mi < 0, volley < 0    -> attack4  (asm: BE90 jl)
//        mi < 0, volley >= num -> attack4  (asm: the BE98 fall)
//        mi < 0, volley < num  -> continue (asm: BE98 jl)
//   R2 (S3): the count-arm join loc_55BF56 (inbound: the {32,49} direct
//      jumps; the roll >= count fall) = the same two stores - the
//      duplicated-assignment arms (the shared-join rendering;
//      value-identical - the compiler merges or duplicates).
//   R3 (S4): CORRECTED 2026-12-02 (the A/B desync - the extra muzzle
//      flash, the unit-79/tgt-14099 class): the fire gate = TWO GATES
//      SELECTED BY firstShot - the jz at BF83 (firstShot == 0) jumps
//      straight to BF97 (the shots test); the missile_id test at BF8A-95
//      runs ONLY on the firstShot == 1 fall-through (and the
//      maxAttacks == 0 jmp at BEC0):
//        firstShot == 1: mi >= 0            -> fire           (asm: BE95 jge)
//                        mi < 0, shots > 0  -> fire           (asm: the BF95 fall)
//                        mi < 0, shots <= 0 -> skip to S7     (asm: BF9D jle)
//        firstShot == 0: shots > 0          -> fire (mi NOT consulted)
//                        shots <= 0         -> skip to S7     (asm: BF9D jle)
//      (the prior render merged both columns into `mi >= 0 || shots > 0`,
//      which fired the flash for firstShot == 0 / mi >= 0 / shots <= 0
//      calls the vanilla skips)
//   R4 (S6): the guard (BFDE-BFE4) + the dec/jnz do-while (C07A-C07B) =
//      the counted for form - THE REDUNDANT-GUARD COLLAPSE (the outer
//      test subsumed by the loop condition; shots <= 0 = the loop
//      condition's first-false exit = the same skip path; N iterations =
//      2N rand draws either way).
//   R5 (S7): C088 jz + C099 jl -> the SHARED exit loc_55BE73 = the OR
//      compound (the connective follows the target).
// THE SLOT-REUSE NOTES (value-invisible, the asm's own): the offset_x slot
// holds the shot count then the x-offset float; the target-arg slot = the
// rand stashes; the attacker-arg slot = the y-offset scratch. The
// float_control(precise) bracket + the flt_654CC8 hex-float const carry
// over from Pass 1 (the fold-proof form - the template rule C).
// ----------------------------------------------------------------------------
unsigned __int8 TRIBE_Combat_Object::attack4(RGE_Static_Object* target, RGE_Combat_Object* attacker)
{

    // S0 - the head: the scratch inits + the null check.
    int shots = 0;                                             // asm 0x55BE2E (offset_x @P+10h init 0)
    bool firstShot = false;                                    // asm 0x55BE36 (var_5 @P+Fh init 0)

    if (target == 0)                                           // asm 0x55BE2A-0x55BE3B (test edi,edi; jz)
        return 0;                                              // asm loc_55BE73 (the shared zero-return)

    // S1 - the suicide gate (the EXPL_DROID bake).
    TRIBE_Master_Combat_Object* master = (TRIBE_Master_Combat_Object*)this->master_obj;    // asm 0x55BE3D (ebp = [esi+14h])
    if ((expl_installed ? !is_not_expl(master->id)                              // asm 0x55BE40-0x55BE46 (cmp word ptr [ebp+18h], 4D7h = 1239 - the vanilla sentinel)
         : master->id == 1239u)
        && this->object_state == RGE_OBJECT_STATE_ACTIVE)                                            // asm 0x55BE48-0x55BE4C (cmp byte ptr [esi+58h], 2)
    {
        this->owner->vfptr->make_new_object(this->owner, 112,                 // asm 0x55BE4E-0x55BE63 (slot 45 = +0xB4; the result DISCARDED; 112 = the REGISTRY CANDIDATE)
            this->world_x, this->world_y, this->world_z, 0);
        die_die_die();                                       // asm 0x55BE69-0x55BE6D (slot 57 = +0xE4 - OUR hook routes)
        return 0;                                                               // asm loc_55BE73
    }

    // S2 - the missile gating (RESTRUCTURE R1 - the truth-table merge; the
    // non-missile / volley-invalid units delegate to attack4 and return
    // its result).
    if (master->missile_id < 0                                  // asm 0x55BE7E-0x55BE86 (negated: the jge = continue)
        && (master->volley_missile_id < 0                       // asm 0x55BE88-0x55BE90 (jl -> attack4)
            || master->volley_missile_id >= this->owner->master_object_num))   // asm 0x55BE92-0x55BE98 (the fall = >= -> attack4; owner->master_object_num @112)
        return RGE_Combat_Object::attack4(target, attacker);   // asm 0x55BE9A-0x55BEAD (the CONSTANT form - the entry -> E9 -> the trampoline -> the member)

    // S3 - the volley bookkeeping.
    unsigned __int8 maxAttacks = master->max_attacks_in_volley;  // asm 0x55BEB1 (mov bl, [ebp+1A8h])
    if (maxAttacks == 0)                                       // asm 0x55BEB7-0x55BEB9 (test bl,bl; ja = the not-zero proceeds)
    {
        firstShot = true;                                      // asm 0x55BEBB-0x55BEC0
    }
    else
    {
        int fired = (int)this->current_volley_fire_amount;    // asm 0x55BEC5-0x55BECD (fld [esi+1B0h]; call __ftol - the truncation)
        if (this->next_volley == 0)                           // asm 0x55BED0-0x55BEDA (mov cl,[esi+1B4h]; test cl,cl)
            firstShot = true;                                  // asm 0x55BEDA
        if (fired > (int)maxAttacks)                           // asm 0x55BEDF-0x55BEEB (cmp eax,edx SIGNED; jle keeps - the u8 zero-extends)
            fired = (int)maxAttacks;                           // asm 0x55BEEB
        int count = fired - (int)this->next_volley;           // asm 0x55BEED-0x55BEF5 (and ecx,0FFh; sub eax,ecx)
        __int16 group = master->object_group;                  // asm 0x55BEF7 (mov ax, [ebp+1Eh])

        if (group == 32 || group == 49)                        // asm 0x55BEFB-0x55BF05 (cmp ax,20h / cmp ax,31h; jz - the DIRECT jumps to the count arm: NO roll, NO compare - the attack2 twin form)
        {
            shots = count;                                     // asm loc_55BF56 (mov eax,ebx - RESTRUCTURE R2: the shared join)
            this->next_volley = 0;                            // asm 0x55BF58 (mov byte ptr [esi+1B4h], 0)
        }
        else
        {
            int roll;
            if (master->volley_x_spread > 0.0f                 // asm 0x55BF07-0x55BF18 (fld [ebp+1ACh]; fcomp const_f_zero; test ah,41h; jz fires on the ordered >0 - NaN falls through; the literal > MATCH row)
                || master->volley_y_spread > 0.0f)             // asm 0x55BF1A-0x55BF2B (the same idiom; both NaN -> the roll-1 arm)
            {
                // the roll arm: (rand*2)/32767 + 1 - the magic-imul
                // 80010003h form, the scripted-exact /32767 (rand_internal
                // = the game's 0x00632BDD).
                roll = (rand_internal() * 2) / RAND_MAX_INTERNAL + 1;   // asm 0x55BF34-0x55BF4E (call _rand; shl ecx,1; imul; sar edx,0Eh; lea eax,[edx+eax+1])
            }
            else
            {
                roll = 1;                                      // asm 0x55BF2D-0x55BF32 (mov eax,1)
            }
            if (roll >= count)                                 // asm 0x55BF52-0x55BF54 (cmp eax,ebx; jl = the partial when roll < count)
            {
                shots = count;                                 // asm loc_55BF56 (mov eax,ebx - RESTRUCTURE R2: the shared join)
                this->next_volley = 0;                        // asm 0x55BF58 (mov byte ptr [esi+1B4h], 0)
            }
            else                                               // asm loc_55BF61 (THE PARTIAL ARM)
            {
                this->attack_timer = 0.05f;                   // asm 0x55BF67-0x55BF6D (mov dword ptr [esi+174h], 0.050000001 - the 0.05f bits; @+372)
                this->next_volley = (unsigned __int8)(this->next_volley + roll);   // asm 0x55BF6F-0x55BF73 (add cl,al - the BYTE wrap; [esi+1B4h])
                shots = roll;                                  // asm (eax = roll held into the 0x55BF7D store)
            }
        }
        if (firstShot)                                         // asm 0x55BF7F-0x55BF83 (firstshot_check loc_55BF79 - NOT on the maxAttacks==0 path: the asm jmps straight to loc_55BF8A)
            shots = shots - 1;                                 // asm 0x55BF85-0x55BF86 (dec eax)
    }

    // S4 - the fire gate. THE ASM: the jz at 0x55BF83 (firstShot == 0)
    // short-circuits the missile_id test - loc_55BF8A is entered only on the
    // firstShot == 1 fall-through (and the maxAttacks == 0 jmp at 0x55BEC0).
    // TWO GATES, SELECTED BY firstShot (the 2026-12-02 desync fix):
    //   firstShot == 1: mi >= 0 -> fire; mi < 0 & shots > 0 -> fire; else skip
    //   firstShot == 0: shots > 0 -> fire (missile_id NOT consulted); else skip
    bool fire = firstShot
        ? (((TRIBE_Master_Combat_Object*)this->master_obj)->missile_id >= 0                  // asm 0x55BF8A-0x55BF95 (mov ecx,[esi+14h]; cmp word ptr [ecx+154h], 0; jge -> fire)
            || shots > 0)                                      // asm 0x55BF97-0x55BF9D (the fall path; test eax,eax; jle -> the tail)
        : (shots > 0);                                         // asm 0x55BF97-0x55BF9D via the jz 0x55BF83 short-circuit (the missile_id test NEVER runs)
    if (fire)
    {
        // S5 - the flash block. THE MUZZLE FLASH - THE RECEIVER = THE
        // TARGET'S OWNER (ecx = [edi+18h] at 0x55BFA3; the vtable base
        // edx = [ecx] at 0x55BFB3; the implicit this at the 0x55BFC2
        // dispatch). The SUICIDE flash above uses THIS->owner (0x55BE51) -
        // the two receivers differ.
        if (target->owner->id > 0)                             // asm 0x55BFA3-0x55BFAE (mov eax,[ecx+0A0h]; test eax,eax; jle skips)
        {
            RGE_Static_Object* created = (RGE_Static_Object*)target->owner->vfptr->make_new_object(target->owner, 112,   // asm 0x55BFB0-0x55BFC2 (slot 45 = +0xB4; 112 = the REGISTRY CANDIDATE; the idb->class result cast)
                this->world_x, this->world_y, this->world_z, 0);
            if (created != 0                                   // asm 0x55BFC8-0x55BFCA (test eax,eax; jz skips)
                && ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 36)      // asm 0x55BFCC-0x55BFD4 (mov ecx,[esi+14h]; cmp word ptr [ecx+1Eh], 24h - the Cannon; the group-36 double-hold)
                created->attribute_amount_held *= 2.0f;        // asm 0x55BFD6-0x55BFDB (fld dword ptr [eax+54h]; fadd st,st; fstp - the exact doubling; @+84)
        }

        // S6 - the fan (RESTRUCTURE R4 - the redundant-guard collapse: the
        // asm guard 0x55BFDE-0x55BFE4 subsumed by the loop condition; the
        // dec/jnz 0x55C07A-0x55C07B = the counted form; 2 rand draws per
        // iteration either way).
        for (int shotIdx = 0; shotIdx < shots; ++shotIdx)
        {
            master = (TRIBE_Master_Combat_Object*)this->master_obj;                        // asm 0x55BFEA-0x55BFED (the per-iteration re-read; the 0x55C012 re-read is value-invisible scheduling)
            float offset_xa = (float)((double)rand_internal() * (double)master->volley_x_spread * (double)flt_654CC8   // asm 0x55BFED-0x55C006 (call _rand; fild; fmul [ebp+1ACh]; fmul flt_654CC8 = float32 1/32767, bytes 00 01 00 38)
                - (double)master->volley_x_spread * 0.5);      // asm 0x55C006-0x55C019 (fld [ebp+1ACh]; fmul const_f_half; fsubp = the roll-minus-half; fstp m32 - the ONE store-round)
            float offset_ya = (float)((double)rand_internal() * (double)master->volley_y_spread * (double)flt_654CC8   // asm 0x55C01B-0x55C039 (call _rand; fild; fmul [ebp+1B0h]; fmul flt_654CC8)
                - (double)master->volley_y_spread * 0.5);      // asm 0x55C03F-0x55C04D (fld; fmul const_f_half; fsubp; fstp)
            float target_z = (float)((double)target->master_obj->radius_z * 0.5 + (double)target->world_z);   // asm 0x55C05D-0x55C06E (mov edx,[edi+14h]; fld [edx+44h] master radius_z @+68; fmul const_f_half; fadd [edi+50h] world_z; fstp)
            TRIBE_Combat_Object::volley_attack(target->world_x,   // asm 0x55C073-0x55C075 (mov ecx,esi; call - the CONSTANT -> routes into volley_attack_new; 8 stack args, idb_functions.h:4003)
                target->world_y, target_z, attacker, offset_xa, offset_ya, 0.0f, target);   // asm 0x55C068-0x55C072 (the pushes: [edi+48h] world_x, [edi+4Ch] world_y, the target_z slot, attacker, the offset bits, 0, edi)
        }
    }

    // S7 - the tail (RESTRUCTURE R5 - the shared-exit OR compound).
    if (!firstShot                                            // asm 0x55C081-0x55C088 (mov al,[esp+18h+var_5]; test al,al; jz -> loc_55BE73)
        || ((TRIBE_Master_Combat_Object*)this->master_obj)->missile_id < 0)                 // asm 0x55C08E-0x55C099 (cmp word ptr [edx+154h], 0; jl -> loc_55BE73)
        return 0;                                             // asm loc_55BE73
    return RGE_Combat_Object::attack4(target, attacker);   // asm 0x55C09F-0x55C0B2 (the CONSTANT form)
}
#pragma float_control(pop)

// ============================================================================
// TC10 batch: higher_than_target / area_attack / work2. The ground = the
// .lst/binary (the banked walks re-verified instruction-by-instruction
// this session: lst :583719, :584026, :586084) cross-checked against the
// .c renderings; the mid-batch /P snapshot (TRIBE_Combat_Object.i)
// supplied the naming skeleton and was corrected at three transcription
// bugs (the probe-3 tuples transposed, the ally-gate polarity inverted,
// the notify-arm test reading the never-clobbered param instead of the
// inAttackRange2 out-write) and carries the four banked desync fixes
// (THIS->owner, X87_LT_NAN drain, the long double excess/sqrt chains,
// the (double) bounds feeds).
// ============================================================================

#pragma float_control(precise, on, push)
// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::higher_than_target - the LOS cliff walker. Answers
// whether this_ shoots over the target: an immediate 1 when this_ stands
// strictly higher (world_z); otherwise it walks the straight line in
// 2*|ftol(dominant axis component)| steps and, at every new tile, probes
// three tiles (the cursor tile plus the two neighbours straddling it along
// the dominant axis) through higher_check_for_cliff (slot 250), whose
// accumulated HigherCalc result gates the return. @0x0055DA10
// [0x55DA10,0x55DCE3); int retn 4. idb_functions.h:4022.
// ----------------------------------------------------------------------------
int TRIBE_Combat_Object::higher_than_target(RGE_Static_Object* target)
{

    if (this->world_z > target->world_z)               // asm 0x55DA1A-0x55DA25 (fld [esi+50h] @80; fcomp [ecx+50h]; test ah,41h; jnz -> the body; the ordered > returns 1, NaN falls to the body - the literal > MATCH row)
        return 1;                                       // asm 0x55DA27-0x55DA30

    float this_x = this->world_x;                      // asm 0x55DA39-0x55DA3D (var_3C - the head copies the probes push)
    float this_y = this->world_y;                      // asm 0x55DA4D-0x55DA53 (var_40)
    float target_x = target->world_x;                   // asm 0x55DA3D-0x55DA43 (var_2C)
    float target_y = target->world_y;                   // asm 0x55DA47-0x55DA4F (var_30)
    double dx = (double)target_x - (double)this_x;      // asm 0x55DA47-0x55DA4B (fld var_2C; fsub var_3C - the 53-bit register difference)
    double dy = (double)target_y - (double)this_y;      // asm 0x55DA57-0x55DA5B (fld var_30; fsub var_40)
    if (!X87_NE_ORD(dx, 0.0))                           // asm 0x55DA5F-0x55DA6C (fld st(1); fcomp const_f_zero; test ah,40h; jz -> the dy test - {==, NaN} takes the sibling test)
        if (!X87_NE_ORD(dy, 0.0))                       // asm 0x55DA6E-0x55DA79 (fcom const_f_zero; test ah,40h; jz -> proceed)
            return 0;                                   // asm 0x55DA7B-0x55DA85 (BOTH zero-or-NaN: fstp st x2; xor eax,eax)

    double dominant;                                    // asm 0x55DA88-0x55DA9F
    if (fabs(dx) >= fabs(dy))                           // asm (fld st/fabs the dy copy; fld st(2)/fabs; fcompp; test ah,1; jz -> dx - C0-only; the literal >= MATCH row: NaN -> dy)
        dominant = dx;                                  // asm 0x55DA9D (fld st(1))
    else
        dominant = dy;                                  // asm 0x55DA99 (fld st)

    int step_count = 2 * abs((int)dominant);            // asm 0x55DA9F-0x55DAAD (call __ftol; cdq/xor/sub = abs; shl ecx,1)

    float ratio_x = (float)(dx / (double)step_count);   // asm 0x55DAB1-0x55DABF (fild var_20; fxch st(2); fdiv st,st(2); fstp var_38 - ONE m32 store-round)
    float ratio_y = (float)(dy / (double)step_count);   // asm 0x55DABD-0x55DAC3 (fdiv st,st(1); fstp var_34)

    int probe2_dx, probe2_dy, probe3_dx, probe3_dy;
    if (X87_LE_NAN(fabsf(ratio_x), fabsf(ratio_y)))     // asm 0x55DAC9-0x55DB0E (the |rx| chain fld var_38/fchs vs the |ry| bits var_20; fcomp; test ah,41h; jnz -> the X arm = {|rx| <= |ry|, NaN}; NaN -> the x-step)
    {
        probe2_dx = -1; probe2_dy = 0;                  // asm 0x55DB2C-0x55DB42 (var_10 = -1, var_14 = 0)
        probe3_dx = 1; probe3_dy = 0;                   // asm (var_8 = 1, var_C = 0) - the p3 tuples per the asm/.c (the .i had them transposed)
    }
    else                                                // asm 0x55DB10-0x55DB2A (|rx| > |ry| ordered)
    {
        probe2_dx = 0; probe2_dy = -1;                  // asm (var_10 = 0, var_14 = -1)
        probe3_dx = 0; probe3_dy = 1;                   // asm (var_8 = 0, var_C = 1)
    }

    float cursor_x = this_x;                            // asm 0x55DB4E-0x55DB52 (var_28 = var_3C)
    float cursor_y = this_y;                            // asm 0x55DB62-0x55DB66 (var_24 = var_40)
    TRIBE_Player* owner = this->owner;                 // asm 0x55DB5F-0x55DB62 ([esi+18h])
    RGE_Map* map = owner->world->map;                   // asm 0x55DB67-0x55DB6F ([eax+8Ch] world; ebp = [edx+34h] map)
    int last_x = -999;                                  // asm 0x55DB52-0x55DB5B (var_1C = 0FFFFFC19h)
    int last_y = -999;                                  // asm (var_18)
    int result = 0;                                     // asm 0x55DB72-0x55DB7A (var_44)
    float out_dist = -1.0f;                             // asm 0x55DB7A-0x55DB82 (var_20 = -1.0 - the shared out-buffer pair, pre-init)

    if (step_count > 0)                                 // asm 0x55DB6D-0x55DB82 (test ecx,ecx; jle loc_55DCAC)
    {
        int i = step_count;                             // asm 0x55DB8A (var_4 = ecx)
        do
        {
            cursor_x = cursor_x + ratio_x;              // asm 0x55DB8E-0x55DB96 (fld var_28; fadd var_38; fstp - the m32 store-round, rule (d))
            cursor_y = cursor_y + ratio_y;              // asm 0x55DB9A-0x55DBA2 (fld var_24; fadd var_34; fstp)
            int cx = (int)cursor_x;                     // asm 0x55DBA6-0x55DBB3 (fld; __ftol -> edi)
            int cy = (int)cursor_y;                     // asm 0x55DBAF-0x55DBBB (fld; __ftol -> ebx)
            if (cx != last_x || cy != last_y)           // asm 0x55DBBC-0x55DBC8 (cmp edi/var_1C jnz-proceed; cmp ebx/var_18 jz-skip - the probes run when EITHER coordinate advances)
            {
                last_x = cx;                            // asm 0x55DBFA/0x55DBFE (the stores ride the probe staging)
                last_y = cy;
                if (higher_check_for_cliff((RGE_Static_Object*)target, cx, cy,   // asm 0x55DBCE-0x55DC08 (slot 250 = +0x3E8; the pushes: target,cx,cy,this_x,this_y,target_x,target_y,map,0,&out_dist,&result)
                        this_x, this_y, target_x, target_y, map, 0, &out_dist, &result) != 0)
                    continue;                           // asm 0x55DC08-0x55DC0A (test eax; jnz loc_55DC92 - the loop tail)
                if (higher_check_for_cliff((RGE_Static_Object*)target, cx + probe2_dx, cy + probe2_dy,   // asm 0x55DC10-0x55DC52 (p2 = cx+var_10, cy+var_14)
                        this_x, this_y, target_x, target_y, map, 0, &out_dist, &result) != 0)
                    continue;                           // asm 0x55DC50-0x55DC52
                higher_check_for_cliff((RGE_Static_Object*)target, cx + probe3_dx, cy + probe3_dy,   // asm 0x55DC54-0x55DC8C (p3 = cx+var_8, cy+var_C; the result DISCARDED)
                    this_x, this_y, target_x, target_y, map, 0, &out_dist, &result);
            }
        }
        while (--i != 0);                               // asm 0x55DC92-0x55DC9B (dec var_4; jnz loc_55DB8E)
    }

    if (result >= 1)                                    // asm 0x55DCA1-0x55DCAA (mov eax,var_44; cmp eax,1; jge loc_55DCC7)
    {
        if (result > 0)                                 // asm 0x55DCC7-0x55DCC9 (test eax; jle - DEAD: result >= 1 already)
            result = 1;                                 // asm 0x55DCCB-0x55DCD3 (the dead-but-faithful clamp)
        return (result > 0);                            // asm 0x55DCD3-0x55DCDB (mov ecx; test; setnle al)
    }
    result = 0;                                         // asm 0x55DCAC-0x55DCB4 (the N<=0 skip joins here; the re-zero)
    return (result > 0);                                // asm 0x55DCB8-0x55DCBD (test ecx; setnle al)
}
#pragma float_control(pop)

#pragma float_control(precise, on, push)
// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::area_attack - the splash dealer. For a live
// area-effect weapon (AER > 0) it sweeps the tile rectangle of the blast
// radius plus a 6-tile margin around (x, y) and, for every live object on
// each tile, runs the candidate gates (the effect level, the
// completed-Building immunity, the short-range ally immunity, the Pummel
// target-only rule, the excess-distance rule, the hit roll) and deals the
// weapon damage through the victim's own damage slot with THIS->owner as
// the damage source; a victim dropped below 1 hp drains to the drop state.
// z is unconsumed (kept ABI). @0x0055DCF0 [0x55DCF0,0x55DFF8);
// unsigned __int8 retn 18h. idb_functions.h:4023.
// ----------------------------------------------------------------------------
unsigned __int8 TRIBE_Combat_Object::area_attack(float x, float y, float z, RGE_Combat_Object* attacker, RGE_Static_Object* ignore_object, RGE_Static_Object* target)
{

    RGE_Map* map = this->owner->world->map;            // asm 0x55DCF6-0x55DD11 (edi = ecx; owner @+18h; world @+8Ch; map @+34h)
    float radius = ((TRIBE_Master_Combat_Object*)this->master_obj)->area_effect_range;   // asm 0x55DCFF-0x55DD02 (fld [eax+148h] @328)
    if (X87_LE_NAN(radius, 0.0f))                       // asm 0x55DD08-0x55DD1A (fcom const_f_zero; test ah,41h; jz -> proceed; {<=, NaN} -> return 0)
        return 0;                                       // asm 0x55DD1C-0x55DD24 (fstp st; xor al,al)
    float radius_sq = radius * radius;                  // asm 0x55DD27-0x55DD2E (fld st; fmul st,st(1); fstp var_8 - the single m32 store-round, rule (d))

    short x_min = (short)((int)((double)x - (double)radius) - 6);   // asm 0x55DD32-0x55DD49 (fld x; fsub st,st(1) - the 53-bit; __ftol; mov bx,ax = the i16 truncation; -6)
    short x_max = (short)((int)((double)radius + (double)x) + 6);   // asm 0x55DD3D-0x55DD5E (fld st; fadd x; __ftol; +6)
    short y_min = (short)((int)((double)y - (double)radius) - 6);   // asm 0x55DD52-0x55DD71
    short y_max = (short)((int)((double)radius + (double)y) + 6);   // asm 0x55DD62-0x55DD7A
    if (x_min < 0)                                      // asm 0x55DD89-0x55DD8C (test bx,bx; jge keeps)
        x_min = 0;
    if (x_max > (short)map->map_width)                  // asm 0x55DD96-0x55DD9F (cx = [edx+8] word; dec; movsx; inc; cmp - the i16-domain compare)
        x_max = (short)map->map_width;                  // asm 0x55DDA1-0x55DDA4 (lea ebx,[ecx+1])
    if (y_min < 0)                                      // asm 0x55DDAE-0x55DDB3 (test si,si)
        y_min = 0;
    if (y_max > (short)map->map_height)                 // asm 0x55DDB5-0x55DDBE (dx = [edx+0Ch])
        y_max = (short)map->map_height;                 // asm 0x55DDC0 (lea eax,[edx+1])
    if (y_min >= y_max)                                 // asm 0x55DDC3-0x55DDC6 (cmp si,ax; jge)
        return 1;                                       // asm 0x55DFEF-0x55DFF8 (the empty scan)

    TRIBE_Player* owner = this->owner;                 // asm 0x55DCF6 ([edi+18h] - the ONE capture; the damage owner arg = THIS->owner, fix 1)
    int rows = y_max - y_min;                           // asm 0x55DDD9-0x55DDDF (sub eax,ecx; var_C)
    for (int r = 0; r < rows; ++r)                      // asm 0x55DDE3 / 0x55DFD9-0x55DFE9 (the row loop; var_10 walks 4*y)
    {
        int cols = x_max - x_min;                       // asm 0x55DDFB-0x55DDFD (var_14, per row)
        for (int c = 0; c < cols; ++c)                  // asm 0x55DE01 / 0x55DFC3-0x55DFCF (the col loop; ebp walks 32*x - the 32-byte tile stride)
        {
            RGE_Tile* tile = &map->map_row_offset[y_min + r][x_min + c];   // asm 0x55DE07-0x55DE10 ([edx+0BF18h] the row table; [esi+eax] the row ptr)
            if (tile->TileObject_Count == 0)            // asm 0x55DE10-0x55DE16 (mov cl,[eax+ebp+0Dh] @13; test; jbe)
                continue;
            int oi = 0;                                 // asm 0x55DE05 (xor ebx,ebx)
            while (oi < tile->TileObject_Count)         // asm 0x55DFAB-0x55DFBD (the LIVE RE-READ: the row ptr + the count re-fetched every iteration - damage mutates the tile)
            {
                RGE_Static_Object* obj = (RGE_Static_Object*)tile->Object_List[oi];   // asm 0x55DE1C-0x55DE27 ([eax+ebp+14h] @20; [ecx+ebx*4]; the idb->class result cast)
                ++oi;                                   // asm 0x55DFAD (inc ebx)
                if (obj == ignore_object || obj == (RGE_Static_Object*)this)   // asm 0x55DE27-0x55DE31 (cmp esi/edi; the flattened-this compare cast)
                    continue;
                TRIBE_Master_Combat_Object* obj_master = (TRIBE_Master_Combat_Object*)obj->master_obj;   // asm 0x55DE37 ([esi+14h]; the extension downcast)
                if (obj_master->area_effect_object_level < ((TRIBE_Master_Combat_Object*)this->master_obj)->area_effect_level)   // asm 0x55DE3D-0x55DE49 (byte [eax+9Bh] @155 vs [ecx+14Ch] @332; jb skips)
                    continue;
                if (obj_master->master_type == RGE_MASTER_TYPE_BUILDING   // asm 0x55DE4F-0x55DE53 (byte [eax+4]; cmp 50h = 80)
                    && ((TRIBE_Building_Object*)obj)->linked_owner != 0)   // asm 0x55DE55-0x55DE5D ([esi+1DCh] @476; test; jnz skips - the completed-Building immunity)
                    continue;
                if (X87_LE_NAN(((TRIBE_Master_Combat_Object*)this->master_obj)->weapon_range, 1.0f)   // asm 0x55DE63-0x55DE74 (fld [ecx+144h] @324; fcomp const_f_one; test ah,41h; jz -> the wr-pass SKIPS the ally test; {<= 1.0, NaN} -> the ally gate)
                    && owner->vfptr->isAlly(owner, obj->owner->id))   // asm 0x55DE76-0x55DE8A (slot 9 = +24h; the obj owner id @+0xA0; test; jnz skips - ALLIES immune to the short-range splash; the .i polarity inverted, fixed)
                    continue;
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 35   // asm 0x55DE90-0x55DE98 (word [eax+1Eh]; cmp 23h = 35 Pummel)
                    && obj_master->master_type != RGE_MASTER_TYPE_BUILDING   // asm 0x55DE9D-0x55DEA1 (byte cmp 50h; jz keeps)
                    && obj != target)                       // asm 0x55DEA3-0x55DEA7 (cmp esi,[esp+target]; jnz skips - the Pummel hits only Buildings + its target)
                    continue;
                long double dxa = fabsl((long double)obj->world_x - (long double)x);   // asm 0x55DEAD-0x55DEC1 (fld [esi+48h] @72; fsub x; fabs - the 80-bit register chain, NO m32 store)
                long double excess_x = 0.0L;                // asm 0x55DED0-0x55DED4 (the zero path: fstp st x2; fld const_f_zero)
                if (!X87_LE_NAN(dxa, obj_master->radius_x))   // asm 0x55DEC3-0x55DECA (fcom st(1) = radius_x @60; test ah,41h; jnz -> the zero path; {|dx| <= rx, NaN} zeroes)
                    excess_x = dxa - (long double)obj_master->radius_x;   // asm 0x55DECC (fsubrp st(1),st = rx - |dx| - the reversed sign squares away bit-exactly)
                long double dya = fabsl((long double)obj->world_y - (long double)y);   // asm 0x55DEDA-0x55DEE1 (fld [esi+4Ch] @76; fsub y; fabs)
                long double excess_y = 0.0L;                // asm 0x55DEF4-0x55DEF6
                if (!X87_LE_NAN(dya, obj_master->radius_y))   // asm 0x55DEE3-0x55DEEC (fcom var_18 = radius_y @64; test ah,41h; jnz -> the zero path)
                    excess_y = dya - (long double)obj_master->radius_y;   // asm 0x55DEEE (fsub var_18 - the natural order)
                if (X87_LE_NAN(radius_sq, excess_y * excess_y + excess_x * excess_x))   // asm 0x55DEFC-0x55DF15 (fld st; fmul st,st(1); fld st(2); fmul st,st(3); faddp; fld var_8; fcompp; test ah,41h; jnz skips - {r2 <= sum, NaN})
                    continue;
                if ((rand_internal() * 100) / RAND_MAX_INTERNAL > (short)((TRIBE_Master_Combat_Object*)this->master_obj)->base_hit_chance)   // asm 0x55DF1B-0x55DF46 (call _rand; lea x2 = *100; the 80010003h imul + sar 0Eh = /32767 scripted-exact; cmp dx,[ecx+156h] @342 i16; jg skips)
                    continue;
                float modifier = (float)calc_attack_modifier((RGE_Static_Object*)obj);   // asm 0x55DF48-0x55DF4D (slot 95 = +0x17C; the double return) + 0x55DF5A (fstp var_4 - the rule-(e) m32 store)
                obj->damage(                                // asm 0x55DF7D (slot 58 = +0xE8; the named virtual on the converted class)
                    ((TRIBE_Master_Combat_Object*)this->master_obj)->weapon_num,          // asm 0x55DF72 (movsx word [eax+138h] @312)
                    ((TRIBE_Master_Combat_Object*)this->master_obj)->weapon,              // asm 0x55DF6C ([eax+13Ch] @316)
                    modifier, (RGE_Player*)owner,           // asm 0x55DF61-0x55DF66 (mov ecx,[edi+18h] = THIS->owner - fix 1; the C2 dual-naming cast)
                    attacker, 1);                           // asm 0x55DF53/0x55DF5E (push attacker; push 1)
                if (X87_LT_NAN(obj->hp, 1.0f))              // asm 0x55DF83-0x55DF91 (fld [esi+3Ch] @60; fcomp const_f_one; test ah,1 = C0-ONLY = {<, NaN}; jz skips - the TEST MASK class, fix 2)
                    obj->set_attribute_amount(0, 0, 1);     // asm 0x55DF93-0x55DF9D (slot 63 = +0xFC; push 1/0/0 - the drain to the drop state)
            }
        }
    }
    return 1;                                               // asm 0x55DFEF-0x55DFF8 (mov al,1; retn 18h - the original returns with AER parked at st0 on this path, benign per the teleport precedent)
}
#pragma float_control(pop)

#pragma float_control(precise, on, push)
// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::work2 - the cannon Pack/Unpack orchestrator + the
// special-attack Charge gate + the worker alarm-save + the base work2
// forwarder. Cannon (36)/Undeployed (34) units already packing or
// unpacking re-ignore the order; an AI cannon out of attack range packs,
// an AI undeployed cannon in range unpacks, other AI-driven cases notify
// 510 when the target sits inside the minimum range; a charge-enabled unit
// (special_attack_flag == 3) closing distance past 2.0 charges; a
// worker/trawler near an ally's defended structure saves the alarm
// instead of clearing the town-bell flag; everything else forwards to the
// base RGE_Action_Object::work2. The SEH chunk 0x644BC0 = the three
// allocation-unwind folds (the var_4 state machine), written as the M11
// scoped __except per site. @0x0055EEC0 [0x55EEC0,0x55F1E7); void retn
// 1Ch. idb_functions.h:4039.
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::work2(RGE_Static_Object* target_obj, float x, float y, float z, char work_flag, int gather_flag, __int16 certain_action)
{

    __int16 group = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;    // asm 0x55EEDA-0x55EEDD (mov eax,[esi+14h]; mov ax,[eax+1Eh])
    if (group == 36 || group == 34)                     // asm 0x55EEE1-0x55EEEB (cmp 24h = 36 jz; cmp 22h = 34 jnz -> skip)
    {
        RGE_Action* current = RGE_Action_List__get_action(this->actions);   // asm 0x55EEED-0x55EEF3 (ecx = [esi+13Ch]; the :78 constant)
        if (current != 0)                               // asm 0x55EEF8-0x55EEFA (test eax; jz -> skip)
        {
            __int16 atype = current->action_type;       // asm 0x55EEFC (mov ax,[eax+4])
            if (atype == RGE_ACTION_TYPE_UNPACK         // asm 0x55EF00-0x55EF04 (cmp 7Dh = 125)
                || atype == RGE_ACTION_TYPE_PACK)       // asm 0x55EF0A-0x55EF0E (cmp 7Ch = 124)
                return;                                 // asm -> loc_55F1D6 (the bare return; no base call)
        }
    }

    RGE_Action* action = 0;
    RGE_Static_Object* obj = target_obj;                // asm 0x55EF18 (edi = target_in - the register-held original)
    TRIBE_Player* owner = this->owner;                 // asm 0x55EF18 (ecx = [esi+18h])
    if (obj != 0)                                       // asm 0x55EF1B-0x55EF1F (test edi; jz loc_55F00E)
    {
        if (owner->vfptr->computerPlayer(owner) == 1    // asm 0x55EF25-0x55EF2B (slot 7 = +1Ch; cmp eax,1; jnz -> the charge gate)
            && !owner->vfptr->isAlly(owner, obj->owner->id))   // asm 0x55EF31-0x55EF45 (slot 9 = +24h; the target owner id @+0xA0; jnz -> the charge gate)
        {
            int probe = 0;
            int probe_out = 0;                          // the target_in slot's out-write stand-in (0x44602D pre-sets 0, 0x446063 sets 1 = inside-minimum)
            probe = inAttackRange((RGE_Static_Object*)target_obj, &probe_out);   // asm 0x55EF4B-0x55EF5B (slot 245 = +0x3D4; the original passes &target_in - the slot the notify arm re-reads)
            group = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;    // asm 0x55EF5B-0x55EF5E (the re-read: mov edx,[esi+14h]; mov cx,[edx+1Eh])
            if (group == 36 && probe == 0)              // asm 0x55EF62-0x55EF6A (cmp 24h; test eax; the Cannon out-of-range arm)
            {
                TRIBE_Action_Pack* pack = 0;
                __try
                {
                    pack = (TRIBE_Action_Pack*)operator_new_internal(sizeof(TRIBE_Action_Pack));   // asm 0x55EF6C-0x55EF6E (push 48h; sizeof walked = 72)
                    if (pack != 0)                      // asm 0x55EF82-0x55EF84
                        action = (RGE_Action*)TRIBE_Action_Pack__TRIBE_Action_Pack2(pack, (RGE_Action_Object*)this, -1);   // asm 0x55EF8A-0x55EF8F (:4225; obj_in = this, uID = -1)
                }
                __except (operator_delete_internal(pack), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644BC0 (the state-0 fold)
                {
                }
                if (action != 0)                        // asm 0x55F03D-0x55F047
                    set_only_action(action);   // asm 0x55F052 (slot 231 = +0x39C)
                return;                                 // asm 0x55F047/0x55F069 (the alloc-failed -> the return WITHOUT the set_only_action or the base call)
            }
            if (group == 34 && probe != 0)              // asm 0x55EF99-0x55EFA1 (cmp 22h; test eax; the Undeployed in-range arm)
            {
                TRIBE_Action_Unpack* unpack = 0;
                __try
                {
                    unpack = (TRIBE_Action_Unpack*)operator_new_internal(sizeof(TRIBE_Action_Unpack));   // asm 0x55EFA3-0x55EFA5 (push 4Ch; sizeof walked = 76)
                    if (unpack != 0)                    // asm 0x55EFB1-0x55EFB3
                        action = (RGE_Action*)TRIBE_Action_Unpack__TRIBE_Action_Unpack2(unpack, (RGE_Action_Object*)this, target_obj, this->world_x, this->world_y, -1);   // asm 0x55EFBD-0x55EFCB (:4281; x/y = [esi+48h]/[esi+4Ch]; uID = -1)
                }
                __except (operator_delete_internal(unpack), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644BC0 (the state-1 fold)
                {
                }
                if (action != 0)
                    set_only_action(action);
                return;                                 // asm 0x55F03D-0x55F069
            }
            if (probe_out != 0)                         // asm 0x55EFDE-0x55EFD8 (the target_in slot re-read = the inAttackRange2 out-write; jz -> the charge gate)
            {
                notify(this->id, this->id, 510, obj->id, -1, -1);   // asm 0x55EFDE-0x55EFF4 (slot 120 = +0x1E0; 510 = the pack/unpack-blocked notify - the registry candidate; obj = the register-held original)
                return;                                 // asm 0x55EFFA-0x55F00B
            }
        }
    }
    else if (owner->vfptr->computerPlayer(owner) == 1   // asm 0x55F00E-0x55F014 (slot 7; cmp eax,1; jnz -> the charge gate)
        && group == 36)                                 // asm 0x55F016-0x55F01E (word cmp 24h; jnz -> the charge gate)
    {
        TRIBE_Action_Pack* pack = 0;
        __try
        {
            pack = (TRIBE_Action_Pack*)operator_new_internal(sizeof(TRIBE_Action_Pack));   // asm 0x55F020-0x55F022 (push 48h)
            obj = (RGE_Static_Object*)pack;             // asm 0x55F02A (the target_in slot = the allocation - the compiler scratch, dead on this path)
            if (pack != 0)                              // asm 0x55EF82-family
                action = (RGE_Action*)TRIBE_Action_Pack__TRIBE_Action_Pack2(pack, (RGE_Action_Object*)this, -1);
        }
        __except (operator_delete_internal(pack), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644BC0 (the state-2 fold)
        {
        }
        if (action != 0)
            set_only_action(action);
        return;                                         // asm 0x55F03D-0x55F069 (the no-target Pack skips the base call)
    }

    if (((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_flag == 3     // asm 0x55F06C-0x55F07A ([eax+1C0h] @448 cmp bl = 3; the registry candidate: the charge-enabled state)
        && obj != 0                                     // asm 0x55F080-0x55F082 (test edi)
        && obj->object_state < RGE_OBJECT_STATE_KILLED                        // asm 0x55F088-0x55F08B (cmp [edi+58h] @88, bl = 3; jnb skips)
        && obj->owner != owner                          // asm 0x55F091-0x55F099 (cmp eax,ecx)
        && !owner->vfptr->isAlly(owner, obj->owner->id)   // asm 0x55F09F-0x55F0AD (slot 9; jnz skips)
        && obj->master_obj->object_group != 21          // asm 0x55F0B3-0x55F0BB ([edi+14h]; word [ecx+1Eh] cmp 15h; jz skips - 21 = Command Base)
        && ((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_flag == 3  // asm 0x55F0C1-0x55F0CA (the flag RE-READ)
        && sqrtl(((long double)obj->world_y - (long double)this->world_y)   // asm 0x55F0D0-0x55F0E6 (fld [edi+4Ch]; fsub [esi+4Ch]; the square dance; faddp - the 80-bit chain, NO m32 store)
            * ((long double)obj->world_y - (long double)this->world_y)
            + ((long double)obj->world_x - (long double)this->world_x)   // asm (fld [edi+48h]; fsub [esi+48h]; fmul st,st(3))
            * ((long double)obj->world_x - (long double)this->world_x))
            - (long double)((TRIBE_Master_Combat_Object*)this->master_obj)->radius_x   // asm 0x55F0E8-0x55F0EC (fsqrt; the fstp st(2)/fstp st register shuffle; fsub [eax+3Ch] @60)
            - (long double)obj->master_obj->radius_x    // asm 0x55F0EF (fsub [ecx+3Ch])
            >= 2.0f)                                    // asm 0x55F0F2-0x55F0FD (fcomp ds:flt_6552F4 = 2.0f; test ah,1; jnz skips - NaN skips, the literal >= MATCH row)
    {
        TRIBE_Action_Charge* charge = 0;
        __try
        {
            charge = (TRIBE_Action_Charge*)operator_new_internal(sizeof(TRIBE_Action_Charge));   // asm 0x55F0FF-0x55F101 (push 40h; sizeof walked = 64)
            if (charge != 0)                            // asm 0x55F10D-0x55F10F
                action = (RGE_Action*)TRIBE_Action_Charge__TRIBE_Action_Charge2(charge, (RGE_Action_Object*)this, obj);   // asm 0x55F115-0x55F119 (:4130; the result -> edi)
        }
        __except (operator_delete_internal(charge), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644BC0 (the state-3 fold)
        {
        }
        RGE_Action_List__delete_list(this->actions);   // asm 0x55F124-0x55F132 (:62; runs on the alloc-fail path too)
        RGE_Action_List__add_action(this->actions, action);   // asm 0x55F137-0x55F13E (:67; action = 0 on the alloc-fail - the asm xor edi,edi)
        return;                                         // asm 0x55F143-0x55F154 (NO set_only_action, no base call)
    }

    bool alarm_saved = false;
    if (obj != 0)                                       // asm 0x55F157-0x55F159 (test edi; jz loc_55F1A9)
    {
        TRIBE_Master_Combat_Object* master_re = (TRIBE_Master_Combat_Object*)this->master_obj;   // asm 0x55F15B (the re-load)
        if (master_re->object_group == 58               // asm 0x55F15E + THE BACK_TO_WORK_3 BAKE (the harbor stub: cmp 58 jz / cmp 14 jz - the Trawler arm baked; the harbor hook retired 2026-11-30)
            || master_re->object_group == 14)
        {
            if (owner->vfptr->isAlly(owner, obj->owner->id))   // asm 0x55F165-0x55F179 (slot 9; jz -> the town-bell clear)
            {
                RGE_Master_Static_Object* obj_master2 = obj->master_obj;   // asm 0x55F17B ([edi+14h]; the declared member type - the .i's TRIBE_Master_Static_Object was a phantom)
                __int16 og = obj_master2->object_group;  // asm 0x55F17E-0x55F182 (word [eax+1Eh])
                int oid = obj_master2->id;               // asm 0x55F18E (word [eax+18h])
                if (og == 9 || og == 10                  // asm 0x55F182-0x55F18C (9 Fortress / 10 Turret)
                    || oid == 109 || oid == 82           // asm 0x55F192-0x55F19C (6Dh / 52h)
                    || oid == 7353)                      // THE BACK_TO_WORK_4 BAKE (the harbor stub: cmp 7353 jz; 7353 = HARBOR_ID_COMPLETE, harbor.h:4; the harbor hook retired 2026-11-30)
                {
                    TRIBE_Combat_Object::save_alarm_info(1);   // asm 0x55F19E-0x55F1A2 (:4053 -> routes through save_alarm_info_new)
                    alarm_saved = true;
                }
            }
        }
    }
    if (!alarm_saved)                                   // asm 0x55F19E-jmp / 0x55F1A9
        this->town_bell_flag = 0;                      // asm 0x55F1A9-0x55F1A9 (mov byte ptr [esi+191h] @401, 0)

    RGE_Action_Object::work2(obj, x, y, z, work_flag, gather_flag, certain_action);   // asm 0x55F1B0-0x55F1D1 (:135; obj = edi; the raw-dword forwards, the bit-faithful per A6 - the callee consumes the byte)
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::reposition_artifact - the artifact repositioning.
// Called on a Command Base (group 21) entering a >= 3 object state while
// still at state <= 2 (the set_object_state caller): an expanding ring
// search around the object's tile (the garrison container's tile when
// inside) hunts the first candidate whose terrain is neither 1 nor 2 (the
// water forms) and whose master check_placement returns 0, then the object
// moves there: set_location, exit_obj when garrisoned, teleport (the
// double return discarded), change_ownership to world->players[0],
// move_to(0, x, y, z), and hp = 1.0. The map-exhausted path falls out at
// the anchor position. @0x0055C540 [0x55C540,0x55C87F); void retn.
// idb_functions.h:4007.
// RESTRUCTURE (owner-directed form): the asm's do-while scan loops render
// as for loops - the ring-head entry tests (0x55C5B1 scan_col <= mapcol /
// 0x55C6A4 scan_row <= row-1) are the for headers' first checks, so the
// reachable path set is identical; the asm's four jz-to-loc_55C816 probe
// exits render as the placed flag + the breaks (the pure data form of the
// goto - no side-effecting work executes between the probe and the tail;
// the post-scan placed checks fire at the same program points). The px/py
// stores stay unconditional per probe (the asm's fstp [esp+x]/[esp+y]
// dead-store class, overwritten by the next probe when the scan
// continues).
// ----------------------------------------------------------------------------
#pragma float_control(pop)
void TRIBE_Combat_Object::reposition_artifact()
{

    RGE_Static_Object* inside = (RGE_Static_Object*)this->inside_obj;   // asm 0x55C549 ([esi+2Ch] @44; the idb->class result cast)
    int col;
    int anchor_y;
    if (inside != 0)                                    // asm 0x55C54C-0x55C54E (test edi; jz -> this)
    {
        col = (int)inside->world_x;                     // asm 0x55C550-0x55C553 (fld [edi+48h] @72; __ftol)
        anchor_y = (int)inside->world_y;                // asm 0x55C558+0x55C570 (fld [edi+4Ch] @76; the shared __ftol at loc_55C570)
    }
    else
    {
        col = (int)this->world_x;                      // asm 0x55C561-0x55C564
        anchor_y = (int)this->world_y;                 // asm 0x55C569+0x55C570
    }

    int row = anchor_y;                                 // asm 0x55C579-0x55C58E (edx = var_18; ebx = edx; row = ebx)
    int mapcol = col;                                   // asm 0x55C57E-0x55C584 (ecx; the dword slot)
    TRIBE_Player* owner = this->owner;                 // asm 0x55C57B ([esi+18h])
    RGE_Map* map = owner->world->map;                   // asm 0x55C588-0x55C592 ([eax+8Ch] world; edi = [eax+34h] map)
    int map_w1 = map->map_width - 1;                    // asm 0x55C599-0x55C59D (mov eax,[edi+8]; dec)
    int map_h1 = map->map_height - 1;                   // asm 0x55C5A1-0x55C5A5 (mov eax,[edi+0Ch]; dec)
    float px;                                           // the shared candidate slot (the asm's [esp+x])
    float py;                                           // (the asm's [esp+y])
    bool placed = false;                                // the data form of the asm's jz-to-loc_55C816 exits

    while (1)                                           // asm loc_55C5A9 (the ring head; the back-edge 0x55C7E4)
    {
        for (int scan_col = col; scan_col <= mapcol; ++scan_col)   // asm loc_55C5BB (the horizontal scan: the entry test = the ring head 0x55C5B1; the back-edge 0x55C690)
        {
            unsigned __int8 terr = RGE_Map__get_terrain(map, scan_col, anchor_y);   // asm 0x55C5BB-0x55C5C4 (the :1994 constant; the raw-dword args)
            if (terr != 1 && terr != 2)                 // asm 0x55C5C4-0x55C5CA (cmp al,1 jz; cmp al,2 jz - the water forms skipped)
            {
                px = (float)scan_col + 0.5f;            // asm 0x55C5CC-0x55C5EC (fild var_C; fadd ds:const_f_half; fstp [esp+x])
                py = (float)anchor_y + 0.5f;            // asm 0x55C5F0-0x55C606 (fild var_18; fadd; fstp y)
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->vfptr->check_placement(((TRIBE_Master_Combat_Object*)this->master_obj), (RGE_Player*)owner, px, py,   // asm 0x55C60D (the master vtbl slot 14 = +0x38; the 12 pushes: owner,x,y,0,1,1,1,0,1,1,0,0; the boundary cast)
                        0, 1, 1, 1, 0, 1, 1, 0, 0) == 0)   // asm 0x55C610-0x55C612 (test al,al; jz loc_55C816)
                {
                    placed = true;
                    break;
                }
            }
            terr = RGE_Map__get_terrain(map, scan_col, row);   // asm 0x55C61C-0x55C629 (the row edge)
            if (terr != 1 && terr != 2)                 // asm 0x55C629-0x55C62F
            {
                px = (float)scan_col + 0.5f;            // asm 0x55C631-0x55C651
                py = (float)row + 0.5f;                 // asm 0x55C655-0x55C667 (fild [esp+row])
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->vfptr->check_placement(((TRIBE_Master_Combat_Object*)this->master_obj), (RGE_Player*)owner, px, py,   // asm 0x55C672
                        0, 1, 1, 1, 0, 1, 1, 0, 0) == 0)   // asm 0x55C675-0x55C677
                {
                    placed = true;
                    break;
                }
            }
        }
        if (placed)                                     // asm 0x55C610/0x55C675 jz -> loc_55C816 (the immediate exit)
            break;
        for (int scan_row = anchor_y + 1; scan_row <= row - 1; ++scan_row)   // asm loc_55C6B6 (the two-column scan: the entry test = the ring head 0x55C6A4; the back-edge 0x55C78A)
        {
            unsigned __int8 terr = RGE_Map__get_terrain(map, col, scan_row);   // asm 0x55C6B6-0x55C6BA (the LEFT column; ecx = col re-loaded at loc_55C6B2)
            if (terr != 1 && terr != 2)                 // asm 0x55C6BF-0x55C6C5
            {
                px = (float)col + 0.5f;                 // asm 0x55C6C7-0x55C6E7 (fild [esp+col])
                py = (float)scan_row + 0.5f;            // asm 0x55C6EB-0x55C6FD (fild var_C)
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->vfptr->check_placement(((TRIBE_Master_Combat_Object*)this->master_obj), (RGE_Player*)owner, px, py,   // asm 0x55C708
                        0, 1, 1, 1, 0, 1, 1, 0, 0) == 0)   // asm 0x55C70B-0x55C70D
                {
                    placed = true;
                    break;
                }
            }
            terr = RGE_Map__get_terrain(map, mapcol, scan_row);   // asm 0x55C717-0x55C724 (the RIGHT column; ecx = mapcol)
            if (terr != 1 && terr != 2)                 // asm 0x55C724-0x55C72A
            {
                px = (float)mapcol + 0.5f;              // asm 0x55C72C-0x55C74C (fild dword ptr [esp+mapcol])
                py = (float)scan_row + 0.5f;            // asm 0x55C750-0x55C762
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->vfptr->check_placement(((TRIBE_Master_Combat_Object*)this->master_obj), (RGE_Player*)owner, px, py,   // asm 0x55C76D
                        0, 0, 1, 1, 0, 1, 1, 0, 0) == 0)   // asm 0x55C770-0x55C772 (the arg5 check_vis = 0 - the .c's arg-5 variant exact)
                {
                    placed = true;
                    break;
                }
            }
        }
        if (placed)                                     // asm 0x55C70B/0x55C770 jz -> loc_55C816
            break;

        if (col != 0)                                   // asm 0x55C798-0x55C79A (test ecx; jnz -> the col path)
        {
            if (col > 0)                                // asm 0x55C7B4 (jle skips - the SF from the test)
                --col;                                  // asm 0x55C7B6-0x55C7B7 (dec ecx; col = ecx)
        }
        else if (mapcol == map_w1 && anchor_y == 0 && row == map_h1)   // asm 0x55C79C-0x55C7B0 (the three-step chain: cmp eax,var_8 jnz; test edx jnz; cmp ebx,var_4 jz -> loc_55C7E9; the .c's single-condition break is the flow-render loss - THE .LST GROUND)
            break;                                      // asm -> loc_55C7E9 (the map exhausted)
        if (anchor_y > 0)                               // asm 0x55C7BB-0x55C7C0 (test edx; jle skips; the two shadow entries loc_55C7BB/55C7BD = the same semantics)
            --anchor_y;                                 // asm 0x55C7BF-0x55C7C0 (dec edx; var_18)
        if (mapcol < map_w1)                            // asm 0x55C7C4-0x55C7CE (cmp eax,var_8; jge skips)
            ++mapcol;                                   // asm 0x55C7D0-0x55C7D1
        if (row < map_h1)                               // asm 0x55C7D5-0x55C7D9 (cmp ebx,var_4; jge -> the ring head)
            ++row;                                      // asm 0x55C7DF-0x55C7E0
    }

    if (!placed)                                        // asm loc_55C7E9 (the exhausted path: the anchor position)
    {
        if (inside != 0)                                // asm 0x55C7EC-0x55C7EE
        {
            px = inside->world_x;                       // asm 0x55C7F0-0x55C7F6 (mov ecx,[eax+48h]; x = ecx)
            py = inside->world_y;                       // asm 0x55C7F3-0x55C7FA (mov edx,[eax+4Ch]; y = edx)
        }
        else
        {
            px = this->world_x;                        // asm 0x55C800-0x55C806
            py = this->world_y;                        // asm 0x55C803-0x55C80A
        }
    }

    RGE_Static_Object::set_location(px, py, this->world_z);   // asm loc_55C816-0x55C81E (the :3876 constant; the cross-class cast; z = [esi+50h]; edi/ebx = the candidate)
    if (this->inside_obj != 0)                         // asm 0x55C823-0x55C828
        exit_obj();                  // asm 0x55C82A-0x55C82E (slot 85 = +0x154; line-arith verified)
    teleport(px, py, this->world_z);   // asm 0x55C834-0x55C844 (slot 42 = +0xA8; the double return discarded - fstp st at 0x55C849)
    change_ownership((RGE_Player*)owner->world->players[0]);   // asm 0x55C844-0x55C859 (slot 47 = +0xBC; players @+0x4C (the TRIBE_Player* elements); [eax] = players[0]; the boundary cast - the .c's (RGE_Player *) render)
    move_to(0, px, py, this->world_z);   // asm 0x55C85F-0x55C86B (slot 70 = +0x118; target = 0)
    this->hp = 1.0f;                                   // asm 0x55C871 (mov dword ptr [esi+3Ch] @60, 1.0)
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::change_ownership - the unit ownership transfer to a
// new player. The 9 VUR visibility-record ids re-stamp first; the transfer
// proceeds only when the new owner owns this master (else the silent
// return). The unit is deselected, its attributes taken back, removed from
// the old owner's object list and added to the new one, the visibility
// re-explored when alive, the old owner's civilian/military population
// counters decremented (attributes [37]/[40]), the gbg_civ_override
// reconciled against the master's true unit civ (the gaia-owned units take
// the master civ or the new owner's culture), the owner field stored, the
// new owner's counters incremented, a fresh own-master cloned when the
// unit ran on a shared master (fog_flag carried from the new owner's
// master; los mirrored for herd animals, copy_id preserved for Jedi), the
// visibility re-explored, attributes given to the new owner, and the
// cargo-carrier group 53 unloads: each passenger settles via
// find_drop_location (skipping the loop on the first failure) with
// set_location + exit_obj + teleport + the UnitAI state restore, the
// remaining passengers exit_obj + destroy_obj, the notify queue purged at
// the world time, and the ownership-changed 523 notify fires.
// @0x0055B820 [0x55B820,0x55BBB4); void retn 4. idb_functions.h:3999.
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::change_ownership(RGE_Player* new_owner)
{

    TRIBE_Player* new_player = (TRIBE_Player*)new_owner;   // asm 0x55B814 (ebp = [esp+player]; the boundary cast - the .c's v2)
    float x_out;                                           // asm 0x55BAB4 lea eax,[esp+30h+x] - the find_drop_location x out
    float y_out;                                           // asm 0x55BAB4/0x55BAB8 - the y out (the original reuses the player-param slot; the distinct local = equivalent, the slot dead after 0x55B814)
    if (this->id >= 0)                                    // asm 0x55B82C-0x55B831 (mov eax,[esi+10h] @16; jl skips)
    {
        for (size_t vur = 0; vur < _countof(this->VUR_Ptrs); ++vur)   // asm 0x55B833-0x55B851 (ecx = esi+144h @324; edi = 9 = the declared [9])
        {
            if (this->VUR_Ptrs[vur] != 0)                 // asm 0x55B83E-0x55B842
                this->VUR_Ptrs[vur]->player = (char)new_player->id;   // asm 0x55B844-0x55B84A (mov dl,[ebp+0A0h] @160; mov [eax+5],dl)
        }
    }

    if (new_player->master_objects[((TRIBE_Master_Combat_Object*)this->master_obj)->id] != 0)   // asm 0x55B853-0x55B861 (edx = [ebp+74h]; movsx ecx,[eax+18h] @24; cmp [edx+ecx*4],0; jz -> the silent return)
    {
        if ((this->selected & 1) != 0)                    // asm 0x55B867-0x55B872 (al = [esi+46h] @70; test bl,al, bl = 1)
            RGE_Player__unselect_one_object((RGE_Player*)this->owner, (RGE_Static_Object*)this);   // asm 0x55B874-0x55B878 (the :2619 constant)
        RGE_Static_Object::take_attribute_from_owner();   // asm 0x55B87D-0x55B87F (the :3809 constant)
        this->owner->vfptr->removeObject(this->owner, (RGE_Static_Object*)this,   // asm 0x55B884-0x55B89A (the PLAYER vtbl slot 73 = +0x124, line-subtraction verified)
            this->sleep_flag, this->dopple_flag, this->player_object_node);   // asm (the flags @89/90; the node @+0x68)
        this->player_object_node = new_player->vfptr->addObject(new_player, (RGE_Static_Object*)this,   // asm 0x55B8A0-0x55B8B8 (slot 72 = +0x120)
            this->sleep_flag, this->dopple_flag);        // asm ([esi+68h] = eax - the node return)
        if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                      // asm 0x55B8BB-0x55B8C0 ([esi+58h] @88)
            unexplore_terrain((RGE_Player*)this->owner, 0, -1, 0);   // asm 0x55B8C2-0x55B8D0 (slot 89 = +0x164, line-arith verified)
        if (gbg_isCivilianUnit())       // asm 0x55B8D6-0x55B8DF (slot 9 = +0x24)
            this->owner->attributes[37] = this->owner->attributes[37] - 1.0f;   // asm 0x55B8E1-0x55B8F6 (fld [eax+94h] = [37]; fsub ds:const_f_one; fstp)
        else if (gbg_isMilitaryUnit())  // asm 0x55B8FE-0x55B907 (slot 8 = +0x20)
            this->owner->attributes[40] = this->owner->attributes[40] - 1.0f;   // asm 0x55B909-0x55B91E ([eax+0A0h] = [40])
        if (this->owner->id != new_player->id)            // asm 0x55B924-0x55B935 (cmp [ecx+0xA0h],[ebp+0xA0h]; jz skips)
        {
            if (RGE_Master_Static_Object__get_unit_civ((RGE_Master_Static_Object*)this->master_obj) != 0   // asm 0x55B937-0x55B941 (the get_unit_civ constant - OWNED, routes)
                && this->gbg_civ_override != RGE_Master_Static_Object__get_unit_civ((RGE_Master_Static_Object*)this->master_obj))   // asm 0x55B943-0x55B94E (cmp [esi+4],eax)
            {
                this->gbg_civ_override = RGE_Master_Static_Object__get_unit_civ((RGE_Master_Static_Object*)this->master_obj);   // asm 0x55B950-0x55B958 (the restore to the true unit civ)
            }
            else if (this->owner->id == 0                 // asm 0x55B95D-0x55B968 (test ecx; jnz skips - the gaia owner)
                && ((TRIBE_Master_Combat_Object*)this->master_obj)->master_type <= 70)   // asm 0x55B96D-0x55B971 (cmp byte [ecx+4],46h; ja skips - 70 = COMBAT)
            {
                if (RGE_Master_Static_Object__get_unit_civ((RGE_Master_Static_Object*)this->master_obj) != 0)   // asm 0x55B973-0x55B97A
                    this->gbg_civ_override = RGE_Master_Static_Object__get_unit_civ((RGE_Master_Static_Object*)this->master_obj);   // asm 0x55B97C-0x55B984
                else
                    this->gbg_civ_override = new_player->culture;   // asm 0x55B989-0x55B991 (xor ecx; mov cl,[ebp+0A5h] @165)
            }
        }
        this->owner = new_player;                         // asm 0x55B998 (mov [esi+18h],ebp - THE STORE)
        if (gbg_isCivilianUnit())       // asm 0x55B99B-0x55B9A0 (the dispatch runs with the NEW owner stored)
            this->owner->attributes[37] = this->owner->attributes[37] + 1.0f;   // asm 0x55B9A2-0x55B9B7 (fadd ds:const_f_one)
        else if (gbg_isMilitaryUnit())  // asm 0x55B9BF-0x55B9C8
            this->owner->attributes[40] = this->owner->attributes[40] + 1.0f;   // asm 0x55B9CA-0x55B9DF
        __int16 saved_copy_id = ((TRIBE_Master_Combat_Object*)this->master_obj)->copy_id;   // asm 0x55B9E5-0x55B9F1 (movsx edi,[ecx+1Ah] @26)
        bool have_master = this->own_master != 0;         // asm 0x55B9EE-0x55B9F0 (al = [esi+1AEh] @430; test)
        TRIBE_Master_Combat_Object* cloned = 0;
        if (!have_master)                                  // asm 0x55B9F4 (jnz skips the clone)
        {
            cloned = (TRIBE_Master_Combat_Object*)this->master_obj->vfptr->make_new_master(this->master_obj);   // asm 0x55B9F6-0x55B9F8 (the MASTER vtbl slot 13 = +0x34)
            have_master = cloned != 0;                     // asm 0x55B9FB-0x55B9FD (the alloc-fail skips the mirrors + the fields)
        }
        if (have_master)                                   // asm (the mirrors run iff own_master != 0 || the clone succeeded)
        {
            if (cloned != 0)                               // asm 0x55B9FF-0x55BA02
            {
                this->master_obj = (RGE_Master_Static_Object*)cloned;
                this->own_master = 1;                     // asm ([esi+1AEh] = bl, bl = 1)
            }
            ((TRIBE_Master_Combat_Object*)this->master_obj)->fog_flag = new_player->master_objects[((TRIBE_Master_Combat_Object*)this->master_obj)->id]->fog_flag;   // asm 0x55BA08-0x55BA18 (dl = [ecx+75h] @117; [eax+75h] = dl)
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 1)      // asm 0x55BA1B-0x55BA22 (cmp word [eax+1Eh],bx, bx = 1 - Herd Animal)
                ((TRIBE_Master_Combat_Object*)this->master_obj)->los = new_player->master_objects[((TRIBE_Master_Combat_Object*)this->master_obj)->id]->los;   // asm 0x55BA24-0x55BA31 (edx = [ecx+34h] @52; [eax+34h] = edx)
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 50)     // asm 0x55BA34-0x55BA3C (cmp word [eax+1Eh],32h - Jedi)
                ((TRIBE_Master_Combat_Object*)this->master_obj)->copy_id = saved_copy_id;   // asm 0x55BA3E (mov [eax+1Ah],di)
        }
        if (this->object_state == RGE_OBJECT_STATE_ACTIVE)                      // asm 0x55BA42-0x55BA46
            explore_terrain((RGE_Player*)this->owner, 0, -1, 0);   // asm 0x55BA48-0x55BA56 (slot 88 = +0x160, line-arith verified)
        RGE_Static_Object::give_attribute_to_owner();   // asm 0x55BA5C-0x55BA5E (the :3808 constant)
        if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 53)         // asm 0x55BA63-0x55BA6B (cmp word [edx+1Eh],35h - the cargo carrier)
        {
            int count = 0;                                 // asm 0x55BA71-0x55BA76 (the count read ONCE)
            if (this->objects != 0)                       // asm 0x55BA74-0x55BA76 ([esi+30h] @48)
                count = this->objects->Number_of_objects; // asm 0x55BA78 ([eax+4])
            for (int i = count - 1; i >= 0; --i)           // asm 0x55BA7B-0x55BA80 (lea ebx,[eax-1]; test; jl skips) / 0x55BB3E-0x55BB3F (dec ebx; jns)
            {
                RGE_Static_Object* cargo = (RGE_Static_Object*)this->objects->List[i];   // asm 0x55BA86-0x55BA9D (ecx = [objects] @0 = the List, re-read per iteration; edi = [ecx+ebx*4]; the idb->class cast)
                float radius_y = ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_y + ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_y;   // asm 0x55BA92-0x55BA9A (fld [eax+40h] @64; fadd st,st - x2)
                float radius_x = ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_x + ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_x;   // asm 0x55BAA9 (fld [eax+3Ch] @60; fadd st,st)
                if (RGE_Static_Object::find_drop_location(-1, &x_out, &y_out,   // asm 0x55BABE (the :3878 constant; the 9 pushes - the arg-area pre-allocation at 0x55BA91/0x55BAA3 overwritten by the radius fstp stores)
                        cargo->master_obj, cargo, this->world_x, this->world_y, radius_x, radius_y) == 0)   // asm 0x55BAC3-0x55BAC5 (test al; jz -> the loop end)
                    break;
                RGE_Static_Object__set_location((RGE_Static_Object*)cargo, this->world_x, this->world_y, this->world_z);   // asm 0x55BAC7-0x55BAD5 (the :3876 constant)
                cargo->exit_obj();                         // asm 0x55BADA-0x55BADE (slot 85 = +0x154; the named virtual on the converted class)
                cargo->teleport(x_out, y_out, this->world_z);   // asm 0x55BAE4-0x55BAFE (slot 42 = +0xA8; the y = the find_drop_location y-out; fstp st discard)
                UnitAIModule* cargo_ai = RGE_Static_Object__unitAI((RGE_Static_Object*)cargo);   // asm 0x55BB00-0x55BB05 (the :261 constant)
                if (cargo_ai != 0)                         // asm 0x55BB07
                {
                    unsigned __int8 state = cargo_ai->stateValue;   // asm 0x55BB0B-0x55BB10 (mov dl,[eax+169h])
                    cargo_ai->vfptr->setState(cargo_ai, state);   // asm 0x55BB1C-0x55BB2A (the UnitAIModule vtbl slot 49 = +0xC4)
                    UnitAIModule__removeCurrentTarget(cargo_ai);   // asm 0x55BB32-0x55BB39 (the constant)
                }
            }
            int count_after = 0;                           // asm 0x55BB45-0x55BB4C (the count RE-READ after the unloads)
            if (this->objects != 0)
                count_after = this->objects->Number_of_objects;
            for (int i = count_after - 1; i >= 0; --i)     // asm 0x55BB4F-0x55BB54 / 0x55BB72-0x55BB73
            {
                RGE_Static_Object* cargo = (RGE_Static_Object*)this->objects->List[i];   // asm 0x55BB56-0x55BB5B (edx = [objects] @0; edi = [eax+ebx*4])
                cargo->exit_obj();                         // asm 0x55BB5E-0x55BB62 (slot 85)
                cargo->destroy_obj();                      // asm 0x55BB68-0x55BB6C (slot 56 = +0xE0)
            }
        }
        if (this->unitAIValue != 0)                       // asm 0x55BB75-0x55BB7B ([esi+7Ch] @124)
            UnitAIModule__purgeNotifyQueue(this->unitAIValue, this->owner->world->world_time);   // asm 0x55BB7D-0x55BB8A (the :527 constant; world_time @+0x10)
        notify(this->id, this->id, 523, new_player->id, 0, 0);   // asm 0x55BB8F-0x55BBA8 (slot 120 = +0x1E0; 20Bh = 523 - the ownership-changed notify, the registry candidate)
    }
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::update - the per-tick combat update. The Jedi Force
// recharge (group 50 alive: attribute_amount_held += the Force Recharging
// Rate x the world delta, clamped at 100, the type = 34 Force); the
// special-attack charge-up animation toggled by the UnitAI alert mode
// while the action list is empty; the suicide-droid self-destruct (a
// dead-alive expl unit area-attacks its own position); the base RGE_
// Combat update; then the three regeneration ladders on berserker_timer -
// the hero-flag units at the fixed 2s interval, the biological units at
// attributes[96] (Berserker Heal Timer), the isMaster units at
// attributes[49] - each +1 hp per interval while hp < the master's hp,
// clamped at the master's hp. @0x0055A760 [0x55A760,0x55AB6E);
// unsigned __int8 retn. idb_functions.h:3990.
// ----------------------------------------------------------------------------
unsigned __int8 TRIBE_Combat_Object::update()
{

    if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 50 && this->object_state == RGE_OBJECT_STATE_ACTIVE)   // asm 0x55A76E-0x55A778 (word cmp 32h = 50; cmp [esi+58h] @88, bl = 2)
    {
        double held53 = (double)this->owner->attributes[35]   // asm 0x55A783-0x55A795 (fld [edx+8Ch] = [35]; fmul [eax+0A8h] = the delta; fadd - the 53-bit chain)
            * (double)this->owner->world->world_time_delta_seconds
            + (double)this->attribute_amount_held;
        this->attribute_amount_held = (float)held53;          // asm 0x55A798 (fst [esi+54h] @84 - the m32 store, no pop)
        if (held53 >= 100.0)                                  // asm 0x55A79B-0x55A7A6 (fcomp flt_6565EC = 100.0 - the UNROUNDED st0 compare, the fst-does-not-pop class; test ah,1; jnz skips)
            this->attribute_amount_held = 100.0f;             // asm 0x55A7A8 (mov dword ptr [esi+54h], 100.0)
        this->attribute_type_held = 34;                    // asm 0x55A7AF (mov word [esi+5Ch] @92, 22h = 34 Force)
    }
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_flag == 2         // asm 0x55A7B5-0x55A7BB (cmp [ecx+1C0h] @448, bl = 2)
        && ((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_sprite_id > -1)   // asm 0x55A7C1-0x55A7C8 (cmp dword [ecx+1BCh] @444, -1; jle skips)
    {
        if (this->unitAIValue != 0                         // asm 0x55A7CE-0x55A7D3 ([esi+7Ch] @124)
            && UnitAIModule__alertMode(this->unitAIValue) != 0   // asm 0x55A7D5-0x55A7DC (the constant)
            && !RGE_Action_List__have_action(this->actions))   // asm 0x55A7DE-0x55A7EB (the constant; [esi+13Ch] @316)
        {
            if (!this->using_special_attack_animation)     // asm 0x55A7ED-0x55A7F5 ([esi+1B5h] @437)
            {
                RGE_Sprite* sprite = this->owner->world->sprites[((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_sprite_id];   // asm 0x55A7F7-0x55A816 (world @+0x8C; sprites @+0x44)
                RGE_Active_Sprite_List__add_sprite(this->sprite_list, sprite, 60, 0, 0,   // asm 0x55A81F-0x55A824 (the constant; [esi+24h] @36; order = 3Ch = 60; the facet @+0x45)
                    this->facet);
                RGE_Active_Sprite_List__set_sprite_flag(this->sprite_list, sprite, 2u);   // asm 0x55A829-0x55A82A
                this->using_special_attack_animation = 1;  // asm 0x55A82E
            }
        }
        else if (this->using_special_attack_animation)     // asm 0x55A837-0x55A83F (the else arm: no unitAI / no alert / an action pending)
        {
            RGE_Active_Sprite_List__remove_sprite(this->sprite_list,   // asm 0x55A841-0x55A85D
                this->owner->world->sprites[((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_sprite_id]);
            this->using_special_attack_animation = 0;      // asm 0x55A862
        }
    }
    if (X87_LT_NAN(this->hp, 1.0f)                         // asm 0x55A869-0x55A877 (fld hp @60; fcomp const_f_one; test ah,1 = C0-ONLY = {<, NaN}; jz skips - the .c's literal < was the wrong NaN form)
        && this->object_state == RGE_OBJECT_STATE_ACTIVE                         // asm 0x55A879-0x55A87C
        && (expl_installed ? !is_not_expl(((TRIBE_Master_Combat_Object*)this->master_obj)->id)   // asm 0x55A87E-0x55A887 (THE EXPL_DROID BAKE: the vanilla cmp word [ecx+18h] @24, 4D7h = 1239 replaced by the txt-driven is_not_expl; the flags propagate into the original jnz at 0x55A887; the hook retired in expldroid.cpp)
            : ((TRIBE_Master_Combat_Object*)this->master_obj)->id == 1239u))
    {
        area_attack(this->world_x, this->world_y,   // asm 0x55A889-0x55A89E (slot 237 = +0x3B4; the pushes: x,y,z,this,0,0 - the self-attacker, no ignore/target; the class->idb arg cast)
            this->world_z, (RGE_Combat_Object*)this, 0, 0);
    }
    unsigned __int8 result = RGE_Combat_Object::update();   // asm 0x55A8A4-0x55A8AA (the CONSTANT -> routes; bl = al)
    if (((TRIBE_Master_Combat_Object*)this->master_obj)->hero_flag)                       // asm 0x55A8AB-0x55A8B8 (al = [ecx+1C1h] @449)
    {
        if (this->hp >= 1.0f                               // asm 0x55A8BE-0x55A8CC (fcomp one; C0 = below -> skip; the literal >= MATCH)
            && (double)((TRIBE_Master_Combat_Object*)this->master_obj)->hp > (double)this->hp)   // asm 0x55A8D2-0x55A8E6 (movsx the i16 hp @+0x32; fild; fcomp hp; test ah,41h = {<=, NaN} -> skip)
        {
            double timer53 = (double)this->owner->world->world_time_delta_seconds   // asm 0x55A8EC-0x55A8FB (fld delta @+0xA8; fadd - the 53-bit sum)
                + (double)this->berserker_timer;
            this->berserker_timer = (float)timer53;                        // asm 0x55A901 (fst [esi+1C0h] @448 - the m32 store, no pop)
            if (timer53 >= 2.0)                                    // asm 0x55A907-0x55A912 (fcomp flt_6635AC = 2.0 - the UNROUNDED st0 compare, the fst-does-not-pop class; C0 = below -> done)
            {
                do                                          // asm loc_55A914
                {
                    this->berserker_timer = this->berserker_timer - 2.0f;   // asm 0x55A914-0x55A920 (fld; fsub flt_6635AC; fstp - the m32 store-round, the loop compare reloads it at 0x55A949)
                    this->hp = this->hp + 1.0f;           // asm 0x55A926-0x55A92F (fadd const_f_one; fst - exact: hp < the master hp <= 32767 < 2^24)
                    if (this->hp >= (float)((TRIBE_Master_Combat_Object*)this->master_obj)->hp)   // asm 0x55A932-0x55A947 (fild [ecx+32h]; fxch; fcompp; C0 = below -> the loop tail)
                    {
                        this->hp = (float)((TRIBE_Master_Combat_Object*)this->master_obj)->hp;   // asm loc_55A95E-0x55A96A (fild; fstp - the i16->float conversion)
                        break;                              // asm -> loc_55A96D
                    }
                } while (this->berserker_timer >= 2.0f);   // asm 0x55A949-0x55A95A (fld [esi+1C0h] - the ROUNDED reload; fcomp; C0 = below -> out)
            }
        }
    }
    bool is_master = gbg_isMaster();    // asm 0x55A96D-0x55A976 (slot 13 = +0x34)
    if (!is_master                                         // THE REGENFIX BAKE (processunit.cpp): the mod's air-units regen extension - the Bomber/Fighter/Air-Transport groups with the regen knob set join the isMaster [49] ladder
        && (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 43          // asm (cmp ax,43 - Bomber)
            || ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 48       // asm (cmp ax,48 - Fighter)
            || ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 59       // asm (cmp ax,59 - Air Transport; the jnz not-allowed fall-through = the 59 allowed)
            )
        && this->owner->attributes[212] > 0.0f)           // asm (fld [eax+350h] = [212]; fcomp const_f_zero = 0.0f; test ah,41h; jz -> allowed - the literal > MATCH, NaN -> not allowed)
        is_master = true;                                  // asm (the stub's _regenAllowed -> jmp 0x55A97C - the isMaster [49] ladder head)
    if (!is_master)                                        // asm 0x55A974-0x55A976 (the vanilla test al,al; jz -> the biological ladder - the baked gate = the extended is_master)
    {
        if ((((TRIBE_Master_Combat_Object*)this->master_obj)->object_flags & 0x20) != 0)  // asm 0x55AA6F-0x55AA7D (mov eax,[edi+0xAC] @172; shr eax,5; test al,1 - bit 5 = the BIOLOGICAL flag, the registry)
        {
            if (this->owner->attributes[96] > 0.0f         // asm 0x55AA83-0x55AA9D (fld [ecx+180h] = [96] Berserker Heal Timer; fcomp zero; test ah,41h = {<=, NaN} -> skip; the literal > MATCH)
                && this->hp >= 1.0f                        // asm 0x55AAA3-0x55AAB1
                && (double)((TRIBE_Master_Combat_Object*)this->master_obj)->hp > (double)this->hp)   // asm 0x55AAB7-0x55AACB
            {
                double timer53 = (double)this->owner->world->world_time_delta_seconds   // asm 0x55AAD7-0x55AAE3 (fld delta; fadd - the 53-bit sum)
                    + (double)this->berserker_timer;
                this->berserker_timer = (float)timer53;                        // asm 0x55AAE3-ish (fst [esi+1C0h] - the m32 store, no pop)
                if (timer53 >= this->owner->attributes[96])   // asm 0x55AAEF-0x55AB00 (fcomp [eax+180h] - the UNROUNDED st0 compare, the fst-does-not-pop class; C0 = below -> done)
                {
                    do                                      // asm loc_55AB02
                    {
                        this->berserker_timer = this->berserker_timer - this->owner->attributes[96];   // asm 0x55AB02-0x55AB0A (fsub [ecx]; fstp - the m32 store-round, reloaded at 0x55AB39)
                        this->hp = this->hp + 1.0f;       // asm 0x55AB10-0x55AB19 (exact, the same domain argument)
                        if (this->hp >= (float)((TRIBE_Master_Combat_Object*)this->master_obj)->hp)   // asm 0x55AB1C-0x55AB2E (fcompp; C0 = below -> the loop tail)
                        {
                            this->hp = (float)((TRIBE_Master_Combat_Object*)this->master_obj)->hp;   // asm loc_55AB59-0x55AB65
                            break;                          // asm -> loc_55AB68
                        }
                    } while (this->berserker_timer >= this->owner->attributes[96]);   // asm 0x55AB33-0x55AB50 (fld [esi+1C0h]; fcomp [eax+180h]; C0 = below -> out)
                }
            }
        }
    }
    else
    {
        if (this->owner->attributes[49] > 0.0f             // asm 0x55A97C-0x55A996 (fld [eax+0C4h] = [49]; fcomp zero; test ah,41h -> skip; the literal > MATCH)
            && this->hp >= 1.0f                            // asm 0x55A99C-0x55A9AA
            && (double)((TRIBE_Master_Combat_Object*)this->master_obj)->hp > (double)this->hp)   // asm 0x55A9B0-0x55A9C7
        {
            double timer53 = (double)this->owner->world->world_time_delta_seconds   // asm 0x55A9D1-0x55A9DF (fld delta; fadd - the 53-bit sum)
                + (double)this->berserker_timer;
            this->berserker_timer = (float)timer53;                        // asm 0x55A9DF (fst [esi+1C0h] - the m32 store, no pop)
            if (timer53 >= this->owner->attributes[49])   // asm 0x55A9E5-0x55A9FC (fcomp [eax+0C4h] - the UNROUNDED st0 compare, the fst-does-not-pop class; C0 = below -> done)
            {
                do                                          // asm loc_55AA02
                {
                    this->berserker_timer = this->berserker_timer - this->owner->attributes[49];   // asm 0x55AA02-0x55AA0A (fsub [ecx])
                    this->hp = this->hp + 1.0f;           // asm 0x55AA10-0x55AA19
                    if (this->hp >= (float)((TRIBE_Master_Combat_Object*)this->master_obj)->hp)   // asm 0x55AA1C-0x55AA2E
                    {
                        this->hp = (float)((TRIBE_Master_Combat_Object*)this->master_obj)->hp;   // asm loc_55AA59-0x55AA66
                        break;                              // asm -> loc_55AB68
                    }
                } while (this->berserker_timer >= this->owner->attributes[49]);   // asm 0x55AA33-0x55AA50
            }
        }
    }
    return result;                                          // asm loc_55AB68 (mov al, bl)
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::initUnitAI - the UnitAI module factory. The existing
// module (unitAIValue @124) is deleted through its own scalar-deleting
// thunk and the pointer cleared; then the object_group switch builds the
// replacement module: the scenery/resource groups get none, the herd gets
// the base UnitAIModule, the hunted/elephant/lion animals get their
// animal modules, walls/farms/gates/fortresses/turrets/buildings get the
// Building module - unless the group is a turret/fortress or the master
// carries a volley missile, in which case the Tower module - the naval
// groups get Siege/Trade/Fishing/Transport modules, the artifact carriers
// (command base/holocron) get the Artifact module with quest state 5, the
// jedi/medic/worker get their modules, and everything else defaults to
// the Soldier module. The ctor quest-state argument is 10 everywhere
// except the Artifact's 5. The allocation-unwind SEH (chunk 0x644B10, the
// var_4 state machine over the 15 arms) renders as the M11 scoped
// __except per arm. @0x0055D430 [0x55D430,0x55D855); void retn.
// idb_functions.h:4020.
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::initUnitAI()
{

    if (this->unitAIValue != 0)                           // asm 0x55D44A-0x55D44F ([esi+7Ch] @124)
    {
        this->unitAIValue->vfptr->__vecDelDtor(this->unitAIValue, 1u);   // asm 0x55D451-0x55D455 (the UnitAIModule vtbl slot 0)
        this->unitAIValue = 0;                            // asm 0x55D457
    }
    __int16 group = ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group;       // asm 0x55D45E-0x55D465 (edi = [esi+14h]; ax = [edi+1Eh] @30)
    switch (group)                                         // asm 0x55D468-0x55D47A (the (group-1) 60-case table byte_55D894 + jpt_55D47A)
    {
    case 1:
    {
        UnitAIModule* module = 0;
        __try
        {
            module = (UnitAIModule*)operator_new_internal(sizeof(UnitAIModule));   // asm 0x55D481-0x55D486 (push 1A0h; case 1)
            if (module != 0)
                this->unitAIValue = UnitAIModule__UnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D4A2-0x55D4AC (iQS = 10)
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-0 fold)
        {
        }
        break;
    }
    case 3: case 20: case 22: case 23: case 24: case 25: case 26: case 27:   // asm -> loc_55D845 (the no-AI groups: the unitAIValue stays 0)
    case 29: case 30: case 31: case 41: case 42:
        break;
    case 4: case 46:
    {
        TribeHuntedAnimalUnitAIModule* module = 0;
        __try
        {
            module = (TribeHuntedAnimalUnitAIModule*)operator_new_internal(sizeof(TribeHuntedAnimalUnitAIModule));   // asm 0x55D4C0-0x55D4C5 (push 1ACh; cases 4,46)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeHuntedAnimalUnitAIModule__TribeHuntedAnimalUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D4E1-0x55D4EB
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-1 fold)
        {
        }
        break;
    }
    case 60:
    {
        TribeElephantUnitAIModule* module = 0;
        __try
        {
            module = (TribeElephantUnitAIModule*)operator_new_internal(sizeof(TribeElephantUnitAIModule));   // asm 0x55D4FF-0x55D504 (push 1ACh; case 60)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeElephantUnitAIModule__TribeElephantUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D520-0x55D52A
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-2 fold)
        {
        }
        break;
    }
    case 5:
    {
        TribeLionUnitAIModule* module = 0;
        __try
        {
            module = (TribeLionUnitAIModule*)operator_new_internal(sizeof(TribeLionUnitAIModule));   // asm 0x55D53E-0x55D543 (push 1A4h; case 5)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeLionUnitAIModule__TribeLionUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D55F-0x55D569
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-3 fold)
        {
        }
        break;
    }
    case 6: case 7: case 8: case 9: case 10: case 18:
        if (group == 10                                    // asm 0x55D775-0x55D779 (cmp ax,0Ah jz -> the tower)
            || group == 9                                  // asm 0x55D77B-0x55D77F (cmp ax,9 jz -> the tower)
            || ((TRIBE_Master_Combat_Object*)this->master_obj)->volley_missile_id >= 0)  // asm 0x55D781-0x55D789 ([edi+1B8h] @440; test; jge -> the tower - >= 0 ordered)
        {
            TribeTowerUnitAIModule* module = 0;
            __try
            {
                module = (TribeTowerUnitAIModule*)operator_new_internal(sizeof(TribeTowerUnitAIModule));   // asm loc_55D7CA-0x55D7CF (push 1A0h)
                if (module != 0)
                    this->unitAIValue = (UnitAIModule*)TribeTowerUnitAIModule__TribeTowerUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D7E7-0x55D7F1
            }
            __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-0Ch fold)
            {
            }
        }
        else
        {
            TribeBuildingUnitAIModule* module = 0;
            __try
            {
                module = (TribeBuildingUnitAIModule*)operator_new_internal(sizeof(TribeBuildingUnitAIModule));   // asm 0x55D78B-0x55D790 (push 1A0h)
                if (module != 0)
                    this->unitAIValue = (UnitAIModule*)TribeBuildingUnitAIModule__TribeBuildingUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D7AC-0x55D7B6
            }
            __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-0Dh fold)
            {
            }
        }
        break;
    case 11: case 16: case 32: case 33: case 34: case 35: case 36: case 37: case 40:
    {
        TribeSiegeUnitAIModule* module = 0;
        __try
        {
            module = (TribeSiegeUnitAIModule*)operator_new_internal(sizeof(TribeSiegeUnitAIModule));   // asm 0x55D57D-0x55D582 (push 1A0h; cases 11,16,32-37,40)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeSiegeUnitAIModule__TribeSiegeUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D59E-0x55D5A8
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-4 fold)
        {
        }
        break;
    }
    case 12: case 45:
    {
        TribeTradeShipUnitAIModule* module = 0;
        __try
        {
            module = (TribeTradeShipUnitAIModule*)operator_new_internal(sizeof(TribeTradeShipUnitAIModule));   // asm 0x55D6F7-0x55D6FC (push 1A0h; cases 12,45)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeTradeShipUnitAIModule__TribeTradeShipUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D718-0x55D722
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-0Ah fold)
        {
        }
        break;
    }
    case 14:
    {
        TribeFishingShipUnitAIModule* module = 0;
        __try
        {
            module = (TribeFishingShipUnitAIModule*)operator_new_internal(sizeof(TribeFishingShipUnitAIModule));   // asm 0x55D6B8-0x55D6BD (push 1A0h; case 14)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeFishingShipUnitAIModule__TribeFishingShipUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D6D9-0x55D6E3
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-9 fold)
        {
        }
        break;
    }
    case 17: case 59:
    {
        TribeTransportShipUnitAIModule* module = 0;
        __try
        {
            module = (TribeTransportShipUnitAIModule*)operator_new_internal(sizeof(TribeTransportShipUnitAIModule));   // asm 0x55D736-0x55D73B (push 1A0h; cases 17,59)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeTransportShipUnitAIModule__TribeTransportShipUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D757-0x55D761
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-0Bh fold)
        {
        }
        break;
    }
    case 21: case 28:
    {
        TribeArtifactUnitAIModule* module = 0;
        __try
        {
            module = (TribeArtifactUnitAIModule*)operator_new_internal(sizeof(TribeArtifactUnitAIModule));   // asm 0x55D5BC-0x55D5C1 (push 1A0h; cases 21,28)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeArtifactUnitAIModule__TribeArtifactUnitAIModule(module, (RGE_Static_Object*)this, 5);   // asm 0x55D5DD-0x55D5E7 (iQS = 5)
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-5 fold)
        {
        }
        break;
    }
    case 50: case 51:
    {
        TribePriestUnitAIModule* module = 0;
        __try
        {
            module = (TribePriestUnitAIModule*)operator_new_internal(sizeof(TribePriestUnitAIModule));   // asm 0x55D63A-0x55D63F (push 1A0h; cases 50,51)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribePriestUnitAIModule__TribePriestUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D65B-0x55D665
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-7 fold)
        {
        }
        break;
    }
    case 54:
    {
        TribeMedicUnitAIModule* module = 0;
        __try
        {
            module = (TribeMedicUnitAIModule*)operator_new_internal(sizeof(TribeMedicUnitAIModule));   // asm 0x55D679-0x55D67E (push 1A0h; case 54)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeMedicUnitAIModule__TribeMedicUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D69A-0x55D6A4
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-8 fold)
        {
        }
        break;
    }
    case 58:
    {
        TribeCivilianUnitAIModule* module = 0;
        __try
        {
            module = (TribeCivilianUnitAIModule*)operator_new_internal(sizeof(TribeCivilianUnitAIModule));   // asm 0x55D5FB-0x55D600 (push 1A0h; case 58)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeCivilianUnitAIModule__TribeCivilianUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D61C-0x55D626
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-6 fold)
        {
        }
        break;
    }
    default:
    {
        TribeSoldierUnitAIModule* module = 0;
        __try
        {
            module = (TribeSoldierUnitAIModule*)operator_new_internal(sizeof(TribeSoldierUnitAIModule));   // asm def_55D47A-0x55D80A (push 1A0h; the default cases)
            if (module != 0)
                this->unitAIValue = (UnitAIModule*)TribeSoldierUnitAIModule__TribeSoldierUnitAIModule(module, (RGE_Static_Object*)this, 10);   // asm 0x55D822-0x55D82C (the derived->base result cast)
            else
                this->unitAIValue = 0;                    // asm 0x55D840-0x55D842 (loc_55D840 - the fail store; the head-cleared zero makes it redundant-equivalent)
        }
        __except (operator_delete_internal(module), EXCEPTION_CONTINUE_SEARCH)   // SEH chunk 0x644B10 (the state-0Eh fold)
        {
        }
        break;
    }
}
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::set_object_state - the object state transition. When
// the world is not in a game (game_state == 0), a Command Base (group 21)
// that is still alive and receives a death state repositions as the
// artifact instead of dying. The death visuals for new >= 3 while still
// alive: the garrison sprite removed when the cargo list has occupants,
// the damage-sprite list stripped, hp zeroed. The Jedi-with-Holocron
// (group 51) death spawns the holocron drop master 285 at the position
// via player 0's make_new_object. The cargo-carrier group 53 unloads its
// passengers front-to-back while garrisoned nowhere: each passenger takes
// the next slot of the 10-position drop ring around the carrier body
// (or find_drop_location when the ring slots are exhausted), settles via
// set_location + exit_obj + teleport + the UnitAI state restore, and the
// unload aborts when find_drop_location fails or the slot lands on the
// -1 sentinel. A death transition (new == 3 exactly, still alive) refunds
// the summed build_inventory cost into the owner's score sums - the
// Buildings only when nothing is linked (master ids 82 and 276 excluded
// from the buildings-value refund) - into Object Cost Sum plus Value
// Current Buildings for the Building master type, Object Cost Sum plus
// Value Current Units for everything else, each clamped at zero. The base
// RGE_Static_Object state store always runs. @0x0055AD30
// [0x55AD30,0x55B1D9); void retn 4. idb_functions.h:3996.
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::set_object_state(char new_object_state)
{

    if (this->owner->world->game_state == 0               // asm 0x55AD3B-0x55AD46 (mov al,[ecx+29h] @41; test; jnz -> the main path)
        && new_object_state >= RGE_OBJECT_STATE_KILLED                           // asm 0x55AD48-0x55AD4D (cmp 3; jb -> the base - the UNSIGNED byte compare)
        && this->object_state <= RGE_OBJECT_STATE_ACTIVE                        // asm 0x55AD53-0x55AD57 (cmp byte [esi+58h] @88, 2; ja -> the visuals head)
        && ((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 21)          // asm 0x55AD59-0x55AD61 (cmp word [edx+1Eh] @30, 15h)
    {
        TRIBE_Combat_Object::reposition_artifact();   // asm 0x55AD63-0x55AD65 (the CONSTANT :4007 -> routes through reposition_artifact_new)
        return;                                            // asm 0x55AD6A-0x55AD70
    }
    if (new_object_state >= RGE_OBJECT_STATE_KILLED)                             // asm loc_55AD73 (cmp 3; jb -> the base)
    {
        if (this->object_state <= RGE_OBJECT_STATE_ACTIVE)                      // asm 0x55AD7E-0x55AD82 (cmp byte [esi+58h] @88, 2; ja -> the refund block)
        {
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->garrison_sprite != 0)   // asm 0x55AD88-0x55AD95 ([eax+1C4h] @452)
            {
                if (this->objects != 0                    // asm 0x55AD97-0x55AD9C ([esi+30h] @48)
                    && this->objects->Number_of_objects > 0)   // asm 0x55AD9E-0x55ADA1 ([eax+4]; jle skips)
                    RGE_Active_Sprite_List__remove_sprite(this->sprite_list,   // asm 0x55ADA3-0x55ADA7 (the constant; [esi+24h] @36)
                        ((TRIBE_Master_Combat_Object*)this->master_obj)->garrison_sprite);
            }
            if (this->sprite_list != 0)                   // asm 0x55ADAC-0x55ADAF
            {
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->damage_sprite_num != 0)   // asm 0x55ADB1-0x55ADBE (cl = [eax+0A3h] @419)
                {
                    for (int i = 0; i < ((TRIBE_Master_Combat_Object*)this->master_obj)->damage_sprite_num; ++i)   // asm loc_55ADC0-0x55ADE0 (edi; cmp edi,ecx jl)
                        RGE_Active_Sprite_List__remove_sprite(this->sprite_list,   // asm 0x55ADC0-0x55ADCD (the constant; [eax+0A4h] @420; [ecx+i*8] = the sprite ptr @0, the 8-byte stride)
                            ((TRIBE_Master_Combat_Object*)this->master_obj)->damage_sprites[i].sprite);
                }
            }
            this->hp = 0.0f;                              // asm 0x55ADE5 ([esi+3Ch] @60 = ebp/0)
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 51)     // asm 0x55ADE8-0x55ADED (cmp word [edx+1Eh], 33h - Jedi w/Holocron)
            {
                TRIBE_Player* spawner = this->owner->world->players[0];   // asm 0x55ADF9-0x55AE05 (players @+0x4C; ecx = [edx] = players[0])
                spawner->vfptr->make_new_object(spawner, 285,   // asm 0x55AE08-0x55AE11 (the PLAYER vtbl slot 45 = +0xB4 dispatched on PLAYERS[0]'s vtable with players[0] as the receiver - the spawn runs ON player 0, not on the dying owner; push 11Dh = 285 - THE HOLOCRON SPAWN)
                    this->world_x, this->world_y, this->world_z, 0);
            }
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 53      // asm 0x55AE17-0x55AE1F (cmp word [eax+1Eh], 35h - the cargo carrier)
                && this->objects != 0                     // asm 0x55AE25-0x55AE2A ([esi+30h])
                && this->inside_obj == 0                  // asm 0x55AE30-0x55AE33 ([esi+2Ch] @44 - the NOT-garrisoned gate)
                && this->objects->Number_of_objects > 0)  // asm 0x55AE39-0x55AE3E ([eax+4]; jle skips)
            {
                int slot = 0;                              // asm (ebp)
                while (true)                               // asm loc_55AE44 (the back-edge 0x55B048)
                {
                    RGE_Static_Object* cargo = (RGE_Static_Object*)this->objects->List[0];   // asm 0x55AE44-0x55AE4E (ecx = [eax] @0 = the List, re-read per iteration; edi = [ecx] = List[0] - ALWAYS the first)
                    float px = 0.0f;                       // asm 0x55AE4E
                    float py = 0.0f;                       // asm 0x55AE56
                    float radius_x = ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_x;   // asm 0x55AE5E-0x55AE65 (fld [eax+3Ch] @60; fst; fstp var_14 - the local copy)
                    float radius_y = ((TRIBE_Master_Combat_Object*)this->master_obj)->radius_y;   // asm 0x55AE69-0x55AE70 ([eax+40h] @64)
                    bool settle = true;                    // the data form of the jz-to-loc_55B04E exits
                    switch (slot)                          // asm 0x55AE74-0x55AE7A (cmp ebp,9; ja default; jmp off_55B1DC[ebp*4] - the 10-slot drop ring)
                    {
                    case 0:                                // asm loc_55AE81
                        px = this->world_x;
                        py = (float)((double)this->world_y - (double)radius_y - 0.5);
                        break;
                    case 1:                                // asm loc_55AE9E/0x55AF3A
                        px = this->world_x;
                        py = (float)((double)radius_y + (double)this->world_y + 0.5);
                        break;
                    case 2:                                // asm loc_55AEAA
                        px = (float)((double)this->world_x - (double)radius_x - 0.5);
                        py = this->world_y;
                        break;
                    case 3:                                // asm loc_55AEC7
                        px = (float)((double)radius_x + (double)this->world_x + 0.5);
                        py = this->world_y;
                        break;
                    case 4:                                // asm loc_55AEE4
                        px = (float)((double)this->world_x - (double)radius_x - 0.5);
                        py = (float)((double)this->world_y - (double)radius_y - 0.5);
                        break;
                    case 5:                                // asm loc_55AF0B
                        px = (float)((double)radius_x + (double)this->world_x + 0.5);
                        py = (float)((double)this->world_y - (double)radius_y - 0.5);
                        break;
                    case 6:                                // asm loc_55AF1A
                        px = (float)((double)radius_x + (double)this->world_x + 0.5);
                        py = (float)((double)radius_y + (double)this->world_y + 0.5);
                        break;
                    case 7:                                // asm loc_55AF29
                        px = (float)((double)this->world_x - (double)radius_x - 0.5);
                        py = (float)((double)radius_y + (double)this->world_y + 0.5);
                        break;
                    case 8:                                // asm loc_55AF4D
                        px = (float)((double)this->world_x - (double)radius_x - 1.0);
                        py = this->world_y;
                        break;
                    case 9:                                // asm loc_55AF67
                        px = (float)((double)radius_x + (double)this->world_x + 1.0);
                        py = this->world_y;
                        break;
                    default:                               // asm loc_55AF81
                        if (RGE_Static_Object::find_drop_location(-1, &px, &py,   // asm 0x55AF81-0x55AFA6 (the :3878 constant; the 9 pushes: -1,&x,&y,m_obj,obj,drop_x,drop_y,radius_y,radius_x)
                                cargo->master_obj, cargo, this->world_x, this->world_y, radius_x, radius_y) == 0)   // asm 0x55AFAB-0x55AFAD (test al; jz loc_55B04E)
                            settle = false;
                        break;
                    }
                    if (!settle)                           // asm 0x55AFAD (jz loc_55B04E - the unload aborts to the refund block)
                        break;
                    if (X87_EQ_NAN(px, -1.0f))             // asm 0x55AFB3-0x55AFC2 (fld x; fcomp flt_6545C8 = -1.0; test ah,40h = C3-ONLY = {==, NaN}; jnz -> the abort - the .c's literal == was the wrong NaN form)
                        break;
                    RGE_Static_Object__set_location((RGE_Static_Object*)cargo, this->world_x, this->world_y, this->world_z);   // asm 0x55AFC8-0x55AFD6 (the :3876 constant)
                    cargo->exit_obj();                     // asm 0x55AFDB-0x55AFDF (slot 85 = +0x154)
                    cargo->teleport(px, py, this->world_z);   // asm 0x55AFE5-0x55AFFF (slot 42 = +0xA8; fstp st discard)
                    UnitAIModule* cargo_ai = RGE_Static_Object__unitAI((RGE_Static_Object*)cargo);   // asm 0x55B001-0x55B006 (the :261 constant)
                    if (cargo_ai != 0)                     // asm 0x55B008
                    {
                        unsigned __int8 state = cargo_ai->stateValue;   // asm 0x55B00C-0x55B011 (mov cl,[eax+169h])
                        cargo_ai->vfptr->setState(cargo_ai, state);   // asm 0x55B01D-0x55B02B (the UnitAIModule vtbl slot 49 = +0xC4)
                        UnitAIModule__removeCurrentTarget(cargo_ai);   // asm 0x55B033-0x55B03A (the constant)
                    }
                    ++slot;                                // asm 0x55B042 (inc ebp)
                    if (this->objects->Number_of_objects <= 0)   // asm 0x55B043-0x55B048 (the count RE-READ after the exit)
                        break;                             // asm (the fall to loc_55B04E)
                }
            }
        }
        if (new_object_state == RGE_OBJECT_STATE_KILLED && this->object_state == RGE_OBJECT_STATE_ACTIVE)   // asm loc_55B04E-0x55B05D (cmp new,3 jnz; cmp byte [esi+58h] @88, 2 jnz)
        {
            double cost = 0.0;                             // asm 0x55B066 (fld const_f_zero - the st0 accumulator; the fiadd = the exact integer adds)
            for (size_t i = 0; i < _countof(((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory); ++i)   // asm 0x55B06C-0x55B093 (ecx = 3 = _countof; the stride 6)
            {
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].type >= 0   // asm 0x55B077-0x55B07C (cmp word [eax-4], 0; jl skips - the SIGNED type @+0)
                    && ((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].flag == 1)   // asm 0x55B07E-0x55B081 (cmp byte [eax] @+4, 1)
                    cost = cost + ((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].amount;   // asm 0x55B083-0x55B087 (movsx edi, word [eax-2] @+2; fiadd)
            }
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->master_type == 80)      // asm 0x55B095-0x55B09A (mov al,[edx+4]; cmp al,50h)
            {
                if (((TRIBE_Building_Object*)this)->linked_owner == 0)   // asm 0x55B0A0-0x55B0A8 (mov eax,[esi+1DCh] @476; test; jnz -> loc_55B1C5 fstp st - THE LINKED-OWNER GATE; the .c's this[1].owner = the base-pointer artifact, re-typed)
                {
                    this->owner->vfptr->add_attribute_num(this->owner, 98, (float)-cost, 0);   // asm 0x55B0AE-0x55B0C2 (fchs; the PLAYER vtbl slot 32 = +0x80; 62h = 98 Object Cost Sum)
                    if (this->owner->attributes[98] < 0.0f)   // asm 0x55B0C8-0x55B0E2 (fld [eax+188h] = [98]; fcomp zero; C0 = below -> the clamp)
                        this->owner->vfptr->new_attribute_num(this->owner, 98, 0.0f);   // asm 0x55B0E4-0x55B0EA (the PLAYER vtbl slot 31 = +0x7C)
                    if (((TRIBE_Master_Combat_Object*)this->master_obj)->id != 82            // asm 0x55B0ED-0x55B0F8 (mov ax,[eax+18h] @24; cmp 52h)
                        && ((TRIBE_Master_Combat_Object*)this->master_obj)->id != 276)       // asm 0x55B0FE-0x55B102 (cmp 114h - 276 = Monument)
                    {
                        this->owner->vfptr->add_attribute_num(this->owner, 165, (float)-cost, 0);   // asm 0x55B108-0x55B115 (0A5h = 165 Value Current Buildings)
                        if (this->owner->attributes[165] < 0.0f)   // asm 0x55B11B-0x55B135 (fld [eax+294h] = [165]; fcomp zero; C0 = below -> the clamp)
                            this->owner->vfptr->new_attribute_num(this->owner, 165, 0.0f);   // asm 0x55B13B-0x55B144
                    }
                }
            }
            else
            {
                this->owner->vfptr->add_attribute_num(this->owner, 98, (float)-cost, 0);   // asm loc_55B149-0x55B15D
                if (this->owner->attributes[98] < 0.0f)   // asm 0x55B163-0x55B17D
                    this->owner->vfptr->new_attribute_num(this->owner, 98, 0.0f);   // asm 0x55B17F-0x55B185
                this->owner->vfptr->add_attribute_num(this->owner, 164, (float)-cost, 0);   // asm 0x55B188-0x55B195 (0A4h = 164 Value Current Units)
                if (this->owner->attributes[164] < 0.0f)  // asm 0x55B19B-0x55B1B5 (fld [eax+290h] = [164]; fcomp zero; C0 = below -> the clamp)
                    this->owner->vfptr->new_attribute_num(this->owner, 164, 0.0f);   // asm 0x55B1B7-0x55B1C0
            }
        }
    }
    RGE_Static_Object::set_object_state((char)new_object_state);   // asm loc_55B1C7-0x55B1CE (the :3847 constant; the raw-dword arg push)
}

// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::damage - the combat damage entry. While alive, the
// special-attack counter (flag 1) halves the incoming modifier and shows
// the charge-up sprite when the attacker stands in the front arc; the
// special-attack reflect (flag 2) counter-attacks a low-ranged alert
// attacker in the front arc with the calculated modifier (x4 when the
// attacker is a Combat with the type-133 action pending), zeroing the
// incoming modifier if the counter-attack drops the attacker to 1 hp.
// The base RGE_Combat damage applies the wound. On death:
// produceWhenKilledBy gates the attribute drain, herd animals flip to
// player 0. A chip-damage floor keeps at least 1 hp of loss per hit.
// A kill credits the attacker's Units Killed and this owner's Killed by
// Others, the per-player kill tallies both ways, the build cost to Total
// Value of Kills and Value Killed by Others, and the per-player kill
// values for players 1-8. @0x0055B240 [0x55B240,0x55B7B8); void retn 18h.
// idb_functions.h:3998.
// ----------------------------------------------------------------------------
void TRIBE_Combat_Object::damage(int weapon_num, RGE_Armor_Weapon_Info* damage, float attack_modifier, RGE_Player* attacking_player, RGE_Static_Object* attackingObject, int first_call)
{

    float pre_hp = this->hp;                          // asm 0x55B259-0x55B25C (mov eax,[esi+3Ch] @60; var_4 = eax - the PRE-DAMAGE snapshot)
    if (pre_hp >= 1.0f)                                // asm 0x55B248-0x55B265 (fld hp; fcomp const_d_one = the 1.0 double pool - value-identical; test ah,1; jnz def -> the return; the literal >= MATCH, NaN skips)
    {
        if (((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_flag == 1   // asm 0x55B278-0x55B27E ([ecx+1C0h] @448, bl = 1)
            && !RGE_Action_List__have_action(this->actions))   // asm 0x55B284-0x55B291 (the :72 constant; [esi+13Ch] @316)
        {
            double angle = RGE_Moving_Object::angle_to_object(attackingObject, 0.0, 0.0);   // asm 0x55B29B-0x55B29E (the constant -> routes through angle_to_object; the casts per the .c)
            if (angle > -1.2                              // asm 0x55B2A3-0x55B2AE (fcom dbl_6639C0 = -1.2; test ah,41h = {<=, NaN} -> the pop+skip; the literal > MATCH row)
                && X87_LT_NAN(angle, 1.2))                // asm 0x55B2B0-0x55B2BA (fcomp dbl_6639B8 = +1.2; test bl,ah = the C0-ONLY bit = {<, NaN} continues; the .c's literal < was the wrong NaN form)
            {
                attack_modifier = attack_modifier * 0.66f;   // asm 0x55B2BC-0x55B2D1 (fmul flt_6639B0 = 0.66f; fstp the param slot)
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_sprite_id >= 0)   // asm 0x55C?? hmm - 0x55B2CF-0x55B2D5 (mov eax,[edx+1BCh] @444; test; jl skips)
                {
                    RGE_Sprite* sprite = this->owner->world->sprites[((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_sprite_id];   // asm 0x55B2D7-0x55B2E3 (world->sprites @+0x44)
                    if (sprite != 0)                        // asm 0x55B2E6-0x55B2E8
                    {
                        if (!RGE_Active_Sprite_List__reset_sprite_animation(this->sprite_list, sprite))   // asm 0x55B2EA-0x55B2F5 (the reset constant; TRUE skips the add)
                        {
                            RGE_Active_Sprite_List__add_sprite(this->sprite_list, sprite, 60, 0, 0,   // asm 0x55B2F7-0x55B307 (order 3Ch = 60; the facet @+0x45)
                                this->facet);
                            RGE_Active_Sprite_List__set_sprite_flag(this->sprite_list, sprite, 3u);   // asm 0x55B30C-0x55B312 (flag 3)
                        }
                        this->using_special_attack_animation = 1;   // asm 0x55B317 ([esi+1B5h] = bl = 1)
                    }
                }
            }
        }
        if (((TRIBE_Master_Combat_Object*)this->master_obj)->special_attack_flag == 2    // asm 0x55B321-0x55B32B (cmp byte [eax+1C0h] @448, 2)
            && this->unitAIValue != 0                     // asm 0x55B331-0x55B336 ([esi+7Ch] @124)
            && UnitAIModule__alertMode(this->unitAIValue) != 0   // asm 0x55B33C-0x55B343 (the :516 constant)
            && !RGE_Action_List__have_action(this->actions)   // asm 0x55B349-0x55B356
            && X87_LT_NAN(((TRIBE_Master_Combat_Object*)attackingObject->master_obj)->weapon_range, 0.2f))   // asm 0x55B35C-0x55B370 (fld [ecx+144h] @324 = the Combat extension weapon_range - the .c's master_obj[1].elevation_flag render = the same offset mis-typed; test ah,1 = C0-ONLY = {<, NaN} continues; the .c's literal < was the wrong NaN form)
        {
            double angle = RGE_Moving_Object::angle_to_object(attackingObject, 0.0, 0.0);   // asm 0x55B376-0x55B37D
            if (angle > -1.2                               // asm 0x55B382-0x55B38D (fcom dbl_6639C0; test ah,41h; jnz -> the pop+skip; the literal > MATCH row)
                && X87_LT_NAN(angle, 1.2))                 // asm 0x55B393-0x55B39E (fcomp dbl_6639B8; test ah,1 = C0-ONLY; jz -> skip)
            {
                float counter_mod = (float)calc_attack_modifier((RGE_Static_Object*)attackingObject);   // asm 0x55B3A0-0x55B3AE (slot 95 = +0x17C; the double return; fstp the first_call param slot REUSED as the float local - the typed form of the .c's first_calla pun)
                if (attackingObject->master_obj->master_type == 70   // asm 0x55B3B2-0x55B3B6 (cmp byte [eax+4], 46h - Combat)
                    && RGE_Action_List__have_action2(((RGE_Combat_Object*)attackingObject)->actions, 133))   // asm 0x55B3B8-0x55B3C8 (the attacker's actions @+316 = the .c's attackingObject[1].mGroupID base-pointer render; the type-133 action - the registry candidate)
                {
                    counter_mod = counter_mod * 4.0f;      // asm 0x55B3CC-0x55B3D6 (fmul flt_65AB38 = 4.0)
                }
                attackingObject->damage(weapon_num, ((TRIBE_Master_Combat_Object*)this->master_obj)->weapon,   // asm 0x55B3DA-0x55B3FC (the attacker's damage slot 58 = +0xE8 - THE REFLECT, recursive through the TRIBE vtable; SEVEN pushes incl. first_call = ebx = 1 - the .c's 6-arg render dropped it)
                    counter_mod, (RGE_Player*)this->owner, (RGE_Static_Object*)this, 1);
                if (X87_LE_NAN(attackingObject->hp, 1.0f))   // asm 0x55B402-0x55B410 (fld [ebp+3Ch] @60; fcomp const_d_one; test ah,41h = {<=, NaN}; jz skips - the .c's literal <= was the wrong NaN form)
                    attack_modifier = 0.0f;                // asm 0x55B412 (the incoming damage zeroed - the reflect killed the attacker)
            }
        }
        RGE_Combat_Object::damage(weapon_num, damage,   // asm 0x55B41E-0x55B436 (the CONSTANT -> routes through the RGE damage hook; first_call = ebx = 1)
            attack_modifier, attacking_player, attackingObject, 1);
        if (X87_LT_NAN(this->hp, 1.0f))                   // asm 0x55B43B-0x55B449 (fld hp; fcomp const_d_one; test ah,1 = C0-ONLY; jz skips)
        {
            if (!produceWhenKilledBy(attackingObject->master_obj->object_group))   // asm 0x55B44B-0x55B45F (slot 114 = +0x1C8; the ATTACKER's master group @+30 movsx)
                set_attribute_amount(0, 0, 1);   // asm 0x55B461-0x55B46A (slot 63 = +0xFC)
            if (((TRIBE_Master_Combat_Object*)this->master_obj)->object_group == 1)      // asm 0x55B470-0x55B477 (cmp word [eax+1Eh], bx = 1 - Herd Animal)
            {
                if (this->owner->id != 0)                 // asm 0x55B479-0x55B484 (mov ecx,[eax+0xA0h] @160; test; jz skips - the gaia herds stay)
                    change_ownership((RGE_Player*)this->owner->world->players[0]);   // asm 0x55B486-0x55B496 (slot 47 = +0xBC; players @+0x4C - THE HERD CAPTURE)
            }
        }
        if ((double)pre_hp - (double)this->hp < 1.0       // asm 0x55B49C-0x55B4AF (fld var_4 - the snapshot; fsub hp; fcomp const_d_one; C0 = below -> the slam - the double feeds)
            )
            this->hp = pre_hp - 1.0f;                     // asm 0x55B4B1-0x55B4BD (fld var_4; fsub const_f_one; fstp hp - the chip-damage floor)
        if (this->owner->id > 0                           // asm 0x55B4BE-0x55B4C9 (mov eax,[ecx+0xA0h] @160; test; jle -> the return - the SIGNED)
            && X87_LT_NAN(this->hp, 1.0f))                // asm 0x55B4CF-0x55B4DD (fld hp; fcomp const_f_one; test ah,1 = C0-ONLY; jz -> the return)
        {
            attacking_player->vfptr->add_attribute_num(attacking_player, 20, 1.0f, 0);   // asm 0x55B4E3-0x55B4F0 (slot 32 = +0x80; push 14h = 20 - Units Killed)
            increment_units_killed(attackingObject);       // asm 0x55B4F0-0x55B4F4 (THE ON_UNIT_KILLED BAKE: the stub = the vanilla add call + increment_units_killed(the attackingObject [esp+28h]) - the UNIT_EXTRA kills++, keepUnitExtra = true; the hook retired in casts.cpp)
            this->owner->vfptr->add_attribute_num(this->owner, 154, 1.0f, 0);   // asm 0x55B4F6-0x55B507 (push 9Ah = 154 - Killed by Others)
            switch (this->owner->id)                      // asm 0x55B50D-0x55B520 (dec; cmp 7; ja default; jpt_55B520 - the switch-table byte comparison)
            {
            case 1: attacking_player->vfptr->add_attribute_num(attacking_player, 69, 1.0f, 0); break;   // asm loc_55B527 (push 45h - Killed P1)
            case 2: attacking_player->vfptr->add_attribute_num(attacking_player, 70, 1.0f, 0); break;   // asm loc_55B53C (46h - Killed P2)
            case 3: attacking_player->vfptr->add_attribute_num(attacking_player, 71, 1.0f, 0); break;   // asm loc_55B549 (47h - Killed P3)
            case 4: attacking_player->vfptr->add_attribute_num(attacking_player, 72, 1.0f, 0); break;   // asm loc_55B55E (48h - Killed P4)
            case 5: attacking_player->vfptr->add_attribute_num(attacking_player, 73, 1.0f, 0); break;   // asm loc_55B56B (49h - Killed P5)
            case 6: attacking_player->vfptr->add_attribute_num(attacking_player, 74, 1.0f, 0); break;   // asm loc_55B580 (4Ah - Killed P6)
            case 7: attacking_player->vfptr->add_attribute_num(attacking_player, 75, 1.0f, 0); break;   // asm loc_55B58D (4Bh - Killed P7)
            case 8: attacking_player->vfptr->add_attribute_num(attacking_player, 76, 1.0f, 0); break;   // asm loc_55B5A2 (4Ch - Killed P8)
            default: break;
            }
            switch (attacking_player->id)                  // asm 0x55B5B5-0x55B5C5 (jpt_55B5C5)
            {
            case 1: this->owner->vfptr->add_attribute_num(this->owner, 136, 1.0f, 0); break;   // asm loc_55B5CC (push 88h - Kills by P1)
            case 2: this->owner->vfptr->add_attribute_num(this->owner, 137, 1.0f, 0); break;   // asm loc_55B5E8 (89h)
            case 3: this->owner->vfptr->add_attribute_num(this->owner, 138, 1.0f, 0); break;   // asm loc_55B5FE (8Ah)
            case 4: this->owner->vfptr->add_attribute_num(this->owner, 139, 1.0f, 0); break;   // asm loc_55B617 (8Bh)
            case 5: this->owner->vfptr->add_attribute_num(this->owner, 140, 1.0f, 0); break;   // asm loc_55B62A (8Ch)
            case 6: this->owner->vfptr->add_attribute_num(this->owner, 141, 1.0f, 0); break;   // asm loc_55B643 (8Dh)
            case 7: this->owner->vfptr->add_attribute_num(this->owner, 142, 1.0f, 0); break;   // asm loc_55B656 (8Eh)
            case 8: this->owner->vfptr->add_attribute_num(this->owner, 143, 1.0f, 0); break;   // asm loc_55B66F (8Fh)
            default: break;
            }
            double cost_acc = 0.0;                         // asm 0x55B689-0x55B68E (fld var_8 = 0.0 - the st0 accumulator)
            for (size_t i = 0; i < _countof(((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory); ++i)   // asm 0x55B689-0x55B6B2 (ecx = 3 = _countof; the stride 6)
            {
                if (((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].type >= 0   // asm 0x55B697-0x55B69C (cmp word [eax-4], 0; jl - the SIGNED type @+0)
                    && ((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].flag == 1u)   // asm 0x55B69E-0x55B6A0 (cmp [eax], bl - the flag == 1)
                    cost_acc = cost_acc + ((TRIBE_Master_Combat_Object*)this->master_obj)->build_inventory[i].amount;   // asm 0x55B6A2-0x55B6AA (movsx word [eax-2] @+2; fiadd - the exact integer add)
            }
            float cost = (float)cost_acc;                  // asm 0x55B6B4-0x55B6B9 (fstp var_8; mov ebx, var_8)
            attacking_player->vfptr->add_attribute_num(attacking_player, 170, cost, 0);   // asm 0x55B6BC-0x55B6C8 (push 0AAh = 170 - Total Value of Kills)
            this->owner->vfptr->add_attribute_num(this->owner, 152, cost, 0);   // asm 0x55B6CE-0x55B6DB (push 98h = 152 - Value Killed by Others)
            switch (this->owner->id)                      // asm 0x55B6E1-0x55B6F4 (jpt_55B6F4 - the per-case epilogues in the asm)
            {
            case 1: attacking_player->vfptr->add_attribute_num(attacking_player, 110, cost, 0); break;   // asm loc_55B6FB (push 6Eh - P1 Kill Value)
            case 2: attacking_player->vfptr->add_attribute_num(attacking_player, 111, cost, 0); break;   // asm loc_55B713 (6Fh)
            case 3: attacking_player->vfptr->add_attribute_num(attacking_player, 112, cost, 0); break;   // asm loc_55B72B (70h)
            case 4: attacking_player->vfptr->add_attribute_num(attacking_player, 113, cost, 0); break;   // asm loc_55B743 (71h)
            case 5: attacking_player->vfptr->add_attribute_num(attacking_player, 114, cost, 0); break;   // asm loc_55B75B (72h)
            case 6: attacking_player->vfptr->add_attribute_num(attacking_player, 115, cost, 0); break;   // asm loc_55B773 (73h)
            case 7: attacking_player->vfptr->add_attribute_num(attacking_player, 116, cost, 0); break;   // asm loc_55B78B (74h)
            case 8: attacking_player->vfptr->add_attribute_num(attacking_player, 117, cost, 0); break;   // asm loc_55B7A3 (75h)
            default: break;                                // asm def_55B6F4
            }
        }
    }
}


// ----------------------------------------------------------------------------
// TRIBE_Combat_Object::calc_sprite_frame - the slot-249 append. THE
// FORWARDER: the DD target renders "function" @0x0060F920 (the debug
// proc; the Static slot-119 precedent) - NEVER reimplemented; the
// forwarder preserves the observable behavior by construction and the
// vtable gate follows it to the exact DD address.

static void (__thiscall *const tco_calc_sprite_frame_orig)(TRIBE_Combat_Object*) =
    (void (__thiscall *)(TRIBE_Combat_Object*))0x0060F920;

void TRIBE_Combat_Object::calc_sprite_frame()
{
    tco_calc_sprite_frame_orig(this);
}


// ---- the trampolines (the ::new global form for the ctors per the
// ---- migration doc 15.3; the qualified-call form per sec 5 - the
// ---- recursion trap) ----
// 0x00559E00 <- TRIBE_Combat_Object
static TRIBE_Combat_Object* __fastcall TRIBE_Combat_Object_TRIBE_Combat_Object_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, TRIBE_Master_Combat_Object* tobj, RGE_Player* obj_owner, float x, float y, float z, int do_setup)
{ return ::new (this_) TRIBE_Combat_Object(tobj, obj_owner, x, y, z, do_setup); }
// 0x00559F10 <- vector_deleting_destructor
static void* __fastcall TRIBE_Combat_Object_vector_deleting_destructor_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, unsigned int flags)
    { this_->~TRIBE_Combat_Object(); if (flags & 1) operator_delete_internal(this_); return this_; }
// 0x00559F30 <- TRIBE_Combat_Object3
static TRIBE_Combat_Object* __fastcall TRIBE_Combat_Object_TRIBE_Combat_Object3_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int infile, RGE_Game_World* gworld, int do_setup)
{ return ::new (this_) TRIBE_Combat_Object(infile, gworld, do_setup); }
// 0x0055A040 <- destructor
static void __fastcall TRIBE_Combat_Object_destructor_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy)
{ this_->~TRIBE_Combat_Object(); }
// 0x0055F820 <- spawn_death_obj
static RGE_Static_Object* __fastcall TRIBE_Combat_Object_spawn_death_obj_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::spawn_death_obj(); }
// 0x005533D0 <- get_locked_down_count
static int __fastcall TRIBE_Combat_Object_get_locked_down_count_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::get_locked_down_count(); }
// 0x0055F390 <- get_own_master
static int __fastcall TRIBE_Combat_Object_get_own_master_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::get_own_master(); }
// 0x0055F460 <- maximumSpeed
static double __fastcall TRIBE_Combat_Object_maximumSpeed_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::maximumSpeed(); }
// 0x0055F420 <- lock_down
static int __fastcall TRIBE_Combat_Object_lock_down_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::lock_down(); }
// 0x00560180 <- garrisoned_count
static int __fastcall TRIBE_Combat_Object_garrisoned_count_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::garrisoned_count(); }
// 0x0055D410 <- useSameZoneDropsite
static unsigned __int8 __fastcall TRIBE_Combat_Object_useSameZoneDropsite_trampoline(
    TRIBE_Combat_Object* this_, TRIBE_Combat_Object* obj)
{ return this_->TRIBE_Combat_Object::useSameZoneDropsite(); }
// 0x0055F440 <- unlock_down
static int __fastcall TRIBE_Combat_Object_unlock_down_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::unlock_down(); }
// 0x0055D3B0 <- keepGatheringWhenObjectIsOut
static unsigned __int8 __fastcall TRIBE_Combat_Object_keepGatheringWhenObjectIsOut_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int oType)
{ return  this_->TRIBE_Combat_Object::keepGatheringWhenObjectIsOut(oType); }
// 0x0055AB70 <- modify
static void __fastcall TRIBE_Combat_Object_modify_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float amount, unsigned __int8 flag)
{  this_->TRIBE_Combat_Object::modify(amount, flag); }
// 0x0055AB90 <- modify_delta
static void __fastcall TRIBE_Combat_Object_modify_delta_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float amount, unsigned __int8 flag)
{  this_->TRIBE_Combat_Object::modify_delta(amount, flag); }
// 0x0055ABC0 <- modify_percent
static void __fastcall TRIBE_Combat_Object_modify_percent_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float amount, unsigned __int8 flag)
{  this_->TRIBE_Combat_Object::modify_percent(amount, flag); }
// 0x0055F480 <- die_die_die
static void __fastcall TRIBE_Combat_Object_die_die_die_trampoline(
    TRIBE_Combat_Object* this_)
{  this_->TRIBE_Combat_Object::die_die_die(); }
// 0x0055B210 <- cancel_object
static void __fastcall TRIBE_Combat_Object_cancel_object_trampoline(
    TRIBE_Combat_Object* this_)
{  this_->TRIBE_Combat_Object::cancel_object(); }
// 0x0055F1F0 <- enter
static int __fastcall TRIBE_Combat_Object_enter_trampoline(
        TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return this_->TRIBE_Combat_Object::enter(targetID, unconditional); }
// 0x0055D3D0 <- produceWhenKilledBy
static unsigned __int8 __fastcall TRIBE_Combat_Object_produceWhenKilledBy_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int oGroup)
{ return  this_->TRIBE_Combat_Object::produceWhenKilledBy(oGroup); }
// 0x0055E620 <- obj_attr_id
static int __fastcall TRIBE_Combat_Object_obj_attr_id_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int attr_id)
{ return  this_->TRIBE_Combat_Object::obj_attr_id(attr_id); }
// 0x0055E190 <- canRepair
static int __fastcall TRIBE_Combat_Object_canRepair_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::canRepair(); }
// 0x0055F220 <- move_to
static unsigned __int8 __fastcall TRIBE_Combat_Object_move_to_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target, float x, float y, float z)
{ return  this_->TRIBE_Combat_Object::move_to(target, x, y, z); }
// 0x0055ABF0 <- transform
static void __fastcall TRIBE_Combat_Object_transform_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Master_Static_Object* obj)
{  this_->TRIBE_Combat_Object::transform(obj); }
// 0x0055EE60 <- new_sprite
static void __fastcall TRIBE_Combat_Object_new_sprite_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Sprite* nsprite)
{  this_->TRIBE_Combat_Object::new_sprite(nsprite); }
// 0x0055C920 <- enter_obj
static void __fastcall TRIBE_Combat_Object_enter_obj_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target, unsigned __int8 force_entry)
{  this_->TRIBE_Combat_Object::enter_obj(target, force_entry); }
// 0x0055A580 <- create_action_list
static RGE_Action_List* __fastcall TRIBE_Combat_Object_create_action_list_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::create_action_list(); }
// 0x0055C450 <- get_armor
static void __fastcall TRIBE_Combat_Object_get_armor_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, __int16* cur_armor_in, __int16* orig_armor_in)
{  this_->TRIBE_Combat_Object::get_armor(cur_armor_in, orig_armor_in); }
// 0x0055C4C0 <- get_pierce_armor
static void __fastcall TRIBE_Combat_Object_get_pierce_armor_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, __int16* cur_armor_in, __int16* orig_armor_in)
{  this_->TRIBE_Combat_Object::get_pierce_armor(cur_armor_in, orig_armor_in); }
// 0x0055BBC0 <- calc_attack_modifier
static double __fastcall TRIBE_Combat_Object_calc_attack_modifier_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target)
{ return  this_->TRIBE_Combat_Object::calc_attack_modifier(target); }
// 0x0055EDE0 <- add_volley_info
static void __fastcall TRIBE_Combat_Object_add_volley_info_trampoline(
    TRIBE_Combat_Object* this_)
{  this_->TRIBE_Combat_Object::add_volley_info(); }
// 0x0055ED60 <- remove_volley_info
static void __fastcall TRIBE_Combat_Object_remove_volley_info_trampoline(
    TRIBE_Combat_Object* this_)
{  this_->TRIBE_Combat_Object::remove_volley_info(); }
// 0x0055F3A0 <- unit_transform
static void __fastcall TRIBE_Combat_Object_unit_transform_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int transform_id)
{  this_->TRIBE_Combat_Object::unit_transform(transform_id); }
// 0x0055C880 <- more_room
static unsigned __int8 __fastcall TRIBE_Combat_Object_more_room_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* obj)
{ return  this_->TRIBE_Combat_Object::more_room(obj); }
// 0x0055ECC0 <- remove_obj
static void __fastcall TRIBE_Combat_Object_remove_obj_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target)
{  this_->TRIBE_Combat_Object::remove_obj(target); }
// 0x0055E000 <- heal2
static unsigned __int8 __fastcall TRIBE_Combat_Object_heal2_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float healing)
{ return  this_->TRIBE_Combat_Object::heal2(healing); }
// 0x0055F260 <- work_status
static int __fastcall TRIBE_Combat_Object_work_status_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, __int16* work_type, __int16* work_target, __int16* progress, char* name, __int16 name_size)
{ return  this_->TRIBE_Combat_Object::work_status(work_type, work_target, progress, name, name_size); }
// 0x0055E0B0 <- heal_other
static unsigned __int8 __fastcall TRIBE_Combat_Object_heal_other_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float healing, RGE_Player* payor, int first_call)
{ return  this_->TRIBE_Combat_Object::heal_other(healing, payor, first_call); }
// 0x0055FCA0 <- moveTo2
static int __fastcall TRIBE_Combat_Object_moveTo2_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::moveTo3(targetID, unconditional); }
// 0x0055AC40 <- copy_obj
static void __fastcall TRIBE_Combat_Object_copy_obj_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Master_Static_Object* source)
{  this_->TRIBE_Combat_Object::copy_obj(source); }
// 0x0055FD90 <- moveTo
static int __fastcall TRIBE_Combat_Object_moveTo_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float x, float y, float z, float minRange, int unconditional, int walk)
{ return  this_->TRIBE_Combat_Object::moveTo(x, y, z, minRange, unconditional, walk); }
// 0x0055F830 <- save_alarm_info
static unsigned __int8 __fastcall TRIBE_Combat_Object_save_alarm_info_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, unsigned __int8 flag)
{ return  this_->TRIBE_Combat_Object::save_alarm_info(flag); }
// 0x0055D8D0 <- higher_check_for_cliff
static int __fastcall TRIBE_Combat_Object_higher_check_for_cliff_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target, int XTileInt, int YTileInt, float StartX, float StartY, float DestX, float DestY, RGE_Map* Map, RGE_Static_Object* LastCliffObject, float* AngleToTarget, int* HigherCalc)
{ return  this_->TRIBE_Combat_Object::higher_check_for_cliff(target, XTileInt, YTileInt, StartX, StartY, DestX, DestY, Map, LastCliffObject, AngleToTarget, HigherCalc); }
// 0x0055E8A0 <- calc_volley_base_info
static double __fastcall TRIBE_Combat_Object_calc_volley_base_info_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::calc_volley_base_info(); }
// 0x0055E370 <- do_convert
static void __fastcall TRIBE_Combat_Object_do_convert_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* obj)
{  this_->TRIBE_Combat_Object::do_convert(obj); }
// 0x0055E4C0 <- do_special
static void __fastcall TRIBE_Combat_Object_do_special_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* obj, unsigned __int8 cmd_action)
{  this_->TRIBE_Combat_Object::do_special(obj, cmd_action); }
// 0x0055F960 <- alarm_resume_work
static void __fastcall TRIBE_Combat_Object_alarm_resume_work_trampoline(
    TRIBE_Combat_Object* this_)
{  this_->TRIBE_Combat_Object::alarm_resume_work(); }
// 0x0055A5E0 <- save
static void __fastcall TRIBE_Combat_Object_save_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int outfile)
{  this_->TRIBE_Combat_Object::save(outfile); }
// 0x0055CBA0 <- convert
static int __fastcall TRIBE_Combat_Object_convert_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::convert(targetID, unconditional); }
// 0x0055D090 <- build
static int __fastcall TRIBE_Combat_Object_build_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::build(targetID, unconditional); }
// 0x0055D220 <- trade
static int __fastcall TRIBE_Combat_Object_trade_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::trade(targetID, unconditional); }
// 0x0055F4B0 <- shepherd
static int __fastcall TRIBE_Combat_Object_shepherd_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::shepherd(targetID, unconditional); }
// 0x0055CA00 <- hunt
static int __fastcall TRIBE_Combat_Object_hunt_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::hunt(targetID, unconditional); }
// 0x0055E1D0 <- do_repair
static void __fastcall TRIBE_Combat_Object_do_repair_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* obj)
{  this_->TRIBE_Combat_Object::do_repair(obj); }
// 0x0055C2B0 <- do_attack
static unsigned __int8 __fastcall TRIBE_Combat_Object_do_attack_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target, RGE_Combat_Object* attacker, float x, float y, float z, float damage_mod)
{ return  this_->TRIBE_Combat_Object::do_attack(target, attacker, x, y, z, damage_mod); }
// 0x0055EA20 <- canPlayerObjectBeEntered
static int __fastcall TRIBE_Combat_Object_canPlayerObjectBeEntered_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, TRIBE_Player* entering_player, int entering_object_master_id, int allow_ally)
{ return  this_->TRIBE_Combat_Object::canPlayerObjectBeEntered(entering_player, entering_object_master_id, allow_ally); }
// 0x0055F650 <- setUnitAIAction
static void __fastcall TRIBE_Combat_Object_setUnitAIAction_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int actionType, RGE_Static_Object* obj, float x, float y, float z)
{  this_->TRIBE_Combat_Object::setUnitAIAction(actionType, obj, x, y, z); }
// 0x0055FAE0 <- attack
static int __fastcall TRIBE_Combat_Object_attack_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::attack2(targetID, unconditional); }
// 0x0055CEC0 <- repair
static int __fastcall TRIBE_Combat_Object_repair_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int targetID, int unconditional)
{ return  this_->TRIBE_Combat_Object::repair(targetID, unconditional); }
// 0x0055BC40 <- attack2
static unsigned __int8 __fastcall TRIBE_Combat_Object_attack2_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float target_x, float target_y, float target_z, RGE_Combat_Object* attacker)
{ return  this_->TRIBE_Combat_Object::attack3(target_x, target_y, target_z, attacker); }
// 0x0055C0C0 <- volley_attack
static unsigned __int8 __fastcall TRIBE_Combat_Object_volley_attack_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float target_x, float target_y, float target_z, RGE_Combat_Object* attacker, float offset_x, float offset_y, float offset_z, RGE_Static_Object* target)
{ return  this_->TRIBE_Combat_Object::volley_attack(target_x, target_y, target_z, attacker, offset_x, offset_y, offset_z, target); }
// 0x0055A110 <- setup
static int __fastcall TRIBE_Combat_Object_setup_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, TRIBE_Master_Combat_Object* tobj, RGE_Player* obj_owner, float x, float y, float z)
{ return  this_->TRIBE_Combat_Object::setup(tobj, obj_owner, x, y, z); }
// 0x0055FE90 <- canAttackUnit
static unsigned __int8 __fastcall TRIBE_Combat_Object_canAttackUnit_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* unit)
{ return  this_->TRIBE_Combat_Object::canAttackUnit(unit); }
// 0x0055E670 <- notify_of_relation
static void __fastcall TRIBE_Combat_Object_notify_of_relation_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int player_id, unsigned __int8 relation)
{  this_->TRIBE_Combat_Object::notify_of_relation(player_id, relation); }
// 0x0055A330 <- setup_read
static int __fastcall TRIBE_Combat_Object_setup_read_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int infile, RGE_Game_World* gworld)
{ return  this_->TRIBE_Combat_Object::setup_read(infile, gworld); }
// 0x0055F350 <- create_own_master
static int __fastcall TRIBE_Combat_Object_create_own_master_trampoline(
    TRIBE_Combat_Object* this_)
{ return  this_->TRIBE_Combat_Object::create_own_master(); }
// 0x0055C980 <- exit_obj
static void __fastcall TRIBE_Combat_Object_exit_obj_trampoline(
    TRIBE_Combat_Object* this_)
{  this_->TRIBE_Combat_Object::exit_obj(); }
// 0x0055EC20 <- add_obj
static void __fastcall TRIBE_Combat_Object_add_obj_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target)
{  this_->TRIBE_Combat_Object::add_obj(target); }
// 0x0055CD30 <- heal
static int __fastcall TRIBE_Combat_Object_heal_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int oID, int unconditional)
{ return  this_->TRIBE_Combat_Object::heal(oID, unconditional); }
// 0x0055DA10 <- higher_than_target
static int __fastcall TRIBE_Combat_Object_higher_than_target_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target)
{ return  this_->TRIBE_Combat_Object::higher_than_target(target); }
// 0x0055DCF0 <- area_attack
static unsigned __int8 __fastcall TRIBE_Combat_Object_area_attack_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, float x, float y, float z, RGE_Combat_Object* attacker, RGE_Static_Object* ignore_object, RGE_Static_Object* target)
{ return  this_->TRIBE_Combat_Object::area_attack(x, y, z, attacker, ignore_object, target); }
// 0x0055EEC0 <- work2
static void __fastcall TRIBE_Combat_Object_work2_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target_obj, float x, float y, float z, unsigned __int8 work_flag, int gather_flag, __int16 certain_action)
{  this_->TRIBE_Combat_Object::work2(target_obj, x, y, z, work_flag, gather_flag, certain_action); }
// 0x0055C540 <- reposition_artifact
static void __fastcall TRIBE_Combat_Object_reposition_artifact_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy)
{  this_->TRIBE_Combat_Object::reposition_artifact(); }
// 0x0055B820 <- change_ownership
static void __fastcall TRIBE_Combat_Object_change_ownership_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Player* new_owner)
{  this_->TRIBE_Combat_Object::change_ownership(new_owner); }
// 0x0055A760 <- update
static unsigned __int8 __fastcall TRIBE_Combat_Object_update_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy)
{ return  this_->TRIBE_Combat_Object::update(); }
// 0x0055D430 <- initUnitAI
static void __fastcall TRIBE_Combat_Object_initUnitAI_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy)
{  this_->TRIBE_Combat_Object::initUnitAI(); }
// 0x0055AD30 <- set_object_state
static void __fastcall TRIBE_Combat_Object_set_object_state_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, unsigned __int8 new_object_state)
{  this_->TRIBE_Combat_Object::set_object_state(new_object_state); }
// 0x0055B240 <- damage
static void __fastcall TRIBE_Combat_Object_damage_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, int weapon_num, RGE_Armor_Weapon_Info* damage, float attack_modifier, RGE_Player* attacking_player, RGE_Static_Object* attackingObject, int first_call)
{  this_->TRIBE_Combat_Object::damage(weapon_num, damage, attack_modifier, attacking_player, attackingObject, first_call); }
// 0x0055BE20 <- attack3
static unsigned __int8 __fastcall TRIBE_Combat_Object_attack3_trampoline(
    TRIBE_Combat_Object* this_, DWORD dummy, RGE_Static_Object* target, RGE_Combat_Object* attacker)
{ return  this_->TRIBE_Combat_Object::attack4(target, attacker); }

// ============ THE INSTALLER (the same 79 addresses; the trampoline targets) ============
void install_TRIBE_Combat_Object()
{
    setHook((void*)0x00559E00, TRIBE_Combat_Object_TRIBE_Combat_Object_trampoline);
    setHook((void*)0x00559F10, TRIBE_Combat_Object_vector_deleting_destructor_trampoline);
    setHook((void*)0x00559F30, TRIBE_Combat_Object_TRIBE_Combat_Object3_trampoline);
    setHook((void*)0x0055A040, TRIBE_Combat_Object_destructor_trampoline);
    setHook((void*)0x0055F820, TRIBE_Combat_Object_spawn_death_obj_trampoline);
    setHook((void*)0x005533D0, TRIBE_Combat_Object_get_locked_down_count_trampoline);
    setHook((void*)0x0055F390, TRIBE_Combat_Object_get_own_master_trampoline);
    setHook((void*)0x0055F460, TRIBE_Combat_Object_maximumSpeed_trampoline);
    setHook((void*)0x0055F420, TRIBE_Combat_Object_lock_down_trampoline);
    setHook((void*)0x00560180, TRIBE_Combat_Object_garrisoned_count_trampoline);
    setHook((void*)0x0055D410, TRIBE_Combat_Object_useSameZoneDropsite_trampoline);
    setHook((void*)0x0055F440, TRIBE_Combat_Object_unlock_down_trampoline);
    setHook((void*)0x0055D3B0, TRIBE_Combat_Object_keepGatheringWhenObjectIsOut_trampoline);
    setHook((void*)0x0055AB70, TRIBE_Combat_Object_modify_trampoline);
    setHook((void*)0x0055AB90, TRIBE_Combat_Object_modify_delta_trampoline);
    setHook((void*)0x0055ABC0, TRIBE_Combat_Object_modify_percent_trampoline);
    setHook((void*)0x0055F480, TRIBE_Combat_Object_die_die_die_trampoline);
    setHook((void*)0x0055B210, TRIBE_Combat_Object_cancel_object_trampoline);
    setHook((void*)0x0055F1F0, TRIBE_Combat_Object_enter_trampoline);
    setHook((void*)0x0055D3D0, TRIBE_Combat_Object_produceWhenKilledBy_trampoline);
    setHook((void*)0x0055E620, TRIBE_Combat_Object_obj_attr_id_trampoline);
    setHook((void*)0x0055E190, TRIBE_Combat_Object_canRepair_trampoline);
    setHook((void*)0x0055F220, TRIBE_Combat_Object_move_to_trampoline);
    setHook((void*)0x0055ABF0, TRIBE_Combat_Object_transform_trampoline);
    setHook((void*)0x0055EE60, TRIBE_Combat_Object_new_sprite_trampoline);
    setHook((void*)0x0055C920, TRIBE_Combat_Object_enter_obj_trampoline);
    setHook((void*)0x0055A580, TRIBE_Combat_Object_create_action_list_trampoline);
    setHook((void*)0x0055C450, TRIBE_Combat_Object_get_armor_trampoline);
    setHook((void*)0x0055C4C0, TRIBE_Combat_Object_get_pierce_armor_trampoline);
    setHook((void*)0x0055BBC0, TRIBE_Combat_Object_calc_attack_modifier_trampoline);
    setHook((void*)0x0055EDE0, TRIBE_Combat_Object_add_volley_info_trampoline);
    setHook((void*)0x0055ED60, TRIBE_Combat_Object_remove_volley_info_trampoline);
    setHook((void*)0x0055F3A0, TRIBE_Combat_Object_unit_transform_trampoline);
    setHook((void*)0x0055C880, TRIBE_Combat_Object_more_room_trampoline);
    setHook((void*)0x0055ECC0, TRIBE_Combat_Object_remove_obj_trampoline);
    setHook((void*)0x0055E000, TRIBE_Combat_Object_heal2_trampoline);
    setHook((void*)0x0055F260, TRIBE_Combat_Object_work_status_trampoline);
    setHook((void*)0x0055E0B0, TRIBE_Combat_Object_heal_other_trampoline);
    setHook((void*)0x0055FCA0, TRIBE_Combat_Object_moveTo2_trampoline);
    setHook((void*)0x0055AC40, TRIBE_Combat_Object_copy_obj_trampoline);
    setHook((void*)0x0055FD90, TRIBE_Combat_Object_moveTo_trampoline);
    setHook((void*)0x0055F830, TRIBE_Combat_Object_save_alarm_info_trampoline);
    setHook((void*)0x0055D8D0, TRIBE_Combat_Object_higher_check_for_cliff_trampoline);
    setHook((void*)0x0055E8A0, TRIBE_Combat_Object_calc_volley_base_info_trampoline);
    setHook((void*)0x0055E370, TRIBE_Combat_Object_do_convert_trampoline);
    setHook((void*)0x0055E4C0, TRIBE_Combat_Object_do_special_trampoline);
    setHook((void*)0x0055F960, TRIBE_Combat_Object_alarm_resume_work_trampoline);
    setHook((void*)0x0055A5E0, TRIBE_Combat_Object_save_trampoline);
    setHook((void*)0x0055CBA0, TRIBE_Combat_Object_convert_trampoline);
    setHook((void*)0x0055D090, TRIBE_Combat_Object_build_trampoline);
    setHook((void*)0x0055D220, TRIBE_Combat_Object_trade_trampoline);
    setHook((void*)0x0055F4B0, TRIBE_Combat_Object_shepherd_trampoline);
    setHook((void*)0x0055CA00, TRIBE_Combat_Object_hunt_trampoline);
    setHook((void*)0x0055E1D0, TRIBE_Combat_Object_do_repair_trampoline);
    setHook((void*)0x0055C2B0, TRIBE_Combat_Object_do_attack_trampoline);
    setHook((void*)0x0055EA20, TRIBE_Combat_Object_canPlayerObjectBeEntered_trampoline);
    setHook((void*)0x0055F650, TRIBE_Combat_Object_setUnitAIAction_trampoline);
    setHook((void*)0x0055FAE0, TRIBE_Combat_Object_attack_trampoline);
    setHook((void*)0x0055CEC0, TRIBE_Combat_Object_repair_trampoline);
    setHook((void*)0x0055BC40, TRIBE_Combat_Object_attack2_trampoline);
    setHook((void*)0x0055C0C0, TRIBE_Combat_Object_volley_attack_trampoline);
    setHook((void*)0x0055A110, TRIBE_Combat_Object_setup_trampoline);
    setHook((void*)0x0055FE90, TRIBE_Combat_Object_canAttackUnit_trampoline);
    setHook((void*)0x0055E670, TRIBE_Combat_Object_notify_of_relation_trampoline);
    setHook((void*)0x0055A330, TRIBE_Combat_Object_setup_read_trampoline);
    setHook((void*)0x0055F350, TRIBE_Combat_Object_create_own_master_trampoline);
    setHook((void*)0x0055C980, TRIBE_Combat_Object_exit_obj_trampoline);
    setHook((void*)0x0055EC20, TRIBE_Combat_Object_add_obj_trampoline);
    setHook((void*)0x0055CD30, TRIBE_Combat_Object_heal_trampoline);
    setHook((void*)0x0055DA10, TRIBE_Combat_Object_higher_than_target_trampoline);
    setHook((void*)0x0055DCF0, TRIBE_Combat_Object_area_attack_trampoline);
    setHook((void*)0x0055EEC0, TRIBE_Combat_Object_work2_trampoline);
    setHook((void*)0x0055C540, TRIBE_Combat_Object_reposition_artifact_trampoline);
    setHook((void*)0x0055B820, TRIBE_Combat_Object_change_ownership_trampoline);
    setHook((void*)0x0055A760, TRIBE_Combat_Object_update_trampoline);
    setHook((void*)0x0055D430, TRIBE_Combat_Object_initUnitAI_trampoline);
    setHook((void*)0x0055AD30, TRIBE_Combat_Object_set_object_state_trampoline);
    setHook((void*)0x0055B240, TRIBE_Combat_Object_damage_trampoline);
    setHook((void*)0x0055BE20, TRIBE_Combat_Object_attack3_trampoline);
}
#pragma float_control(pop)                     // the file-wide precise bracket end