// game.h - Game logic
#pragma once
#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include "render/renderer.h"
#include "core/game_math.h"
#include "render/particle.h"
#include "world/underwater.h"
#include "render/text.h"
#include "ui/menu_text.h"
#include "audio/audio_manager.h"
#include "world/spatial_hash.h"
#include "core/savegame.h"
#include "ui/hit_direction.h"
#include "gameplay/masterpiece.h"
#include "gameplay/special_tips.h"
#include "gameplay/hit_feel.h"
#include "gameplay/missions.h"
#include "gameplay/damage_numbers.h"
#include "render/color_aid.h"
#include "gameplay/run_results.h"
#include "gameplay/death_cause.h"
#include "ui/tutorial.h"
#include "world/map_items.h"
#include "sim/wave_stats.h"
#include "sim/shop_stats.h"
#include "gameplay/arena_weapons.h"
#include "gameplay/achievements.h"
#include "audio/music_generator.h"
#include "ai/juggernaut.h"
#include "ai/hive.h"
#include "audio/movement_sounds.h"
#include "gameplay/difficulty.h"
#include "gameplay/daily.h"
#include "input/pad_combat.h"
#include "sim/auto_player.h"
#include "input/pad_menu.h"
#include "gameplay/stakes.h"
#include "gameplay/weapon_spec.h"
#include "ui/splash.h"
#include "render/particle_ecs.h"
#include "gameplay/wave_config.h"
#include "gameplay/overclock.h"
#include "render/md3.h"
#include "gameplay/echo.h"
#include "gameplay/wave_system.h"
#include "input/input_system.h"
#include "gameplay/player_system.h"
#include "ui/menu_system.h"
#include "ai/bot_ai.h"
#include "audio/audio_polish.h"
#include "gameplay/wave_editor.h"
#include "gameplay/ghost_rules.h"
#include "gameplay/modifier.h"
#include "gameplay/mimic.h"
#include "core/config.h"
#include "world/map_arena.h"
#include <vector>
#include <cmath>
#include <cstdio>
#include <string>

// Game states
enum class GameState {
    MENU,
    OPTIONS,
    HELP,
    PLAYING,
    PAUSED,
    GAME_OVER,
    WAVE_COMPLETE,
    MAP_SELECT,  // menu page: flat arena or an OpenArena map
    ACHIEVEMENTS, // menu page: achievements, progress, overclock unlocks
    DAILY         // menu page: the daily challenge and the last days
};

// AudioManager
extern AudioManager* g_audio;
extern MusicGenerator* g_music;

struct Entity;
inline float bossDamageTakenScale(const Entity& b);

struct Entity {
    Vec3 pos;
    float yaw;
    float pitch;
    float health;
    bool alive;
    int type;  // 0 = player, 1 = bot
    int botType;  // 0 melee, 1 shooter, 2 tank, 3 fast, 4 boss, 5 stealth, 6 detector
    float attackCooldown = 0;
    float moveSpeed = 3.0f;
    bool isBoss = false;
    float bossPhase = 0;  // last phase seen (bots.cpp announces a new one)
    float vx, vy, vz;
    int splitters = 0;
    float flashTimer = 0.0f; // >0: muzzle flash visible (MD3 bots)
    float groundY = 0.0f;    // floor height under the bot (map mode; 0 flat)
    MapBody body;            // map mode walking state (unused on the flat arena)
    NavAgent nav;            // map mode routing state (MapNav::steer)
    float deathTimer = 0.0f; // seconds since death (MD3 corpse anim)
    int deathKind = 0;       // 0..2 death animation variant
    BotAI::BotState aiState;
    int ghostMarked = 0;  // 1 = marked by scanner (visible)
    float ghostMarkTimer = 0.0f;
    int bossKind = 0;            // BossKind (juggernaut.h); botType 4 only
    Juggernaut::State jugg;      // Juggernaut boss state machine
    bool juggBlocked = false;    // last frame's charge hit a wall
    Hive::State hive;            // Hive boss state machine
    bool hiveDrone = false;      // summoned by the Hive: dies with it
    bool meleeWarned = false;    // its approach was heard (bots.cpp); again once it is off
    float spawnHealth = 0.0f;    // full health, modifiers included (0: split, summoned or loaded)
    float droneLife = 0.0f;      // hive drone: seconds left before it burns out
    // Mimic (mimic.h): copied damage and reach; not saved, a loaded drone has 1.
    float damageScale = 1.0f;
    float reachScale = 1.0f;
    float freezePause = 0.0f;    // PERMAFROST: seconds until it can freeze again; not saved
    int damageNumber = 0;        // its latest number (damage_numbers.h); not saved
    int temper = 0;              // Chaos::Temper (chaos.h); not saved, a loaded drone is normal

    Entity() : pos(0,0,0), yaw(0), pitch(0), health(100), alive(false), type(0), botType(0), attackCooldown(0), moveSpeed(3.0f), vx(0), vy(0), vz(0), splitters(0), ghostMarked(0), ghostMarkTimer(0.0f) {}
};

// Damage the player's weapons deal to a bot: doubled on a stunned
// Juggernaut (juggernaut.h), 1 otherwise.
inline float bossDamageTakenScale(const Entity& b) {
    return (b.botType == 4 && b.bossKind == (int)BossKind::JUGGERNAUT) ? Juggernaut::damageTakenScale(b.jugg) : 1.0f;
}

enum class WeaponType {
    RAILGUN,
    LIGHTNING_GUN,
    PLASMA_RIFLE,
    GHOST_SNIPER
};

// WaveStats slot of a weapon (game.cpp).
WaveStats::Weapon weaponStat(WeaponType w);

enum class Loadout {
    ARENA,
    GHOST
};

struct CoverBlock {
    float cx = 0, cz = 0;  // center
    float hx = 0, hz = 0;  // half extents
    float h = 0;           // height (top surface)
};

struct Projectile {
    Vec3 pos;
    Vec3 prevPos; // position before this frame's move (cover entry test)
    Vec3 dir;
    float speed;
    float life;
    bool fromPlayer;
    WeaponType weapon;
    float damage;
    int sourceType = -1;  // enemy shots: bot type that fired it (game-over cause)
    int statBin = -1;  // WaveStats distance band of a player shot (-1: not counted)
    bool railMissCosts = false;  // player 1's rail shot: a miss feeds Feedback Loop
    // Enemy shots: index in game.bots of the shooter (Mirror). 16 bits, so it
    // fits the padding and saves (raw Projectile bytes) keep their layout.
    int16_t sourceBot = -1;

    static constexpr float SPEED = 50.0f, LIFE = 2.0f;  // units/s, s

    Projectile() : pos(0,0,0), prevPos(0,0,0), dir(0,0,0), speed(SPEED), life(LIFE), fromPlayer(false), weapon(WeaponType::RAILGUN), damage(50.0f) {}
    Projectile(Vec3 p, Vec3 d, bool player, WeaponType w = WeaponType::RAILGUN, float dmg = 50.0f)
        : pos(p), prevPos(p), dir(d.normalized()), speed(SPEED), life(LIFE), fromPlayer(player), weapon(w), damage(dmg) {}
};
// The sim's player fires as far as a shot flies here.
static_assert(Projectile::SPEED * Projectile::LIFE == ArenaWeapons::SHOT_RANGE, "sim shot range = projectile range");

struct LightningArc {
    Vec3 start;
    Vec3 end;
    Vec3 color;
    float life;
    float maxLife;
    int segments;
    int strands = 1;       // lines side by side: how thick it reads
    float jitter = 0.3f;   // how far the points stray, 0: a straight beam

    LightningArc(Vec3 s, Vec3 e, Vec3 c, float l = 0.15f, int seg = 8)
        : start(s), end(e), color(c), life(l), maxLife(l), segments(seg) {}
};

// Ring on the floor (kills, boss phases): HitFeel::ringRadius.
struct ShockRing {
    Vec3 pos;
    Vec3 color;
    float radius;
    float life;
    float maxLife;
};

enum class PowerUpType {
    HEALTH = 0,
    SCORE = 1,
    DAMAGE_BOOST = 2
};

struct PowerUp {
    Vec3 pos;
    int type;
    float life;
    float rotation;
};

enum class SpecialType {
    NUCLEAR_BLAST,
    TIME_SLOW,
    SHIELD,
    SCANNER_SWEEP,
    EMP_BLAST,
    TAC_NUKE,
    CLOAK
};

struct KillFeedEntry {
    std::string text;
    Vec3 color;
    float life;
};

class Game {
public:
    Game();
    ~Game();

    bool init(SDL_Window* window);
    void loadOptions();
    void saveOptions();
    // Borderless desktop fullscreen on/off; persists the choice.
    void setFullscreen(bool on);
    void applyAudioOptions();
    void resetBinds();
    // Push a circle (pos.xz, radius) out of cover blocks whose top is
    // above feetY. Called for the player and bots after movement.
    void resolveCover(Vec3& pos, float radius, float feetY);
    // Segment vs cover AABBs: entry t of closest block hit, -1 none.
    float coverEntryT(const Vec3& org, const Vec3& seg, float tMax) const;
    // Map mode: move doors and lifts (map_movers.h) with the player and
    // the bots as the bodies they act on.
    void updateMapMovers(float dt);
    // Map mode (--arena-map): play the waves on an OpenArena BSP map.
    // Null on the flat arena; every map-specific branch keys off it.
    MapArena* mapArena = nullptr;
    MapBody playerBody;
    float liquidHurtT = 0.0f;  // map mode: seconds to the next lava/slime hurt
    float hurtZoneT = 0.0f;    // map mode: seconds to the next trap (trigger_hurt) hurt
    Underwater::State underwater;  // map mode: air, drowning, splash moments (underwater.h)
    int eyeLiquid = 0;             // map mode: liquid at the eye (MapCollision kind, 0 none)
    bool loadMap(const std::string& name);
    void unloadMap();   // back to the flat arena
    void placePlayerOnMap();
    // After a fall: back to the last safe ground, still facing the same way
    // (a spawn if there is none, or a lift there has moved on).
    void returnFromPit();
    bool steppedOff = false;  // map mode: falling after walking off a ledge, no jump
    Vec3 safeFeet{0, 0, 0};
    bool haveSafeFeet = false;
    float safeFeetT = 0.0f;  // seconds to the next look for safe ground
    // Scale on the player's weapon damage: wave modifiers, the fusion,
    // and the DMG BOOST drop (config.h).
    float playerDamageScale() const {
        return ModifierDamageScale(modifierState) * FusionPlayerDamageScale(currentFusion) *
               damageBoostScale(damageBoostTimer);
    }
    // Scene options --view-item N / --take-item N (screenshots): the
    // player a few units from map item N looking at it, or on it. False
    // if there is no such item or no free spot with a view of it.
    bool viewMapItem(int n, bool onIt);
    // Same for map mover n (door, lift, button): from beside it, facing
    // it, or standing on top of it.
    bool viewMapMover(int n, bool onIt);
    // --view-liquid N / --swim-liquid N: camera on dry ground looking at
    // liquid brush N's surface, or the player floating in it.
    bool viewMapLiquid(int n, bool inIt);
    // --hurt-zone N: drop the player from above trigger_hurt N's middle
    // (pit and trap checks). False if there is no such zone.
    bool dropIntoHurtZone(int n);
    // Map choice from the menu's MAP page ("" = flat arena), persisted as
    // arena_map in the options file. applyMapChoice loads/unloads so the
    // world matches it before a run starts; false (and back to the flat
    // arena, message in mapStatus) when the map does not load.
    std::string chosenMap;
    std::vector<std::string> mapList;  // OA maps in the pk3s, filled on first use
    int mapSelection = 0;              // MAP page row, 0 = flat arena
    int achSelection = 0;              // ACHIEVEMENTS page row
    // --achievements: open the menu on the achievements page (screenshots).
    void openAchievements() { state = GameState::ACHIEVEMENTS; achSelection = 0; }
    std::string mapStatus;
    int colorAid = 0;             // COLOR AID option (render/color_aid.h)
    bool largeHud = false;        // HUD SIZE option
    void hudGroup(float x, float y);  // what follows grows about this corner with it
    void hudGroupEnd();
    bool reducedEffects = false;  // EFFECTS option: no shake, weak flashes (hit_feel.h)
    bool mapNeon = true;  // neon look for map textures (N on the MAP page)
    bool applyMapChoice();
    bool useMap(const std::string& name);  // load it ("" = flat arena) unless it is the one in use
    void findMaps();                       // fills mapList, the recommended ones first
    void openMapSelect();
    // --options: open the options page (screenshot checks).
    void openOptions() { state = GameState::OPTIONS; menuSelection = 0; }
    // --upgrades (with --arena): the wave-clear upgrade shop, 12 points.
    void openUpgradeShop() {
        if (state != GameState::PLAYING) return;
        bots.clear();
        waveComplete = true;
        waveBreak = 0;
        showUpgradeMenu = true;
        upgradePoints = masterOffered() ? 50 : 12;
        rollOverclockOffers();
        openShopStats();
    }
    // --overclock 0,0,5 (with --arena/--ghost): buy these overclocks at
    // the start, one level per entry (checks and quick tries).
    void buyOverclocks(const char* idList);
    // Scripted scenes (main.cpp --look/--weapon/--fire): turn the view
    // like a mouse motion, pick an Arena weapon (1..3), hold the trigger.
    // Only while a run is playing.
    void applySceneOptions(bool look, float dx, float dy, int weaponNum, bool fire);
    void handleMapSelectKey(SDL_Event& event);
    void renderMapSelect();
    void renderAchievements();
    void renderLoading(const std::string& what);
    // Swap the frame; with --screenshot, save frame N as PNG and quit.
    std::string screenshotPath;
    int screenshotFrame = 120;
    int frameCounter = 0;
    void present();
    const char* tr(const char* en, const char* de) const { return german ? de : en; }
    // Key hints follow the device used last: the pad's line or the keyboard's.
    bool padHints = false;
    PadMenu::Nav padNav;
    PadCombat::Held padHeld;
    PadCombat::Binds padBinds;
    const char* padLabel(int slot) const { return PadCombat::label(padBinds.b[slot]); }
    const char* hint(const char* en, const char* de, const char* padEn, const char* padDe) const {
        return padHints ? tr(padEn, padDe) : tr(en, de);
    }
    void shutdown();
    void run();
    int runAuto(const AutoPlayer::Config& cfg);  // --autoplay; how many runs got stuck
    int autoLives = 0;  // deaths the automatic player gets up from
    void startNewRun(Loadout kit);
    void beginRun(Loadout kit);    // after resetGame
    void grantUpgrades(int level);  // --upgrade-levels (scripted runs)
    void openDaily();              // menu page; looks up today
    void startDaily(int key);      // a run of that day (YYYYMMDD)
    void grantSpec(int path, int level);  // --spec (scripted runs)
    void grantMaster(int m);              // --masterpiece (scripted runs)
    void startSplash() { if (state == GameState::MENU) splashT = Splash::SECONDS; }  // ui/splash.h
    void forceModifier(int m) { modifierForce1 = m; }  // --modifier (scripted runs)
    void jumpToWave(int n) { if (n > 1) { wave = n - 1; nextWave(); runTotals.skip = 1; } }  // --start-wave (scripted runs)
    void startTutorial();                  // main menu TUTORIAL
    void tutorialSkipTo(int stepNumber);   // 1-based, scene option --tutorial-step

    void handleInput(float dt);
    void update(float dt);
    void render();

    Vec3 playerPos() const { return player.pos; }
    float playerYaw() const { return player.yaw; }
    float playerPitch() const { return player.pitch; }

    int getWave() const { return wave; }
    int getScore() const { return score; }
    int getKills() const { return kills; }
    float getGameTime() const { return gameTime; }
    bool isGameOver() const { return gameOver; }
    bool isWaveComplete() const { return waveComplete; }

    // Friend declarations
    friend void switchWeapon(Game& game, WeaponType w);
    friend void fireRailgun(Game& game);
    friend void fireLightning(Game& game);
    friend void firePlasma(Game& game);
    friend void fireGhost(Game& game);
    friend void updateWeapons(float dt, Game& game);
    friend void renderLightning(Game& game);
    friend void renderShockRings(Game& game);
    friend void findLightningTargets(Vec3 pos, Game& game, std::vector<Entity*>& targets);
    
    friend void updateBots(Game& game, float dt);
    friend void renderBots(Game& game);
    friend void renderSolidBots(Game& game);
    friend void spawnExplosion(Game& game, Vec3 pos, Vec3 color, int count);

    friend class WaveSystem;
    friend class InputSystem;
    friend class PlayerSystem;
    friend class MenuSystem;
    friend class AutoPlayer;
    
    friend void updateScore(float dt, Game& game);
    friend void raiseHighScore(Game& game);
    friend void addScore(Game& game, int points);
    friend void saveHighScore(Game& game);
    friend void loadHighScore(Game& game);
    friend void addKillFeed(Game& game, const std::string& text, Vec3 color);
    friend void updateKillFeed(float dt, Game& game);
    friend void renderKillFeed(Game& game);
    friend void hurtBot(Game& game, Entity& bot, float damage);
    friend void updateDamageNumbers(float dt, Game& game);
    friend void renderDamageNumbers(Game& game);
    
    friend void spawnPowerUp(Game& game, Vec3 pos, int type);
    friend void updatePowerUps(float dt, Game& game);
    friend void renderPowerUps(Game& game);
    friend void collectPowerUp(Game& game, int index);
    friend void updateMapItems(float dt, Game& game);
    friend void renderMapItems(Game& game);
    
    friend void activateNuclearBlast(Game& game);
    friend void activateTimeSlow(Game& game);
    friend void activateShield(Game& game);
    friend void activateScannerSweep(Game& game);
    friend void activateEMPBlast(Game& game);
    friend void activateTacNuke(Game& game);
    friend void cancelNukePaint(Game& game);
    friend void detonateTacNuke(Game& game);
    friend void activateCloak(Game& game);
    friend void updateSpecials(float dt, Game& game);
    friend void renderSpecialEffects(Game& game);
    friend void renderSpecialsHUD(Game& game);
    friend void updateSpecialsHUD(Game& game, float dt);
    friend int specialBoxes(const Game& game, struct SpecialBox out[4]);
    friend void renderGhostEnergyBar(Game& game);
    friend void addGhostEnergy(Game& game, float amount);
    friend bool spendGhostEnergy(Game& game, float amount);
    friend void breakCloak(Game& game);
    friend void grantKillCloak(Game& game);
    friend void botHitLanded(Game& game, int botIndex);
    friend float botFullHealth(const Game& game, const Entity& bot);
    friend void applyMirrorHits(Game& game);
    friend bool notifyPlayerHit(Game& game, float damage, const Vec3* from, DeathCause::HitCause cause);
    friend void registerBotKill(Game& game, Entity& bot, WeaponType weapon, bool ambush, const char* feedOverride);
    friend void chainBlast(Game& game, Vec3 at);
    friend void railMissFeedback(Game& game);
    friend void railHitRefund(Game& game);
    friend void stunAroundKill(Game& game, const Vec3& at);
    
    friend void renderHUD(Game& game);
    friend void renderMinimap(Game& game);
    friend void renderUpgradeMenu(Game& game);
    friend class SpatialHash;
    friend class SavegameManager;
    friend void generateCoverBlocks(Game& game);
    friend class OverclockManager;
    friend class EchoSystem;
    friend class TestGame; // Unit tests
    friend void handleUpgradeInput(Game& game, SDL_Event& event);
    friend void moveUpgradeSelection(Game& game, int dir);
    friend void stepUpgradeChoice(Game& game, int dir);
    friend void applyUpgrade(Game& game, int selection);
    friend void resetUpgrades(Game& game);

private:
    void setupArena();
    void updatePlayer(float dt);
    void updateProjectiles(float dt);
    void updateParticles(float dt);
    void renderParticles();
    void renderArena();
    void renderProjectiles();
    void renderMinimap();
    void checkCollisions();
    void nextWave();
    void gameOverScreen();

    void updateMenu(float dt);
    void renderMenu();
    void renderSplash();  // ui/splash.h, while splashT > 0
    void renderViewModel();
    void renderViewModel3D();
    void renderEchoGhost();  // last wave's run, replayed (echo.h)
    void renderOptions();
    void renderHelp();
    void renderPauseMenu();
    void renderGameOver();
    void handleMenuInput(SDL_Event& event);
    void updateMenuItems();
    void resetGame();

    void updateGameplay(float dt);
    void updateEchoSystem(float dt);
    void updateSpatialHash();
    void updateAudio(float dt);
    void updateHudTimers(float dt);
    void updateAchievements();
    void updatePostProcessing(float dt);
    void checkWaveComplete();
    void checkPlayerDeath();
    void handleKeyDown(SDL_Event& event);
    void handleKeyUp(SDL_Event& event);
    void handleMouseMotion(SDL_Event& event);
    void handleMouseButton(SDL_Event& event);
    void handlePlayingKeyDown(SDL_Event& event);
    void handleOptionsKeyDown(SDL_Event& event);

    Vec3 normalize(Vec3 v);
    float distance(Vec3 a, Vec3 b);


    GameState state = GameState::MENU;
    int menuSelection = 0;
    std::vector<std::string> menuItems;
    std::vector<int> menuActions;  // MenuAction per menuItems row (menu_system.h)
    float stateTimer = 0;
    bool running = true;
    bool gameOver = false;
    bool waveComplete = false;
    float waveBreak = 0;
    float nextWaveDelay = 3.0f;
    int wave = 0;
    float gameTime = 0;

    // === Player ===
    Entity player;
    float playerSpeed = 10.0f;
    float playerHeight = 1.7f;
    float playerVy = 0.0f;          // jump vertical velocity
    MovementSounds moveSounds;      // footstep / jump / landing timing
    float lastHurtSoundTime = -1.0f;  // gameTime of the last "player_hurt"
    float heartbeatT = 0.0f;        // countdown to the next low-health beat
    bool playerGrounded = true;     // jump/gravity state (player_system)
    float mouseSensitivity = 0.002f;
    float bloomIntensity = 0.8f; // options menu
    float sfxVolume = 1.0f;      // options menu → AudioManager SFX category
    float musicVolume = 0.5f;    // options menu → MusicGenerator master level
    bool invertY = false;        // options menu: flip mouse/pad pitch sign
    bool german = false;         // options menu: DE menu strings (Ä Ö Ü allowed, ui/glyph_text.h)
    bool adsToggle = false;      // options menu: ghost ADS toggle vs hold
    // Rebindable gameplay keys (options menu capture flow). System keys
    // (ESC/SPACE/RETURN/arrows in menus, F-keys) stay fixed by design.
    enum BindAction {
        BIND_MOVE_FWD = 0, BIND_MOVE_BACK, BIND_MOVE_LEFT, BIND_MOVE_RIGHT,
        BIND_WEAPON_1, BIND_WEAPON_2, BIND_WEAPON_3,
        BIND_SCAN, BIND_EMP, BIND_NUKE, BIND_CLOAK,
        BIND_BLAST, BIND_SLOW, BIND_SHIELD,
        BIND_COUNT
    };
    SDL_Scancode binds[BIND_COUNT] = {
        SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
        SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
        SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_I, SDL_SCANCODE_J,
        SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_F
    };
    bool bindingPage = false;    // options sub-page: key bindings list
    bool bindingPad = false;     // ... of the gamepad (rows: PadCombat::Slot)
    int bindingRows() const { return bindingPad ? (int)PadCombat::SLOT_COUNT : (int)BIND_COUNT; }
    int bindingSelection = 0;    // highlighted binding row (0..bindingRows()-1)
    int bindingCapture = -1;     // armed binding index, -1 = not capturing
    int padDeadzone = 8000;      // options menu: gamepad stick deadzone (raw units)
    float padLookScale = 1.0f;   // options menu: gamepad look multiplier
    float fovScale = 1.0f;       // options menu: 0.8..1.5x on HIP/ADS FOV
    // Options page rows after the fixed ones (0..9 sensitivity..language).
    static constexpr int OPT_FULLSCREEN = 10, OPT_FPS_CAP = 11, OPT_DIFFICULTY = 12, OPT_EFFECTS = 13, OPT_COLOR_AID = 14, OPT_HUD_SIZE = 15, OPT_BINDINGS = 16, OPT_BACK = 17, OPT_ROWS = 18;
    bool fullscreen = true;      // default on; F11 / Alt+Enter, persisted as "fullscreen"
    int difficulty = 0;          // options menu: Difficulty (difficulty.h); 0 = EASY, the game as it always played
    int fpsCap = 0;              // options menu: 0 = AUTO (monitor), else 60/120/144/240 (frame_pacing.h)
    float maxHealth = 100.0f;
    Loadout loadout = Loadout::ARENA;

    // Per-wave playtest stats (shots/hits per weapon and distance band),
    // one line per wave appended to neon-wave-stats.log.
    WaveStats waveStats;
    // The run so far, the runs before it, and what the game over page
    // compares it with (run_results.h).
    RunResults::Run runTotals;
    std::vector<RunResults::Past> pastRuns;
    // Pace rival (gameplay/rival.h): best run per loadout, difficulty, map.
    std::vector<Rival::Entry> rivals;
    std::string runMap;  // the run's map ("" = flat), kept for when it ends
    Rival::Outcome rivalOutcome;  // for the game over page, set when the run ends
    void recordRival(const RunResults::Run& r, const std::string& map);
    const Rival::Entry* rival() const {
        return Rival::find(rivals, loadout == Loadout::GHOST ? 1 : 0, difficulty, runMap);
    }
    std::vector<int> runWavesBefore;
    void countShot(WaveStats::Weapon w, int bin) { waveStats.shot(w, bin); if (waveStats.active()) runTotals.shot(w); }
    void countHit(WaveStats::Weapon w, int bin) { waveStats.hit(w, bin); if (waveStats.active()) runTotals.hit(w); }
    void stampRun(RunResults::Run& r) const;
    void endRun(bool died);                         // once per run
    void leaveRun();
    void keepRun(RunResults::Run& r, bool died);    // into runs.dat
    ShopStats shopStats;  // one ShopStats line per wave-clear shop visit
    void beginWaveStats(bool resumed);
    void finishWaveStats(const char* result);  // cleared / failed / quit
    // Distance from the player to the bot nearest the view direction
    // (smallest angle); -1 with no bot alive. Bins a shot for waveStats.
    float aimTargetDistance() const;
    // Distance to the bot nearest the crosshair within acos(minCos) of it
    // and not behind a wall or cover, or -1.
    float aimedBotDistance(float minCos) const;
    float meleeWarnT = 0.0f;  // seconds until the next "melee bot behind you" sound (bots.cpp)
    float lgTooFarT = 0.0f;  // HUD: "too far for the lightning" left (s), fireLightning
    // Where shots hit a bot: the middle of the drawn MD3 body (scaled per
    // bot type), or pos for the primitive fallback bots, which are drawn
    // around pos.
    Vec3 botHitCenter(const Entity& b) const;
    // Half height of the hit capsule (0 for primitive bots: one sphere)
    // and the factor on a weapon's hit radius that goes with it.
    float botHitHalfHeight(const Entity& b) const;
    float botHitRadiusFactor(const Entity& b) const;
    WeaponType currentWeapon = WeaponType::RAILGUN;
    bool adsHeld = false;
    // The scope is up: Ghost's sniper, or the railgun in Arena (right
    // mouse button / the pad's ALT; ADS MODE hold or toggle for both).
    bool zoomed() const { return adsHeld && (loadout == Loadout::GHOST || currentWeapon == WeaponType::RAILGUN); }
    bool shootRequested = false;
    bool holdFire = false;  // --fire: trigger held for scripted scenes
    bool shootLightning = false;
    float mouseX = 0, mouseY = 0;
    bool keys[SDL_SCANCODE_COUNT];

    // === Weapons ===
    float railgunCooldown = 0.0f;
    const float railgunFireRate = ArenaWeapons::RAIL_COOLDOWN;
    float lightningCooldown = 0.0f;
    const float lightningFireRate = ArenaWeapons::LIGHTNING_COOLDOWN;
    float lightningRange = ArenaWeapons::LIGHTNING_RANGE;  // grows with lightningLevel; saved, without the map's part
    // How far the beam reaches here: further on a map.
    float lightningReach() const { return lightningRange + (mapArena ? ArenaWeapons::LIGHTNING_MAP_REACH : 0.0f); }
    int lightningChainCount = ArenaWeapons::LIGHTNING_CHAINS;  // overclock can add chains
    float plasmaCooldown = 0.0f;
    float plasmaFireRate = ArenaWeapons::PLASMA_COOLDOWN;  // overclock shortens it
    const float plasmaDamage = ArenaWeapons::PLASMA_DAMAGE;
    std::vector<LightningArc> lightningArcs;
    std::vector<ShockRing> shockRings;
    HitFeel::Shake shake;
    void addShockRing(const Vec3& at, const Vec3& color, float radius);
    void flashScreen(float strength, const Vec3& color, float aberration, bool edge = false);
    void updateEffects(float dt);
    float bossHealthShare(const Entity& bot) const;  // of what it spawned with
    int railgunLevel = 1;   // Ghost runs: the sniper damage level (same shop slot)
    int lightningLevel = 1;

    // === Ghost System ===
    float ghostCooldown = 0.0f;
    bool ghostAmbushActive = false;
    float ghostAmbushTimer = 0.0f;
    float lastKnownPlayerX = 0.0f;
    float lastKnownPlayerZ = 0.0f;
    float ghostEnergy = 0.0f;
    const float SCANNER_COST = GhostRules::SCANNER_COST;
    const float EMP_COST = GhostRules::EMP_COST;
    const float CLOAK_COST = GhostRules::CLOAK_COST;
    const float NUKE_COST = GhostRules::NUKE_COST;
    float scannerCooldown = 0.0f;
    const float scannerMaxCooldown = 15.0f;
    float scannerTimer = 0.0f;
    float empCooldown = 0.0f;
    const float empMaxCooldown = GhostRules::EMP_COOLDOWN;
    float empTimer = 0.0f;
    float empStunTimer = 0.0f;
    float nukeCooldown = 0.0f;
    const float nukeMaxCooldown = GhostRules::NUKE_COOLDOWN;
    float nukePaintTimer = 0.0f;
    float nukeInboundTimer = 0.0f;
    float nukeX = 0.0f;
    float nukeZ = 0.0f;
    float nukePaintOriginX = 0.0f;
    float nukePaintOriginZ = 0.0f;
    float nukeFlashTimer = 0.0f;
    float detectorSwarmTimer = 0.0f;
    float cloakCooldown = 0.0f;
    const float cloakMaxCooldown = GhostRules::CLOAK_COOLDOWN;
    float cloakTimer = 0.0f;
    float cloakSpeedBoost = GhostRules::CLOAK_SPEED;
    int ghostComboCount = 0;
    float ghostComboTimer = 0.0f;
    const float COMBO_WINDOW = GhostRules::COMBO_WINDOW;
    const int COMBO_MAX_LEVEL = GhostRules::COMBO_MAX_LEVEL;
    float comboBonusDamage = 1.0f;

    // === Specials ===
    float nuclearBlastCooldown = 0.0f;
    const float nuclearBlastMaxCooldown = 30.0f;
    float timeSlowCooldown = 0.0f;
    const float timeSlowMaxCooldown = 20.0f;
    float shieldCooldown = 0.0f;
    float shieldMaxCooldown = ArenaWeapons::SHIELD_COOLDOWN;
    float timeSlowTimer = 0.0f;
    float shieldTimer = 0.0f;
    bool hasShield = false;

    // === World ===
    std::vector<Entity> bots;
    std::vector<CoverBlock> coverBlocks; // regenerated per wave (seeded)
    std::vector<Projectile> projectiles;
    std::vector<Particle> particles;
    float arenaSize = 40.0f;
    float baseArenaSize = 40.0f; // reset point for fusion arena shrink
    WaveFusion currentFusion = WaveFusion::NONE;
    float fusionTime = 0.0f;  // seconds into the wave (TIMESHIFT)
    float fusionDisplayTimer = 0.0f;

    // === Scoring ===
    int score = 0;
    int highScore = 0;
    int kills = 0;
    int scoreMultiplier = 1;
    int killStreak = 0;
    float hitFeedbackTimer = 0;
    float waveAnnounceTimer = 0;
    SpecialTips::State specialTip;      // the special that helps right now
    float specialFlash[4] = {0, 0, 0, 0};  // s left of the flash when one gets ready
    bool specialWasReady[4] = {true, true, true, true};
    float stealthHintTimer = 0;       // HUD line explaining stealth bots
    int stealthHintsShown[2] = {0, 0};  // Arena, Ghost (options.cfg)
    float multiplierTimer = 0.0f;
    const float multiplierDecay = 5.0f;
    int comboCount = 0;
    std::vector<KillFeedEntry> killFeed;
    std::vector<DamageNumbers::Number> damageNumbers;  // not saved
    int damageNumberId = 0;
    Mat4 worldView, worldProjection;  // this frame's, for things drawn over the world

    // === Upgrades ===
    int upgradePoints = 0;
    int healthLevel = 1;
    int speedLevel = 1;
    bool showUpgradeMenu = false;
    bool showPerfOverlay = false; // F1 toggle (perf_profiler HUD)
    float killmarkerTimer = 0.0f; // the same for a kill: red and wider
    float hitmarkerTimer = 0.0f;  // crosshair hit feedback (hud.cpp)
    HitDirection::Set hitDirs;    // where damage came from (hud.cpp arcs)
    float lastBotsT = 0.0f;       // seconds with at most LastBots::kMaxLeft bots left (last_bots.h)
    DeathCause::LastHit lastHit;  // the most recent hit (game-over panel)
    float waveStartHealth = 0.0f; // health the player entered the current wave with
    // Tutorial (main menu): no waves, no death, no savegame, no stats.
    bool tutorialActive = false;
    Tutorial::State tutorial;
    int railKillsTotal = 0, lightningKillsTotal = 0;  // registerBotKill, per run
    int specialsUsed = 0;                             // E/R/F activations, per run
    float tutPrevYaw = 0.0f, tutPrevPitch = 0.0f, tutPrevHealth = 0.0f;
    Vec3 tutPrevPos;
    void updateTutorial(float dt);
    void spawnTutorialBot(Tutorial::Action action);
    Tutorial::Keys tutorialKeys() const;
    float viewmodelKick = 0.0f;   // weapon recoil animation (weapons.cpp)
    int upgradeSelection = 0;
    // What Mimic can copy (a Ghost's lightningLevel stays 1).
    Mimic::Levels mimicLevels() const { return {railgunLevel, lightningLevel, healthLevel, speedLevel}; }
    const int maxUpgradeLevel = ArenaWeapons::UPGRADE_MAX_LEVEL;

    // === Power-Ups ===
    std::vector<PowerUp> powerUps;
    float damageBoostTimer = 0.0f;
    // Map mode pickups (map_items.h): this run's copy of the map's items
    // with their respawn clocks, the armor they give, the HUD line.
    std::vector<MapItems::Item> mapItems;
    float armor = 0.0f;
    std::string pickupMsg;
    float pickupMsgTimer = 0.0f;
    float itemSpin = 0.0f;

    // === Bug Effects ===
    float railMissDamage = 0.0f;
    float railMissOwed = 0.0f;  // HP the last miss took; the next hit returns them
    float plasmaOverheatPenalty = 0.0f;
    float lightningBacklashChance = 0.0f;
    float shieldCrashChance = 0.0f;
    int chainBlastLevel = 0;
    bool chainBlastHurtsPlayer = false;
    float scoreMultiplierFloat = 1.0f;
    float scoreDecayRate = 0.0f;
    float phaseFireLock = 0.0f;
    int phaseShiftKills = 0;
    float phaseShiftTimer = 0.0f;
    // Overclock state (overclock_rules.h): rail/sniper damage factor,
    // plasma heat, score leak carry, this shop's two offers (-1: none).
    float railDamageMult = 1.0f;
    float plasmaHeat = 0.0f;
    float scoreLeakCarry = 0.0f;
    int ocOffers[2] = {-1, -1};
    bool ocOffersLoaded = false;  // from the savegame: not rolled again
    void continueRun();           // the saved run, on a clean slate
    void placeSavedBodies();      // on a map: player and bots back where they stood
    bool savedGround = false;     // the save had those places
    unsigned ocUnlockedAtRunStart = 0;  // Unlocks::unlockedMask when the run began
    bool inChainBlast = false;  // a burst kill does not burst again
    void rollOverclockOffers();
    void findEligibleOverclocks(bool eligible[]);  // also counts them into ocEligible
    int ocEligible = 0;      // overclocks that could be offered (shop REROLL)
    int dropChoice = -1;     // overclock picked in the shop's DROP row
    void stepDropChoice(int dir);  // LEFT/RIGHT there; 0 keeps it valid
    // Raise the stakes (stakes.h): levels bought for the next wave, the
    // level the current wave runs at, purchases this run (the price).
    Missions::State missions;       // the run's task and score bonus (missions.h)
    bool missionDoneShown = false;  // done in the wave just cleared: the shop says so
    int waveShots0 = 0, waveHits0 = 0;  // aimed shots of the run when the wave began
    void offerMission(int nextWave);
    void missionDone();
    int surgesLeft = 0;  // of this wave, still to come (surge.h)
    int surgeBots = 0;   // how many bots each brings
    int stakesNext = 0;
    int stakesWave = 0;
    int stakesBought = 0;
    // Bot health and damage factors: the difficulty option and the stakes.
    float botHealthScale() const {
        return difficultyScale(runDifficulty()).health * Stakes::healthScale(stakesWave);
    }
    float botDamageScale() const {
        return difficultyScale(runDifficulty()).damage * Stakes::damageScale(stakesWave);
    }
    // Weapon path (weapon_spec.h): the one taken (0 none) and its level,
    // and the one the shop row shows while none is taken.
    int specPath = 0;
    int specLevel = 0;
    int specChoice = 1;
    int focusBot = -1;       // Focus (weapon_spec.h): the bot the lightning is on
    float focusTime = 0.0f;  // for how long
    float focusLast = 0.0f;  // gameTime of the last beam on it
    bool specOffered() const;
    int specCount() const { return hasLightning() ? WeaponSpec::count(loadout == Loadout::GHOST) : 2; }
    // Masterpieces (masterpiece.h): the ones taken (a bit set), whether the
    // second chance is used up, and the one the shop row shows (0: none left).
    int masters = 0;
    bool masterUsed = false;
    int masterChoice = 1;
    bool masterOffered() const { return Masterpiece::offered(wave); }
    void stepMasterChoice(int dir) { masterChoice = Masterpiece::step(masterChoice, dir, masters, hasLightning(), specCount(), specPath); }
    bool masterOpen() const { return Masterpiece::count(masters) < Masterpiece::MAX && masterChoice != Masterpiece::NONE; }
    bool buyMaster();
    void stormDischarge(const Vec3& at);  // after a lightning kill at `at`
    // Level of a weapon path, first or second (0: not taken).
    int pathLevel(int path) const { return Masterpiece::pathLevel(path, specPath, specLevel, masters); }
    bool buySpec();          // the shop row: takes the path or its next level
    // Bots a rail hit on bots[hitIdx] also reaches (path 1: pierce, 2: arc).
    std::vector<int> railSpecTargets(int hitIdx, const Vec3& at, const Vec3& dir, float range, int path);
    void hitRailSpecTargets(const std::vector<int>& targets, int path, const Vec3& at, float damage);
    // Plasma paths (weapon_spec.h): Seeker steers a bolt, Blast bursts it.
    void steerPlasma(Projectile& bolt, float dt);
    std::vector<int> plasmaBlastTargets(int hitIdx, const Vec3& at);
    void hitPlasmaBlast(const std::vector<int>& targets, const Vec3& at, float damage);
    // TAB / START in the shop. Badly hurt with a point to spend, the first
    // press only moves the selection to FULL HEAL.
    void leaveShop();
    bool healReminded = false;
    void openShopStats();    // starts logging a shop visit (after rollOverclockOffers)
    void finishShopStats();  // closes the shop visit, appends its line

    // === Achievements ===
    AchievementSystem::AchievementProgress achievementProgress;
    bool tookDamageThisWave = false;
    // Run state for the achievements (achievements.h events)
    bool tookDamageThisRun = false;
    int runWeaponMask = 0;   // bit 0 rail, 1 lightning, 2 plasma kill
    int runBossKills = 0;
    std::vector<float> recentKillTimes;  // gameTime of kills in the last second
    void saveAchievements();             // achievements.dat in the data dir
    float achievementPopupTimer = 0.0f;
    std::string achievementPopupText;
    std::string achievementPopupDesc;
    Vec3 achievementPopupColor;
    std::vector<AchievementSystem::ID> pendingAchievements;


    // === Modifiers ===
    ModifierState modifierState;
    std::vector<int> mirrorHits;  // bots to hit back this frame (applyMirrorHits)
    int modifierForce1 = -1;
    int modifierForce2 = -1;
    int dailyOffset = 0;
    // Daily challenge (daily.h): the day this run plays, 0 for any other run.
    int dailyKey = 0;
    int dailyPageKey = 0;      // the day the menu page shows
    bool dailyRecorded = false;
    bool dailyNewBest = false;
    int dailyDraws = 0;        // overclock offers rolled in this shop
    std::vector<Daily::Result> dailyResults;
    // The map of that day ("" = flat arena: another rule, or no
    // recommended map installed), and the rule's line with it.
    std::string dailyMap(int key);
    std::string dailyText(int key);
    const Daily::Rule& dailyRule() const { return Daily::ruleOf(dailyKey); }
    Difficulty runDifficulty() const { return dailyKey ? dailyRule().difficulty : difficultyFromInt(difficulty); }
    float dailyScoreScale() const { return dailyKey ? dailyRule().score : 1.0f; }
    float baseMaxHealth() const { return DEFAULT_MAX_HEALTH * (dailyKey ? dailyRule().health : 1.0f); }
    bool railOnly() const { return dailyKey && dailyRule().railOnly; }
    bool hasLightning() const { return loadout != Loadout::GHOST && !railOnly(); }
    ModifierPlan modifierPlan() const;
    // Draws that shape a run: fixed per day, wave and salt, else random.
    Daily::Rng drawRng(int salt) const {
        return Daily::Rng(dailyKey ? Daily::mix(dailyKey, wave, salt) : (uint32_t)rand());
    }
    void clearDaily() { dailyKey = dailyOffset = dailyDraws = 0; dailyRecorded = dailyNewBest = false; }
    void recordDaily();        // the run ended (death, quit); once per run
    int dailyBest() const;     // of the day being played, with this run
    void renderDaily();


    // === Camera ===

    // === Subsystems ===
    Renderer* renderer_ = nullptr;
    SDL_Window* window_ = nullptr;
    TextRenderer text_;
    MenuTextRenderer menuText_;
    float splashT = 0.0f;  // title card left (s); main.cpp starts it, any key skips it
    SpatialHash* spatialHash = nullptr;
    ParticleSystem* particleSystem = nullptr;
    OverclockManager* overclock = nullptr;
    Md3Library* md3Bots = nullptr;
    EchoSystem* echoSystem = nullptr;
    WaveSystem waveSystem;
    InputSystem inputSystem;
    PlayerSystem playerSystem;
    MenuSystem menuSystem;
};
