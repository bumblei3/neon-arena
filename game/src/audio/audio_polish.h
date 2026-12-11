// audio_polish.h - Dynamic music layers, reverb, occlusion
#pragma once
#include <cstdint>
#include "audio/audio_manager.h"
#include "audio/music_generator.h"

class AudioPolish {
public:
    static void init();
    static void shutdown();
    static void update(float dt, int aliveBots, int wave, bool bossActive, bool playerInLargeArena);
    
    // Music intensity control
    static void setIntensity(float i);  // 0.0 = calm, 1.0 = full chaos
    static float getIntensity() { return intensity; }

    // Spatial effects
    static void setListenerPosition(float x, float z);
    static void getListenerPosition(float& x, float& z) { x = listenerX; z = listenerZ; }
    static void playSFX3D(const std::string& name, float x, float z);

    // Reverb (echo for large arenas). processReverb is called by the
    // music callback on interleaved stereo samples.
    static void setReverbAmount(float amount);  // 0.0 = dry, 1.0 = max echo
    static float getReverbAmount() { return reverbAmount; }
    static void processReverb(int16_t* buffer, int stereoFrames);

    // Spatial helpers (public so gameplay/tests can reuse the same math)
    static float calculateOcclusion(float soundX, float soundZ);
    static float calculateReverb(float soundX, float soundZ);

private:
    static float reverbAmount;
    static float intensity;
    static float listenerX, listenerZ;
};
