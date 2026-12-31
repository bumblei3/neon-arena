# NeonArena — Quickstart

SDL3 + OpenGL 4.3 first-person wave-survival shooter. This is where
NeonArena is developed; the earlier OpenArena mod rests in ../mod/
(overview in ../README.md).

## Run

    ./neon-arena            # menu: Start Arena / Start Ghost / Daily Challenge
    ./neon-arena --ghost    # skip the menu, Ghost loadout
    ./neon-arena --arena-map oa_dm1          # waves on an OpenArena map
    ./neon-arena --arena-map oa_dm1 --ghost  # same with the Ghost loadout
    ./neon-arena --daily 0  # straight into today's challenge (or YYYYMMDD)

`--arena-map` loads `maps/<name>.bsp` from the OpenArena pk3s
(`/usr/share/games/openarena/baseoa` or `NEON_OA_BASE`). Bots route
around walls and up stairs (walk graph built on load), through
teleporters and over jump pads. The map's health, armor, weapons and
quad are pickups (`--view-item N` / `--take-item N` put the camera at
item N for screenshots). Doors open when you (or a bot) come near,
lifts rise when you step on them, buttons open their doors when you
walk into them, and some doors and buttons open when shot; bots ride
lifts and walk through doors that open by themselves. Pits and traps
(the map's trigger_hurt) work: walking stops at the edge of a pit (a
jump still goes over it), and falling onto a pit's death floor costs
25 HP and puts you back on the last safe ground; bots keep off them.
A bot that is cut off from you for 12 s and out of sight comes back in
at another spawn. A run on a map is saved
like one in the flat arena; Continue names the map and loads it.

The main menu also has Tutorial, Options (incl. key bindings) and
Achievements: all 25 with progress, and which overclock each one
unlocks. Three overclocks are open from the start, the other five
unlock with an achievement and stay unlocked across runs.

The main menu's MAP entry picks the map without the command line
(flat arena or any OA map; N toggles the neon look). Ten recommended
maps stand on top, marked EASY, MEDIUM or HARD by how far the sim gets
on them (src/world/map_picks.h). The choice is
saved as `arena_map`/`map_neon` in `neon-prototype-options.cfg`.
`--screenshot <file.png> [--screenshot-frame N]` saves frame N and
quits; `NEON_NO_PVS=1` turns visibility culling off for comparisons.

## Daily challenge

One run setup per calendar day, the same for every try: the rule, the
wave modifiers, the cover, the draws of Chaos and Mimic, and the
overclock offers while the same ones can be offered. Bot aim, drops and
the start point on a map stay random. Eight rules take turns, so each
comes back after eight days:

| Rule | What it changes |
|---|---|
| Sharpshooter | Ghost kit, 3 extra points |
| Made of Glass | half health, double score |
| Double Trouble | two modifiers from wave 3 |
| Map of the Day | one of the recommended maps, the next one each round |
| Rail Only | no lightning, no plasma |
| Moon Walk | Ghost kit, Low Gravity in every wave |
| Hard Day | HARD difficulty, score x1.5 |
| Rich Start | 8 extra points in the first shop |

The page in the main menu shows today's rule, your best try and the six
days before; SPACE after a game over tries the same day again. The other
rules play on the flat arena, and so does the map day when none of the
recommended maps is installed. A daily run leaves the savegame and the
high score alone and cannot be saved: quitting ends the try.
Achievements count. The difficulty is the rule's, not the option's.

## Automatic player

    tests/autoplay_check.sh BINARY          # what CI runs
    NEON_DATA_DIR=/tmp/auto SDL_VIDEO_DRIVER=x11 xvfb-run -a ./neon-arena --autoplay 50 --lives 50

Plays the real game on the flat arena, without sound or a visible window,
30 waves in about half a second to two seconds. Options: `--ghost`, `--waves N`, `--start-wave N`,
`--lives N` (gets up again, so that late waves are measured too),
`--seed N` (the same seed plays the same run), `--style
lightning|mixed|plasma`, `--spec N` (weapon path to buy, -1 none), `--masterpiece N` (save for it, 0 none, 99 all it can), `--skill F` (1 is very good; 0.2 is close to a
real player with lightning), `--arena-map NAME` (plays on an OpenArena
map and walks its nav graph, as the bots do, to bots out of sight and to
health under half; `NEON_AUTO_DEBUG=1` prints its path once a second).
It wants a `NEON_DATA_DIR` of its own and
refuses to start without one. One `AutoRun:` line per run; the waves are
in `neon-wave-stats.log` there, for `tools/wave_stats.py`. `AutoStuck:`
lists the bots left when a wave did not end in three minutes (exit
code 2).

## Visual check

    python3 tests/visual_check.py

Screenshots fixed scenes under Xvfb (menus, each weapon firing, Ghost,
looking down/up/right, oa_dm1 with and without the neon look), checks
that none is blank and that mouse pitch is not inverted, and writes
`build/visual-check/contact.png` to look over. Runs in CI too (artifact
neonarena-game-visual-check). Scene options, usable by hand:
`--arena` (Arena run on the flat arena, no menu), `--look <dx> <dy>`
(turn like a mouse motion, dy > 0 = down), `--weapon 1..3`, `--fire`,
`--upgrades` (open the wave-clear shop), `--overclock 0,0,5` (buy
overclocks by id at the start, ignoring the locks), `--options`,
`--map-select`, `--achievements`, `--daily-page` (open that menu page),
`--start-wave N` and `--upgrade-levels N` (flat arena only), `--spec
PATH[,LEVEL]` (start with a weapon path), `--masterpiece N` (start with
one: 1 storm, 2 second chance, 2 + path a second path),
`--hurt-zone N` (drop into the map's trigger_hurt N), `--view-mover N`
/ `--ride-mover N` (look at map mover N, a door, lift or button, or
stand on it), `--view-liquid N` / `--swim-liquid N` (look at liquid N
or float in it), `--tutorial` / `--tutorial-step N` (start the tutorial,
or at step N).
The default binary is `build/neon-arena`; for another build dir pass
`--binary build-sdl3/neon-arena`.

## Playtest stats

Every wave appends one `WaveStats:` line to `neon-wave-stats.log` in
the data directory (see below): result (cleared/failed/quit/skipped), time,
kills, downs, damage taken (and by kind: melee/shot/other), kills
without a weapon hit (`kills_noshot`: nukes, chain reaction), the
specials used (`specials=nuke:1,timeslow:2`), and per weapon the shots
and hits in three distance bands (near <= 15, mid <= 50, far) to the
bot nearest the crosshair. The sim uses no specials, so discount waves
that show them. `stakes=N` marks a wave made harder in the shop (RAISE
THE STAKES), `daily=RULE` one of a daily challenge; leave both out when
fitting the sim. Each visit to the wave-clear shop adds a `ShopStats:`
line: the overclocks offered, what was bought (`oc:` for overclocks,
`drop:` for removed ones),
the points before and after, and the seconds spent there. Summarize
both and get an `--accuracy` value for the sim:

    python3 tools/wave_stats.py --loadout ghost


Needs: SDL3, SDL3_mixer, GLEW, OpenGL 4.3 driver (Mesa is fine),
PulseAudio for sound (falls back silently without it). For the tools
additionally zlib.

Prebuilt packages come from CI (`game` workflow, .github/workflows/game.yml):
Linux tarball and AppImage, a Windows artifact with neon-arena.exe,
the runtime DLLs and the tools (neon-tools, neon-bsp-info,
neon-bsp-view) beside them, and a Windows installer
(neonarena-<version>-windows-setup.exe, sources in
installer/).

## Controls

Keys can be rebound in Options > Key bindings (0 there restores the
defaults). The fixed extra keys (Q, 4, N) work besides the bindings.

Arena:
- WASD/arrows move, mouse aim, LMB fire, 1/2/3 or wheel weapons
  (Railgun/Lightning/Plasma; Q also picks Lightning), SHIFT sprint,
  CTRL crouch, SPACE jump
- Lightning needs no aim: it hits the nearest bots in reach. A ring round
  the crosshair shows that one is, grey that the one aimed at is too far
- Specials: E Nuclear Blast (every 30 s; drones die, a boss takes 400),
  R Time Slow, F Shield
- Wave-clear shop: UP/DOWN select, ENTER buy, TAB next wave. It stays
  open while you have points left; once they are spent, the next wave
  starts after 3 s. Besides the upgrades and the two overclock offers it
  sells FULL HEAL and NEW OFFERS (1 point each), RAISE THE STAKES (a
  harder next wave for more score, from 2 points, 1 more each time) and
  DROP (remove an overclock, LEFT/RIGHT picks which, 3 points). At half
  health or less TAB stops at FULL HEAL once; press it again to go on.
- Missions: from wave 2 on the shop and a line at the top name a task for
  the run. Each one done pays 10 % more score for the rest of the run;
  SCORE BONUS in the shop sells the same for 5, 10, 15, ... points.
- From wave 20 on most Arena waves come in two surges: with three bots
  left, as many again arrive.
- Masterpiece: from the shop after wave 11 on, up to three in a
  run for 15, 30 and 45 points, LEFT/RIGHT picks: THUNDERSTORM (lightning kills discharge into the bots
  around), SECOND CHANCE (one deadly hit leaves half health) or a PATH
  (another weapon path at full level).
- Weapon path: one per run, three levels for 2, 4 and 6 points.
  Lightning after wave 9: LG Fork (jumps on to 1-3 more bots, half
  damage) or LG Focus (stays on one bot, up to double damage).
  Plasma after wave 9: PL Seeker (bolts steer towards bots ahead) or
  PL Blast (each impact also hits bots within 4 units, 30-60 % damage).
  Railgun after wave 9: Pierce (hits the bots behind) or Arc (jumps to
  bots nearby). Ghost sniper after wave 3: Hunter (reloads faster after
  hits) or Saboteur (a kill stuns the drones around it).
- Difficulty is in the options: EASY (default), NORMAL, HARD.
- EFFECTS in the options: REDUCED takes out the view shake and weakens
  flashes. COLOR AID shifts colours for a red or green weakness, HUD SIZE
  makes the displays in the corners larger.
- The numbers over a hit bot are the damage it took; fast hits add up,
  kills are red.

Ghost (StarCraft-style kit):
- G Scanner, H EMP, N/I Tac Nuke, J Cloak, RMB ADS scope; 1 or 4 sniper

Gamepad, in a fight (defaults):
- left stick move, pressed: sprint until it is let go; right stick aim,
  pressed: crouch on/off
- RT or A fire, B jump, d-pad left/right weapons, START pause (next wave
  once this one is cleared), BACK pause
- LT: ADS for Ghost, the beam with Arena's Lightning Gun (as the right
  mouse button)
- Arena specials: X Nuclear Blast, Y Time Slow, RB Shield
- Ghost: X Scanner, Y EMP, RB Tac Nuke, LB Cloak

Shop: d-pad select, A buy, START next wave. Menus: left stick or
d-pad select, A choose, B back; LB/RB page through maps and
achievements, X neon look on the map page. Paused: START on, Y main
menu. Game over: START retry, Y or BACK main menu (not A or B, which
fire and jump). A pad can be plugged in at any time; the hints on screen follow
the device used last.

Options, KEY BINDINGS has two lists, left/right switches: KEYBOARD and
GAMEPAD. On the second, A and then the new button binds it, LT, RT and
paddles too; a button already taken trades places. START or BACK cancels,
Y resets the list. START and BACK themselves, the sticks and the menu
buttons are fixed. If Y fires or jumps, only BACK leaves the game-over
panel.

Both:
- ESC pause (saves the run; Continue in the menu),
  Q in the pause menu back to the main menu,
  F11 / Alt+Enter fullscreen
- F1 performance overlay: FPS actually shown and the work time per
  frame (update + render, without the pacing wait). Frames are paced
  to the monitor's refresh rate (60, 144, 200 Hz ...).
- Music adapts to the fight: layer intensity follows alive bots/boss,
  reverb widens in large arenas, boss waves play the BOSS scene
- Options, savegame, highscore, daily results, past runs, achievements and the wave
  stats log live in the per-user data directory: `~/.local/share/neon-arena/` on
  Linux, `neon-arena` in `%APPDATA%` on Windows; `NEON_DATA_DIR`
  overrides it. Files from older versions in the working directory are
  copied there on first start (the old ones stay).
- A waves.json in the working directory overrides waves (written by
  the neon-tools wave editor): bot count, boss/minions, modifiers, HP
  and speed factors per wave. Other fields in it are ignored.

## Build from source

Linux: distros ship no SDL3_mixer package (and some no libsdl3-dev), so
build both once into `~/.local/opt/neon-sdl3`, the same branches CI uses:

    scripts/setup-sdl3-local.sh

CMakeLists.txt, tools/CMakeLists.txt and tests/run_tests.sh pick that
prefix up automatically, and the binary finds the libraries via RPATH
(no LD_LIBRARY_PATH needed). Then:

    cmake -S . -B build-sdl3 -DCMAKE_BUILD_TYPE=Release
    cmake --build build-sdl3 -j$(nproc)
    build-sdl3/neon-arena

Any build dir name works; CI and `tests/visual_check.py` use `build/`.

An existing build dir configured against another SDL3 needs its cached
paths dropped once: `cmake -S . -B build -U CMAKE_PREFIX_PATH -U 'SDL3*'`.

Runs natively on Wayland and on X11 (the startup log prints
`Video driver: wayland|x11`); `SDL_VIDEO_DRIVER=x11` is no longer needed.

Tools (neon-tools, neon-bsp-info, neon-bsp-view), from the
game folder:

    cmake -S tools -B build-tools
    cmake --build build-tools -j$(nproc)

Windows (MSVC, dependencies via the vcpkg manifest in this folder):

    cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
    cmake --build build-win --config Release
    build-win\Release\neon-arena.exe --playtest 20   # headless smoke test

Tests: `bash tests/run_tests.sh` from the game folder.
Headless balance sim: `./neon-arena --playtest 20` (Arena) or
`./neon-arena --playtest 20 --ghost` (Ghost sniper sim).
`--max-deaths N` runs until N deaths instead of the default 1 (one
death ends a solo run, as in the game), so
longer curves can be measured (`--playtest 50 --max-deaths 10`).
`--modifiers` additionally models eight of the 15 wave modifiers
(SPEED_BOOST, SHIELD, REGENERATION, SPLITTER, FROST, FRENZY, VAMPIRE,
TIMELAPSE — including their fusions) — without it the sim is
optimistic from wave 12 onward. `--force-mod 0xNN` forces a modifier
mask for every wave instead of using the curve (0x01 SPEED_BOOST,
0x02 SHIELD, 0x04 REGENERATION, 0x08 SPLITTER, 0x10 FROST, 0x20 FRENZY,
0x40 VAMPIRE, 0x80 TIMELAPSE) — useful for isolated balance tests.
`--mimic damage|range|health|speed` gives the drones the strongest Mimic
copy of that upgrade in every wave from 5 on (an upper bound; the game
has Mimic in single waves).
`--arena-map <name>` runs the sim on an OpenArena map (walls, sight
lines, bot paths; `--realistic` for the human-like aim and reaction
preset: `--accuracy 80 --reaction 1.25 --kite-speed 0`, refit
2026-12-18 to real runs (CHANGELOG-archive.md), any of them given
as well overrides it; `--reaction S` is the time to line up each new
target, `--kite-speed V` how fast the player backs away from close bots,
`--spec 1|2` buys that weapon path as soon as it can,
`--no-items` ignores the map's pickups). `--playtest-ghost N` is short
for `--playtest N --ghost`. A wave whose bots cannot reach the player in 120 s ends there
and counts as cleared; the report then shows how many waves timed out
and `Max Wave w/o Timeout`, the last wave before the first timeout,
which is the number to trust on that map. `NEON_SIM_DEBUG=1` prints
where the player and the bots left were at each timeout;
`NEON_SIM_SEED=n` runs another fixed seed (a single map run is chaotic:
compare sums over a few seeds). The sim does not know the daily rules.

## Known limits

- A continued map run starts with doors, lifts and trains at rest.
- Rotating map parts (the fans on pxlfan and fan) turn, but collide as
  compiled (their solid part is the hub); bots do not ride trains.
- Curved surfaces are drawn but not solid (Q3 patch collision is not
  modelled): shots and bodies pass through where no brush backs them.
- Bots use the OpenArena MD3 models when the OA data is installed,
  primitive shapes otherwise. Menus use a baked Orbitron Bold atlas
  (assets/fonts/); HUD text uses a 5x7 bitmap font. Without the atlas
  next to the binary the menus fall back to the bitmap font.
- Status and plans: ROADMAP.md; what was done and why: CHANGELOG.md
  (up to version 0.8: CHANGELOG-archive.md).
