#pragma once
// The player's log (2026-12-23): 8 specials in 227 Arena waves, none in 64
// Ghost waves. When things get tight the HUD names the one special that
// helps right now, for a moment and not again for a while.
//
// Pure rules (no SDL/GL): unit-tested in tests/test_special_tips.

namespace SpecialTips {

enum Tip { NONE, BLAST, SHIELD, EMP, CLOAK };

constexpr float kNear = 10.0f;        // a bot this close counts
constexpr float kLowHealth = 0.35f;   // share of the maximum
constexpr int kArenaCrowd = 4;
constexpr int kGhostCrowd = 3;
constexpr float kShow = 2.5f;         // s on screen
constexpr float kGap = 20.0f;         // s from one tip to the next

// crowdReady: Blast / EMP can be used now; saveReady: Shield / Cloak can.
inline Tip pick(bool ghost, int nearBots, float healthShare, bool crowdReady, bool saveReady) {
    if (nearBots <= 0) return NONE;
    if (healthShare < kLowHealth) {
        if (saveReady) return ghost ? CLOAK : SHIELD;
        if (crowdReady) return ghost ? EMP : BLAST;
    }
    if (nearBots >= (ghost ? kGhostCrowd : kArenaCrowd) && crowdReady) return ghost ? EMP : BLAST;
    return NONE;
}

struct State {
    Tip tip = NONE;
    float show = 0.0f, gap = 0.0f;
    void update(Tip now, float dt) {
        if (gap > 0.0f) gap -= dt;
        if (show > 0.0f) {
            show -= dt;
            if (now == NONE && show > 0.4f) show = 0.4f;  // used, or the moment has passed
            if (show <= 0.0f) tip = NONE;
        } else if (now != NONE && gap <= 0.0f) {
            tip = now;
            show = kShow;
            gap = kGap;
        }
    }
};

}  // namespace SpecialTips
