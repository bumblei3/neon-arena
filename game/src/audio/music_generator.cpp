#include "audio/music_generator.h"
#include "audio/audio_polish.h"
#include <cmath>
#include <cstring>

namespace {
constexpr float kTwoPi = 6.28318530718f;

// Band-limited step correction for saw/pulse oscillators (removes most
// of the aliasing fizz of naive waveforms at high notes).
inline float polyBlep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float sawWave(float phase, float dt) { return 2.0f * phase - 1.0f - polyBlep(phase, dt); }
inline float pulseWave(float phase, float dt, float width) {
    float v = phase < width ? 1.0f : -1.0f;
    v += polyBlep(phase, dt);
    float p2 = phase - width; if (p2 < 0.0f) p2 += 1.0f;
    v -= polyBlep(p2, dt);
    return v;
}
inline void advance(float& phase, float inc) { phase += inc; if (phase >= 1.0f) phase -= 1.0f; }
inline float decayCoef(float seconds, int sr) { return std::exp(-1.0f / (seconds * (float)sr)); }
inline float softClip(float x) { return x / (1.0f + std::fabs(x)) * 1.6f; }
inline float midiHz(int note) { return 440.0f * std::pow(2.0f, (note - 69) / 12.0f); }
inline bool bit(uint16_t mask, int step) { return (mask >> step) & 1u; }

// Bitmask helper: steps given as a string of 16 chars, 'x' = hit.
constexpr uint16_t pat(const char* s) {
    uint16_t m = 0;
    for (int i = 0; i < 16 && s[i]; i++) if (s[i] == 'x') m |= (uint16_t)(1u << i);
    return m;
}

//                              bpm   chord roots (bass)  minor?
const MusicGenerator::SceneDef kMenu = {
    96.0f, {45, 41, 48, 43}, {true, false, false, false},   // Am F C G
    pat("x.......x......."), pat("........x......."),
    pat("..x...x...x...x."), pat("................"),
    pat("x.....x...x....."), pat("......x........."),
    4, 0.9f, 1.1f, 0.8f, 1.5f, 380.0f};
const MusicGenerator::SceneDef kGameplay = {
    124.0f, {38, 46, 41, 48}, {true, false, false, false},  // Dm Bb F C
    pat("x...x...x...x..."), pat("....x.......x..."),
    pat("..x...x...x...x."), pat("..............x."),
    pat("x.xxx.xxx.xxx.xx"), pat("..x...x...x...x."),
    2, 1.0f, 1.0f, 0.75f, 0.7f, 520.0f};
const MusicGenerator::SceneDef kBoss = {
    140.0f, {36, 44, 41, 43}, {true, false, true, false},    // Cm Ab Fm G
    pat("x...x...x...x.x."), pat("....x.......x..x"),
    pat("xxxxxxxxxxxxxxxx"), pat("..x.......x....."),
    pat("xxxxxxxxxxxxxxxx"), pat("...x...x...x...x"),
    1, 1.1f, 1.05f, 0.7f, 0.6f, 700.0f};
const MusicGenerator::SceneDef kGameOver = {
    72.0f, {45, 41, 38, 40}, {true, false, true, false},     // Am F Dm E
    pat("x..............."), pat("................"),
    pat("................"), pat("................"),
    pat("x.......x......."), pat("................"),
    4, 0.8f, 1.1f, 0.7f, 2.0f, 260.0f};
}  // namespace

MusicGenerator* MusicGenerator::instance_ = nullptr;

const MusicGenerator::SceneDef& MusicGenerator::sceneDef(MusicScene scene) {
    switch (scene) {
        case MusicScene::GAMEPLAY: return kGameplay;
        case MusicScene::BOSS: return kBoss;
        case MusicScene::GAME_OVER: return kGameOver;
        case MusicScene::MENU: default: return kMenu;
    }
}

MusicGenerator::MusicGenerator() {
    instance_ = this;
}

MusicGenerator::~MusicGenerator() {
    shutdown();
    instance_ = nullptr;
}

float MusicGenerator::getNoteFrequency(int midiNote) {
    return midiHz(midiNote);
}

bool MusicGenerator::init(int sr) {
    sampleRate = sr > 0 ? sr : 44100;
    // Ping-pong delay for the arp: up to 1 s per side.
    delayL.assign(sampleRate, 0.0f);
    delayR.assign(sampleRate, 0.0f);
    loadScene(MusicScene::MENU);
    sceneFade = 1.0f;
    playing = true;

    // Open the output stream (skipped when SDL audio was never
    // initialized, e.g. in unit tests — renderSamples still works).
    if (SDL_WasInit(SDL_INIT_AUDIO)) {
        SDL_AudioSpec spec{SDL_AUDIO_S16, 2, sampleRate};
        stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                            &MusicGenerator::streamCallback, this);
        if (stream_) SDL_ResumeAudioStreamDevice(stream_);
    }
    return true;
}

void MusicGenerator::shutdown() {
    playing = false;
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
}

void MusicGenerator::playScene(MusicScene scene) {
    currentScene = scene;
    targetScene = (int)scene;   // the audio thread fades over on its side
}

void MusicGenerator::stop() {
    playing = false;
}

void MusicGenerator::setVolume(float vol) {
    volume = (vol < 0.0f) ? 0.0f : ((vol > 1.0f) ? 1.0f : vol);
}

void MusicGenerator::setIntensity(float value) {
    intensity = (value < 0.0f) ? 0.0f : ((value > 1.0f) ? 1.0f : value);
}

void MusicGenerator::loadScene(MusicScene scene) {
    activeScene = scene;
    def_ = &sceneDef(scene);
    samplesPerStep = (float)sampleRate * 60.0f / def_->bpm / 4.0f;
    // Dotted-8th echo for the arp, the classic synthwave delay.
    delayLen = (int)(samplesPerStep * 3.0f);
    if (delayLen >= (int)delayL.size()) delayLen = (int)delayL.size() - 1;
    if (delayLen < 1) delayLen = 1;
    step = -1;
    bar = 0;
    stepCounter = samplesPerStep;  // first sample triggers step 0
    arpIndex = 0;
}

float MusicGenerator::noise() {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (float)(rng & 0xFFFFFF) / 8388608.0f - 1.0f;
}

void MusicGenerator::triggerStep() {
    step++;
    if (step >= 16) { step = 0; bar++; }
    const SceneDef& d = *def_;
    const int chord = bar % 4;
    const float in = smoothIntensity;

    if (step == 0) {
        // New bar: the pad moves to this bar's chord (pad octave = bass + 12/24)
        const int root = d.chordRoot[chord] + 12;
        chordNotes[0] = root + 12;
        chordNotes[1] = root + 12 + (d.chordMinor[chord] ? 3 : 4);
        chordNotes[2] = root + 12 + 7;
        for (int i = 0; i < 3; i++) padFreq[i] = midiHz(chordNotes[i]);
    }

    // The last bar of each 4-bar phrase ends in a snare fill once the
    // action picks up.
    const bool fill = (chord == 3) && step >= 12 && in > 0.45f && d.snare;

    if (bit(d.kick, step)) { kickEnv = 1.0f; kickPitch = 1.0f; kickPhase = 0.0f; }
    if (bit(d.snare, step) || fill) {
        snareEnv = fill && !bit(d.snare, step) ? 0.55f + 0.1f * (step - 12) : 1.0f;
        snareTone = snareEnv;
    }
    if (bit(d.openHat, step) && in > 0.35f) { hatEnv = 0.8f; hatDecay = decayCoef(0.16f, sampleRate); }
    else if (bit(d.hat, step)) { hatEnv = (step % 4 == 2) ? 0.8f : 0.5f; hatDecay = decayCoef(0.035f, sampleRate); }

    if (bit(d.bass, step)) {
        bassFreq = midiHz(d.chordRoot[chord] + (bit(d.bassOctave, step) ? 12 : 0));
        bassEnv = 1.0f;
        bassFilterEnv = 1.0f;
    }

    if (d.arpEvery > 0 && step % d.arpEvery == 0) {
        // Up through the triad and its octave; every other phrase goes down.
        static const int up[6] = {0, 1, 2, 3, 4, 5};
        static const int down[6] = {5, 4, 3, 2, 1, 0};
        const int* order = ((bar / 4) % 2 == 0) ? up : down;
        const int k = order[arpIndex % 6];
        const int note = chordNotes[k % 3] + 12 * (k / 3);
        arpFreq = midiHz(note);
        arpEnv = 1.0f;
        arpIndex++;
    }
}

void MusicGenerator::renderSamples(int16_t* buffer, int stereoFrames) {
    if (!buffer || stereoFrames <= 0) return;
    if (playing && def_) {
        synthesize(buffer, stereoFrames);
    } else {
        std::memset(buffer, 0, stereoFrames * 2 * sizeof(int16_t));
    }
    AudioPolish::processReverb(buffer, stereoFrames);
}

void MusicGenerator::streamCallback(void* userdata, SDL_AudioStream* stream,
                                    int additional_amount, int total_amount) {
    (void)total_amount;
    auto* gen = static_cast<MusicGenerator*>(userdata);
    if (!gen || additional_amount <= 0) return;

    const int frames = additional_amount / (int)sizeof(int16_t) / 2;
    if (frames <= 0) return;
    thread_local std::vector<int16_t> buf;
    buf.assign(frames * 2, 0);
    gen->renderSamples(buf.data(), frames);
    SDL_PutAudioStreamData(stream, buf.data(), additional_amount);
}

void MusicGenerator::synthesize(int16_t* buffer, int stereoFrames) {
    const float sr = (float)sampleRate;
    const float inv = 1.0f / sr;
    const float vol = volume.load();
    const float targetIn = intensity.load();
    const MusicScene wanted = (MusicScene)targetScene.load();

    // Per-buffer coefficients
    const float kickDecay = decayCoef(0.32f, sampleRate);
    const float kickPitchDecay = decayCoef(0.035f, sampleRate);
    const float snareDecay = decayCoef(0.13f, sampleRate);
    const float snareToneDecay = decayCoef(0.05f, sampleRate);
    const float bassDecay = decayCoef(0.30f, sampleRate);
    const float bassFiltDecay = decayCoef(0.12f, sampleRate);
    const float arpDecay = decayCoef(0.14f, sampleRate);
    const float attack = 1.0f - decayCoef(0.003f, sampleRate);  // 3 ms de-click
    const float fadeStep = inv / 0.45f;                           // 0.45 s scene fades
    const float inSmooth = 1.0f - decayCoef(0.25f, sampleRate);

    for (int i = 0; i < stereoFrames; i++) {
        // Scene changes: fade out, switch on silence, fade back in.
        if (wanted != activeScene && !fadingOut) fadingOut = true;
        if (fadingOut) {
            sceneFade -= fadeStep;
            if (sceneFade <= 0.0f) {
                sceneFade = 0.0f;
                fadingOut = false;
                loadScene(wanted);
            }
        } else if (sceneFade < 1.0f) {
            sceneFade += fadeStep;
            if (sceneFade > 1.0f) sceneFade = 1.0f;
        }

        smoothIntensity += inSmooth * (targetIn - smoothIntensity);
        const float in = smoothIntensity;
        const SceneDef& d = *def_;

        stepCounter += 1.0f;
        if (stepCounter >= samplesPerStep) {
            stepCounter -= samplesPerStep;
            triggerStep();
        }

        // --- Drums ---
        const float kickFreq = 44.0f + 120.0f * kickPitch;
        advance(kickPhase, kickFreq * inv);
        const float kick = std::sin(kTwoPi * kickPhase) * kickEnv;
        kickEnv *= kickDecay;
        kickPitch *= kickPitchDecay;

        const float n = noise();
        snareLp += 0.35f * (n - snareLp);
        advance(snarePhase, 185.0f * inv);
        const float snare = (n - snareLp) * snareEnv * 0.8f + std::sin(kTwoPi * snarePhase) * snareTone * 0.5f;
        snareEnv *= snareDecay;
        snareTone *= snareToneDecay;

        hatLp += 0.6f * (n - hatLp);
        const float hat = (n - hatLp) * hatEnv;
        hatEnv *= hatDecay;

        // Sidechain: the kick pushes bass and pad down.
        const float duck = 1.0f - 0.55f * kickEnv;

        // --- Bass: two detuned saws, resonant low-pass with envelope ---
        const float bdtA = bassFreq * inv, bdtB = bassFreq * 1.006f * inv;
        advance(bassPhaseA, bdtA);
        advance(bassPhaseB, bdtB);
        const float bassOsc = 0.5f * (sawWave(bassPhaseA, bdtA) + sawWave(bassPhaseB, bdtB));
        bassAmp += attack * (bassEnv - bassAmp);
        bassEnv *= bassDecay;
        float cutoff = d.bassCutoff * (0.8f + 0.6f * in) + 1600.0f * bassFilterEnv * (0.4f + 0.6f * in);
        if (cutoff > sr * 0.2f) cutoff = sr * 0.2f;
        bassFilterEnv *= bassFiltDecay;
        const float f = 2.0f * std::sin(3.14159265f * cutoff * inv);
        const float q = 0.45f;  // lower = more resonance
        bassLow += f * bassBand;
        const float high = bassOsc - bassLow - q * bassBand;
        bassBand += f * high;
        const float bass = bassLow * bassAmp;

        // --- Arp: pulse wave, low-passed, into the ping-pong delay ---
        const float adt = arpFreq * inv;
        advance(arpPhase, adt);
        padLfo += 0.11f * inv;
        if (padLfo >= 1.0f) padLfo -= 1.0f;
        const float width = 0.3f + 0.15f * std::sin(kTwoPi * padLfo * 3.0f);
        arpAmp += attack * (arpEnv - arpAmp);
        arpEnv *= arpDecay;
        arpLp += (0.12f + 0.25f * in) * (pulseWave(arpPhase, adt, width) - arpLp);
        const float arp = arpLp * arpAmp;

        // --- Pad: the chord on detuned saws, left and right apart ---
        float padL = 0.0f, padR = 0.0f;
        for (int v = 0; v < 3; v++) {
            const float dtL = padFreq[v] * 0.9965f * inv, dtR = padFreq[v] * 1.0035f * inv;
            advance(padPhase[v * 2], dtL);
            advance(padPhase[v * 2 + 1], dtR);
            padL += sawWave(padPhase[v * 2], dtL);
            padR += sawWave(padPhase[v * 2 + 1], dtR);
        }
        const float padCut = 0.035f + 0.02f * std::sin(kTwoPi * padLfo) + 0.03f * in;
        padLpL += padCut * (padL - padLpL);
        padLpR += padCut * (padR - padLpR);

        // --- Layer levels: intensity brings hats and arp in ---
        const float drumGain = d.drumLevel * (0.55f + 0.45f * in);
        const float hatGain = d.drumLevel * (0.1f + 0.9f * in);
        const float arpGain = d.arpLevel * (0.25f + 0.75f * in);
        const float bassGain = d.bassLevel * (0.8f + 0.2f * in);
        const float padGain = d.padLevel;

        // Ping-pong delay (arp only)
        const int rp = (delayPos + (int)delayL.size() - delayLen) % (int)delayL.size();
        const float echoL = delayL[rp], echoR = delayR[rp];
        delayL[delayPos] = arp * arpGain * 0.5f + echoR * 0.42f;
        delayR[delayPos] = echoL * 0.42f;
        delayPos = (delayPos + 1) % (int)delayL.size();

        const float center = kick * 0.85f * drumGain + snare * 0.32f * drumGain + bass * 0.42f * bassGain * duck;
        float left = center + hat * 0.16f * hatGain + arp * 0.16f * arpGain + echoL * 0.5f
                     + padLpL * 0.075f * padGain * duck;
        float right = center + hat * 0.12f * hatGain + arp * 0.13f * arpGain + echoR * 0.5f
                      + padLpR * 0.075f * padGain * duck;

        // 0.5: background level under the effects (gameplay ~-17 dBFS RMS;
        // the old generator sat around -35 dBFS and was barely audible).
        const float g = vol * sceneFade * 0.5f;
        left = softClip(left * g);
        right = softClip(right * g);
        if (left > 1.0f) left = 1.0f; else if (left < -1.0f) left = -1.0f;
        if (right > 1.0f) right = 1.0f; else if (right < -1.0f) right = -1.0f;
        buffer[i * 2] = static_cast<int16_t>(left * 32767.0f);
        buffer[i * 2 + 1] = static_cast<int16_t>(right * 32767.0f);
    }
}
