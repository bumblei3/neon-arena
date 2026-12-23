#pragma once
// music_generator.h - Procedural synthwave music for NeonArena
//
// A small 16-step sequencer driving a handful of synth voices, all
// generated in code (no audio files):
//   drums  kick (pitch-swept sine), snare (noise + tone), closed/open hats
//   bass   two detuned saws through a resonant low-pass with filter envelope
//   arp    pulse wave over the current chord, through a stereo ping-pong delay
//   pad    the chord on detuned saws, spread left/right, slow low-pass sweep
// Each scene has its own tempo, 4-bar chord progression and patterns;
// intensity (0..1, fed from AudioPolish) brings hats and arp in and opens
// the filters. Scene changes fade out, switch on the bar line and fade in.
// The kick ducks bass and pad (sidechain pumping).
#include <SDL3/SDL.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

enum class MusicScene {
    MENU,
    GAMEPLAY,
    BOSS,
    GAME_OVER
};

class MusicGenerator {
public:
    MusicGenerator();
    ~MusicGenerator();

    bool init(int sampleRate = 44100);
    void shutdown();

    void playScene(MusicScene scene);
    void stop();
    void setVolume(float vol);
    void setIntensity(float intensity);
    // A nuke goes off: down to a quarter at once, back over about a second.
    void dip() { dipAsked_ = true; }

    bool isPlaying() const { return playing; }
    MusicScene getCurrentScene() const { return currentScene; }
    float getVolume() const { return volume; }
    float getIntensity() const { return intensity; }

    // Render interleaved stereo samples (used by the audio-stream
    // callback below and directly by unit tests).
    void renderSamples(int16_t* buffer, int stereoFrames);

    // Note frequency calculation (MIDI note to Hz)
    float getNoteFrequency(int midiNote);

    // One scene's arrangement. Patterns are 16-step bitmasks (bit i =
    // 16th note i of the bar). Public for the tests.
    struct SceneDef {
        float bpm;
        int chordRoot[4];        // MIDI root of each bar's chord (bass octave)
        bool chordMinor[4];      // minor or major triad
        uint16_t kick, snare, hat, openHat;
        uint16_t bass, bassOctave;  // bass hits; hits played an octave up
        int arpEvery;            // arp note every N 16ths (0 = no arp)
        float drumLevel, bassLevel, arpLevel, padLevel;
        float bassCutoff;        // Hz, before envelope and intensity
    };
    static const SceneDef& sceneDef(MusicScene scene);

    // Arrangement: the 4-bar phrases of a scene follow a cycle of sections
    // (gameplay and boss: verse, verse, chorus, chorus, breakdown, verse,
    // chorus, lift = 32 bars), each on its own chord progression; the
    // breakdown drops kick, bass and snare and builds back up with a snare
    // roll. Progression 0 is the SceneDef's. Public for the tests.
    enum Section { VERSE, CHORUS, BREAKDOWN, LIFT };
    struct Progression { int root[4]; bool minor[4]; };
    struct Phrase { Section section; int prog; };
    static Phrase phraseAt(MusicScene scene, int bar);
    static const Progression& progression(MusicScene scene, int prog);

private:
    static MusicGenerator* instance_;

    void synthesize(int16_t* buffer, int stereoFrames);
    void loadScene(MusicScene scene);
    void triggerStep();
    float noise();

    MusicScene currentScene = MusicScene::MENU;     // what the game asked for last
    std::atomic<int> targetScene{(int)MusicScene::MENU};
    MusicScene activeScene = MusicScene::MENU;      // what the audio thread plays
    std::atomic<float> volume{0.7f};
    std::atomic<float> intensity{0.5f};
    std::atomic<bool> playing{false};
    std::atomic<bool> dipAsked_{false};
    float dipHold_ = 0.0f, dipGain_ = 1.0f;  // seconds left down, smoothed gain
    SDL_AudioStream* stream_ = nullptr;

    static void streamCallback(void* userdata, SDL_AudioStream* stream,
                               int additional_amount, int total_amount);

    int sampleRate = 44100;
    const SceneDef* def_ = nullptr;
    float samplesPerStep = 0.0f;
    float stepCounter = 0.0f;
    int step = 0;          // 16th within the bar
    int bar = 0;           // bars since the scene started
    float sceneFade = 0.0f;  // 0..1 scene gain (fades on scene changes)
    bool fadingOut = false;
    uint32_t rng = 0x9E3779B9u;

    // Smoothed per-sample intensity, so layer changes never click.
    float smoothIntensity = 0.5f;
    Phrase phrase_{VERSE, 0};      // the bar's section (triggerStep)
    float breakdownMix = 0.0f;     // 0..1, smoothed: pad up in a breakdown

    // Drums
    float kickPhase = 0, kickEnv = 0, kickPitch = 0;
    float snareEnv = 0, snareTone = 0, snarePhase = 0;
    float hatEnv = 0, hatDecay = 0.99f;
    float hatLp = 0, snareLp = 0;

    // Bass
    float bassPhaseA = 0, bassPhaseB = 0, bassFreq = 55.0f;
    float bassEnv = 0, bassAmp = 0, bassFilterEnv = 0;
    float bassLow = 0, bassBand = 0;   // state-variable filter

    // Arp
    float arpPhase = 0, arpFreq = 440.0f, arpEnv = 0, arpAmp = 0, arpLp = 0;
    int arpIndex = 0;
    std::vector<float> delayL, delayR;
    int delayPos = 0, delayLen = 1;

    // Pad (3 chord notes x left/right oscillator)
    float padPhase[6] = {0, 0, 0, 0, 0, 0};
    float padFreq[3] = {110.0f, 130.8f, 164.8f};
    float padLpL = 0, padLpR = 0, padLfo = 0;
    int chordNotes[3] = {57, 60, 64};  // current triad, MIDI (pad octave)
};
