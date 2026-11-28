#pragma once
// ============================================================================
// RGE_Missile_Object.h - the converted runtime Missile tier (the ladder
// conversion; the forwarder-first route - the base = the converted
// RGE_Combat_Object).
// ============================================================================
// THE RECOVERY: the class behind the binary's runtime Missile tier
// (sizeof 396 = 0x18C = the Combat 380 + the Missile extension @0x17C..0x18B;
// the vftable .rdata:0065B808 = 247 entries (0x65B808..0x65BBE4) = the
// Combat's 247 with NO append - the Missile tier adds no new virtuals).
//
// THE VTABLE STRUCTURE (the DD-list walk vs the Combat table):
// - EIGHT slot overrides, ALL OWNED (16/16 exports owned - zero forwarders,
//   the cleanest tier since Tree): slot 0 (the SCALAR delete-thunk - the
//   Missile runtime vftable slots the scalar variant, like Combat; the body
//   ports scalar_deleting_destructor), 30 recycle_out_of_game, 37 update
//   (the jmp-thunk body - the Combat qualified call), 39 rehook (the same
//   thunk form), 40 save, 43 handle_teleport_z_correction, 167 setup_read,
//   246 setup.
// - slot 246 setup: the SAME signature as Combat::setup (the tobj = the
//   RGE_Master_Combat_Object* type - the missile master upcast at the
//   callers; the idb Vtbl slot 246 "setup6" line confirms the Combat-master
//   typing) - a TRUE override, no new slot.
// - slot 29 recycle_in_to_game: INHERITED = the Combat proc (the Combat
//   hook covers the Missile vftable's dispatch - the 1b-4 grounding).
// - the remaining 239 slots are INHERITED from the converted base chain.
//
// THE LAYOUT CONTRACT: the member order = the inherited verbatim + the
// extension; sizeof == 396; no RTTI (/GR-). The static_asserts below are
// the derived-layout gate compiled into every TU that names the class.
// ============================================================================

#include <stddef.h>
#include <type_traits>
#include <utility>

class RGE_Missile_Object : public RGE_Combat_Object
{
public:
    // ---- the Missile extension fields (the idb block; 0x17C..0x18B) ----
    float max_range;                                   // +0x17C = 380 (idb_types.h:21089 - FLOAT; the DESYNC FIX: the int declaration made both init_missile bodies cvttss2si-store the range)
    unsigned __int8 ghost_mode;                        // +0x180 = 384
    int fired_from_id;                                 // +0x184 = 388
    unsigned __int8 own_master;                        // +0x188 = 392

    // ---- the constructors (the placement-new trampoline targets) ----
    RGE_Missile_Object(RGE_Master_Combat_Object* tobj, RGE_Player* obj_owner,
                       float x, float y, float z, int do_setup);   // 0x0049BA40 (:2059)
    RGE_Missile_Object(int infile, RGE_Game_World* gworld, int do_setup);   // 0x0049BB10 (:2061)

    ~RGE_Missile_Object();   // the plain non-virtual dtor (0x0049BB80; the slot-0 thunk calls it)

    // ---- the slot overrides (the signatures inherit the base declarations) ----
    // slot 0 - the SCALAR delete-thunk body (the chain's ordinary-virtual form)
    virtual void * vector_deleting_destructor(unsigned int) override;
    // slot 30
    virtual void recycle_out_of_game() override;
    // slot 37 - the jmp-thunk body (the Combat qualified call, the direct form)
    virtual unsigned __int8 update() override;
    // slot 39 - the jmp-thunk body (the Action qualified call)
    virtual void rehook() override;
    // slot 40
    virtual void save(int) override;
    // slot 43
    virtual double handle_teleport_z_correction(float) override;
    // slot 167
    virtual int setup_read(int, RGE_Game_World *) override;
    // slot 246 - the Combat-master tobj (the true override; see the header comment)
    virtual int setup(RGE_Master_Combat_Object *, RGE_Player *, float, float, float) override;

    // ---- the NON-VIRTUAL members (the owned plain methods) ----
    void init_missile(RGE_Combat_Object* launcher, RGE_Static_Object* target, float in_range, int attack_count_set);   // 0x0049BDE0
    void init_missile2(RGE_Combat_Object* launcher, float x, float y, float z, float in_range, int attack_count_set, RGE_Static_Object* target);   // 0x0049BEA0
    unsigned __int8 missile_move();                                                                                    // 0x0049BF70
    RGE_Check_List* make_object_collision_list(RGE_Static_Object* target_obj, float old_x, float old_y, float old_z);  // 0x0049C030
    int create_own_master(RGE_Combat_Object* launcher);                                                                // 0x0049C1F0

private:
    static void operator delete(void* p);                                // the sec-8/15.4 form (the bodies route to operator_delete_internal)
    static void operator delete[](void* p);
};

// ---- the derived-layout gate ----
// The OFFSET asserts verify where; the TYPE-IDENTITY asserts verify what
// (the protocol amendment 2026-11-28 - the max_range desync origin: the
// offset asserts are type-blind, 4 bytes either way).
static_assert(sizeof(RGE_Missile_Object) == 396, "RGE_Missile_Object: the size drifted from the binary (0x18C)");
static_assert(offsetof(RGE_Missile_Object, max_range) == 0x17C, "RGE_Missile_Object: the Missile extension drifted (the binary: +0x17C = 380)");
static_assert(offsetof(RGE_Missile_Object, ghost_mode) == 0x180, "RGE_Missile_Object: ghost_mode drifted (the binary: +0x180 = 384)");
static_assert(offsetof(RGE_Missile_Object, fired_from_id) == 0x184, "RGE_Missile_Object: fired_from_id drifted (the binary: +0x184 = 388)");
static_assert(offsetof(RGE_Missile_Object, own_master) == 0x188, "RGE_Missile_Object: own_master drifted (the binary: +0x188 = 392)");
// ---- the field-type identity gate (vs the surviving _idb twin; 15.7) ----
static_assert(std::is_same_v<decltype(std::declval<RGE_Missile_Object_idb>().max_range), decltype(std::declval<RGE_Missile_Object>().max_range)>, "RGE_Missile_Object::max_range: the type drifted from the idb (the DESYNC FIX origin: int vs the idb float)");
static_assert(std::is_same_v<decltype(std::declval<RGE_Missile_Object_idb>().ghost_mode), decltype(std::declval<RGE_Missile_Object>().ghost_mode)>, "RGE_Missile_Object::ghost_mode: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Missile_Object_idb>().fired_from_id), decltype(std::declval<RGE_Missile_Object>().fired_from_id)>, "RGE_Missile_Object::fired_from_id: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<RGE_Missile_Object_idb>().own_master), decltype(std::declval<RGE_Missile_Object>().own_master)>, "RGE_Missile_Object::own_master: the type drifted from the idb");
static_assert(offsetof(RGE_Missile_Object, own_master) == 0x188, "RGE_Missile_Object: own_master drifted (the binary: +0x188 = 392)");
