// audio_manager.cpp - Audio manager with procedural sound generation
// Backend: SDL3_mixer 2.x (MIX_Mixer/MIX_Track API).
#include "audio/audio_manager.h"
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

AudioManager* g_audio = nullptr;

AudioManager::AudioManager() {
    g_audio = this;
}

AudioManager::~AudioManager() {
    shutdown();
    g_audio = nullptr;
}

bool AudioManager::init() {
    if (initialized) return true;

    if (!MIX_Init()) {
        lastError = std::string("MIX_Init failed: ") + SDL_GetError();
        fprintf(stderr, "%s\n", lastError.c_str());
        return false;
    }

    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 44100};
    mixer_ = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!mixer_) {
        lastError = std::string("MIX_CreateMixerDevice failed: ") + SDL_GetError();
        fprintf(stderr, "%s\n", lastError.c_str());
        MIX_Quit();
        return false;
    }

    // Fixed track pool (the old 32 mixer channels).
    for (int i = 0; i < 32; i++) {
        tracks_.push_back(MIX_CreateTrack(mixer_));
    }

    generateAllSounds();
    initialized = true;
    return true;
}

void AudioManager::shutdown() {
    if (!initialized) return;

    stopMusic();
    stopAllSFX();

    for (auto& track : tracks_) {
        if (track) MIX_DestroyTrack(track);
    }
    tracks_.clear();

    if (musicTrack_) {
        MIX_DestroyTrack(musicTrack_);
        musicTrack_ = nullptr;
    }

    for (auto& audio : sfxChunks) {
        if (audio) MIX_DestroyAudio(audio);
    }
    sfxChunks.clear();
    sfxMap.clear();

    for (auto& music : musicTracks) {
        if (music) MIX_DestroyAudio(music);
    }
    musicTracks.clear();

    activeChannels.clear();

    if (mixer_) {
        MIX_DestroyMixer(mixer_);
        mixer_ = nullptr;
    }
    MIX_Quit();
    initialized = false;
}

// Procedural sound generation - generate unique game sounds
MIX_Audio* AudioManager::generateSound(int type, float duration, float freqStart, float freqEnd, float amplitude) {
    if (!mixer_) return nullptr;

    const int sampleRate = 44100;
    int numSamples = (int)(sampleRate * duration);
    std::vector<short> samples(numSamples);

    float lp = 0.0f;  // types 4-6: one-pole low-pass state for the noise
    for (int i = 0; i < numSamples; i++) {
        float t = (float)i / sampleRate;
        float progress = (float)i / numSamples;
        float freq = freqStart + (freqEnd - freqStart) * progress;
        float amp = amplitude * (1.0f - progress);

        float sample = 0.0f;
        switch (type) {
            case 0: sample = sinf(2.0f * M_PI * freq * t); break;
            case 1:
                sample = sinf(2.0f * M_PI * freq * t) * 0.6f;
                sample += sinf(2.0f * M_PI * freq * 2.0f * t) * 0.3f;
                sample += sinf(2.0f * M_PI * freq * 3.0f * t) * 0.1f;
                break;
            case 2:
                sample = sinf(2.0f * M_PI * freq * t) * 0.7f;
                sample += ((rand() % 100) / 100.0f - 0.5f) * 0.3f;
                break;
            case 3:
                sample = sinf(2.0f * M_PI * freq * t);
                sample *= (1.0f + sinf(2.0f * M_PI * 10.0f * t)) * 0.5f;
                break;
            case 4: {
                // Splash: noise, low-passed by the sweeping frequency, with
                // a sharp attack (freq sets the cutoff, high to low).
                const float noise = (rand() % 2000) / 1000.0f - 1.0f;
                const float k = fminf(1.0f, 2.0f * (float)M_PI * freq / sampleRate);
                lp += (noise - lp) * k;
                sample = lp * 2.2f * fminf(1.0f, progress * 40.0f);
                break;
            }
            case 5: {
                // Bubbles: short sine blips rising fast, a few per second
                // of the sound, under a dull low-passed rumble.
                const float noise = (rand() % 2000) / 1000.0f - 1.0f;
                lp += (noise - lp) * 0.02f;
                const float slot = 0.07f;
                const int b = (int)(t / slot);
                const float bt = t - b * slot;
                const float bf = freq * (1.0f + 0.35f * (float)((b * 7) % 5)) * (1.0f + bt * 18.0f);
                sample = sinf(2.0f * (float)M_PI * bf * bt) * expf(-bt * 45.0f) * 0.8f + lp * 1.5f;
                break;
            }
            case 6: {
                // Gasp: breathy noise swelling in, band-limited.
                const float noise = (rand() % 2000) / 1000.0f - 1.0f;
                const float k = fminf(1.0f, 2.0f * (float)M_PI * freq / sampleRate);
                lp += (noise - lp) * k;
                sample = lp * 2.5f * sinf((float)M_PI * fminf(1.0f, progress * 1.6f));
                break;
            }
            default: sample = sinf(2.0f * M_PI * freq * t); break;
        }
        samples[i] = (short)(sample * amp * 32767 * 0.5f);
    }

    SDL_AudioSpec spec{SDL_AUDIO_S16, 1, sampleRate};
    return MIX_LoadRawAudio(mixer_, samples.data(), samples.size() * sizeof(short), &spec);
}

SoundHandle AudioManager::loadSFX(const std::string& path, const std::string& name) {
    if (!initialized) return INVALID_SOUND;

    auto it = sfxMap.find(name);
    if (it != sfxMap.end()) return it->second;

    MIX_Audio* audio = MIX_LoadAudio(mixer_, path.c_str(), true);
    if (!audio) {
        lastError = std::string("Failed to load SFX '") + path + "': " + SDL_GetError();
        fprintf(stderr, "%s\n", lastError.c_str());
        return INVALID_SOUND;
    }

    SoundHandle handle = static_cast<SoundHandle>(sfxChunks.size());
    sfxChunks.push_back(audio);
    sfxMap[name] = handle;
    return handle;
}

SoundHandle AudioManager::loadMusic(const std::string& path) {
    if (!initialized) return INVALID_SOUND;

    MIX_Audio* music = MIX_LoadAudio(mixer_, path.c_str(), false);
    if (!music) {
        lastError = std::string("Failed to load music '") + path + "': " + SDL_GetError();
        fprintf(stderr, "%s\n", lastError.c_str());
        return INVALID_SOUND;
    }

    SoundHandle handle = static_cast<SoundHandle>(musicTracks.size());
    musicTracks.push_back(music);
    return handle;
}

SoundHandle AudioManager::playOnFreeTrack(SoundHandle sound, int loops, float gain, float pan) {
    cleanupFinishedChannels();

    int channel = getFreeChannel();
    if (channel == -1) return INVALID_SOUND;

    MIX_Track* track = tracks_[channel];
    MIX_StereoGains gains{
        pan < 0.0f ? 1.0f : 1.0f - pan,
        pan > 0.0f ? 1.0f : 1.0f + pan,
    };
    MIX_SetTrackAudio(track, sfxChunks[sound]);
    MIX_SetTrackGain(track, std::clamp(gain, 0.0f, 1.0f));
    MIX_SetTrackStereo(track, &gains);
    MIX_SetTrackLoops(track, loops);
    if (!MIX_PlayTrack(track, 0)) {
        lastError = std::string("MIX_PlayTrack failed: ") + SDL_GetError();
        return INVALID_SOUND;
    }

    activeChannels.push_back(channel);
    return channel;
}

SoundHandle AudioManager::playSFX(SoundHandle sound, int loops) {
    if (!initialized || sound < 0 || sound >= (int)sfxChunks.size()) {
        return INVALID_SOUND;
    }
    return playOnFreeTrack(sound, loops, masterVolume * sfxVolume, 0.0f);
}

SoundHandle AudioManager::playSFX(const std::string& name, int loops) {
    auto it = sfxMap.find(name);
    if (it == sfxMap.end()) {
        lastError = std::string("SFX '") + name + "' not found";
        return INVALID_SOUND;
    }
    return playSFX(it->second, loops);
}

void AudioManager::playMusic(SoundHandle music, int loops) {
    if (!initialized || music < 0 || music >= (int)musicTracks.size()) return;

    if (!musicTrack_) musicTrack_ = MIX_CreateTrack(mixer_);
    if (!musicTrack_) return;

    MIX_SetTrackAudio(musicTrack_, musicTracks[music]);
    MIX_SetTrackGain(musicTrack_, masterVolume * musicVolume);
    MIX_SetTrackLoops(musicTrack_, loops);
    MIX_PlayTrack(musicTrack_, 0);
}

void AudioManager::stopMusic() {
    if (musicTrack_) MIX_StopTrack(musicTrack_, 0);
}

void AudioManager::stopChannel(SoundHandle channel) {
    if (channel < 0 || channel >= (int)tracks_.size() || !tracks_[channel]) return;
    MIX_StopTrack(tracks_[channel], 0);
    auto it = std::find(activeChannels.begin(), activeChannels.end(), channel);
    if (it != activeChannels.end()) activeChannels.erase(it);
}

void AudioManager::stopAllSFX() {
    for (int channel : activeChannels) {
        if (channel >= 0 && channel < (int)tracks_.size() && tracks_[channel]) {
            MIX_StopTrack(tracks_[channel], 0);
        }
    }
    activeChannels.clear();
}

void AudioManager::setMasterVolume(float volume) {
    masterVolume = std::clamp(volume, 0.0f, 1.0f);
}

void AudioManager::setCategoryVolume(AudioCategory category, float volume) {
    volume = std::clamp(volume, 0.0f, 1.0f);
    switch (category) {
        case AudioCategory::SFX: sfxVolume = volume; break;
        case AudioCategory::MUSIC: musicVolume = volume; break;
        case AudioCategory::UI: uiVolume = volume; break;
    }
}

float AudioManager::getCategoryVolume(AudioCategory category) const {
    switch (category) {
        case AudioCategory::SFX: return sfxVolume;
        case AudioCategory::MUSIC: return musicVolume;
        case AudioCategory::UI: return uiVolume;
    }
    return 1.0f;
}

SoundHandle AudioManager::playSFXAt(SoundHandle sound, float x, float y, int loops) {
    if (!initialized || sound < 0 || sound >= (int)sfxChunks.size()) {
        return INVALID_SOUND;
    }

    // Vertical position affects volume
    float vertAttn = 1.0f - std::max(0.0f, y) * 0.3f;
    float gain = masterVolume * sfxVolume * std::clamp(vertAttn, 0.0f, 1.0f);
    return playOnFreeTrack(sound, loops, gain, std::clamp(x, -1.0f, 1.0f));
}

void AudioManager::computeSpatial(float dx, float dz, float& pan, float& volScale) {
    float dist = std::sqrt(dx * dx + dz * dz);
    if (dist < 1e-4f) {
        pan = 0.0f;
        volScale = 1.0f;
        return;
    }
    // Pan from the x component of the direction (sound straight ahead
    // pans center; to the side pans fully), volume falls off smoothly
    // so distant bots stay audible but clearly quieter.
    pan = std::clamp(dx / dist, -1.0f, 1.0f);
    volScale = 1.0f / (1.0f + dist * 0.035f);
}

SoundHandle AudioManager::playSFXAtWorld(SoundHandle sound, float x, float z,
                                         float listenerX, float listenerZ, int loops,
                                         float volumeScale) {
    if (!initialized || sound < 0 || sound >= (int)sfxChunks.size()) {
        return INVALID_SOUND;
    }

    float pan, volScale;
    computeSpatial(x - listenerX, z - listenerZ, pan, volScale);
    float extraScale = std::clamp(volumeScale, 0.0f, 1.0f);
    float gain = masterVolume * sfxVolume * volScale * extraScale;
    return playOnFreeTrack(sound, loops, gain, pan);
}

SoundHandle AudioManager::playSFXAtWorld(const std::string& name, float x, float z,
                                         float listenerX, float listenerZ, int loops,
                                         float volumeScale) {
    auto it = sfxMap.find(name);
    if (it == sfxMap.end()) {
        lastError = std::string("SFX '") + name + "' not found";
        return INVALID_SOUND;
    }
    return playSFXAtWorld(it->second, x, z, listenerX, listenerZ, loops, volumeScale);
}

bool AudioManager::isPlaying(SoundHandle channel) const {
    if (channel < 0 || channel >= (int)tracks_.size() || !tracks_[channel]) return false;
    return MIX_TrackPlaying(tracks_[channel]);
}

SoundHandle AudioManager::addGeneratedSound(MIX_Audio* audio, const std::string& name) {
    if (!audio) return INVALID_SOUND;
    SoundHandle handle = static_cast<SoundHandle>(sfxChunks.size());
    sfxChunks.push_back(audio);
    sfxMap[name] = handle;
    return handle;
}

void AudioManager::generateAllSounds() {
    addGeneratedSound(generateSound(2, 0.15f, 2000.0f, 200.0f, 0.8f), "shoot");
    addGeneratedSound(generateSound(2, 0.3f, 1000.0f, 100.0f, 0.9f), "lightning");
    addGeneratedSound(generateSound(2, 0.5f, 200.0f, 50.0f, 1.0f), "explosion");
    addGeneratedSound(generateSound(3, 0.08f, 800.0f, 200.0f, 0.7f), "hit");
    addGeneratedSound(generateSound(1, 0.2f, 400.0f, 800.0f, 0.6f), "kill");
    addGeneratedSound(generateSound(0, 0.3f, 300.0f, 1200.0f, 0.7f), "powerup");
    addGeneratedSound(generateSound(1, 1.0f, 200.0f, 600.0f, 0.9f), "boss_warning");
    addGeneratedSound(generateSound(1, 0.5f, 400.0f, 1000.0f, 0.7f), "wave_complete");
    addGeneratedSound(generateSound(0, 0.8f, 400.0f, 100.0f, 0.8f), "game_over");
    addGeneratedSound(generateSound(3, 0.05f, 1000.0f, 500.0f, 0.5f), "menu_click");
    addGeneratedSound(generateSound(1, 0.4f, 500.0f, 1500.0f, 0.7f), "upgrade");
    addGeneratedSound(generateSound(0, 0.5f, 400.0f, 2000.0f, 0.8f), "achievement");
    // Liquids (map mode, underwater.h): in/out splash, going under, the
    // gasp on coming up after drowning.
    addGeneratedSound(generateSound(4, 0.45f, 3500.0f, 300.0f, 0.8f), "splash");
    addGeneratedSound(generateSound(5, 0.6f, 500.0f, 500.0f, 0.6f), "underwater");
    addGeneratedSound(generateSound(6, 0.55f, 1800.0f, 900.0f, 0.7f), "gasp");

    auto handleOf = [&](const char* name) {
        auto it = sfxMap.find(name);
        return it == sfxMap.end() ? INVALID_SOUND : it->second;
    };
    sndShoot = handleOf("shoot");
    sndLightning = handleOf("lightning");
    sndExplosion = handleOf("explosion");
    sndHit = handleOf("hit");
    sndKill = handleOf("kill");
    sndPowerUp = handleOf("powerup");
    sndBossWarning = handleOf("boss_warning");
    sndWaveComplete = handleOf("wave_complete");
    sndGameOver = handleOf("game_over");
    sndMenuClick = handleOf("menu_click");
    sndUpgrade = handleOf("upgrade");
    sndAchievement = handleOf("achievement");
}

void AudioManager::playShoot() { if (sndShoot >= 0) playSFX(sndShoot); }
void AudioManager::playLightning() { if (sndLightning >= 0) playSFX(sndLightning); }
void AudioManager::playExplosion() { if (sndExplosion >= 0) playSFX(sndExplosion); }
void AudioManager::playHit() { if (sndHit >= 0) playSFX(sndHit); }
void AudioManager::playKill() { if (sndKill >= 0) playSFX(sndKill); }
void AudioManager::playPowerUp() { if (sndPowerUp >= 0) playSFX(sndPowerUp); }
void AudioManager::playBossWarning() { if (sndBossWarning >= 0) playSFX(sndBossWarning); }
void AudioManager::playWaveComplete() { if (sndWaveComplete >= 0) playSFX(sndWaveComplete); }
void AudioManager::playGameOver() { if (sndGameOver >= 0) playSFX(sndGameOver); }
void AudioManager::playMenuClick() { if (sndMenuClick >= 0) playSFX(sndMenuClick); }
void AudioManager::playUpgrade() { if (sndUpgrade >= 0) playSFX(sndUpgrade); }
void AudioManager::playAchievement() { if (sndAchievement >= 0) playSFX(sndAchievement); }
void AudioManager::playKillAt(float x, float z, float listenerX, float listenerZ) {
    if (sndKill >= 0) playSFXAtWorld(sndKill, x, z, listenerX, listenerZ);
}
void AudioManager::playExplosionAt(float x, float z, float listenerX, float listenerZ) {
    if (sndExplosion >= 0) playSFXAtWorld(sndExplosion, x, z, listenerX, listenerZ);
}
void AudioManager::playHitAt(float x, float z, float listenerX, float listenerZ) {
    if (sndHit >= 0) playSFXAtWorld(sndHit, x, z, listenerX, listenerZ);
}

int AudioManager::getFreeChannel() {
    for (int i = 0; i < (int)tracks_.size(); i++) {
        if (tracks_[i] && !MIX_TrackPlaying(tracks_[i])) return i;
    }
    return -1;
}

void AudioManager::cleanupFinishedChannels() {
    activeChannels.erase(
        std::remove_if(activeChannels.begin(), activeChannels.end(),
            [&](int ch) {
                return ch < 0 || ch >= (int)tracks_.size() || !tracks_[ch] ||
                       !MIX_TrackPlaying(tracks_[ch]);
            }),
        activeChannels.end());
}
