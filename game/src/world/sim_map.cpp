// sim_map.cpp - OA map for the balance sim (see sim_map.h).
#include "world/sim_map.h"
#include "core/config.h"
#include "render/md3.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

class MapArenaSim : public SimMap {
public:
    bool init(const std::string& name, std::string& error) {
        const std::vector<std::string> pk3s = findOaPk3s();
        std::vector<unsigned char> bytes;
        const std::string entry = "maps/" + name + ".bsp";
        if (!WorldBsp::readPk3Entry(pk3s, entry, bytes)) {
            error = entry + " not found in " + std::to_string(pk3s.size()) + " pk3(s)";
            return false;
        }
        BspData data;
        if (!WorldBsp::parse(bytes, data, error)) return false;
        if (!arena_.initFromData(data)) {
            error = name + " has no usable spawn points";
            return false;
        }
        name_ = name;
        return true;
    }

    const std::string& name() const override { return name_; }

    Vec3 playerStart() const override {
        float yaw = 0.0f;
        return arena_.playerSpawn(yaw);
    }

    Vec3 botStart(const Vec3& playerFeet, int index) const override {
        return arena_.botSpawn(playerFeet, index);
    }

    bool clearLine(const Vec3& a, const Vec3& b) const override {
        return arena_.collision().trace(a, b) >= 1.0f;
    }

    // Mirrors the map branch of bots.cpp: steer along the graph, walk the
    // BSP with gravity, back in at a far spawn after falling out.
    void walkBot(MapBody& body, NavAgent& nav, const Vec3& goalIn, float speed,
                 float dt) const override {
        const MapCollision& col = arena_.collision();
        Vec3 goal = goalIn;
        if (body.placed) arena_.botErrand(nav, body.feet, goal, dt);  // as bots.cpp: press a button door's button
        float tx = goal.x - body.feet.x, tz = goal.z - body.feet.z;
        float dist = std::sqrt(tx * tx + tz * tz);
        // As bots.cpp: right below (or above) the goal on another floor is
        // not there yet.
        if (std::fabs(goal.y - body.feet.y) > 1.5f) dist = std::max(dist, 2.0f);
        NavLeap leap;
        Vec3 steer = arena_.nav().steer(col, nav, body.feet, goal, dist > 0.5f, dt, &leap);
        Vec3 hold;
        const bool liftRide = arena_.liftHold(body.feet, hold);
        if (liftRide) {  // as bots.cpp: ride in the middle
            steer = hold;
            dist = std::max(dist, 1.0f);
        } else if (!leap.go && arena_.liftClear(body.feet, steer, hold)) {
            steer = hold;
        }
        float sx = steer.x - body.feet.x, sz = steer.z - body.feet.z;
        float sdist = std::sqrt(sx * sx + sz * sz);
        if (liftRide && sdist < 0.1f) sdist = 0.0f;  // in the middle: stand
        float stepX = 0.0f, stepZ = 0.0f;
        if (dist > 0.5f && sdist > 1e-4f) {
            float s = dist < 2.0f ? speed * 0.5f : speed;
            stepX = sx / sdist * s * dt;
            stepZ = sz / sdist * s * dt;
        }
        if (leap.go && body.grounded && !body.launched) {  // as bots.cpp: leap
            MapNav::startLeap(body, leap);
            stepX = stepZ = 0.0f;
        }
        const bool flying = body.launched;  // as bots.cpp: no steering in a pad flight or leap
        if (flying) stepX = stepZ = 0.0f;
        if (body.waterLevel >= 2) {  // as bots.cpp: swimming at half speed
            stepX *= MapCollision::kSwimScale;
            stepZ *= MapCollision::kSwimScale;
        }
        col.move(body, stepX, stepZ, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        if (arena_.teleport(body)) nav = NavAgent();  // as bots.cpp: re-plan from the exit
        if (arena_.jumpPad(body, true) || (flying && !body.launched)) nav = NavAgent();
        if (arena_.unwedge(body, true, dt)) nav = NavAgent();  // as bots.cpp: out of a hole
        const bool harmful = body.liquid == MapCollision::kLava || body.liquid == MapCollision::kSlime;
        if (body.feet.y < arena_.killY() || harmful || arena_.inLethalZone(body.feet) ||  // as bots.cpp
            arena_.marooned(body, goalIn, dt) ||
            arena_.nav().stranded(nav, body.feet, body.grounded || body.waterLevel >= 2, dt)) {
            body = MapBody();
            body.feet = arena_.botSpawn(goalIn, std::rand() % 8) + Vec3(0, 0.5f, 0);
            nav = NavAgent();
        }
    }

    // The sim's player is put back at a spawn after falling out or into a
    // pit off the graph, like a bot, so a run cannot hang there.
    void walkPlayer(MapBody& body, float dx, float dz, float dt) const override {
        if (body.waterLevel >= 2) {  // swimming at half speed
            dx *= MapCollision::kSwimScale;
            dz *= MapCollision::kSwimScale;
        }
        arena_.collision().move(body, dx, dz, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        arena_.teleport(body);
        // A pad flight lands where a bot's would (a straight-up pad onto
        // its ledge, as a player steers it): the sim player has no air
        // control and bounced on oa_minia's pad for good.
        arena_.jumpPad(body, true);
        if (body.feet.y < arena_.killY() || arena_.inLethalZone(body.feet) ||  // a pit's floor
            arena_.nav().stranded(playerStrand_, body.feet, body.grounded || body.waterLevel >= 2, dt)) {
            playerStrand_ = NavAgent();
            body = MapBody();
            body.feet = playerStart() + Vec3(0, 0.5f, 0);
        }
    }

    const std::vector<MapItems::Item>& items() const override { return arena_.items(); }

    void stepMovers(float dt, const std::vector<MapBody*>& bodies) const override {
        std::vector<MapArena::MoverBody> mb;
        for (size_t i = 0; i < bodies.size(); i++) mb.push_back({bodies[i], i == 0});
        arena_.updateMovers(dt, mb);
    }

private:
    mutable MapArena arena_;  // mutable: doors and lifts move during a run
    std::string name_;
    mutable NavAgent playerStrand_;  // stranded clock for walkPlayer
};

}  // namespace

std::unique_ptr<SimMap> loadSimMap(const std::string& name, std::string& error) {
    auto m = std::make_unique<MapArenaSim>();
    if (!m->init(name, error)) return nullptr;
    return m;
}
