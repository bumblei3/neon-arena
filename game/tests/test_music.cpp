// Tests for Music Generator logic (no SDL audio needed)
#include <cstdio>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include "../src/audio/music_generator.h"

static int musicPassed = 0, musicFailed = 0;

#define MUSIC_TEST(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); musicPassed++; } \
    else { printf("FAILED\n"); musicFailed++; } \
} while(0)

static double renderEnergy(float intensity) {
    MusicGenerator gen;
    gen.init(44100);
    gen.setVolume(1.0f);
    gen.playScene(MusicScene::GAMEPLAY);
    gen.setIntensity(intensity);

    std::vector<int16_t> buffer(44100 * 2, 0);
    std::srand(12345);
    gen.renderSamples(buffer.data(), 44100);

    double energy = 0.0;
    for (int16_t sample : buffer) {
        double value = static_cast<double>(sample);
        energy += value * value;
    }
    return energy;
}

void testMusicGenerator() {
    printf("\n[Music Generator Tests]\n");

    // Test construction/destruction
    {
        MusicGenerator gen;
        MUSIC_TEST("constructs", true);
    }

    // Test init
    {
        MusicGenerator gen;
        bool ok = gen.init(44100);
        MUSIC_TEST("init_succeeds", ok);
        MUSIC_TEST("is_playing_after_init", gen.isPlaying());
        MUSIC_TEST("default_scene_is_menu", gen.getCurrentScene() == MusicScene::MENU);
    }

    // Test scene changes
    {
        MusicGenerator gen;
        gen.init();
        gen.playScene(MusicScene::GAMEPLAY);
        MUSIC_TEST("scene_play_gameplay", gen.getCurrentScene() == MusicScene::GAMEPLAY);
        gen.playScene(MusicScene::BOSS);
        MUSIC_TEST("scene_play_boss", gen.getCurrentScene() == MusicScene::BOSS);
        gen.playScene(MusicScene::GAME_OVER);
        MUSIC_TEST("scene_play_gameover", gen.getCurrentScene() == MusicScene::GAME_OVER);
        gen.playScene(MusicScene::MENU);
        MUSIC_TEST("scene_play_menu", gen.getCurrentScene() == MusicScene::MENU);
    }

    // Test volume
    {
        MusicGenerator gen;
        gen.init();
        gen.setVolume(0.5f);
        MUSIC_TEST("volume_set_half", std::abs(gen.getVolume() - 0.5f) < 0.001f);
        gen.setVolume(1.5f); // Clamps to 1.0
        MUSIC_TEST("volume_clamps_high", std::abs(gen.getVolume() - 1.0f) < 0.001f);
        gen.setVolume(-1.0f); // Clamps to 0.0
        MUSIC_TEST("volume_clamps_low", std::abs(gen.getVolume() - 0.0f) < 0.001f);
    }

    // Intensity controls layer gains (volume remains master level)
    {
        MusicGenerator gen;
        gen.init();
        MUSIC_TEST("intensity_default_half", std::abs(gen.getIntensity() - 0.5f) < 0.001f);
        gen.setIntensity(1.5f);
        MUSIC_TEST("intensity_clamps_high", std::abs(gen.getIntensity() - 1.0f) < 0.001f);
        gen.setIntensity(-1.0f);
        MUSIC_TEST("intensity_clamps_low", std::abs(gen.getIntensity() - 0.0f) < 0.001f);

        double lowEnergy = renderEnergy(0.0f);
        double highEnergy = renderEnergy(1.0f);
        MUSIC_TEST("intensity_increases_layer_energy", highEnergy > lowEnergy);
    }

    // Test stop
    {
        MusicGenerator gen;
        gen.init();
        gen.stop();
        MUSIC_TEST("stop_works", !gen.isPlaying());
    }

    // Test note frequency calculation
    {
        MusicGenerator gen;
        gen.init();
        // A4 = 440Hz
        float freqA4 = gen.getNoteFrequency(69);
        MUSIC_TEST("freq_A4_is_440", std::abs(freqA4 - 440.0f) < 0.01f);
        // C4 = ~261.63Hz
        float freqC4 = gen.getNoteFrequency(60);
        MUSIC_TEST("freq_C4_is_261", std::abs(freqC4 - 261.63f) < 0.1f);
    }

    // Scene arrangements: tempo rises from menu to boss, game over is slowest
    {
        const auto& menu = MusicGenerator::sceneDef(MusicScene::MENU);
        const auto& play = MusicGenerator::sceneDef(MusicScene::GAMEPLAY);
        const auto& boss = MusicGenerator::sceneDef(MusicScene::BOSS);
        const auto& over = MusicGenerator::sceneDef(MusicScene::GAME_OVER);
        MUSIC_TEST("tempo_menu_lt_gameplay_lt_boss", menu.bpm < play.bpm && play.bpm < boss.bpm);
        MUSIC_TEST("tempo_gameover_slowest", over.bpm < menu.bpm);
        MUSIC_TEST("gameplay_has_backbeat", play.snare != 0 && play.kick != 0);
    }

    // Arrangement: sections over 32 bars instead of one 4-bar loop
    {
        using MG = MusicGenerator;
        MUSIC_TEST("gameplay_starts_on_the_verse", MG::phraseAt(MusicScene::GAMEPLAY, 0).section == MG::VERSE);
        MUSIC_TEST("gameplay_chorus_at_bar_8", MG::phraseAt(MusicScene::GAMEPLAY, 8).section == MG::CHORUS);
        MUSIC_TEST("gameplay_breakdown_at_bar_16", MG::phraseAt(MusicScene::GAMEPLAY, 16).section == MG::BREAKDOWN);
        MUSIC_TEST("gameplay_lift_at_bar_28", MG::phraseAt(MusicScene::GAMEPLAY, 28).section == MG::LIFT);
        MUSIC_TEST("cycle_repeats_after_32_bars", MG::phraseAt(MusicScene::GAMEPLAY, 32).section == MG::VERSE &&
                                                      MG::phraseAt(MusicScene::BOSS, 48).section == MG::BREAKDOWN);
        bool menuCalm = true, overSame = true;
        for (int b = 0; b < 64; b++) {
            menuCalm = menuCalm && MG::phraseAt(MusicScene::MENU, b).section != MG::BREAKDOWN;
            overSame = overSame && MG::phraseAt(MusicScene::GAME_OVER, b).prog == 0;
        }
        MUSIC_TEST("menu_has_no_breakdown", menuCalm);
        MUSIC_TEST("game_over_keeps_its_chords", overSame);
        bool same0 = true, differ = false;
        for (MusicScene sc : {MusicScene::MENU, MusicScene::GAMEPLAY, MusicScene::BOSS, MusicScene::GAME_OVER})
            for (int k = 0; k < 4; k++) {
                same0 = same0 && MG::progression(sc, 0).root[k] == MG::sceneDef(sc).chordRoot[k] &&
                        MG::progression(sc, 0).minor[k] == MG::sceneDef(sc).chordMinor[k];
                differ = differ || MG::progression(sc, 1).root[k] != MG::progression(sc, 0).root[k];
            }
        MUSIC_TEST("progression_0_is_the_scene_def", same0);
        MUSIC_TEST("chorus_has_other_chords", differ);

        // Rendered: the breakdown (bars 16-19) is quieter than the verse
        // after it (bars 20-23), and 32 bars of boss at full blast do not clip.
        const int sr = 44100;
        MusicGenerator gen;
        gen.init(sr);
        gen.setVolume(1.0f);
        gen.setIntensity(0.8f);
        gen.playScene(MusicScene::GAMEPLAY);
        const double barS = 4.0 * 60.0 / MG::sceneDef(MusicScene::GAMEPLAY).bpm, start = 0.45;
        const int total = (int)((start + 24 * barS) * sr);
        std::vector<int16_t> buf((size_t)total * 2, 0);
        gen.renderSamples(buf.data(), total);
        auto rms = [&](double fromBar, double toBar) {
            const int a = (int)((start + fromBar * barS) * sr), b = (int)((start + toBar * barS) * sr);
            double e = 0;
            for (int i = a; i < b; i++) e += (double)buf[(size_t)i * 2] * buf[(size_t)i * 2];
            return std::sqrt(e / (b - a));
        };
        const double down = rms(16.2, 18.8), verse = rms(20.2, 22.8);
        printf("  breakdown rms %.0f, verse %.0f\n", down, verse);
        MUSIC_TEST("breakdown_is_quieter", down < verse * 0.8);
        MUSIC_TEST("breakdown_is_not_silent", down > verse * 0.1);

        MusicGenerator boss;
        boss.init(sr);
        boss.setVolume(1.0f);
        boss.setIntensity(1.0f);
        boss.playScene(MusicScene::BOSS);
        const int bossFrames = (int)((0.45 + 32 * 4.0 * 60.0 / MG::sceneDef(MusicScene::BOSS).bpm) * sr);
        std::vector<int16_t> bb((size_t)bossFrames * 2, 0);
        boss.renderSamples(bb.data(), bossFrames);
        int clipped = 0;
        for (int16_t v : bb) if (std::abs((int)v) >= 32700) clipped++;
        MUSIC_TEST("boss_32_bars_do_not_clip", clipped == 0);
    }

    // Renders: stereo, not clipping at full blast, deterministic
    {
        const int sr = 44100, frames = sr * 3;
        auto render = [&](MusicScene scene, float vol, float in) {
            MusicGenerator gen;
            gen.init(sr);
            gen.setVolume(vol);
            gen.setIntensity(in);
            gen.playScene(scene);
            std::vector<int16_t> buf(frames * 2, 0);
            gen.renderSamples(buf.data(), frames);
            return buf;
        };
        auto boss = render(MusicScene::BOSS, 1.0f, 1.0f);
        int clipped = 0;
        bool stereo = false;
        for (int i = 0; i < frames; i++) {
            if (std::abs((int)boss[i * 2]) >= 32700) clipped++;
            if (boss[i * 2] != boss[i * 2 + 1]) stereo = true;
        }
        MUSIC_TEST("output_is_stereo", stereo);
        MUSIC_TEST("boss_full_volume_does_not_clip", clipped == 0);
        MUSIC_TEST("render_is_deterministic", render(MusicScene::BOSS, 1.0f, 1.0f) == boss);

        auto silent = render(MusicScene::GAMEPLAY, 0.0f, 1.0f);
        bool allZero = true;
        for (int16_t s : silent) if (s != 0) { allZero = false; break; }
        MUSIC_TEST("volume_zero_is_silent", allZero);
    }

    // A nuke dips the music and lets it come back: against the same seconds
    // of a generator that was not dipped.
    {
        const int sr = 44100;
        auto play = [&](bool dip) {
            MusicGenerator gen;
            gen.init(sr);
            gen.setVolume(0.5f);
            gen.playScene(MusicScene::GAMEPLAY);
            std::vector<int16_t> a(sr * 4 * 2, 0), b(sr * 4 * 2, 0);
            gen.renderSamples(a.data(), sr * 4);
            if (dip) gen.dip();
            gen.renderSamples(b.data(), sr * 4);
            return b;
        };
        const auto plain = play(false), dipped = play(true);
        auto energy = [](const std::vector<int16_t>& v, int from, int n) {
            double e = 0;
            for (int i = from * 2; i < (from + n) * 2; i++) e += (double)v[i] * v[i];
            return std::sqrt(e);
        };
        const double down = energy(dipped, sr / 10, sr * 3 / 10) / energy(plain, sr / 10, sr * 3 / 10);
        const double back = energy(dipped, sr * 3, sr) / energy(plain, sr * 3, sr);
        MUSIC_TEST("nuke_dips_music", down > 0.1 && down < 0.4);
        MUSIC_TEST("music_comes_back_after_nuke", back > 0.95 && back < 1.05);
    }

    // Scene changes fade through silence instead of cutting
    {
        const int sr = 44100;
        MusicGenerator gen;
        gen.init(sr);
        gen.setVolume(1.0f);
        gen.playScene(MusicScene::GAMEPLAY);
        std::vector<int16_t> buf(sr * 4 * 2, 0);
        gen.renderSamples(buf.data(), sr * 4);      // fade in, then steady
        gen.playScene(MusicScene::BOSS);
        std::vector<int16_t> sw(sr * 2, 0);
        gen.renderSamples(sw.data(), sr);            // the switch
        auto rms = [](const std::vector<int16_t>& b, int from, int n) {
            double e = 0;
            for (int i = from; i < from + n; i++) e += (double)b[i * 2] * b[i * 2];
            return std::sqrt(e / n);
        };
        const double steady = rms(buf, sr * 3, sr);
        const double dip = rms(sw, (int)(sr * 0.40), sr / 50);  // around the switch point
        MUSIC_TEST("scene_switch_dips", dip < steady * 0.25);
        MUSIC_TEST("scene_switch_reports_new_scene", gen.getCurrentScene() == MusicScene::BOSS);
    }

    printf("\n[Music Generator Results] Passed: %d, Failed: %d\n", musicPassed, musicFailed);
}

int main() {
    testMusicGenerator();
    return musicFailed > 0 ? 1 : 0;
}
