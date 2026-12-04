#pragma once
// ============================================================================
// RGE_Combat_Object.h - the converted runtime Combat_Base tier (the ladder
// conversion; the forwarder-first route - the base = the converted
// RGE_Action_Object).
// ============================================================================
// THE RECOVERY: the class behind the binary's runtime Combat tier
// (sizeof 380 = 0x17C = the Action 324 + the Combat extension @0x144..0x17B;
// the vftable .rdata:00657544 = 247 entries (0x657544..0x657920) = the
// Action's 237 + TEN appended virtuals at 237-246).
//
// THE VTABLE STRUCTURE (the DD-list walk vs the Action table):
// - 39 slot overrides in 0..236 point at Combat-owned procs (all hooked;
//   the slot audit = temp\opencode\combat_slot_audit.txt) + slot 0 = the
//   SCALAR delete-thunk (the Combat runtime vftable slots the scalar
//   variant, lst :117479; the body ports scalar_deleting_destructor - the
//   sec-8 ordinary-virtual form at its measured declaration position).
// - slot 126 moveAwayFrom: the Combat default = nullsub_26 @0x0057CCE0
//   (xor eax,eax; retn 8 - byte-identical to Action's nullsub_23) - the
//   FORWARDER call form (never a reimplementation).
// - slot 238 attack3: OWNED 2026-12-04 (the 864B RGE fire function
//   @0x004443C0 decoded asm-primary - the strict control-flow verification:
//   20 branches = 20 gate-table rows; the 10 joins reconciled; the 2 exits;
//   the indexed map_row_offset form; NO caller-frame access - the prior
//   "dead caller-frame write" claim = the arithmetic error, withdrawn).
// - slots 237-246: the appended block (the hide-and-append for setup/inAt
//   tackRange - the different signatures vs the base members at slots
//   235/92; the new slots allocated in the binary DD order).
// - the 197 remaining slots are INHERITED from the converted base chain.
//
// THE LAYOUT CONTRACT: the member order = the inherited verbatim + the
// extension; sizeof == 380; no RTTI (/GR-). The static_asserts below are
// the derived-layout gate compiled into every TU that names the class.
// ============================================================================

#include <stddef.h>
#include <type_traits>
#include <utility>

class RGE_Combat_Object : public RGE_Action_Object
{
public:
    // ---- the Combat extension fields (the idb block; 0x144..0x17B) ----
    VISIBLE_UNIT_REC * VUR_Ptrs[9];                    // +0x144 = 324 (the visible-unit records)
    unsigned int Unified_Map_Value;                    // +0x168 = 360
    unsigned __int8 Multi_Unified_Points;              // +0x16C = 364
    unsigned __int8 Large_Object_Radius;               // +0x16D = 365
    int attack_count;                                  // +0x170 = 368
    float attack_timer;                                // +0x174 = 372
    unsigned __int8 capture_flag;                      // +0x178 = 376
    unsigned __int8 formation_id;                      // +0x179 = 377
    unsigned __int8 formation_row;                     // +0x17A = 378
    unsigned __int8 formation_col;                     // +0x17B = 379

    // ---- the constructors (the placement-new trampoline targets) ----
    RGE_Combat_Object(RGE_Master_Combat_Object* tobj, RGE_Player* obj_owner,
                      float x, float y, float z, int do_setup);   // 0x00443990 (:1069)
    RGE_Combat_Object(int infile, RGE_Game_World* gworld, int do_setup);   // 0x00443AA0 (:1071)

    ~RGE_Combat_Object();   // the plain non-virtual dtor (0x00443B10; the slot-0 thunk calls it)

    // ---- the slot overrides (the signatures inherit the base declarations) ----
    // slot 0 - the SCALAR delete-thunk body (the chain's ordinary-virtual form)
    virtual void * vector_deleting_destructor(unsigned int) override;
    // slot 18
    virtual unsigned __int8 is_invisible(int) override;
    // slot 29
    virtual void recycle_in_to_game(RGE_Master_Static_Object *, RGE_Player *, float, float, float) override;
    // slot 37
    virtual unsigned __int8 update() override;
    // slot 40
    virtual void save(int) override;
    // slot 42
    virtual double teleport(float, float, float) override;
    // slot 51
    virtual void transform(RGE_Master_Static_Object *) override;
    // slot 52
    virtual void copy_obj(RGE_Master_Static_Object *) override;
    // slot 58
    virtual void damage(int, RGE_Armor_Weapon_Info *, float, RGE_Player *, RGE_Static_Object *, int) override;
    // slot 59
    virtual double calculateDamage(int, RGE_Armor_Weapon_Info *, float, RGE_Player *, RGE_Static_Object *) override;
    // slot 61
    virtual unsigned __int8 can_attack() override;
    // slot 72
    virtual void stop() override;
    // slot 80
    virtual void release_being_worked_on(RGE_Static_Object *) override;
    // slot 84
    virtual void enter_obj(RGE_Static_Object *, unsigned __int8) override;
    // slot 91
    virtual unsigned __int8 get_visibility(RGE_Player *) override;
    // slot 95
    virtual double calc_attack_modifier(RGE_Static_Object *) override;
    // slot 99
    virtual double rateOfFire() override;
    // slot 100
    virtual double damageCapability(RGE_Static_Object *) override;
    // slot 101
    virtual double weaponRange() override;
    // slot 102
    virtual double minimumWeaponRange() override;
    // slots 105-109
    virtual int currentTargetID() override;
    virtual int currentTargetID2() override;
    virtual double currentTargetX() override;
    virtual double currentTargetY() override;
    virtual double currentTargetZ() override;
    // slot 120
    virtual void notify(int, int, int, int, int, int) override;
    // slots 121-125
    virtual int attack(float, float, float, int) override;
    virtual int attack2(int, int) override;
    virtual int moveTo(float, float, float, float, int, int) override;
    virtual int moveTo2(int, float, int) override;
    virtual int moveTo3(int, int) override;
    // slot 126 - the FORWARDER target: nullsub_26 @0x0057CCE0 (xor eax,eax; retn 8)
    virtual int moveAwayFrom(int, int) override;
    // slots 128, 133-138
    virtual int gather(int, int) override;
    virtual int explore(int, int, int) override;
    virtual int enter(int, int) override;
    virtual int unload(int, float, float, float) override;
    virtual int transport(float, float, float, int) override;
    virtual int stopAction() override;
    virtual int pause() override;
    // slot 167
    virtual int setup_read(int, RGE_Game_World *) override;

    // ---- the NON-VIRTUAL members (the owned plain methods - in no DD slot) ----
    void reset_attack_timer();   // 0x00444B00 (:1077-region) - the plain attack-timer reset

    // ---- the NEW appended virtuals (the slots 237-246, the binary DD order;
    // ---- the hide-and-append for inAttackRange/setup; deliberately NO
    // ---- override keyword) ----
    virtual unsigned __int8 area_attack(float, float, float, RGE_Combat_Object *,
                                        RGE_Static_Object *, RGE_Static_Object *);   // slot 237 (0x00443EE0)
    virtual unsigned __int8 attack3(float, float, float, RGE_Combat_Object *);       // slot 238 (0x004443C0) - OUR HOOK
    virtual unsigned __int8 attack4(RGE_Static_Object *, RGE_Combat_Object *);       // slot 239 (0x00444170)
    virtual unsigned __int8 do_attack(RGE_Static_Object *, RGE_Combat_Object *,
                                      float, float, float, float);                   // slot 240 (0x00444720)
    virtual void get_armor(__int16 *, __int16 *);                                    // slot 241 (0x00444B10)
    virtual void get_weapon(__int16 *, __int16 *);                                   // slot 242 (0x00444BD0)
    virtual void get_weapon_range(float *, float *);                                 // slot 243 (0x00444C80)
    virtual void get_speed_of_attack(float *, float *);                              // slot 244 (0x00444CB0)
    virtual int inAttackRange(RGE_Static_Object *, int *);                           // slot 245 (0x00446020; hides the base's slot-92 inAttackRange)
    virtual int setup(RGE_Master_Combat_Object* tobj, RGE_Player* obj_owner,
                      float x, float y, float z);                                    // slot 246 (0x00443C20; hides the base setup overloads)

private:
    static void operator delete(void* p);                                // the sec-8/15.4 form (the bodies route to operator_delete_internal)
    static void operator delete[](void* p);
};

// ---- the derived-layout gate ----
// The OFFSET asserts verify where; the TYPE-IDENTITY asserts verify what
// (the protocol amendment 2026-11-28 - the Missile max_range int-vs-float
// desync: the offset asserts are type-blind, 4 bytes either way). The header
// field types come from the idb struct lines, never from ledger notes.
static_assert(sizeof(RGE_Combat_Object) == 380, "RGE_Combat_Object: the size drifted from the binary (0x17C)");
static_assert(offsetof(RGE_Combat_Object, VUR_Ptrs) == 0x144, "RGE_Combat_Object: the Combat extension drifted (the binary: +0x144 = 324)");
static_assert(offsetof(RGE_Combat_Object, Unified_Map_Value) == 0x168, "RGE_Combat_Object: UMV drifted (the binary: +0x168 = 360)");
static_assert(offsetof(RGE_Combat_Object, attack_count) == 0x170, "RGE_Combat_Object: attack_count drifted (the binary: +0x170 = 368)");
static_assert(offsetof(RGE_Combat_Object, capture_flag) == 0x178, "RGE_Combat_Object: capture_flag drifted (the binary: +0x178 = 376)");
static_assert(offsetof(RGE_Combat_Object, formation_col) == 0x17B, "RGE_Combat_Object: formation_col drifted (the binary: +0x17B = 379)");
// ---- the field-type identity gate (vs the surviving _idb twin; 15.7) ----
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().VUR_Ptrs), decltype(std::declval<RGE_Combat_Object>().VUR_Ptrs)>, "RGE_Combat_Object::VUR_Ptrs: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().Unified_Map_Value), decltype(std::declval<RGE_Combat_Object>().Unified_Map_Value)>, "RGE_Combat_Object::Unified_Map_Value: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().Multi_Unified_Points), decltype(std::declval<RGE_Combat_Object>().Multi_Unified_Points)>, "RGE_Combat_Object::Multi_Unified_Points: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().Large_Object_Radius), decltype(std::declval<RGE_Combat_Object>().Large_Object_Radius)>, "RGE_Combat_Object::Large_Object_Radius: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().attack_count), decltype(std::declval<RGE_Combat_Object>().attack_count)>, "RGE_Combat_Object::attack_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().attack_timer), decltype(std::declval<RGE_Combat_Object>().attack_timer)>, "RGE_Combat_Object::attack_timer: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().capture_flag), decltype(std::declval<RGE_Combat_Object>().capture_flag)>, "RGE_Combat_Object::capture_flag: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().formation_id), decltype(std::declval<RGE_Combat_Object>().formation_id)>, "RGE_Combat_Object::formation_id: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().formation_row), decltype(std::declval<RGE_Combat_Object>().formation_row)>, "RGE_Combat_Object::formation_row: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Combat_Object_idb>().formation_col), decltype(std::declval<RGE_Combat_Object>().formation_col)>, "RGE_Combat_Object::formation_col: the type drifted from the idb");
static_assert(offsetof(RGE_Combat_Object, formation_col) == 0x17B, "RGE_Combat_Object: formation_col drifted (the binary: +0x17B = 379)");
