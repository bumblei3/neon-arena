#include "audio/sfx_synth.h"
#include <cmath>
#include <algorithm>
#include <functional>

namespace SfxSynth {
namespace {

constexpr float kTwoPi = 6.28318530718f;

// Small render context: a buffer, a deterministic noise source and
// helpers that add one layer at a time.
struct Buf {
    std::vector<float> s;
    uint32_t rng;
    explicit Buf(float seconds, uint32_t seed) : s((size_t)(seconds * kRate), 0.0f), rng(seed | 1u) {}
    int n() const { return (int)s.size(); }
    float noise() {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float)(rng & 0xFFFFFF) / 8388608.0f - 1.0f;
    }
};

inline float expDecay(float t, float seconds) { return std::exp(-t / seconds); }
inline float attackRamp(float t, float seconds) { return t >= seconds ? 1.0f : t / seconds; }
inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
inline float midiHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

// Tone with an exponential pitch glide from f0 to f1 over `glide` seconds.
// wave: 0 sine, 1 saw-ish (3 harmonics), 2 square-ish (odd harmonics), 3 triangle
void tone(Buf& b, float start, float f0, float f1, float glide, float amp, float decay,
          int wave = 0, float attack = 0.002f) {
    float phase = 0.0f;
    const int s0 = (int)(start * kRate);
    for (int i = s0; i < b.n(); i++) {
        const float t = (float)(i - s0) / kRate;
        const float k = glide > 0.0f ? std::fmin(1.0f, t / glide) : 1.0f;
        const float f = f0 * std::pow(f1 / f0, k);
        phase += f / kRate;
        if (phase >= 1.0f) phase -= 1.0f;
        const float x = kTwoPi * phase;
        float v;
        switch (wave) {
            case 1: v = std::sin(x) + 0.5f * std::sin(2 * x) + 0.33f * std::sin(3 * x); v *= 0.6f; break;
            case 2: v = std::sin(x) + 0.33f * std::sin(3 * x) + 0.2f * std::sin(5 * x); v *= 0.75f; break;
            case 3: v = 1.0f - 4.0f * std::fabs(phase - 0.5f); break;
            default: v = std::sin(x); break;
        }
        b.s[(size_t)i] += v * amp * expDecay(t, decay) * attackRamp(t, attack);
    }
}

// Noise through a one-pole low-pass whose cutoff glides c0 -> c1 (Hz),
// optionally high-passed (hp = true keeps only what the low-pass removes).
void noise(Buf& b, float start, float c0, float c1, float glide, float amp, float decay,
           bool hp = false, float attack = 0.001f) {
    float lp = 0.0f;
    const int s0 = (int)(start * kRate);
    for (int i = s0; i < b.n(); i++) {
        const float t = (float)(i - s0) / kRate;
        const float k = glide > 0.0f ? std::fmin(1.0f, t / glide) : 1.0f;
        const float c = lerp(c0, c1, k);
        const float a = std::fmin(1.0f, kTwoPi * c / kRate);
        const float nz = b.noise();
        lp += a * (nz - lp);
        const float v = hp ? (nz - lp) : lp * 1.8f;
        b.s[(size_t)i] += v * amp * expDecay(t, decay) * attackRamp(t, attack);
    }
}

// Plays a short ascending/descending note sequence (bell-ish sine+octave).
void notes(Buf& b, std::initializer_list<float> midi, float gap, float amp, float decay, int wave = 0) {
    float t = 0.0f;
    for (float m : midi) {
        tone(b, t, midiHz(m), midiHz(m), 0.0f, amp, decay, wave);
        tone(b, t, midiHz(m + 12), midiHz(m + 12), 0.0f, amp * 0.25f, decay * 0.6f, 0);
        t += gap;
    }
}

// Normalizes to `peak` (0..1) and converts; a 2 ms fade-out avoids a click.
std::vector<int16_t> finish(Buf& b, float peak) {
    float m = 0.0f;
    for (float v : b.s) m = std::fmax(m, std::fabs(v));
    const float g = m > 0.0f ? peak / m : 0.0f;
    const int fade = std::min(b.n(), kRate / 500);
    std::vector<int16_t> out((size_t)b.n());
    for (int i = 0; i < b.n(); i++) {
        float v = b.s[(size_t)i] * g;
        if (i >= b.n() - fade) v *= (float)(b.n() - 1 - i) / (float)fade;
        out[(size_t)i] = (int16_t)std::lround(std::fmax(-1.0f, std::fmin(1.0f, v)) * 32767.0f);
    }
    return out;
}

// Soft saturation: evens out the peaks, so the body sounds denser and
// louder at the same peak level.
void drive(Buf& b, float amount) {
    float m = 0.0f;
    for (float v : b.s) m = std::fmax(m, std::fabs(v));
    if (m <= 0.0f) return;
    for (float& v : b.s) v = std::tanh(v / m * amount);
}

// One stretch of the lightning beam. AudioManager starts one every
// kBeamStep seconds while the gun fires; the fades of neighbours overlap
// and the hum (60 / 120 Hz) fits kBeamStep in whole cycles, so a held
// trigger is one steady beam. The seeds differ: no repeating pattern.
std::vector<int16_t> beam(uint32_t seed) {
    constexpr float fade = 0.08f;
    Buf b(kBeamStep + fade, seed);
    tone(b, 0, 60, 60, 0, 0.55f, 100.0f, 1);
    tone(b, 0, 120, 120, 0, 0.3f, 100.0f, 2);
    noise(b, 0, 260, 260, 0, 1.6f, 100.0f);
    Buf c(kBeamStep + fade, seed + 100);
    noise(c, 0, 1400, 1400, 0, 1.0f, 100.0f);
    noise(c, 0, 5000, 5000, 0, 0.35f, 100.0f, true);
    float gate = 0.0f, level = 0.0f;
    int hold = 0;
    for (int i = 0; i < b.n(); i++) {
        if (hold-- <= 0) {
            gate = c.noise() > 0.1f ? 1.0f : 0.1f;
            hold = 200 + (int)((c.noise() + 1.0f) * 500);
        }
        level += (gate - level) * 0.03f;
        const float t = (float)i / kRate;
        const float win = std::fmin(1.0f, std::fmin(t, kBeamStep + fade - t) / fade);
        b.s[(size_t)i] = std::tanh((b.s[(size_t)i] + c.s[(size_t)i] * level * 0.8f) * 0.9f) * win;
    }
    return finish(b, 0.6f);
}

struct Def {
    const char* name;
    std::function<std::vector<int16_t>()> make;
};

const std::vector<Def>& defs() {
    static const std::vector<Def> d = {
        // --- Weapons ---
        {"rail", [] {   // Arena railgun: crack, deep punch, short zap, low tail
            Buf b(0.8f, 11);
            noise(b, 0, 9000, 2000, 0.03f, 0.7f, 0.010f, true);
            tone(b, 0, 190, 52, 0.09f, 1.3f, 0.15f);
            tone(b, 0, 95, 46, 0.2f, 0.5f, 0.22f);
            noise(b, 0, 2600, 180, 0.25f, 0.7f, 0.14f);
            tone(b, 0, 1500, 140, 0.16f, 0.35f, 0.08f, 1);
            tone(b, 0, 590, 590, 0, 0.06f, 0.2f);
            drive(b, 1.8f);
            return finish(b, 0.85f);
        }},
        {"sniper", [] {  // Ghost sniper: hard crack, deep thump, rolling tail
            Buf b(0.7f, 12);
            noise(b, 0, 12000, 3000, 0.02f, 1.0f, 0.008f, true);
            tone(b, 0, 150, 42, 0.12f, 0.9f, 0.12f);
            noise(b, 0.01f, 1800, 250, 0.5f, 0.45f, 0.22f);
            return finish(b, 0.85f);
        }},
        {"plasma", [] {  // plasma: a round, low "whump" with a little fizz
            Buf b(0.34f, 13);
            tone(b, 0, 260, 62, 0.09f, 1.2f, 0.10f);
            tone(b, 0, 620, 150, 0.09f, 0.35f, 0.05f, 3);
            noise(b, 0, 1800, 250, 0.12f, 0.5f, 0.06f);
            noise(b, 0, 5000, 2500, 0.05f, 0.15f, 0.02f, true);
            drive(b, 1.6f);
            return finish(b, 0.7f);
        }},
        {"lightning", [] { return beam(14); }},  // lightning gun: see beam()
        {"lightning2", [] { return beam(15); }},
        {"lightning3", [] { return beam(17); }},
        {"lightning_start", [] {  // the beam strikes: snap and thump over its fade-in
            Buf b(0.22f, 43);
            noise(b, 0, 7000, 2500, 0.03f, 0.6f, 0.012f, true);
            tone(b, 0, 170, 58, 0.07f, 1.0f, 0.07f);
            noise(b, 0, 2000, 300, 0.1f, 0.5f, 0.05f);
            return finish(b, 0.6f);
        }},
        {"explosion", [] {  // boom: sub drop, low-passed rumble, debris crackle
            Buf b(1.1f, 16);
            tone(b, 0, 90, 32, 0.35f, 1.0f, 0.35f);
            noise(b, 0, 3500, 120, 0.6f, 0.9f, 0.32f);
            noise(b, 0, 9000, 6000, 0.1f, 0.35f, 0.03f, true);
            noise(b, 0.08f, 2500, 800, 0.4f, 0.15f, 0.25f, true);
            return finish(b, 0.9f);
        }},
        {"nuke", [] {  // Nuclear Blast, Tac Nuke: crack, a deep double punch, long rumble
            Buf b(1.95f, 44);
            noise(b, 0, 9000, 1500, 0.05f, 0.8f, 0.025f, true);
            tone(b, 0, 210, 44, 0.16f, 1.4f, 0.35f);
            tone(b, 0.09f, 120, 40, 0.5f, 1.2f, 0.65f, 0, 0.02f);
            tone(b, 0.09f, 180, 62, 0.6f, 0.35f, 0.5f, 1, 0.02f);
            noise(b, 0, 3000, 140, 0.7f, 1.1f, 0.45f);
            noise(b, 0.12f, 500, 110, 1.2f, 1.3f, 0.7f, false, 0.05f);
            drive(b, 2.2f);
            for (int i = 0; i < b.n(); i++)  // the drive lifts the tail: fade it out
                b.s[(size_t)i] *= std::fmin(1.0f, (float)(b.n() - i) / (0.7f * kRate));
            return finish(b, 0.97f);
        }},
        // --- Hits and kills ---
        {"hit", [] {  // hit marker: short bright tick
            Buf b(0.07f, 17);
            tone(b, 0, 2100, 1700, 0.03f, 0.8f, 0.018f, 3);
            noise(b, 0, 8000, 5000, 0.02f, 0.3f, 0.006f, true);
            return finish(b, 0.5f);
        }},
        {"kill", [] {  // kill: heavy crunch, then a low two-note confirm
            Buf b(0.5f, 18);
            tone(b, 0, 180, 48, 0.1f, 1.3f, 0.13f);
            noise(b, 0, 4000, 300, 0.15f, 0.9f, 0.07f);
            tone(b, 0.05f, midiHz(72), midiHz(72), 0, 0.16f, 0.09f, 3);
            tone(b, 0.12f, midiHz(79), midiHz(79), 0, 0.18f, 0.14f, 3);
            drive(b, 1.7f);
            return finish(b, 0.8f);
        }},
        {"player_hurt", [] {  // taking damage: dull punch and a buzz
            Buf b(0.28f, 19);
            tone(b, 0, 190, 70, 0.12f, 0.9f, 0.08f, 1);
            noise(b, 0, 1500, 300, 0.15f, 0.6f, 0.07f);
            tone(b, 0, 58, 58, 0, 0.35f, 0.12f, 2);
            return finish(b, 0.75f);
        }},
        {"heartbeat", [] {  // low health: lub-dub
            Buf b(0.55f, 20);
            tone(b, 0, 72, 48, 0.08f, 1.0f, 0.07f, 0, 0.006f);
            noise(b, 0, 300, 120, 0.1f, 0.3f, 0.05f);
            tone(b, 0.2f, 64, 44, 0.08f, 0.75f, 0.08f, 0, 0.006f);
            return finish(b, 0.7f);
        }},
        // --- Movement ---
        {"footstep", [] {  // soft thud with a little grit
            Buf b(0.09f, 21);
            tone(b, 0, 120, 70, 0.05f, 0.7f, 0.025f);
            noise(b, 0, 2500, 700, 0.05f, 0.5f, 0.02f);
            return finish(b, 0.32f);
        }},
        {"jump", [] {  // push off: short rising whoosh
            Buf b(0.18f, 22);
            noise(b, 0, 600, 3500, 0.15f, 0.7f, 0.07f, false, 0.02f);
            tone(b, 0, 140, 260, 0.1f, 0.25f, 0.05f);
            return finish(b, 0.35f);
        }},
        {"land", [] {  // landing: heavier thud
            Buf b(0.16f, 23);
            tone(b, 0, 110, 45, 0.08f, 0.9f, 0.05f);
            noise(b, 0, 2000, 300, 0.1f, 0.6f, 0.035f);
            return finish(b, 0.5f);
        }},
        // --- Game flow and UI ---
        {"powerup", [] {
            Buf b(0.42f, 24);
            notes(b, {72, 76, 79, 84}, 0.06f, 0.5f, 0.12f, 3);
            noise(b, 0, 6000, 9000, 0.3f, 0.08f, 0.15f, true);
            return finish(b, 0.55f);
        }},
        {"boss_warning", [] {  // two-tone alarm, three times, over a low drone
            Buf b(1.4f, 25);
            for (int k = 0; k < 6; k++)
                tone(b, k * 0.22f, k % 2 ? 330.0f : 440.0f, k % 2 ? 330.0f : 440.0f, 0, 0.5f, 0.12f, 1, 0.01f);
            tone(b, 0, 55, 52, 1.4f, 0.6f, 0.9f, 1, 0.05f);
            return finish(b, 0.75f);
        }},
        {"jugg_windup", [] {  // Juggernaut charge tell: engine revving up for the wind-up
            Buf b(1.2f, 31);
            tone(b, 0, 45, 140, 1.1f, 0.7f, 2.0f, 1, 0.05f);
            tone(b, 0, 90, 280, 1.1f, 0.25f, 2.0f, 2, 0.05f);
            noise(b, 0, 300, 2500, 1.1f, 0.15f, 2.0f, false, 0.2f);
            return finish(b, 0.7f);
        }},
        {"jugg_slam", [] {  // Juggernaut ends a charge: heavy thud and a ringing daze
            Buf b(1.0f, 32);
            tone(b, 0, 110, 35, 0.25f, 1.0f, 0.3f, 0, 0.001f);
            noise(b, 0, 1800, 150, 0.3f, 0.6f, 0.2f);
            tone(b, 0.05f, 1320, 1250, 0.9f, 0.12f, 0.5f, 3);
            tone(b, 0.05f, 1760, 1700, 0.9f, 0.08f, 0.45f, 3);
            return finish(b, 0.8f);
        }},
        {"hive_summon", [] {  // Hive tell: a swelling buzz that bursts into chirps
            Buf b(1.3f, 33);
            for (float f : {110.0f, 113.5f, 220.5f})
                tone(b, 0, f, f * 1.5f, 1.0f, 0.25f, 3.0f, 1, 0.8f);
            noise(b, 0, 800, 3000, 1.0f, 0.1f, 3.0f, false, 0.8f);
            for (int k = 0; k < 4; k++)
                tone(b, 1.0f + k * 0.05f, 1800.0f + 300.0f * k, 2600.0f + 300.0f * k, 0.04f, 0.2f, 0.05f, 3);
            return finish(b, 0.65f);
        }},
        {"melee_near", [] {  // a melee bot closing in out of view: a low snarl rushing up
            Buf b(0.45f, 41);
            tone(b, 0, 70, 120, 0.35f, 0.8f, 0.4f, 1, 0.04f);
            tone(b, 0, 140, 230, 0.35f, 0.3f, 0.35f, 2, 0.04f);
            noise(b, 0, 400, 1600, 0.35f, 0.35f, 0.3f, false, 0.08f);
            return finish(b, 0.7f);
        }},
        {"enemy_shot", [] {  // a bot fires: a dull, distant thump, under the player's weapons
            Buf b(0.28f, 42);
            tone(b, 0, 340, 95, 0.1f, 0.8f, 0.07f, 0, 0.001f);
            tone(b, 0, 900, 300, 0.12f, 0.3f, 0.05f, 2, 0.001f);
            noise(b, 0, 1500, 350, 0.15f, 0.4f, 0.05f);
            return finish(b, 0.45f);
        }},
        {"wave_complete", [] {  // major arpeggio up with sparkle
            Buf b(0.8f, 26);
            notes(b, {72, 76, 79, 84, 88}, 0.07f, 0.45f, 0.25f, 3);
            noise(b, 0.25f, 7000, 9000, 0.3f, 0.06f, 0.2f, true);
            return finish(b, 0.6f);
        }},
        {"game_over", [] {  // slow minor fall
            Buf b(1.5f, 27);
            notes(b, {69, 65, 62, 57}, 0.22f, 0.5f, 0.45f, 1);
            tone(b, 0, 55, 41, 1.2f, 0.4f, 0.7f, 1, 0.05f);
            return finish(b, 0.7f);
        }},
        {"menu_click", [] {
            Buf b(0.05f, 28);
            tone(b, 0, 1500, 1200, 0.03f, 0.8f, 0.012f, 3);
            return finish(b, 0.35f);
        }},
        {"upgrade", [] {  // rising sweep into a chime
            Buf b(0.55f, 29);
            tone(b, 0, 300, 1200, 0.18f, 0.4f, 0.12f, 2, 0.01f);
            notes(b, {84, 91}, 0.09f, 0.4f, 0.2f, 3);
            return finish(b, 0.55f);
        }},
        {"achievement", [] {  // bell chord
            Buf b(1.0f, 30);
            for (float m : {76.0f, 80.0f, 83.0f, 88.0f}) {
                tone(b, 0, midiHz(m), midiHz(m), 0, 0.35f, 0.45f);
                tone(b, 0, midiHz(m) * 2.76f, midiHz(m) * 2.76f, 0, 0.08f, 0.15f);  // bell partial
            }
            return finish(b, 0.6f);
        }},
    };
    return d;
}

}  // namespace

const std::vector<std::string>& names() {
    static const std::vector<std::string> n = [] {
        std::vector<std::string> v;
        for (const auto& d : defs()) v.push_back(d.name);
        return v;
    }();
    return n;
}

std::vector<int16_t> render(const std::string& name) {
    for (const auto& d : defs())
        if (name == d.name) return d.make();
    return {};
}

}  // namespace SfxSynth
