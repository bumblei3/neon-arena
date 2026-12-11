// Tests for AudioPolish state, spatial helpers and music reverb processing.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "../src/audio/audio_polish.h"

static int passed = 0;
static int failed = 0;

#define TEST(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while(0)

static bool near(float a, float b) { return std::abs(a - b) < 0.001f; }

static void resetAudioPolish() {
    AudioPolish::shutdown();
    AudioPolish::init();
}

int main() {
    printf("\n[AudioPolish Tests]\n");

    {
        resetAudioPolish();
        AudioPolish::setIntensity(1.5f);
        TEST("intensity_clamps_high", near(AudioPolish::getIntensity(), 1.0f));
        AudioPolish::setIntensity(-1.0f);
        TEST("intensity_clamps_low", near(AudioPolish::getIntensity(), 0.0f));

        AudioPolish::setReverbAmount(1.5f);
        TEST("reverb_clamps_high", near(AudioPolish::getReverbAmount(), 1.0f));
        AudioPolish::setReverbAmount(-1.0f);
        TEST("reverb_clamps_low", near(AudioPolish::getReverbAmount(), 0.0f));
    }

    {
        resetAudioPolish();
        AudioPolish::update(0.1f, 0, 1, false, false);
        TEST("update_smooths_toward_calm_target", near(AudioPolish::getIntensity(), 0.47f));
        TEST("update_sets_small_arena_reverb", near(AudioPolish::getReverbAmount(), 0.1f));

        AudioPolish::setIntensity(0.0f);
        AudioPolish::update(10.0f, 20, 11, true, true);
        TEST("update_reaches_clamped_boss_target", near(AudioPolish::getIntensity(), 1.0f));
        TEST("update_sets_large_arena_reverb", near(AudioPolish::getReverbAmount(), 0.3f));
    }

    {
        resetAudioPolish();
        AudioPolish::setListenerPosition(2.0f, 3.0f);
        float x = 0.0f, z = 0.0f;
        AudioPolish::getListenerPosition(x, z);
        TEST("listener_position_roundtrip", near(x, 2.0f) && near(z, 3.0f));
        TEST("occlusion_full_at_listener", near(AudioPolish::calculateOcclusion(2.0f, 3.0f), 1.0f));
        float nearOcclusion = AudioPolish::calculateOcclusion(12.0f, 3.0f);
        float farOcclusion = AudioPolish::calculateOcclusion(102.0f, 3.0f);
        TEST("occlusion_decreases_with_distance", nearOcclusion < 1.0f && farOcclusion < nearOcclusion);

        AudioPolish::setReverbAmount(0.4f);
        TEST("reverb_half_near_listener", near(AudioPolish::calculateReverb(2.0f, 3.0f), 0.2f));
        TEST("reverb_full_far_away", near(AudioPolish::calculateReverb(102.0f, 3.0f), 0.4f));
    }

    {
        resetAudioPolish();
        AudioPolish::setReverbAmount(0.0f);
        std::vector<int16_t> buffer(20000 * 2, 0);
        buffer[0] = 30000;
        buffer[1] = -20000;
        AudioPolish::processReverb(buffer.data(), 20000);
        int maxLate = 0;
        for (int i = 12000 * 2; i < (int)buffer.size(); i++) {
            int v = buffer[i] < 0 ? -(int)buffer[i] : buffer[i];
            if (v > maxLate) maxLate = v;
        }
        TEST("reverb_dry_when_amount_zero", buffer[0] == 30000 && buffer[1] == -20000 && maxLate == 0);
    }

    {
        resetAudioPolish();
        AudioPolish::setReverbAmount(1.0f);
        std::vector<int16_t> buffer(20000 * 2, 0);
        buffer[0] = 30000;
        buffer[1] = -20000;
        AudioPolish::processReverb(buffer.data(), 20000);

        int maxLeft = 0, maxRight = 0;
        for (int frame = 12000; frame < 20000; frame++) {
            int l = buffer[frame * 2];
            int r = buffer[frame * 2 + 1];
            if (l < 0) l = -l;
            if (r < 0) r = -r;
            if (l > maxLeft) maxLeft = l;
            if (r > maxRight) maxRight = r;
        }
        TEST("reverb_echo_both_channels", maxLeft > 1000 && maxRight > 1000);
    }

    AudioPolish::shutdown();
    printf("\n[AudioPolish Results] Passed: %d, Failed: %d\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
