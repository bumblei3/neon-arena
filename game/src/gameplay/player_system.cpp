// player_system.cpp - Player movement and shooting implementation
// Extracted from Game::updatePlayer and Game::handleMouse in game.cpp.
// State stays on Game (player, keys, mouseX/Y, shootRequested, ...) —
// hud.cpp, savegame and the weapons free functions read those fields.
#include "gameplay/player_system.h"
#include "core/game.h"
#include "core/config.h"
#include "gameplay/weapons.h"
#include "input/gamepad.h"
#include "core/game_math.h"
#include "gameplay/specials.h"
#include <cmath>

void PlayerSystem::update(Game& game, float dt) {
    // A railgun scope (Arena) goes down with the railgun, so a toggled one
    // is not up again when the railgun comes back.
    if (game.loadout != Loadout::GHOST && game.currentWeapon != WeaponType::RAILGUN) game.adsHeld = false;
    // Mouse look (was Game::handleMouse). mouseX/Y hold the whole frame's
    // motion now, so a fast flick easily passes 80 counts; only drop
    // absurd spikes (pointer warp when relative mode toggles).
    const float kMouseSpike = 1000.0f;
    if (fabsf(game.mouseX) > kMouseSpike) game.mouseX = 0.0f;
    if (fabsf(game.mouseY) > kMouseSpike) game.mouseY = 0.0f;
    if (game.mouseX != 0 || game.mouseY != 0) {
        applyLook(game.player.yaw, game.player.pitch, game.mouseX, game.mouseY,
                  game.mouseSensitivity, game.invertY);
    }
    game.mouseX = 0;
    game.mouseY = 0;

    // Aim assist for gamepad: nudge toward nearest alive bot within view
    if (GamepadInput::get().connected) {
        const float ASSIST = 0.04f;
        const float MAX_ANGLE = 0.35f;
        float best = MAX_ANGLE;
        Vec3 target(0,0,0);
        bool found = false;
        for (auto& b : game.bots) {
            if (!b.alive) continue;
            float dx = b.pos.x - game.player.pos.x;
            float dz = b.pos.z - game.player.pos.z;
            float dist = sqrtf(dx*dx + dz*dz);
            if (dist < 0.1f) continue;
            float targetYaw = atan2f(dx, -dz);
            float diff = targetYaw - game.player.yaw;
            while (diff > 3.14159f) diff -= 6.28318f;
            while (diff < -3.14159f) diff += 6.28318f;
            if (fabsf(diff) < best) {
                best = fabsf(diff);
                target = b.pos;
                found = true;
            }
        }
        if (found) {
            float dx = target.x - game.player.pos.x;
            float dz = target.z - game.player.pos.z;
            float dy = target.y - game.player.pos.y;
            float dist = sqrtf(dx*dx + dz*dz);
            float targetYaw = atan2f(dx, -dz);
            float targetPitch = -atan2f(dy, dist);  // pitch > 0 looks down
            float yawDiff = targetYaw - game.player.yaw;
            while (yawDiff > 3.14159f) yawDiff -= 6.28318f;
            while (yawDiff < -3.14159f) yawDiff += 6.28318f;
            // ASSIST is the pull per 60 Hz frame; scale it by dt so the
            // assist feels the same at any frame rate.
            const float k = 1.0f - powf(1.0f - ASSIST, dt * 60.0f);
            game.player.yaw += yawDiff * k;
            game.player.pitch += (targetPitch - game.player.pitch) * k;
            game.player.pitch = fmaxf(-1.2f, fminf(1.2f, game.player.pitch));
        }
    }

    // WASD is relative to the view: W along the facing, D along its
    // right vector (same basis as the camera's lookAt and the pad below).
    // It used to add the keys straight onto world X/Z, so W always ran
    // toward -Z no matter where the player looked.
    float inFwd = 0, inRight = 0;
    if (game.keys[game.binds[Game::BIND_MOVE_FWD]] || game.keys[SDL_SCANCODE_UP]) inFwd += 1;
    if (game.keys[game.binds[Game::BIND_MOVE_BACK]] || game.keys[SDL_SCANCODE_DOWN]) inFwd -= 1;
    if (game.keys[game.binds[Game::BIND_MOVE_LEFT]] || game.keys[SDL_SCANCODE_LEFT]) inRight -= 1;
    if (game.keys[game.binds[Game::BIND_MOVE_RIGHT]] || game.keys[SDL_SCANCODE_RIGHT]) inRight += 1;
    float moveX = 0, moveZ = 0;
    viewRelativeMove(game.player.yaw, inFwd, inRight, moveX, moveZ);

    // Pad: left stick moves with the facing, right stick looks.
    {
        GamepadInput::update();
        const GamepadInput::State& pad = GamepadInput::get();
        if (pad.connected) {
            // stick up is negative Y, i.e. forward
            float padX = 0, padZ = 0;
            viewRelativeMove(game.player.yaw, -pad.leftStickY, pad.leftStickX, padX, padZ);
            moveX += padX;
            moveZ += padZ;
            game.player.yaw += pad.rightStickX * PAD_LOOK_SPEED * game.padLookScale * dt;
            game.player.pitch += pad.rightStickY * PAD_LOOK_SPEED * game.padLookScale * dt * (game.invertY ? -1.0f : 1.0f);
            game.player.pitch = fmaxf(-1.2f, fminf(1.2f, game.player.pitch));
        }
    }

    float speedMult = ModifierSpeedScale(game.modifierState) * FusionPlayerSpeedScale(game.currentFusion) *
                      FusionTimeSpeedScale(game.currentFusion, game.fusionTime);
    if (game.cloakTimer > 0.0f) speedMult *= game.cloakSpeedBoost;
    if (game.echoSystem && game.echoSystem->isBoostActive())  // touched the echo
        speedMult *= game.echoSystem->getBoostMultiplier();
    game.padHeld.stick(GamepadInput::get().leftStickX, GamepadInput::get().leftStickY);
    if (game.keys[SDL_SCANCODE_LSHIFT] || game.keys[SDL_SCANCODE_RSHIFT] || game.padHeld.sprint)
        speedMult *= SPRINT_MULTIPLIER;
    // Crouch (Ctrl/C hold): lower eye height, half speed. No hitbox
    // benefit yet — bot attacks are distance-based, not height-based.
    bool crouchHeld = game.keys[SDL_SCANCODE_LCTRL] || game.keys[SDL_SCANCODE_RCTRL] ||
                      game.keys[SDL_SCANCODE_C] || game.padHeld.crouch;
    if (crouchHeld) speedMult *= CROUCH_SPEED_MULT;

    // Low Gravity; a jump pad's flight keeps the gravity it was aimed with.
    const float gravity = PLAYER_GRAVITY *
        (game.mapArena && game.playerBody.launched ? 1.0f : ModifierGravityScale(game.modifierState));

    if (game.mapArena) {
        // Map mode: the BSP decides walls, floors, stairs and falls.
        // External nudges to player.pos (knockback etc.) are folded into
        // the move so they cannot push the player through a wall.
        float dx = game.player.pos.x - game.playerBody.feet.x;
        float dz = game.player.pos.z - game.playerBody.feet.z;
        // Swimming (waist deep or more): half speed, as Q3.
        const float swim = game.playerBody.waterLevel >= 2 ? MapCollision::kSwimScale : 1.0f;
        if (moveX != 0 || moveZ != 0) {
            Vec3 moveDir = Vec3(moveX, 0, moveZ).normalized();
            float speed = game.playerSpeed * speedMult * swim;
            // A jump pad's flight is aimed at its ledge; speed upgrades
            // steered it past that, so they do not count in the air there.
            if (game.playerBody.launched) speed = fminf(speed, DEFAULT_PLAYER_SPEED * SPRINT_MULTIPLIER);
            dx += moveDir.x * speed * dt;
            dz += moveDir.z * speed * dt;
        }
        bool jump = game.keys[SDL_SCANCODE_SPACE] && !game.showUpgradeMenu;
        game.playerBody.swimUp = jump;  // in a liquid: jump swims up, else it sinks
        // Walking (however fast) does not go over the edge of a pit; a jump does.
        const bool wasGrounded = game.playerBody.grounded;
        if (!(jump && wasGrounded)) game.mapArena->guardEdge(game.playerBody, dx, dz, game.steppedOff);
        game.mapArena->collision().move(game.playerBody, dx, dz, dt, jump,
                                        JUMP_VELOCITY, gravity);
        if (game.playerBody.grounded || game.playerBody.launched) game.steppedOff = false;
        else if (wasGrounded) game.steppedOff = !jump;
        if (game.playerBody.feet.y < game.mapArena->killY()) game.returnFromPit();
        float exitYaw = 0.0f;
        if (game.mapArena->teleport(game.playerBody, &exitYaw)) {
            game.player.yaw = exitYaw;  // face the way the exit points, as in Q3
            game.player.pos.y = game.playerBody.feet.y + game.playerHeight;  // no eye easing
        }
        // In a hole as wide as the player and too deep to jump out of.
        if (game.mapArena->unwedge(game.playerBody, moveX != 0 || moveZ != 0 || jump, dt)) {
            game.player.pos.x = game.playerBody.feet.x;
            game.player.pos.z = game.playerBody.feet.z;
            printf("Map: helped out of a hole\n");
        }
        game.mapArena->jumpPad(game.playerBody);  // launch; the flight runs in move()
        // trigger_hurt: a pit's death floor puts the player back on the last
        // safe ground for kFallPenalty (Q3 kills; there was no way out of the pit);
        // a trap hurts every 100 ms, or once a second if slow, as Q3.
        const int hz = game.mapArena->hurtZoneAt(game.playerBody.feet);
        if (hz >= 0 && game.mapArena->hurtZones()[(size_t)hz].lethal()) {
            game.returnFromPit();
            game.hurtZoneT = 0.0f;
            addKillFeed(game, game.tr("FELL", "ABGESTÜRZT"), Vec3(1.0f, 0.4f, 0.2f));
            printf("Map: fell into a pit, back on safe ground (-%.0f HP)\n", MapArena::kFallPenalty);
            notifyPlayerHit(game, MapArena::kFallPenalty, nullptr, DeathCause::HitCause::Fall);
        } else if (hz >= 0) {
            game.hurtZoneT -= dt;
            if (game.hurtZoneT <= 0.0f) {
                const MapHurtZone& z = game.mapArena->hurtZones()[(size_t)hz];
                notifyPlayerHit(game, (float)z.dmg, nullptr, DeathCause::HitCause::Hazard);
                game.hurtZoneT = z.slow ? 1.0f : 0.1f;
            }
        } else {
            game.hurtZoneT = 0.0f;
        }
        game.safeFeetT -= dt;
        if (game.safeFeetT <= 0.0f && game.playerBody.grounded) {
            game.safeFeetT = 0.25f;  // found or not: the look is not free
            if (game.mapArena->safeGround(game.playerBody)) {
                game.safeFeet = game.playerBody.feet;
                game.haveSafeFeet = true;
            }
        }
        // Lava and slime hurt once a second while in them (Q3: 30 / 10
        // per water level).
        const int liq = game.playerBody.liquid;
        if (liq == MapCollision::kLava || liq == MapCollision::kSlime) {
            game.liquidHurtT -= dt;
            if (game.liquidHurtT <= 0.0f) {
                const bool lava = liq == MapCollision::kLava;
                notifyPlayerHit(game, (lava ? 30.0f : 10.0f) * (float)game.playerBody.waterLevel, nullptr,
                                lava ? DeathCause::HitCause::Lava : DeathCause::HitCause::Slime);
                game.liquidHurtT = 1.0f;
            }
        } else {
            game.liquidHurtT = 0.0f;
        }
        // Air and drowning, splashes (underwater.h).
        const Underwater::Events uw = Underwater::update(game.underwater, game.playerBody.waterLevel, dt);
        if (uw.damage > 0.0f) notifyPlayerHit(game, uw.damage, nullptr, DeathCause::HitCause::Drown);
        if (g_audio) {
            if (uw.touch || uw.leave) g_audio->playSFX("splash");
            if (uw.under) g_audio->playSFX("underwater");
            if (uw.gasp) g_audio->playSFX("gasp");
        }
        const MapBody& b = game.playerBody;
        float targetY = b.feet.y + (crouchHeld ? CROUCH_HEIGHT : game.playerHeight);
        // Ease the eye up a stair step instead of popping; exact otherwise.
        if (b.grounded && targetY > game.player.pos.y && targetY - game.player.pos.y < 0.7f)
            game.player.pos.y += (targetY - game.player.pos.y) * fminf(1.0f, dt * 15.0f);
        else
            game.player.pos.y = targetY;
        game.player.pos.x = b.feet.x;
        game.player.pos.z = b.feet.z;
        game.playerGrounded = b.grounded;
        {
            float eq[3];
            mapGameToQ(game.player.pos, eq);  // the eye, as the camera sees from
            game.eyeLiquid = game.mapArena->collision().liquidAtQ(eq);
        }
        game.playerVy = b.vy;
    } else {
        if (moveX != 0 || moveZ != 0) {
            Vec3 moveDir = Vec3(moveX, 0, moveZ).normalized();
            game.player.pos.x += moveDir.x * game.playerSpeed * dt * speedMult;
            game.player.pos.z += moveDir.z * game.playerSpeed * dt * speedMult;
        }

        // Jump/gravity: SPACE jumps while grounded (next wave is TAB / pad
        // START since the SPACE double binding was removed). Pad EAST maps
        // onto keys[SPACE], so it jumps too.
        auto groundEyeFor = [&]() {
            float eyeBase = crouchHeld ? CROUCH_HEIGHT : game.playerHeight;
            float groundEye = eyeBase;
            float feetY = game.player.pos.y - eyeBase;
            for (const auto& b : game.coverBlocks) {
                if (game.player.pos.x >= b.cx - b.hx && game.player.pos.x <= b.cx + b.hx &&
                    game.player.pos.z >= b.cz - b.hz && game.player.pos.z <= b.cz + b.hz &&
                    feetY >= b.h - 0.25f)
                    groundEye = fmaxf(groundEye, b.h + eyeBase);
            }
            return groundEye;
        };
        if (game.playerGrounded && game.keys[SDL_SCANCODE_SPACE] && !game.showUpgradeMenu) {
            game.playerVy = JUMP_VELOCITY;
            game.playerGrounded = false;
        }
        if (!game.playerGrounded) {
            game.playerVy -= gravity * dt;
            game.player.pos.y += game.playerVy * dt;
            float groundY = groundEyeFor();
            if (game.player.pos.y <= groundY) {
                game.player.pos.y = groundY;
                game.playerVy = 0.0f;
                game.playerGrounded = true;
            }
        } else {
            float groundY = groundEyeFor();
            float blend = dt * 12.0f;
            if (blend > 1.0f) blend = 1.0f;
            game.player.pos.y += (groundY - game.player.pos.y) * blend;
        }

        if (game.player.pos.x < -game.arenaSize) game.player.pos.x = -game.arenaSize;
        if (game.player.pos.x > game.arenaSize) game.player.pos.x = game.arenaSize;
        if (game.player.pos.z < -game.arenaSize) game.player.pos.z = -game.arenaSize;
        if (game.player.pos.z > game.arenaSize) game.player.pos.z = game.arenaSize;
        game.resolveCover(game.player.pos, 0.6f,
                          game.player.pos.y - (crouchHeld ? CROUCH_HEIGHT : game.playerHeight));
    }

    // Footsteps, jump and landing (movement_sounds.h)
    {
        const bool swimming = game.mapArena && game.playerBody.waterLevel >= 2;
        const MovementSounds::Events ev = game.moveSounds.update(
            game.player.pos.x, game.player.pos.z, game.playerGrounded, game.playerVy, swimming);
        if (g_audio) {
            if (ev.jump) g_audio->playSFX("jump");
            if (ev.land) g_audio->playSFX("land");
            if (ev.step) g_audio->playSFX("footstep");
        }
    }

    // Phase Lock (overclock): no shooting while Phase Shift runs.
    const bool canFire = !(game.phaseFireLock > 0.0f && game.phaseShiftTimer > 0.0f);
    if (canFire && game.shootRequested && game.currentWeapon == WeaponType::RAILGUN) {
        fireRailgun(game);
    }
    if (game.holdFire) game.shootRequested = true;
    // Lightning fires on LMB / pad A like every weapon (the help says
    // "LMB fire"); RMB still works as before. It used to be RMB only.
    if (canFire && (game.shootRequested || game.shootLightning) && game.currentWeapon == WeaponType::LIGHTNING_GUN) {
        fireLightning(game);
    }
    if (canFire && game.shootRequested && game.currentWeapon == WeaponType::PLASMA_RIFLE) {
        firePlasma(game);
    }
    if (canFire && game.shootRequested && game.currentWeapon == WeaponType::GHOST_SNIPER && game.loadout == Loadout::GHOST) {
        fireGhost(game);
    }
}
