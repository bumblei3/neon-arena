#include <cassert>
#include <cstdio>
#include "../src/coop.h"
#include "../src/game_math.h"

int main() {
    CoopManager::init();
    CoopManager::setCoopActive(true);
    assert(CoopManager::isCoopActive());
    Vec3 eye, center; float fov;
    CoopManager::calculateSharedCamera(eye, center, fov, Vec3(0,0,0), Vec3(10,0,0), 50.0f, 1.33f);
    // eye should be between players
    assert(eye.x > 0 && eye.x < 10);
    printf("[PASS] coop_shared_camera\n");
    auto& r = CoopManager::getRevive();
    assert(!r.playerDown);
    assert(r.reviveDuration > 0);
    printf("[PASS] coop_revive_state\n");
    // Revive timer ticks without a gamepad and must not clear
    // playerDown itself (Game::checkRevive owns completion/heal).
    r.playerDown = true;
    CoopManager::startRevive();
    assert(r.reviving);
    for (int i = 0; i < 60; i++) CoopManager::update(0.1f); // 6s > 5s duration
    assert(r.reviveTimer <= 0.0f);
    assert(r.playerDown);
    assert(r.reviving);
    printf("[PASS] coop_revive_timer_no_early_clear\n");
    CoopManager::cancelRevive();
    assert(!r.reviving && r.reviveTimer == 0.0f);
    assert(r.playerDown); // cancel keeps the player down
    printf("[PASS] coop_revive_cancel\n");
    r.playerDown = false;
    CoopManager::shutdown();
    printf("=== Coop Tests: 4 passed, 0 failed ===\n");
    return 0;
}
