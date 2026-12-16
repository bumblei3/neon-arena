// test_tutorial.cpp - Tutorial step logic (tutorial.h)
#include <cstdio>
#include <string>
#include "../src/ui/tutorial.h"

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

using namespace Tutorial;
static const float DT = 1.0f / 60.0f;

// Runs frames until the "done" pause is over; returns the action of the
// frame that entered the next step.
static Action finishPause(State& s, const Frame& f) {
    Action a = Action::None;
    for (int i = 0; i < 200 && s.cleared > 0.0f; i++) a = s.update(f, DT);
    return a;
}

static bool asciiUpper(const std::string& t) {
    for (char c : t) if ((unsigned char)c > 127 || (c >= 'a' && c <= 'z')) return false;
    return true;
}

int main() {
    printf("\n=== Tutorial Tests ===\n");
    State s;
    Frame f;
    TEST("starts_at_look", s.step == Step::Look && s.number() == 1 && !s.done());

    // Look: needs LOOK_NEEDED rad in total; progress shows on the bar.
    f.lookDelta = 0.5f;
    s.update(f, DT);
    TEST("look_progress", s.fraction() > 0.19f && s.fraction() < 0.21f && s.cleared == 0.0f);
    for (int i = 0; i < 10 && s.cleared == 0.0f; i++) s.update(f, DT);
    TEST("look_complete_shows_check", s.step == Step::Look && s.cleared > 0.0f);
    f.lookDelta = 0.0f;
    TEST("check_pause_then_move", finishPause(s, f) == Action::None && s.step == Step::Move);

    // Move: distance walked.
    f.moveDelta = 0.1f;
    for (int i = 0; i < 100 && s.cleared == 0.0f; i++) s.update(f, DT);
    TEST("move_complete_after_6_units", s.cleared > 0.0f);
    f.moveDelta = 0.0f;
    finishPause(s, f);
    TEST("then_jump", s.step == Step::Jump);

    // Jump: being airborne once.
    s.update(f, DT);
    TEST("jump_waits", s.cleared == 0.0f);
    f.airborne = true;
    s.update(f, DT);
    f.airborne = false;
    TEST("jump_complete", s.cleared > 0.0f);
    // Entering Railgun spawns its target.
    TEST("railgun_spawns_target", finishPause(s, f) == Action::SpawnRailTarget &&
                                  s.step == Step::Railgun && s.spawned);

    // A kill with another weapon does not count: new target, hint.
    f.botsAlive = false;
    f.kills = 1;
    TEST("wrong_weapon_respawns", s.update(f, DT) == Action::SpawnRailTarget && s.wrongWeapon &&
                                  s.cleared == 0.0f);
    f.botsAlive = true;
    s.update(f, DT);
    f.railKills = 1;
    f.kills = 2;
    f.botsAlive = false;
    s.update(f, DT);
    TEST("railgun_kill_completes", s.cleared > 0.0f);
    TEST("lightning_spawns_close_target", finishPause(s, f) == Action::SpawnLightningTarget &&
                                          s.step == Step::Lightning && !s.wrongWeapon);
    // Rail kills from earlier do not complete the lightning step.
    f.botsAlive = true;
    s.update(f, DT);
    TEST("old_kills_do_not_count", s.cleared == 0.0f);
    f.lightningKills = 1;
    f.kills = 3;
    f.botsAlive = false;
    s.update(f, DT);
    TEST("lightning_kill_completes", s.cleared > 0.0f);

    TEST("behind_spawns_attacker", finishPause(s, f) == Action::SpawnAttackerBehind &&
                                   s.step == Step::Behind);
    Keys k;
    const std::string before = text(s, 0, false, k);
    f.botsAlive = true;
    f.tookHit = true;
    s.update(f, DT);
    f.tookHit = false;
    TEST("hit_switches_to_arc_text", s.hitSeen && text(s, 0, false, k) != before &&
                                     text(s, 0, false, k).find("ARC") != std::string::npos);
    TEST("behind_waits_for_kill", s.cleared == 0.0f);
    f.kills = 4;
    f.botsAlive = false;
    s.update(f, DT);
    TEST("behind_kill_completes", s.cleared > 0.0f);
    finishPause(s, f);
    TEST("then_specials", s.step == Step::Specials);

    // Specials: only a use after entering the step counts.
    s.update(f, DT);
    TEST("specials_wait", s.cleared == 0.0f);
    f.specialsUsed = 1;
    s.update(f, DT);
    TEST("special_use_completes", s.cleared > 0.0f);
    finishPause(s, f);
    TEST("done", s.done() && s.step == Step::Done);
    TEST("done_stays_done", s.update(f, DT) == Action::None && s.done());

    // A special used before the specials step does not skip it.
    State s2;
    Frame g;
    g.specialsUsed = 3;
    s2.skipTo(Step::Specials, g);
    s2.update(g, DT);
    TEST("earlier_specials_do_not_count", s2.step == Step::Specials && s2.cleared == 0.0f);

    // skipTo returns the step's spawn (scene option --tutorial-step).
    State s3;
    TEST("skip_to_behind_spawns", s3.skipTo(Step::Behind, Frame()) == Action::SpawnAttackerBehind &&
                                  s3.step == Step::Behind);

    // Texts: both languages, every step, non-empty ASCII upper case, and
    // the key names the player has bound.
    bool allOk = true, padOk = true;
    for (int st = 0; st <= (int)Step::Done; st++) {
        State t;
        t.skipTo((Step)st, Frame());
        for (int line = 0; line < 2; line++)
            for (bool de : {false, true}) {
                std::string x = text(t, line, de, k);
                if (x.empty() || !asciiUpper(x)) allOk = false;
                Keys pad = k;
                pad.pad = true;
                x = text(t, line, de, pad);
                if (x.empty() || !asciiUpper(x) || x.find("MAUS") != std::string::npos || x.find("MOUSE") != std::string::npos ||
                    x.find("CLICK") != std::string::npos || x.find("ENTER:") != std::string::npos) padOk = false;
            }
    }
    TEST("texts_ascii_upper_both_languages", allOk);
    TEST("pad_texts_name_no_mouse_or_keys", padOk);
    Keys custom;
    custom.weapon1 = "q";
    custom.move = "up left down right";
    State r;
    r.skipTo(Step::Railgun, Frame());
    State m;
    m.skipTo(Step::Move, Frame());
    TEST("texts_use_bound_keys", text(r, 0, false, custom).find("(Q)") != std::string::npos &&
                                 text(m, 0, true, custom).find("UP LEFT DOWN RIGHT") != std::string::npos);
    State w;
    w.skipTo(Step::Lightning, Frame());
    w.wrongWeapon = true;
    TEST("wrong_weapon_hint", text(w, 1, false, k).find("SWITCH WITH 2") != std::string::npos);

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
