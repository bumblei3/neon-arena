# NeonArena — architecture and design notes

Reference for the SDL3 game. Status and open work: [../ROADMAP.md](../ROADMAP.md).

## Source layout

`src/` is sorted by area; includes name the area from `src/`
(`#include "world/map_arena.h"`).

| Folder | What lives there |
|---|---|
| `core/` | `main`, the `Game` class, config, math, savegame, user paths, perf profiler |
| `render/` | renderer, shaders, text, particles, MD3 models, screenshots, image loading |
| `world/` | BSP maps, map mode (movers, items, nav graph), recommended maps, sim map, cover, spatial hash, underwater |
| `ai/` | bot AI and bot spawning, last-bots help |
| `gameplay/` | weapons, specials, Ghost rules, waves, modifiers, overclocks, weapon paths, stakes, difficulty, daily challenge, echo, score, achievements, unlocks, run results, balancing |
| `ui/` | menus, menu font, HUD, shop rows, tutorial |
| `audio/` | sound effects, audio polish, generated music |
| `input/` | keyboard/mouse input, gamepad |
| `sim/` | the headless `--playtest` sim, the automatic player (`--autoplay`: drives the real `Game` through keys and mouse in fixed steps), the wave stats and shop stats log lines |
| `vendor/` | third-party headers (stb_image) |

`Game` is spread over `core/game*.cpp` by subject: `game.cpp` (start, main
loop, update, collisions), `game_runs.cpp` (a run from start to result),
`game_map.cpp`, `game_options.cpp`, `game_tutorial.cpp`, `game_render.cpp`.
The shop is in `ui/shop.cpp`.

`Game` is one class whose member functions are spread over several of
these folders (bots, weapons, specials, HUD, menus, waves ...).

## Architecture

- All game logic is in `Game` class — modules are friend-accessed for free functions
- `g_audio` / `g_music` are globals defined in main.cpp, accessed via extern in game.h
- Particle ECS uses SoA layout (8192 fixed capacity, no realloc)
- SpatialHash is used for bot-player and projectile-bot collision broadphase
- Particle system and spatial hash are heap-allocated in Game::init()
- **New**: `AchievementSystem::AchievementProgress` stored in `Game`, saved with savegame
- **New**: `OverclockManager::useCount` tracks Overclock applications for achievements
- **New**: `EchoSystem::triggerCount` tracks Echo activations for achievements

- Rules that need no game state are pure headers with their own unit test
  (`gameplay/daily.h`, `weapon_spec.h`, `overclock_rules.h`, `stakes.h`,
  `world/map_picks.h`, `ui/shop_rows.h` ...); `Game` applies them, and the
  sim reads the same ones where it models the feature

### Gamepad
- `GamepadInput` owns the one open pad (hot-plug, sticks, rumble);
  `PlayerSystem` reads the sticks in play. In menus `InputSystem` passes a
  button on as the key it stands for on that page (`input/pad_menu.h`), so
  a page handles keys only. In a fight `input/pad_combat.h` says what a
  button does per loadout; `Game::padHeld` is what is held. On-screen hints: `Game::hint(en, de, padEn, padDe)`.

### Daily challenge
- `gameplay/daily.h`: the day key (YYYYMMDD), the rules, the rotation, the
  results file. `Game::dailyKey` is the day being played, 0 in any other run.
- Fixed draws come from `Game::drawRng(salt)`: seeded by day, wave and
  purpose, so what the player does in between does not shift the next one.
  Outside a daily run it falls back to `rand()`.
- A new rule: raise `Daily::RULES`, add a `set(...)` line, and read its
  field where it applies. This changes which rule falls on which day,
  past days on the page included (`SHIFT` moves the rotation).

### Bots on maps
- `MapNav` holds the walk graph and steers; `MapArena::marooned` is the
  last resort for a bot that gets nowhere for 12 s and cannot see its
  goal: back in at a far spawn. Its clock sits in `MapBody`, because
  `NavAgent` starts afresh after every pad flight.

## Ghost kit (StarCraft-style)

This describes the **SDL3 game** only. OpenArena Ghost is
documented in `../../mod/docs/GHOST_REFERENCE.md` (Cloak 5s lump, EMP self-AoE,
Nuke calldown, Detector wave 8; no Scanner, no ambush 2× yet).

Pick **Start Ghost** in the main menu (separate loadout from Arena).

### Weapons
| Weapon | Damage | Cooldown | Notes |
|--------|--------|----------|-------|
| Ghost Sniper | 200 (400 ambush) | miss 1.5s / hit 1.5s / kill 0.8s | Hitscan, RMB ADS, marked targets have wider hit radius |

### Specials (Ghost kit)
| Special | Cost | Cooldown | Effect |
|---------|------|----------|--------|
| Scanner Sweep (G) | 25 | 15s | Ping radius 25m; stealth marked 5s, others 3s |
| EMP Blast (H) | 35 | 25s | Stun 1.5s + wipe enemy projectiles in 15m |
| Tac Nuke (N/I) | 80 | 45s | 1.5s stand-still paint + 4s inbound; trash dies, boss 400 dmg; bots flee |
| Cloak (J) | 40 | 20s | 5s invisible; bots hunt last-known pos; break on shot / damage / 2m / detector |

Arena kit keeps E/R/F (Nuke / Time Slow / Shield) and Rail/LG/Plasma.

### Stealth Bot (Bot Type 5)
- **Spawn**: Wave 6+, every 5th bot
- **Behavior**: Fast, erratic movement, semi-invisible (15% opacity without scanner)
- **Detection**: Scanner mark. Hidden on Ghost minimap until marked.
- **Health**: 60% of Flanker base; about 1.7x its speed (1.4 x 1.2)

### Detector Bot (Bot Type 6)
- **Spawn**: Wave 8+, one per wave (plus on boss waves)
- **Behavior**: Shooter-like, red 12m detection cone
- **Counter**: Reveals cloak, 4s swarm call on the real player position
- Boss Phase 3+ ignores cloak even without a detector

### Ghost loop
- Start with 40 energy, regen 3/s — nuke needs 80, so farm kills first
- Cloak → reposition → sniper (ambush 2×) → kill grants 2s cloak + energy
- Mid-wave climax: stand still, paint laser, bots scatter, nuke lands
- Paint cancels if you move, take damage, or a detector breaks cloak
- Energy is not spent if the ability is on cooldown
