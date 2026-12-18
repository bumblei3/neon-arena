// Tests for the REAL AudioManager (volume math + spatial pan/attenuation).
// Linked against ../src/audio_manager.cpp — no SDL audio init needed
// (all paths exercised here are pure field/math operations).
#include <cstdio>
#include <cmath>
#include "audio/audio_manager.h"

static int audioPassed = 0, audioFailed = 0;

#define AUDIO_TEST(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); audioPassed++; } \
    else { printf("FAILED\n"); audioFailed++; } \
} while(0)

static bool near(float a, float b) { return std::abs(a - b) < 0.01f; }

void testAudioLogic() {
    printf("\n[Audio Manager Logic Tests]\n");

    // Volume defaults (real AudioManager field defaults)
    {
        AudioManager a;
        AUDIO_TEST("default_master_full", near(a.getMasterVolume(), 1.0f));
        AUDIO_TEST("default_sfx_full", near(a.getCategoryVolume(AudioCategory::SFX), 1.0f));
        AUDIO_TEST("default_music_70pct", near(a.getCategoryVolume(AudioCategory::MUSIC), 0.7f));
        AUDIO_TEST("default_ui_full", near(a.getCategoryVolume(AudioCategory::UI), 1.0f));
    }

    // Volume clamping
    {
        AudioManager a;
        a.setMasterVolume(1.5f);
        AUDIO_TEST("clamp_master_high", near(a.getMasterVolume(), 1.0f));
        a.setMasterVolume(-0.5f);
        AUDIO_TEST("clamp_master_low", near(a.getMasterVolume(), 0.0f));
        a.setCategoryVolume(AudioCategory::SFX, 1.5f);
        AUDIO_TEST("clamp_sfx_high", near(a.getCategoryVolume(AudioCategory::SFX), 1.0f));
        a.setCategoryVolume(AudioCategory::SFX, -0.5f);
        AUDIO_TEST("clamp_sfx_low", near(a.getCategoryVolume(AudioCategory::SFX), 0.0f));
    }

    // Category setting
    {
        AudioManager a;
        a.setCategoryVolume(AudioCategory::MUSIC, 0.5f);
        AUDIO_TEST("set_music_half", near(a.getCategoryVolume(AudioCategory::MUSIC), 0.5f));
    }

    // computeSpatial: zero distance = center, full volume
    {
        float pan, vol;
        AudioManager::computeSpatial(0.0f, 0.0f, pan, vol);
        AUDIO_TEST("zero_dist_center_full_vol", near(pan, 0.0f) && near(vol, 1.0f));
    }

    // computeSpatial: straight ahead pans center, attenuated by distance
    {
        float pan, vol;
        AudioManager::computeSpatial(0.0f, -10.0f, pan, vol);  // yaw 0 faces -z
        AUDIO_TEST("ahead_center_pan", near(pan, 0.0f));
        AUDIO_TEST("ahead_attenuated", vol < 1.0f && vol > 0.5f);
    }

    // computeSpatial: hard left / right
    {
        float panL, volL, panR, volR;
        AudioManager::computeSpatial(-10.0f, 0.0f, panL, volL);
        AudioManager::computeSpatial(10.0f, 0.0f, panR, volR);
        AUDIO_TEST("left_pan_negative", near(panL, -1.0f));
        AUDIO_TEST("right_pan_positive", near(panR, 1.0f));
    }

    // computeSpatial: diagonal pans by direction x-component
    {
        float pan, vol;
        AudioManager::computeSpatial(10.0f, 10.0f, pan, vol);
        AUDIO_TEST("diagonal_pan_about_0707", std::abs(pan - 0.7071f) < 0.01f);
    }

    // computeSpatial follows the view: facing east (yaw pi/2) a sound
    // east is ahead, one south is on the right, one north on the left;
    // behind is quieter than ahead at the same distance.
    {
        const float east = 1.5707963f;
        float pA, vA, pS, vS, pN, vN, pB, vB;
        AudioManager::computeSpatial(10.0f, 0.0f, pA, vA, east);
        AudioManager::computeSpatial(0.0f, 10.0f, pS, vS, east);
        AudioManager::computeSpatial(0.0f, -10.0f, pN, vN, east);
        AudioManager::computeSpatial(-10.0f, 0.0f, pB, vB, east);
        AUDIO_TEST("facing_east_ahead_is_center", near(pA, 0.0f));
        AUDIO_TEST("facing_east_south_is_right", near(pS, 1.0f));
        AUDIO_TEST("facing_east_north_is_left", near(pN, -1.0f));
        AUDIO_TEST("behind_quieter_than_ahead", vB < vA && vB > 0.7f * vA);
        float p180, v180;
        AudioManager::computeSpatial(10.0f, 0.0f, p180, v180, 3.14159265f);  // facing +z: east is left
        AUDIO_TEST("facing_south_east_is_left", near(p180, -1.0f));
    }

    // computeSpatial: distance attenuation is monotonic and bounded
    {
        float p1, vNear, p2, vFar, p3, vHuge;
        AudioManager::computeSpatial(5.0f, 0.0f, p1, vNear);
        AudioManager::computeSpatial(50.0f, 0.0f, p2, vFar);
        AudioManager::computeSpatial(1000.0f, 0.0f, p3, vHuge);
        AUDIO_TEST("closer_is_louder", vNear > vFar);
        AUDIO_TEST("far_still_audible_but_quiet", vFar > 0.0f && vFar < 0.4f);
        AUDIO_TEST("huge_dist_bounded", vHuge > 0.0f && vHuge < 0.05f);
    }

    printf("\n[Audio Logic Results] Passed: %d, Failed: %d\n", audioPassed, audioFailed);
}

int main() {
    testAudioLogic();
    return audioFailed > 0 ? 1 : 0;
}
