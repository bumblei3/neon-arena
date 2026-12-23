// audio_manager.h - Audio management
#pragma once
#include <SDL3_mixer/SDL_mixer.h>
#include <string>
#include <vector>
#include <unordered_map>

enum class AudioCategory {
    SFX,
    MUSIC,
    UI
};

using SoundHandle = int;
constexpr SoundHandle INVALID_SOUND = -1;

class AudioManager {
public:
    AudioManager();
    ~AudioManager();

    bool init();
    void shutdown();

    // Sound loading
    SoundHandle loadSFX(const std::string& path, const std::string& name);
    SoundHandle loadMusic(const std::string& path);

    // Playback
    SoundHandle playSFX(SoundHandle sound, int loops = 0);
    SoundHandle playSFX(const std::string& name, int loops = 0);
    void stopMusic();
    void stopAllSFX();

    // Volume control (0.0 to 1.0)
    void setMasterVolume(float volume);
    void setCategoryVolume(AudioCategory category, float volume);
    float getMasterVolume() const { return masterVolume; }
    float getCategoryVolume(AudioCategory category) const;

    // Spatial audio - pan based on relative position (-1 to 1)

    // World-space spatial audio: pan/volScale from the sound position
    // relative to the listener. Pure math, unit-testable without SDL.
    // dx/dz are world units (sound minus listener); pan < 0 = left.
    // listenerYaw: where the player looks (Entity::yaw; 0 faces -z). The
    // pan used to follow world x whatever the view: a kill ahead of a
    // player facing east came from the right. Behind is a little quieter.
    static void computeSpatial(float dx, float dz, float& pan, float& volScale, float listenerYaw = 0.0f);
    void setListenerYaw(float yaw) { listenerYaw_ = yaw; }
    SoundHandle playSFXAtWorld(SoundHandle sound, float x, float z,
                               float listenerX, float listenerZ, int loops = 0,
                               float volumeScale = 1.0f);
    SoundHandle playSFXAtWorld(const std::string& name, float x, float z,
                               float listenerX, float listenerZ, int loops = 0,
                               float volumeScale = 1.0f);

    bool isPlaying(SoundHandle channel) const;
    const char* getLastError() const { return lastError.c_str(); }

    // Procedural sound generation
    MIX_Audio* generateSound(int type, float duration, float freqStart, float freqEnd, float amplitude);
    void generateAllSounds();

    // Convenience play methods for procedural sounds
    void playLightning();
    void playExplosion();
    void playNuke();  // call before the kills: it stands in for their sounds
    void playHit();
    void playPowerUp();
    void playBossWarning();
    void playWaveComplete();
    void playGameOver();
    void playMenuClick();
    void playUpgrade();
    void playAchievement();
    // Positional variants (world position + listener position)
    void playKillAt(float x, float z, float listenerX, float listenerZ);
    void playExplosionAt(float x, float z, float listenerX, float listenerZ);
    void playNukeAt(float x, float z, float listenerX, float listenerZ);
    void playHitAt(float x, float z, float listenerX, float listenerZ);

private:
    std::unordered_map<std::string, SoundHandle> sfxMap;
    std::vector<MIX_Audio*> sfxChunks;
    std::vector<MIX_Audio*> musicTracks;
    std::vector<int> activeChannels;
    MIX_Mixer* mixer_ = nullptr;
    std::vector<MIX_Track*> tracks_;
    MIX_Track* musicTrack_ = nullptr;

    // Procedural sound handles
    SoundHandle sndLightning[3] = {INVALID_SOUND, INVALID_SOUND, INVALID_SOUND};
    SoundHandle sndLightningStart = INVALID_SOUND;
    uint64_t beamAt_ = 0;  // SDL_GetTicks of the last lightning stretch
    int beamNext_ = 0;
    SoundHandle sndExplosion = INVALID_SOUND;
    SoundHandle sndNuke = INVALID_SOUND;
    uint64_t killsMutedUntil_ = 0;  // SDL_GetTicks
    SoundHandle sndHit = INVALID_SOUND;
    SoundHandle sndKill = INVALID_SOUND;
    SoundHandle sndPowerUp = INVALID_SOUND;
    SoundHandle sndBossWarning = INVALID_SOUND;
    SoundHandle sndWaveComplete = INVALID_SOUND;
    SoundHandle sndGameOver = INVALID_SOUND;
    SoundHandle sndMenuClick = INVALID_SOUND;
    SoundHandle sndUpgrade = INVALID_SOUND;
    SoundHandle sndAchievement = INVALID_SOUND;

    float masterVolume = 1.0f;
    float listenerYaw_ = 0.0f;  // setListenerYaw, once a frame
    float sfxVolume = 1.0f;
    float musicVolume = 0.7f;
    float uiVolume = 1.0f;

    std::string lastError;
    bool initialized = false;

    SoundHandle addGeneratedSound(MIX_Audio* audio, const std::string& name);
    SoundHandle playOnFreeTrack(SoundHandle sound, int loops, float gain, float pan);
    int getFreeChannel();
    void cleanupFinishedChannels();
};

extern AudioManager* g_audio;
