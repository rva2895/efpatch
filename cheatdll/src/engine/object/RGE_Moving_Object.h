#pragma once
// ============================================================================
// RGE_Moving_Object.h - the converted runtime Moving tier (the ladder
// conversion; the forwarder-first route - the base = the converted
// RGE_Animated_Object).
// ============================================================================
// THE RECOVERY: the class behind the binary's runtime Moving tier
// (sizeof 316 = 0x13C = the Animated 184 + the Moving extension @0xB8..0x13B;
// the vftable .rdata:0065BE14 = 227 entries (0x65BE14..0x65C1A0) = the
// Animated's 220 + SEVEN new appended virtuals at 220-226).
//
// THE VTABLE STRUCTURE (the DD-list walk vs the Animated table):
// - 72 slot overrides in 0..219 (the Moving-owned methods; the slot audit =
//   temp\opencode\moving_slot_audit.txt).
// - slot 197 movementPriority: the Moving override whose original body the
//   linker ICF-folded with TPanelSystem::getTop (mov eax,[ecx+10h]; retn -
//   byte-identical); the member = a FORWARDER call to 0x004B76A0 (never a
//   reimplementation from the fold).
// - slot 198 intelligentMovementUpdate: the binary's 5-byte jmp thunk
//   @0x004A3F30 -> the doIntelligentMovementUpdate body @0x004A47B0 (OUR
//   HOOK); the override member = the qualified call to the implementation.
// - slots 220-226: the appended block stop_moving / turn_towards / set_angle /
//   canLinePath / canLinePath2 / setup / addMove (setup hides the Animated's
//   slot-219 setup - the different tobj parameter type; the hide-and-append
//   trio shape per the Doppleganger conversion).
// - the 148 un-owned slots are INHERITED from the converted base chain.
//
// THE LAYOUT CONTRACT: the member order = the inherited verbatim + the
// extension; sizeof == 316; no RTTI (/GR-). The static_asserts below are the
// derived-layout gate compiled into every TU that names the class.
// ============================================================================

class RGE_Moving_Object : public RGE_Animated_Object
{
public:
    // ---- the Moving extension fields (the idb block; 0xB8..0x13B) ----
    float trail_remainder;                    // +0xB8 = 184 (the trail-particle spacing accumulator)
    float velocity_x;                         // +0xBC = 188
    float velocity_y;                         // +0xC0 = 192
    float velocity_z;                         // +0xC4 = 196
    float angle;                              // +0xC8 = 200 (the stored facing radians)
    float turn_towards_time;                  // +0xCC = 204
    unsigned __int8 on_ground;                // +0xD0 = 208
    float turnTimer;                          // +0xD4 = 212
    int continueCounter;                      // +0xD8 = 216
    int currentTerrainException1;             // +0xDC = 220
    int currentTerrainException2;             // +0xE0 = 224
    unsigned __int8 waitingToMoveValue;       // +0xE4 = 228
    unsigned __int8 numberWaitDelays;         // +0xE5 = 229
    BVector * userDefinedWaypoints;           // +0xE8 = 232 (the waypoint array)
    int numberUserDefinedWaypointsValue;      // +0xEC = 236 (the COUNT)
    int maximumNumberUserDefinedWaypointsValue;// +0xF0 = 240
    BVector positionValue;                    // +0xF4 = 244 (BVector = 12 bytes)
    BVector orientationForwardValue;          // +0x100 = 256
    BVector orientationRightValue;            // +0x10C = 268
    BPathData * pathData;                     // +0x118 = 280
    BPathData * mFuturePathData;              // +0x11C = 284
    BMovementData * movementData;             // +0x120 = 288
    unsigned int lastMoveTimeValue;           // +0x124 = 292
    int mHasSubstitutePosition;               // +0x128 = 296
    BVector mSubstitutePosition;              // +0x12C = 300
    int mConsecutiveSubstituteCount;          // +0x138 = 312

    // ---- the constructors (the placement-new trampoline targets) ----
    RGE_Moving_Object(RGE_Master_Moving_Object* tobj, RGE_Player* obj_owner,
                      float x, float y, float z, int do_setup);   // 0x004A0540 (:2122)
    RGE_Moving_Object(int infile, RGE_Game_World* gworld, int do_setup);   // 0x004A06C0 (the stream ctor)

    ~RGE_Moving_Object();   // the plain non-virtual dtor (0x004A0800; the slot-0 vdel calls it)

    // ---- the slot overrides (the signatures inherit the base declarations) ----
    // slot 0 [0x004A06A0]  impl: OUR HOOK
    virtual void * vector_deleting_destructor(unsigned int) override;
    // slot 29 [0x004A0850]  impl: OUR HOOK
    virtual void recycle_in_to_game(RGE_Master_Static_Object *, RGE_Player *, float, float, float) override;
    // slot 37 [0x004A1A00]  impl: OUR HOOK
    virtual unsigned __int8 update() override;
    // slot 40 [0x004A0DB0]  impl: OUR HOOK
    virtual void save(int) override;
    // slot 42 [0x004A1440]  impl: OUR HOOK
    virtual double teleport(float, float, float) override;
    // slot 43 [0x004A1970]  impl: OUR HOOK
    virtual double handle_teleport_z_correction(float) override;
    // slot 44 [0x004A1010]  impl: OUR HOOK
    virtual void new_sprite(RGE_Sprite *) override;
    // slot 51 [0x004A1090]  impl: OUR HOOK
    virtual void transform(RGE_Master_Static_Object *) override;
    // slot 52 [0x004A2EF0]  impl: OUR HOOK
    virtual void copy_obj(RGE_Master_Static_Object *) override;
    // slot 60 [0x004A2F50]  impl: OUR HOOK
    virtual void rotate(int) override;
    // slot 76 [0x004A19E0]  impl: OUR HOOK
    virtual void new_angle(float) override;
    // slot 77 [0x004A1050]  impl: OUR HOOK
    virtual RGE_Static_Object * spawn_death_obj() override;
    // slot 81 [0x004A10D0]  impl: OUR HOOK
    virtual unsigned __int8 is_moving() override;
    // slot 97 [0x00408B80]  impl: OUR HOOK
    virtual double getAngle() override;
    // slot 98 [0x004A28C0]  impl: OUR HOOK
    virtual double maximumSpeed() override;
    // slot 103 [0x004A1C30]  impl: OUR HOOK
    virtual int passableTile(float, float, int *, int) override;
    // slot 104 [0x004A1B30]  impl: OUR HOOK
    virtual int passableTile2(float, float) override;
    // slot 110 [0x004A2920]  impl: OUR HOOK
    virtual void setWaitingToMove(unsigned __int8) override;
    // slot 111 [0x004A28F0]  impl: OUR HOOK
    virtual unsigned __int8 waitingToMove() override;
    // slot 139 [0x004A1DD0]  impl: OUR HOOK
    virtual int canPath(int, float, float *, int, int, bool) override;
    // slot 140 [0x004A1D50]  impl: OUR HOOK
    virtual int canPath2(XYZPoint, float, int, float *, int, int, bool) override;
    // slot 141 [0x004A1E80]  impl: OUR HOOK
    virtual int canQuickPath(int, float, float *) override;
    // slot 142 [0x004A1FF0]  impl: OUR HOOK (the idb constant stale-typed BOOL/void*; the base form wins)
    virtual int canPathWithObstructions(int, float, float *, int, int, ManagedArray_int_ *) override;
    // slot 143 [0x004A21D0]  impl: OUR HOOK
    virtual int canPathWithAdditionalPassability(XYZPoint, float, int, float *, int, int, int, int, int, int, int, BPath *) override;
    // slot 144 [0x004A22C0]  impl: OUR HOOK
    virtual int findFirstTerrainAlongExceptionPath(int, float *, float *, BPath *) override;
    // slot 147 [0x004A2710]  impl: OUR HOOK (the idb constant lacks the top-level param const; irrelevant for the override)
    virtual int firstTileAlongLine(const XYPoint *, const XYPoint *, XYPoint *, int, int, int) override;
    // slot 150 [0x004A2930]  impl: OUR HOOK
    virtual BVector * userDefinedWaypoint(int) override;
    // slot 151 [0x004A2960]  impl: OUR HOOK
    virtual int addUserDefinedWaypoint(float, float, float) override;
    // slot 152 [0x00408B90]  impl: OUR HOOK
    virtual void zeroUserDefinedWaypoints() override;
    // slot 153 [0x004A2AB0]  impl: OUR HOOK
    virtual void removeAllUserDefinedWaypoints() override;
    // slot 154 [0x00408BA0]  impl: OUR HOOK
    virtual int numberUserDefinedWaypoints() override;
    // slot 155 [0x004A2BB0]  impl: OUR HOOK
    virtual BPath * getPatrolInformation(int *) override;
    // slot 156 [0x004A2D00]  impl: OUR HOOK
    virtual double distanceToHighestLevelPath(BVector) override;
    // slot 157 [0x004A2C90]  impl: OUR HOOK
    virtual double distanceToHighestLevelPath2() override;
    // slot 158 [0x004A2D80]  impl: OUR HOOK
    virtual BPath * findAvoidancePath(XYZPoint *, float, int) override;
    // slot 160 [0x004A3000]  impl: OUR HOOK
    virtual int get_waypoint_checksum() override;
    // slot 167 [0x004A0A40]  impl: OUR HOOK
    virtual int setup_read(int, RGE_Game_World *) override;
    // slot 171 [0x00408BB0]  impl: OUR HOOK
    virtual BVector * position(BVector *) override;
    // slot 172 [0x00408BE0]  impl: OUR HOOK
    virtual BPathData * getPathData() override;
    // slot 177 [0x004A34B0]  impl: OUR HOOK
    virtual int addCurrentPath(BPath *, int, float, int) override;
    // slot 178 [0x004A35C0]  impl: OUR HOOK
    virtual int addFuturePath(BPath *, int, float, int) override;
    // slot 179 [0x004A3770]  impl: OUR HOOK
    virtual void stopAllMovement() override;
    // slot 180 [0x004A3790]  impl: OUR HOOK
    virtual void setOrientation(BVector *, BVector *) override;
    // slot 181 [0x004A3830]  impl: OUR HOOK
    virtual BVector * velocity(BVector *) override;
    // slot 182 [0x004A3870]  impl: OUR HOOK
    virtual void setVelocity(BVector *) override;
    // slot 183 [0x004A3920]  impl: OUR HOOK
    virtual BVector * acceleration(BVector *) override;
    // slot 184 [0x004A3960]  impl: OUR HOOK
    virtual void setAcceleration(BVector *) override;
    // slot 185 [0x004A3A10]  impl: OUR HOOK
    virtual double forwardVelocity() override;
    // slot 186 [0x004A3A30]  impl: OUR HOOK
    virtual void setForwardVelocity(float) override;
    // slot 187 [0x004A3AC0]  impl: OUR HOOK
    virtual double forwardAcceleration() override;
    // slot 188 [0x004A3AE0]  impl: OUR HOOK
    virtual void setForwardAcceleration(float) override;
    // slot 189 [0x004A3B70]  impl: OUR HOOK
    virtual void moveForward(float) override;
    // slot 190 [0x004A3C00]  impl: OUR HOOK
    virtual void setPosition(BVector *) override;
    // slot 191 [0x004A3C40]  impl: OUR HOOK
    virtual void yaw(float) override;
    // slot 192 [0x004A3D90]  impl: OUR HOOK
    virtual int isMoving() override;
    // slot 193 [0x004A3DD0]  impl: OUR HOOK
    virtual void stopMoving() override;
    // slot 194 [0x004A3E00]  impl: OUR HOOK
    virtual double calculateFutureVelocity(float, float, float, BVector *) override;
    // slot 195 [0x00408BF0]  impl: OUR HOOK (the DD proc IDA named "unknown"; the base name lastMoveTime)
    virtual unsigned int lastMoveTime() override;
    // slot 196 [0x004A3F10]  impl: OUR HOOK
    virtual void pauseMovement(float) override;
    // slot 197 [0x004B76A0]  impl: OUR BODY (the owner-ruled reimplementation of the ICF-folded body: mov eax,[ecx+10h]; retn = return this->id; no hook - the folded address stays the game's)
    virtual int movementPriority() override;
    // slot 198 [0x004A3F30]  impl: the binary jmp-thunk @0x004A3F30 -> 0x004A47B0 (OUR HOOK)
    virtual int intelligentMovementUpdate() override;
    // slot 199 [0x004A6250]  impl: OUR HOOK
    virtual double calculateMaximumSpeed(int) override;
    // slot 200 [0x004A6290]  impl: OUR HOOK
    virtual int calculateForward(BVector *, BVector *, BVector *) override;
    // slot 201 [0x004A6350]  impl: OUR HOOK
    virtual double calculateYawAngle(BVector *, BVector *, float, int *) override;
    // slot 202 [0x004A63F0]  impl: OUR HOOK
    virtual int calculateReachedPoint(BVector *, BVector *, BVector *) override;
    // slot 203 [0x004A6510]  impl: OUR HOOK
    virtual double calculateTurnRadius() override;
    // slot 204 [0x004A6560]  impl: OUR HOOK
    virtual int checkAcceleration(BVector *, int, int) override;
    // slot 205 [0x004A6860]  impl: OUR HOOK
    virtual BVector * straightProjectedPosition(BVector *, BVector *, float) override;
    // slot 206 [0x004A6980]  impl: OUR HOOK
    virtual int onPatrol() override;
    // slot 207 [0x00408C00]  impl: OUR HOOK
    virtual BVector * orientationForward(BVector *) override;
    // slot 208 [0x004A69B0]  impl: OUR HOOK
    virtual int setRunSprite() override;
    // slot 209 [0x004A69F0]  impl: OUR HOOK
    virtual int setMoveSprite() override;
    // slot 210 [0x004A6A30]  impl: OUR HOOK
    virtual int setFidgetSprite() override;

    // ---- the NEW appended virtuals (the slots 220-226; the hide-and-append
    // ---- block - see the header comment; deliberately NO override keyword) ----
    virtual void stop_moving();                                          // slot 220 (0x004A10F0)
    virtual unsigned __int8 turn_towards(RGE_Static_Object* obj, float x, float y);   // slot 221 (0x004A11B0)
    virtual void set_angle();                                            // slot 222 (0x004A13C0)
    virtual int canLinePath(int sX, int sY, int dX, int dY, float range);             // slot 223 (0x004A25B0)
    virtual int canLinePath2(XYPoint* s, XYPoint* d, float range, XYPoint* rPoint);   // slot 224 (0x004A2420)
    virtual int setup(RGE_Master_Moving_Object* tobj, RGE_Player* obj_owner,
                      float x, float y, float z);                        // slot 225 (0x004A0940; hides the Animated's slot-219 setup)
    virtual int addMove(int targetID, float targetX, float targetY, float targetZ,
                        float range, int patrol, int linear, int forcedWaypoint,
                        unsigned __int8 oneWay);                         // slot 226 (0x004A30F0)

    // ---- the non-virtual members (the owned surface outside the vtable) ----
    void initMovementData();                                             // 0x004A6A70 (:2208)
    void updateEnd();                                                    // 0x004A1AC0 (:2143)
    int doIntelligentMovementUpdate();                                   // 0x004A47B0 - the capstone body; the slot-198
                                                                         // intelligentMovementUpdate() override = the qualified
                                                                         // call to this (the original's jmp-thunk shape)
    void set_velocity(float x, float y, float z);                        // 0x004A19B0
    unsigned __int8 checkDistance(float);                                // 0x004A4460
    unsigned __int8 checkRange(RGE_Static_Object* obj);                  // 0x004A45A0
    unsigned __int8 incrementWaypoint(BPath* path, RGE_Static_Object* obj);   // 0x004A40A0
    void moveUnit(BVector*, float, BVector*);                            // 0x004A4650 (the 4th arg = POINTER)
    double angle_to_object(RGE_Static_Object* to_object, float x, float y);   // 0x004A1100
    double precalcDistToTarget(RGE_Static_Object** targetObj);           // 0x004A3F40
    double precalcDistToGoal(RGE_Static_Object* targetObj, float goal);  // 0x004A4000
    int resolveCollisions(BVector* newPosition);                         // 0x004A5E70
    void evacuate_area(int x1, int y1, int x2, int y2);                  // 0x004A6BA0
    unsigned __int8 find_evacuate_area(int x1, int y1, int x2, int y2, int* ex, int* ey);   // 0x004A6C20
    unsigned __int8 try_evac_tile(int x, int y);                         // 0x004A6F00
    int resizeUserDefinedWaypoints(int newSize);                         // 0x004A2AE0

private:
    static void operator delete(void* p);                                // the sec-8/15.4 form (the bodies route to operator_delete_internal)
    static void operator delete[](void* p);
};

// ---- the derived-layout gate ----
static_assert(sizeof(RGE_Moving_Object) == 316, "RGE_Moving_Object: the size drifted from the binary (0x13C)");
static_assert(offsetof(RGE_Moving_Object, trail_remainder) == 0xB8, "RGE_Moving_Object: the Moving extension drifted (the binary: +0xB8 = 184)");
static_assert(offsetof(RGE_Moving_Object, positionValue) == 0xF4, "RGE_Moving_Object: positionValue drifted (the binary: +0xF4 = 244)");
static_assert(offsetof(RGE_Moving_Object, mConsecutiveSubstituteCount) == 0x138, "RGE_Moving_Object: mConsecutiveSubstituteCount drifted (the binary: +0x138 = 312)");
