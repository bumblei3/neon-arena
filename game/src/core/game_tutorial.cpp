// game_tutorial.cpp - the tutorial in the arena (steps: ui/tutorial.h)
#include "core/game.h"
#include "ai/bot_spawn_helpers.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <algorithm>

void Game::startTutorial() {
    unloadMap();   // the tutorial runs on the flat arena; chosenMap is kept
    resetGame();
    loadout = Loadout::ARENA;
    adsHeld = false;
    currentWeapon = WeaponType::RAILGUN;
    ghostEnergy = 0.0f;
    bots.clear();
    waveComplete = false;
    tutorialActive = true;
    tutorial = Tutorial::State();
    tutPrevYaw = player.yaw;
    tutPrevPitch = player.pitch;
    tutPrevPos = player.pos;
    tutPrevHealth = player.health;
    state = GameState::PLAYING;
    SDL_SetWindowRelativeMouseMode(window_, true);
    printf("Tutorial: started\n");
}

void Game::tutorialSkipTo(int stepNumber) {
    if (!tutorialActive) return;
    int i = stepNumber - 1;
    if (i < 0) i = 0;
    if (i > (int)Tutorial::Step::Done) i = (int)Tutorial::Step::Done;
    Tutorial::Frame f;
    f.railKills = railKillsTotal;
    f.lightningKills = lightningKillsTotal;
    f.kills = kills;
    f.specialsUsed = specialsUsed;
    spawnTutorialBot(tutorial.skipTo((Tutorial::Step)i, f));
}

Tutorial::Keys Game::tutorialKeys() const {
    auto name = [&](int b) {
        const char* n = SDL_GetScancodeName(binds[b]);
        return std::string(n && *n ? n : "?");
    };
    Tutorial::Keys k;
    k.pad = padHints;
    k.move = name(BIND_MOVE_FWD) + " " + name(BIND_MOVE_LEFT) + " " + name(BIND_MOVE_BACK) + " " +
             name(BIND_MOVE_RIGHT);
    k.weapon1 = name(BIND_WEAPON_1);
    k.weapon2 = name(BIND_WEAPON_2);
    k.blast = name(BIND_BLAST);
    k.slow = name(BIND_SLOW);
    k.shield = name(BIND_SHIELD);
    if (padHints) {
        k.move = tr("THE LEFT STICK", "DEM LINKEN STICK");
        k.jump = padLabel(PadCombat::JUMP);
        k.fire = padLabel(PadCombat::FIRE);
        k.leave = PadCombat::leavesWithY(padBinds) ? "Y" : "BACK";
        k.weapon1 = k.weapon2 = PadCombat::weaponLabel(padBinds, german);
        k.blast = padLabel(PadCombat::SPECIAL1);
        k.slow = padLabel(PadCombat::SPECIAL2);
        k.shield = padLabel(PadCombat::SPECIAL3);
    }
    return k;
}

void Game::updateTutorial(float dt) {
    // No death in the tutorial: the attacker can hurt, not end the run.
    if (player.health < 25.0f) player.health = 25.0f;

    Tutorial::Frame f;
    f.lookDelta = fabsf(player.yaw - tutPrevYaw) + fabsf(player.pitch - tutPrevPitch);
    const float mx = player.pos.x - tutPrevPos.x, mz = player.pos.z - tutPrevPos.z;
    f.moveDelta = sqrtf(mx * mx + mz * mz);
    f.airborne = !playerGrounded;
    f.railKills = railKillsTotal;
    f.lightningKills = lightningKillsTotal;
    f.kills = kills;
    for (const auto& b : bots) if (b.alive) { f.botsAlive = true; break; }
    f.tookHit = player.health < tutPrevHealth - 0.01f;
    f.specialsUsed = specialsUsed;

    const Tutorial::Step before = tutorial.step;
    const bool wasCleared = tutorial.cleared > 0.0f;
    spawnTutorialBot(tutorial.update(f, dt));
    if (tutorial.step != before && !tutorial.done())  // Done is "complete", not step 8/7
        printf("Tutorial: step %d/%d\n", tutorial.number(), Tutorial::STEP_COUNT);
    if (!wasCleared && tutorial.cleared > 0.0f && g_audio) g_audio->playPowerUp();  // step done
    if (tutorial.done() && before != Tutorial::Step::Done) printf("Tutorial: complete\n");

    tutPrevYaw = player.yaw;
    tutPrevPitch = player.pitch;
    tutPrevPos = player.pos;
    tutPrevHealth = player.health;
}

void Game::spawnTutorialBot(Tutorial::Action action) {
    if (action == Tutorial::Action::None) return;
    // Forward on the ground (forward = (sin yaw, -cos yaw)).
    const float fx = sinf(player.yaw), fz = -cosf(player.yaw);
    float dist = 14.0f;
    bool standing = true;
    if (action == Tutorial::Action::SpawnLightningTarget) dist = 6.0f;
    if (action == Tutorial::Action::SpawnAttackerBehind) { dist = -7.0f; standing = false; }
    Entity bot;
    const float lim = arenaSize * 0.9f;
    bot.pos = Vec3(fmaxf(-lim, fminf(lim, player.pos.x + fx * dist)), 0.5f,
                   fmaxf(-lim, fminf(lim, player.pos.z + fz * dist)));
    bot.yaw = 0;
    bot.pitch = 0;
    bot.alive = true;
    bot.type = 1;
    bot.botType = 0;  // melee
    float health, speed;
    getBalancedBotStats(1, 0, health, speed);
    bot.health = health;
    bot.moveSpeed = standing ? 0.0f : speed;  // targets stand still
    initBotAI(bot);
    bots.push_back(bot);
}
