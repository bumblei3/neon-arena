# NeonArena — ROADMAP

> **Last updated:** 2026-12-23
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
   player likes it that way (decided 2026-12-11). Do not retune the
   default against that; harder play is the opt-in DIFFICULTY option
   (NORMAL / HARD). Tune only that and Ghost, one knob per pass, checked
   with `--playtest` per loadout, `--autoplay` and real runs (log so far:
   CHANGELOG.md, "Phase 2 — Balance pass"). What `--realistic` still
   misses: the real player closes in with the lightning gun, so they
   clear waves 1-10 faster (7.5 s, sim 10) and take about 20 damage a
   wave there (sim about 0). That needs a new knob, not new values. Not
   usable for a refit: runs from before the melee fix (PR #17; lines
   without `dmg_melee`), waves with `stakes=` or `daily=`.
2. Lightning gun on maps. In real Arena runs 63-84 % of the beams on
   maps find no bot in reach (flat arena: 44 %), in spite of the TOO FAR
   hint. On hydronex (one run, 2026-12-20) waves 5-7 cost 81-94 damage
   each with only the lightning gun fired; 78 of the 258 were neither
   melee nor shots, in steps of 6 like Backlash (Lightning Chain+ at
   level 3: 6 HP every 1.3 s on target). Nothing points at the map
   itself. To decide: a clearer hint, more reach on maps, or leave it.
3. Railgun zoom in Arena (2026-12-20, after 0.8): not judged in a real
   run yet.
4. Curved surfaces are solid since 2026-12-20: real runs on am_thornish
   or oacmpdm2 would show whether anything snags on them.
5. Weapon paths: Pierce, Fork and Hunter were bought in real runs, the
   plasma paths and Focus not yet. With the automatic player Seeker
   barely helps (20 plasma deaths in 100 runs against 24 without, Blast
   6); real runs decide whether it needs more (`tools/wave_stats.py`,
   "weapon path levels").

**Decided, do not reopen without the player**
- No permanent stat boosts across runs (2026-12-11): they would skew the
  real runs used for tuning. Overclock unlocks carry over instead.
- No coop (removed 2026-12-11, it could not be started); a new one would
  start from scratch.
- The pace rival has no figure in the arena: waves differ from run to run.
- Bots do not ride trains.

**Ideas, not planned**: touch input (only with a mobile port), a full
weapon unlock system, procedurally generated arenas.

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
