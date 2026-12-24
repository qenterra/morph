#pragma once
#include "../model.h"

namespace morph::dsp {
// Exposed to numerical tests, not DAW parameters.
inline constexpr int fftSize = 2048;
inline constexpr int hopSize = 512;
inline constexpr float maximumStretch = 4.0f;
inline constexpr int loopFade = 240;   // 5 ms at the model rate
Audio alignSecondary(const Audio& source, int targetFrames, Timing, const Cancel&);
}
