# NeonArena — ROADMAP

> **Last updated:** 2027-01-01
> **Status:** NeonArena is developed here, in `game/` (until 2026-12-11
> `prototypes/sdl2-gl3`; releases are the `proto-v*` tags, version in `VERSION`). The OpenArena
> mod in `../mod/` has stayed at v0.91.
> This file holds only the current state and what is open. Everything
> done, with its numbers and reasons, is in [CHANGELOG.md](CHANGELOG.md)
> (up to 0.8: [CHANGELOG-archive.md](CHANGELOG-archive.md));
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
  sniper Hunter / Saboteur after wave 3), up to three masterpieces to save for from
  wave 11 on (gameplay/masterpiece.h), echo, savegame (also on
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

**Watch in the next real runs** (`tools/wave_stats.py`)
1. Specials: 8 uses in 227 Arena waves, none in 64 Ghost waves before the
   named boxes and tips of 2026-12-23. Do they get used now (`specials=`)?
2. Lightning gun on maps: 55 % of the beams in waves 1-7 on hydronex found
   no bot with the ring round the crosshair, 82 % the run before
   (`lg_shots`, `lg_hits`).
3. Not judged in a real run yet: railgun zoom in Arena, solid curves
   (am_thornish, oacmpdm2), the plasma paths and Focus. With the automatic
   player Seeker barely helps (20 plasma deaths in 100 runs, 24 without,
   Blast 6).
4. The masterpiece (`master:` in the ShopStats lines): is it bought, which
   one, and are there still points left over after it?
5. The second surge from wave 20 on (gameplay/surge.h): more fight per shop
   visit, or a drag?

**Open**
1. Wave difficulty, only for HARD and Ghost: one knob per pass, checked
   with `--playtest` per loadout, `--autoplay` and real runs (log so far:
   CHANGELOG-archive.md, "Phase 2 — Balance pass"). `--realistic` misses
   that the real player closes in with the lightning gun: they clear waves
   1-10 faster (7.5 s, sim 10) and take about 20 damage a wave there (sim
   about 0). That needs a new knob, not new values. Leave out of a refit:
   lines without `dmg_melee` (before PR #17), waves with `stakes=` or
   `daily=`.
2. Automatic player on maps: still stuck in some runs, on oa_dm7 (5 of
   14), am_galmevish (3 of 10) and oa_dm2 (3 of 14), at different places.
   `AutoStuck` lines name the bots and the doors and lifts nearby.

**Decided, do not reopen without the player**
- The flat Arena stays easy on purpose (2026-12-11); harder play is the
  opt-in DIFFICULTY option (NORMAL / HARD).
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
