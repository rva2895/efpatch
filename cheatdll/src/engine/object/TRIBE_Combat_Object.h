#pragma once
// ============================================================================
// TRIBE_Combat_Object.h - the converted runtime Combat(70) tier (the ladder
// conversion; the forwarder-first route - the base = the converted
// RGE_Combat_Object; the surface was COMPLETE at flip time (79/79 owned), so
// the append-block slots carry ZERO forwarders except calc_sprite_frame).
// ============================================================================
// THE RECOVERY: the class behind the binary's runtime Combat(70) tier
// (sizeof 452 = 0x1C4 = the Combat 380 + the Combat(70) extension @0x17C..0x1C3;
// the vftable .rdata:006635B0 = 256 entries (0x6635B0..0x6639B0) = the Combat's
// 247 + NINE appended virtuals at 247-255).
//
// THE VTABLE STRUCTURE (the DD-list walk vs the Combat table; the audit =
// temp\opencode\tribe_combat_slot_audit.txt):
// - 51 slot overrides in 0..246 point at TRIBE-owned procs (all hooked),
//   plus 8 of the 9 append slots - all 59 vtable slots OWNED, 0 unowned.
// - slot 0 = the VECTOR delete-thunk (TRIBE_Combat_Object__vector_deleting_
//   destructor @0x00559F10; the Combat tier slots the SCALAR variant - the
//   measured per-tier declaration positions, sec 8).
// - THE MEMBER-NAME DISPLACEMENTS (the heal/heal2 idb-alias class: the .lst
//   proc labels are IDA guesses, the SLOT + the SIGNATURE are the truth; the
//   members carry the base-slot names, the bodies map by ADDRESS):
//   slot 122 member attack2(int,int)  <- proc "attack"   @0x0055FAE0
//   slot 125 member moveTo3(int,int)  <- proc "moveTo2"  @0x0055FCA0
//   slot  64 member heal(int,int)     <- proc "heal2"    @0x0055CD30
//   slot  65 member heal2(float)      <- proc "heal"     @0x0055E000
//   slot 238 member attack3(f,f,f,C*) <- proc "attack2"  @0x0055BC40
//   slot 239 member attack4(S*,C*)    <- proc "attack3"  @0x0055BE20
// - slot 249 calc_sprite_frame: the DD target renders "function" @0x0060F920
//   (the debug proc; the Static slot-119 precedent) - the FORWARDER virtual.
// - slots 247-255: the appended block; slot 255 setup(TRIBE_Master_Combat_
//   Object*, ...) HIDES the base's slot-246 setup(RGE_Master_Combat_Object*,
//   ...) (the different master-parameter type = the hide-and-append; the
//   binary holds both entries: 246 = the RGE setup, 255 = the TRIBE setup).
// - the 196 remaining slots are INHERITED from the converted base chain.
//
// THE LAYOUT CONTRACT: the member order = the inherited verbatim + the
// extension; sizeof == 452; no RTTI (/GR-). The static_asserts below are
// the derived-layout gate compiled into every TU that names the class.
// ====================================================================================

#include <stddef.h>
#include <type_traits>
#include <utility>

class TRIBE_Combat_Object : public RGE_Combat_Object
{
public:
    // ---- the Combat(70) extension fields (the idb block; 0x17C..0x1C3) ----
    __int16 attr_amt[6];
    __int16 decay_timer;
    int raider_build_countdown;
    unsigned __int8 inside_garrison_count;
    unsigned __int8 town_bell_flag;
    int town_bell_target_id;
    int town_bell_target_type;
    int town_bell_action;
    int town_bell_target_id2;
    float town_bell_target_x;
    float town_bell_target_y;
    unsigned __int8 num_builders;
    unsigned __int8 num_healers;
    unsigned __int8 own_master;
    float current_volley_fire_amount;
    unsigned __int8 next_volley;
    unsigned __int8 using_special_attack_animation;
    int locked_down_count;
    unsigned __int8 user_released;
    float berserker_timer;

    // ---- the constructors (the placement-new trampoline targets) ----
    TRIBE_Combat_Object(TRIBE_Master_Combat_Object* tobj, RGE_Player* obj_owner,
                        float x, float y, float z, int do_setup);   // 0x00559E00 (:3982)
    TRIBE_Combat_Object(int infile, RGE_Game_World* gworld, int do_setup);   // 0x00559F30 (:3984, the ctor_read overload)

    ~TRIBE_Combat_Object();   // the plain non-virtual dtor (0x0055A040; the slot-0 thunk calls it)

    // ---- the slot overrides (the signatures = the base declarations; the
    // ---- bodies port from the address-mapped free functions - see the map) ----
    // slot 0 <- vector_deleting_destructor @0x00559F10
    virtual void* vector_deleting_destructor(unsigned int flags) override;
    // slot 37 <- update @0x0055A760
    virtual unsigned __int8 update() override;
    // slot 40 <- save @0x0055A5E0
    virtual void save(int outfile) override;
    // slot 44 <- new_sprite @0x0055EE60
    virtual void new_sprite(RGE_Sprite *nsprite) override;
    // slot 47 <- change_ownership @0x0055B820
    virtual void change_ownership(RGE_Player *new_owner) override;
    // slot 48 <- modify @0x0055AB70
    virtual void modify(float amount, unsigned __int8 flag) override;
    // slot 49 <- modify_delta @0x0055AB90
    virtual void modify_delta(float amount, unsigned __int8 flag) override;
    // slot 50 <- modify_percent @0x0055ABC0
    virtual void modify_percent(float amount, unsigned __int8 flag) override;
    // slot 51 <- transform @0x0055ABF0
    virtual void transform(RGE_Master_Static_Object *obj) override;
    // slot 52 <- copy_obj @0x0055AC40
    virtual void copy_obj(RGE_Master_Static_Object *source) override;
    // slot 53 <- set_object_state @0x0055AD30
    virtual void set_object_state(char new_object_state) override;
    // slot 57 <- die_die_die @0x0055F480
    virtual void die_die_die() override;
    // slot 58 <- damage @0x0055B240
    virtual void damage(int weapon_num, RGE_Armor_Weapon_Info *damage, float attack_modifier, RGE_Player *attacking_player, RGE_Static_Object *attackingObject, int first_call) override;
    // slot 64 <- heal2 @0x0055CD30
    virtual int heal(int targetID, int unconditional) override;
    // slot 65 <- heal @0x0055E000
    virtual unsigned __int8 heal2(float healing) override;
    // slot 66 <- canRepair @0x0055E190
    virtual int canRepair() override;
    // slot 67 <- notify_of_relation @0x0055E670
    virtual void notify_of_relation(int player_id, unsigned __int8 relation) override;
    // slot 70 <- move_to @0x0055F220
    virtual unsigned __int8 move_to(RGE_Static_Object *target, float x, float y, float z) override;
    // slot 77 <- spawn_death_obj @0x0055F820
    virtual RGE_Static_Object* spawn_death_obj() override;
    // slot 83 <- more_room @0x0055C880
    virtual unsigned __int8 more_room(RGE_Static_Object *obj) override;
    // slot 84 <- enter_obj @0x0055C920
    virtual void enter_obj(RGE_Static_Object *target, unsigned __int8 force_entry) override;
    // slot 85 <- exit_obj @0x0055C980
    virtual void exit_obj() override;
    // slot 86 <- add_obj @0x0055EC20
    virtual void add_obj(RGE_Static_Object *target) override;
    // slot 87 <- remove_obj @0x0055ECC0
    virtual void remove_obj(RGE_Static_Object *target) override;
    // slot 95 <- calc_attack_modifier @0x0055BBC0
    virtual double calc_attack_modifier(RGE_Static_Object *target) override;
    // slot 98 <- maximumSpeed @0x0055F460
    virtual double maximumSpeed() override;
    // slot 113 <- keepGatheringWhenObjectIsOut @0x0055D3B0
    virtual unsigned __int8 keepGatheringWhenObjectIsOut(int oType) override;
    // slot 114 <- produceWhenKilledBy @0x0055D3D0
    virtual unsigned __int8 produceWhenKilledBy(int oGroup) override;
    // slot 115 <- useSameZoneDropsite @0x0055D410
    virtual unsigned __int8 useSameZoneDropsite() override;
    // slot 122 <- attack @0x0055FAE0
    virtual int attack2(int targetID, int unconditional) override;
    // slot 123 <- moveTo @0x0055FD90
    virtual int moveTo(float x, float y, float z, float minRange, int unconditional, int walk) override;
    // slot 125 <- moveTo2 @0x0055FCA0
    virtual int moveTo3(int targetID, int unconditional) override;
    // slot 127 <- hunt @0x0055CA00
    virtual int hunt(int targetID, int unconditional) override;
    // slot 129 <- convert @0x0055CBA0
    virtual int convert(int targetID, int unconditional) override;
    // slot 130 <- repair @0x0055CEC0
    virtual int repair(int targetID, int unconditional) override;
    // slot 131 <- build @0x0055D090
    virtual int build(int targetID, int unconditional) override;
    // slot 132 <- trade @0x0055D220
    virtual int trade(int targetID, int unconditional) override;
    // slot 134 <- enter @0x0055F1F0
    virtual int enter(int targetID, int unconditional) override;
    // slot 162 <- garrisoned_count @0x00560180
    virtual int garrisoned_count() override;
    // slot 163 <- lock_down @0x0055F420
    virtual int lock_down() override;
    // slot 164 <- unlock_down @0x0055F440
    virtual int unlock_down() override;
    // slot 165 <- get_locked_down_count @0x005533D0
    virtual int get_locked_down_count() override;
    // slot 167 <- setup_read @0x0055A330
    virtual int setup_read(int infile, RGE_Game_World *gworld) override;
    // slot 227 <- work2 @0x0055EEC0
    virtual void work2(RGE_Static_Object *target_obj, float x, float y, float z, char work_flag, int gather_flag, __int16 certain_action) override;
    // slot 234 <- setUnitAIAction @0x0055F650
    virtual void setUnitAIAction(int actionType, RGE_Static_Object *obj, float x, float y, float z) override;
    // slot 236 <- create_action_list @0x0055A580
    virtual RGE_Action_List* create_action_list() override;
    // slot 237 <- area_attack @0x0055DCF0
    virtual unsigned __int8 area_attack(float x, float y, float z, RGE_Combat_Object *attacker, RGE_Static_Object *ignore_object, RGE_Static_Object *target) override;
    // slot 238 <- attack2 @0x0055BC40
    virtual unsigned __int8 attack3(float target_x, float target_y, float target_z, RGE_Combat_Object *attacker) override;
    // slot 239 <- attack3 @0x0055BE20
    virtual unsigned __int8 attack4(RGE_Static_Object *target, RGE_Combat_Object *attacker) override;
    // slot 240 <- do_attack @0x0055C2B0
    virtual unsigned __int8 do_attack(RGE_Static_Object *target, RGE_Combat_Object *attacker, float x, float y, float z, float damage_mod) override;
    // slot 241 <- get_armor @0x0055C450
    virtual void get_armor(__int16 *cur_armor_in, __int16 *orig_armor_in) override;

    // ---- the NON-VIRTUAL members (the owned plain methods - in no DD slot) ----
    unsigned __int8 volley_attack(float target_x, float target_y, float target_z, RGE_Combat_Object *attacker, float offset_x, float offset_y, float offset_z, RGE_Static_Object *target);
    void reposition_artifact();
    void do_repair(RGE_Static_Object *obj);
    void do_convert(RGE_Static_Object *obj);
    void do_special(RGE_Static_Object *obj, unsigned __int8 cmd_action);
    int obj_attr_id(int attr_id);
    double calc_volley_base_info();
    int canPlayerObjectBeEntered(TRIBE_Player *entering_player, int entering_object_master_id, int allow_ally);
    void remove_volley_info();
    void add_volley_info();
    int create_own_master();
    int get_own_master();
    void unit_transform(int transform_id);
    int shepherd(int targetID, int unconditional);
    unsigned __int8 save_alarm_info(unsigned __int8 flag);
    void alarm_resume_work();
    unsigned __int8 canAttackUnit(RGE_Static_Object *unit);

    // ---- the NEW appended virtuals (the slots 247-255, the binary DD order;
    // ---- deliberately NO override keyword) ----
    // slot 247 (0x0055B210)
    virtual void cancel_object();
    // slot 248 (0x0055C4C0)
    virtual void get_pierce_armor(__int16 *cur_armor_in, __int16 *orig_armor_in);
    // slot 249 - the FORWARDER target: function @0x0060F920
    virtual void calc_sprite_frame();
    // slot 250 (0x0055D8D0)
    virtual int higher_check_for_cliff(RGE_Static_Object *target, int XTileInt, int YTileInt, float StartX, float StartY, float DestX, float DestY, RGE_Map *Map, RGE_Static_Object *LastCliffObject, float *AngleToTarget, int *HigherCalc);
    // slot 251 (0x0055DA10)
    virtual int higher_than_target(RGE_Static_Object *target);
    // slot 252 (0x0055F260)
    virtual int work_status(__int16 *work_type, __int16 *work_target, __int16 *progress, char *name, __int16 name_size);
    // slot 253 (0x0055E0B0)
    virtual unsigned __int8 heal_other(float healing, RGE_Player *payor, int first_call);
    // slot 254 (0x0055D430)
    virtual void initUnitAI();
    // slot 255 - HIDES the base's slot-246 setup (the derived-master parameter type = the hide-and-append; the binary holds both entries)
    virtual int setup(TRIBE_Master_Combat_Object *tobj, RGE_Player *obj_owner, float x, float y, float z);

private:
    static void operator delete(void* p);                                // the sec-8/15.4 form (the bodies route to operator_delete_internal)
    static void operator delete[](void* p);
};

// ---- the derived-layout gate ----
static_assert(sizeof(TRIBE_Combat_Object) == 452, "TRIBE_Combat_Object: the size drifted from the binary (0x1C4)");
static_assert(offsetof(TRIBE_Combat_Object, attr_amt) == 0x17C, "TRIBE_Combat_Object: attr_amt drifted (the binary: 0x17C = 380)");
static_assert(offsetof(TRIBE_Combat_Object, decay_timer) == 0x188, "TRIBE_Combat_Object: decay_timer drifted (the binary: 0x188 = 392)");
static_assert(offsetof(TRIBE_Combat_Object, raider_build_countdown) == 0x18C, "TRIBE_Combat_Object: raider_build_countdown drifted (the binary: 0x18C = 396)");
static_assert(offsetof(TRIBE_Combat_Object, inside_garrison_count) == 0x190, "TRIBE_Combat_Object: inside_garrison_count drifted (the binary: 0x190 = 400)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_flag) == 0x191, "TRIBE_Combat_Object: town_bell_flag drifted (the binary: 0x191 = 401)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_target_id) == 0x194, "TRIBE_Combat_Object: town_bell_target_id drifted (the binary: 0x194 = 404)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_target_type) == 0x198, "TRIBE_Combat_Object: town_bell_target_type drifted (the binary: 0x198 = 408)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_action) == 0x19C, "TRIBE_Combat_Object: town_bell_action drifted (the binary: 0x19C = 412)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_target_id2) == 0x1A0, "TRIBE_Combat_Object: town_bell_target_id2 drifted (the binary: 0x1A0 = 416)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_target_x) == 0x1A4, "TRIBE_Combat_Object: town_bell_target_x drifted (the binary: 0x1A4 = 420)");
static_assert(offsetof(TRIBE_Combat_Object, town_bell_target_y) == 0x1A8, "TRIBE_Combat_Object: town_bell_target_y drifted (the binary: 0x1A8 = 424)");
static_assert(offsetof(TRIBE_Combat_Object, num_builders) == 0x1AC, "TRIBE_Combat_Object: num_builders drifted (the binary: 0x1AC = 428)");
static_assert(offsetof(TRIBE_Combat_Object, num_healers) == 0x1AD, "TRIBE_Combat_Object: num_healers drifted (the binary: 0x1AD = 429)");
static_assert(offsetof(TRIBE_Combat_Object, own_master) == 0x1AE, "TRIBE_Combat_Object: own_master drifted (the binary: 0x1AE = 430)");
static_assert(offsetof(TRIBE_Combat_Object, current_volley_fire_amount) == 0x1B0, "TRIBE_Combat_Object: current_volley_fire_amount drifted (the binary: 0x1B0 = 432)");
static_assert(offsetof(TRIBE_Combat_Object, next_volley) == 0x1B4, "TRIBE_Combat_Object: next_volley drifted (the binary: 0x1B4 = 436)");
static_assert(offsetof(TRIBE_Combat_Object, using_special_attack_animation) == 0x1B5, "TRIBE_Combat_Object: using_special_attack_animation drifted (the binary: 0x1B5 = 437)");
static_assert(offsetof(TRIBE_Combat_Object, locked_down_count) == 0x1B8, "TRIBE_Combat_Object: locked_down_count drifted (the binary: 0x1B8 = 440)");
static_assert(offsetof(TRIBE_Combat_Object, user_released) == 0x1BC, "TRIBE_Combat_Object: user_released drifted (the binary: 0x1BC = 444)");
static_assert(offsetof(TRIBE_Combat_Object, berserker_timer) == 0x1C0, "TRIBE_Combat_Object: berserker_timer drifted (the binary: 0x1C0 = 448)");
// ---- the field-type identity gate (vs the surviving _idb twin; 15.7) ----
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().attr_amt), decltype(std::declval<TRIBE_Combat_Object>().attr_amt)>, "TRIBE_Combat_Object::attr_amt: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().decay_timer), decltype(std::declval<TRIBE_Combat_Object>().decay_timer)>, "TRIBE_Combat_Object::decay_timer: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().raider_build_countdown), decltype(std::declval<TRIBE_Combat_Object>().raider_build_countdown)>, "TRIBE_Combat_Object::raider_build_countdown: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().inside_garrison_count), decltype(std::declval<TRIBE_Combat_Object>().inside_garrison_count)>, "TRIBE_Combat_Object::inside_garrison_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_flag), decltype(std::declval<TRIBE_Combat_Object>().town_bell_flag)>, "TRIBE_Combat_Object::town_bell_flag: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_target_id), decltype(std::declval<TRIBE_Combat_Object>().town_bell_target_id)>, "TRIBE_Combat_Object::town_bell_target_id: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_target_type), decltype(std::declval<TRIBE_Combat_Object>().town_bell_target_type)>, "TRIBE_Combat_Object::town_bell_target_type: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_action), decltype(std::declval<TRIBE_Combat_Object>().town_bell_action)>, "TRIBE_Combat_Object::town_bell_action: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_target_id2), decltype(std::declval<TRIBE_Combat_Object>().town_bell_target_id2)>, "TRIBE_Combat_Object::town_bell_target_id2: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_target_x), decltype(std::declval<TRIBE_Combat_Object>().town_bell_target_x)>, "TRIBE_Combat_Object::town_bell_target_x: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().town_bell_target_y), decltype(std::declval<TRIBE_Combat_Object>().town_bell_target_y)>, "TRIBE_Combat_Object::town_bell_target_y: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().num_builders), decltype(std::declval<TRIBE_Combat_Object>().num_builders)>, "TRIBE_Combat_Object::num_builders: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().num_healers), decltype(std::declval<TRIBE_Combat_Object>().num_healers)>, "TRIBE_Combat_Object::num_healers: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().own_master), decltype(std::declval<TRIBE_Combat_Object>().own_master)>, "TRIBE_Combat_Object::own_master: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().current_volley_fire_amount), decltype(std::declval<TRIBE_Combat_Object>().current_volley_fire_amount)>, "TRIBE_Combat_Object::current_volley_fire_amount: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().next_volley), decltype(std::declval<TRIBE_Combat_Object>().next_volley)>, "TRIBE_Combat_Object::next_volley: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().using_special_attack_animation), decltype(std::declval<TRIBE_Combat_Object>().using_special_attack_animation)>, "TRIBE_Combat_Object::using_special_attack_animation: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().locked_down_count), decltype(std::declval<TRIBE_Combat_Object>().locked_down_count)>, "TRIBE_Combat_Object::locked_down_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().user_released), decltype(std::declval<TRIBE_Combat_Object>().user_released)>, "TRIBE_Combat_Object::user_released: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Combat_Object_idb>().berserker_timer), decltype(std::declval<TRIBE_Combat_Object>().berserker_timer)>, "TRIBE_Combat_Object::berserker_timer: the type drifted from the idb");
