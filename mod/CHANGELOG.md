# Changelog

All notable changes to NeonArena will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- `tests/balance_chunks.py` + `tests/test_durations.txt`: simuliert die CI-Chunks (4 Slots) mit gemessenen Laufzeiten und kann sie neu verteilen; jede Parallel-Zeile der Suite meldet die Laufzeit des Tests.
- Ghost G13 Playtest-Daten: pro Wellenende eine `GhostStats:`-Zeile je menschlichem Ghost in `games.log` (Kit, Wellenzeit, Kills/Tode, Rail-Treffer, Ambush, Cloak-Uptime, Energie Schnitt/Minimum/Cap, Einsätze und Energie je Fähigkeit, Lockdown-Treffer/Fehlschüsse, EMP-Stuns, Detector-Reveals, Cloak-Bruchgründe) plus `GhostWave:`-Kopf; `tools/ghost-stats.py` wertet pro Kit aus (`--waves`, `--json`, `--selftest`). Test 127 (`g_ghost_statstest`) pinnt die Zeile.

### Fixed
- Testsuite: der Parallel-Runner wartete immer auf den ältesten laufenden Test statt den ersten freien Slot nachzubelegen — ein 240-s-Test am Chunk-Anfang blockierte das Nachstarten. Mit `wait -n` sinkt der langsamste build-mod-Chunk von 391 s auf 240 s Testzeit (~2,5 min pro CI-Lauf).
- Testsuite: der CVar-Reset vor jedem Test lief nie (`+exec` mit absolutem `/tmp`-Pfad → `couldn't exec`) und hätte als `+exec` die `+set` des Tests überschrieben (die Engine wendet `+set` vor, `+exec` nach den Configs an). Die Reset-Werte werden jetzt als `q3config_server.cfg` des Tests geschrieben, die vor dem erneuten Anwenden der `+set` geladen wird.
- Testsuite: alte Symlinks aus einer früheren Suite-Version ließen lokal 10 Tests im echten `~/.openarena/neonarena` laufen (Configs, Logs; Test 2 löschte dort `neonwave_records.dat`). Der Runner ersetzt solche Links und verweigert den Start, wenn das Test-Spielverzeichnis auf das echte zeigt.
- Testsuite: Test 9 und 9b bekamen denselben Server-Port; die Engine wich auf Nachbarports aus, parallel liefen dann Tests gegeneinander.
- Ghost Multiscan: der 2-s-Damage-Bonus (+60 % Rail) wirkte nie — er wurde vor dem Basisschaden auf einer uninitialisierten Variable gerechnet und dann überschrieben. Toter Zoom-Bonus (`ghostSnipe`, nie gesetzt) entfernt.
- Ghost-Logzeilen `EMP cast` und `nuke detonated` endeten mit einem wörtlichen `\n` statt Zeilenumbruch.
- `GHOST_LOADOUT_ANALYSIS.md`: Multiscan stand auch bei Infiltrator/Saboteur (im Code Spectre-only), Nuke-Kosten 80 statt 85.

### Changed
- CI: engine-quake3e baut nur noch, wenn sich `patches/**` oder der Workflow ändern (plus Tags, wöchentlich und manuell) statt bei jedem Push — der Patch war seit September unverändert, trotzdem lief der Build (inkl. knapper macOS-Runner) bei jedem Commit, 34 von 100 Läufen wurden von der Concurrency abgebrochen. Quake3e ist auf einen festen Commit gepinnt (`QUAKE3E_REF`) statt `HEAD` zu klonen. build-installer nimmt die Engine-Run desselben Commits, sonst die letzte erfolgreiche auf main.
- CI: build-mod überspringt reine Prototyp-Pushes (`prototypes/**`); der Prototyp hat seinen eigenen Workflow.
- CI: apt-Steps in allen Workflows (build-mod, engine-quake3e, prototype-gl3, build-installer) mit Retry-Loop (3 Versuche, Backoff 15/30/45 s) und `Acquire::Retries=5` gehärtet — ein hängender Runner-apt-Step killte sonst den ganzen Build.
- CI: Test-Matrix-Chunk 6 (32 Tests) in zwei Chunks 6/7 zu je 16 geteilt — halbiert die Laufzeit des critical-path-Chunks der Matrix.
- CI: `test-full` läuft wöchentlich (Mo 03:00 UTC) statt täglich — `build-mod.yml` testet bereits bei jedem Push/PR in Chunks.
- CI: Test-Jobs cachen den openarena-Baum (ioq3ded + Daten, ~9 MB) statt pro Lauf apt — apt läuft nur noch bei Cache-Miss; build-linux installiert kein openarena/xvfb mehr (baut nur QVMs).
- CI: Engine überspringt reine Doku-Pushes (`paths-ignore: **/*.md`, wie build-mod); Chunk-Log-Artefakte nur noch 7 Tage statt 30.
- CI: Token-Rechte auch in prototype-gl3/test-full auf `read-all` eingegrenzt; Release-Assets pollt bis zu 10 min auf die drei Engine-Artefakte (macOS-Queue).
- CI: Installer/Release-Assets warten auf die Engine-Artefakte statt auf den kompletten Engine-Lauf (macOS-Queue verzögerte sonst den Resolve-Schritt bis zum Failure).
- CI: build-installer und release-assets beziehen die baseoa-Pakete aus demselben openarena-Baum-Cache statt per apt (apt nur bei Miss).
- CI: test-full nutzt denselben openarena-Baum-Cache wie die build-mod-Test-Jobs (apt nur bei Miss, Build-Tools separat).
- CI: Alle apt-Versuche in Workflows mit `timeout` + Acquire-Timeouts begrenzt (ein hängender apt-Lauf fraß einen build-mod-Chunk-Job 25 min bis zum Timeout, Run 47835438013); Test-Dependencies-Step prüft Erfolg hart nach den Retries.
- CI-Review: Installer läuft nur nach main-build-mod-Läufen (PR-Läufe haben kein Engine-Artefakt), doppelter Engine-Release-Schritt entfernt (`release-assets.yml` ist alleiniger Owner der Release-Assets), Token-Rechte auf `read-all` eingegrenzt (`contents: write` nur noch im Release-Job).
- CI: build-mod läuft mit 12 timeout-balancierten Chunks statt 8 (max. Chunk-Timeoutsumme 1170s → 780s; gemessen 11m49s sequenziell → 8m10s bei 8 Chunks).
- CI: build-mod-Chunks timeout-balanciert (max. Chunk-Timeoutsumme 1500s → 1140s) und reine Doku-Pushes/PRs überspringen build-mod (`paths-ignore: **/*.md`).
- CI: Setup.exe-Smoke-Test in `build-setup-exe` und `release-assets` — Silent-Install nach `C:\\NeonArenaSmoke`, Layout-Check der installierten Dateien und Start-Smoke der Engine (muss ohne Frühabsturz laufen); ersetzt den manuellen Windows-Klicktest für den Install-Pfad.
- CI: `build-installer` packt die frischen PK3s aus dem `neonarena-mod`-Artefakt des auslösenden build-mod-Laufs (package-Job läuft jetzt bei jedem Push) statt der committeten `dist/`-PK3s vom v0.82-Stand; `dist/*.pk3` aus dem Repo entfernt und gitignored.
- CI: `verify_catalog.py` prüft zusätzlich CI-Matrix-Abdeckung (build-mod-Chunks vs. ALL_TESTS), Registrierung aller per `+set` gesetzten Test-Hook-CVars und Reset-Coverage archivierter CVars.

### Added
- CI: `release-assets.yml` hängt Portable-Zip, Setup.exe und die drei Engine-Archive automatisch an Tag-Releases (aus den Release-PK3s + Engine-Artefakten desselben Commits); `engine-quake3e` baut jetzt auch auf `v*`-Tags. Damit ist das v0.91-Release komplett.
- 12 Test-Hook-CVars (autopick, botasplayer, codex, dashforce, fakecombo, fakekills, hardcore, maxwave, perkforce, perkr, rageforce, wardenforce) in `gameCvarTable` registriert.
- Ghost: Cloak-Drain per CVar `g_ghost_drain_amt` tunebar (Default 5/s wie bisher) — Balance-Zahlen lassen sich jetzt ohne QVM-Rebuild im Playtest variieren; Test 122.
- Test-Grundlage für Ghost-EMP-Kosten: `g_ghost_emptest` Cvar + EMP-Kosten-Log beim Cast; EMP-Kosten/CD je Loadout in `GH_EmpCostAndCd()` extrahiert.

### Fixed
- Ghost: Detector-Turret-Rotation ist jetzt zeitbasiert (40°/s über level.time-Delta) statt fest +2° pro Frame — vorher hing die Scan-Geschwindigkeit an der Server-Framerate.
- Ghost: Spawn-Energy wird ans Server-Maximum (`g_ghost_energy_max`) geklemmt — vorher konnte z. B. Spectre mit 90 spawnen, wenn ein Server max=50 setzte; Test 125.
- Ghost: Saboteur-Lockdown-Miss-Refund erstattete volle 50 Energy statt der gezahlten 35 (Energie-Exploit per Dauercast ohne Cooldown). Refund nutzt jetzt den beim Cast gespeicherten Betrag (`gh_lockPaid` + `GH_LockCost()`-Helper); Tests 123/124.
- Tests 109 und 114 waren No-Op-Duplikate (106 bzw. 112). 109 prüft jetzt die EMP-Baseline (Infiltrator cost=35 cd=25000), 114 den echten Saboteur-Discount (cost=25 cd=22000) — der Discount war zuvor nirgends getestet.

## [0.91] - 2026-10-13

### Fixed
- Centerprints for wave clear, Ghost spawn, boss, perk and difficulty used a literal `\n` or a stray backslash, so the client showed one garbled line. They now break like the wave-start banner.
- Headless tests refuse `fs_homepath` of the player install. `timeout --foreground -k 5s` kills a stuck `ioq3ded` with the suite, so a run cannot sit on `~/.openarena/neonarena` and archive `autostart` / `failrun` into `q3config_server.cfg`.
- Headless runs (`g_neonwave_autostart 1`) still log `ACHIEVEMENT` lines but do not write `neonwave_achievements.dat`, so the test suite cannot unlock lifetime badges in the player profile.
- Coop respawn test keeps the headless stand-in connected until the next wave revives it. Dead bots were dropped as soon as `respawnTime` passed, so the revive never ran.
- Ghost loadout cycle (`g_ghost_cycletest`) applies in the headless kit announce, not only on a human spawn.

### Changed
- Neon-wave split: perks, bosses, modifiers, achievements and records live in `g_nw_*.c`. The wave loop stays in `g_neonwave.c`.
- Drone count is capped after swarm, coop and arena scale (`g_neonwave_drone_cap`, default 8, `0` disables). Wave 6 SWARM is 8 drones instead of 14, so the reliable command buffer does not drop the client.
- Ghost perk rolls skip CHAIN (lightning-only). PIERCE stays. `g_neonwave_perkforce` can still force CHAIN.
- Perk shop: cards are 1 / 2 / 3 buttons (also F1–F3 and D-pad). Binds load from cgame via upgrade-binds.cfg.
- Removed fullscreen HUD neon grid overlay (it sat on the rail sight). Floor shaders keep map neon.
- Removed always-on cyan 4:3 wash/vignette (ultrawide square over the rail). Cloak and zoom overlays stay.
- Ghost kit is humans-only: drones keep rail+LG, no cloak/energy
- Ghost waves 1–4 spawn n drones (not n+1) so a run can reach Detector

### Added
- Test 120: wave 6 SWARM clamps 14 drones to the cap of 8
- Test 121: Ghost wave-1 offer is SECOND WIND / PIERCE / SKIP, never CHAIN
- Test 119: Ghost humans-only + early wave count
- Arena identity: stem look overrides so shared BSPs do not look the same
  - Frostbite ice grid/bloom vs Ironman harsh/dark (both `oa_minia`)
  - Ghost Protocol cyan, Overgrowth moss, Bleed Chamber blood
  - HUD grid tint follows the look (`NW_GRID_ICE` / `IRON` / `GHOST` / `MOSS` / `BLOOD`)
- Frostbite pins FROST (modifier 12) from wave 5; JSON + start menu
- Start menu hints: PLAY shows last kit + binds, DAILY shows today's map, ARENA shows a one-liner
- Ghost Protocol extra energy (max 150 / regen 6) from the menu, matching the JSON
- Test 118: Frostbite look override + identity wiring
- Ghost spawn ENERGY log (`Ghost: <name> ENERGY=N (loadout L)`) for loadout-balance tests
- Tests 111–114: Ghost loadout start-energy (Infiltrator 80 / Saboteur 70 / Spectre 90)
- **L** cycles Ghost loadout (`loadout next`); **M** binds Multiscan
- HUD shows kit name (`INFIL` / `SAB` / `SPEC`) and Spectre pips (N/M instead of J)
- Ghost spawn/loadout centerprint lists the kit verbs (J/H/K or H/K/N/M)
- Gamepad Ghost-Binds: LB cloak, RB emp, X lockdown, Y nuke, Back kit, RS scan
- HUD pip labels switch to pad names when `[JOY]` is active
- Daily pool 8 → 14; each key maps to a real OpenArena BSP (`DAILY BSP`)
- Startmenü (q3_ui): PLAY / DAILY / GHOST (Infiltrator/Saboteur/Spectre) / ARENA
- PLAY starts Ghost with the last loadout (`g_ghost_loadout`, default Infiltrator)
- ESC pause in GT_NEONWAVE: Resume / Restart / Setup / Leave (no Add Bots / Vote)
- Launcher without flags opens the menu instead of auto-`+map oa_shine`
- Shared `neon_daily_pool.h` for game + UI daily hash
- Per-BSP look table (`neon_maplook.h`): overbright, gamma, bloom, `cg_neon_grid`
- Dark sky + neon floor shaders for Daily maps (slimefac, islanddm, suspended, …)
- HUD grid overlay scaled per map so non-shine arenas still read as NeonArena

### Fixed
- Menu Daily applied Neon Arena cvars for every pool map; now uses `nw_daily_arena` stems like `--daily`
- `CG_Init` no longer re-execs `neon-gfx.cfg` (it overwrote per-map gamma/overbright)
- Ghost pad: JOY7 is Back (kit), JOY10 is RS-click (scan); LT is an axis on Linux SDL
- Join-log newline in `NW_GhostSpawn` (`\\n` → newline)
- CI test job no longer restores a stale QVM cache over the build artifacts (tests 111–114)
- Daily launcher hash used a 3-map formula; now matches `g_neonwave.c` (16×13, 14 maps)
- Arena JSONs pointed at maps that do not exist (`oa_frostbite` …); rebound to OA maps with AAS
- README perk list said MIRROR (modifier) instead of DASH
- Windows installer default version still 0.82 after the v0.90 tag

## [0.90] - 2026-09-09

### Added
- **Gamepad-Support (M13 Engine):**
  - UI-Navigation mit Gamepad (A=Enter, B=Escape, DPad)
  - Analog-Stick Deadzone/Sensitivity CVars (`joy_deadzone`, `joy_sensitivity`)
  - Rumble-Support (`joy_rumble_low`, `joy_rumble_high`, `joy_rumble_duration`)
  - Engine-Patch in CI/CD (`patches/quake3e-controller.patch`)
- **Ghost Loadouts (v1.2):**
  - 3 Loadouts: Infiltrator / Saboteur / Spectre
- **Tests 106–110:** Ghost Loadout-Validierung + Controller CVars

### Changed
- **Saboteur EMP-CD:** 20s → 22s (verhindert EMP-Spam)
- **Spectre Nuke-Cost:** 80 → 85 (verhindert sofortigen Nuke bei Spawn)
- **GAMEVERSION:** 0.82 → **0.90**
- **Test-Suite:** 110 Tests (1–110 inkl. 9b)
- M13 Controller-Support als abgeschlossen markiert

## [0.82] - 2026-09-09

### Added
- **Ghost Loadouts (v1.2):**
  - 3 selectable loadouts via `loadout <0|1|2>` / `g_ghost_loadout` (ARCHIVE)
  - **Infiltrator** (0, Default): Cloak + EMP + Lockdown, 80 Start-Energy
  - **Saboteur** (1): Cloak; EMP 25 Energy / 22 s CD; Lockdown 35 Energy; 70 Start-Energy
  - **Spectre** (2): kein Cloak; Nuke + Multiscan; EMP + Lockdown Standardkosten; 90 Start-Energy
- **Gamepad-Support (M13 Engine):**
  - UI-Navigation mit Gamepad (A=Enter, B=Escape, DPad)
  - Analog-Stick Deadzone/Sensitivity CVars
  - Rumble-Support (`joy_rumble_low`, `joy_rumble_high`, `joy_rumble_duration`)
- **Tests 106–108:** Ghost Loadout-Validierung (Infiltrator/Saboteur/Spectre)

### Changed
- **Saboteur EMP-CD:** 20 s → 22 s (verhindert EMP+Lockdown-Spam)
- **Spectre Nuke-Cost:** 80 → 85 (verhindert sofortigen Nuke bei Spawn)
- **GAMEVERSION:** 0.81 → **0.82**
- **Boss-Pool:** 11 → 13 Typen (`NW_BOSS_COUNT`)
- **Test-Suite:** 108 Tests (1–108 inkl. 9b, ohne Stubs 85–87)

## [0.81] - 2026-09-07

### Added
- **Controller Support (M13, QVM):** CVars `in_joystick`, `joy_sensitivity`, `joy_assist`, `joy_deadzone`, `ui_controller_active`; Standard-Binds; Aim-Assist; `[JOY]` HUD im Ghost-Kit
- Analog-Stick und UI-Navigation bleiben Engine-seitig (Quake3e SDL2)
- **Test 102:** controller-active validation

### Changed
- **GAMEVERSION:** 0.80 → **0.81** (M13 Controller QVM-Complete)

## [0.80] - 2026-09-07

### Added
- **5 new arenas (M12):** Frostbite, Skybridge, Underhive, Reactor, Overgrowth
- **3 new Bot-Types:** Healer, Shielder, Elite
- **Seasonal Rotation** (`g_neonwave_seasonal`)
- **Bot type force CVar:** `g_neonwave_forcebot`
- **Performance stress test** (Test 101)

### Changed
- **GAMEVERSION:** 0.71 → **0.80**
- **Test suite:** 102 tests (was 90)

## [0.71] - 2026-09-07

### Added
- **StarCraft Ghost-Kit** (`g_neonwave_ghost 1`, Start: `scripts/start-quake3e.sh --ghost`) — optionaler Loadout für GT_NEONWAVE:
  - Spawn: Railgun (30), Energy 55/100, +3/s (kein Regen während Cloak), +15 pro Kill
  - **Cloak** (J, 25 Energy toggle) — Drain 8/s, kein Regen solange cloaked, J nochmal / 0 Energy = aus; bricht bei Schuss, Schaden, Detector; erster Rail in 2 s = Ambush 2×
  - **EMP** (H, 35 Energy, 25 s CD) — Plasma-Bolt, 400 u Armor-Strip + Stun 1.5 s
  - **Lockdown** (K, 50 Energy, 20 s CD) — Raketen-Bolt; nur Boss/Detector, Miss refundet Energy
  - **Tac Nuke** (N, 80 Energy, 45 s CD) — Calldown: 1.5 s stehen (Cancel bei Bewegung/Schaden), 4 s inbound mit Sky-Laser und Countdown, Bots fliehen, BFG-FX; Trash instakill, Boss 40 % maxHealth, Selbst 40
  - **Detector** ab Welle 8 (120 HP, 400 u / ~40° Cone); ab Welle 12 zwei; Skill +1 — Cloak-Break nach 800 ms Scan + 4 s Swarm; Boss Phase 2 sieht Cloak
  - HUD: Energy + J/H/K/N-CDs über `STAT_GHOST_*` (Coop-tauglich); Status `CLOAKED` / `AMBUSH` / `SCANNING` / `DETECTED` / `DESIGNATING` / `NUKE N`
  - Detector: 800 ms `SCANNING` (roter Rail-Tick) bevor Cloak bricht
  - Lockdown-Tell: cyan Light + Rail-Tick, Centerprint `LOCKED`
  - Binds in `assets/autoexec.cfg`: J/H/K/N, RMB `+zoom` (Ghost-Snipe: Cyan-Fadenkreuz + Vignette, `cg_zoomfov 28`)
  - Tests 73–75: Ghost kit W1 / Detector W8×1 / Detector W12×2
  - Feedback: Cloak-Vignette, eigene Sounds (Cloak/EMP/Lock/Nuke/Zoom), Ambush-Rail gold
  - Siehe [Ghost-Reference](docs/GHOST_REFERENCE.md)

### CVars Added
- `g_neonwave_ghost` — Ghost-Kit an/aus (ARCHIVE, SERVERINFO)
- `g_ghost_energy`, `g_ghost_cloakms`, `g_ghost_empcd`, `g_ghost_nukecd`, `g_ghost_lockcd`, `g_ghost_status` — HUD-Spiegel (ROM)

## [0.70] - 2026-09-05

### Added
- **M8 Replay-Recorder** — Input recording system for bug reports: records move/aim/fire/use/jump events, ring buffer mode, binary save/load, playback with reset. Console command: `nw_replay <start|stop|save|load|play|status>`
- **M9 Modding-Support** — CLI tools for community content creation:
  - `neon-tools wave-edit` — Interactive wave configuration editor (JSON)
  - `neon-tools wave-generate` — Generate default wave config
  - `neon-tools map-validate` — Validate arena maps
  - `neon-tools map-generate` — Generate default valid map
- **M11 Neue Inhalte** — HEALER boss (8th boss type) and SHIELD modifier (16th modifier)
  - **HEALER Boss** — Heals nearby bots, low HP (300 base), no direct attack
  - **SHIELD Modifier** — Temporary invulnerability at wave start (3 seconds)
- **Achievement System erweitert** — 17 neue Achievements (8→25 total), Save/Load-Integration, Punkte-System

### Test Suite
- **72 Haupt-Mod-Tests** (up from 58)
- Neue Tests: HEALER boss (71), SHIELD modifier (72)

### CVars Added
- `g_neonwave_shieldactive` — Shield modifier active flag
- `g_neonwave_shieldtime` — Shield duration in ms

## [0.60] - 2026-09-05

### Added
- **M7 Tools & Editor** — Complete tooling suite for NeonArena:
  - **Wave-Editor** — Per-wave configuration editor with JSON load/save, interactive commands (`set`, `add`, `remove`, `generate`, `list`, `show`), modifier flag parsing, and clamping
  - **Map-Validator** — Arena validation system: checks size, spawn points, player/bot spawns, cover density, waypoints, connectivity; auto-generates default maps
  - **Replay-Recorder** — Input recording system for bug reports: records move/aim/fire/use/jump events, ring buffer mode, binary + JSON export/import, playback with reset
  - **Perf-Profiler** — Frame-time analysis: frame recording with draw call counting, summary (avg/min/max FPS, P99), histogram (20 buckets)
- **Achievement System** — 25 achievements across 5 categories (Combat, Wave, Collection, Skill, Secret), save/load integration, points system
- **M6 Audio-Polish** — Dynamic music layers, reverb, occlusion for spatial audio
- **M5 Balancing** — Playtest-simulation, balance database, spawn-radius fix, bot HP/damage tuning
- **M4 Coop-Modus** — Shared-screen coop, gamepad support, revive system, coop spectator
- **M3 Rendering-Polish** — Multi-pass bloom, hit-flash, ACES tonemapping
- **M1 Bot-AI Overhaul** — State machine AI, pathfinding, swarm intelligence, personality-driven behavior
- **Wave-Fusion System** — Modifier combinations create fusion effects (Eternal Winter, Bullet Hell, etc.)
- **Rival Ghost System** — Compete against rival player ghosts

### Performance
- **Status Dirty Flag** — Skip redundant configstring updates (~90% network overhead reduction)
- **Bot Batch Spawning** — Single console command for multiple bots (20x reduction)
- **Bot Cap** — Late-wave bot count capped at 15
- **Particle ECS** — Struct-of-arrays particle system (8192 max, instanced rendering)

### Changed
- Coop respawn now uses direct origin copy + link
- Swarm Mother mini-spawn cap reduced from 20 to 15

### CVars Added
- `ui_neonwave_achievement` — Achievement notification trigger
- `g_neonwave_updateavail` — Update available flag
- `g_neonwave_motd` — Message of the day

### Test Suite
- **506 tests** across 18 test files (up from 204)
- New tests: Wave-Editor (43), Map-Validator (33), Replay-Recorder (49), Perf-Profiler (23), Achievements (46)

## [0.54] - 2026-09-04

### Added
- **Bot-AI State Machine** — Bots now use personality-driven AI (AGGRESSIVE, DEFENSIVE, FLANKER, SWARM, BOSS) with state machine (IDLE/HUNT/ATTACK/RETREAT/FLANK/STUNNED)
- **Swarm Intelligence** — 3+ bots coordinate attacks and avoid clumping
- **Echo-System** — Ring-buffer replay system: Ghost playback, Player-Boost (2x speed on ghost collision), Bot-Stun (1s stun), Echo-Chaos (self-stun chance with 3+ echoes)
- **Overclock System** — Roguelite upgrade system with buff + negative side effect ("bugs")
- **Achievement System** — Client-side achievement popup display + server notification via CVars
- **Coop Spectator** — Dead humans in coop mode automatically follow living teammates
- **Update Notification** — Server can notify clients of new releases via `g_neonwave_updateavail` CVar
- **MOTD Support** — Configurable message of the day via `g_neonwave_motd` CVar

### Performance
- **Status Dirty Flag** — `NW_SendStatus()` skips redundant configstring updates (~90% reduction in network overhead)
- **Bot Batch Spawning** — `NW_SpawnBotsBatch()` batches multiple `addbot` commands into a single console call (20x reduction for large waves)
- **Bot Cap** — Late-wave bot count capped at 15 to prevent performance degradation
- **Particle ECS** — Struct-of-arrays particle system (8192 max, instanced rendering)

### Changed
- Coop respawn now uses direct origin copy + link after spawn point selection
- Swarm Mother mini-spawn cap reduced from 20 to 15 bots

### CVars Added
- `ui_neonwave_achievement` — Achievement notification trigger
- `g_neonwave_updateavail` — Update available flag (0/1)
- `g_neonwave_motd` — Message of the day text

## [0.53] - 2026-08-XX

### Added
- SDL2-GL3 prototype with OpenGL 3.3+ renderer
- Bloom post-processing and Fresnel-Glow shader
- Lightning Gun with chain lightning
- 4 bot types (Melee, Shooter, Tank, Fast, Boss)
- Upgrade system (Railgun DMG, Lightning Range, Max HP, Speed)
- Procedural synthwave music generator
- Savegame system with binary format
- Spatial hashing for O(1) collision detection
- Full HUD with combo bar, dynamic crosshair, wave announcements

## [0.52] - 2026-08-XX

### Added
- Savegame system — binary save/load with versioning

## [0.51] - 2026-08-XX

### Added
- Procedural music synthesizer — synthwave streaming (4 scenes: Menu/Gameplay/Boss/GameOver)

## [0.50] - 2026-08-XX

### Added
- HUD polish — combo bar, dynamic crosshair, wave announcements

## [0.49] - 2026-08-XX

### Added
- Test suite expansion (67 → 146 tests)

## [0.48] - 2026-08-XX

### Added
- Module-level integration tests (160 → 204)

## [0.47] - 2026-08-XX

### Performance
- Status dirty flag — skip unchanged configstring updates

## [0.46] - 2026-08-XX

### Performance
- Bot batch spawning — single console command for multiple bots

## [0.45] - 2026-08-XX

### Performance
- Frame loop optimization — 100ms cache invalidation
- MIMIC effect conditional application

## [0.44] - 2026-08-XX

### Added
- Installer script (`scripts/install.sh`)
- Launcher creation

## [0.43] - 2026-08-XX

### Added
- Escalating upgrade costs: 1pt (L0-3), 2pt (L4+)

## [0.42] - 2026-08-XX

### Added
- Upgrade caps: HP 8, DMG 7, Speed 7
- Boss HP +20%/wave past W10

## [0.41.1] - 2026-08-XX

### Added
- Modifier system (15 modifiers, 2 slots with synergy)

[Unreleased]: https://github.com/bumblei3/neon-arena/compare/v0.91...HEAD
[0.91]: https://github.com/bumblei3/neon-arena/compare/v0.90...v0.91
[0.90]: https://github.com/bumblei3/neon-arena/compare/v0.82...v0.90
[0.82]: https://github.com/bumblei3/neon-arena/compare/v0.81...v0.82
[0.81]: https://github.com/bumblei3/neon-arena/compare/v0.80...v0.81
[0.80]: https://github.com/bumblei3/neon-arena/compare/v0.71...v0.80
[0.71]: https://github.com/bumblei3/neon-arena/compare/v0.70...v0.71
[0.70]: https://github.com/bumblei3/neon-arena/compare/v0.60...v0.70
[0.60]: https://github.com/bumblei3/neon-arena/compare/v0.54...v0.60
[0.54]: https://github.com/bumblei3/neon-arena/compare/v0.53...v0.54
[0.53]: https://github.com/bumblei3/neon-arena/compare/v0.52...v0.53
[0.52]: https://github.com/bumblei3/neon-arena/compare/v0.51...v0.52
[0.51]: https://github.com/bumblei3/neon-arena/compare/v0.50...v0.51
[0.50]: https://github.com/bumblei3/neon-arena/compare/v0.49...v0.50
[0.49]: https://github.com/bumblei3/neon-arena/compare/v0.48...v0.49
[0.48]: https://github.com/bumblei3/neon-arena/compare/v0.47...v0.48
[0.47]: https://github.com/bumblei3/neon-arena/compare/v0.46...v0.47
[0.46]: https://github.com/bumblei3/neon-arena/compare/v0.45...v0.46
[0.45]: https://github.com/bumblei3/neon-arena/compare/v0.44...v0.45
[0.44]: https://github.com/bumblei3/neon-arena/compare/v0.43...v0.44
[0.43]: https://github.com/bumblei3/neon-arena/compare/v0.42...v0.43
[0.42]: https://github.com/bumblei3/neon-arena/compare/v0.41.1...v0.42
[0.41.1]: https://github.com/bumblei3/neon-arena/compare/v0.41...v0.41.1
