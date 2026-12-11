#include "core/perf_profiler.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <chrono>

bool PerfProfiler::recording = false;
bool PerfProfiler::frameInProgress = false;
PerfProfiler::FrameMetrics PerfProfiler::frames[MAX_FRAMES];
int PerfProfiler::frameCount = 0;
int PerfProfiler::writeIndex = 0;
long long PerfProfiler::lastFrameStartUs = 0;
uint32_t PerfProfiler::currentFrameIndex = 0;
long long PerfProfiler::sectionStart[8] = {0};
uint32_t PerfProfiler::sectionActive = 0;
char PerfProfiler::sectionNames[8][32] = {{0}};
int PerfProfiler::sectionCount = 0;
bool PerfProfiler::ringBuffer = false;

static long long nowMicros() {
    return (long long)std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

void PerfProfiler::Histogram::add(float ms) {
    int bucket = (int)(ms / bucketWidth);
    if (bucket < 0) bucket = 0;
    if (bucket >= NUM_BUCKETS) bucket = NUM_BUCKETS - 1;
    buckets[bucket]++;
    totalFrames++;
}

void PerfProfiler::Histogram::print() {
    printf("\n=== Frame Time Histogram ===\n");
    int maxCount = 0;
    for (int i = 0; i < NUM_BUCKETS; i++) {
        if (buckets[i] > maxCount) maxCount = buckets[i];
    }
    if (maxCount == 0) maxCount = 1;
    
    for (int i = 0; i < NUM_BUCKETS; i++) {
        float ms = bucketToMs(i);
        int barLen = (int)((float)buckets[i] / maxCount * 40);
        printf("%6.2f ms |", ms);
        for (int j = 0; j < barLen; j++) printf("#");
        printf(" %d\n", buckets[i]);
    }
    printf("===========================\n");
}

void PerfProfiler::Summary::print() {
    printf("\n=== Performance Summary ===\n");
    printf("  Avg FPS:      %.1f  (frames shown per second)\n", avgFps);
    printf("  Min FPS:      %.1f\n", minFps);
    printf("  Max FPS:      %.1f\n", maxFps);
    printf("  Avg Frame:    %.2f ms  (frame to frame)\n", avgFrameMs);
    printf("  P99 Frame:    %.2f ms\n", p99FrameMs);
    printf("  Avg Work:     %.2f ms  (update + render, without the pacing wait)\n", avgWorkMs);
    printf("  Avg Draws:    %.0f\n", avgDrawCalls);
    printf("  Total Frames: %u\n", totalFrames);
    printf("  Total Draws:  %u\n", totalDrawCalls);
    printf("==========================\n");
}

void PerfProfiler::beginFrame() {
    if (!recording) return;
    if (frameInProgress) return; // Already in a frame

    const long long nowUs = nowMicros();
    int idx = writeIndex;
    frames[idx].intervalMs = lastFrameStartUs ? (float)(nowUs - lastFrameStartUs) / 1000.0f : -1.0f;
    lastFrameStartUs = nowUs;
    frames[idx].frameIndex = currentFrameIndex++;
    frames[idx].totalMs = 0;
    frames[idx].gameLogicMs = 0;
    frames[idx].renderMs = 0;
    frames[idx].gpuWaitMs = 0;
    frames[idx].presentMs = 0;
    frames[idx].drawCalls = 0;
    frames[idx].triangleCount = 0;
    frames[idx].fps = 0;
    frameInProgress = true;
}

void PerfProfiler::endFrame() {
    if (!recording) return;
    if (!frameInProgress) return; // No matching beginFrame
    
    int idx = writeIndex;

    // Auto-close sections left open by early returns (menu/pause/game-over
    // branches in Game::render call endFrame without endSection).
    for (int i = 0; i < sectionCount; i++) {
        if (sectionActive & (1 << i)) {
            endSection(sectionNames[i]);
        }
    }

    // Calculate total
    frames[idx].totalMs = frames[idx].gameLogicMs + frames[idx].renderMs + 
                          frames[idx].gpuWaitMs + frames[idx].presentMs;
    frames[idx].fps = frames[idx].intervalMs > 0 ? 1000.0f / frames[idx].intervalMs : 0.0f;

    writeIndex = (writeIndex + 1) % MAX_FRAMES;
    if (frameCount < MAX_FRAMES) frameCount++;
    frameInProgress = false;
}

void PerfProfiler::beginSection(const char* name) {
    if (!recording) return;

    int idx = -1;
    for (int i = 0; i < 8; i++) {
        if (!(sectionActive & (1 << i))) { idx = i; break; }
    }
    if (idx < 0) return;
    strncpy(sectionNames[idx], name, 31);
    sectionNames[idx][31] = 0;
    sectionStart[idx] = (long long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    sectionActive |= (1 << idx);
    if (idx + 1 > sectionCount) sectionCount = idx + 1;
}

void PerfProfiler::endSection(const char* name) {
    if (!recording) return;
    
    for (int i = 0; i < sectionCount; i++) {
        if (strcmp(sectionNames[i], name) == 0) {
            long long now = (long long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            float elapsed = (float)(now - sectionStart[i]) / 1000.0f;
            
            // Add to current frame
            if (frameInProgress) {
                int idx = writeIndex;
                if (strcmp(name, "game") == 0) frames[idx].gameLogicMs += elapsed;
                else if (strcmp(name, "render") == 0) frames[idx].renderMs += elapsed;
                else if (strcmp(name, "gpu") == 0) frames[idx].gpuWaitMs += elapsed;
                else if (strcmp(name, "present") == 0) frames[idx].presentMs += elapsed;
            }
            
            sectionActive &= ~(1 << i);
            break;
        }
    }
}

void PerfProfiler::addDrawCalls(uint32_t count, uint32_t triangles) {
    if (!recording || !frameInProgress) return;
    int idx = writeIndex;
    frames[idx].drawCalls += count;
    frames[idx].triangleCount += triangles;
}

PerfProfiler::Summary PerfProfiler::computeSummary() {
    Summary s = {};
    if (frameCount == 0) return s;
    
    // FPS and frame times from the wall-clock interval between frames (the
    // pacing wait included): that is what the screen shows. They used to
    // come from the work time alone, so a paced 60 Hz game read ~390 FPS.
    // Frames without an interval (the first) are left out of those.
    static float allFrames[MAX_FRAMES];
    double intervalSum = 0, workSum = 0;
    float minFps = 0, maxFps = 0;
    int nInterval = 0;
    uint32_t totalDraws = 0;

    for (int i = 0; i < frameCount; i++) {
        workSum += frames[i].totalMs;
        totalDraws += frames[i].drawCalls;
        if (frames[i].intervalMs < 0.0f) continue;
        intervalSum += frames[i].intervalMs;
        if (nInterval == 0 || frames[i].fps < minFps) minFps = frames[i].fps;
        if (nInterval == 0 || frames[i].fps > maxFps) maxFps = frames[i].fps;
        allFrames[nInterval++] = frames[i].intervalMs;
    }

    s.avgWorkMs = (float)(workSum / frameCount);
    s.avgFrameMs = nInterval ? (float)(intervalSum / nInterval) : 0.0f;
    s.avgFps = (s.avgFrameMs > 0.0f) ? 1000.0f / s.avgFrameMs : 0.0f;
    s.minFps = minFps;
    s.maxFps = maxFps;
    s.totalFrames = currentFrameIndex;
    s.totalDrawCalls = totalDraws;
    s.avgDrawCalls = (float)totalDraws / frameCount;

    // P99 frame time
    if (nInterval) {
        std::sort(allFrames, allFrames + nInterval);
        int p99Idx = (int)(nInterval * 0.99f);
        if (p99Idx >= nInterval) p99Idx = nInterval - 1;
        s.p99FrameMs = allFrames[p99Idx];
    }
    
    return s;
}

void PerfProfiler::computeHistogram(Histogram& hist) {
    hist.bucketWidth = Histogram::MAX_MS / Histogram::NUM_BUCKETS;
    hist.totalFrames = 0;
    memset(hist.buckets, 0, sizeof(hist.buckets));
    
    for (int i = 0; i < frameCount; i++) {
        if (frames[i].intervalMs >= 0.0f) hist.add(frames[i].intervalMs);
    }
}

void PerfProfiler::printReport() {
    Summary s = computeSummary();
    s.print();
}

void PerfProfiler::printHistogram() {
    Histogram hist;
    computeHistogram(hist);
    hist.print();
}

void PerfProfiler::reset() {
    frameCount = 0;
    writeIndex = 0;
    lastFrameStartUs = 0;
    currentFrameIndex = 0;
    sectionActive = 0;
    sectionCount = 0;
    frameInProgress = false;
}
