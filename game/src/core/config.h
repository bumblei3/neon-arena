// config.h - Central constants for NeonArena
#pragma once

// --- Display ---
constexpr int DEFAULT_WINDOW_WIDTH = 1280;
constexpr int DEFAULT_WINDOW_HEIGHT = 720;

// --- Input ---
constexpr float MIN_MOUSE_SENSITIVITY = 0.0005f;
constexpr float MAX_MOUSE_SENSITIVITY = 0.005f;
constexpr float MOUSE_SENSITIVITY_STEP = 0.0005f;
constexpr float PAD_LOOK_SPEED = 2.2f;
constexpr float SPRINT_MULTIPLIER = 1.5f; // Shift held
constexpr float JUMP_VELOCITY = 7.5f;
constexpr float PLAYER_GRAVITY = 20.0f;
constexpr float CROUCH_HEIGHT = 1.05f;
constexpr float CROUCH_SPEED_MULT = 0.5f;

// --- Gameplay ---
constexpr float DEFAULT_PLAYER_SPEED = 10.0f;
constexpr float DEFAULT_PLAYER_HEIGHT = 1.7f;
constexpr float DEFAULT_MAX_HEALTH = 100.0f;

// --- Railgun ---
constexpr float RAILGUN_DAMAGE = 50.0f;

// --- Combo System ---
constexpr float COMBO_WINDOW = 3.0f;
constexpr float COMBO_MAX_LEVEL = 5;

// --- Power-Up Drop Rate ---
// DMG BOOST drop: weapon damage x DAMAGE_BOOST_MULT while it runs (it
// only counted down before, 2026-12-10).
constexpr float DAMAGE_BOOST_MULT = 1.5f;
constexpr float DAMAGE_BOOST_DURATION = 10.0f;
inline float damageBoostScale(float boostTimer) { return boostTimer > 0.0f ? DAMAGE_BOOST_MULT : 1.0f; }

// --- Specials ---
// Arena Nuclear Blast: drones die, a boss takes a fixed hit, as from the
// Ghost tac-nuke (GhostRules::NUKE_BOSS_DAMAGE): ~30% of a wave-5 boss,
// ~20% at wave 10. It used to kill bosses too, so a boss wave fell to
// one key press every 30 s.
constexpr float NUCLEAR_BLAST_BOSS_DAMAGE = 400.0f;
inline float nuclearBlastDamageFor(bool isBoss) { return isBoss ? NUCLEAR_BLAST_BOSS_DAMAGE : 1e9f; }
// Time Slow (Arena R): bots run at this fraction of real time for 3 s.
constexpr float TIME_SLOW_FACTOR = 0.35f;

// --- Arena ---
constexpr float ARENA_MAX_SIZE = 60.0f;
