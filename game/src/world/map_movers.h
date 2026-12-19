// map_movers.h - Doors, lifts and buttons of an OA map (map mode stage 3).
//
// Q3's binary movers (g_mover.c) as the map mode needs them, in Q3 units:
//
// - func_door: slides along its "angle" (or "movedir") by its size along
//   that axis minus "lip" (8), at "speed" (400), stays open "wait" (2) s.
//   Doors without a targetname or health open when a body comes within
//   the door trigger (the team's bounds grown 120 u on the thinnest axis).
//   spawnflags 1 (START_OPEN) swaps the two ends, 4 (CRUSHER) makes a
//   blocked door wait instead of turning back. Doors with the same "team"
//   move together.
// - func_plat: a lift. Rests at the bottom ("height", default its own
//   height minus lip, below where it is compiled), rises at "speed" (200)
//   when a body steps on it, stays up 1 s after the last body left.
// - func_button: pressed by the player touching it (or shooting it, if it
//   has health), moves "lip" (4) short of its size at "speed" (40) and
//   fires its targets when it gets there; back after "wait" (1) s.
// - trigger_multiple fires its targets when a body touches it, again
//   after "wait" (0.5) s; trigger_relay passes a use on to its targets.
//   Team-only triggers (spawnflags 1/2) never fire in FFA.
// - func_static: does not move, is solid.
// - func_bobbing: swings to and fro for ever, "height" (32) either side
//   of where it is compiled along z (spawnflags 1: x, 2: y), one swing
//   every "speed" (4) s, "phase" (0..1) into it at the start (Q3 TR_SINE).
// - func_train: runs from path_corner to path_corner (its "target", then
//   each corner's), at "speed" (100) or the corner's own, waiting there
//   the corner's "wait" s; the origin brush sits on the corners. Ends
//   where the chain ends, else loops.
//   Both keep going and hold still while a body is in their way (Q3 would
//   crush it); use() leaves them alone.
// - func_rotating: turns for ever about its origin brush, "speed" (100)
//   degrees a second (negative: the other way), about z (spawnflags 4: x,
//   8: y; Q3 SP_func_rotating). Only the drawing turns: its brushes keep
//   colliding as compiled (on the OA fan maps the solid part is the hub,
//   nearly round; the blades are not solid in Q3 either). A body standing
//   on it turns along about the axis (z only), yaw included.
//
// MapMovers holds the definitions and the state machine; MapArena moves
// them each frame with collision (pushing and carrying bodies).
// CPU-only, no GL.
#pragma once
#include "world/world_bsp.h"
#include <string>
#include <vector>

struct MapMover {
    enum Kind { DOOR, PLAT, BUTTON, STATIC, BOBBING, TRAIN, ROTATING };
    enum State { POS1, MOVING_1TO2, POS2, MOVING_2TO1 };

    Kind kind = STATIC;
    int model = -1;
    float baseQ[3] = {0, 0, 0};  // entity origin: where the model is compiled to sit
    float pos1Q[3] = {0, 0, 0};  // displacement from base at the rest end
    float pos2Q[3] = {0, 0, 0};  // displacement at the other end
    float duration = 0.0f;       // seconds from one end to the other
    float wait = 0.0f;           // seconds at pos2 before returning
    float minsQ[3] = {0, 0, 0}, maxsQ[3] = {0, 0, 0};  // model bounds (before base)
    std::string targetname, target;
    int teamMaster = -1;  // first mover of its "team" (itself when alone)
    bool shootable = false;
    bool crusher = false;
    // A door that opens by itself when a body comes near (its own door
    // trigger, or a trigger_multiple right at it): the nav graph treats
    // it as open.
    bool autoOpen = false;
    // Opened that way by a trigger on one side only: walking into the
    // door itself opens it too (not Q3: there the far side stays shut, and
    // bots routed through it would wait there for good).
    bool openOnTouch = false;
    // A lift: a func_plat, or a door that moves up with a trigger_multiple
    // on top of it (the way kaos builds its lifts). liftTrigger: the
    // trigger a body standing on it at rest touches (index in triggers()).
    bool lift = false;
    int liftTrigger = -1;

    State state = POS1;
    float frac = 0.0f;  // 0 at pos1, 1 at pos2
    float waitT = 0.0f;
    // At least this long open when it next gets there (counts down): a bot
    // that pressed a far button is still on its way back (MapArena::botErrand).
    float holdT = 0.0f;

    // BOBBING: seconds into the swing, and where in it it started.
    float clockT = 0.0f;
    float phase = 0.0f;
    // TRAIN: its corners (Q3 offsets: where the origin brush goes), the
    // one it last left, its own speed.
    struct Corner {
        float q[3] = {0, 0, 0};
        float wait = 0.0f, speed = 0.0f;
        int next = -1;  // index in path, -1: the chain ends here
    };
    std::vector<Corner> path;
    int leg = 0;
    float speed = 0.0f;
    // ROTATING: Q3 axis (0 x, 1 y, 2 z), degrees a second, angle now.
    int rotAxis = 2;
    float rotSpeed = 0.0f;
    float angleDeg = 0.0f;
    // Keeps moving by itself (bobbing, trains, rotating).
    bool roams() const { return kind == BOBBING || kind == TRAIN || kind == ROTATING; }
    // How far it gets from where the nav graph sees it (Q3 units).
    float roamQ() const;

    // Q3 translation of the model now (base + displacement).
    void offsetQ(float out[3]) const {
        for (int a = 0; a < 3; a++) out[a] = baseQ[a] + pos1Q[a] + (pos2Q[a] - pos1Q[a]) * frac;
    }
    // Same at a given frac.
    void offsetAtQ(float f, float out[3]) const {
        for (int a = 0; a < 3; a++) out[a] = baseQ[a] + pos1Q[a] + (pos2Q[a] - pos1Q[a]) * f;
    }
    // World bounds of the model at its current place.
    void boundsQ(float lo[3], float hi[3]) const {
        float o[3];
        offsetQ(o);
        for (int a = 0; a < 3; a++) { lo[a] = minsQ[a] + o[a]; hi[a] = maxsQ[a] + o[a]; }
    }
};

struct MapMoverTrigger {
    enum Kind { DOOR, PLAT, MULTI };
    Kind kind = MULTI;
    float loQ[3] = {0, 0, 0}, hiQ[3] = {0, 0, 0};
    int mover = -1;      // DOOR: the team master; PLAT: the plat
    std::string target;  // MULTI
    float wait = 0.5f;   // MULTI: seconds before it fires again (<= 0: once)
    float coolT = 0.0f;
    bool spent = false;
};

class MapMovers {
public:
    // From the parsed map's mover entities (BspData::moverEntities).
    void build(const BspData& data);
    void clear() { movers_.clear(); triggers_.clear(); relays_.clear(); }

    std::vector<MapMover>& movers() { return movers_; }
    const std::vector<MapMover>& movers() const { return movers_; }
    std::vector<MapMoverTrigger>& triggers() { return triggers_; }
    const std::vector<MapMoverTrigger>& triggers() const { return triggers_; }

    // Q3 Use_BinaryMover on mover i's team: at rest it starts moving to
    // pos2; at pos2 it waits again; moving, it turns around. Static
    // movers ignore it.
    void use(int i);
    // Q3 G_UseTargets: uses every mover and relay named `target`.
    void fireTargets(const std::string& target, int depth = 0);
    // Q3 G_Damage on a mover: a shootable one at rest is used.
    void shoot(int i);

    // Advances the wait clocks (pos2 -> moving back) and the trigger
    // cool-downs. Motion itself is MapArena's (it needs collision).
    void tickClocks(float dt);
    // The frac mover i would reach after dt, and whether it gets to an
    // end there.
    float nextFrac(int i, float dt, bool* arrives) const;
    // Mover i reached the end it was moving to: rest there (pos2: wait,
    // then fire its targets, as Q3's Reached_BinaryMover).
    void arrive(int i);
    // Mover i hit a body: a crusher holds, any other turns around (Q3
    // Blocked_Door uses the team).
    void blocked(int i);
    // BOBBING: frac t seconds into its swing.
    static float bobFrac(const MapMover& m, float t);

    // Index of the mover using `model`, -1 if none.
    int moverOfModel(int model) const;

    static constexpr float kDoorTriggerGrowQ = 120.0f;
    static constexpr float kPlatWait = 1.0f;
    // A trigger_multiple this close to a door it opens counts as the door's
    // own trigger (Q3 units).
    static constexpr float kTriggerNearQ = 128.0f;

private:
    std::vector<MapMover> movers_;
    std::vector<MapMoverTrigger> triggers_;
    struct Relay { std::string targetname, target; };
    std::vector<Relay> relays_;
    // path_corner entities: name, place and keys (trains look them up).
    struct PathCorner { std::string name, target; float q[3]; float wait, speed; };
    void startLeg(MapMover& m, int from);
    void setTeamState(int master, MapMover::State s);
};
