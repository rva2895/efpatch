#pragma once
// ============================================================================
// RGE_Action_Object.h - the converted runtime Action tier (the ladder
// conversion; the forwarder-first route - the base = the converted
// RGE_Moving_Object).
// ============================================================================
// THE RECOVERY: the class behind the binary's runtime Action tier
// (sizeof 324 = 0x144 = the Moving 316 + the Action extension @0x13C..0x143;
// the vftable .rdata:00654E54 = 237 entries (0x654E54..0x655208) = the
// Moving's 227 + TEN new appended virtuals at 227-236).
//
// THE VTABLE STRUCTURE (the DD-list walk vs the Moving table):
// - 33 slot overrides in 0..226 (the Action-owned methods; the slot audit =
//   temp\opencode\action_rows.xml) + slot 217 set_Selected_Groups (the
//   idb's Static-named hook, owned per the ledger).
// - slot 73 set_attack: the Action's default = nullsub_3 @0x58A170 (retn 4 -
//   ABI-compatible with the base's 1-stack-arg set_attack) - the FORWARDER
//   call form (never a reimplementation).
// - slot 71 work: the 5-PARAM override (the binary Action slot-71 = the
//   5-param proc @0x409270 = the work2 forwarder; the base's 4-param idb
//   typing amended - the nullsub_16 retn 14h evidence - see the Static
//   header's slot-71 comment).
// - slots 227-236: the appended block work2 / set_task / setTaskByTaskID /
//   set_action / set_only_action / set_end_action / getTask /
//   setUnitAIAction / setup / create_action_list (the setup hides the
//   Moving's slot-225 setup - the different tobj parameter type; the
//   hide-and-append per the Moving/Doppleganger conversions).
// - slot 198 intelligentMovementUpdate: INHERITED (the Action table's slot
//   198 = the same Moving jmp-thunk @0x004A3F30 - the Moving override
//   serves the Action instances).
// - the 194 un-owned slots are INHERITED from the converted base chain.
//
// THE LAYOUT CONTRACT: the member order = the inherited verbatim + the
// extension; sizeof == 324; no RTTI (/GR-). The static_asserts below are the
// derived-layout gate compiled into every TU that names the class.
// ============================================================================

class RGE_Action_Object : public RGE_Moving_Object
{
public:
    // ---- the Action extension fields (the idb block; 0x13C..0x143) ----
    RGE_Action_List * actions;                         // +0x13C = 316 (the sub-action list)
    unsigned __int8 waiting;                           // +0x140 = 320
    unsigned __int8 command_flag;                      // +0x141 = 321
    __int16 Selected_Group_Info;                       // +0x142 = 322

    // ---- the constructors (the placement-new trampoline targets) ----
    RGE_Action_Object(RGE_Master_Action_Object* tobj, RGE_Player* obj_owner,
                      float x, float y, float z, int do_setup);   // 0x00408980 (:107)
    RGE_Action_Object(int infile, RGE_Game_World* gworld, int do_setup);   // 0x00408C70 (:120)

    ~RGE_Action_Object();   // the plain non-virtual dtor (0x00408D20; the slot-0 vdel calls it)

    // ---- the slot overrides (the signatures inherit the base declarations) ----
    // slot 0
    virtual void * vector_deleting_destructor(unsigned int) override;
    // slot 29
    virtual void recycle_in_to_game(RGE_Master_Static_Object *, RGE_Player *, float, float, float) override;
    // slot 30
    virtual void recycle_out_of_game() override;
    // slot 37
    virtual unsigned __int8 update() override;
    // slot 39
    virtual void rehook() override;
    // slot 40
    virtual void save(int) override;
    // slot 47
    virtual void change_ownership(RGE_Player *) override;
    // slot 51
    virtual void transform(RGE_Master_Static_Object *) override;
    // slot 52
    virtual void copy_obj(RGE_Master_Static_Object *) override;
    // slot 56
    virtual void destroy_obj() override;
    // slot 68
    virtual void do_command(RGE_Static_Object *, float, float, float) override;
    // slot 69
    virtual int actionTypeIfOrdered(RGE_Static_Object *, float, float, float, float *) override;
    // slot 70
    virtual unsigned __int8 move_to(RGE_Static_Object *, float, float, float) override;
    // slot 71 - the 5-PARAM form (the base amended; see the header comment)
    virtual void work(RGE_Static_Object *, float, float, float, int) override;
    // slot 72
    virtual void stop() override;
    // slot 73 - the FORWARDER target: nullsub_3 @0x58A170 (retn 4)
    virtual void set_attack(RGE_Static_Object *) override;
    // slot 74
    virtual void play_command_sound() override;
    // slot 75
    virtual void play_move_sound() override;
    // slot 78
    virtual RGE_Master_Static_Object * get_command_master(RGE_Static_Object *, float, float, float) override;
    // slot 82
    virtual RGE_Static_Object * get_target_obj() override;
    // slot 112
    virtual unsigned __int8 actionState() override;
    // slot 116
    virtual double searchRadius() override;
    // slot 117
    virtual unsigned __int8 is_idle() override;
    // slot 148
    virtual unsigned __int8 have_action() override;
    // slot 149
    virtual int gameActionType() override;
    // slot 159
    virtual int get_action_checksum() override;
    // slot 167
    virtual int setup_read(int, RGE_Game_World *) override;
    // slot 173
    virtual int actionType() override;
    // slot 174
    virtual int hasActionOfType(int) override;
    // slot 175
    virtual int hasSubActionOfType(int) override;
    // slot 215
    virtual int get_next_selected_group(int) override;
    // slot 216
    virtual __int16 get_Selected_Groups() override;
    // slot 217
    virtual void set_Selected_Groups(__int16) override;
    // slot 218
    virtual int get_num_Selected_groups() override;

    // ---- the NEW appended virtuals (the slots 227-236; the hide-and-append
    // ---- block - see the header comment; deliberately NO override keyword) ----
    virtual void work2(RGE_Static_Object*, float, float, float, char, int, __int16);   // slot 227 (0x004092B0)
    virtual void set_task(__int16 task_id);                                            // slot 228 (0x00409720)
    virtual void setTaskByTaskID(int t);                                               // slot 229 (0x00409780)
    virtual void set_action(RGE_Action* action);                                       // slot 230 (0x004097E0)
    virtual void set_only_action(RGE_Action* action);                                  // slot 231 (0x00409800)
    virtual void set_end_action(RGE_Action* action);                                   // slot 232 (0x00409830)
    virtual RGE_Task* getTask(RGE_Static_Object* target, float targetX, float targetY,
                              float targetZ, __int16 certain_action);                  // slot 233 (0x00409A60)
    virtual void setUnitAIAction(int actionType, RGE_Static_Object* obj,
                                 float x, float y, float z);                           // slot 234 (0x00409C20)
    virtual int setup(RGE_Master_Action_Object* tobj, RGE_Player* obj_owner,
                      float x, float y, float z);                                       // slot 235 (0x00408DE0; hides the Moving's slot-225 setup)
    virtual RGE_Action_List* create_action_list();                                      // slot 236 (0x00408EB0)

private:
    static void operator delete(void* p);                                // the sec-8/15.4 form (the bodies route to operator_delete_internal)
    static void operator delete[](void* p);
};

// ---- the derived-layout gate ----
static_assert(sizeof(RGE_Action_Object) == 324, "RGE_Action_Object: the size drifted from the binary (0x144)");
static_assert(offsetof(RGE_Action_Object, actions) == 0x13C, "RGE_Action_Object: the Action extension drifted (the binary: +0x13C = 316)");
static_assert(offsetof(RGE_Action_Object, command_flag) == 0x141, "RGE_Action_Object: command_flag drifted (the binary: +0x141 = 321)");
static_assert(offsetof(RGE_Action_Object, Selected_Group_Info) == 0x142, "RGE_Action_Object: Selected_Group_Info drifted (the binary: +0x142 = 322)");
