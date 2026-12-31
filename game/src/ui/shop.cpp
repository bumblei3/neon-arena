// shop.cpp - the wave-clear shop: rows, purchases, overclock offers (rules: ui/shop_rows.h)
#include <cctype>
#include "ui/shop_rows.h"
#include "gameplay/unlocks.h"
#include "gameplay/overclock_text.h"
#include "gameplay/weapon_spec.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "core/game.h"
#include <cstring>

void resetUpgrades(Game& game) {
    game.upgradePoints = 0;
    game.railgunLevel = 1;
    game.lightningLevel = 1;
    // Range follows the level: it used to keep a past run's upgrades.
    game.lightningRange = ArenaWeapons::lightningRange(1);
    game.healthLevel = 1;
    game.speedLevel = 1;
    game.showUpgradeMenu = false;
    game.upgradeSelection = 0;
    // Back to the values of a fresh run: upgrades and overclocks change
    // these, and a second run in one session used to start with the
    // first run's max health, speed, plasma rate, chains and shield.
    game.maxHealth = game.baseMaxHealth();
    game.playerSpeed = DEFAULT_PLAYER_SPEED;
    game.plasmaFireRate = ArenaWeapons::PLASMA_COOLDOWN;
    game.lightningChainCount = ArenaWeapons::LIGHTNING_CHAINS;
    game.shieldMaxCooldown = ArenaWeapons::SHIELD_COOLDOWN;
    game.stakesNext = game.stakesWave = game.stakesBought = 0;
    game.specPath = game.specLevel = 0;
    game.specChoice = 1;
    game.masters = 0;
    game.masterUsed = false;
    game.masterChoice = 1;
    game.dropChoice = -1;
    game.ocOffers[0] = game.ocOffers[1] = -1;
    game.shopStats = ShopStats();  // a new run drops an open shop visit
    game.moveSounds = MovementSounds();  // no footstep from the old position
    game.heartbeatT = 0.0f;
    game.lastHurtSoundTime = -1.0f;
}

void applyUpgrade(Game& game, int selection) {
    if (game.upgradePoints <= 0) return;

    bool bought = false;
    switch (selection) {
        case 0: // Railgun damage; sniper damage in a Ghost run
            if (game.railgunLevel < game.maxUpgradeLevel) {
                game.railgunLevel++;
                game.upgradePoints--;
                bought = true;
            }
            break;
        case 1: // Lightning range (Ghost has no lightning gun)
            if (game.hasLightning() && game.lightningLevel < game.maxUpgradeLevel) {
                game.lightningLevel++;
                game.lightningRange = ArenaWeapons::lightningRange(game.lightningLevel);
                game.upgradePoints--;
                bought = true;
            }
            break;
        case 2: // Max health
            if (game.healthLevel < game.maxUpgradeLevel) {
                game.healthLevel++;
                game.maxHealth += ArenaWeapons::HEALTH_PER_LEVEL;
                game.player.health = game.maxHealth;
                game.upgradePoints--;
                bought = true;
            }
            break;
        case 3: // Move speed
            if (game.speedLevel < game.maxUpgradeLevel) {
                game.speedLevel++;
                game.playerSpeed += ArenaWeapons::SPEED_PER_LEVEL;
                game.upgradePoints--;
                bought = true;
            }
            break;
        case ShopRows::SPEC:  // weapon path
            bought = game.buySpec();
            break;
        case ShopRows::MASTER:  // the masterpiece
            bought = game.buyMaster();
            break;
        case ShopRows::HEAL:  // point sink: full health
            if (ShopRows::healUseful(game.player.health, game.maxHealth) &&
                game.upgradePoints >= ShopRows::SINK_COST) {
                game.player.health = game.maxHealth;
                game.upgradePoints -= ShopRows::SINK_COST;
                game.shopStats.bought("heal");
                bought = true;
            }
            break;
        case ShopRows::REROLL:  // point sink: two new overclock offers
            if (ShopRows::rerollUseful(game.ocEligible) && game.upgradePoints >= ShopRows::SINK_COST) {
                game.upgradePoints -= ShopRows::SINK_COST;
                game.rollOverclockOffers();
                game.shopStats.bought("reroll");
                bought = true;
            }
            break;
        case ShopRows::STAKES:  // point sink: a harder next wave for more score
            if (Stakes::canBuy(game.upgradePoints, game.stakesBought, game.stakesNext)) {
                game.upgradePoints -= Stakes::cost(game.stakesBought);
                game.stakesBought++;
                game.stakesNext++;
                game.shopStats.bought("stakes");
                bought = true;
            }
            break;
        case ShopRows::BONUS:  // point sink: more score for the rest of the run
            if (game.upgradePoints >= Missions::cost(game.missions.bought)) {
                game.upgradePoints -= Missions::cost(game.missions.bought);
                game.missions.bought++;
                game.shopStats.bought("bonus");
                bought = true;
            }
            break;
        case ShopRows::DROP: {  // point sink: remove an overclock
            const int id = game.dropChoice;
            if (!game.overclock || id < 0 || game.upgradePoints < ShopRows::DROP_COST) break;
            if (!game.overclock->removeUpgrade(game, id)) break;
            game.upgradePoints -= ShopRows::DROP_COST;
            game.shopStats.bought("drop:" + game.overclock->getUpgrades()[id].name);
            printf("Overclock: %s dropped\n", game.overclock->getUpgrades()[id].name.c_str());
            bool eligible[OverclockRules::COUNT] = {};
            game.findEligibleOverclocks(eligible);  // it can be offered again
            game.stepDropChoice(0);
            // The row is gone: not onto STAKES, a second Enter would buy it.
            if (game.dropChoice < 0) game.upgradeSelection = ShopRows::HEAL;
            bought = true;
            break;
        }
        case 4:  // the two overclock offers (overclock_rules.h)
        case 5: {
            const int id = game.ocOffers[selection - 4];
            if (id < 0 || !game.overclock) break;
            const int before = game.overclock->getLevel(id);
            game.overclock->applyUpgrade(game, id);
            bought = game.overclock->getLevel(id) > before;
            if (bought) game.shopStats.bought(game.overclock->getUpgrades()[id].name, true);
            game.stepDropChoice(0);  // the first one bought opens the DROP row
            break;
        }
    }
    if (bought && selection < 4) {
        static const char* rows[4] = {"weapon", "lightning", "health", "speed"};
        game.shopStats.bought(selection == 0 && game.loadout == Loadout::GHOST ? "sniper"
                              : selection == 0 ? "rail" : rows[selection]);
    }
    if (bought && g_audio) g_audio->playUpgrade();
}

// Move the shop selection by dir rows, wrapping. Rows 0-3: base
// upgrades; 4-5: overclock offers (when there are any). Keyboard UP/DOWN
// and the pad's d-pad both come here.
void moveUpgradeSelection(Game& game, int dir) {
    game.upgradeSelection = ShopRows::move(game.upgradeSelection, dir, game.ocOffers[0] >= 0,
                                           game.ocOffers[1] >= 0, game.dropChoice >= 0, game.specOffered(), game.masterOffered());
}

// LEFT/RIGHT (keyboard, d-pad): picks the overclock in the DROP row, or
// the weapon path while none is taken.
void stepUpgradeChoice(Game& game, int dir) {
    if (game.upgradeSelection == ShopRows::DROP) game.stepDropChoice(dir);
    if (game.upgradeSelection == ShopRows::SPEC && game.specPath == 0) game.specChoice = WeaponSpec::step(game.specCount(), game.specChoice, dir);
    if (game.upgradeSelection == ShopRows::MASTER) game.stepMasterChoice(dir);
}

void Game::leaveShop() {
    if (ShopRows::remindHeal(player.health, maxHealth, upgradePoints, upgradeSelection, healReminded)) {
        healReminded = true;
        upgradeSelection = ShopRows::HEAL;
        return;
    }
    showUpgradeMenu = false;
    nextWave();
}

void handleUpgradeInput(Game& game, SDL_Event& event) {
    if (event.key.key == SDLK_UP) moveUpgradeSelection(game, -1);
    if (event.key.key == SDLK_DOWN) moveUpgradeSelection(game, 1);
    if (event.key.key == SDLK_LEFT) stepUpgradeChoice(game, -1);
    if (event.key.key == SDLK_RIGHT) stepUpgradeChoice(game, 1);
    // TAB continues (was SPACE, which is also jump: hopping between
    // waves skipped the shop and started the next wave).
    if (event.key.key == SDLK_RETURN || event.key.key == SDLK_TAB) {
        if (event.key.key == SDLK_RETURN) {
            applyUpgrade(game, game.upgradeSelection);
        } else {
            game.leaveShop();
        }
    }
}

void renderUpgradeMenu(Game& game) {
    // Semi-transparent overlay
    Vertex overlay[] = {
        Vertex(Vec3(-0.7f, -0.9f, 0), Vec3(0, 0, 0.1f)),
        Vertex(Vec3(0.7f, -0.9f, 0), Vec3(0, 0, 0.1f)),
        Vertex(Vec3(0.7f, 0.78f, 0), Vec3(0, 0, 0.1f)),
        Vertex(Vec3(-0.7f, 0.78f, 0), Vec3(0, 0, 0.1f)),
    };
    game.renderer_->drawQuad(overlay);

    // The mission for the next waves, on a strip above the panel
    if (game.missions.kind != Missions::NONE || game.missionDoneShown) {
        const Vec3 c = game.missionDoneShown ? Vec3(0.02f, 0.12f, 0.06f) : Vec3(0.0f, 0.0f, 0.1f);
        Vertex strip[] = {Vertex(Vec3(-0.7f, 0.80f, 0), c), Vertex(Vec3(0.7f, 0.80f, 0), c), Vertex(Vec3(0.7f, 0.97f, 0), c), Vertex(Vec3(-0.7f, 0.97f, 0), c)};
        game.renderer_->drawQuad(strip);
        std::string head = game.missionDoneShown ? game.tr("MISSION DONE!   SCORE +", "AUFTRAG GESCHAFFT!   PUNKTE +") + std::to_string(Missions::percent(game.missions)) + "%"
                                                 : std::string(game.tr("MISSION FOR +10% SCORE", "AUFTRAG FÜR +10% PUNKTE"));
        game.menuText_.drawTextCentered(head, 0.895f, 0.6f, game.missionDoneShown ? Vec3(0.3f, 1.0f, 0.6f) : Vec3(0.6f, 0.65f, 0.75f));
        if (game.missions.kind != Missions::NONE)
        {
            const std::string line = (game.missionDoneShown ? std::string(game.tr("NEXT: ", "NÄCHSTER: ")) : std::string()) +
                                     Missions::text(game.missions.kind, game.loadout == Loadout::GHOST, game.german) + "   " +
                                     Missions::progressText(game.missions);
            // The longest one is wider than the strip.
            const float scale = fminf(0.7f, 0.7f * 1.3f / game.menuText_.getTextWidth(line, 0.7f));
            game.menuText_.drawTextCentered(line, 0.825f, scale, Vec3(1.0f, 0.85f, 0.2f));
        }
    }

    // Title
    game.menuText_.drawTextCentered("UPGRADES", 0.62f, 2.0f, Vec3(0.0f, 0.8f, 1.0f));
    game.menuText_.drawTextCentered(game.tr("POINTS: ", "PUNKTE: ") + std::to_string(game.upgradePoints), 0.53f, 1.2f, Vec3(1.0f, 0.8f, 0.0f));

    // Upgrade options
    const bool ghost = game.loadout == Loadout::GHOST;
    const char* upgradeNames[] = {
        ghost ? game.tr("SNIPER DAMAGE", "SNIPER-SCHADEN") : game.tr("RAILGUN DAMAGE", "RAILGUN-SCHADEN"),
        game.tr("LIGHTNING RANGE", "BLITZ-REICHWEITE"),
        game.tr("MAX HEALTH", "MAX. LEBEN"),
        game.tr("MOVE SPEED", "TEMPO")
    };

    // The weapon path makes it five rows in the same space, the masterpiece six.
    const bool spec = game.specOffered();
    const bool master = game.masterOffered();
    if (master) game.stepMasterChoice(0);  // a path bought just now can open or close the choice
    const float baseStep = master ? 0.064f : spec ? 0.078f : 0.10f;
    const float baseScale = master ? 0.85f : 1.0f;  // capitals stay centred on the arrow
    const float baseDrop = 0.049f * baseScale;
    if (master) {
        const bool sel = game.upgradeSelection == ShopRows::MASTER;
        const bool affordable = !game.masterOpen() || Masterpiece::canBuy(game.upgradePoints, game.masters);
        Vec3 c = sel ? Vec3(1.0f, 0.75f, 0.3f) : Vec3(0.8f, 0.55f, 0.2f);
        if (!affordable) c = c * 0.7f;
        const float yPos = 0.44f - 5 * baseStep;
        if (sel) {
            Vertex arrow[] = {
                Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                Vertex(Vec3(-0.37f, yPos, 0), c),
                Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
            };
            game.renderer_->drawLineLoop(arrow, 3, c);
        }
        const int have = Masterpiece::count(game.masters);
        std::string name = game.german ? "MEISTERSTÜCK" : "MASTERPIECE";
        name += game.masterOpen() ? ": " + Masterpiece::name(game.masterChoice, ghost, game.german) : " X" + std::to_string(have);
        const std::string price = game.masterOpen() ? std::to_string(Masterpiece::cost(game.masters)) + " PT" : std::string("MAX");
        const float priceX = 0.62f - game.menuText_.getTextWidth(price, baseScale);
        const float room = priceX - 0.04f + 0.33f, width = game.menuText_.getTextWidth(name, baseScale);
        const float scale = width > room ? baseScale * room / width : baseScale;
        game.menuText_.drawText(name, -0.33f, yPos - 0.049f * scale, scale, c);
        game.menuText_.drawText(price, priceX, yPos - baseDrop, baseScale, c);
    }
    if (spec) {
        const bool sel = game.upgradeSelection == ShopRows::SPEC;
        const bool full = game.specLevel >= WeaponSpec::LEVELS;
        const Vec3 c = sel ? Vec3(0.4f, 0.8f, 1.0f) : Vec3(0.35f, 0.5f, 0.75f);
        const float yPos = 0.44f - 4 * baseStep;
        if (sel) {
            Vertex arrow[] = {
                Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                Vertex(Vec3(-0.37f, yPos, 0), c),
                Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
            };
            game.renderer_->drawLineLoop(arrow, 3, c);
        }
        std::string name = WeaponSpec::name(ghost, game.specPath ? game.specPath : game.specChoice, game.german);
        name = game.specPath ? name + " LV " + std::to_string(game.specLevel) : (game.german ? "PFAD: " : "PATH: ") + name;
        const std::string price = full ? "MAX" : std::to_string(WeaponSpec::cost(game.specLevel)) + " PT";
        const float scale = master ? baseScale : 0.9f;
        game.menuText_.drawText(name, -0.33f, yPos - baseDrop, scale, c);
        game.menuText_.drawText(price, 0.62f - game.menuText_.getTextWidth(price, scale), yPos - baseDrop, scale, c);
    }

    for (int i = 0; i < 4; i++) {
        Vec3 itemColor = (i == game.upgradeSelection) ? Vec3(0.0f, 1.0f, 0.8f) : Vec3(0.5f, 0.5f, 0.5f);
        const bool unavailable = i == 1 && !game.hasLightning();  // Ghost runs, the rail-only day
        if (unavailable) itemColor = itemColor * 0.4f;
        float yPos = 0.44f - i * baseStep;

        // Selection arrow
        if (i == game.upgradeSelection) {
            Vertex arrow[] = {
                Vertex(Vec3(-0.4f, yPos - 0.015f, 0), itemColor),
                Vertex(Vec3(-0.37f, yPos, 0), itemColor),
                Vertex(Vec3(-0.4f, yPos + 0.015f, 0), itemColor),
            };
            game.renderer_->drawLineLoop(arrow, 3, itemColor);
        }

        // Name and level
        int level = 1;
        if (i == 0) level = game.railgunLevel;
        if (i == 1) level = game.lightningLevel;
        if (i == 2) level = game.healthLevel;
        if (i == 3) level = game.speedLevel;

        std::string levelStr = "LV " + std::to_string(level);
        if (level >= game.maxUpgradeLevel) levelStr = "MAX";
        if (unavailable) levelStr = "--";

        // Caps span y+0.025..y+0.073 at scale 1: y = yPos - 0.049 centres
        // them on the arrow. The level is right-aligned to the panel edge
        // so long names (LIGHTNING RANGE) never run into it.
        game.menuText_.drawText(upgradeNames[i], -0.33f, yPos - baseDrop, baseScale, itemColor);
        game.menuText_.drawText(levelStr, 0.62f - game.menuText_.getTextWidth(levelStr, baseScale),
                                yPos - baseDrop, baseScale, itemColor);
    }

    // Point sinks (shop_rows.h): useful once the base rows are maxed.
    {
        const bool de = game.german;
        auto points = [](int n) { return std::to_string(n) + " PT"; };
        const bool haveDrop = game.dropChoice >= 0 && game.overclock;
        std::string dropName;
        if (haveDrop) {
            dropName = OverclockRules::nameText(game.dropChoice, game.overclock->getUpgrades()[game.dropChoice].name, de);
            for (char& c : dropName) c = (char)toupper((unsigned char)c);
        }
        const bool stakesFull = game.stakesNext >= Stakes::MAX_PER_WAVE;
        std::string stakesName = de ? "EINSATZ ERHÖHEN" : "RAISE THE STAKES";
        if (game.stakesNext > 0)
            stakesName += " " + std::to_string(game.stakesNext) + "/" + std::to_string(Stakes::MAX_PER_WAVE);
        const struct { int row; std::string name; bool ok; std::string cost; } sinks[5] = {
            {ShopRows::HEAL, (de ? "VOLLE HEILUNG " : "FULL HEAL ") + ShopRows::healthText(game.player.health, game.maxHealth),
             ShopRows::healUseful(game.player.health, game.maxHealth), points(ShopRows::SINK_COST)},
            {ShopRows::REROLL, de ? "NEUE ANGEBOTE" : "NEW OFFERS", ShopRows::rerollUseful(game.ocEligible),
             points(ShopRows::SINK_COST)},
            {ShopRows::STAKES, stakesName, !stakesFull, points(Stakes::cost(game.stakesBought))},
            {ShopRows::BONUS, (de ? "PUNKTE-BONUS +10%" : "SCORE BONUS +10%"), game.upgradePoints >= Missions::cost(game.missions.bought),
             points(Missions::cost(game.missions.bought))},
            {ShopRows::DROP, (de ? "WEG: " : "DROP: ") + dropName, haveDrop, points(ShopRows::DROP_COST)},
        };
        // Hurt and able to pay: FULL HEAL in red and a line at the bottom.
        const bool warnHealth = ShopRows::healthLow(game.player.health, game.maxHealth) &&
                                game.upgradePoints >= ShopRows::SINK_COST;
        for (int k = 0; k < 5; k++) {
            if (sinks[k].row == ShopRows::DROP && !haveDrop) continue;
            const bool sel = sinks[k].row == game.upgradeSelection;
            Vec3 c = sel ? Vec3(1.0f, 0.85f, 0.2f) : Vec3(0.6f, 0.55f, 0.35f);
            if (warnHealth && sinks[k].row == ShopRows::HEAL)
                c = sel ? Vec3(1.0f, 0.55f, 0.45f) : Vec3(1.0f, 0.3f, 0.25f);
            if (!sinks[k].ok) c = c * 0.4f;
            // Without offers the sinks move up into their place.
            const float yPos = (game.ocOffers[0] >= 0 ? -0.46f : -0.02f) - k * 0.066f;
            if (sel) {
                Vertex arrow[] = {
                    Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                    Vertex(Vec3(-0.37f, yPos, 0), c),
                    Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
                };
                game.renderer_->drawLineLoop(arrow, 3, c);
            }
            const std::string cost = sinks[k].ok || sinks[k].row == ShopRows::BONUS ? sinks[k].cost : sinks[k].row == ShopRows::STAKES ? "MAX" : "--";
            const float costX = 0.62f - game.menuText_.getTextWidth(cost, 0.8f);
            // Long names (DROP: RAILGUN OVERCLOCK) shrink to end before the price.
            const float room = costX - 0.04f + 0.33f;
            const float width = game.menuText_.getTextWidth(sinks[k].name, 0.8f);
            const float scale = width > room ? 0.8f * room / width : 0.8f;
            game.menuText_.drawText(sinks[k].name, -0.33f, yPos - 0.04f, scale, c);
            game.menuText_.drawText(cost, costX, yPos - 0.04f, 0.8f, c);
        }
        // One line on what the selected sink does.
        std::string hint;
        if (game.upgradeSelection == ShopRows::STAKES) {
            const int lv = stakesFull ? game.stakesNext : game.stakesNext + 1;
            char buf[120];
            snprintf(buf, sizeof(buf),
                     de ? "STUFE %d: BOTS +%d%% HP, +%d%% SCHADEN, PUNKTE X%.1f"
                        : "NEXT WAVE, LEVEL %d: BOTS +%d%% HP, +%d%% DAMAGE, SCORE X%.1f", lv,
                     (int)lroundf((Stakes::healthScale(lv) - 1.0f) * 100.0f),
                     (int)lroundf((Stakes::damageScale(lv) - 1.0f) * 100.0f), Stakes::scoreScale(lv));
            hint = buf;
        } else if (game.upgradeSelection == ShopRows::BONUS) {
            hint = de ? "GILT FÜR DEN REST DES RUNS, JETZT +" : "FOR THE REST OF THE RUN, NOW +";
            hint += std::to_string(Missions::percent(game.missions)) + "%";
        } else if (game.upgradeSelection == ShopRows::DROP && haveDrop) {
            std::string bug = OverclockRules::bugNameText(game.dropChoice, game.overclock->getUpgrades()[game.dropChoice].bugName, de);
            for (char& c : bug) c = (char)toupper((unsigned char)c);
            hint = (de ? "LINKS/RECHTS: WAHL   OHNE BONUS UND OHNE " : "LEFT/RIGHT: CHOOSE   LOSES THE BUFF AND ") + bug;
        }
        Vec3 hintColor(1.0f, 0.85f, 0.2f);
        if (spec && game.upgradeSelection == ShopRows::SPEC) {
            const bool full = game.specLevel >= WeaponSpec::LEVELS;
            const std::string what = WeaponSpec::text(ghost, game.specPath ? game.specPath : game.specChoice,
                                                      full ? game.specLevel : game.specLevel + 1, de);
            hint = (game.specPath ? std::string() : std::string(de ? "LINKS/RECHTS: WAHL   " : "LEFT/RIGHT: CHOOSE   ")) + what;
            hintColor = Vec3(0.4f, 0.8f, 1.0f);
        }
        if (master && game.upgradeSelection == ShopRows::MASTER) {
            hint = game.masterOpen() ? (de ? "LINKS/RECHTS: WAHL   " : "LEFT/RIGHT: CHOOSE   ") + Masterpiece::text(game.masterChoice, ghost, de)
                                     : Masterpiece::list(game.masters, game.masterUsed, ghost, de);
            hintColor = Vec3(1.0f, 0.75f, 0.3f);
        }
        if (warnHealth && game.healReminded && game.upgradeSelection == ShopRows::HEAL) {
            hint = game.padHints ? (de ? "WENIG LEBEN: A HEILT, START GEHT TROTZDEM WEITER" : "LOW HEALTH: A HEALS, START GOES ON ANYWAY")
                                 : (de ? "WENIG LEBEN: ENTER HEILT, TAB GEHT TROTZDEM WEITER" : "LOW HEALTH: ENTER HEALS, TAB GOES ON ANYWAY");
            hintColor = Vec3(1.0f, 0.3f, 0.25f);
        }
        if (hint.empty() && warnHealth) {
            hint = de ? "WENIG LEBEN: VOLLE HEILUNG KOSTET 1 PUNKT" : "LOW HEALTH: FULL HEAL COSTS 1 POINT";
            hintColor = Vec3(1.0f, 0.3f, 0.25f);
        }
        if (hint.empty() && (game.upgradeSelection == 4 || game.upgradeSelection == 5)) {
            const int id = game.ocOffers[game.upgradeSelection - 4];
            hint = OverclockRules::unusedWeaponText(id, ghost, game.runTotals.shots, de);
            hintColor = Vec3(1.0f, 0.65f, 0.2f);
        }
        if (hint.empty() && master && game.masterOpen()) {
            const std::string price = std::to_string(Masterpiece::cost(game.masters));
            hint = Masterpiece::canBuy(game.upgradePoints, game.masters)
                       ? (de ? "GENUG PUNKTE FÜR EIN MEISTERSTÜCK" : "ENOUGH POINTS FOR A MASTERPIECE")
                       : (de ? "SPAREN LOHNT SICH: MEISTERSTÜCK FÜR " + price + " PUNKTE" : "WORTH SAVING FOR: A MASTERPIECE FOR " + price + " POINTS");
            hintColor = Vec3(1.0f, 0.75f, 0.3f);
        }
        if (hint.empty() && spec && game.specPath == 0 && WeaponSpec::canBuy(game.upgradePoints, 0)) {
            hint = de ? "NEU: WAFFEN-PFAD WÄHLEN, NUR EINER PRO RUN" : "NEW: TAKE A WEAPON PATH, ONLY ONE PER RUN";
            hintColor = Vec3(0.4f, 0.8f, 1.0f);
        }
        if (!hint.empty())
            game.menuText_.drawTextCentered(hint, -0.80f, fminf(0.5f, 0.5f * 1.34f / game.menuText_.getTextWidth(hint, 0.5f)), hintColor);
    }

    // Overclock offers: a buff with a drawback, one point a level.
    if (game.ocOffers[0] >= 0 && game.overclock) {
        // Header with how many of this loadout's overclocks are unlocked.
        int pool = 0, open = 0;
        for (int i = 0; i < OverclockRules::COUNT; i++) {
            if (!OverclockRules::availableFor(i, game.loadout == Loadout::GHOST)) continue;
            pool++;
            open += Unlocks::isUnlocked(i, game.achievementProgress) ? 1 : 0;
        }
        game.menuText_.drawTextCentered("OVERCLOCK  " + std::to_string(open) + "/" + std::to_string(pool),
                                        -0.01f, 0.8f, Vec3(1.0f, 0.3f, 0.9f));
        const auto& defs = game.overclock->getUpgrades();
        auto upper = [](std::string t) {
            for (char& c : t) c = (char)toupper((unsigned char)c);
            return t;
        };
        for (int k = 0; k < 2; k++) {
            const int id = game.ocOffers[k];
            if (id < 0 || id >= (int)defs.size()) continue;
            const int row = 4 + k;
            const bool sel = row == game.upgradeSelection;
            const Vec3 c = sel ? Vec3(1.0f, 0.4f, 0.95f) : Vec3(0.55f, 0.4f, 0.55f);
            const float yPos = -0.06f - k * 0.19f;
            if (sel) {
                Vertex arrow[] = {
                    Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                    Vertex(Vec3(-0.37f, yPos, 0), c),
                    Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
                };
                game.renderer_->drawLineLoop(arrow, 3, c);
            }
            const int lv = game.overclock->getLevel(id);
            std::string lvStr = lv >= defs[id].maxLevel ? "MAX" : "LV " + std::to_string(lv);
            // The lines give the totals at the level a purchase leads to.
            const int buy = lv < defs[id].maxLevel ? lv + 1 : lv;
            // Scale 0.8: the longest name (RAILGUN OVERCLOCK) ends clear of LV.
            game.menuText_.drawText(upper(OverclockRules::nameText(id, defs[id].name, game.german)), -0.33f, yPos - 0.04f, 0.8f, c);
            game.menuText_.drawText(lvStr, 0.62f - game.menuText_.getTextWidth(lvStr, 0.8f),
                                    yPos - 0.04f, 0.8f, c);
            const float dim = sel ? 1.0f : 0.65f;
            const auto line = [&](const std::string& t, float y, const Vec3& color) {
                const float scale = fminf(0.5f, 0.5f * 0.97f / game.menuText_.getTextWidth(t, 0.5f));  // the longest to the frame
                game.menuText_.drawText(t, -0.33f, y, scale, color * dim);
            };
            line(upper(OverclockRules::buffText(id, buy, game.german)), yPos - 0.10f, Vec3(0.3f, 1.0f, 0.5f));
            line(upper(OverclockRules::bugNameText(id, defs[id].bugName, game.german)) + ": " + upper(OverclockRules::bugText(id, buy, game.german)),
                 yPos - 0.145f, Vec3(1.0f, 0.35f, 0.3f));
        }
    }

    // Controls
    game.menuText_.drawTextCentered(game.hint("UP/DOWN: SELECT  ENTER: BUY  TAB: NEXT WAVE", "HOCH/RUNTER: WAHL  ENTER: KAUFEN  TAB: WEITER",
                                              "D-PAD: SELECT  A: BUY  START: NEXT WAVE", "KREUZ: WAHL  A: KAUFEN  START: WEITER"),
                                    -0.875f, 0.6f, Vec3(0.3f, 0.3f, 0.4f));

    game.present();
}

void Game::openShopStats() {
    healReminded = false;
    // The choice starts at a path for the weapon in hand.
    if (specPath == WeaponSpec::NONE)
        specChoice = specCount() <= 2                                  ? 1
                     : currentWeapon == WeaponType::LIGHTNING_GUN ? 3
                     : currentWeapon == WeaponType::PLASMA_RIFLE  ? 5
                                                                  : 1;
    if (!overclock) return;
    const auto& defs = overclock->getUpgrades();
    shopStats.open(wave, loadout == Loadout::GHOST ? "ghost" : "arena", upgradePoints,
                   ocOffers[0] >= 0 ? defs[ocOffers[0]].name : std::string(),
                   ocOffers[1] >= 0 ? defs[ocOffers[1]].name : std::string(),
                   SDL_GetTicks() / 1000.0);
}

void Game::finishShopStats() {
    std::string line = shopStats.close(upgradePoints, SDL_GetTicks() / 1000.0);
    if (line.empty()) return;
    printf("%s\n", line.c_str());
    const std::string statsPath = UserPaths::file("neon-wave-stats.log");
    if (!WaveStats::appendLine(statsPath, line))
        fprintf(stderr, "shop stats: cannot write %s\n", statsPath.c_str());
}

void Game::findEligibleOverclocks(bool eligible[]) {
    const bool ghost = loadout == Loadout::GHOST;
    if (overclock) {
        const auto& defs = overclock->getUpgrades();
        for (int i = 0; i < OverclockRules::COUNT && i < (int)defs.size(); i++)
            eligible[i] = OverclockRules::availableFor(i, ghost) &&
                          !(railOnly() && (i == OverclockRules::PLASMA || i == OverclockRules::CHAIN)) &&
                          Unlocks::isUnlocked(i, achievementProgress) &&
                          overclock->getLevel(i) < defs[i].maxLevel;
    }
    ocEligible = 0;
    for (int i = 0; i < OverclockRules::COUNT; i++) ocEligible += eligible[i] ? 1 : 0;
}

void Game::stepDropChoice(int dir) {
    bool active[OverclockRules::COUNT] = {};
    for (int i = 0; i < OverclockRules::COUNT && overclock; i++) active[i] = overclock->getLevel(i) > 0;
    dropChoice = ShopRows::stepDrop(active, OverclockRules::COUNT, dropChoice, dir);
}

void Game::rollOverclockOffers() {
    bool eligible[OverclockRules::COUNT] = {};
    findEligibleOverclocks(eligible);
    Daily::Rng rnd = drawRng(100 + dailyDraws++);
    const int r1 = rnd(), r2 = rnd();
    if (!dailyKey) {  // the daily challenge offers everyone the same
        int rolls[OverclockRules::COUNT];
        for (int& r : rolls) r = rnd();
        OverclockRules::preferUsedWeapons(eligible, loadout == Loadout::GHOST, runTotals.shots, rolls);
    }
    OverclockRules::rollOffers(eligible, r1, r2, ocOffers);
    stepDropChoice(0);
    if ((upgradeSelection == 4 || upgradeSelection == 5) && ocOffers[upgradeSelection - 4] < 0)
        upgradeSelection = 0;
    if (overclock)
        printf("Shop: overclock offers %s / %s\n",
               ocOffers[0] >= 0 ? overclock->getUpgrades()[ocOffers[0]].name.c_str() : "-",
               ocOffers[1] >= 0 ? overclock->getUpgrades()[ocOffers[1]].name.c_str() : "-");
}

void Game::grantUpgrades(int level) {
    const int rows = 4;  // the shop's base upgrades (shop_rows.h)
    for (int i = 0; i < rows; i++)
        for (int l = 1; l < level && l < maxUpgradeLevel; l++) {
            upgradePoints++;
            const int before = upgradePoints;
            applyUpgrade(*this, i);
            if (upgradePoints == before) upgradePoints--;  // not sold (Ghost has no lightning gun)
        }
}

void Game::buyOverclocks(const char* idList) {
    if (!overclock || state != GameState::PLAYING) return;
    for (const char* p = idList; *p;) {
        char* end = nullptr;
        long id = strtol(p, &end, 10);
        if (end == p) { p++; continue; }
        p = end;
        if (id < 0 || id >= (long)overclock->getUpgrades().size()) continue;
        upgradePoints++;
        overclock->applyUpgrade(*this, (int)id);
        printf("Overclock: %s LV %d\n", overclock->getUpgrades()[id].name.c_str(),
               overclock->getLevel((int)id));
    }
}
