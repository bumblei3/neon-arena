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
