// Tests for the synthesized sound effects (audio/sfx_synth) and the
// footstep / jump / landing / heartbeat timing (audio/movement_sounds.h).
#include "audio/sfx_synth.h"
#include "audio/movement_sounds.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    printf("\n[SFX synth]\n");
    const auto& names = SfxSynth::names();
    std::set<std::string> uniq(names.begin(), names.end());
    TEST("names_unique", uniq.size() == names.size());
    for (const char* need : {"rail", "sniper", "plasma", "lightning", "explosion", "hit", "kill",
                             "nuke", "lightning2", "lightning3", "lightning_start", "player_hurt", "heartbeat", "footstep", "jump", "land", "powerup",
                             "boss_warning", "wave_complete", "game_over", "menu_click", "upgrade",
                             "achievement", "jugg_windup", "jugg_slam", "hive_summon"})
        if (!uniq.count(need)) { printf("  missing %s\n", need); fails++; }

    bool allOk = true, allQuietEnd = true;
    for (const auto& n : names) {
        const auto pcm = SfxSynth::render(n);
        int peak = 0;
        for (int16_t v : pcm) peak = std::max(peak, std::abs((int)v));
        const double secs = (double)pcm.size() / SfxSynth::kRate;
        // every effect is audible, unclipped and short (< 2 s)
        if (pcm.empty() || peak < 3000 || peak >= 32767 || secs > 2.0) {
            printf("  bad %s: n=%zu peak=%d secs=%.2f\n", n.c_str(), pcm.size(), peak, secs);
            allOk = false;
        }
        if (!pcm.empty() && std::abs((int)pcm.back()) > 200) allQuietEnd = false;  // no click at the end
    }
    TEST("all_effects_audible_unclipped_short", allOk);
    TEST("all_effects_end_silent", allQuietEnd);
    {
        // Weapons, kill and nuke carry weight: over half their energy is
        // left below a 300 Hz one-pole low-pass (plasma had 1 % there).
        bool heavy = true;
        for (const char* n : {"rail", "plasma", "lightning", "kill", "nuke"}) {
            double lp = 0, low = 0, all = 0;
            for (int16_t v : SfxSynth::render(n)) {
                lp += 6.2831853 * 300.0 / SfxSynth::kRate * (v - lp);
                low += lp * lp;
                all += (double)v * v;
            }
            if (low < 0.5 * all) { printf("  thin: %s %.2f\n", n, low / all); heavy = false; }
        }
        TEST("weapons_have_body", heavy);
    }
    TEST("render_deterministic", SfxSynth::render("rail") == SfxSynth::render("rail"));
    TEST("unknown_name_empty", SfxSynth::render("nope").empty());
    TEST("weapons_differ", SfxSynth::render("rail") != SfxSynth::render("sniper") &&
                           SfxSynth::render("rail") != SfxSynth::render("plasma"));
    {
        int fp = 0, sn = 0;
        for (int16_t v : SfxSynth::render("footstep")) fp = std::max(fp, std::abs((int)v));
        for (int16_t v : SfxSynth::render("sniper")) sn = std::max(sn, std::abs((int)v));
        TEST("footstep_quieter_than_shot", fp < sn / 2);
    }

    printf("\n[Movement sounds]\n");
    {
        MovementSounds m;
        int steps = 0;
        m.update(0, 0, true, 0, false);
        for (int i = 1; i <= 100; i++) {          // 1 s at 10 u/s, 100 frames
            auto e = m.update(i * 0.1f, 0, true, 0, false);
            steps += e.step;
        }
        TEST("steps_per_10_units", steps == 2);   // 10 / 3.6
    }
    {
        MovementSounds m;
        m.update(0, 0, true, 0, false);
        auto j = m.update(0, 0, false, 7.5f, false);
        TEST("jump_on_takeoff", j.jump && !j.land);
        m.update(0, 0, false, -8.0f, false);
        auto l = m.update(0, 0, true, 0.0f, false);
        TEST("land_after_fall", l.land && !l.step);
    }
    {
        MovementSounds m;
        m.update(0, 0, true, 0, false);
        m.update(0, 0, false, -1.0f, false);       // stepped off a stair edge
        auto l = m.update(0, 0, true, 0.0f, false);
        TEST("small_drop_quiet", !l.land);
    }
    {
        MovementSounds m;
        m.update(0, 0, true, 0, false);
        auto e = m.update(50, 0, true, 0, false);  // teleport
        TEST("teleport_no_step", !e.step);
        int steps = 0;
        for (int i = 1; i <= 100; i++) steps += m.update(50 + i * 0.1f, 0, true, 0, true).step;
        TEST("swimming_no_steps", steps == 0);
    }

    printf("\n[Heartbeat]\n");
    TEST("healthy_no_beat", heartbeatInterval(80, 100) == 0.0f);
    TEST("dead_no_beat", heartbeatInterval(0, 100) == 0.0f);
    TEST("low_health_beats", heartbeatInterval(25, 100) > 0.0f);
    TEST("beat_quickens", heartbeatInterval(5, 100) < heartbeatInterval(25, 100));

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
