# NeonArena — ROADMAP

> **Last updated:** 2026-12-16
> **Status:** NeonArena is developed here, in `game/` (until 2026-12-11
> `prototypes/sdl2-gl3`; releases are the `proto-v*` tags, version in `VERSION`). The OpenArena
> mod in `../mod/` has stayed at v0.91.
> This file holds only the current state and what is open. Everything
> done, with its numbers and reasons, is in [CHANGELOG.md](CHANGELOG.md);
> design notes (architecture, Ghost kit numbers) in
> [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## At a glance

**Plays today**
- Arena and Ghost loadouts, endless waves with modifiers, fusions,
  bosses (four phases), upgrade shop with two overclock offers (a buff
  with a drawback) per wave, overclocks unlocked by achievements across
  runs (achievements page in the menu), weapon paths (one per
  run: railgun Pierce / Arc, lightning Fork / Focus or plasma Seeker /
  Blast after wave 9,
  sniper Hunter / Saboteur after wave 3), echo, savegame (also on
  maps), achievements,
  tutorial. Arena specials E/R/F (Nuclear Blast: drones die, a boss
  takes 400), Ghost specials G/H/N/J. All of it
  plays on a gamepad too.
- Daily challenge (main menu): one of eight rules a day, the same
  modifiers, cover and shop offers for every try, best result and the
  last days kept in `daily.dat` (gameplay/daily.h). One rule plays on
  the map of the day.
- Missions (one at a time, each done one pays 10 % more score) and a
  score bonus in the shop for spare points (gameplay/missions.h); damage
  numbers on every hit; all ten fusions take turns from wave 9 on.
- Results after a run: hits per weapon, worst damage, the last ten runs
  of the same kind (`runs.dat`, gameplay/run_results.h).
- Pace rival: the best run of the same loadout, difficulty and map is
  the yardstick; the HUD shows time and score against it at each wave,
  RIVAL BEATEN when a run gets past it (`rival.dat`, gameplay/rival.h).
- Flat neon arena, or any of the 85 OpenArena maps (MAP in the main
  menu, ten recommended ones on top with a level, world/map_picks.h;
  `--arena-map NAME`): BSP rendering with textures, Q3 movement
  and collision, bots routing on a nav graph (walk, drop, leap, jump
  pad, teleporter, lift edges; unstick hop), jump pads, teleporters,
  pickups, doors / lifts / buttons (bots press them too), bobbing
  platforms and trains, water / slime / lava (swimming,
  drowning, underwater view), pits and traps (trigger_hurt: a fall
  puts you back at a spawn for 25 HP), help finding the last bots of
  a wave.

**Open, by value**
1. Wave difficulty. **The flat Arena stays easy on purpose**: the
   player likes it that way (decided 2026-12-11, after a run to wave 38
   with most waves cleared in 5-35 s). Do not retune the default
   against that. Harder play is the opt-in DIFFICULTY option (NORMAL /
   HARD). Map runs since the melee fix are easy too (mostly 2-35 damage
   a wave; two Arena deaths early on oa_reptctf11 and ps37ctf).
   `--realistic` was refit to them on 2026-12-18 (accuracy 80, reaction
   1.25, kite speed 0; CHANGELOG.md). What it still misses: the real
   player clears waves 1-10 in 7.5 s (sim 10) and takes 20 a wave there
   (sim about 0): they close in with the lightning gun. Four of five
   flat Arena deaths came 0.5-2.3 s into a wave: two before the bots'
   first-attack delay, the rest from waves spawning against a near wall
   (fixed 2026-12-18, gameplay/spawn_arc.h). Runs from before the melee fix
   (PR #17; lines without `dmg_melee`) are not usable.
   Waves 21 and 26 (Swarm in a shrinking arena) have 22 bots instead of 30
   since 2026-12-16; measure further changes with `--autoplay`.
2. Curved surfaces (Q3 patches) are drawn since 2026-12-19 but not solid:
   where no brush backs a curve, shots and bodies pass through it. Patch
   collision (Q3 CM_GeneratePatchCollide) would close that; worth it if
   real map runs show it. Fans turn since 2026-12-19 (drawing only, the
   hub collides as compiled). Bots do not ride trains on purpose.
3. Ghost against tanks on maps (was "bots that hang on maps"): no bot is
   stuck any more in the timeouts traced. The rest were the sim's player
   (fixed 2026-12-17) and, all Ghost, long fights: in each of the six
   Ghost timeouts left the player spent 40-74 of the 120 s running to
   health items under half health, with one tank (type 2, a few hundred
   HP) left that the sniper wears down slowly. Whether that is too long
   for a person: real Ghost runs on maps. Not to be tuned on the sim's
   health policy. A bot cut off for 12 s comes back in at another spawn
   (`MapArena::marooned`).
4. Upgrade points: a real run (2026-12-12, wave 32) had everything bought
   by wave 9 and ended with 278 points left; FULL HEAL and NEW OFFERS
   were not enough. Since then the shop also has RAISE THE STAKES (a
   harder next wave for more score, price +1 each time) and DROP (remove
   an overclock, 3 points). Next real runs: check with
   `tools/wave_stats.py` ("point sinks") that they get used. For the
   refit, leave out waves with `stakes=`.
5. Weapon paths in real runs: plasma has two since 2026-12-17 (PL Seeker,
   PL Blast), lightning since 2026-12-16. With the automatic player Blast
   cuts plasma deaths from 24 to 6 in 100 runs; Seeker barely moves them
   (20), because that player already hits 92 % of its bolts. Real runs
   decide whether Seeker needs more (`tools/wave_stats.py`, "weapon path
   levels").
6. Phase 2 balance pass and milestones 4-6 below.

**Run and check**
- Play: `build-sdl3/neon-arena [--arena-map oa_dm7] [--ghost]`.
- Automatic player: `--autoplay N` plays the real game on the flat arena
  (README-quickstart.md, "Automatic player"); on maps with `--arena-map
  NAME` since 2026-12-18 (on oa_dm7 it still stops in some runs below
  tanks on the highest ledges).
- Sim: `--playtest 15 --realistic --arena-map MAP [--ghost]`, with
  `NEON_SIM_SEED=n` for other seeds and `NEON_SIM_DEBUG=1` for the
  stuck bots of each timed-out wave (`TIMEOUT` lines).
- Daily challenge: `--daily YYYYMMDD` (0 = today), `--daily-page`. Its
  waves carry `daily=RULE` in the log; leave them out of a refit.
- Real runs: one `WaveStats:` line per wave and one `ShopStats:` line
  per shop visit (offers, purchases, points left, time) in
  `~/.local/share/neon-arena/neon-wave-stats.log` (damage split into
  melee / shot / other); `tools/wave_stats.py` reads both.
- Frame spikes: `NEON_SPIKES=1` logs frames over 40 ms.
- Tests: `cd tests && ./run_tests.sh` ("=== ALL TESTS PASSED ===").
- Headless: xvfb-run with `SDL_VIDEO_DRIVER=x11`, `WAYLAND_DISPLAY`
  unset, `NEON_DATA_DIR` pointing elsewhere so tests do not touch the
  user's options, scores and log.

## Open work

- [ ] **Phase 2 — Balance pass**: one knob per pass, checked with
  `--playtest` per loadout and against real runs. Where it stands:
  game and sim share one HP curve (`botHealthMultiplier`, 6 %/wave),
  `kBossHealthMult` 1.0 and the 15-bot wave cap; the sim models
  modifiers (`--modifiers`), aim (`--accuracy`) and real-run behaviour
  (`--realistic`). Real runs (2026-12-11): flat Arena easy, which is
  kept on purpose (the player likes it); the maps easy too; Ghost hard.
  `--realistic` refit 2026-12-18. Next: tune only opt-in difficulty and Ghost (see
  "At a glance", item 1). Full log: CHANGELOG.md, "Phase 2 — Balance pass".

### Milestone 4: Input & Controls ✅ DONE (touch deferred)
- [x] Gamepad detection (SDL3 Gamepad API)
- [x] Gamepad input mapping (sticks/buttons)
- [x] Aim assist for controllers
- [x] Haptic feedback (rumble on fire)
- [x] Menus on the pad (input/pad_menu.h, 2026-12-16)
- [x] Pad buttons can be rebound (input/pad_combat.h, 2026-12-16)
- [ ] Touch input (future: mobile port consideration)

### Milestone 5: Content & Progression 📋 PLANNED
- [ ] Full weapon unlock system
- [x] ~~Perk/upgrade persistence across sessions~~: replaced by overclock
  unlocks across runs (Phase 1z12); permanent stat boosts ruled out
  2026-12-11, they would skew the real runs used for tuning
- [ ] Multiple arena maps (procedural generation)
- [x] Boss variety: boss waves take turns (`bossKindForWave`, ai/juggernaut.h).
  Done: Warden (the old four-phase shooter, wave 5, 20, ...), Juggernaut
  (charger, wave 10, 25, ...), Hive (summoner, wave 15, 30, ...). The sim
  (`--playtest`) runs the same Juggernaut and Hive state machines;
  over 8 seeds the rotation is as easy as Warden-only (see CHANGELOG).
- [x] Wave modifier system (fusion effects)
- [x] Rival ghost integration (compete vs recorded runs): a pace rival
  (2026-12-18, gameplay/rival.h), no figure in the arena: the player chose
  that, as the waves differ from run to run
- [ ] ~~Full coop features~~ — coop removed 2026-12-11 (could not be
  started); a new coop would start from scratch

### Milestone 6: Polish & Release 📋 PLANNED
- [x] Proper menu system: options, help/credits (Phase 3b), map select
  (map mode stage 4), achievements page (Phase 1z13)
- [x] Options: accessibility done: reduced effects, color aid, HUD size; also: audio volumes (Phase 1g),
  bloom (1b), fullscreen, key and pad bindings (1w, 1v)
- [x] Localization DE/EN for menus, HUD, shop and announcements, with
  umlauts since 2026-12-17 (logs stay English)
- [x] Fusions: every one has its effect, all ten take turns (wave_config.h)
- [x] Missions per run and a score bonus to buy (missions.h)
- [x] Main menu background (animated arena preview)
- [x] Splash screen: a title card at start (2026-12-17, ui/splash.h), any
  key skips it; the intro to the game is the tutorial
- [x] Icon + desktop integration (`neon-arena.desktop`, icons in
  `assets/`, used by the AppImage and the Windows installer)
- [x] Packaging: AppImage, Windows installer (Setup.exe)
