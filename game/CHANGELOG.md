# NeonArena — CHANGELOG

What was done in the SDL3 game, with the numbers and reasons behind it.
Open work and the current overview are in [ROADMAP.md](ROADMAP.md).

**Adding an entry:** append it at the end of this file (section "Since the
ROADMAP split"), one `- **Title (YYYY-MM-DD)**: ...` item per change.
`.gitattributes` merges this file with `merge=union`, so two branches that
both append here merge without a conflict in local git (rebase, merge).
GitHub's web merge ignores that; if it reports a conflict here, rebase
locally.

## Playable-State Plan (2026-12-06 to 2026-12-11)



> Goal: everything the prototype advertises actually affects gameplay,
> settings persist, and it ships as a runnable package — not just a sketch.
> Definition of done: cold start → menu → Arena/Ghost → waves → game over →
> retry without crashes; every announced system has a real effect;
> ~60 FPS at 720p; runnable package without a source build.

- [x] **Phase 1a — Wire wave modifiers into gameplay**: speed/damage/points
  scales, lifesteal, swarm double-spawn, glass drones, overshield overheal,
  wave-start shield, regen (ModifierState default-init fix included).
- [x] **Phase 1a2 — Fusion effects applied** (player/bot speed & damage
  multipliers, arena shrink per wave, clear bonus points).
- [x] **Phase 1b — Options that work**: BLOOM adjustable (LEFT/RIGHT) with
  value bar; sensitivity + bloom persisted in neon-prototype-options.cfg.
- [x] **Phase 1c — Weapon viewmodel + hit feedback**: per-weapon silhouette
  bottom-right with recoil kick (hidden in ghost ADS), crosshair hitmarker
  on damaging hits / kills.
- [x] **Phase 1d — Audio feedback wiring**: the five generated one-shots
  that had no caller (powerup pickup, boss-wave warning, game over,
  upgrade purchase, menu click) are now played at their events; kill,
  hit and nuke sounds play positionally via AudioManager::playSFXAtWorld
  (computeSpatial pan/attenuation, unit-tested against the real manager);
  duplicate railgun shoot sound removed.
- [x] **Phase 1e — AudioPolish actually consumed**: AudioPolish::update
  now runs with the real frame dt (was hardcoded 16 ms) and its
  intensity drives MusicGenerator layer gains (bass/arp/drums) every
  frame; the delay-line reverb post-processes the music callback
  (separate L/R lines, arena-size wet level); playSFX3D delegates to
  AudioManager::playSFXAtWorld(name, ..., occlusion) instead of
  Mix_Volume-after-play; boss waves now select MusicScene::BOSS
  (previously no scene change on boss waves). Covered by new
  test_audio_polish + intensity energy test in test_music.
- [x] **Phase 1f — Replay persistence wired**: F9 stop saved
  replay.nrp but nothing could ever load it back (loadFromFile had
  zero game callers; F8 only played the in-memory buffer). F8 now
  falls back to loadFromFile("replay.nrp") when the session buffer
  is empty, and save/load print their event counts. loadFromFile
  hardened: reads into a temp buffer (truncated/corrupt files leave
  previous events untouched) and normalizes state (indices reset,
  recording/playing cleared) only after a successful read. Covered
  by new testLoadRobustness cases in test_replay_recorder.
- [x] **Phase 1g — Audio volume options**: SFX and MUSIC rows in the
  Options panel (LEFT/RIGHT, persisted as sfx_volume/music_volume in
  neon-prototype-options.cfg, clamped 0..1). AudioManager's category
  setters and MusicGenerator::setVolume finally have callers:
  Game::applyAudioOptions runs on load and on every adjust; defaults
  (SFX 1.0, MUSIC 0.5) match the former behavior (music was hardcoded
  0.5 in main). Entering Options now always lands on row 0.
  Verified end-to-end under Xvfb: seeded cfg (0.25/0.75) renders
  correct bars, Right×2 on SFX persists 0.45.
- [x] **Phase 1h — Main-menu polish**: pulsing neon panel border
  (also on Options), title drop shadow + brighter face, accent ticks
  flanking the subtitle, bobbing ">" cursor and enlarged text on the
  selected item, footer divider above the control lines with more
  breathing room, livelier orbit background (vertical bob). Verified
  by before/after Xvfb screenshots.
- [x] **Phase 1i — TTF menu font**: menus (main/options/pause/game-over/
  help) render in DejaVu Sans Mono Bold from a pre-rasterized atlas
  (assets/fonts/menu_atlas.png baked by tools/generate_menu_font.py)
  via the new MenuTextRenderer — no SDL_ttf/runtime font dependency.
  HUD text keeps the 5x7 bitmap font. If the atlas is missing, menu
  rendering delegates to the bitmap renderer (verified by screenshot
  with/without the file). Atlas ships in the Linux tarball
  (assets/fonts/), AppImage (usr/share/neon-arena-prototype/fonts/)
  and Windows staging (fonts/). Gotcha found en route: NPOT atlas
  rows (410 px) need glPixelStorei(GL_UNPACK_ALIGNMENT, 1) or every
  row shifts and glyphs shear diagonally.
- [x] **Phase 1j — OpenArena-style menu font**: swapped the baked
  DejaVu Sans Mono atlas for Orbitron Bold (SIL OFL, bundled in
  assets/fonts/ with OFL.txt), whose wide geometric bold caps match
  the Quake3/OpenArena menu look. The generator now emits
  proportional per-glyph metrics (src/menu_font_metrics.h: ink rect,
  advance, bearings) and MenuTextRenderer uppercases like the OA/Q3
  menus and the bitmap fallback. Options labels/bars were re-spaced
  for the wider glyphs. Verified by before/after Xvfb screenshots
  of menu and options.
- [x] **Phase 1k — Coop revive actually completes**: the heal branches
  in Game::checkRevive were unreachable — CoopManager::update cleared
  playerDown/reviving itself when the timer expired (before
  checkRevive ran), and without a gamepad the timer never ticked at
  all (early return before the timer block). Now the timer ticks in
  update() regardless of gamepad and only decrements;
  Game::checkRevive solely owns completion (heal + teleport +
  clear) for both players, and leaving revive range cancels via the
  previously caller-less CoopManager::cancelRevive(). Covered by new
  timer/cancel cases in test_coop.
- [x] **Phase 1l — SDL3 migration**: SDL2 → SDL3 in game + tools
  (events SDL_EVENT_*, event.key.key, gamepad renames + open-by-ID
  via SDL_GetGamepads, SDL_SetWindowRelativeMouseMode,
  SDL_CreateWindow without position args, Uint64 ticks,
  SDL_GL_DestroyContext). Audio moved to the SDL3_mixer 2.x API
  (MIX_Mixer/MIX_Track/MIX_LoadRawAudio; the SDL2-era classic API
  is gone in the SDL3 mixer): AudioManager keeps its public
  surface on a 32-track pool, MusicGenerator now feeds an SDL3
  audio stream instead of Mix_HookMusic. Linux CI builds SDL3+mixer
  from source into a cached prefix (apt has no SDL3_mixer package
  and the vcpkg Linux port chain proved fragile — pthread-stubs
  downloads automake from GNU mirrors, SSL error 60 on the runner);
  package scripts accept NEON_VCPKG_ROOT for toolchain builds
  (Windows CI still uses the vcpkg manifest).
- [x] **Phase 1m — OpenGL 4.3 Core baseline**: context request raised
  3.3 → 4.3 and all shaders (#version 430 core, game + bsp-view).
  4.3 is the sweet spot: compute shaders/indirect draws become
  available for future renderer work, hardware support is universal
  (2013+), and llvmpipe in CI (GL 4.5) still provides contexts —
  requesting 4.6 would fail there. Drivers typically grant up to
  their max (Mesa gives 4.6) when 4.3 is the minimum.
- [x] **Phase 1n — Ghost kill-chain combo wired**: `comboBonusDamage`
  was computed on every ghost kill (+25% per kill chained within
  3 s, capped at 5 kills = x2.0) and decayed/reset in updateSpecials,
  but no damage site ever consumed it — the whole combo snowball was
  dead state since the Ghost loadout landed. fireGhost now multiplies
  sniper damage by it (on top of ambush x2 and modifier/fusion
  scales); the formula lives in GhostRules::comboDamageMultiplier
  (single owner, used by registerBotKill) with unit tests in
  test_ghost. Arena --playtest numbers unchanged (sim does not
  consume Game state).
- [x] **Phase 1o — Fusion HUD banner wired**: Game::nextWave set
  fusionDisplayTimer = 3.0 on detection, but nothing decayed or read
  it — fusion name/description only reached a console printf,
  invisible in a windowed run while fusion effects (speed/damage
  scales, arena shrink) silently altered gameplay. updateHudTimers
  now decays the timer (cleared on fusion-less waves), and the HUD
  draws "FUSION: <name>" + description in gold above the wave
  announcement with a 1 s fade. Verified by Xvfb screenshot with a
  crafted waves.json (FROST|SHIELD wave 1 = Permafrost) before/after.
- [x] **Phase 1p — Savegame roundtrip complete**: load() never read
  the achievement progress save() writes (unlocked achievements lost
  on continue), and loadout/ghost timers/energy plus all overclock
  state (active upgrades, glitch, use count, and the Game scalars
  overclock buffs/bugs mutate) were not persisted at all — a
  continued run silently reset them. load() now reads achievements;
  save() appends loadout, ghost energy/timers, overclock-affected
  scalars and manager bookkeeping after the v1 block.
  OverclockManager::restoreState restores bookkeeping only (effects
  already applied to persisted Game fields are not re-applied).
  Append-only + failure-atomic temps keep old v1 saves loadable
  (verified: truncated v1 file loads with defaults, new file
  restores ghost energy 57/100 across restart).
- [x] **Phase 1q — Dead mirror fields/APIs removed**: Game carried
  ~20 declaration-only fields duplicating GhostRules constants
  (ghostEnergyRegen/FromKill/FromStealthKill/FromCombo,
  GHOST_ENERGY_MAX, ghostAmbushDamageMult, ghostFireRate,
  EMP_STUN_DURATION, empRadius, plasmaRadius/Speed) or never used
  at all (arenaShrinkTimer, cloakShieldTimer, thermalVision(+Timer),
  killStreakSinceBonus/BonusGranted, player2Score/Player2ShootTimer,
  ghostKills counter written but never read), plus never-called
  APIs (playSnd, AchievementSystem::getIconName,
  ReplayRecorder::getMaxEvents/isRingBuffer,
  Renderer::setBloomThreshold, Mat4::translate). Removed after a
  zero-reference grep across src/tests/tools; planned skeletons
  (RivalGhost, coop camera) kept. Behavior unchanged: full suite
  and both --playtest baselines identical.
- [x] **Phase 1r — Arena boundary readability**: the enclosure was
  nearly invisible from inside (dark 3 m wall panels, 1 px outline
  loops, floor grid running to the horizon). The ground shader now
  draws a pulsing cyan glow square exactly at uArenaSize (follows
  fusion shrink) with darker floor outside it; walls are 5 m with a
  brighter top gradient, floor/top outline rectangles, a dimmer
  mid-height rectangle and bright corner posts in place of the four
  duplicated wall-outline blocks. Verified with before/after Xvfb
  screenshots (gameplay + menu orbit); --playtest numbers unchanged
  (rendering only).
- [x] **Phase 1s — MD3 bot models from OA pk3s**: bots render real
  OpenArena player models (lower/upper/head, skin textures,
  LEGS_WALK cycle from animation.cfg) via the new src/md3 module
  (adapted from bsp-view's loader: pk3 zip reader, MD3 parser, skin
  maps; Q3->GL coordinate conversion, sRGB decode then the game's
  ACES composite). Model search: $NEON_OA_BASE (exclusive when set),
  then /usr/share/games/openarena/baseoa and ./baseoa; sarge
  preferred. Per-type scale/tint (boss 2.5x, detector 1.2x, stealth
  dimmed until scanned) over the skin; the wireframe-pyramid overlay
  is suppressed for MD3 bots (health bar/state dot stay). Without
  OA data the primitive octahedra + wireframes remain the fallback
  (shipped tarball path). Parser unit-tested with a synthetic MD3
  (test_md3); verified by Xvfb screenshots with and without pk3s.
- [x] **Phase 1t — Standard controls filled in**: arrow keys now
  move like WASD (previously menu-only), Shift sprints at 1.5x
  (SPRINT_MULTIPLIER, stacks with cloak/modifier speeds), mouse
  wheel and pad D-pad cycle Arena weapons (Ghost single-weapon
  no-op), and the Options menu gains FOV scale (80-150% on hip/ADS
  FOV) and Invert-Y (mouse + pad pitch) rows, persisted as
  fov_scale/invert_y in neon-prototype-options.cfg. Help screen
  updated. Verified by Xvfb+xdotool drives: wheel switches
  RAILGUN->LIGHTNING, arrow strafe and sprint move the player
  (minimap), options round-trip writes invert_y 1 / fov_scale 1.20.
- [x] **Phase 1u — Jump + ADS toggle**: SPACE jumps while grounded
  (vy/gravity in player_system; wave-complete next-wave and
  upgrade-menu Space meanings guard it out, pad EAST inherits it
  via keys[SPACE]); playerVy/playerGrounded reset per run. Options
  gains ADS MODE row (HOLD/TOGGLE, persisted ads_toggle) — toggle
  latches adsHeld on RMB click, hold keeps the old behavior. Panel
  respaced to 8 rows. Verified by Xvfb drives: wall-top horizon
  shifts 271->307px mid-jump and back on landing; ADS zoom and
  hidden viewmodel persist after RMB release in toggle mode
  (identical horizon held vs released), cfg writes ads_toggle 1.
- [x] **Phase 1v — Crouch + pad options**: Ctrl/C hold crouches
  (eye 1.7 -> 1.05 smoothed, half speed; lands at crouch height;
  no hitbox effect yet — bot attacks are distance-based). Options
  gains PAD DEADZONE (0-16000, also pushed into
  CoopManager::getGamepad().deadzone live) and PAD LOOK (0.3-3.0x)
  rows persisted as pad_deadzone/pad_look; the legacy InputSystem
  axis path uses padDeadzone instead of the hardcoded 8000. Panel
  enlarged for 10 rows. Verified by Xvfb drives: crouch horizon
  311 -> 375 -> 311px, cfg round-trip writes pad_deadzone 10000 /
  pad_look 1.10.
- [x] **Phase 1w — Key rebinding**: 14 gameplay actions (move x4,
  weapons 1-3, scan/emp/nuke/cloak, blast/slow/shield) are
  rebindable via the new KEY BINDINGS options sub-page: Up/Down
  select, ENTER arms capture (next key assigns, duplicates swap,
  ESC cancels), 0 resets defaults; persisted as bind_* scancodes
  in neon-prototype-options.cfg. Movement/event handlers consume
  binds[] (arrows and Q/4/N alternates stay fixed; ESC/SPACE/
  RETURN/F-keys intentionally not rebindable). Verified by Xvfb
  drives: MOVE FWD W->T and MOVE BACK S->W persist
  (bind_fwd 23 / bind_back 26), and with the rebound config W no
  longer moves forward while T does.
- [x] **Phase 1x — DE/EN menu localization**: LANGUAGE row in
  Options (persisted lang_de) switches all menu/pause/game-over/
  help/bindings strings via Game::tr(); main-menu items are rebuilt
  on toggle. DE strings are ASCII-only (AE/OE/UE) because the baked
  Orbitron atlas and bitmap HUD font have no umlaut glyphs; HUD
  weapon labels and printf logs stay English (documented scope).
  Value/bar columns position from measured label widths (valX) so
  long DE labels (EMPINDLICHKEIT, TASTENBELEGUNG im Titel) never
  strike through bars/values; panel respaced to 12 rows. Verified
  by Xvfb drives: DE options and main menu screenshots (layout in
  both languages), cfg round-trips lang_de 1, relaunch boots DE.
- [x] **Phase 1y — MD3 weapons for bots**: gauntlet/railgun/rocketl
  MD3s (frame 0) load from the same OA pk3s (shader-name texture
  fallback in uploadPart) and attach to bots via the upper part's
  frame-matched tag_weapon transform (Q3->GL axis conversion,
  model*tag matrix). Bot type mapping: melee/flanker/stealth ->
  gauntlet, shooter/detector -> railgun, tank/boss -> rocketl.
  Verified by Xvfb screenshot (gauntlet gripped in the bot's hand
  at close range) and the "md3 weapons: 3/3 loaded" startup log;
  missing weapons stay non-fatal (bots unarmed as before).
- [x] **Phase 1z — MD3 weapon viewmodels**: the player's own
  weapons render as MD3 models (railgun + ghost sniper share the
  railgun, lightning and plasma have their own; weapon set now
  5/5) attached to the camera in the scene pass via
  Md3Library::drawViewmodel (bsp-view camera basis, game-unit
  scale, recoil kick + bob), replacing the overlay silhouette
  whenever the model loaded; primitives remain the fallback.
  Verified by Xvfb screenshots (textured railgun and lightning
  viewmodels bottom-right, correct per current weapon).
- [x] **Phase 1z2 — MD3 death animations + pelvis-origin fix**:
  BOTH_DEATH1/2/3 ranges parse from animation.cfg; dead bots play
  the death animation (random kind stamped at all three kill
  paths: registerBotKill, lightning chain, nuclear blast) and
  tick via deathTimer in updateBots before disappearing.
  Also fixes model grounding: MD3 parts share a pelvis origin
  (feet ~26 Q3 units below it), so the model matrix now lifts by
  that offset — bots previously sank pelvis-deep into the floor
  and read as prone blobs at distance. Verified by Xvfb
  screenshots (standing grounded bots; corpse prone mid-wave
  while the other bot still stands).
- [x] **Phase 1z3 — MD3 muzzle flashes**: railgun/rocketl/
  lightning/plasma flash MD3s load (4/4) with tag_flash parsed in
  parsePart; bot weapons flash for 0.12 s when a ranged bot fires
  (flashTimer stamped at every projectile spawn site), and the
  player viewmodel flashes while recoil kick is high, scaled
  down for the near camera. Verified by Xvfb burst screenshots
  (railgun muzzle burst in arena fire) and the "md3 flashes: 4/4
  loaded" startup log.
  Engine note: the player flash is scaled down (0.35) for the
  near camera; a first attempt at full scale filled the screen.
- [x] **Phase 1z4 — Per-type MD3 models**: Md3Library now loads up
  to three player models (preference order sarge, beret, gargoyle,
  then major/sorceress, then alphabetical complete dirs; each
  with own walk/death ranges) and bots pick by type: melee/
  flanker/stealth -> sarge, shooter/detector -> beret, tank/boss
  -> gargoyle (2.5x). Weapons/flashes stay shared. Verified by
  Xvfb screenshot on a patched wave-5 save (winged gargoyle boss
  with sarge minions, "md3 models: 3 loaded" log).
- [x] **Phase 1z5 — Sky dome**: gradient sky (deep-blue zenith,
  purple mid, synthwave horizon glow band, hash-based twinkling
  stars above the band) on a cylinder+fan dome drawn first in
  every renderArena pass; bottom color matches the ground
  distance-fade target so the horizon stays seamless. Verified
  by Xvfb screenshots (gameplay + menu orbit).
- [x] **Phase 1z6 — Procedural cover blocks**: each wave seeds
  3-10 axis-aligned cover blocks (deterministic LCG by wave
  number, center kept clear, no overlaps; heights 1.2 jumpable /
  2.2 tall) regenerated on savegame load so continuations match.
  Player and bots collide via Game::resolveCover (circle vs AABB
  push-out, skipped when feet are above the top); the player can
  jump onto low blocks (groundEye follows block tops). Rendered
  as gradient boxes with cyan top edges in renderArena.
  Projectiles do not collide with cover yet. Verified by Xvfb
  drives (strafe stopped at a generated block face; jump over it
  shifts the horizon 311->405px and back).
- [x] **Phase 1z7 — Projectiles collide with cover**: segment
  (prevPos->pos) vs block AABB slab test in checkCollisions,
  sparks at the entry surface point (snapped to the nearest face
  for point-blank spawns inside the box). Blocks both player and
  bot projectiles, so tall cover actually protects. Ghost sniper
  hitscan and lightning chains still pass through cover (known
  leftover). Note: Projectile gained prevPos, so pre-existing
  savegames' projectile lists degenerate harmlessly on load
  (zero-initialized entries expire in 2 s).
- [x] **Phase 1z8 — Hitscan + lightning respect cover**: the
  ghost sniper ray now stops at the first cover block (slab
  entry test shared as Game::coverEntryT, sparks + arc endpoint
  on the surface, counts as a miss), and lightning chains skip
  bots whose segment from the player is occluded by a block.
  Verified by Xvfb drive (sniper arc terminating on a tall
  block face at point-blank range in wave 4).
- [x] **Phase 1z9 — Overclocks in the shop (2026-12-11)**: the eight
  overclocks could not be bought anywhere, and of their drawbacks only
  the score decay ran (and its per-frame int cast took nothing). Now the
  wave-clear shop offers two random ones below the base upgrades (one
  point a level; Ghost only gets those its kit can use), and every buff
  and drawback acts: Railgun Overclock x1.3 rail/sniper damage / a miss
  costs 5 HP; Plasma Overdrive / ~6 s of fire locks it 1 s; Lightning
  Chain+ / a shock every ~4 s on target; Adrenaline Rush / -10 % max HP;
  Shield Glitch / 10 % the shield fails; Chain Reaction (kills burst, 25
  damage in 7 units, no chain of bursts) / the burst hits you too; Risky
  Multiplier x1.5 score / -5 score a second; Phase Shift 0.5 s
  invulnerable after a kill / no shooting meanwhile. Numbers and pure
  rules in overclock_rules.h. Found on the way and fixed: the Arena
  shield (F) was only drawn and blocked nothing; Time Slow (R) did
  nothing (bots now run at 35 % for its 3 s); MOVE SPEED and every speed
  buff were reset each frame by the echo boost code (the boost is now a
  speed factor); splitter minis read the dead bot after push_back. The
  sim does not buy overclocks or use specials, so it is unchanged.
  `--overclock 0,0,5` buys overclocks at the start of a scripted run;
  `Overclock:` lines in stdout show each drawback firing. Checked in the
  game (Xvfb): rail misses cost 5 HP each, plasma overheats after ~6 s,
  backlash 4 times in 8 waves, bursts hit bots near the kill. Tests:
  test_overclock (now the real rules: pools, offers, heat, leak,
  backlash), test_death_cause (YOUR OWN OVERCLOCK). Not done: unlocks
  across runs (next), gamepad buying in the shop.
- [x] **Phase 1z10 — Achievements that count (2026-12-11)**: progress
  lived only in the mid-run savegame (deleted at game over), so nothing
  carried over between runs; six achievements were never checked; the
  three "100 kills with X" unlocked on the first kill; "3/5 kills in a
  second" counted the wave's kills; Sharpshooter could not unlock;
  Fusion Scholar compared the current fusion's index with 11. Now
  achievements.dat in the data dir keeps the unlocked bits and lifetime
  counters (kills per weapon, Ghost ambush kills, fusions cleared);
  written at wave clear, game over and quit, via a temp file. Kills and
  wave clears go in as events (AchievementSystem::recordKill /
  recordWaveClear) with real counts: a one-second kill window, run
  weapon mask, run boss kills, damage over the whole run. Nuke and
  Chain Reaction kills count as kills, not for a weapon; tutorial kills
  do not count. The savegame's copy of the bits is read and dropped.
  Descriptions match the rules now; the second "Untouchable" is
  "Flawless". Checked in the game (Xvfb): two runs in one data dir,
  lifetime kills 15 then 30. Tests: test_achievements (68: thresholds,
  windows, run achievements, fusions, file round trip, bad file).
- [x] **Phase 1z11 — Echo works; dead modifiers out of the pool; coop
  removed (2026-12-11)**. Echo: each wave records the player; the next
  wave plays that recording back as a wire ghost (it used to play only
  after game over, undrawn). Touching it gives the 2 s speed boost, a
  bot that walks into it is stunned 1 s (was a visual effect only);
  either uses it up. Own playback buffer, so recording the new wave does
  not overwrite the echo; a wrapped recording plays in time order; touch
  radius 1.5 and height window 2.5 in game units (were Q3's 32 and 0..48
  above, so a touch on flat ground never counted). Modifiers: the random
  pool is the eleven that act; Low Gravity, Mirror, Chaos and Mimic stay
  reachable through the force hooks (tests, F10) until built. The sim
  does not use player modifiers, so it is unchanged. Coop: nothing could
  turn it on; player 2, revive and the shared camera are gone; the pad
  input it also held is GamepadInput (gamepad.cpp). Checked in the game
  (Xvfb): "Echo: boost" in waves 2-5 of a scripted run (the still
  player meets its own echo); the drawn ghost was not seen in a
  screenshot. Tests: test_echo (33: wave flow, separate buffers, wrap
  order, game-unit reach, bot stun), test_modifier (pool skips the four),
  test_gamepad (replaces test_coop).
- [x] **Phase 1z12 — Overclock unlocks across runs (2026-12-11)**: three
  overclocks are open from the start (Railgun Overclock, Adrenaline
  Rush, Risky Multiplier); each other one opens with an achievement,
  which achievements.dat keeps across runs: Chain Reaction - wave 5
  (first boss), Shield Glitch - a wave without damage, Lightning
  Chain+ - 3 kills in a second, Plasma Overdrive - wave 10, Phase
  Shift - 100 lifetime kills (unlocks.h). The shop offers only unlocked
  ones and shows how many of the loadout's are open (OVERCLOCK 5/8);
  the achievement popup names the overclock it opens; the game-over
  panel lists what the run unlocked. --overclock ignores the locks.
  `Shop:` stdout lines list each shop's offers. Checked in the game
  (Xvfb, fresh data dir): waves 1-3 offered only the three open ones,
  wave 4 Shield Glitch after a wave without damage; a run that died in
  wave 5 listed LIGHTNING CHAIN+, SHIELD GLITCH on the game-over panel;
  the next shop read 5/8. Tests: test_unlocks (start set, one
  achievement each, inverse map, wave 5 / 100 kills / multikill, all
  open in the end).
- [x] **Phase 1z13 — Achievements page (2026-12-11)**: ACHIEVEMENTS in
  the main menu (ERFOLGE in German) lists all 25 with DONE or lifetime
  progress (15/100 kills, 2/10 fusions: AchievementSystem::progressOf),
  the description, and the overclock each one opens (unlocks.h);
  locked secret ones show SECRET / ???. Header: achievements done and
  overclocks open. UP/DOWN, PGUP/PGDN, ESC back; `--achievements` opens
  it for screenshots (visual_check scene "achievements"). The main menu
  panel now grows with its item count: it was laid out for 7 items but
  had 8 (9 with a savegame), so QUIT ran into the footer. Tests:
  test_achievements progress cases.
- [x] **Phase 1z14 — Shop on the gamepad (2026-12-11)**: the pad could
  only skip the wave-clear shop (START). Now the d-pad moves the
  selection, A buys, START goes on; in the shop A no longer fires and
  the d-pad no longer changes weapons. Keyboard and pad share
  moveUpgradeSelection (hud.cpp); the shop's help line shows the pad
  buttons when a pad is connected. Checked with synthetic pad events in
  a local build (5x down, A, up: Railgun Overclock bought, 2 points
  left, selection back on row 5); no real pad tested. Not done: the
  main menu and other pages still need the keyboard.
- [x] **Phase 1z15 — Honest run numbers (2026-12-11)**: two oddities
  from the user's first real runs on am_galmevish. (1) Arena wave 4 had
  5 kills in 3.6 s and no shot: the Nuclear Blast (E), which kills every
  bot, bosses included, every 30 s. WaveStats now logs kills without a
  weapon hit (kills_noshot: nuke, tac-nuke, chain reaction) and the
  specials used (specials=nuke:1,timeslow:2); tools/wave_stats.py shows
  both. The sim uses no specials, so waves that leaned on them stand out
  when it is refit. Checked in the game: a nuke at wave start logged
  kills_noshot=2 specials=nuke:1. (2) The summary read ~390 FPS on a
  60 Hz paced game: PerfProfiler took FPS from the work time alone and
  stopped after 8192 frames (~2 min; the F1 overlay froze then). It
  now measures the wall-clock interval between frames, keeps a ring of
  the newest 8192, and reports the work time apart (Avg Work); F1 shows
  FPS and WORK. Measured under Xvfb: 59.8 FPS, 6.2 ms work. Open: the
  arena nuke also wipes bosses (the ghost tac-nuke only damages them).
- [x] **Phase 1z16 — Pits and hurt zones (2026-12-11)**: the user got
  stuck in a trench: am_galmevish's middle pit is 512 x 512 u and ~380 u
  deep (a jump reaches 45 u); in Q3 its floor is a trigger_hurt (dmg
  9999) that kills, and the game ignored trigger_hurt. 29 of the 85 OA
  maps have them. Now read (world_bsp: bounds, dmg, spawnflag 16 slow,
  START_OFF skipped). Lethal ones (dmg >= 100, a pit's or the void's
  floor) put the player back at a spawn for 25 HP (MapArena::kFallPenalty;
  Q3 kills; cause FELL / ABGESTUERZT) and bots back at a bot spawn; the
  nav graph keeps off them like lava. Smaller ones (traps) hurt as Q3:
  dmg every 100 ms, once a second if slow (cause TRAP / FALLE). Checked:
  `--hurt-zone N` (new) drops the player into zone N; on am_galmevish it
  came back at a spawn with 75 HP. Nav graphs on all 29 maps against
  main: 22 unchanged, 2 a few nodes less, 5 space maps lost their void
  floors (cbctf1 48464 -> 7938 nodes, oa_ctf2, oa_ctf2old, oa_ctf4ish,
  delta), no spawn lies in a lethal zone (logged at load). Sim, 5 waves
  each: same or close on those 5; oa_ctf4ish no longer times out (147.6
  -> 12.2 s, its bots were stuck on the void floor). Tests: map_arena
  hurt zones (loaded, lethal vs slow trap, lookup, nav keeps off),
  death_cause names.
- [x] **Phase 1z17 — Arena nuke spares bosses (2026-12-11)**: the
  Nuclear Blast (E, every 30 s) killed every bot, bosses included, so a
  boss wave fell to one key press. Now drones die and a boss takes 400
  (NUCLEAR_BLAST_BOSS_DAMAGE in config.h, the Ghost tac-nuke's boss hit:
  ~30% of a wave-5 boss, ~20% at wave 10). User's call, 2026-12-11.
  Checked in the game: a nuke in boss wave 5 killed the 2 minions, the
  boss lived. Tests: test_ghost arena nuke rule.
- [x] **Phase 1z18 — Continue crash (2026-12-11)**: the user's game
  crashed (SIGSEGV) about 15 s after start: Continue loaded a savegame
  whose kill feed had been written as raw bytes, std::string pointers
  included, and renderKillFeed read a dangling one. Any save made while
  a kill feed line was on screen did it (here: quit in wave 6 right
  after the wave began). The kill feed is no longer saved (an empty
  list keeps the layout); old saves skip its bytes on load; writeVec /
  readVec now static_assert a trivially copyable type (the other saved
  lists are). Reproduced under gdb with a copy of the user's savegame
  (Continue -> crash in renderKillFeed), fixed: the same save continues
  wave 6 (resumed=1).
- [x] **Phase 1z19 — No volley on spawn (2026-12-11)**: in three runs in a
  row the user took 15-60 shot damage in the first second of a wave
  (once dead 0.5 s into wave 13): a bot's attack cooldown started at 0,
  so shooters in range fired together on their first frame (also after
  a Continue: the cooldown is not saved). Now a bot's first attack waits
  0.5-1.5 s (firstAttackDelay in balancing.h) after a wave spawn, a
  splitter mini or a Continue; the sim's bots already start with a full
  type cooldown. Measured on wave 13, 8 seeds, worst damage within
  0.1 s in the first 3.5 s: 42 avg / 45 worst before, 30 / 35 after
  (1.0-2.5 s was worse: 34 / 50). Damage within 0.5 s barely moves
  (61 -> 55): bots need ~1 s to reach attack range, so the delay breaks
  up the single-frame volley rather than the opening pressure.
- [x] **Phase 1z20 — Hollow tools removed (2026-12-11)**, end of the
  feature audit: ReplayRecorder (F9/F8) recorded only the player's x/z
  and moved the player along it while the wave ran live: removed.
  The in-game MapValidator checked a map it generated itself, not the
  arena or an OA map (its warnings described nothing played): removed
  (tools/ keeps its own validator; real maps log hurt zones and spawns
  at load since 1z16). WaveEditor: the F10 console view and the spawn /
  reward fields (spawnRadius, spawnAngleOffset, spawnFromCenter,
  pointsReward, upgradeReward; never applied) removed; waves.json keeps
  working (bot count, boss/minions, modifiers, HP/speed factors; older
  files with the removed fields still load). Found, not changed: the
  waves.json globals bossEvery, difficultyCurve and speedPenalty do
  nothing either (totalWaves and maxBots do). Help screen and startup
  text lose the F9/F8 lines. -1600 lines.
- [x] **Phase 1z21 — Repo layout (2026-12-11)**: the game moved from
  `prototypes/sdl2-gl3` to `game/`, the OpenArena mod (gamecode
  submodule, assets, suite, installer, docs) to `mod/`. The top-level
  README now starts with the game. Mod workflows run in `mod/`
  (`defaults.run.working-directory`). `VERSION` is 0.1 (tag
  `proto-v0.1`); `scripts/package-linux.sh` bundles SDL3 / SDL3_mixer in
  `lib/` and adds `run.sh`, so the tarball runs without a local SDL3.
- **Phase 2 — Balance pass, log so far** (ROADMAP.md, "At a glance", item 1):
  (Sim fidelity fixed 2026-12-07: revive works, player kites and buys
  health upgrades like the real menu; plasma now actually fires in the
  sim — it was leveled but unused, 43% of sim damage at a wave-20 clear,
  perfect-aim so it overstates the real projectile; bossKills counted
  per 5-wave interval; avgBotAliveTime now over kills from all weapons,
  not railgun-kills/all-spawns; fixed srand seed for reproducibility;
  no more damage dealt to railgun-killed corpses. New baseline (after
  the wave cap below): --playtest 20 clears wave 20 (Arena 170 kills,
  0 deaths; Ghost 170 kills, 1 death).) Per-loadout sim landed 2026-12-08: `--playtest 20
  --ghost` (or `--playtest-ghost 20`) simulates the Ghost kit —
  GhostRules sniper damage/lockouts, ambush + kill-chain combo
  multiplier (Phase 1n), energy regen/kill rewards, cloak from
  last-known hunt positions, real wave_system spawn priorities
  including stealth (wave 6+) and detector bots (boss waves 8+;
  normal-wave detector branch stays shadowed by the shooter rule,
  as in wave_system), detector/boss-phase-3 cloak ignores with
  swarm, EMP stun, and the Tac-Nuke paint/inbound/detonate cycle
  (scanner skipped: sim auto-targets everything, a scan would only
  drain energy). Perfect aim overstates as in Arena. Ghost
  baseline: clears wave 20 (170 kills, 1 death, 6 cloak / 2 EMP /
  2 nuke uses).

  Wave cap (first Phase 2 pass, 2026-12-08): normal waves are capped
  at kMaxBotsPerWave = 15 in both generateWaveConfig() and
  BalancingDB::getWave(); the uncapped wave+1 curve hit 22 drones at
  wave 21. With `--max-deaths 10`, a 50-wave run reached wave 32
  (Arena) and wave 26 (Ghost), vs wave 22/23 before the cap.

  Modifier fidelity (2026-12-08): new `--modifiers` flag models
  SPLITTER (minis on kill: 30+wave*3 HP, 1.3x speed, splitters-1),
  REGENERATION (+1 HP/s, 1 s timer), SHIELD (+50 HP) and
  SPEED_BOOST (1.2x); default off. With --modifiers the wall moved to
  wave 13 (Arena) / 12 (Ghost) before the later curve changes. The
  sim's auto-build may under-gear; that caveat still applies.

  Modifier fidelity (2026-12-09): the sim now models all eight flags
  individually, not only the fusion table — FROST slows the player
  (0.7x), FRENZY speeds bot attacks (cooldown x0.75), VAMPIRE heals
  bots 2 HP per hit (capped at max health), TIMELAPSE shrinks the
  arena 0.3 u/s. Fusion waves keep their table values and add the
  effects the table lacks: BULLET_HELL 0.5 u/s + 1.5x player damage,
  ETERNAL_WINTER 0.7x/0.3, BLOOD_MOON bot 1.3x/1.2x + lifesteal,
  LEECH_SWARM 1.1x; TIMESHIFT's table had shrink 0, so the TIMELAPSE
  fallback now gives it 0.3. Wave curve: SPLITTER moved out of wave 12
  (it was the 12-13 wall), 16-20 ETERNAL_WINTER, 21+ BULLET_HELL.
  The 20-wave --modifiers baseline is now 0 deaths / 264.1 s (the lower
  HP curve below; previously 1 death / 314.2 s); the new modifier
  effects still bite from wave 21. Tests: profile table for every
  flag/fusion plus a forced-FRENZY integration (kite=false test hook)
  showing damage taken rises; full suite green.

  HP curve / 50-wave goal (2026-12-09): the playtest sim used
  1 + 0.06*wave, but the runtime spawned bots with 1 + 0.1*wave in
  getBalancedBotStats()/getBotMaxHealth() — the tuning was sim-only.
  Both now share botHealthMultiplier() (6%/wave) in balancing.h, so the
  game and sim run the same curve. 50 waves with --max-deaths 15 now
  complete (13 deaths / 904.2 s, final levels 10/10/10, health 15);
  with --max-deaths 10 the run reaches wave 48. Before, 50 waves needed
  ~50 deaths (wave 49 at the 50-death cap). The Ghost loadout keeps the
  old 10%/wave curve via a per-loadout override in the sim, so its
  20-wave baseline (1 death, 2 EMP / 2 nuke) and special usage stay
  intact. 20 waves --modifiers: 0 deaths / 264.1 s. Trade-off: waves
  1-20 are slightly easier (0 deaths instead of 1); a piecewise
  4-5%/wave after wave 20 was tested and only reached 46-47 waves at
  15 deaths, so the global 6% is what buys the full 50.

  Sim/runtime parity closed (2026-12-09): the runtime Boss got an
  extra *1.5 in getBalancedBotStats()/getBotMaxHealth() that the sim
  never applied, so the 50-wave result held only in the sim. Now one
  knob, kBossHealthMult in balancing.h, read by runtime, sim and the
  startup report. Measured with the sim on the runtime value: 1.5 ->
  wave 45 at 15 deaths (4 deaths at the wave-45 boss), 1.35 -> 43,
  1.25 -> 47, 1.0 -> 50 (13 deaths / 1098.6 s; 48 at --max-deaths 10).
  Set to 1.0: game bosses lose a third of their HP, sim numbers are
  unchanged and now hold for the game. Ghost 20-wave stays 1 death.
  generateWaveConfig::healthMultiplier (5%/10%, read only by tests)
  now returns botHealthMultiplier(). Also fixed: WaveEditor defaults
  carried 1+0.1w HP / 1+0.05w speed factors and their own bot-count
  and modifier table, and configWithOverrides() applies a whole
  entry once any field is edited — so "set 12 botCount 12" doubled
  HP on top of the balanced stats and re-enabled SPLITTER. Entries
  (in-game editor, neon-tools and cmdAdd) are now seeded from
  generateWaveConfig() with neutral 1.0 factors; tests in
  test_wave_editor.

  Aim accuracy (2026-12-09): every number above is perfect aim. New
  `--accuracy A` (0..1 or percent, default 1) gives each railgun/
  plasma/sniper shot a hit chance of A at <= 15 u, falling linearly to
  0.6*A at 50 u; the lightning beam is held on target and forgives half
  the miss chance. A sniper miss still breaks cloak and costs the 1.5 s
  miss lockout. Misses roll on a separate fixed-seed RNG, so spawns
  are identical at every accuracy and A=1 reproduces the old numbers
  exactly (report gains an "Accuracy" line with shots hit/fired).
  Falloff and beam bonus are assumptions until calibrated against real
  runs. 50 waves, --max-deaths 15:

  | accuracy | Arena wave | shots hit |
  |----------|-----------|-----------|
  | 100%     | 50 (13 deaths) | 100% |
  | 80%      | 41        | 79.5%     |
  | 60%      | 32        | 64.2%     |
  | 50%      | 26        | 54.3%     |
  | 40%      | 22        | 47.2%     |

  Ghost (20 waves, --max-deaths 15): 100% -> wave 20 (1 death), 70% ->
  wave 10, 50% -> wave 6. The miss lockout makes Ghost far more
  aim-sensitive than Arena. Next: measure real hit rates (per-wave
  playtest log) before retuning the HP curve or the sniper lockouts.
  Tests: testAimAccuracy in test_playtest (hitChance shape, A=1 parity,
  reproducibility, lower accuracy is harder for Arena and Ghost).
  Per-wave playtest log (2026-12-09): src/wave_stats.* appends a
  WaveStats line per wave to neon-wave-stats.log (shots/hits per weapon
  in the sim's distance bands, time, kills, downs, damage);
  tools/wave_stats.py turns it into a calibrated --accuracy and checks
  the far/near falloff the model assumes (0.6). Lightning is left out of
  the estimate: in the game the beam locks onto any bot within 15 units,
  while the sim treats it as aimed (A + (1-A)/2), so the sim understates
  it at low A. Next: play 10+ waves per loadout, then retune.
  Tests: test_wave_stats.
- [x] **Camera fix (2026-12-09)**: Mat4::lookAt had its rotation
  transposed since the first commit: correct only at yaw 0/180, mirrored
  and shifted otherwise (invisible near the arena origin, fatal on BSP
  maps). Fixed; test_movement checks the camera against the facing.
- [x] **Map mode, stage 1 (2026-12-09)**: `--arena-map <name>` plays the
  waves on an OpenArena BSP map (src/map_arena.*): map drawn in the game
  pipeline, box-vs-brush collision with gravity, stairs (18 Q units)
  and player clip, player/bots at the map's spawn points, projectiles
  and hitscan stop at walls, bots aim in 3D, fall-out respawns. Cover,
  arena shrink and savegames are off in map mode. 12 OA maps load with
  no body falling out; 15 bots cost <1 ms/frame on average.
  Tests: test_map_arena (synthetic BSP: walls, steps, clip, traces,
  spawns). Not yet: brush models (doors/lifts), coop player 2.
- [x] **Map mode, stage 2 (2026-12-09)**: bots route on the map
  (src/map_nav.*). On load a walk graph is flood-filled from the spawns:
  1-unit lattice, any number of floors per cell, every edge tested by
  walking it with the bots' own collision (stairs, player clip, one-way
  ledge drops). A* per bot, re-planned every ~0.5 s (2 s for unreachable
  goals); straight at the goal only when it is near, on the same level,
  with a body-wide clear corridor and floor all the way. Waypoints are
  skipped only after a test walk with the real box; unreachable goals
  (up a jump pad) give a partial path and the bot holds at its end; a
  stuck watchdog forces a re-plan. MapCollision got a 128-unit brush
  grid (graph build 6-40x faster, identical results).
  Measured on 8 OA maps, bots walking from every spawn to every other:
  697/716 walkable routes reached (straight chase: 215), steering
  <= 0.08 ms/frame for 15 bots, graph build 20 ms - 1.5 s (islanddm).
  Tests: test_map_nav (graph, levels, routes round a wall, stairs vs.
  drop, sealed room, ledge choice, walkable, steering).
- [x] **Look and feel fixes (2026-12-09)**: mouse pitch was inverted and
  the weapon viewmodel hung sideways (both hidden by the old transposed
  lookAt); Ghost aim assist pulled away from the target vertically;
  lightning fired on RMB only although the help says LMB (and never on
  the pad). Fixed; look input via applyLook() with tests in
  test_movement.
- [x] **Visual check (2026-12-09)**: tests/visual_check.py screenshots 11
  fixed scenes under Xvfb (--arena/--look/--weapon/--fire scene options),
  fails on blank frames, an inverted or dead mouse pitch and a dead
  turn, and writes a contact sheet; runs in CI with the sheet as an
  artifact. Verified that it fails with the old inverted pitch.
- [x] **Sim lightning = game lightning (2026-12-09)**: the sim fired 8 dmg
  at 10/s, chained bot to bot with falloff and rolled aim per tick; the
  game fires 25 dmg (+5/level) at 20/s at the 3 nearest bots within
  15 (+2/level) units of the player, no aiming. Shared numbers now in
  src/arena_weapons.h (game, sim, balance DB). Effect, Arena --playtest
  50 --modifiers --max-deaths 3: wave 39/19/11/11 at accuracy
  1.0/0.7/0.5/0.3 before, wave 50 at all four after (lightning ~40-60%
  of the damage). Arena is far easier than the sim used to say; the
  sim still fires all three Arena weapons at once, unlike a player.
  Also fixed: the lightning range upgrade survived into the next run.
- [x] **Sim plays like a player (2026-12-09)**: one Arena weapon in hand
  (lightning while a bot is in its range, else the railgun, which
  out-damages plasma at every level); the shop as in the game (1 point
  per upgrade, 1 + wave/3 points plus 3 on boss waves, level cap 5, no
  plasma upgrade, health upgrade heals fully); weapons start at level 1
  (were 0); railgun +15 dmg per level (was +15%). Shared in
  arena_weapons.h. --playtest 50 --modifiers --max-deaths 3, wave at
  accuracy 1.0/0.7/0.5/0.3: Arena 39/34/34/34, Ghost 23/7/2/- (Ghost
  before: 24/6/2). Arena barely depends on aim (lightning carries it),
  Ghost depends on it entirely. Not modelled: move speed upgrade, the
  modifiers' points scale.
- [x] **Shots hit the drawn bot (2026-12-09)**: hit tests used a sphere at
  bot.pos, which is the bot's feet, while the MD3 model stands ~2.1 tall
  above it: aiming at the body missed the ghost sniper every time (a
  real session: 0/10 hits, 7 of them at close range), and railgun/plasma
  missed heads. Shots now test a vertical capsule around the drawn body
  (game_math.h botModelCenterY, shared with the renderer); primitive
  fallback bots keep the sphere at pos. Driven check: the same aimed
  shot kills with the fix and misses without it. Tests in test_ghost.
- [x] **Screen shake removed (2026-12-09)**: the camera jumped up to
  +-4 units per frame on hits, kills and the nuke (the shake strength was
  used as the offset). Toning it down was not enough for the
  playtester, so it is gone. The options page also got its value bars
  on their rows (they hung one row low) and ENTER on BACK now works.
- [x] **HUD in the menu font (2026-12-09)**: score, wave, weapon,
  hints, announcements, damage numbers, kill feed, achievement popup and
  the upgrade shop now use the Orbitron atlas like the menus instead of
  the blocky 5x7 bitmap font (still the fallback without the atlas).
  Key-box letters are centred, the shop's levels are right-aligned (long
  names ran into them) and --upgrades shows the shop for the visual
  check.
- [x] **Health floor on wave clear (2026-12-10)**: clearing a wave tops
  health up to at least 50 % of max (never lowers it). Health did not
  refill between waves at all; playtests on OA maps died in wave 2 (60
  damage in wave 1, the last 40 in wave 2). Shared rule in
  arena_weapons.h (healthAfterWaveClear), used by the game (both coop
  players while alive) and the sim. Sim, --playtest 50 --modifiers
  --max-deaths 3: Arena 39/34/34 -> 39/39/39 at accuracy 1.0/0.7/0.5;
  Ghost 23/7/2 -> 24/7/2 (Ghost dies inside a wave, not by attrition).
  The sim runs the flat arena, so the effect on maps needs playtests.
- [x] **FULLSCREEN / VOLLBILD in the options (2026-12-10)**: fullscreen
  already existed (F11, Alt+Enter, saved as "fullscreen") but only the
  help text mentioned it. The options page now has a row for it
  (LEFT/RIGHT/ENTER toggle, borderless desktop fullscreen). Xvfb has no
  window manager, so the toggle itself is not checked headless.
- [x] **Ghost miss lockout 4 s -> 1.5 s (2026-12-10)**: after a miss the
  sniper was locked for 4 s, and Ghost died inside waves at moderate
  aim. Sim, --playtest 50 --modifiers --max-deaths 3, waves reached at
  accuracy 1.0 / 0.7 / 0.5: 24 / 7 / 2 -> 24 / 11 / 8. One knob at a
  time: +50 % sniper damage 24 / 7 / 2, Arena HP curve 24 / 8 / 2, so the
  lockout is the lever. Single runs; 1.0-3.0 s jump around (2 s: 8 / 10,
  3 s: 9 / 2). Ghost stops at wave 24 even at 100 % aim (late-game
  damage, separate). On OA maps playtests also show few shots and 100
  damage in ~20 s from close bots, which the flat-arena sim does not model.
- [x] **Per-user data directory (2026-12-10)**: options, savegame,
  highscore, replay and the wave stats log lived in the working
  directory, so starting the game from another folder lost them. They
  now go to SDL's pref path (~/.local/share/neon-arena/ on Linux),
  NEON_DATA_DIR overrides it (visual check, tests). An existing file in
  the working directory is copied over on first use and kept.
  src/user_paths.h, tests/test_user_paths.cpp; tools/wave_stats.py reads
  the new location by default.
- [x] **Ghost: sniper damage in the upgrade shop (2026-12-11)**: Ghost
  could only buy health, so its damage never grew. In a Ghost run the
  railgun slot is SNIPER DAMAGE (+30 per level, 200 -> 320 at level 5,
  railgunLevel is the sniper level, no savegame change) and LIGHTNING
  RANGE is greyed out. Sim (Ghost buys sniper, every third buy health),
  --playtest 50 --modifiers --max-deaths 3, waves reached at accuracy
  1.0 / 0.95 / 0.9 / 0.7 / 0.5: 24 / 19 / 12 / 11 / 8 -> 24 / 24 / 19 /
  13 / 10. +50 and +75 per level jumped around and fell to 7 at 0.5.
  Wave 25 (boss) still stops Ghost at full aim. A real Ghost run on
  am_galmevish (19/20 sniper hits) died in boss wave 5, which the flat
  sim clears; the Ghost sim test now runs 30 waves, because perfect aim
  no longer needs EMP/nuke before wave 20.
- [x] **Map mode, stage 3**: jump pads, teleporters, items, lifts.
  - [x] **Teleporters (2026-12-10)**: 43 of the 85 OA maps have them
    (aggressor and am_galmevish 4 each, oa_dm1 1); they did nothing.
    `trigger_teleport` volumes (brush model bounds + entity origin) and
    their `targetname` exits are parsed from the BSP. A player, bot or
    sim body touching one comes out at the exit, falling stopped; the
    player faces the exit's angle. The nav graph gets a portal node at
    each trigger (half-cell margin: triggers are thin slabs no cell
    center reaches) with one edge to the exit, and the fill carries on
    from there, so areas only reached by teleporter are on the graph
    and bots route through teleporters when that is shorter. Real-map
    walk test: every bot reached the exit (aggressor 8 of 16 walked,
    am_galmevish 16/16 and oa_dm1 4/4 teleported). Not modelled: Q3's
    exit speed, telefrags, the teleporter sound and flash.
  - [x] **Jump pads (2026-12-10)**: `trigger_push` volumes and their
    target are parsed from the BSP. Q3's AimAtTarget gives the climb
    (top of the arc at the target, game gravity); the flight from the
    trigger's center is simulated once on load to find the landing
    spot, and a body touching the pad is aimed from where it is to that
    spot (Q3's fixed velocity throws a body touching the edge off the
    ledge, or straight up and back onto the pad). In the air the
    momentum carries until landing (walls stop it only while falling,
    so the pad's rim does not), the player steers a quarter, bots not
    at all and re-plan on landing. The nav graph treats a pad as a
    portal to its landing spot (cost by flight time); floor nodes more
    than a stair step below a raised pad do not enter it, and thin
    triggers under the pad's surface reach up to it. Real-map walk test
    on 14 maps with 131 pads: 125 usable (6 aim down or never land), 89
    walk starts, 80 launched, 86 reached the landing node (66 with the
    Q3 velocity and the first draft). Not modelled: the pad sound,
    Q3's air control and target_push.
  - [x] **Items (2026-12-10)**: the maps' item_* / weapon_* entities
    (not "notfree" team items, not ammo/holdables/haste etc.) are
    pickups, dropped to the floor below them unless suspended: health
    (+5/+25/+50/mega, capped at max health, the small and mega packs up
    to +50 over it), armor (+5/+50/+100, max 100, takes 2/3 of every
    hit as in Q3), weapons (Arena has them all and there is no ammo: 5 s
    off the special cooldowns) and the quad (all specials recharged).
    A full player leaves a pack lying. Q3 respawn times (health 35 s,
    armor 25 s, quad 120 s; weapons 30 s instead of 5). Drawn as
    spinning neon outlines (cross, shield, diamond) over a floor ring
    that dims while the item respawns; armor bar above the health bar,
    a pickup line on the HUD. The sim picks them up too and walks to
    the nearest health item under half health (--no-items for the old
    numbers). --realistic, waves cleared with / without items: aggressor
    Arena 11/9, Ghost 5/2; am_galmevish 9/8, 4/4; oa_dm1 12/11, 4/4;
    kaos 4/4, 6/2. Scene options --view-item N / --take-item N for
    screenshots. Not modelled: ammo, haste/regen/invisibility, holdables,
    bots picking items up.
  - [x] **Lifts and doors (2026-12-10)**: 26 of the 85 OA maps have
    func_door (73) or func_plat (33); they were not solid, so a shut
    door was passable and a lift was a hole. Now Q3's binary movers
    (`map_movers.h`): doors slide by their size minus lip at their
    speed, open when a body comes within the door trigger (team bounds
    grown 120 u on the thin axis), stay open while someone is there and
    shut "wait" s later; START_OPEN swaps the ends, teams move together,
    a door closing onto a body turns around (crushers wait). Lifts rest
    at the bottom, rise when stepped on, carry who stands on them and
    stay up 1 s after the last one left. Buttons (player only, or shot
    if they have health) and trigger_multiple / trigger_relay fire their
    targets; doors with health open when shot. func_static is solid;
    entities the OA game does not spawn in FFA ("notfree", "gametype"
    lists) are neither solid nor drawn. Shots and sight lines stop at
    movers. Nav graph: doors that open by themselves count as open
    (also those with a trigger_multiple right at them, which then open
    when walked into from the far side too, unlike Q3); lifts are
    portals from their top at rest to the floor beside their top, and a
    bot riding one keeps to its middle. A door that moves up with a
    trigger_multiple on its top is a lift too (kaos's lifts); the jump
    pads kaos buries under them stay buried (a pad's floor is found
    without movers). Real-map walk test on the 26 maps: 41 of 41 lifts
    (33 plats, 8 kaos/kaos2 doors) carried a bot to the exit, 16 of 16 walkable
    self-opening doors let one through; of the 25 buttons on these
    maps, 17 were pressed by a player walking up along the graph, the
    other 8 sit where the walk does not get (a jump, a far ledge) and
    fire once the player is at them. Scene options --view-mover N / --ride-mover N. Not modelled:
    func_bobbing, func_train, func_rotating, crush damage, mover sounds;
    bots do not press buttons.
  - [x] **Bots get everywhere (2026-12-10)**: the map sim counted a
    wave that timed out (bots left after 120 s, none able to reach the
    player) as cleared. It now marks those waves (TIMEOUT in the wave
    table) and reports `Max Wave w/o Timeout`, the last wave cleared by
    kills before the first timeout; `NEON_SIM_DEBUG=1` prints where
    everyone was, `NEON_SIM_SEED=n` runs another fixed seed. Fixes:
    - Leaps: the graph build tries a jump (two run-up speeds) wherever
      a walk is blocked or runs off a ledge, and keeps it as an edge
      when it lands on a cell center that walking does not reach (up
      more than a stair step, or 2+ cells across a gap or railing),
      re-aimed until it lands there, from starts 0.12 off too, with
      floor under the landing's middle. Bots jump them at the proven
      speed (`NavLeap`, `MapNav::startLeap`).
    - Steering: a bot already on its way along the first edge is not
      sent back to its cell center on each re-plan (slow bots never got
      off a ledge); a drop's end is not reached while still on the
      ledge above it; a stuck bot goes back to the center, where its
      edges were proven (bots put back in on a stair, sleekgrinder).
    - Portals stay at the cell center the walk proved and lead on into
      the trigger (`Node::into`); a bot in a portal cell with no walk to
      another node goes in (oa_dm2: it was routed through the
      teleporter's frame), one just put out beside the way back does
      not (am_galmevish: to and fro).
    - Jump pads that throw straight up, or down on their own floor:
      bots are given the drift a player steers onto the highest ledge
      in reach (16 headings, up to the air control), checked from
      everywhere the body touches the trigger; with no ledge in reach
      bots walk over the pad (they bounced on it for good). The sim
      player lands like a bot.
    - Bots right below or above the player keep coming (they stood
      still under it, aggressor); a step up is lifted as far as a low
      ceiling allows (Q3 does the same; small moves stuck on oa_dm3's
      ramp); the sim player keeps flying when it stops walking in the
      air (it hung in mid-air out of reach, cbctf1).
    Measured on all 85 OA maps, 15 waves Arena `--realistic`, seeds
    0-2 (255 runs), before -> after: wave timeouts 837 -> 302, runs with
    a timeout 123 -> 56, maps with one 56 -> 31, summed clean waves
    2009 -> 2546. Lifts 41/41 and doors 17/17 still pass. Left: water,
    lava and slime were pits (see the next entry), bots fall off narrow
    catwalks (pxlfan, suspended).
    Tests: test_map_nav (leaps, ledge drop, vertical and ledgeless
    pads, portal cells, low-ceiling step), test_playtest
    (sim_no_timeouts_flat).
  - [x] **Water, lava and slime (2026-12-10)**: 45 of the 85 OA maps
    have liquid brushes (contents water 32, slime 16, lava 8); they were
    pits, so bots walked the bottom of oa_dm7's pool and never got out.
    Now (`MapCollision` liquids, Q3's water level 0-3 from points 1, 25
    and 50 above the feet):
    - Swimming (Q3 PM_WaterMove): waist deep or more, no gravity; the
      jump key swims up (160 u/s), without it a body sinks (60 u/s);
      half speed (pm_swimScale). Swimming up ends floating 36 u under
      the surface, which counts as a floor; floating at a pool's edge a
      body climbs out up to 56 u (Q3's water jump as a step). A body on
      the bottom walks there (underwater stairs and tunnels, oa_bases5).
    - Lava hurts 30, slime 10 per water level once a second (Q3), the
      game-over panel names it; the sim player takes it too.
    - Nav graph: a drop into a pool lands at the float height, swim
      edges cost double, no nodes in lava or slime (no leaps from or
      into liquids). Bots always swim up; one in lava or slime is put
      back at a spawn, one stuck under a ledge in the water off the
      graph counts as stranded.
    - Look: liquid surfaces drawn after the solid ones, blended, without
      depth writes: see-through cyan water, green slime, glowing lava,
      with drifting ripple bands. Scene options --view-liquid N /
      --swim-liquid N.
    Measured as above (85 maps x seeds 0-2), before -> after: wave
    timeouts 302 -> 194, maps with one 31 -> 26, summed clean waves
    2546 -> 2680; pxlfan 40 -> 1, oa_dm7 22 -> 4, am_mckinleyish2 25 ->
    0, ce1m7 21 -> 0. More on dm4ish, am_lavaarena, oa_dm2 and
    islandctf: runs there get further; the stuck bots sit at stair
    spots that the old code fails on too. Graph build times unchanged.
    Not modelled: drowning, swimming down (dive) and free 3D swimming
    for bots (they float or walk the bottom), underwater view tint,
    liquid sounds, liquids in brush models.
    Tests: test_map_nav (liquid levels, swim up / sink / float / climb
    out, walking the bottom, float nodes, none in lava, a bot swimming
    across), test_death_cause (lava, slime).
  - [x] **Unstick hop (2026-12-10)**: the most common stuck spot left
    was a stair step proven from its cell center (17 u up) with the bot
    a few units lower beside it, so the step was over the 18 u step
    height (dm4ish, am_lavaarena, dm6ish). As Q3 bots jump when stuck:
    a bot the watchdog finds stuck below its next waypoint, 0.25-1.3
    units higher and under 1.6 away, hops toward it (`kHopTime` 0.6 s
    across, at most once per 1.5 s), through the leap path in
    bots.cpp / SimMap. Measured as above: wave timeouts 194 -> 143,
    maps with one 26 -> 22, summed clean waves 2680 -> 2749; dm4ish
    30 -> 0, am_lavaarena 16 -> 0, dm6ish 12 -> 0, others within
    +-3 (noise). Tests: test_map_nav (hop when stuck below a step, not
    twice in a row, not when moving, level or far).
  - [x] **Frame spikes: map textures (2026-12-10)**: a played round
    on oa_dm7 logged a 3.5 FPS frame. Map textures were loaded the first
    time a surface came into view, ~25 ms each (every pk3 entry of every
    pk3 compared per lookup, three extensions tried): the first frame
    took 260-390 ms for 11-17 textures and each new view in play hitched.
    Now the pk3 lookup uses a name index and WorldBsp loads all of the
    map's textures with the map (under the loading screen): 16 textures
    in 33 ms on oa_dm7, 85 maps average ~100 ms, most 445 ms (67
    textures). Headless min FPS oa_dm7 2.6 -> 11.9, oa_dm4 2.8 -> 13.5,
    islanddm 2.7 -> 21.7; the one frame left over 40 ms is the first
    (~55 ms, first GL use). NEON_SPIKES=1 logs every frame over 40 ms
    split into update, render and texture loads.
  - [x] **Map balance, step 1: melee through floors (2026-12-10)**: real
    Arena runs on maps die in waves 1-3 (oa_dm7: 100 damage in wave 1,
    160 in wave 3; aggressor 60 + 40) where `--realistic` sims reach
    waves 5-15 and take 0-8 in wave 1. One cause found: in the game a
    melee bot struck whenever it was within 4 units horizontally, with
    no height or wall check, so on a map it hit through floors, ceilings
    and walls (the sim's bots need `canSee`). Now, on a map, a strike
    also needs the player within 1.5 units of the bot's level and a
    clear line between them. WaveStats lines now split the damage taken
    into dmg_melee / dmg_shot / dmg_other, so the next real runs show
    where health goes before wave numbers are retuned.
  - [x] **Last bots of a wave (2026-12-10)**: a playtest on oa_dm7 spent
    68 s of wave 3 searching for the one bot left: at low health BotAI
    retreats 12 units away from the player, and defensive bots keep
    their distance. `last_bots.h`: once a bot of the wave has died and at
    most 2 are left, after 8 s a pulsing cyan arrowhead on a ring round
    the crosshair points at each one (turning with the player like the
    hit arcs), and after 20 s they stop retreating, flanking or idling
    and hunt the player (a nuke still makes them evade). Tests:
    test_last_bots (timer, stages, a wave).
  - [x] **Bots on jump pads (2026-12-10)**: two pad loops from the
    sim's stuck list. kaos: a bot touching the pad at the foot of a ledge
    on its edge rose into the ledge's underside and dropped back onto
    the pad, for good; a bot whose column up to the landing height is
    blocked is now launched from the trigger's center when that column
    is clear. czest1tourney: the two tower-top pads' flights each fall
    through the other's trigger, tossing bots to and fro; a bot in a pad
    flight no longer touches pads (it comes down where the nav edge was
    proven; players still do, as in Q3). Measured (85 maps x 3 seeds):
    summed clean waves 2749 -> 2806, timeouts 143 -> 142; ps9ctf 15 -> 9,
    czest1tourney 11 -> 7, kaos2 9 -> 2, oa_dm7 4 -> 0. pul1duel-oa
    11 -> 25 is the same pre-existing spot (a nook beside its pad with no
    walkable way to a graph node), hit more as runs got further. Left:
    that nook, ps9ctf and oa_dm2 (the sim player wedged where bots
    neither reach nor see it). Tests: test_map_nav (bot falling through
    a trigger, launch from the center under an overhang).
  - [x] **Boss and bot cadence: sim = game (2026-12-11)**: realistic
    Ghost sims died in boss wave 5 in 5 of 12 runs (am_galmevish,
    aggressor, oa_dm7 x 4 seeds), to the lone boss. The sim's boss hit
    for 25 every second (25 dps whenever it saw the player); the game's
    fires by phase: an aimed fan of five 20s every 3 s (one lands), a
    double 25 every 2.5 s, a 20 every 1.5 s, a ring of eight 30s every
    2 s. And every sim bot attacked once a second, shooters too, which
    fire every 2 s in the game. `bossAttack(phase)` in balancing.h is
    now the one table both read; the sim deals the expected damage per
    attack (the ring only near one of its rays) at each type's own
    cadence. Game fixes on the way: the phase-1 fan pointed at -z
    whatever the player's direction (now centred on the player, up and
    down too on maps), and the phases used 750 + 55 x wave as the boss's
    full health, under the real one (the HP curve), so phase 1 lasted a
    third longer. Same 12 runs after: Ghost dies in wave 5 once (was 5),
    mean waves reached 6.5 -> 8.8; Arena 3 of 4 maps at 12-15. The
    --realistic preset was fitted to real runs from before the melee
    fix above, so it wants refitting to new real runs. Test:
    test_playtest's half-accuracy check compares time (damage no longer
    differs: 750 vs 771, 1103 s vs 874 s).
  - [x] **Under water (2026-12-11)**: swimming worked but felt bare.
    `underwater.h` (Q3's rules): 12 s of air with the head under, then
    drowning damage once a second, 2 and 2 more each second up to 15
    (HitCause::Drown, "ERTRUNKEN"/"DROWNED"); air back in full when the
    head comes out. With the camera eye in a liquid the composite pass
    tints and wobbles the view (water blue, slime green, lava all but
    blind orange; Renderer::setUnderLiquid). An AIR bar above the health
    bar while the head is under, red and blinking when drowning.
    Generated sounds: a splash going in and out, bubbles going under, a
    gasp coming up after drowning. Not in the sim (its player does not
    stay under). Tests: test_underwater (moments, 12 s of air, damage
    steps and cap, a breath resets), test_death_cause (drown).
  - [x] **Bots press buttons (2026-12-11)**: doors worked by a button
    were walls to bots (the graph ran around them, bots waited there).
    Now the graph sees those doors open (at their open place, not taken
    out: leaving a sliding door out laid lanes into its open panel, where
    bots stacked on oa_dm2). A bot whose path runs into a shut button
    door (or that is stuck at one) goes and presses the nearest button on
    its side (MapArena::botErrand, NavAgent::errand, at most 20 s), or
    shoots a shootable one in sight; the door then stays open long enough
    for its walk back (MapMover::holdT). With no button on its side (a
    door opened from inside) the door gives way to a stuck bot. Bots no
    longer press buttons just by brushing past them. Doors with no
    reachable button open on touch. Checks: a bot walking through each
    button door both ways on 5 maps, 8/22 -> 16/24 through; doors and
    lifts still 17/17 and 41/41; full sim (85 maps x 3 seeds) sum-max
    3332 -> 3345, oa_dm2 waves 27 -> 45 (its remaining timeouts sit on a
    lift, as on main), am_spacecont's door is still out of reach. Tests:
    test_map_movers (graph through the door, button errand and hold,
    far side, passing a button).
  - [x] **Bobbing platforms and trains (2026-12-11)**: func_bobbing and
    func_train stood still. Now they move as in Q3: bobbing parts swing
    along their axis (height, speed, phase; oa_shine's floating islands,
    oacmpdm4's platform, cbctf1's 1088-unit ferry, oa_shouse's fireballs),
    trains run their path_corner chain (speed and wait per corner; oa_dm2,
    oa_ctf4ish's sky bridge). Players and bots on them ride along, bodies
    in their way are pushed; a body pinned against a wall makes them hold
    still (Q3 would crush it). Those that roam further than 16 Q3 units
    are left out of the nav graph (bots do not plan over them); small
    wobblers (oa_koth2, 3-8 units) stay in. Not done: func_rotating (two
    fan maps; needs rotated collision); bots riding trains on purpose.
    Checks: a body on each one stays on for 12 s (cbctf1, oa_dm2, oa_shine,
    oacmpdm4, oa_ctf4ish); doors/lifts still 17/17 and 41/41; full sim
    unchanged (sum-max 3345 -> 3347). Tests: test_map_movers (sine swing,
    rider, held by a pinned body, train corners / wait / loop, use()
    ignored, out of the nav graph).
- [x] **Map mode, stage 4 (2026-12-09)**: MAP entry in the main menu
  (flat arena or any OA map in the pk3s, paged list, loading screen;
  choice persisted as arena_map in the options file, a map that fails
  to load falls back to the flat arena with a message). Neon look for
  the map textures (N on the MAP page, map_neon): brightened surfaces
  plus pink/cyan edge lines. Visibility culling: BSP tree, leafs and
  cluster PVS parsed, surfaces drawn only for leafs in the camera
  cluster's PVS and inside the frustum (submodels always drawn,
  NEON_NO_PVS=1 to compare). `--screenshot <png>` for look checks.
  Measured at the spawn view: oa_dm1 121/882 surfaces drawn (avg FPS
  559 -> 965), aggressor 350/1209, oa_dm4 417/1038, islanddm 504/557
  (open map, little to cull); screenshots with and without culling
  differ only by run-to-run noise. All 85 OA maps load and render;
  on average 46% of the surfaces are drawn at the spawn.
  Tests: BSP visibility cases in test_world_bsp (pointLeaf,
  clusterVisible, PVS mask, missing vis/tree, frustum).
- [x] **Phase 3a — Panel consistency**: pause/options/game-over framed panels.
- [x] **Phase 3b — Help/credits screen** in the menu (controls for both
  loadouts in the framed panel; ESC/Return/Space back).
- [x] **Phase 4a — Persistent quad VAO**: drawQuad/drawSceneQuad reuse
  VAOQuad/VBOQuad (streaming upload, no per-call gen/delete).
- [x] **Phase 4b — Soak + ASan runs**: 174s scripted ghost-mode soak
  (RSS flat ~175 MB over 10 death/restart cycles, no crash); ASan/UBSan
  suite clean locally (648 PASS, 0 findings) beyond the CI sanitizer pass.
- [x] **Phase 5a — Linux tarball**: scripts/package-linux.sh (clean
  out-of-source build + smoke gate) and CI artifact upload.
- [x] **Phase 5b-i — AppImage**: scripts/package-appimage.sh (linuxdeploy
  core bundling SDL2/GLEW/zlib via ldd; upstream SDL plugin repo is gone)
  plus CI artifact upload. Verified extract-and-run playtest + Xvfb smoke.
- [x] **Phase 5b-ii — Windows installer**. Done 2026-12-07 in two halves:
  `build-windows` CI job builds with MSVC via vcpkg manifest
  (`vcpkg.json`: sdl2/sdl2-mixer/glew/zlib, installed tree cached), smokes
  `--playtest` headless and uploads `neonarena-prototype-windows`
  (exe + runtime DLLs). Required two fixes: `src/math.h` renamed to
  `game_math.h` (shadowed CRT `<math.h>` for MSVC `<cmath>`) and
  linking `SDL2::SDL2main` (SDL renames `main`).
  The tools/ targets now build on Windows too and ship in the
  artifact beside the game exe: bsp-view's sibling-pk3 scan moved from
  POSIX dirent.h to std::filesystem, and its CMake gained the same
  SDL2main link.
  Installer half: `windows-installer` CI job (needs build-windows)
  compiles `installer/neon-arena-prototype.iss` with Inno Setup
  (choco), smoke-tests a silent install (layout checks + installed
  `--playtest`), and uploads `neonarena-prototype-windows-setup`
  (`neonarena-prototype-<version>-windows-setup.exe`, icon from
  `assets/neon-arena-prototype.ico`).
- [x] **OA-compat Stufe 0a**: neon-bsp-info tool reads OA pk3 archives and
  BSP38/BSP46 maps (lumps, entity classnames, shader names, world bounds).
- [x] **OA-compat Stufe 0b**: neon-bsp-view renders BSP46 maps (surfaces,
  diffuse textures from sibling pk3s, baked lightmaps; fly camera from
  the deathmatch spawn). No collision yet.
- [x] **OA-compat Stufe 1a**: walk mode in the viewer — brush collision
  (point-in-convex-brush, CONTENTS_SOLID), gravity + jump, axis-separated
  movement at the deathmatch spawn; F toggles fly/walk.
- [x] **OA-compat Stufe 1b-i**: entity markers in the viewer (pickups,
  spawns, flags as colored spinning boxes by classname; E toggles,
  own spawn skipped).
- [x] **OA-compat Stufe 1b-ii**: animated func_door in the viewer
  (proximity state machine, travel from model extent + lip, collision
  follows the panel; other submodels get their entity-origin offset).
- [x] **OA-compat Stufe 1b-iii-a**: func_plat (auto-cycle ping-pong,
  height/lip semantics from g_mover.c) and func_bobbing (sine motion,
  spawnflag axis, speed = period) animated in the viewer.
- [x] **OA-compat Stufe 1b-iii-b**: func_train target-path animation
  (ping-pong along path_corner chains, collision follows the train).
- [x] **OA-compat Stufe 1b-iii-c**: movers carry the player (ground-model
  delta applied per frame in walk mode; velY reset on ground contact).
- [x] **OA-compat Stufe 1b-iv-a**: functional pickups in viewer walk/fly
  mode (health/armor caps with refusal at cap, weapon/ammo pickup logs,
  30 s marker respawn).
- [x] **OA-compat Stufe 1b-iv-b**: wave bots in the viewer (spawn at far
  DM points, chase with brush collision + stuck-respawn, melee/ranged
  damage; player hitscan weapon with tracer, wave progression).
- [x] **OA-compat Stufe 1b-iv-c-i**: detour steering for stuck bots
  (perpendicular sidestep, alternating sides, up to 3 tries before the
  stuck-respawn fallback).
- [x] **OA-compat Stufe 1b-iv-c-ii**: leaf-graph pathfinding for bots
  (Dijkstra over non-solid BSP leaves, center-following with
  detour/respawn fallback when a path segment wedges).
- [x] **OA-compat Stufe 1b-iv-c-iii**: bot models — MD3 player models
  from the pk3s when found (skin textures, walk-cycle frames from
  animation.cfg, static fallback frame), primitive humanoids otherwise;
  plus bot types (melee rusher / shooter / tank) with distinct stats
  and tracers; weapons attached per type via tag_weapon (gauntlet/
  railgun/rocketl MD3s, frame-matched to the upper body part).
- [x] **OA-compat Stufe 1b-iv-c-iv**: MD3 death animations for bots
  (BOTH_DEATH1/2/3 frame ranges from animation.cfg with Q3-standard
  fallback) and muzzle flashes at tag_flash for bots and viewmodel.
- [x] **OA-compat Stufe 1b-iv-d**: player weapon viewmodel in the
  viewer's walk/fly view (camera-attached MD3 by picked-up weapon,
  recoil kick on fire; hidden in overview debug mode).
  MD3 models (Stufe 2) and IOQ3 savegame/demo formats stay out of scope.

## Milestones 1-3


### Milestone 1: Playable Loop ✅ DONE
- [x] Window + GL context (SDL3 + GLEW)
- [x] Basic renderer (shaders, VBO, VAO)
- [x] Player movement + mouse look
- [x] Wave spawning system
- [x] Bot AI (state machine, pathfinding)
- [x] Weapons (Railgun, Lightning Gun, Plasma, **Ghost Sniper**)
- [x] Collision detection (spatial hash)
- [x] Particle effects (ECS)
- [x] HUD (health, ammo, wave counter)
- [x] Audio (SFX + dynamic music)

### Milestone 2: Juice & Feedback ✅ DONE
- [x] Camera shake on hit (removed 2026-12-09, see "Screen shake removed")
- [x] Kill feed + damage numbers
- [x] Power-ups (health, score, damage)
- [x] Special abilities (nuclear, time slow, shield, **Scanner/EMP/Nuke**)
- [x] Overclock system (roguelite upgrades)
- [x] Score combos + multiplier
- [x] Audio polish (dynamic layers based on combat state)
- [x] Music scene system (menu, gameplay, boss, game over)
- [x] **Achievement popups** with sound feedback

### Milestone 3: Systems Integration ✅ DONE
- [x] Savegame: auto-save on pause/quit, delete on game over
- [x] Achievements: linked to kills/waves/combat, popup display
- [x] **Ghost-Modus**: Ghost Sniper, Cloak, Scanner, EMP, Tac Nuke + Detector bots
- [x] **Stealth Bots**: Invisible enemies (wave 6+), scanner-reveal mechanic
- [x] **Ghost Kill Cloaking**: 2s cloak after Ghost Sniper kill
- [x] PerfProfiler: integrate frame timing, in-game overlay toggle
- [x] ReplayRecorder: in-game recording (F9) + playback (F8) in the game loop
- [x] WaveEditor: console editor toggle (F10)
- [x] MapValidator: validate default arena at startup
- [x] Balancing: balance report at startup

## Feature audit (2026-12-11)

Which advertised systems actually act in the game. Found by reading
where each system's state is read, not only set. ✅ works, ⚠ partly,
❌ no effect. Fixes are logged in the phase entries above.

| System | Before the audit | Notes |
|---|---|---|
| Overclocks | ❌ | not buyable, drawbacks did nothing; fixed in Phase 1z9 |
| Arena shield (F) | ❌ | drawn, blocked nothing; fixed in Phase 1z9 |
| Time Slow (R) | ❌ | timer only; fixed in Phase 1z9 |
| MOVE SPEED upgrade | ❌ | reset every frame by the echo code; fixed in Phase 1z9 |
| Achievements | ⚠ | fixed in Phase 1z10. Was: lost on quit (only stored in the mid-run savegame); 6 of 25 never checked (KILL_100, KILL_1000, ALL_UPGRADES_LV5, ALL_WEAPONS, POINTS_100K, BOSS_RUSH); "100 railgun/lightning/plasma kills" unlock on the first; "3/5 kills in 1 s" count the wave's kills; Sharpshooter never; Fusion Scholar compares the current fusion's index with 11; "no damage to wave 10" means "no damage in wave 10" |
| Echo | ❌ | fixed in Phase 1z11. Was: the recording plays only after game over, the ghost is never drawn, so its boost never happens; the bot stun was a visual effect only |
| Wave modifiers | ⚠ | Phase 1z11 takes the four without effect out of the random pool. Work: Glass, Swarm, Double Points, Timewarp, Vampire, Frenzy, Overshield, Regen, Shield, Frost (player slow). No effect: Low Gravity, Mirror, Chaos, Mimic; Surge gives x3 points but no tougher drones; Frost has no frosty drones (both done 2026-12-18) |
| Overclock glitch meter | ❌ | filled on purchase, read by nothing, not shown; removed 2026-12-18 |
| Coop | ❌ | no way to turn it on (CoopManager::setCoopActive is never called); removed in Phase 1z11 |
| Tac-Nuke flash | ⚠ | the nuke works; its screen flash timer is never drawn |
| Rival ghost | — | fields only (Milestone 5, not built) |
| Power-ups, Ghost specials, EMP, cloak, combo, fusions | ✅ | |
| Replay recorder, wave editor, map validator, perf overlay | partly hollow | 1z15 (perf), 1z20 (removed / reduced) |



| Module | File(s) | Status | Notes |
|--------|---------|--------|-------|
| Renderer | renderer.cpp/h | ✅ Active | GL3.3 Core, shaders, bloom, VAO/VBO |
| Game Core | game.cpp/h | ✅ Active | Wave survival, player, collisions |
| Particle ECS | particle_ecs.cpp/h | ✅ Active | SoA, 8192 max, instanced |
| AudioManager | audio_manager.cpp/h | ✅ Active | SFX, spatial audio |
| AudioPolish | audio_polish.cpp/h | ✅ Active | Intensity from alive bots/boss/wave drives MusicGenerator layer gains; stereo delay-line reverb post-processes the music callback (arena-size wet level); playSFX3D uses listener-relative positional playback + occlusion |
| MusicGenerator | music_generator.cpp/h | ✅ Active | Procedural synthwave, scene-based; setIntensity (0..1) scales bass/arp/drum layers; BOSS scene selected on boss waves |
| SpatialHash | spatial_hash.cpp/h | ✅ Active | Collision broadphase |
| Savegame | savegame.cpp/h | ✅ Active | Auto-save on pause/quit, delete on game over |
| Overclock | overclock.cpp/h, overclock_rules.h | ✅ Active | 8 buff + drawback upgrades, two random offers in the wave-clear shop (since 2026-12-11; before that none could be bought) |
| Echo | echo.cpp/h | ✅ Active | Ghost replay, boost, stun, chaos |
| BotAI | bot_ai.cpp/h | ✅ Active | State machine, personalities |
| GamepadInput | gamepad.cpp/h | ✅ Active | First connected pad: sticks, triggers, deadzone, hot-plug (was the input half of the removed coop module) |
| WaveConfig | wave_config.h | ✅ Active | Data definitions |
| WaveEditor | wave_editor.cpp/h | ✅ Active | F10 console inspector; cmdSet/cmdAdd/JSON-marked entries override the spawned wave via configWithOverrides() (counts, boss, modifiers, health/speed factors on top of balanced stats); waves.json auto-loaded at startup |
| **Ghost Sniper** | **weapons.cpp/h** | ✅ **Active** | Hitscan 200 dmg, ADS, miss 1.5s / hit 1.5s / kill 0.8s, marked aim-assist |
| **Ghost Specials** | **specials.cpp/h** | ✅ **Active** | Scanner, EMP stun, **Tac Nuke**, Cloak; energy-guarded |
| **Detector Bots** | **bots.cpp/h** | ✅ **Active** | Type 6 from wave 8 — red cone reveals cloak, swarm call |
| **Stealth Bots** | **bots.cpp/h** | ✅ **Active** | Type 5 — hidden on minimap until scanned, erratic hover |
| **Ghost Kill Cloak** | **game.cpp/h** | ✅ **Active** | Kill grants 2s cloak; cloak hides from AI (last-known pos) |
| Weapons | weapons.cpp/h | ✅ Active | Railgun, Lightning Gun, Plasma, **Ghost Sniper** |
| Bots | bots.cpp/h | ✅ Active | Spawn, update, render + Stealth Bots |
| Score | score.cpp/h | ✅ Active | Combo, multiplier, kill feed |
| PowerUps | powerups.cpp/h | ✅ Active | Health, score, damage boost |
| Specials | specials.cpp/h | ✅ Active | Nuclear, time slow, shield, **Scanner/EMP/Nuke/Cloak** |
| HUD | hud.cpp/h | ✅ Active | Crosshair, minimap, wave announce |
| Menu | menu.cpp/h | ✅ Active | Framed panel menu (title/items/controls inside the panel, highlight-bar selection) + Q: Quit to menu from pause |
| Balancing | balancing.cpp/h | ✅ Active | Balance DB; startup report + --playtest simulation |
| Achievements | achievements.cpp/h | ✅ Active | 25 achievements, hook into kills/waves/combat |
| PerfProfiler | perf_profiler.cpp/h | ✅ Active | Per-frame ring buffer in the game loop (F1 overlay), summary printed on exit |
| stb_image | stb_image_impl.cpp | ✅ Active | Compiles stb_image (textures, font atlas, MD3 skins) |
| Shader | shader.cpp/h | ✅ Active | GL shader compilation |
| Text | text.cpp/h | ✅ Active | Bitmap font rendering |
| Playtest | playtest.cpp/h | ✅ Active | Headless balance sim via --playtest [waves] + unit tests |

## Since the ROADMAP split (2026-12-11)

- **ROADMAP split (2026-12-11)**: ROADMAP.md keeps the overview and the
  open work; the done entries moved here unchanged, the Ghost kit and
  architecture notes to docs/ARCHITECTURE.md. The stale Build and Test
  Suite sections were dropped (README-quickstart.md has both).
- **src/ sorted into area folders (2026-12-11)**: the 103 flat files in
  `src/` now sit in core/, render/, world/, ai/, gameplay/, ui/, audio/,
  input/ and sim/; includes name the area (`"world/map_arena.h"`).
  CMakeLists, tests/run_tests.sh and the tools follow; no code changes.
  The table is in docs/ARCHITECTURE.md.
- **"Prototype" names dropped (2026-12-11)**: workflow `game.yml` (was
  prototype-gl3.yml), CI artifacts `neonarena-game-*`, packages
  `neonarena-<v>-linux-x86_64.tar.gz`, `NeonArena-<v>-x86_64.AppImage`,
  `neonarena-<v>-windows-setup.exe`; desktop file, icons and installer
  script `neon-arena.*`; installer and menu title "NeonArena"; startup
  banner `=== NEON ARENA ===`. Kept on purpose: the user options file
  `neon-prototype-options.cfg` (renaming it would reset everyone's
  options) and the installer's AppId (upgrades keep their folder).
- **CI and repo tidy-up (2026-12-11)**: the mod workflows run only when
  `mod/` changes (they ran their 13 test chunks on any change outside
  `game/`); the weekly test-full and engine-quake3e runs are manual now.
  The coop issue template made way for a bug template for the game.
  Ignore rules for the game moved into `game/.gitignore` (stale
  replay/build entries dropped). ROADMAP milestones ticked where the
  work was already done (menus, DE/EN, icon and desktop file); perk
  persistence marked as replaced by overclock unlocks.
- **Docs checked against the code (2026-12-11)**: README-quickstart said
  `--max-deaths` defaults to 3; it is 1. Documented the sim flags
  `--reaction`, `--kite-speed`, `--no-items`, `--playtest-ghost` and what
  `--realistic` sets, the scene flags for movers, liquids and the
  tutorial, the fixed extra keys (Q, 4, N; Q in pause back to the menu;
  0 resets the bindings) and one build dir name across the docs. Links,
  file names, env vars and the Ghost kit table matched.
- **Shop visits logged (2026-12-11)**: each wave-clear shop visit appends
  a `ShopStats:` line to neon-wave-stats.log (src/sim/shop_stats.h): wave,
  loadout, points before and after, seconds open, the two overclock
  offers and what was bought (`oc:` for overclocks); also for the
  `--upgrades` scene. tools/wave_stats.py summarizes them (offers seen,
  overclocks and base upgrades bought, visits with points left, average
  time). Checked by driving the shop with xdotool under Xvfb: base and
  overclock purchases are logged. Found on the way: the shop closes
  itself after 3 s (`nextWaveDelay`), so every visit reads `time=3.0`
  unless TAB comes first. Tests: test_wave_stats (Shop Stats).
- **Shop waits for TAB (2026-12-11)**: the wave-clear shop closed itself
  after 3 s (`nextWaveDelay`) and started the next wave; with six rows
  of buffs and drawbacks to read, no overclock was ever bought. While
  the shop is open with points left, the break now holds
  (`advanceWaveBreak`, wave_config.h) until TAB / pad START; after the
  last point is spent the usual 3 s run. Checked in the game (xdotool
  under Xvfb): open 8.5 s until TAB with points left; 3 points spent in
  under a second, next wave 3 s later. The sim does not model the break,
  so its numbers are unchanged. Tests: test_wave_config (wave break).
- **Dead waves.json globals removed (2026-12-11)**: `bossEvery`,
  `difficultyCurve` and `speedPenalty` were read and written by the
  WaveEditor (game and neon-tools) but nothing used them: boss waves
  stay every 5th, and the speed penalty was for the removed coop. Gone
  from both; old files that carry them still load (unknown keys are
  skipped). Tests: test_wave_editor (old globals).
- **FPS cap option (2026-12-11)**: pacing followed the monitor only
  (60 or 200 Hz), so the game ran differently from one screen to the
  next. Options row FPS CAP: AUTO (as before) / 60 / 120 / 144 / 240,
  saved as `fps_cap`. A cap below the monitor rate paces by timer with
  VSync off (with VSync on, 60 on a 200 Hz panel would judder); AUTO and
  caps at or above it keep VSync. The rows of the options panel moved
  closer together to fit it. Checked under Xvfb: the row is drawn, LEFT /
  RIGHT step and save it. Xvfb reports 60 Hz, so the timer path is
  covered by the tests only. Tests: test_frame_pacing.
- **Music synth rebuilt (2026-12-11)**: the music was one 8-note loop
  per scene (bass, square arp, a sine "kick"), mono, reset its oscillator
  phase on every beat (a click per beat) and sat around -35 dBFS, barely
  audible. Now a 16-step sequencer with a 4-bar chord progression per
  scene (menu Am-F-C-G 96 BPM, game Dm-Bb-F-C 124, boss Cm-Ab-Fm-G 140,
  game over Am-F-Dm-E 72), drums (pitch-swept kick, snare, closed and
  open hats, a snare fill closing each phrase), a detuned-saw bass through
  a resonant filter with envelope, a pulse arp with a ping-pong delay, a
  stereo pad, kick sidechain on bass and pad, band-limited oscillators.
  Intensity brings hats and arp in and opens the filters; scene changes
  fade out and back in instead of cutting. Level: gameplay about
  -17 dBFS RMS at full music volume, under the effects. Same API, no
  audio files. Tests: test_music (scenes, stereo, no clipping,
  deterministic, scene fade).
- **Sound effects rebuilt (2026-12-11)**: every effect was one sine
  sweep (with a little noise for some), all weapons shared one shot
  sound, and moving or taking damage made no sound at all. Effects are now
  layered (transient, tonal body, noise or ring tail) in
  `audio/sfx_synth.cpp`: rail, sniper, plasma and lightning each have
  their own shot; explosion, hit, kill, power-up, boss alarm, wave clear,
  game over, menu, upgrade and achievement are redone. New: footsteps,
  jump and landing (`audio/movement_sounds.h`), a hurt sound when the
  player takes damage (at most every 0.15 s), and a heartbeat below 30 %
  health that quickens towards death. The lightning gun no longer plays
  an explosion with every shot. Still no audio files. Tests:
  test_sfx_synth.
- **Real runs read, easy Arena kept (2026-12-11)**: the player's
  session with the new shop reached wave 38 in the flat Arena, most
  waves cleared in 5-35 s. The player finds it almost too easy and likes
  it that way: the default difficulty stays, harder play becomes an
  opt-in option. The shop fix (waits for TAB) works: 26 overclocks
  bought, where earlier runs bought none. New finding: upgrade points
  pile up with nothing left to buy (40 of 44 visits left points, 362
  unspent at wave 37). Map runs are far harder (deaths in waves 1-5).
- **Difficulty option (2026-12-11)**: the player likes the flat Arena
  easy, so the default stays exactly as it played; harder play is opt-in.
  Options row DIFFICULTY: EASY (default, every factor 1) / NORMAL / HARD
  (`gameplay/difficulty.h`): bot health x1.35 / x1.8, damage bots deal
  x1.3 / x1.6, bots per wave x1.2 / x1.4 (also past the 15-bot cap; boss
  minions too). Saved as `difficulty`; WaveStats lines carry
  `difficulty=` when not easy, and `tools/wave_stats.py --difficulty`
  filters by it. The sim always runs at EASY. Options panel: rows
  tighter again; German labels shortened (EMPFINDLICHK., Y UMKEHREN,
  STUFE) after values ran past the panel, Y invert now shows AN/AUS, and
  the typo EMPINDLICHKEIT is gone. Checked under Xvfb: row drawn in EN
  and DE, arrow keys step and save it, wave 1 spawns 2 bots at EASY and
  3 at HARD. Tests: test_difficulty, test_wave_stats (difficulty).
- **Shop point sinks (2026-12-11)**: once the base upgrades are maxed
  nothing was left to buy, and points piled up (40 of 44 visits left
  points, 362 unspent at wave 37). Two shop rows that stay useful all
  run, 1 point each (`ui/shop_rows.h`): FULL HEAL (only when not at full
  health) and NEW OFFERS (rolls two new overclock offers; only when more
  than two overclocks qualify). Unusable rows are dimmed and show `--`.
  Shop navigation now skips missing offers and wraps through the new
  rows; base rows and the overclock block moved closer to fit them.
  `ShopStats` logs them as `heal` / `reroll`, and `tools/wave_stats.py`
  counts them. The sim does not buy them. Checked under Xvfb: rows
  drawn, NEW OFFERS bought by keyboard (`bought=reroll`, 3 -> 2 points).
  Tests: test_shop_rows.
- **Correction: the maps are not harder (2026-12-11)**: the entry
  "Real runs read" above said map runs are far harder (deaths in waves
  1-5). Those deaths all come from runs before the melee fix (lines
  without `dmg_melee`), which are not usable for balancing. The map runs
  since the fix took 2-28 damage a wave and ended by quitting, not dying.
  ROADMAP item 1 corrected; item 4 now points at the shop point sinks.
- **Juggernaut boss (2026-12-11)**: boss waves now take turns between boss
  kinds (`bossKindForWave` in `ai/juggernaut.h`): wave 5, 15, ... keep the
  Warden (the old four-phase shooter), wave 10, 20, ... bring the
  Juggernaut. It does not shoot: it walks at the player, stops and winds
  up for 1.2 s (glows, a red lane on the ground shows where it will go,
  an engine sound revs up), charges at 26 units/s for up to 32 units and
  then stands stunned for 2.8 s (cyan ring over its head, a slam sound),
  taking double damage. The aim locks 0.45 s before the charge, so a
  side-step dodges it; a charge that connects deals 25 (scaled by the
  difficulty option), once. Walls and the arena edge end a charge early.
  The first charge waits 4 s, so it never comes while the wave banner
  is up; the banner names the boss ("JUGGERNAUT INCOMING!"). New sounds
  jugg_windup / jugg_slam. `--start-wave N` jumps a scripted `--arena`
  run to wave N. test_juggernaut (21 tests).
- **Hive boss (2026-12-11)**: the third boss kind; the rotation is now
  Warden (wave 5, 20, ...), Juggernaut (10, 25, ...), Hive (15, 30, ...),
  in `ai/boss_kind.h`. The Hive does not shoot: it keeps 16-28 units from
  the player and circles, and every 6 s (first after 3.5 s) it pulses for
  1 s (a green ring grows on the ground, a swelling buzz) and releases
  two drones: fast melee bots tinted green with 40 % health and half the
  melee damage, at most 4 alive (scaled by the difficulty option). When
  the Hive dies all its drones die with it, so the fight is about
  pushing through to it; it has 75 % of the boss health. As one of the
  last bots of a long wave it stops keeping its distance. test_hive
  (17 tests); the rotation tests moved with it.
- **Sim knows the new bosses; Hive softened (2026-12-11)**: `--playtest`
  now runs the Juggernaut and Hive state machines (juggernaut.h,
  hive.h) on its boss waves: charge hits and stun double damage, Hive
  orbit, drones and their death with the Hive. It showed the Hive too
  hard: the realistic player locks onto the Hive, which kept 16-28 units
  away (hard to hit), while up to 4 drones kept hitting (wave 15 over 8
  seeds: 385 damage and a death, the Warden 24). The Hive now keeps 10-16
  units, has 60 % of the boss health, at most 3 drones alive, 6 in all
  (`kBrood`; then it comes in), and each drone burns out after 10 s.
  Over 8 seeds, realistic profile, boss waves 15 / 30: 40 / 120 damage
  and no deaths (Warden: 24 / 711, 2 deaths); the Juggernaut waves 10 /
  25: 75 / 70 (Warden 0 / 359). All 30 waves: 85 deaths against 87
  (realistic), 0 damage against 100 (default). Savegame version 2 keeps
  which bots are Hive drones; version 1 files still load.
- **Shop: raise the stakes, drop an overclock (2026-12-12)**: a real run
  to wave 32 had every overclock and base upgrade by wave 9, after which
  NEW OFFERS had nothing to offer, and 278 points were left at the end.
  Two more point sinks: RAISE THE STAKES (`gameplay/stakes.h`) makes only
  the next wave harder, per level +25 % bot health, +20 % bot damage and
  +50 % score (kills and clear bonus; no upgrade points), up to 3 a wave;
  the first costs 2 points and each one in a run costs 1 more. DROP
  removes an overclock with all its levels, buff and drawback, for 3
  points (LEFT/RIGHT or the d-pad picks which); it can be offered again
  later. That run ended on a missed rail shot (Feedback Loop at level 3,
  15 HP a miss). Nothing changes for a player who buys neither. The shop
  rows now sit on screen in the order the selection moves. Stakes are
  saved, shown next to the wave number and logged as `stakes=` in
  WaveStats, `stakes` / `drop:NAME` in ShopStats. The sim buys neither.
  Tests: test_shop_rows, test_wave_stats; checked under Xvfb by keyboard
  (the d-pad path is untested).
- **Fix: a second run kept the first one's upgrades (2026-12-12)**: max
  health, move speed, plasma rate, lightning chains and shield cooldown
  were never reset, so a run started after another in the same session
  (retry or menu) kept what upgrades and overclocks had made of them.
  `resetUpgrades` now resets all five. Logged runs that followed another
  in one session may have been played with those values.
- **Version 0.2 (2026-12-12)**: release `proto-v0.2`. Since `proto-v0.1`:
  two new bosses, the difficulty option, the rebuilt music and sound
  effects, the FPS cap and the four shop point sinks (entries above).
  First release with an AppImage and a Windows installer, both from CI.
- **Fix: the boss warning was cut off (2026-12-12)**: "!!! BOSS !!!" sat
  half above the top edge of the screen in every boss wave.
- **Fix: bot models put together properly (2026-12-12)**: found on the
  Juggernaut, whose torso floated above its legs; all bots were affected.
  `render/md3.cpp` drew legs, torso and head at the same point, so heads
  sat inside the torso; they now hang on tag_torso / tag_head per frame.
  The LEGS_ ranges of animation.cfg count the torso-only frames, which
  was never taken off (Quake 3 does), so the legs played other moves
  than walking. Gargoyle's file has notes behind the animation names, so
  no name matched and its legs showed the end of a death animation.
  Weapons hung a quarter turn off in the hands. Muzzle flashes were
  opaque white squares (OA draws them with shaders, not images); they
  are now an additive round glow. Hit tests did not change: they already
  assumed the full height with the head on. Tests: test_md3.
- **Low Gravity works (2026-12-12)**: the modifier is back in the random
  pool, first in wave 6 (modifiers follow a fixed wave pattern). Player
  gravity is halved: a jump peaks at 2.75 units instead of 1.34 and lasts
  1.5 s instead of 0.7 (measured in the game). More than 2 units above a
  bot's ground, in the air, melee cannot reach the player; shots still
  can. Jump pads keep the gravity their flight was aimed with, and bots
  keep normal gravity, since their leaps are planned with it. With
  Double Points (AERIAL ASSAULT) gravity is 0.35, with Time Warp (DRIFT
  LOCK) 0.75. The pool has 12 entries now, so most waves from 5 on have
  other modifiers than before; its order keeps Frost off the boss waves
  up to 30. The sim does not model it. Tests: test_modifier.
- **Overclock drawbacks no longer kill; the shop shows real numbers
  (2026-12-12)**: two real runs in a row had ended on a missed shot with
  Feedback Loop. Feedback Loop, Backlash and Friendly Fire now leave
  1 HP. The shop lines of an overclock give the totals at the level a
  purchase leads to ("A MISS COSTS 15 HP" for level 3; it always said 5),
  for the buff as well (gameplay/overclock_text.h), and FULL HEAL shows
  the health, e.g. "(45/90)". Tests: test_overclock.
- **Mirror works (2026-12-12)**: a bot whose hit gets through loses a
  third of its full health, with an arc, sparks and a damage number; with
  Swarm (HIVE MIRROR) half, a boss a thirtieth. Planned was a third of
  the damage dealt, but that is 3-5 points of well over a hundred. Hits
  stopped by a shield or Phase Shift do not reflect. Mirror is in the
  random pool, first in wave 7. The pool has 13 entries in a new order,
  and the second slot steps by 11 (13 would have given every wave the
  same second modifier), so waves from 7 on have other modifiers again.
  The sim does not model it. Tests: test_modifier.
- **Chaos works (2026-12-13)**: every drone of the wave has its own
  temper: a third dull (60 % health, 70 % speed, 1.6 times
  the pause between attacks), a third wild (140 %, 135 %, 0.7 times),
  the rest normal.
  They are dealt from a shuffled hand, so a wave is never all wild and
  its total health and attack rate stay the same within 5 %. Wild drones
  are red with a pulsing ring on the ground, dull ones blue; a stealth
  drone shows nothing until scanned. Bosses, split drones and the Hive's
  drones are not affected; a loaded savegame keeps health and speed, not
  the look and attack rate. Chaos is in the random pool, first in wave 8
  (with Regen). The pool has 14 entries in a new order and new steps
  (11 and 13, checked at compile time to reach every entry), so waves
  from 8 on have other modifiers again. The sim does not model it.
  Tests: test_modifier.
- **Wave announcement (2026-12-13)**: from wave 8 on the first modifier's
  name was drawn under the line with both names, which made it
  unreadable.
- **Mimic works (2026-12-14)**: the drones of the wave copy one base
  upgrade the player has bought (damage, range, health or speed), and the
  announcement names it ("MIMIC: HEALTH + SHIELD"). The copy is weak, 5 %
  per level bought and at most 20 %, speed half of that. Bosses, split
  drones and the Hive's drones do not copy; with Glass, health is not
  picked; without any upgrade the wave gets another modifier. A loaded
  savegame keeps the copied health and speed, not damage and range. The
  sim has `--mimic KIND`, the strongest copy in every wave from 5 on.
  Mean max wave over 24 seeds, `--realistic`, flat Arena: 16.4 without,
  15.6 damage, 14.8 range, 15.3 health, 13.3 speed; Ghost 5.4 without,
  5.2-5.5 with. With speed at 20 % too, 8 seeds fell from 14.5 to 9.3,
  hence the half. In the game Mimic is in about one wave in seven.
  `--upgrade-levels N` starts a scripted run with upgrades. Tests:
  test_modifier.
- **Modifier rotation (2026-12-14)**: all 15 modifiers are in the pool,
  Mimic first in wave 9; 5 to 8 keep theirs, waves from 8 on have other
  pairs again. The rotation moves one entry further every 15 waves: with
  15 entries and a boss every 5 waves, boss waves would otherwise get the
  same few modifiers forever. All six synergies come up by wave 35.
- **Version 0.3 (2026-12-14)**: release `proto-v0.3`. Since `proto-v0.2`:
  the four missing wave modifiers (Low Gravity, Mirror, Chaos, Mimic),
  bot models assembled properly, overclock drawbacks that no longer kill
  and real numbers in the shop (entries above).
- **Low health warning in the shop, milder Feedback Loop (2026-12-16)**:
  a real Ghost run (v0.2, 2026-12-12) died 2.2 s into wave 6. It entered
  with 45 of 90 HP and 3 points unspent; 30 damage from shots and one
  miss at Feedback Loop level 3 (15 HP) were exactly those 45. At half
  health or less, with a point to spend, the shop now shows FULL HEAL in
  red and says so at the bottom. A miss costs 5 / 8 / 10 HP at level
  1 / 2 / 3 (was 5 / 10 / 15), for the railgun too; loaded savegames get
  the new values. Tests: test_overclock, test_shop_rows.
- **Weapon paths (2026-12-16)**: a new shop row offers one of two paths
  per run, three levels for 2, 4 and 6 points; taking one closes the
  other (gameplay/weapon_spec.h). Arena, railgun, after wave 9: *Pierce*
  (the shot also hits 1 / 2 / 4 bots behind the target) or *Arc* (jumps
  to 1 / 2 / 3 bots within 9 units for half the damage). Ghost, sniper,
  after wave 3, because Ghost runs are short: *Hunter* (reload 0.60 /
  0.45 / 0.30 s after a kill instead of 0.80, 1.2 / 1.0 / 0.8 s after
  another hit instead of 1.5) or *Saboteur* (a kill stuns the drones
  within 10 units for 1 / 1.5 / 2 s, no bosses). Saved with the run,
  logged as `spec:NAME` in the ShopStats line. The sim takes
  `--spec 1|2`; without it its numbers are unchanged. Mean max wave over
  24 seeds, none / path 1 / path 2: Arena `--realistic` 16.4 / 16.4 /
  16.9 (the sim rarely holds the railgun up close); Ghost `--realistic`
  5.4 / 5.2 / 6.1; Ghost at 80 % accuracy, kiting at 3 u/s, 14.5 / 13.8 /
  17.0 with 1 s reaction, 15.5 / 19.5 / 17.1 with 0.5 s: Hunter pays off
  for quick aim. Scripted runs: `--spec PATH,LEVEL`, and `--start-wave`
  now works with `--ghost`. Tests: test_weapon_spec, test_shop_rows.
- **A hit returns the last miss, TAB stops at FULL HEAL (2026-12-16)**:
  in a real Ghost run to wave 8, 156 of the 241 damage in waves 6-8 came
  from Feedback Loop (17 hits in 34 shots), and the run ended after a
  shop visit left with 45 of 90 HP and 3 points unspent. Now the next
  railgun or sniper hit gives back the HP the last miss took (not past
  max health, not a whole row of misses). At half health or less with a
  point to spend, the first TAB (START on the pad) in the shop moves to
  FULL HEAL and says so; the next one starts the wave. The sim does not
  buy overclocks. Tests: test_overclock, test_shop_rows.
- **Daily challenge (2026-12-16)**: a main menu page starts a run that is
  set up the same for every try of a day: rule, wave modifiers, cover
  layout, the draws of Chaos and Mimic, and the overclock offers (as long
  as the same ones can be offered). Seven rules take turns, at least six
  days apart: Sharpshooter (Ghost, 3 points), Made of Glass (half health,
  double score), Double Trouble (two modifiers from wave 3), Rail Only,
  Moon Walk (Ghost, Low Gravity in every wave), Hard Day (HARD, score
  x1.5), Rich Start (8 points). Always the flat arena, at the rule's
  difficulty, not the option's. The best score, its waves and the number
  of tries per day go to daily.dat (60 days); the page shows the last
  six. A daily run leaves the savegame and the high score alone and
  cannot be saved: quitting ends the try. Achievements count. Logged as
  `daily=RULE`. Bot aim, first shots and drops stay random. Tests:
  test_daily, test_modifier.
- **Bots that hang on maps (2026-12-16)**: measured on all 85 OA maps, 15
  waves `--realistic`, Arena and Ghost, seeds 0-2 (510 runs): 257 wave
  timeouts on 36 maps. Two causes, fixed and measured one after the other:
  - The sim's player (sim only): it backed away from the nearest bot
    within 25 units in x/z even when that bot was a floor above or below
    and out of sight, and never went looking (delta, oa_dm7, suspended).
    After 5 s with nobody in sight it now searches. 257 -> 149, 36 -> 21
    maps. So part of the earlier "stuck bots" were the sim's player; map
    numbers from before do not compare with new ones.
  - `MapArena::marooned` (game and sim): a bot that stays within 3 units
    for 12 s while its goal is elsewhere and out of sight is put back in
    at a far spawn, like one that fell out: wedged in a nook beside a pad
    (pul1duel-oa), tossed up and down by a pad under a ledge
    (czest1tourney; every landing reset the old stuck clock), on a floor
    with no way to the player. In the game never while the player sees
    it. 149 -> 24, 13 maps; summed clean waves 5175 -> 5469; oa_dm2 41
    -> 25 -> 0. The spots themselves are still there, the bots just get
    out of them.
  - Left: oa_ctf4ish 4, czest2ctf, ps9ctf and ctf_gate1 3 each, nine
    maps with 1-2. Flat arena sims unchanged (six runs, same output).
    Checked in the real game: bots cut off above the player on delta come
    back in after 12 s; no false alarm on six maps with the player at the
    spawn. Tests: test_map_arena (marooned_*).
- **Recommended maps and the map of the day (2026-12-16)**: the MAP page
  now starts with ten of the 85 maps, marked EASY, MEDIUM or HARD; the
  rest follows below a line, in the old order (`world/map_picks.h`).
  Chosen from the sim: 22 maps without a wave timeout and without long
  waves in the 510 runs above, then 24 more runs each (12 seeds, Arena
  and Ghost); aggressor and oa_dm6 dropped out with a timeout there; of
  the rest, ten that look different. Level = mean waves reached, Arena
  plus Ghost (capped at 15 each): ps37ctf 25.3 ... oa_dm5 13.6. Sim
  numbers, not yet held against real runs.
  - Daily challenge: an eighth rule, Map of the Day, plays on one of
    them, the next one each round; on the flat arena when none is
    installed. The rotation is now simply one rule a day: each comes back
    after eight days, on the next weekday. The player's own map choice
    stays. Checked in the game: wrackdm17 and am_thornish as daily maps,
    game over and retry on the same map, a new Arena run on the chosen
    map afterwards, no OA data. Tests: test_map_picks, test_daily.
  - Docs: quickstart (daily challenge, shop, weapon paths, difficulty,
    new options), architecture notes and README brought up to date; the
    stealth bot's speed there was wrong (about 1.7x a flanker, not 1.4x).
- **Gamepad in the menus (2026-12-16)**: every page works on the pad: main
  menu, options, maps, achievements, help, daily challenge, pause and game
  over. A button is passed on as the key it stands for on that page
  (`input/pad_menu.h`); the left stick works as a d-pad, a held direction
  repeats in the map list. Game over takes START and Y, not A and B: those
  fire and jump, and would start the next run before the score is seen.
  START in a fight pauses (there was no way to), BACK pauses anywhere.
  Hints on screen follow the device used last.
  - Fixed: the game looked for a pad before SDL's gamepad part was running
    and never found one, so there was no rumble, the shop always showed
    the keyboard's hints, and stick events cut the event loop short. Now
    `GamepadInput` alone owns the pad. Its sticks go to rest when it is
    unplugged: a held one ran on.
  - Checked in the game with a virtual controller plugged in after the
    start (SDL virtual joystick): all of the pages above except help and
    achievements, walking, firing with rumble, unplugging with the stick
    held. Not checked: a real pad. Still keyboard only: specials, sprint,
    crouch, ADS, binding keys; the tutorial needs the specials. Tests:
    test_pad_menu.
- **Gamepad in a fight (2026-12-16)**: the pad had fire, jump and weapons
  only. New (`input/pad_combat.h`): RT fires (A still does), LT is the
  right mouse button (ADS for Ghost, the Lightning Gun's beam), X / Y / RB
  the Arena specials, X / Y / RB / LB Ghost's scanner, EMP, nuke and cloak,
  left stick pressed sprints until it is let go, right stick pressed
  toggles crouch. The boxes of the specials, the footer, the help page and
  the tutorial name the pad's buttons while the pad is in use.
  - Checked in the game with a virtual controller: every button above in
    both loadouts, and the tutorial from the first step to the end. Not
    checked: a real pad. Tests: test_pad_menu (fight), test_tutorial (the
    pad's texts name no mouse and no keys).
- **Version 0.4 (2026-12-16)**: everything since proto-v0.3: weapon paths,
  daily challenge, recommended maps, gamepad throughout, milder Feedback
  Loop, bots no longer hanging on maps. The Linux tarball was started
  with empty user data (menu, both loadouts, a map, map and daily page).
- **Hits you can feel (2026-12-16)**: every hurt flashed the same, every
  kill looked the same and a boss changed phase unseen. New
  (`gameplay/hit_feel.h`):
  - A hurt flashes red at the rim by its damage; from 12 damage on the
    view also rolls for a moment. It rolls about the line of sight only,
    so the crosshair stays on its target. The pad rumbles too.
  - Kills burst in the weapon's colour with a ring on the floor and a red
    hit marker, bigger for tanks and bosses. Hits that do not kill spark.
    Pierce and Arc draw thick beams. Nuclear Blast has a flash and a ring
    (it had no effect on screen).
  - The Warden announces phases 2 to 4 (feed, ring, sound).
  - EFFECTS option: FULL / REDUCED (no shake, flashes at a third, no
    colour fringes).
  - Fixed on the way: **particles were all dark red 8 px squares** (the
    line shader read their size as colour), now soft dots with colour,
    size and fade; live particles behind a gap in the pool vanished;
    bursts flew 8 times as far along z; flash and sparks froze behind the
    shop and the game over page, whose darkening never faded in; the
    Warden's phases ignored difficulty and modifiers in its health, so
    with more health it changed phase too late (easy is unchanged).
  - Checked on screenshots of each effect, full and reduced. Not judged:
    how strong it should be in real play. Tests: test_hit_feel,
    test_particle_ecs (gap, round burst).
- **Results after a run (2026-12-16)**: the game over page now tells how
  the run went (`gameplay/run_results.h`): time, hits per weapon in
  percent, what cost the most health, and the waves of the last ten runs
  as bars with your average and best. Compared are runs of the same kind
  only (loadout, flat or map, difficulty).
  - Runs are kept in `runs.dat` (the last 200). One counts when it is
    over: by death, or left for a new one; a run that can be continued
    does not count yet, its numbers travel in the savegame (older saves
    still load). Not counted: tutorial, daily challenge, `--start-wave`,
    runs left before clearing a wave. Runs from before today are not in
    the list.
  - Fixed: HIGH missed the bonus for clearing waves, was saved on death
    only, and went down to the old value when a savegame was continued.
  - Checked in the game: death, window closed and continued, a new run
    over a savegame, a map run left. Tests: test_run_results.
- **Color aid and a larger HUD (2026-12-16)**: two new options.
  - COLOR AID: OFF / RED / GREEN, for a red or green weakness. One last
    pass over the finished picture (`render/color_aid.h`) turns greens
    yellow and reds blue, in the world, the HUD and the menus. Distance
    of EASY and HARD on the map page as seen with a green weakness (CIE
    Lab): 22 without, 158 with it. No colour gets much darker. A blue
    weakness keeps the game's pairs apart as they are, so no setting.
    Based on simulated colour vision, not tried by anyone affected.
  - HUD SIZE: NORMAL / LARGE grows the corners of the play view by 30 %
    (`HudZoom`, ui/hud_space.h). Announcements, the tutorial panel and
    menus keep their size.
  - Fixed: damage boost and streak were drawn under the minimap; the kill
    feed and the energy bar of Ghost on top of each other.
  - Found, still open: damage numbers are drawn at the bot's world
    position as if it were a screen position, so they show up in odd
    places or not at all.
- **Version 0.5 (2026-12-16)**: everything since proto-v0.4: hits you can
  feel, particles in their real colours, results after a run, high score
  fixes, color aid, HUD size, reduced effects.
- **Damage numbers and German in the game (2026-12-16)**:
  - Every hit of the player shows what it took, over the bot
    (`gameplay/damage_numbers.h`). Fast hits on one bot add up, so the
    lightning beam is one counting number; kills are larger and red. Nukes
    show what the bot had left. Before, only kills and specials made a
    number, always "50" for a kill, drawn at the world position as if it
    were a screen position. All damage goes through `hurtBot`.
  - With LANGUAGE: DE the HUD, shop, announcements, modifiers, synergies,
    fusions, overclocks, kill feed and achievements are German. Names of
    weapons and bosses stay. REGEN is REGENERATION (the word is "rain").
  - Damage numbers are no longer saved; 0.5 savegames still load.
- **Fusions that do what they say, and all ten of them (2026-12-16)**:
  a real run to wave 24 met four of the ten fusions, four times BULLET
  HELL in a row, and OVERCHARGE changed nothing.
  - `fusionForWave` plans them: one from wave 9 on (14 is a breather),
    never twice in a row, all ten by wave 24, so the achievement Fusion
    Scholar can be earned.
  - New effects: PERMAFROST hits freeze a bot for 0.6 s (every 2.5 s);
    BLOOD MOON kills heal 8 HP; GLASS RAIN bots explode among each other;
    LEECH SWARM bots regain 20 % when they hit you; UNSTOPPABLE and
    OVERCHARGE bots heal 2 and 4 % a second; TIMESHIFT speeds up you and
    the bots, up to 1.5x after 17 s. BULLET HELL says damage, not fire rate.
  - Waves of splitting bots start with 3 bots (15 in the end; 15 would
    have become 75). BLOOD MOON and FROST FRENZY are milder.
  - Simulated deaths over waves 8-30 stay about the same (21 instead of
    22 per run, 12 seeds, --modifiers --realistic); waves 11-14 easier,
    17-24 harder. The sim has no freeze, explosion or speed-up.
  - Fixed: regeneration healed bots past their full health; a continued
    run lost the wave's fusion; a new run could keep the old one's.
- **Missions and a score bonus (2026-12-16)**: `gameplay/missions.h`.
  - From wave 2 on a run has one mission: a wave unhurt, a wave within 10
    seconds (Ghost 20), 10 lightning kills, 5 plasma kills, 5 kills while
    jumping, 4 kills in a second, 80 % hits, 5 Ghost kills from ambush.
    Only ones the loadout can do, never the same twice in a row; after
    five waves another one comes.
  - Done, it pays 10 % more score for the rest of the run. The shop shows
    it above the panel, the HUD in one line, the score its "+20%".
  - Shop row SCORE BONUS +10%: the same for 5, 10, 15, ... points. A real
    run had 30 to 69 points left from wave 16 on. Nothing here makes the
    player stronger.
  - Saved with the run; savegames of 0.5 still load. In a daily run the
    draw is fixed by day and wave.
- **Files by subject (2026-12-16)**: `game.cpp` (2055 lines) is now six
  files `core/game*.cpp`, the shop left `hud.cpp` for `ui/shop.cpp`.
  Functions moved unchanged. Fixed: the longest mission ran over its
  strip in the shop.
- **Pad buttons can be rebound (2026-12-16)**: options, KEY BINDINGS has a
  second list GAMEPAD with 12 actions, the triggers and paddles count as
  buttons. A taken button trades places, so no action is ever without one.
  Saved as `pad_*` in the options file; HUD, help and tutorial name the
  buttons as bound. Rules and tests: `input/pad_combat.h`, test_pad_menu.
  - BACK leaves the game-over panel too; Y no longer does once it is bound
    to firing or jumping.
  - Fixed: German title of the page ran over its frame; the help page's
    title was English.
- **Menu pages and continuing a run (2026-12-16)**:
  - Fixed: behind the open options, achievements, help and daily pages the
    game ran on. After 3 s wave 1 started unseen, after about 20 s its bots
    had killed the player, and that game over deleted the savegame. In all
    releases up to 0.5. `tests/visual_check.py` leaves the pages open now.
  - CONTINUE starts from a clean slate and brings back the wave's
    modifiers, the shop with its offers (the break ran out without one),
    what a mission and the achievements count, and the bots' tempers and
    copied upgrades. A tutorial left through the pause menu no longer
    stays on. The mouse sensitivity stays as set now, not as saved.
    Savegames of 0.5 still load.
  - Fixed: the daily page never ended its frame for the profiler, which
    then reported more work per frame than the frame was long.
  - Fixed: the longest overclock drawback ran over the shop's frame.
- **Version 0.6 (2026-12-16)**: everything since proto-v0.5: damage
  numbers, German in the game, ten working fusions, missions and the score
  bonus, pad buttons of your choice, and fixes for lost savegames.
- **Automatic player (2026-12-16)**: `--autoplay N` plays the real game
  (not the `--playtest` sim) with keys, mouse, shop and specials like a
  player, hidden and silent, about 500 times as fast as real time;
  the same seed plays the same run. `--skill 0.2` with lightning is close
  to the user's real waves (time per wave; damage somewhat lower); for Ghost there
  are too few real waves to say. CI plays 15 runs of 30 waves
  (`tests/autoplay_check.sh`). Flat arena only, maps come later.
  What 420 runs found:
  - Fixed: bots stuck on cover. The path grid of the flat arena knows no
    cover blocks, so a bot that met one head-on stood there for good, also
    as the last of its wave. Bots now walk around blocks
    (`ai/steer_around.h`). Runs with a wave that did not end: 22 of 420
    before this and the next fix (and a better search by the automatic
    player), 2 after, both plasma against regenerating bots.
  - Fixed: the last bots of a wave come for the player also when they
    "attack" from out of their reach; careful melee bots stood still.
  - Fixed: a new run started with what the one before had left: combo
    multiplier, shield, damage boost, pickups on the floor, special cooldowns.
  - Fixed: "Speedrunner" (wave 20 in under 5 minutes) counted menus and
    earlier runs since the game was started; now the time spent fighting.
  - Measured, not changed: waves 21 and 26 cost three times the damage of
    their neighbours when Swarm doubles the bots to 30 in a shrinking
    arena. Two real runs with 30 bots in wave 21 say the same (51 and 75
    damage).
- **Waves 21 and 26 softened (2026-12-16)**: Swarm brings half as many more
  drones instead of twice as many when the arena shrinks (22 instead of 30;
  maps have no walls to move and keep 30). Automatic player, damage per
  wave before and after: lightning 39 to 29 (wave 21) and 45 to 34 (wave
  26), mixed weapons 24 to 12 and 26 to 17, Ghost 92 to 74 and 123 to 98.
  With lightning both still cost about twice as much as their neighbours.
- **Version 0.6.1 (2026-12-16)**: the fixes since proto-v0.6: bots no
  longer stuck on cover, the last bots come, a new run starts clean,
  Speedrunner counts fighting time, waves 21 and 26 softened.
- **Saving on maps (2026-12-16)**: a run on an OpenArena map is saved and
  continued like one in the flat arena: position, bots with their floor,
  armor, pickups and when they come back. Continue names the map and loads
  it, whatever map is chosen in the menu; when the map is missing the
  savegame stays and the menu says so. Doors, lifts and trains start at
  rest; who would stand in one comes in at a spawn point. Flat-arena saves
  keep their format (2), map saves are version 3, which 0.6 refuses.
- **Weapon paths for lightning (2026-12-16)**: the shop's path row offers
  four paths in Arena, still one per run: railgun Pierce and Arc, and new
  LG FORK (the beam jumps on from the first bot to 1 / 2 / 3 more within 9
  units, half damage) and LG FOCUS (the beam stays on its bot and grows
  within a second to +40 / +70 / +100 % damage, whiter and thicker as it
  does). With the lightning gun in hand the row starts at its paths.
  Automatic player, 100 runs each to wave 30: balance as before (deaths
  none 1, Pierce 2, Fork 1, Focus 0; time 28080 / 28363 / 27619 / 27372 s).
  `--autoplay --spec N` buys a path, -1 none.
- **Version 0.7 (2026-12-17)**: everything since proto-v0.6.1: runs on
  OpenArena maps are saved and continued, and the lightning gun has two
  weapon paths, LG Fork and LG Focus.
- **Pause menu visible in the shop (2026-12-17)**: ESC in the wave-clear shop paused the game, but the shop was drawn before the pause check, so the pause menu (Q = main menu) never showed and a second ESC silently unpaused. The only way out of the game from the shop was Alt+F4. `game_render.cpp` now draws the pause menu first; ESC from the pause returns to the unchanged shop.
- **Umlauts in both fonts (2026-12-17)**: German texts now show Ä Ö Ü
  instead of AE/OE/UE (ZURÜCK, MENÜ, EINSATZ ERHÖHEN, ...; 70 strings).
  `ui/glyph_text.h` turns UTF-8 into glyph codes for the Orbitron menu
  atlas (three glyphs appended, ASCII cells unchanged) and the 5x7 HUD
  font (three new glyphs); ß becomes SS, any other non-ASCII character one
  space. The HUD font now steps by glyph, not byte, so a two-byte umlaut
  takes one cell. `tools/generate_menu_font.py` writes the metrics to
  `src/ui/` again (it had pointed at a stale `src/` path). Tests: new
  `glyph_text`; the "ASCII upper" checks in death_cause, tutorial and
  map_items now ask `isDrawableUpper`. Visual check has three German
  scenes (menu_de, options_de, upgrades_de).
- **"Upgrades", not "shop" (2026-12-17)**: the one player-facing "shop"
  (daily rule RICH START) now reads "8 EXTRA POINTS FOR THE FIRST
  UPGRADES" / "8 EXTRA-PUNKTE FÜR DIE ERSTEN UPGRADES", like the screen's
  title UPGRADES. Code and logs keep the name shop.
- **Weapon paths for plasma (2026-12-17)**: the shop's path row offers six
  paths in Arena now (still one per run); with the plasma rifle in hand it
  starts at its two. PL SEEKER: a bolt turns towards the nearest bot ahead
  of it (within 25 units, about 45 degrees off course) by 86 / 143 / 200
  degrees a second. PL BLAST: where a bolt lands (bot, wall or cover) bots
  within 4 units take 30 / 45 / 60 % of its damage, not through cover. Both
  work on the bolt as it is, so savegames keep their layout.
  Automatic player, plasma style, 100 runs each to wave 30 (deaths;
  skill 0.35 in brackets): none 24 (35), Seeker 20 (36), Blast 6 (15).
  Seeker lifts that player's hit rate from 92 to 96 % (far: 79 to 93 %),
  but it already aims almost perfectly; real runs show what it does for a
  person. `--playtest` still models the rail paths only.
- **"Hanging bots" were mostly the sim's player (2026-12-17)**: the 13
  wave timeouts on the four worst maps (15 waves `--realistic`, Arena and
  Ghost, seeds 0-2), traced one by one. Three causes, all in the sim's
  player, none in the bots:
  - Shot range: it fired the railgun and plasma only within 50 units, a
    shot in the game flies 100 (`Projectile::SPEED * LIFE`, now
    `ArenaWeapons::SHOT_RANGE`, tied by a static_assert). On oa_ctf4ish
    the last bots stood in plain sight 50-65 units off, on a ledge they
    cannot leave; the player neither shot nor went looking (it only
    searches with nobody in sight). 4 -> 0.
  - Health items off the graph: under half health it walked to the
    nearest health item even when the graph leads nowhere near it
    (ctf_gate1: one beside a one-way ledge), and stood there until the
    wave timed out while the bots below kept being put back by
    `marooned`. An item it cannot reach is now left for the run
    (`MapItems::nearestIf`). 3 -> 0.
  - Aim memory: with `--reaction 2` every moment a bot dropped out of
    sight (door frame, stair edge) cost the full reaction again; on
    ps9ctf 67 new aims in one wave, 2.6 s of 47 s aimed. The last target
    stays aimed at for 1 s out of sight.
  Four worst maps: 13 -> 7. Same setup on all maps, stopped after 144
  runs on 49 maps (both builds): 10 -> 7, runs with a timeout 7 -> 5.
  Runs are chaotic, so some maps lost theirs and others got one; every
  one left is Ghost, Arena has none. The `--realistic` fit (2026-12-10)
  predates the aim memory; the player gets a little stronger on maps.
- **Title card at start (2026-12-17)**: a plain start (no arguments, as
  the desktop entry and the AppImage launch it) opens on a 2.8 s title
  card before the menu: a dark band with neon edges opens over the menu's
  orbiting arena, NEON ARENA fades in, a line sweeps out under it, then
  WAVE SURVIVAL and the version (from `VERSION`, now compiled in as
  NEON_VERSION). The band folds shut into a line onto the menu (overlay
  quads have no alpha, so it opens and shuts instead of fading). Any key,
  click or pad button skips it and does nothing else (Enter does not also
  pick a menu item). Scripted runs never show it; `--splash` forces it.
  Timing in `ui/splash.h` (test_splash); visual check scene `splash`.
- **Ghost timeouts on maps traced (2026-12-17)**: the six Ghost wave
  timeouts left after the sim's player fixes (am_lavactfxl x2, islandctf
  x3, oa_bases5, oa_dm3) are no stuck bots: every bot had a path
  (`partial=0`). In each the player spent 40-74 of the 120 s walking to
  health items (under half health) and the last bot was mostly a tank
  that the sniper (11-43 shots a wave, about half hits) wears down slowly.
  ROADMAP item 3 now asks whether Ghost against tanks on maps is too long
  for a person, from real runs, not from the sim's health policy.
- **"Too far for the lightning" (2026-12-17)**: a real run on oa_reptctf11
  died in the wave-5 boss wave after 21.6 s: 67 of 70 damage from shots,
  57 lightning beams at mid range and none in reach (`lg_shots=7,57,0
  lg_hits=5,0,0`), 5 rail shots that all hit. The sim's player takes the
  railgun at range and loses 3 HP there on average (12 seeds, 0 deaths),
  so the boss is not the problem; nothing told the player the beam did
  not reach. Now a beam with no bot in reach while one is in the
  crosshair (within ~16 degrees, in sight, `Game::aimedBotDistance`)
  fizzles grey into sparks (at most every 0.25 s), and the HUD shows
  TOO FAR FOR THE LIGHTNING / ZU WEIT FÜR DEN BLITZ under the crosshair
  for 1.2 s. Boss and weapons unchanged. Tests: test_playtest
  (lightningTooFar); visual check scene `lightning_too_far`.
- **Easter egg (2026-12-17)**: in German, 1 in 50 lightning kills says
  SOLL DICH DER BLITZ BEIM SCHEISSEN TREFFEN in the kill feed instead of
  KILL (a quote from the player). `ui/blitz_egg.h`; tests in
  test_glyph_text.
- **Full health before boss waves (2026-12-18)**: a player died to the
  wave-5 boss twice in a row (oa_reptctf11, then the flat arena on the
  "rail only" daily: 12 of 14 rail shots hit, the Warden in phase 2 after
  9 s, 63 damage taken), both times going in at about half health: wave
  clears only top health up to 50 %. Now the clear before a boss wave
  (every 5th) refills health to full, in the game and in the sim
  (`ArenaWeapons::healthAfterWaveClear(..., bossNext)`,
  `isBossWaveNumber`). Bosses unchanged. Tests in test_playtest.
- **`--realistic` refit (2026-12-18)**: the preset (accuracy 60,
  reaction 2, kite speed 1) was fitted on 2026-12-10 to real runs from
  before the melee fix. Refit to the 135 waves logged since then
  (`dmg_melee` present), leaving out waves with a nuke or `stakes=` and
  daily runs. Aim measured with tools/wave_stats.py: near-band hit rate
  rail 72 % (46 shots), sniper 83 % (120), pooled 80 %. Reaction and kite
  speed from a grid (accuracy 60-95, reaction 0.5-3, kite 0-6; 8 seeds
  flat, 4 on maps; about 1700 sim runs) scored on mean wave time and
  damage per wave band (1-10, 11-20, 21+) and the death wave, against
  four real sets: flat Arena (5 runs, deaths in waves 6, 8, 13, 32, 38),
  flat Ghost (deaths 5, 6, 8), Ghost on oa_reptctf11 (waves 2-16, no
  death), Arena on am_thornish (waves 4-22, no death). New preset:
  **accuracy 80, reaction 1.25, kite speed 0**; summed error 14.5 ->
  7.0. Old -> new, sim mean wave time in waves 1-10 against real: flat
  Arena 13.8 -> 10.4 s (real 7.5), am_thornish 16.1 -> 7.4 s (10.5),
  oa_reptctf11 Ghost 32.3 -> 21.1 s (25.2). Median death wave, flat Arena
  15 -> 21 (real 13; two of the five runs got to 32 and 38); Ghost on
  oa_reptctf11 died in wave 11 and now
  dies in 11-12, while the real runs got to 16 (the long tank fights,
  ROADMAP item 3). No single setting fits every set: flat Arena wants no
  backing away, Ghost on the flat arena a slower reaction (3 s). Left
  over: the real player clears early waves faster and takes about 20
  damage a wave there where the sim takes about 0. They close in with the
  lightning gun; the three knobs cannot model that. Seen along the way:
  four of the five real flat Arena deaths came 0.5-2.3 s into a wave
  (45-60 shot damage at the 50 % health floor).
- **Waves no longer spawn against a near wall (2026-12-18)**: on the
  flat arena a wave appears on a 70-degree arc in front of the player at
  0.7 of the arena size (0.6 in boss waves), and points past the wall
  were clamped onto it. A player facing a near wall got the wave a few
  units in front. With a random place and view, 39 % of wave starts put
  about six of ten bots inside the shooters' 20 u, 15 % one closer than
  10 u (boss waves up to 42 %). In the real log, four of five flat Arena
  deaths came 0.5-2.3 s into a wave with 45-60 shot damage; the two
  under 1 s predate the first-attack delay (2026-12-11), the others
  (waves 8 and 38) fit this. Now the arc turns, the least it has to
  (10-degree steps, both sides), until every bot fits at full radius;
  where nothing does (a corner) it takes the turn with the farthest
  nearest bot (gameplay/spawn_arc.h, both spawn functions in
  wave_system.cpp). The arc stays in front whenever it fits, so most
  waves still appear in view. Maps keep their spawn points. Random starts
  with a bot inside 20 u: 7902 -> 0 of 20000; boss waves the same, the
  nearest bot always at 24 u. Automatic player, 40 runs of 30 waves each
  (skill 0.2), old -> new: damage taken 10.5 -> 9.5 a wave, shot damage
  5.0 -> 3.9, deaths 0 -> 1 (it seldom starts a wave facing a wall). Test:
  test_spawn_arc.
- **Map waves no longer spawn in view next to the player (2026-12-18)**:
  `MapArena::botSpawn` took the farther half of the map's deathmatch
  spawns by distance alone, so on maps whose spawns sit close together a
  wave could appear in plain sight a few units away. Measured with a
  probe over all 85 OA maps (player at the map's start and at every item,
  10-bot wave): 17 maps had places where a bot spawned within the
  shooters' 20 u in view, worst am_lavactf (44 % of places, three or more
  bots, some under 10 u; its 8 deathmatch spawns are all in the middle),
  ce1m7 27 %, oa_ctf4ish 17 %, oasago2 15 %. Now spawns within 20 u in
  sight of the player are left out while another is free; when none is,
  bots come from the nearest CTF team spawns out of view
  (team_CTF_red/blue spawn/player, now read from the BSP for bots only;
  the player still starts at a deathmatch spawn). Probe after: 6 maps,
  mean share of places 1.98 % -> 0.48 %, am_lavactf 44 % -> 15 %; the
  real-run maps ps37ctf, oa_reptctf11 and am_thornish have none left
  (so the early real deaths there were not spawns). Taking the farthest
  team spawns instead was tried and dropped: waves on am_lavactf,
  hydronex and oa_ctf4ish took 3-6 times as long and delta timed out
  in 45 more waves. Sim over all 85 maps, 15 waves, Arena and Ghost, 2
  seeds (`--accuracy 0.8 --reaction 1.25 --kite-speed 0`), old -> new:
  wave timeouts 18 -> 18 and 14 -> 14, mean wave 23.7 -> 23.8 s (Arena),
  26.3 -> 26.3 s (Ghost); am_lavactf waves 4-9 s -> 10-15 s (Ghost
  reaches wave 8 in both seeds, was 5 and 10). Its pick note "short
  waves" (world/map_picks.h) is from before. Tests: test_map_arena
  (all deathmatch spawns exposed, team fallback nearest first, free
  deathmatch spawns used as before).
- **Start health in the wave log (2026-12-18)**: WaveStats lines carry
  `hp_start=` and `hp_max=`, the health as the wave began (after the
  wave-clear heal). The deaths early in a wave could not be told apart
  from starting low; tools/wave_stats.py shows it as `[start 55/110 hp]`.
  Checked in the game (autoplay): 100/100, 150/150 after a health buy.
  Test: test_wave_stats.
- **Surge and Frost drones (2026-12-18)**: two of the audit's leftovers.
  Surge gave x3 points but no tougher drones, and Frost slowed the player
  but had no frosty drones; in the OA mod, Frost's drone block was empty
  too. Now (gameplay/mod_drones.h, applied in WaveSystem::spawnWave):
  Surge drones have 40 % more health, as much as a wild Chaos drone, and
  Frost drones move 20 % slower. The player is at 0.69 speed in a Frost
  wave, so slower drones keep it fair; the default game stays easy
  (ROADMAP item 1). Bosses and the Hive's drones keep their stats. Both
  get a look in the OA mod's tints: amber for Surge, icy blue-white for
  Frost, as a ground ring like Chaos's and a model tint (the tint alone
  hardly showed in the screenshots). A Chaos temper shows first; Surge
  wins over Frost. New scene option `--modifier N` (with `--start-wave 5`
  or later) forces a modifier on a scripted Arena run; visual check
  scenes arena_surge and arena_frost. Not in the sim, which has no model
  of these modifiers. Test: test_mod_drones.
- **Glitch meter removed (2026-12-18)**: the last audit leftover. The
  overclock manager filled it with each purchase and kept it in the
  savegame, but nothing read or showed it, and the OA mod has no design
  for it. Decided with the player: removed rather than given a new
  rule. The savegame keeps its slot (written as 0, read and dropped), so
  saves from before still load. Test: test_savegame (restore without it).
- **Recommended maps re-rated (2026-12-18)**: the levels on the MAP page
  came from sims with the old `--realistic` preset and the old map spawns.
  Same measurement again (15 waves, Arena and Ghost, 15 seeds each, mean
  waves reached capped at 15, added): every map moved up by 2-8 (the
  refit player is stronger), so the bounds moved with them, to the gaps
  in the new numbers: 27 and more easy, under 25 hard. EASY ps37ctf 28.7,
  am_thornish 27.9, hydronex 27.6, wrackdm17 27.0; MEDIUM oa_reptctf11
  26.4, oacmpdm2 26.3; HARD oa_dm1 24.1, oa_dm5 23.6, oa_dm7 23.4,
  am_lavactf 21.6. Changes: oa_dm7 MEDIUM -> HARD, the order inside the
  levels (easiest first), and am_lavactf loses its "short waves" note
  (its waves are no longer short since the spawn fix). Arena reaches
  13.7-15 everywhere, so Ghost decides the level. oa_dm5 had 3 wave
  timeouts in its 30 runs (none in the first pick). The map of the day
  follows the new order. Test: test_map_picks.
- **Pace rival (2026-12-18)**: Milestone 5's "rival ghost", which was
  fields only (Game::RivalGhost, now removed). The waves differ from run
  to run, so a replay of the old movement would not fit; the player
  chose a pace rival over a visible ghost. The best run of each kind
  (loadout, difficulty, map; most waves, then the higher score) keeps the
  run time and score at every wave it cleared (`rival.dat`,
  gameplay/rival.h). A later run of that kind shows a line under HIGH:
  `RIVAL: 10 WAVES, 11335` before the first clear, then `RIVAL W4
  -0:20 +200` (time and score against the rival at the last wave cleared;
  green when faster, red when slower), and `RIVAL BEATEN +2 WAVES` once
  it has cleared more waves, announced with the achievement sound. When
  such a run ends, it becomes the new rival. Tutorial, daily and
  `--start-wave` runs never count. The pace travels in the savegame's run
  numbers (RUN_MAGIC "RUN2"; a save from before loads without them, so
  that one run neither shows nor sets a rival). Checked in the game: three
  automatic runs of 6, 8 and 10 waves; each beat and replaced the one
  before. Test: test_rival.
- **Rival on the game over page (2026-12-18)**: under the run comparison a
  line tells how the run did against its pace rival:
  `YOUR FIRST RIVAL OF THIS KIND`, `RIVAL BEATEN: +4 WAVES` (green;
  `SAME WAVES, MORE POINTS` on a tie won by score) or
  `2 WAVES SHORT OF YOUR RIVAL` (red), in German too. It is worked out
  when the run ends, before the run replaces the rival
  (Rival::outcome). The bars of the last runs are a little lower (0.17 ->
  0.14) so the tallest bar's number keeps clear of the new line. Checked
  on screenshots, 8 and 14 waves against a 10-wave rival. Test:
  test_rival.
- **Fix: a run left from the menu sets its rival too (2026-12-18)**: the
  pace rival (PR #105) was recorded in `Game::endRun`, but a run quit to
  the menu keeps a savegame, and starting a new run from the menu ends
  that saved run through its own path (menu_system.cpp: `keepRun` with
  the run numbers read from the file), past endRun. That is how most runs
  end, and the player's first real session set no rival (an Arena run of
  6 waves, quit in wave 7). Both paths now call `Game::recordRival`; the
  menu takes the map from the savegame's head. Checked on a copy of the
  player's own savegame (a Ghost run of 2 waves): read with its pace, set
  as the rival.
- **Hints from the first real session (2026-12-18)**: two things the
  player's wave log showed.
  - Lightning out of reach: the crosshair turns grey while the lightning
    gun aims at a bot further off than its reach, before the first beam
    (the run fired 24-48 beams a wave at bots out of reach in waves 2-4;
    the old hint came only while firing). The hint while firing now also
    names the way out: `TOO FAR FOR THE LIGHTNING - 1: RAILGUN`.
  - Overclocks for an unused weapon: when a shop offer's weapon has not
    fired this run, the line under the shop says so, e.g.
    `ONLY FOR THE PLASMA RIFLE, NOT FIRED THIS RUN` (the run bought
    Plasma Overdrive three times and fired no plasma). Not for overclocks
    that are no weapon's. `OverclockRules::weaponOf` and
    `unusedWeaponText`, test_overclock.
  Checked on screenshots: the crosshair with a bot at 45 and 12 units, the
  shop in English and German.
- **Automatic player on maps (2026-12-18)**: `--autoplay N --arena-map
  NAME` plays the real game on an OpenArena map. Out of sight, on another
  floor, or under half health on the way to a health item, it walks the
  map's nav graph as the bots do (`MapNav::steer`). It flies the graph's
  leaps the way bots do, and goes on when it stalls a hair off a waypoint
  (keys move it 0.17 a frame; the graph waits for 0.08). It swims up
  unless the way goes down. `AutoRun:` lines carry `map=`;
  `NEON_AUTO_DEBUG=1` prints its path once a second.
  On ps37ctf, oa_reptctf11 and am_thornish, 30 of 30 runs (10 waves, 5
  lives) got through without a stop. On oa_dm7 the average wave went from
  1.9 to 8.6 over the work, but about half the runs still stop below tanks
  on the highest ledges.
- **Fix: leaps down across a gap (2026-12-18)**: the nav graph took a
  leap across a gap only when it landed less than 0.6 lower. On oa_dm7
  the water channel's only way out is such a leap: from the ledge its
  jump pad lifts to, 1.5 down across the channel onto the main floor. On
  the graph, 1304 of its 2297 nodes (the channel and all around it) led
  nowhere else; a bot down there waited to be put back at a spawn, and
  the automatic player stayed until the wave stopped. Leaps now land up
  to `kLeapMaxDrop` (3) lower when walking does not get there. From the
  channel the graph now reaches all 2249 nodes of the main part. The sim
  over all 85 maps (2 seeds, Arena and Ghost) is unchanged within its
  noise: timeouts 18 -> 19 (Arena), 14 -> 11 (Ghost), wave times 23.8 ->
  23.7 s and 26.3 -> 26.4 s. pul1duel-oa moves about between seeds either
  way (old 6-10 a run, new 1-13). Test: test_map_nav,
  `[Leap down across a gap]`.
- **Sound: music with sections, a melee warning, enemy shots, panning
  that follows the view (2026-12-18)**:
  - Music: each scene looped one 4-bar chord progression. Gameplay and
    boss now run a 32-bar arrangement: verse, verse, chorus, chorus,
    breakdown, verse, chorus, lift. Each of the three sections has its
    own progression; the menu has four. The breakdown drops kick, bass
    and snare, lifts the pad, and builds back with a snare roll. A new
    section opens with a crash, and the arp runs twice as fast in the
    chorus when the action is up. Game over is unchanged
    (`MusicGenerator::phraseAt`, `progression`; test_music).
  - Panning: positional sounds (hits and kills on bots, the nuke, the
    Juggernaut and Hive tells) panned by world x whatever the view. A
    kill ahead of a player facing east came from the right, and facing
    south left and right were swapped. They now pan along the view, and a
    sound behind is up to 20 % quieter (`AudioManager::computeSpatial`
    with the listener's yaw; test_audio).
  - Melee bot closing in out of view: a low snarl from its side, once per
    approach (inside 7 units, more than 60 degrees off the view, at most
    every 0.4 s). Not for unmarked stealth bots or Hive drones. Melee
    strikes have no wind-up, and in the last Ghost run most late damage
    was melee.
  - Enemy shots: shooter and detector bots fired without a sound. They
    now make a dull zap from where they stand, under the player's weapons.
- **Curves, map models and turning fans (2026-12-19)**: the BSP parser had
  Q3's surface types mixed up (2 is MST_PATCH, 3 MST_TRIANGLE_SOUP; it
  read 3 as the patch grid and 2 as an index list). So no curved surface
  and no compiled-in misc_model was ever drawn: 78 of the 113 OA maps
  have curves (arches, round pillars; oacmpdm1 732), 44 have such models.
  Patches are now tessellated as Q3's biquadratic Bezier pieces (8 x 8 a
  piece, every vertex attribute interpolated), soups drawn like planar
  faces. Collision is unchanged: curves are not solid (they were not
  before either). func_rotating (pxlfan, fan) now turns: "speed" degrees
  a second (100), about z (spawnflags 4: x, 8: y). Only the drawing
  turns; the solid part on both maps is the hub (an octagon on pxlfan, a
  96 u box on fan), so its brushes keep colliding as compiled, and its
  hub is now solid (it was not a mover before, so not solid at all). A
  body on the hub turns along, the player's view too. fan.bsp's fan is
  an MD3 ("model2"), never drawn before: brush entities with a model2
  MD3 now draw its frame 0 as part of their brush model
  (WorldBsp::appendModel2Meshes). Tests: test_world_bsp (patch
  tessellation and a point on the curve, soup drawn), test_map_movers
  (kind and axes, quarter turn, rider carried and turned, use() ignored).
- **Curved surfaces are solid (2026-12-20)**: Q3 patches with a solid or
  player clip shader now collide (shots, bodies, bots, the nav graph),
  also where no brush backs them; before they were only drawn. The parser
  keeps collision triangles per patch (`BspData::patchSolids`), tessellated
  by curvature like Q3's clip model: each direction gets as many parts per
  piece as its most bent row needs to stay within 2 units of the curve
  (at most 8), one count per patch so pieces meet without gaps. Each
  triangle becomes a thin convex brush (front and back 2 units apart, a
  side per edge, its bounds as axial bevels); 16 neighbouring ones share a
  group bound in the collision grid. 76 of the 113 maps in the pk3s have
  solid patches, am_thornish the most (13,408 triangles; 46,084 at the
  drawn level, which is why curvature decides). Long traces (more than 64
  grid cells) now walk the cells under the segment instead of testing
  every brush: same result as the full scan on 255,000 random traces over
  all maps, 2.5x faster. Map init (-O2): am_thornish 0.75 → 1.1 s,
  oacmpdm2 0.85 → 1.1 s, oa_dm5 and wrackdm17 unchanged within 0.1 s; nav
  graphs within 10 % of the node count. Sim (`--playtest 15 --realistic`,
  8 seeds on am_thornish, wrackdm17, oa_dm5, oacmpdm2): 4 deaths against 5
  on main, damage taken alike, no timeouts; `--autoplay 3` reaches wave 30
  on am_thornish and oacmpdm2 with nobody stuck. Tests: test_world_bsp
  (collision triangles per direction, every point on the curve),
  test_map_arena (shots stop at a curve from both sides and pass its
  edge, bodies settle on it, player clip and brush model curves).
- **Version 0.8 (2026-12-20)**: everything since proto-v0.7: plasma weapon
  paths, a pace rival, full health before boss waves, waves that no longer
  spawn against a wall or in view, Surge and Frost drones, music with
  sections and new sounds, a title card, umlauts, and on maps curved
  surfaces that are drawn and solid, map models and turning fans.
- **Railgun zoom in Arena (2026-12-20)**: the right mouse button (the
  pad's ALT) did nothing in Arena unless the lightning gun was in hand;
  the player expected a zoom there. Now it brings up the scope while the
  railgun is in hand, as Ghost's sniper does (same FOV, small crosshair,
  no viewmodel, `RAILGUN [ZOOM]`, ADS MODE hold or toggle); with the
  lightning gun it still fires the beam, with plasma it stays free. The
  scope is drawing only, as in Ghost, so balance and the sim are
  unchanged. `Game::zoomed()` is the one check; switching off the railgun
  drops the scope. HUD hint and help page name it. Checked in the game
  (Xvfb, right button held): narrower view, viewmodel hidden.
- **Dead code removed (2026-12-23)**: 56 constants in core/config.h that
  nothing read (some repeated numbers from arena_weapons.h, with no effect
  when changed), ten functions without a caller (two old particle paths in
  the renderer, five in the audio manager, `Game::botHitScale`,
  `clearNewlyUnlocked`, the game's `escapeString`) and tools/src/common.h.
  Found with the linker's `--print-gc-sections`; functions only tests use
  stayed. Same seeds give the same `--autoplay` waves as before.
- **ROADMAP trimmed (2026-12-23)**: finished milestones 4-6 and settled
  items removed; decisions kept in their own list. Closed by the real-run
  log: point sinks get used (heal 22, RAISE THE STAKES 10, new offers 3
  times) and Ghost waves on maps end in 24 s (median of 35 cleared, the
  longest 55 s), so tanks do not drag them out. New: most lightning beams
  on maps find no bot in reach (item 2).
- **Lightning gun reaches further on maps (2026-12-23)**: +5 on OpenArena
  maps (15 to 20 at level 1, `ArenaWeapons::LIGHTNING_MAP_REACH`), the flat
  arena is unchanged. In real runs 63-84 % of the beams on maps found no
  bot in reach (flat arena 44 %). `Game::lightningReach()` adds it when
  read, so savegames keep their format and old ones get it too; the sim
  uses the same number. Automatic player (`--autoplay 2 --waves 12
  --skill 0.2`, 15 seeds), damage per wave before and after: hydronex 8.8
  / 4.4, am_thornish 11.0 / 8.1, ps37ctf 8.8 / 6.4, oa_reptctf11 14.6 /
  12.6. +3 and +8 were tried too; +8 was not better across the board. The
  automatic player holds its fire out of reach, so it does not show how
  many wasted beams this saves a person. Tests: test_playtest (reach and
  weapon choice on maps).
- **Stuck at the surface of a pool (2026-12-23)**: with the jump key held a
  body just above its float height (feet 25-36 units under the surface) was
  pushed up instead of down onto it. It bobbed there for good, never
  floated, and only a floating body climbs out over the edge, so holding
  the key kept a player in the pool. Now it sinks onto the float height
  (`MapCollision::move`). Found with the automatic player, which hung in
  ps37ctf's pools below bots a floor up: 10 of 30 seeds before, 1 after
  (that one on a ledge); oa_dm7 6 of 6 before, 2 after. Damage per wave on
  the other maps as before; oa_dm2 still ends stuck in most runs, with and
  without this. Test: test_map_nav (settles down to the float height).
- **Lifts kept up by who waits below (2026-12-23)**: a lift turns back at a
  body under it, and bots waiting for one walked into its open shaft, so it
  never came down and they never came up (oa_dm2). `MapArena::liftClear`
  leads them out of the shaft and has them wait beside it until it is down;
  bots, the sim and the automatic player use it. The automatic player also
  gets up at a spawn after dying in lava or slime (`--lives`): it used to
  get up in the pool and die there for each of its lives. 16 seeds, 32
  runs on oa_dm2: 14 stuck and 13 dead for good before, 8 and 0 after;
  oa_dm7 2 stuck of 12 before, none after; am_thornish, hydronex,
  oa_reptctf11, ps37ctf and the flat arena play the same waves as before.
  Tests: test_map_movers (lift_clear_*).
- **Nuke over the music, bot shots, shop log (2026-12-23, after 0.8.1)**:
  the music drops to a quarter for half a second when a nuke goes off and
  comes back over about a second (`MusicGenerator::dip`). Bot shots have 72 % of
  their energy below 300 Hz (2 % before) and stay quieter than the player's
  weapons. Leaving through the pause menu logs the open shop visit. Tests:
  test_music (nuke_dips_music, music_comes_back_after_nuke).
- **Sounds with weight (2026-12-23)**: the player found the sound weak.
  Railgun, plasma and kill had 34 / 1 / 36 % of their energy below 300 Hz,
  now 92 / 97 / 88 %. The lightning started its 0.3 s sound anew for every
  beam, 20 a second, six copies over each other: now one steady beam of
  overlapping stretches (`kBeamStep`) with a thump when it strikes. The
  Nuclear Blast had no sound of its own, only the kills of a whole wave at
  once, clipping: `nuke` (2 s) for it and the Tac Nuke, which mutes the
  kill sounds for 0.1 s. Tests: test_sfx_synth (weapons_have_body).
- **Feedback Loop softened, lightning ring (2026-12-23)**: from a real run
  on hydronex (6 waves). Railgun Overclock's drawback took 148 of the 208
  HP lost in waves 6-7 and left the player at 1 HP: a miss now costs 3 / 5
  / 7 HP (was 5 / 8 / 10) and never takes health under a quarter of the
  maximum (`railMissCost`). More lightning reach had not helped, 82 % of
  the beams still found no bot (81 % before): a ring round the crosshair
  now shows when one is in reach, wherever it stands. Shop purchases before
  leaving through the menu are logged (the open visit was dropped on
  CONTINUE). Tests: test_overclock (rail_miss_floor).
- **Version 0.8.1 (2026-12-23)**: everything since proto-v0.8: railgun zoom
  in Arena, more lightning reach on maps and a
  ring when a bot is in it, a milder Feedback Loop, deeper weapon
  sounds and a real blast for the nuke, no more getting stuck at the
  surface of a pool, bots that wait beside a lift instead of under it, the
  licence in every package, dead code removed.
- **Stealth bots explained (2026-12-23)**: the player did not know they
  exist (every normal wave from 6 on has some), nor what Ghost's Scanner is
  for. The HUD now says what they are in the first three waves that have
  one, per kit, with the Scan key for Ghost. For Ghost they are really
  hidden until scanned: see-through (alpha 0.4) and without health bar,
  before they were only tinted dark. Arena plays as before. Tests:
  test_ghost (Stealth Bots), visual_check (stealth_arena, stealth_ghost).
- **Specials you can see (2026-12-23)**: the player's log had 8 specials in
  227 Arena waves and none in 64 Ghost waves. The boxes now carry names and
  the keys really bound, glow when ready, flash when they get ready, and
  Ghost's are grey without the energy for them (they looked ready). In a
  crowd or at low health the HUD names the one that helps, 2.5 s at a time
  and at most every 20 s (gameplay/special_tips.h). Tests: test_special_tips,
  visual_check (specials_tip, specials_large).
- **Offers for the weapons you use (2026-12-23)**: Plasma Overdrive was
  bought 33 times in the player's log, with 14 plasma shots fired; the shop
  line saying so (2026-12-18) did not change that. An overclock for a
  weapon with under 5 shots in the run now enters the draw only one time
  in four, once 20 shots are fired. Not in the daily challenge, whose
  offers are the same for every try. Tests: test_overclock.
