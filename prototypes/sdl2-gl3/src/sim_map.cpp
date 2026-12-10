// sim_map.cpp - OA map for the balance sim (see sim_map.h).
#include "sim_map.h"
#include "config.h"
#include "md3.h"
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
    void walkBot(MapBody& body, NavAgent& nav, const Vec3& goal, float speed,
                 float dt) const override {
        const MapCollision& col = arena_.collision();
        float tx = goal.x - body.feet.x, tz = goal.z - body.feet.z;
        float dist = std::sqrt(tx * tx + tz * tz);
        Vec3 steer = arena_.nav().steer(col, nav, body.feet, goal, dist > 0.5f, dt);
        float sx = steer.x - body.feet.x, sz = steer.z - body.feet.z;
        float sdist = std::sqrt(sx * sx + sz * sz);
        float stepX = 0.0f, stepZ = 0.0f;
        if (dist > 0.5f && sdist > 1e-4f) {
            float s = dist < 2.0f ? speed * 0.5f : speed;
            stepX = sx / sdist * s * dt;
            stepZ = sz / sdist * s * dt;
        }
        const bool flying = body.launched;  // as bots.cpp: no steering in a pad flight
        if (flying) stepX = stepZ = 0.0f;
        col.move(body, stepX, stepZ, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        if (arena_.teleport(body)) nav = NavAgent();  // as bots.cpp: re-plan from the exit
        if (arena_.jumpPad(body) || (flying && !body.launched)) nav = NavAgent();
        if (body.feet.y < arena_.killY() ||
            arena_.nav().stranded(nav, body.feet, body.grounded, dt)) {  // as bots.cpp
            body = MapBody();
            body.feet = arena_.botSpawn(goal, std::rand() % 8) + Vec3(0, 0.5f, 0);
            nav = NavAgent();
        }
    }

    // The sim's player is put back at a spawn after falling out or into a
    // pit off the graph, like a bot, so a run cannot hang there.
    void walkPlayer(MapBody& body, float dx, float dz, float dt) const override {
        arena_.collision().move(body, dx, dz, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        arena_.teleport(body);
        arena_.jumpPad(body);
        if (body.feet.y < arena_.killY() ||
            arena_.nav().stranded(playerStrand_, body.feet, body.grounded, dt)) {
            playerStrand_ = NavAgent();
            body = MapBody();
            body.feet = playerStart() + Vec3(0, 0.5f, 0);
        }
    }

    const std::vector<MapItems::Item>& items() const override { return arena_.items(); }

private:
    MapArena arena_;
    std::string name_;
    mutable NavAgent playerStrand_;  // stranded clock for walkPlayer
};

}  // namespace

std::unique_ptr<SimMap> loadSimMap(const std::string& name, std::string& error) {
    auto m = std::make_unique<MapArenaSim>();
    if (!m->init(name, error)) return nullptr;
    return m;
}
