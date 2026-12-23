// sfx_synth.h - Synthesized sound effects (pure, no SDL)
//
// Every effect is built from layers (a short transient for the attack,
// a tonal body, a noise or ring tail) instead of one sine sweep. Output
// is mono 16-bit at kRate; AudioManager loads it with MIX_LoadRawAudio.
// Deterministic: the same name always renders the same samples.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace SfxSynth {

constexpr int kRate = 44100;
constexpr float kBeamStep = 0.2f;  // seconds between two starts of a lightning stretch

// Every effect render() knows, in load order.
const std::vector<std::string>& names();

// Mono samples for one effect; empty for an unknown name.
std::vector<int16_t> render(const std::string& name);

}  // namespace SfxSynth
