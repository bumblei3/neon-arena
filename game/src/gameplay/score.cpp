// score.cpp - Score system implementation
#include "ui/hud_space.h"
#include "gameplay/score.h"
#include "core/user_paths.h"
#include <algorithm>
#include <cstdio>

void updateScore(float dt, Game& game) {
    // Decay multiplier over time
    if (game.scoreMultiplier > 1) {
        game.multiplierTimer -= dt;
        if (game.multiplierTimer <= 0.0f) {
            game.scoreMultiplier = 1;
            game.comboCount = 0;
        }
    }
    // Decay damage boost
    if (game.damageBoostTimer > 0.0f) {
        game.damageBoostTimer -= dt;
    }
}

void addScore(Game& game, int points) {
    // Increase combo
    game.comboCount++;
    game.multiplierTimer = game.multiplierDecay;
    if (game.comboCount >= 10) {
        game.scoreMultiplier = 5;
    } else if (game.comboCount >= 5) {
        game.scoreMultiplier = 3;
    } else if (game.comboCount >= 3) {
        game.scoreMultiplier = 2;
    }
    // scoreMultiplierFloat: Risky Multiplier overclock (1.0 without it)
    game.score += (int)(points * ModifierPointsScale(game.modifierState) * game.scoreMultiplier *
                        game.scoreMultiplierFloat * Stakes::scoreScale(game.stakesWave) * Missions::scoreScale(game.missions) *
                        game.dailyScoreScale());
    raiseHighScore(game);
}

// Tutorial and daily points do not count.
void raiseHighScore(Game& game) {
    if (game.score > game.highScore && !game.tutorialActive && !game.dailyKey) game.highScore = game.score;
}

void saveHighScore(Game& game) {
    FILE* f = fopen(UserPaths::file("highscore.dat").c_str(), "w");
    if (f) {
        fprintf(f, "%d", game.highScore);
        fclose(f);
    }
}

void loadHighScore(Game& game) {
    FILE* f = fopen(UserPaths::file("highscore.dat").c_str(), "r");
    if (f) {
        if (fscanf(f, "%d", &game.highScore) != 1) {
            game.highScore = 0;
        }
        fclose(f);
    }
}

// ──────────────────────────────────────────────────────────
// Kill feed
// ──────────────────────────────────────────────────────────

void addKillFeed(Game& game, const std::string& text, Vec3 color) {
    KillFeedEntry entry;
    entry.text = text;
    entry.color = color;
    entry.life = 3.0f;
    game.killFeed.push_back(entry);
    // Max 5 entries
    if (game.killFeed.size() > 5) {
        game.killFeed.erase(game.killFeed.begin());
    }
}

void updateKillFeed(float dt, Game& game) {
    for (auto& entry : game.killFeed) {
        entry.life -= dt;
    }
    game.killFeed.erase(
        std::remove_if(game.killFeed.begin(), game.killFeed.end(),
            [](const KillFeedEntry& e) { return e.life <= 0.0f; }),
        game.killFeed.end());
}

void renderKillFeed(Game& game) {
    float x = -0.95f;
    // Ghost: below the energy bar (they were drawn on top of each other).
    float y = game.loadout == Loadout::GHOST ? (game.largeHud ? 0.22f : 0.36f) : 0.5f;
    for (const auto& entry : game.killFeed) {
        float alpha = entry.life / 3.0f;
        Vec3 color = entry.color * alpha;
        game.menuText_.drawText(entry.text, x, y, 0.7f, color);
        y -= 0.06f;
    }
}

// ──────────────────────────────────────────────────────────
// Damage numbers
// ──────────────────────────────────────────────────────────

void hurtBot(Game& game, Entity& bot, float damage) {
    const float shown = DamageNumbers::taken(damage, bot.health);
    bot.health -= damage;
    // Beside the head, so it does not cover the target.
    const Vec3 at = game.botHitCenter(bot) + Vec3(0, game.botHitHalfHeight(bot) + 0.3f, 0);
    DamageNumbers::add(game.damageNumbers, game.damageNumberId, bot.damageNumber, at, shown, bot.health <= 0.0f);
    // PERMAFROST: a hit freezes the bot for a moment. A longer stun stays.
    if (game.currentFusion == WaveFusion::PERMAFROST && bot.botType != 4 && bot.health > 0.0f && bot.freezePause <= 0.0f &&
        bot.aiState.state != BotAI::State::STUNNED) {
        BotAI::setState(bot.aiState, BotAI::State::STUNNED);
        bot.aiState.stunDuration = PERMAFROST_FREEZE;
        bot.aiState.stateTimer = 0.0f;
        bot.freezePause = PERMAFROST_PAUSE;
        spawnExplosion(game, game.botHitCenter(bot), Vec3(0.6f, 0.9f, 1.0f), 12);
    }
}

void updateDamageNumbers(float dt, Game& game) { DamageNumbers::update(game.damageNumbers, dt); }

void renderDamageNumbers(Game& game) {
    const Mat4 hud = hudOrtho();
    for (const DamageNumbers::Number& n : game.damageNumbers) {
        float x, y;
        if (!DamageNumbers::onScreen(game.worldView, game.worldProjection, n.pos, x, y)) continue;
        const std::string text = DamageNumbers::text(n.amount);
        const float scale = n.kill ? 0.9f : 0.7f;
        const Vec3 color = (n.kill ? Vec3(1.0f, 0.35f, 0.15f) : Vec3(1.0f, 0.9f, 0.5f)) * DamageNumbers::strength(n.age);
        game.menuText_.drawText(text, (x - hud(0, 3)) / hud(0, 0) + 0.02f, (y - hud(1, 3)) / hud(1, 1), scale, color);
    }
}
