#pragma once
// Revenant's reverb on 16-bit delay lines. Define TB_PREDELAY_S first.
#include "juce_audio_basics/juce_audio_basics.h"
#include "DSP/Utilities/TBInterpolation.h"
namespace Tweakbench { BBI float readHermiteCircular(const std::S16* d, int n, float pos) noexcept {
    int i = (int) pos; const float f = pos - (float) i; int a = i - 1, b = i, c = i + 1, e = i + 2; if (a < 0) a += n; if (b >= n) b -= n; if (c >= n) c -= n; if (e >= n) e -= n;
    return hermite4((float) d[a], (float) d[b], (float) d[c], (float) d[e], f); } }
#include "DSP/Effects/TBDattorroReverb.h"
