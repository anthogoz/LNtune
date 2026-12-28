// LNtune - AGPL-3.0-only
#include "lntune/PitchAnalyzer.h"
#include <cmath>

namespace lntune {

void PitchAnalyzer::prepare (double sampleRate)
{
    dec.prepare (sampleRate);
    const double r = dec.outputRate();
    mpm.prepare (r, lowestHz, highestHz);
    hop = (int) std::lround (r * 0.0025);
    tracker.prepare (r, r / hop, highestHz);
    ring.prepare ((int) (r * 0.25));
    reset();
}

void PitchAnalyzer::reset() noexcept
{
    dec.reset();
    tracker.reset();
    ring.clear();
    count = 0;
    hopLeft = hop;
}

void PitchAnalyzer::setFast (bool fast) noexcept
{
    mpm.configure (fast ? lowestHzFast : lowestHz);
    tracker.reset();
}

bool PitchAnalyzer::push (float x, PitchFrame& frame) noexcept
{
    float y;
    if (! dec.push (x, y)) return false;
    ring.write (count++, y);
    if (--hopLeft > 0) return false;
    hopLeft = hop;

    const int W = mpm.windowLength();
    PitchCandidate c[MpmDetector::maxCandidates];
    const int found = mpm.analyse (ring.at (count - W), c);
    const auto res = tracker.process (c, found, mpm.rms());
    frame.time = (double) (count - W) * dec.factor() + timeOffset() + 0.5 * (W - 1) * dec.factor();
    frame.voiced = res.voiced;
    frame.clarity = res.clarity;
    frame.rms = mpm.rms();
    frame.hz = res.voiced ? (float) (dec.outputRate() / res.period) : 0.0f;
    return true;
}

} // namespace lntune
