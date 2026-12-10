// screenshot.h - Save the frame as PNG (dev aid: --screenshot <file.png>).
//
// writePngRgb is CPU-only (unit-tested); saveGlScreenshot reads the
// default framebuffer's back buffer, so call it before the swap.
#pragma once
#include <string>
#include <vector>

// RGB8 pixels, top row first. False on a bad size or an IO error.
bool writePngRgb(const std::string& path, int w, int h,
                 const std::vector<unsigned char>& rgbTopDown);

// Back buffer of the current GL context (w x h pixels) to a PNG.
bool saveGlScreenshot(const std::string& path, int w, int h);
