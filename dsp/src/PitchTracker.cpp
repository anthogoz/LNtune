// LNtune - AGPL-3.0-only
#include "lntune/PitchTracker.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace lntune {

namespace {
constexpr float silenceRms = 0.0006f;      // environ -64 dBFS
}

void PitchTracker::prepare (double analysisRate, double framesPerSecond, double highestHz, const Tuning& t) noexcept
{
    tune = t;
    tauMinLog = (float) std::log2 (analysisRate / highestHz);
    const auto perFrame = (float) (100.0 / framesPerSecond);   // couts exprimes pour 10 ms
    jumpCost = tune.jumpCost / perFrame;
    voicingCost = tune.voicingCost / perFrame;
    reset();
}

void PitchTracker::reset() noexcept
{
    prev[0] = {};
    prevCount = 1;   // l'etat 0 est toujours "non voise"
}

PitchTracker::Result PitchTracker::process (const PitchCandidate* c, int count, float rms) noexcept
{
    std::array<State, maxStates> cur {};
    const bool silent = rms < silenceRms;

    float base = std::numeric_limits<float>::max();
    for (int j = 0; j < prevCount; ++j) base = std::min (base, prev[(size_t) j].cost);

    float bestU = prev[0].cost;
    for (int j = 1; j < prevCount; ++j) bestU = std::min (bestU, prev[(size_t) j].cost + voicingCost);
    cur[0].cost = bestU - base - (silent ? 2.0f : tune.unvoicedStrength);

    float topFlat = 0;
    for (int i = 0; i < count; ++i) topFlat = std::max (topFlat, c[i].flat);

    int n = 1, best = 0;
    for (int i = 0; i < count && n < maxStates; ++i)
    {
        const float lp = std::log2 (c[i].period);
        float trans = prev[0].cost + voicingCost;
        for (int j = 1; j < prevCount; ++j)
            trans = std::min (trans, prev[(size_t) j].cost + jumpCost * std::abs (lp - prev[(size_t) j].logPeriod));
        auto& s = cur[(size_t) n];
        s.logPeriod = lp;
        s.cost = trans - base - (c[i].clarity - tune.flatWeight * (topFlat - c[i].flat) - tune.octaveBias * (lp - tauMinLog));
        if (s.cost < cur[(size_t) best].cost) best = n;
        ++n;
    }
    prev = cur;
    prevCount = n;
    if (best == 0) return {};
    return { c[best - 1].period, c[best - 1].clarity, true };
}

} // namespace lntune
