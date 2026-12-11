#include "audio/audio_polish.h"
#include <cmath>
#include <cstring>

float AudioPolish::reverbAmount = 0.0f;
float AudioPolish::intensity = 0.5f;
float AudioPolish::listenerX = 0.0f;
float AudioPolish::listenerZ = 0.0f;

// Simple delay-line reverb
struct DelayLine {
    static const int MAX_SAMPLES = 44100; // 1 second at 44.1kHz
    float buffer[MAX_SAMPLES] = {};
    int writePos = 0;
    int delaySamples = 22050; // 500ms default
    float feedback = 0.3f;
    float wetLevel = 0.3f;
    
    float process(float input) {
        int readPos = writePos - delaySamples;
        if (readPos < 0) readPos += MAX_SAMPLES;
        
        float output = buffer[readPos];
        buffer[writePos] = input + output * feedback;
        writePos++;
        if (writePos >= MAX_SAMPLES) writePos = 0;
        
        return input + output * wetLevel;
    }
    
    void setDelay(float seconds, int sampleRate) {
        delaySamples = (int)(seconds * sampleRate);
        if (delaySamples >= MAX_SAMPLES) delaySamples = MAX_SAMPLES - 1;
    }

    void reset() {
        std::memset(buffer, 0, sizeof(buffer));
        writePos = 0;
    }
};

static DelayLine reverbDelayL;
static DelayLine reverbDelayR;

static void configureReverbDelay(DelayLine& delay) {
    delay.setDelay(0.3f, 44100);
    delay.feedback = 0.3f;
    delay.wetLevel = AudioPolish::getReverbAmount();
}

void AudioPolish::init() {
    configureReverbDelay(reverbDelayL);
    configureReverbDelay(reverbDelayR);
}

void AudioPolish::shutdown() {
    reverbDelayL.reset();
    reverbDelayR.reset();
    reverbDelayL.wetLevel = 0.0f;
    reverbDelayR.wetLevel = 0.0f;
    reverbAmount = 0.0f;
    intensity = 0.5f;
    listenerX = 0.0f;
    listenerZ = 0.0f;
}

void AudioPolish::update(float dt, int aliveBots, int wave, bool bossActive, bool playerInLargeArena) {
    // Calculate intensity based on game state
    float targetIntensity = 0.3f;
    
    if (aliveBots > 0) {
        targetIntensity += aliveBots * 0.05f;
    }
    if (bossActive) {
        targetIntensity += 0.3f;
    }
    if (wave > 10) {
        targetIntensity += 0.1f;
    }
    
    if (targetIntensity > 1.0f) targetIntensity = 1.0f;
    
    // Smooth transition
    if (intensity < targetIntensity) {
        intensity += dt * 0.5f;
        if (intensity > targetIntensity) intensity = targetIntensity;
    } else if (intensity > targetIntensity) {
        intensity -= dt * 0.3f;
        if (intensity < targetIntensity) intensity = targetIntensity;
    }
    
    // Adjust reverb based on arena size
    if (playerInLargeArena) {
        reverbAmount = 0.3f;
    } else {
        reverbAmount = 0.1f;
    }
    reverbDelayL.wetLevel = reverbAmount;
    reverbDelayR.wetLevel = reverbAmount;
}

void AudioPolish::setIntensity(float i) {
    intensity = (i < 0.0f) ? 0.0f : ((i > 1.0f) ? 1.0f : i);
}

void AudioPolish::setListenerPosition(float x, float z) {
    listenerX = x;
    listenerZ = z;
}

float AudioPolish::calculateOcclusion(float soundX, float soundZ) {
    // Simple occlusion: check if sound is behind walls
    // For now, just use distance-based attenuation
    float dx = soundX - listenerX;
    float dz = soundZ - listenerZ;
    float dist = std::sqrt(dx * dx + dz * dz);
    
    // No occlusion within 5m
    if (dist < 5.0f) return 1.0f;
    
    // Gradual attenuation with distance
    float occlusion = 1.0f / (1.0f + dist * 0.02f);
    return occlusion;
}

float AudioPolish::calculateReverb(float soundX, float soundZ) {
    float dx = soundX - listenerX;
    float dz = soundZ - listenerZ;
    float dist = std::sqrt(dx * dx + dz * dz);
    
    // More reverb for distant sounds
    if (dist < 10.0f) return reverbAmount * 0.5f;
    return reverbAmount;
}

void AudioPolish::playSFX3D(const std::string& name, float x, float z) {
    if (!g_audio) return;

    float occlusion = calculateOcclusion(x, z);
    g_audio->playSFXAtWorld(name, x, z, listenerX, listenerZ, 0, occlusion);
}

static int16_t clampSample(float sample) {
    if (sample > 1.0f) sample = 1.0f;
    if (sample < -1.0f) sample = -1.0f;
    return static_cast<int16_t>(sample * 32767.0f);
}

void AudioPolish::processReverb(int16_t* buffer, int stereoFrames) {
    if (!buffer || stereoFrames <= 0 || reverbAmount <= 0.0f) return;

    for (int i = 0; i < stereoFrames; i++) {
        float left = static_cast<float>(buffer[i * 2]) / 32767.0f;
        float right = static_cast<float>(buffer[i * 2 + 1]) / 32767.0f;
        buffer[i * 2] = clampSample(reverbDelayL.process(left));
        buffer[i * 2 + 1] = clampSample(reverbDelayR.process(right));
    }
}

void AudioPolish::setReverbAmount(float amount) {
    reverbAmount = (amount < 0.0f) ? 0.0f : ((amount > 1.0f) ? 1.0f : amount);
    reverbDelayL.wetLevel = reverbAmount;
    reverbDelayR.wetLevel = reverbAmount;
}
