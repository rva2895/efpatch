#pragma once
// ============================================================================
// TRIBE_Building_Object.h - the converted runtime Building(80) tier (the
// ladder's LAST runtime tier; the forwarder-first route - the base = the
// converted TRIBE_Combat_Object; the surface was COMPLETE at flip time
// (76/76 owned), so the append-block slots carry ZERO forwarders except
// the slot-249 j_nullsub_5 override).
// ============================================================================
// THE RECOVERY: the class behind the binary's runtime Building(80) tier
// (sizeof 632 = 0x278 = the Combat(70) 452 + the Building extension
// @0x1C4..0x277; the vftable .rdata:00663110 = 259 entries
// (0x663110..0x66351C) = the Combat's 256 + THREE appended virtuals at
// 256-258).
//
// THE VTABLE STRUCTURE (the DD-list walk vs the Combat table; the audit =
// temp\opencode\building_slot_audit.txt):
// - 42 slot overrides in 0..255 point at Building-owned procs (all
//   hooked) + 3 owned append slots = 45 OWNED slots, 76/76 procs hooked,
//   0 unowned procs.
// - slot 0 = the SCALAR delete-thunk (TRIBE_Building_Object__scalar_
//   deleting_destructor @0x005533F0; the Combat tier also slots the
//   scalar variant - contrast the TRIBE_Combat VECTOR variant; the member
//   carries the chain-wide slot-0 name vector_deleting_destructor, the
//   body ports the scalar proc by ADDRESS).
// - slot 249 = the OVERRIDE of the base calc_sprite_frame; the DD target
//   renders j_nullsub_5 @0x00557260 (the 5-byte jmp-thunk; the base
//   slot-249 forwarder target was the "function" @0x0060F920 debug proc)
//   - the FORWARDER virtual, never reimplemented.
// - THE MEMBER-NAME DISPLACEMENT (the heal/heal2 idb-alias class): the
//   members carry the base-slot names, the bodies map by ADDRESS:
//   slot 65 member heal2(float)  <- proc "heal" @0x00554570 (hooked
//   heal2_new; the idb regen landed: heal2 = (this_, float) = 1 stack
//   arg, the asm truth).
// - THE TYPE-DRIFT RESOLUTION (the parity + compiler gate): slot 53
//   set_object_state carries the BASE type char (the idb member still
//   declares unsigned __int8 - the idb regen item stands; the C3668 gate
//   point per the TRIBE_Combat precedent).
// - slots 256-258: the appended block (take/give_building_attribute +
//   setup); slot 258 setup(TRIBE_Master_Building_Object*, ...) HIDES the
//   base's slot-255 setup(TRIBE_Master_Combat_Object*, ...) (the
//   hide-and-append per the TRIBE_Combat precedent; the binary holds
//   both entries: 255 = the TC setup, 258 = the Building setup).
// - the 213 remaining slots are INHERITED from the converted base chain.
//
// THE LAYOUT CONTRACT: the member order = the inherited verbatim + the
// extension; sizeof == 632; no RTTI (/GR-). The static_asserts below are
// the derived-layout gate compiled into every TU that names the class.
// ====================================================================================

#include <stddef.h>
#include <type_traits>
#include <utility>

class TRIBE_Building_Object : public TRIBE_Combat_Object
{
public:
    // ---- the Building(80) extension fields (the idb block; 0x1C4..0x277) ----
    unsigned __int8 burning;
    unsigned int last_burn_time;
    unsigned __int8 save_damage_percent;
    unsigned __int8 captured_unit_count;
    RGE_Action_List* extra_actions;
    RGE_Action_List* research_actions;
    int villager_count;
    TRIBE_Building_Object* linked_owner;
    TRIBE_Building_Object* linked_child[4];
    unsigned int last_garrison_time;
    Production_Queue_Record* production_queue;
    __int16 production_queue_size;
    __int16 production_queue_count;
    __int16 production_queue_total_units;
    unsigned __int8 production_queue_enabled;
    RGE_Action_List* production_queue_actions;
    unsigned __int8 production_queue_change_flag;
    unsigned __int8 production_queue_auto_paused;
    __int16 production_queue_need_attr;
    int relic_count;
    int specific_relic_count;
    int raider_transform_count;
    int gather_point_exists;
    float gather_point_x;
    float gather_point_y;
    float gather_point_z;
    int gather_point_target;
    __int16 gather_point_target_master;
    RGE_Object_Node* wonder_node;
    float build_pts;
    unsigned __int8 default_frame;
    unsigned __int8 desolid_flag;
    int pending_order;
    unsigned __int8 snow_flag;
    BVector mEndpoint1;
    BVector mEndpoint2;
    int mGateLocked;
    int mFirstUpdate;
    float mCloseTimer;
    unsigned __int8 building_terrain_type;
    unsigned __int8 semi_asleep;
    int unique_build_id;
    unsigned __int8 culture;
    unsigned __int8 built;
    int DoppleInstalled;
    float building_regen_accumulator;

    // ---- the constructors (the placement-new trampoline targets) ----
    TRIBE_Building_Object(TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner,
                        float x, float y, float z, int uID, int do_setup);   // 0x005531A0 (:3907, the uID form)
    TRIBE_Building_Object(TRIBE_Master_Building_Object* tobj, RGE_Player* obj_owner,
                        float x, float y, float z, int do_setup);             // 0x00553410 (:3911)
    TRIBE_Building_Object(int infile, RGE_Game_World* gworld, int do_setup);  // 0x00553640 (:3912, the ctor_read overload)

    ~TRIBE_Building_Object();   // the plain non-virtual dtor (0x00553830; the slot-0 thunk calls it)

    // ---- the slot overrides (the signatures = the base declarations; the
    // ---- bodies port from the address-mapped free functions - see the map) ----
    // slot 0 <- scalar_deleting_destructor @0x005533F0
    virtual void* vector_deleting_destructor(unsigned int flags) override;
    // slot 21 <- is_powered @0x00553150
    virtual unsigned __int8 is_powered(unsigned __int8 flag) override;
    // slot 22 <- do_i_care_about_power @0x00553180
    virtual unsigned __int8 do_i_care_about_power() override;
    // slot 30 <- recycle_out_of_game @0x00553AA0
    virtual void recycle_out_of_game() override;
    // slot 31 <- draw @0x00557F60
    virtual void draw(TDrawArea *render_area, __int16 x, __int16 y, RGE_Color_Table *draw_color) override;
    // slot 32 <- shadow_draw @0x00558000
    virtual void shadow_draw(TDrawArea *render_area, __int16 x, __int16 y, unsigned __int8 flag) override;
    // slot 33 <- normal_draw @0x00558080
    virtual void normal_draw(TDrawArea *render_area, __int16 x, __int16 y) override;
    // slot 37 <- update @0x00555130
    virtual unsigned __int8 update() override;
    // slot 39 <- rehook @0x00554ED0
    virtual void rehook() override;
    // slot 40 <- save @0x005559E0
    virtual void save(int outfile) override;
    // slot 42 <- teleport @0x00557040
    virtual double teleport(float x, float y, float z) override;
    // slot 44 <- new_sprite @0x00559DF0
    virtual void new_sprite(RGE_Sprite *nsprite) override;
    // slot 47 <- change_ownership @0x00555C90
    virtual void change_ownership(RGE_Player *new_owner) override;
    // slot 48 <- modify @0x00555F40
    virtual void modify(float amount, unsigned __int8 flag) override;
    // slot 51 <- transform @0x00555F70
    virtual void transform(RGE_Master_Static_Object *obj) override;
    // slot 52 <- copy_obj @0x00556730
    virtual void copy_obj(RGE_Master_Static_Object *source) override;
    // slot 53 <- set_object_state @0x00554710
    virtual void set_object_state(char new_object_state) override;
    // slot 56 <- destroy_obj @0x00554510
    virtual void destroy_obj() override;
    // slot 58 <- damage @0x00556820
    virtual void damage(int weapon_num, RGE_Armor_Weapon_Info *damage, float attack_modifier, RGE_Player *attacking_player, RGE_Static_Object *attacking_object, int first_call) override;
    // slot 60 <- rotate @0x005567D0
    virtual void rotate(int amount) override;
    // slot 65 <- heal @0x00554570
    virtual unsigned __int8 heal2(float healing) override;
    // slot 67 <- notify_of_relation @0x00556E80
    virtual void notify_of_relation(int player_id, unsigned __int8 relation) override;
    // slot 72 <- stop @0x00557F00
    virtual void stop() override;
    // slot 77 <- spawn_death_obj @0x00556F00
    virtual RGE_Static_Object* spawn_death_obj() override;
    // slot 79 <- set_being_worked_on @0x005586E0
    virtual void set_being_worked_on(RGE_Action_Object *work_obj, __int16 action_type, unsigned __int8 attack_flag) override;
    // slot 86 <- add_obj @0x00556B30
    virtual void add_obj(RGE_Static_Object *obj) override;
    // slot 87 <- remove_obj @0x00556BB0
    virtual void remove_obj(RGE_Static_Object *obj) override;
    // slot 88 <- explore_terrain @0x00555910
    virtual int explore_terrain(RGE_Player *whos, unsigned __int8 explore_type, int Override_LOS, int Square) override;
    // slot 89 <- unexplore_terrain @0x00555980
    virtual void unexplore_terrain(RGE_Player *whos, unsigned __int8 explore_type, int Override_LOS, int Square) override;
    // slot 95 <- calc_attack_modifier @0x00557BA0
    virtual double calc_attack_modifier(RGE_Static_Object *target) override;
    // slot 148 <- have_action @0x005582C0
    virtual unsigned __int8 have_action() override;
    // slot 162 <- garrisoned_count @0x005582A0
    virtual int garrisoned_count() override;
    // slot 166 <- getTradeAmount @0x00558730
    virtual double getTradeAmount(float pickupX, float pickupY, float workRate, float speed) override;
    // slot 167 <- setup_read @0x00554090
    virtual int setup_read(int infile, RGE_Game_World *gworld) override;
    // slot 211 <- getGateLocked @0x005533E0
    virtual int getGateLocked() override;
    // slot 212 <- setGateLocked @0x00558360
    virtual void setGateLocked(int v) override;
    // slot 213 <- isGateOpenable @0x005582F0
    virtual int isGateOpenable(int playerID) override;
    // slot 214 <- getLinkedChild @0x005586B0
    virtual int getLinkedChild(int childNumber) override;
    // slot 222 <- set_angle @0x005567C0
    virtual void set_angle() override;
    // slot 247 <- cancel_object @0x00556250
    virtual void cancel_object() override;
    // slot 252 <- work_status @0x00556600
    virtual int work_status(__int16 *work_type, __int16 *work_target, __int16 *progress, char *name, __int16 name_size) override;
    // slot 253 <- heal_other @0x005545F0
    virtual unsigned __int8 heal_other(float healing, RGE_Player *payor, int first_call) override;

    // ---- the NON-VIRTUAL members (the owned plain methods - in no DD slot) ----
    void add_to_production_queue(__int16 master_id, __int16 unit_count);
    void advance_production_queue();
    unsigned __int8 build(float build_amount);
    void cancel_build();
    void cancel_desolid_buildings_under_building();
    void change_terrain(unsigned __int8 terrain_type);
    int check(TRIBE_Building_Object **checks);
    void connect(int others_connect);
    void empty_production_queue();
    int extra_arrow_count();
    unsigned __int8 find_unload_position(RGE_Master_Static_Object *unload_master, float test_pt_x, float test_pt_y, float object_radius_x, float object_radius_y, int *num_objects_on_tile, float *unload_x, float *unload_y);
    void findUnitsUnderGate(int *units, int *numberUnits, int maxNumberUnits, int *numberAlliedUnits);
    void gbg_do_regenerate();
    unsigned __int8 gbg_is_regenerating_bldg();
    __int16 get_construction_progress();
    unsigned __int8 get_unload_position(RGE_Master_Static_Object *unload_master, float *unload_x, float *unload_y);
    int production_queue_status(__int16 *master_id, __int16 *progress);
    void remove_from_production_queue(__int16 master_id, __int16 unit_count);
    void remove_from_production_queue2(int position);
    unsigned __int8 research_tech(int tech_id, int unique_id);
    void set_semi_asleep(unsigned __int8 val);
    void set_terrain(unsigned __int8 terrain_type);
    void solidifyBuildingBeingConstructed();
    __int16 unit_in_production_queue(int position);
    int unload_object(RGE_Static_Object *obj, float x, float y);
    void update_production_queue();
    void updateGate();

    // ---- the NEW appended virtuals (the slots 256-258, the binary DD order;
    // ---- deliberately NO override keyword) ----
    // slot 249 - the OVERRIDE of the base calc_sprite_frame; the DD target renders j_nullsub_5 @0x00557260 (the 5-byte jmp-thunk to a nullsub; the base slot-249 forwarder target was the "function" @0x0060F920 debug proc) - the FORWARDER virtual, never reimplemented
    virtual void calc_sprite_frame();   // the FORWARDER to j_nullsub_5 @0x00557260
    // slot 256 (0x00554410)
    virtual void take_building_attribute_from_owner();
    // slot 257 (0x005544B0)
    virtual void give_building_attribute_to_owner();
    // slot 258 - HIDES the base's slot-255 setup(TRIBE_Master_Combat_Object*, ...) (the derived-master parameter type = the hide-and-append per the TRIBE_Combat precedent; the binary holds both entries)
    virtual int setup(TRIBE_Master_Building_Object *tobj, RGE_Player *obj_owner, float x, float y, float z);

private:
    static void operator delete(void* p);                                // the sec-8/15.4 form (the bodies route to operator_delete_internal)
    static void operator delete[](void* p);
};

// ---- the derived-layout gate ----
static_assert(sizeof(TRIBE_Building_Object) == 632, "TRIBE_Building_Object: the size drifted from the binary (0x278)");
static_assert(offsetof(TRIBE_Building_Object, burning) == 0x1C4, "TRIBE_Building_Object: burning drifted (the binary: 0x1C4 = 452)");
static_assert(offsetof(TRIBE_Building_Object, last_burn_time) == 0x1C8, "TRIBE_Building_Object: last_burn_time drifted (the binary: 0x1C8 = 456)");
static_assert(offsetof(TRIBE_Building_Object, save_damage_percent) == 0x1CC, "TRIBE_Building_Object: save_damage_percent drifted (the binary: 0x1CC = 460)");
static_assert(offsetof(TRIBE_Building_Object, captured_unit_count) == 0x1CD, "TRIBE_Building_Object: captured_unit_count drifted (the binary: 0x1CD = 461)");
static_assert(offsetof(TRIBE_Building_Object, extra_actions) == 0x1D0, "TRIBE_Building_Object: extra_actions drifted (the binary: 0x1D0 = 464)");
static_assert(offsetof(TRIBE_Building_Object, research_actions) == 0x1D4, "TRIBE_Building_Object: research_actions drifted (the binary: 0x1D4 = 468)");
static_assert(offsetof(TRIBE_Building_Object, villager_count) == 0x1D8, "TRIBE_Building_Object: villager_count drifted (the binary: 0x1D8 = 472)");
static_assert(offsetof(TRIBE_Building_Object, linked_owner) == 0x1DC, "TRIBE_Building_Object: linked_owner drifted (the binary: 0x1DC = 476)");
static_assert(offsetof(TRIBE_Building_Object, linked_child) == 0x1E0, "TRIBE_Building_Object: linked_child drifted (the binary: 0x1E0 = 480)");
static_assert(offsetof(TRIBE_Building_Object, last_garrison_time) == 0x1F0, "TRIBE_Building_Object: last_garrison_time drifted (the binary: 0x1F0 = 496)");
static_assert(offsetof(TRIBE_Building_Object, production_queue) == 0x1F4, "TRIBE_Building_Object: production_queue drifted (the binary: 0x1F4 = 500)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_size) == 0x1F8, "TRIBE_Building_Object: production_queue_size drifted (the binary: 0x1F8 = 504)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_count) == 0x1FA, "TRIBE_Building_Object: production_queue_count drifted (the binary: 0x1FA = 506)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_total_units) == 0x1FC, "TRIBE_Building_Object: production_queue_total_units drifted (the binary: 0x1FC = 508)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_enabled) == 0x1FE, "TRIBE_Building_Object: production_queue_enabled drifted (the binary: 0x1FE = 510)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_actions) == 0x200, "TRIBE_Building_Object: production_queue_actions drifted (the binary: 0x200 = 512)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_change_flag) == 0x204, "TRIBE_Building_Object: production_queue_change_flag drifted (the binary: 0x204 = 516)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_auto_paused) == 0x205, "TRIBE_Building_Object: production_queue_auto_paused drifted (the binary: 0x205 = 517)");
static_assert(offsetof(TRIBE_Building_Object, production_queue_need_attr) == 0x206, "TRIBE_Building_Object: production_queue_need_attr drifted (the binary: 0x206 = 518)");
static_assert(offsetof(TRIBE_Building_Object, relic_count) == 0x208, "TRIBE_Building_Object: relic_count drifted (the binary: 0x208 = 520)");
static_assert(offsetof(TRIBE_Building_Object, specific_relic_count) == 0x20C, "TRIBE_Building_Object: specific_relic_count drifted (the binary: 0x20C = 524)");
static_assert(offsetof(TRIBE_Building_Object, raider_transform_count) == 0x210, "TRIBE_Building_Object: raider_transform_count drifted (the binary: 0x210 = 528)");
static_assert(offsetof(TRIBE_Building_Object, gather_point_exists) == 0x214, "TRIBE_Building_Object: gather_point_exists drifted (the binary: 0x214 = 532)");
static_assert(offsetof(TRIBE_Building_Object, gather_point_x) == 0x218, "TRIBE_Building_Object: gather_point_x drifted (the binary: 0x218 = 536)");
static_assert(offsetof(TRIBE_Building_Object, gather_point_y) == 0x21C, "TRIBE_Building_Object: gather_point_y drifted (the binary: 0x21C = 540)");
static_assert(offsetof(TRIBE_Building_Object, gather_point_z) == 0x220, "TRIBE_Building_Object: gather_point_z drifted (the binary: 0x220 = 544)");
static_assert(offsetof(TRIBE_Building_Object, gather_point_target) == 0x224, "TRIBE_Building_Object: gather_point_target drifted (the binary: 0x224 = 548)");
static_assert(offsetof(TRIBE_Building_Object, gather_point_target_master) == 0x228, "TRIBE_Building_Object: gather_point_target_master drifted (the binary: 0x228 = 552)");
static_assert(offsetof(TRIBE_Building_Object, wonder_node) == 0x22C, "TRIBE_Building_Object: wonder_node drifted (the binary: 0x22C = 556)");
static_assert(offsetof(TRIBE_Building_Object, build_pts) == 0x230, "TRIBE_Building_Object: build_pts drifted (the binary: 0x230 = 560)");
static_assert(offsetof(TRIBE_Building_Object, default_frame) == 0x234, "TRIBE_Building_Object: default_frame drifted (the binary: 0x234 = 564)");
static_assert(offsetof(TRIBE_Building_Object, desolid_flag) == 0x235, "TRIBE_Building_Object: desolid_flag drifted (the binary: 0x235 = 565)");
static_assert(offsetof(TRIBE_Building_Object, pending_order) == 0x238, "TRIBE_Building_Object: pending_order drifted (the binary: 0x238 = 568)");
static_assert(offsetof(TRIBE_Building_Object, snow_flag) == 0x23C, "TRIBE_Building_Object: snow_flag drifted (the binary: 0x23C = 572)");
static_assert(offsetof(TRIBE_Building_Object, mEndpoint1) == 0x240, "TRIBE_Building_Object: mEndpoint1 drifted (the binary: 0x240 = 576)");
static_assert(offsetof(TRIBE_Building_Object, mEndpoint2) == 0x24C, "TRIBE_Building_Object: mEndpoint2 drifted (the binary: 0x24C = 588)");
static_assert(offsetof(TRIBE_Building_Object, mGateLocked) == 0x258, "TRIBE_Building_Object: mGateLocked drifted (the binary: 0x258 = 600)");
static_assert(offsetof(TRIBE_Building_Object, mFirstUpdate) == 0x25C, "TRIBE_Building_Object: mFirstUpdate drifted (the binary: 0x25C = 604)");
static_assert(offsetof(TRIBE_Building_Object, mCloseTimer) == 0x260, "TRIBE_Building_Object: mCloseTimer drifted (the binary: 0x260 = 608)");
static_assert(offsetof(TRIBE_Building_Object, building_terrain_type) == 0x264, "TRIBE_Building_Object: building_terrain_type drifted (the binary: 0x264 = 612)");
static_assert(offsetof(TRIBE_Building_Object, semi_asleep) == 0x265, "TRIBE_Building_Object: semi_asleep drifted (the binary: 0x265 = 613)");
static_assert(offsetof(TRIBE_Building_Object, unique_build_id) == 0x268, "TRIBE_Building_Object: unique_build_id drifted (the binary: 0x268 = 616)");
static_assert(offsetof(TRIBE_Building_Object, culture) == 0x26C, "TRIBE_Building_Object: culture drifted (the binary: 0x26C = 620)");
static_assert(offsetof(TRIBE_Building_Object, built) == 0x26D, "TRIBE_Building_Object: built drifted (the binary: 0x26D = 621)");
static_assert(offsetof(TRIBE_Building_Object, DoppleInstalled) == 0x270, "TRIBE_Building_Object: DoppleInstalled drifted (the binary: 0x270 = 624)");
static_assert(offsetof(TRIBE_Building_Object, building_regen_accumulator) == 0x274, "TRIBE_Building_Object: building_regen_accumulator drifted (the binary: 0x274 = 628)");
// ---- the field-type identity gate (vs the surviving _idb twin; 15.7) ----
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().burning), decltype(std::declval<TRIBE_Building_Object>().burning)>, "TRIBE_Building_Object::burning: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().last_burn_time), decltype(std::declval<TRIBE_Building_Object>().last_burn_time)>, "TRIBE_Building_Object::last_burn_time: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().save_damage_percent), decltype(std::declval<TRIBE_Building_Object>().save_damage_percent)>, "TRIBE_Building_Object::save_damage_percent: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().captured_unit_count), decltype(std::declval<TRIBE_Building_Object>().captured_unit_count)>, "TRIBE_Building_Object::captured_unit_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().extra_actions), decltype(std::declval<TRIBE_Building_Object>().extra_actions)>, "TRIBE_Building_Object::extra_actions: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().research_actions), decltype(std::declval<TRIBE_Building_Object>().research_actions)>, "TRIBE_Building_Object::research_actions: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().villager_count), decltype(std::declval<TRIBE_Building_Object>().villager_count)>, "TRIBE_Building_Object::villager_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().linked_owner), decltype(std::declval<TRIBE_Building_Object>().linked_owner)>, "TRIBE_Building_Object::linked_owner: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().linked_child), decltype(std::declval<TRIBE_Building_Object>().linked_child)>, "TRIBE_Building_Object::linked_child: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().last_garrison_time), decltype(std::declval<TRIBE_Building_Object>().last_garrison_time)>, "TRIBE_Building_Object::last_garrison_time: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue), decltype(std::declval<TRIBE_Building_Object>().production_queue)>, "TRIBE_Building_Object::production_queue: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_size), decltype(std::declval<TRIBE_Building_Object>().production_queue_size)>, "TRIBE_Building_Object::production_queue_size: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_count), decltype(std::declval<TRIBE_Building_Object>().production_queue_count)>, "TRIBE_Building_Object::production_queue_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_total_units), decltype(std::declval<TRIBE_Building_Object>().production_queue_total_units)>, "TRIBE_Building_Object::production_queue_total_units: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_enabled), decltype(std::declval<TRIBE_Building_Object>().production_queue_enabled)>, "TRIBE_Building_Object::production_queue_enabled: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_actions), decltype(std::declval<TRIBE_Building_Object>().production_queue_actions)>, "TRIBE_Building_Object::production_queue_actions: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_change_flag), decltype(std::declval<TRIBE_Building_Object>().production_queue_change_flag)>, "TRIBE_Building_Object::production_queue_change_flag: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_auto_paused), decltype(std::declval<TRIBE_Building_Object>().production_queue_auto_paused)>, "TRIBE_Building_Object::production_queue_auto_paused: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().production_queue_need_attr), decltype(std::declval<TRIBE_Building_Object>().production_queue_need_attr)>, "TRIBE_Building_Object::production_queue_need_attr: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().relic_count), decltype(std::declval<TRIBE_Building_Object>().relic_count)>, "TRIBE_Building_Object::relic_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().specific_relic_count), decltype(std::declval<TRIBE_Building_Object>().specific_relic_count)>, "TRIBE_Building_Object::specific_relic_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().raider_transform_count), decltype(std::declval<TRIBE_Building_Object>().raider_transform_count)>, "TRIBE_Building_Object::raider_transform_count: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().gather_point_exists), decltype(std::declval<TRIBE_Building_Object>().gather_point_exists)>, "TRIBE_Building_Object::gather_point_exists: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().gather_point_x), decltype(std::declval<TRIBE_Building_Object>().gather_point_x)>, "TRIBE_Building_Object::gather_point_x: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().gather_point_y), decltype(std::declval<TRIBE_Building_Object>().gather_point_y)>, "TRIBE_Building_Object::gather_point_y: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().gather_point_z), decltype(std::declval<TRIBE_Building_Object>().gather_point_z)>, "TRIBE_Building_Object::gather_point_z: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().gather_point_target), decltype(std::declval<TRIBE_Building_Object>().gather_point_target)>, "TRIBE_Building_Object::gather_point_target: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().gather_point_target_master), decltype(std::declval<TRIBE_Building_Object>().gather_point_target_master)>, "TRIBE_Building_Object::gather_point_target_master: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().wonder_node), decltype(std::declval<TRIBE_Building_Object>().wonder_node)>, "TRIBE_Building_Object::wonder_node: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().build_pts), decltype(std::declval<TRIBE_Building_Object>().build_pts)>, "TRIBE_Building_Object::build_pts: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().default_frame), decltype(std::declval<TRIBE_Building_Object>().default_frame)>, "TRIBE_Building_Object::default_frame: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().desolid_flag), decltype(std::declval<TRIBE_Building_Object>().desolid_flag)>, "TRIBE_Building_Object::desolid_flag: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().pending_order), decltype(std::declval<TRIBE_Building_Object>().pending_order)>, "TRIBE_Building_Object::pending_order: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().snow_flag), decltype(std::declval<TRIBE_Building_Object>().snow_flag)>, "TRIBE_Building_Object::snow_flag: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().mEndpoint1), decltype(std::declval<TRIBE_Building_Object>().mEndpoint1)>, "TRIBE_Building_Object::mEndpoint1: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().mEndpoint2), decltype(std::declval<TRIBE_Building_Object>().mEndpoint2)>, "TRIBE_Building_Object::mEndpoint2: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().mGateLocked), decltype(std::declval<TRIBE_Building_Object>().mGateLocked)>, "TRIBE_Building_Object::mGateLocked: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().mFirstUpdate), decltype(std::declval<TRIBE_Building_Object>().mFirstUpdate)>, "TRIBE_Building_Object::mFirstUpdate: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().mCloseTimer), decltype(std::declval<TRIBE_Building_Object>().mCloseTimer)>, "TRIBE_Building_Object::mCloseTimer: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().building_terrain_type), decltype(std::declval<TRIBE_Building_Object>().building_terrain_type)>, "TRIBE_Building_Object::building_terrain_type: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().semi_asleep), decltype(std::declval<TRIBE_Building_Object>().semi_asleep)>, "TRIBE_Building_Object::semi_asleep: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().unique_build_id), decltype(std::declval<TRIBE_Building_Object>().unique_build_id)>, "TRIBE_Building_Object::unique_build_id: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().culture), decltype(std::declval<TRIBE_Building_Object>().culture)>, "TRIBE_Building_Object::culture: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().built), decltype(std::declval<TRIBE_Building_Object>().built)>, "TRIBE_Building_Object::built: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().DoppleInstalled), decltype(std::declval<TRIBE_Building_Object>().DoppleInstalled)>, "TRIBE_Building_Object::DoppleInstalled: the type drifted from the idb");
static_assert(std::is_same_v<decltype(std::declval<TRIBE_Building_Object_idb>().building_regen_accumulator), decltype(std::declval<TRIBE_Building_Object>().building_regen_accumulator)>, "TRIBE_Building_Object::building_regen_accumulator: the type drifted from the idb");
