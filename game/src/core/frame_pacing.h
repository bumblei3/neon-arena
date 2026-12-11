// frame_pacing.h - FPS cap option and the frame pacing it implies (pure, testable)
#pragma once
#include <cmath>

// Options-menu FPS cap steps; 0 = AUTO (follow the monitor's refresh rate).
constexpr int kFpsCapSteps[] = {0, 60, 120, 144, 240};
constexpr int kFpsCapStepCount = sizeof(kFpsCapSteps) / sizeof(kFpsCapSteps[0]);

// Next / previous step from the current value (unknown values snap to AUTO).
inline int stepFpsCap(int current, int dir) {
    int idx = 0;
    for (int i = 0; i < kFpsCapStepCount; i++)
        if (kFpsCapSteps[i] == current) idx = i;
    idx = (idx + dir % kFpsCapStepCount + kFpsCapStepCount) % kFpsCapStepCount;
    return kFpsCapSteps[idx];
}

// A loaded value is kept only if it is one of the steps.
inline int sanitizeFpsCap(int value) {
    for (int s : kFpsCapSteps) if (s == value) return value;
    return 0;
}

struct FramePacing {
    float hz;     // frames per second the loop paces to
    bool vsync;   // swap interval 1 (true) or 0
};

// monitorHz <= 0 means unknown (falls back to 60). AUTO and caps at or
// above the monitor rate pace to the monitor with VSync, as before. A cap
// below it paces by timer with VSync off: with VSync on, a 60 cap on a
// 200 Hz panel would wait for the next refresh after every frame and
// show them for an uneven number of refreshes (judder).
inline FramePacing framePacing(float monitorHz, int cap) {
    float mon = monitorHz > 0.0f ? monitorHz : 60.0f;
    mon = std::fmax(30.0f, std::fmin(240.0f, mon));
    if (cap <= 0 || (float)cap >= mon - 0.5f) return {mon, true};
    return {(float)cap, false};
}
