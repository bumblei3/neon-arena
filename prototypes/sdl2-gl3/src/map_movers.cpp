// map_movers.cpp - see map_movers.h
#include "map_movers.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

constexpr float MapCollisionStepQ = 18.0f;  // a stair step (MapCollision::kStepQ)

float keyFloat(const BspData::MoverEntity& e, const char* key, float dflt) {
    if (!e.has(key)) return dflt;
    return (float)atof(e.value(key).c_str());
}

// Q3 G_SetMovedir: "angle" -1 is up, -2 down, anything else a yaw in the
// x/y plane; "angles" (pitch yaw roll) when given instead.
void moveDir(const BspData::MoverEntity& e, float dir[3]) {
    float pitch = 0.0f, yaw = 0.0f;
    if (e.has("angles")) {
        float roll = 0.0f;
        sscanf(e.value("angles").c_str(), "%f %f %f", &pitch, &yaw, &roll);
    } else {
        yaw = keyFloat(e, "angle", 0.0f);
    }
    if (pitch == 0.0f && yaw == -1.0f) { dir[0] = 0; dir[1] = 0; dir[2] = 1; return; }
    if (pitch == 0.0f && yaw == -2.0f) { dir[0] = 0; dir[1] = 0; dir[2] = -1; return; }
    const float p = pitch * 0.017453293f, y = yaw * 0.017453293f;
    dir[0] = std::cos(p) * std::cos(y);
    dir[1] = std::cos(p) * std::sin(y);
    dir[2] = -std::sin(p);
}

// Q3 door/button travel: the model's size along the move axis minus lip.
float travelAlong(const BspData::MoverEntity& e, const float dir[3], float lip) {
    float d = 0.0f;
    for (int a = 0; a < 3; a++) d += std::fabs(dir[a]) * (e.maxsQ[a] - e.minsQ[a]);
    return std::max(0.0f, d - lip);
}

}  // namespace

void MapMovers::build(const BspData& data) {
    clear();
    std::vector<std::string> teams;  // "team" key per mover
    for (const auto& e : data.moverEntities) {
        if (e.classname == "trigger_relay") {
            if (!e.value("targetname").empty() && !e.value("target").empty())
                relays_.push_back({e.value("targetname"), e.value("target")});
            continue;
        }
        if (e.model <= 0) continue;
        float origin[3] = {0, 0, 0};
        if (e.has("origin"))
            sscanf(e.value("origin").c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2]);

        if (e.classname == "trigger_multiple") {
            const int flags = atoi(e.value("spawnflags").c_str());
            if (flags & 3) continue;  // red/blue team only: never in FFA
            if (e.value("target").empty()) continue;
            MapMoverTrigger t;
            t.kind = MapMoverTrigger::MULTI;
            for (int a = 0; a < 3; a++) {
                t.loQ[a] = e.minsQ[a] + origin[a];
                t.hiQ[a] = e.maxsQ[a] + origin[a];
            }
            t.target = e.value("target");
            t.wait = keyFloat(e, "wait", 0.5f);
            triggers_.push_back(t);
            continue;
        }

        MapMover m;
        m.model = e.model;
        for (int a = 0; a < 3; a++) {
            m.baseQ[a] = origin[a];
            m.minsQ[a] = e.minsQ[a];
            m.maxsQ[a] = e.maxsQ[a];
        }
        m.targetname = e.value("targetname");
        m.target = e.value("target");
        const int flags = atoi(e.value("spawnflags").c_str());
        if (e.classname == "func_static") {
            m.kind = MapMover::STATIC;
        } else if (e.classname == "func_plat") {
            m.kind = MapMover::PLAT;
            const float speed = keyFloat(e, "speed", 200.0f);
            const float lip = keyFloat(e, "lip", 8.0f);
            const float height = e.has("height") ? keyFloat(e, "height", 0.0f)
                                                 : (e.maxsQ[2] - e.minsQ[2]) - lip;
            m.pos1Q[2] = -height;  // rests at the bottom, compiled at the top
            m.duration = speed > 0.0f ? std::fabs(height) / speed : 0.0f;
            m.wait = kPlatWait;
        } else if (e.classname == "func_door" || e.classname == "func_button") {
            const bool button = e.classname == "func_button";
            m.kind = button ? MapMover::BUTTON : MapMover::DOOR;
            float speed = keyFloat(e, "speed", 0.0f);
            if (speed == 0.0f) speed = button ? 40.0f : 400.0f;
            float wait = keyFloat(e, "wait", 0.0f);
            if (wait == 0.0f) wait = button ? 1.0f : 2.0f;
            const float lip = keyFloat(e, "lip", button ? 4.0f : 8.0f);
            float dir[3];
            moveDir(e, dir);
            const float dist = travelAlong(e, dir, lip);
            for (int a = 0; a < 3; a++) m.pos2Q[a] = dir[a] * dist;
            if (!button && (flags & 1)) {  // START_OPEN: the ends swap
                for (int a = 0; a < 3; a++) std::swap(m.pos1Q[a], m.pos2Q[a]);
            }
            m.crusher = !button && (flags & 4);
            m.duration = std::fabs(speed) > 0.0f ? dist / std::fabs(speed) : 0.0f;
            m.wait = std::max(0.0f, wait);
            m.shootable = keyFloat(e, "health", 0.0f) != 0.0f;
        } else {
            continue;
        }
        m.teamMaster = (int)movers_.size();
        teams.push_back(m.kind == MapMover::DOOR ? e.value("team") : std::string());
        movers_.push_back(m);
    }

    // Teams (G_FindTeams): the first door of a team is its master; the
    // team shares the master's targetname and shootability.
    for (size_t i = 0; i < movers_.size(); i++) {
        if (teams[i].empty()) continue;
        for (size_t j = 0; j < i; j++) {
            if (teams[j] == teams[i]) { movers_[i].teamMaster = movers_[j].teamMaster; break; }
        }
    }
    for (size_t i = 0; i < movers_.size(); i++) {
        MapMover& m = movers_[i];
        MapMover& master = movers_[(size_t)m.teamMaster];
        if (master.targetname.empty() && !m.targetname.empty()) master.targetname = m.targetname;
        if (m.shootable) master.shootable = true;
    }
    for (size_t i = 0; i < movers_.size(); i++) {
        MapMover& m = movers_[i];
        if (m.teamMaster != (int)i) {
            m.targetname.clear();  // uses go to the master
            continue;
        }
        if (m.kind == MapMover::PLAT) {
            // Q3 SpawnPlatTrigger: the plat's top at rest, 33 u in from the
            // sides (at least 1 u wide), up to 8 u above it.
            if (!m.targetname.empty()) continue;  // only used by targets
            MapMoverTrigger t;
            t.kind = MapMoverTrigger::PLAT;
            t.mover = (int)i;
            float o[3];
            m.offsetAtQ(0.0f, o);
            for (int a = 0; a < 2; a++) {
                t.loQ[a] = o[a] + m.minsQ[a] + 33.0f;
                t.hiQ[a] = o[a] + m.maxsQ[a] - 33.0f;
                if (t.hiQ[a] <= t.loQ[a]) {
                    t.loQ[a] = o[a] + (m.minsQ[a] + m.maxsQ[a]) * 0.5f;
                    t.hiQ[a] = t.loQ[a] + 1.0f;
                }
            }
            t.loQ[2] = o[2] + m.minsQ[2];
            t.hiQ[2] = o[2] + m.maxsQ[2] + 8.0f;
            m.lift = true;
            m.liftTrigger = (int)triggers_.size();
            triggers_.push_back(t);
        } else if (m.kind == MapMover::DOOR && m.targetname.empty() && !m.shootable) {
            // Q3 Think_SpawnNewDoorTrigger: the team's bounds at rest,
            // grown on the thinnest axis.
            MapMoverTrigger t;
            t.kind = MapMoverTrigger::DOOR;
            t.mover = (int)i;
            for (int a = 0; a < 3; a++) { t.loQ[a] = 1e9f; t.hiQ[a] = -1e9f; }
            for (size_t j = 0; j < movers_.size(); j++) {
                if (movers_[j].teamMaster != (int)i) continue;
                float lo[3], hi[3];
                movers_[j].boundsQ(lo, hi);
                for (int a = 0; a < 3; a++) {
                    t.loQ[a] = std::min(t.loQ[a], lo[a]);
                    t.hiQ[a] = std::max(t.hiQ[a], hi[a]);
                }
                movers_[j].autoOpen = true;
            }
            int best = 0;
            for (int a = 1; a < 3; a++)
                if (t.hiQ[a] - t.loQ[a] < t.hiQ[best] - t.loQ[best]) best = a;
            t.loQ[best] -= kDoorTriggerGrowQ;
            t.hiQ[best] += kDoorTriggerGrowQ;
            triggers_.push_back(t);
        }
    }

    // A door worked by a trigger_multiple right at it (directly or through
    // relays) opens for anyone walking up, bots included: it counts as
    // opening by itself too. One that moves up with the trigger on its
    // top is a lift instead.
    for (size_t ti = 0; ti < triggers_.size(); ti++) {
        const MapMoverTrigger& t = triggers_[ti];
        if (t.kind != MapMoverTrigger::MULTI) continue;
        std::vector<std::string> names{t.target};
        for (size_t k = 0; k < names.size() && k < 16; k++)
            for (const auto& r : relays_)
                if (r.targetname == names[k]) names.push_back(r.target);
        for (size_t i = 0; i < movers_.size(); i++) {
            MapMover& m = movers_[i];
            if (m.kind != MapMover::DOOR || m.teamMaster != (int)i) continue;
            if (std::find(names.begin(), names.end(), m.targetname) == names.end()) continue;
            for (size_t j = 0; j < movers_.size(); j++) {
                if (movers_[j].teamMaster != (int)i) continue;
                float lo[3], hi[3];
                movers_[j].boundsQ(lo, hi);
                bool near = true;
                for (int a = 0; a < 3; a++)
                    near = near && lo[a] - kTriggerNearQ <= t.hiQ[a] && hi[a] + kTriggerNearQ >= t.loQ[a];
                if (!near) continue;
                const float rise = m.pos2Q[2] - m.pos1Q[2];
                const float run = std::hypot(m.pos2Q[0] - m.pos1Q[0], m.pos2Q[1] - m.pos1Q[1]);
                const bool onTop = t.loQ[2] <= hi[2] + 8.0f && t.hiQ[2] >= hi[2] - 8.0f &&
                                   t.loQ[0] < hi[0] && t.hiQ[0] > lo[0] &&
                                   t.loQ[1] < hi[1] && t.hiQ[1] > lo[1];
                if (rise > MapCollisionStepQ && rise > run && onTop) {
                    m.lift = true;
                    m.liftTrigger = (int)ti;
                } else {
                    for (auto& o : movers_)
                        if (o.teamMaster == (int)i) o.autoOpen = o.openOnTouch = true;
                }
                break;
            }
        }
    }
}

int MapMovers::moverOfModel(int model) const {
    for (size_t i = 0; i < movers_.size(); i++)
        if (movers_[i].model == model) return (int)i;
    return -1;
}

void MapMovers::setTeamState(int master, MapMover::State s) {
    for (auto& m : movers_) {
        if (m.teamMaster != master) continue;
        m.state = s;
        if (s == MapMover::POS2) m.waitT = m.wait;
    }
}

void MapMovers::use(int i) {
    if (i < 0 || (size_t)i >= movers_.size()) return;
    const int master = movers_[(size_t)i].teamMaster;
    const MapMover& m = movers_[(size_t)master];
    if (m.kind == MapMover::STATIC) return;
    switch (m.state) {
        case MapMover::POS1: setTeamState(master, MapMover::MOVING_1TO2); break;
        case MapMover::POS2: setTeamState(master, MapMover::POS2); break;  // wait again
        case MapMover::MOVING_2TO1: setTeamState(master, MapMover::MOVING_1TO2); break;
        case MapMover::MOVING_1TO2: setTeamState(master, MapMover::MOVING_2TO1); break;
    }
}

void MapMovers::fireTargets(const std::string& target, int depth) {
    if (target.empty() || depth > 8) return;
    std::vector<int> used;
    for (size_t i = 0; i < movers_.size(); i++) {
        if (movers_[i].targetname != target) continue;
        const int master = movers_[i].teamMaster;
        if (std::find(used.begin(), used.end(), master) != used.end()) continue;
        used.push_back(master);
        use((int)i);
    }
    for (const auto& r : relays_)
        if (r.targetname == target) fireTargets(r.target, depth + 1);
}

void MapMovers::shoot(int i) {
    if (i < 0 || (size_t)i >= movers_.size()) return;
    const MapMover& master = movers_[(size_t)movers_[(size_t)i].teamMaster];
    if (master.shootable && master.state == MapMover::POS1) use(i);
}

void MapMovers::tickClocks(float dt) {
    for (auto& m : movers_) {
        if (m.holdT > 0.0f) m.holdT -= dt;
        if (m.kind == MapMover::STATIC || m.state != MapMover::POS2) continue;
        m.waitT -= dt;
        if (m.waitT <= 0.0f) m.state = MapMover::MOVING_2TO1;
    }
    for (auto& t : triggers_)
        if (t.coolT > 0.0f) t.coolT -= dt;
}

float MapMovers::nextFrac(int i, float dt, bool* arrives) const {
    const MapMover& m = movers_[(size_t)i];
    if (arrives) *arrives = false;
    if (m.state != MapMover::MOVING_1TO2 && m.state != MapMover::MOVING_2TO1) return m.frac;
    const float rate = m.duration > 1e-4f ? dt / m.duration : 1.0f;
    float f = m.frac + (m.state == MapMover::MOVING_1TO2 ? rate : -rate);
    if (f >= 1.0f || f <= 0.0f) {
        f = std::clamp(f, 0.0f, 1.0f);
        if (arrives) *arrives = true;
    }
    return f;
}

void MapMovers::arrive(int i) {
    MapMover& m = movers_[(size_t)i];
    if (m.state == MapMover::MOVING_1TO2) {
        m.frac = 1.0f;
        m.state = MapMover::POS2;
        m.waitT = std::max(m.wait, m.holdT);
        fireTargets(m.target);
    } else if (m.state == MapMover::MOVING_2TO1) {
        m.frac = 0.0f;
        m.state = MapMover::POS1;
    }
}

void MapMovers::blocked(int i) {
    if (movers_[(size_t)i].crusher) return;  // holds until the way is clear
    use(i);
}
