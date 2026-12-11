// sim_map.h - an OpenArena map for the balance sim (--playtest --arena-map).
//
// The flat-arena sim lets the player kite forever on open ground and see
// every bot. On a map, walls block sight and shots, bots come around
// corners along the map's walkable graph, and backing away ends at a wall.
// SimMap is what the sim needs from a map; loadSimMap builds it from an
// OA map the same way the game does (MapArena::initFromData: collision,
// spawns, nav graph), without GL.
#pragma once
#include "core/game_math.h"
#include "world/map_arena.h"
#include <memory>
#include <string>
#include <vector>

class SimMap {
public:
    virtual ~SimMap() = default;
    virtual const std::string& name() const = 0;
    // Player start (feet), as the game picks it (a spawn point).
    virtual Vec3 playerStart() const = 0;
    // Bot `index` of a wave (feet): the spawns farthest from the player.
    virtual Vec3 botStart(const Vec3& playerFeet, int index) const = 0;
    // Nothing solid between the two points (sight, hitscan).
    virtual bool clearLine(const Vec3& a, const Vec3& b) const = 0;
    // A bot walks toward `goal` (feet) for one step along the walkable
    // graph, with collision, as bots.cpp does on a map.
    virtual void walkBot(MapBody& body, NavAgent& nav, const Vec3& goal, float speed,
                         float dt) const = 0;
    // The player walks (dx, dz) this step, with collision.
    virtual void walkPlayer(MapBody& body, float dx, float dz, float dt) const = 0;
    // One frame of the map's doors and lifts (MapArena::updateMovers);
    // bodies[0] is the player, the rest bots. The movers are the run's
    // state, so this is const like the rest of the interface.
    virtual void stepMovers(float /*dt*/, const std::vector<MapBody*>& /*bodies*/) const {}
    // Pickups on the map (map_items.h), all available.
    virtual const std::vector<MapItems::Item>& items() const {
        static const std::vector<MapItems::Item> none;
        return none;
    }
};

// Heights above the feet for sight lines (game units).
constexpr float SIM_PLAYER_EYE = 1.5f;
constexpr float SIM_BOT_CENTER = 1.0f;

// maps/<name>.bsp from the OA pk3s (findOaPk3s). nullptr and `error` set
// when the map is missing or has no usable spawns.
std::unique_ptr<SimMap> loadSimMap(const std::string& name, std::string& error);
