# NeonArena — CHANGELOG

What was done in the SDL3 game, with the numbers and reasons behind it.
Open work and the current overview are in [ROADMAP.md](ROADMAP.md).

**Adding an entry:** append it at the end of this file (section "Since
version 0.8"), one `- **Title (YYYY-MM-DD)**: ...` item per change.
`.gitattributes` merges this file with `merge=union`, so two branches that
both append here merge without a conflict in local git (rebase, merge).
GitHub's web merge ignores that; if it reports a conflict here, rebase
locally.

Everything up to version 0.8 (2026-12-20) is in
[CHANGELOG-archive.md](CHANGELOG-archive.md).

## Since version 0.8 (2026-12-20)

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
- **Waves that never ended on maps (2026-12-23)**: found with the automatic
  player, seeds the same before and after. Stuck runs: hydronex 12 of 16 ->
  0, oa_dm2 10 of 14 -> 3, oa_dm7 9 of 14 -> 5, ps37ctf 4 of 10 -> 1,
  am_galmevish 3 of 10 as before.
  - Glass waves: every drone has 1 HP, which the AI measured against the
    usual maximum, so all of them fled for good. Now they fight. The flat
    Arena is no harder: 6.0 damage a wave (6.2 before), wave 23 takes 6.5 s
    (9.0).
  - Lifts: whoever wanted down stood on the edge of the raised lift and kept
    it up while a bot waited below. `liftClear` now has them wait off it.
  - Holes as wide as a body and too deep to jump out of (oa_dm2's floor):
    `MapArena::unwedge` puts player and bots back on the floor beside it.
  - A bot shut in a door's pocket next to the player counted as being at
    its goal and was never put back in (`marooned`).
  - The automatic player presses the buttons of shut doors, rides lifts in
    the middle and gets off ledges the graph does not know.
  Tests: test_map_arena (Holes), test_map_movers (lift_clear_*).
- **Version 0.8.2 (2026-12-23)**: everything since proto-v0.8.1: waves that
  never ended on maps, stealth bots explained and really hidden from Ghost,
  special boxes with names and a tip, shop offers for the weapons in use,
  music that dips for a nuke, fuller bot shots, the changelog up to 0.8 in
  its own file.
- **Fewer falls on maps with pits (2026-12-26)**: the player kept falling
  off wrackdm17; in wave 14, with four MOVE SPEED levels and three of
  Adrenaline Rush (2.4 times the starting speed), 74 of 108 damage was
  neither melee nor shots. Walking now stops at the edge of a pit and
  slides along it (`MapArena::guardEdge`), also while dropping onto a
  lower platform; a jump still goes over. Speed upgrades no longer steer a
  jump pad's flight past its ledge. A fall still costs 25 HP but puts the
  player back on the last safe ground, facing the same way, instead of at
  a spawn. Automatic player on wrackdm17 (12 runs of 14 waves): 207 falls
  before, 80 after; off an edge 139 -> 23, pads 40 -> 17, jumps 28 -> 40.
  Not judged in a real run yet.
- **Masterpiece in the late shop (2026-12-31)**: on 2026-12-26 the player
  had 8-14 points left over in the shops after wave 11: everything was
  bought. From the shop after wave 11 on there are now big buys to save
  for (`gameplay/masterpiece.h`): up to three in a run, for 15, 30 and 45
  points, LEFT/RIGHT picks. (With only one, a run to wave 44 on 2026-12-31
  still ended with 53 points left.)
  THUNDERSTORM: each kill with the lightning gun discharges into the bots
  within 9 m (120 damage; its own kills do not set off another). SECOND
  CHANCE: one deadly hit leaves half health and a 2 s shield. PATH: another
  weapon path at full level. Kept in the savegame (older saves load
  without one), logged as `master:` in the `ShopStats:` lines,
  `--masterpiece N` starts with one or has the automatic player save for
  it. Automatic player, flat arena, skill 0.2, 20 runs to wave 40: 8145 s
  without, 6698 s with the storm. Ghost from wave 9 with 6 lives, 160 runs
  to wave 25: 409 deaths without, 300 with SECOND CHANCE, 329 with both
  sniper paths. Real runs still have to show whether the prices fit.
- **Late Arena waves in two surges (2026-12-31)**: waves stop growing at 15
  bots, the player does not. In a real run from wave 11 to 44 a wave took
  8 s on average, some 2 s, nearly as long as the shop after it. From wave
  20 on a normal wave now sends as many bots again once three are left
  (`gameplay/surge.h`, "SECOND SURGE!"). The bots stay as easy as they were.
  Not for bosses, swarm and splitter waves, a shrinking arena, waves set in
  waves.json, and not in Ghost, whose waves take over a minute already (with
  it 12 of 15 automatic runs got stuck). Points for the shop stay the same.
  Automatic player, flat arena, 15 runs to wave 44: normal waves from 20 on
  14.7 s instead of 9.3 (median), 26 damage instead of 14, no deaths either
  way. Kept in the savegame. The `--playtest` sim does not know it.
- **Where the damage came from (2027-01-01)**: in the run of 2026-12-26 on
  wrackdm17, 74 of 108 damage was "other", and only guessing told falls from
  overclocks. The results page now splits the lost health of the run into
  bots, falls, overclocks and other (`RunResults::damageSplit`), below the
  worst single cause. The wave log names the two as `dmg_fall` and `dmg_oc`;
  they stay part of `dmg_other`, so older lines compare as before. New scene
  `game_over` in the visual check: the page had none.
- **Version 0.9 (2027-01-01)**: everything since proto-v0.8.2: walking
  stops at the edges of pits, up to three masterpieces in the late shop,
  Arena waves in two surges from wave 20 on, and lost health split into
  bots, falls and overclocks.
