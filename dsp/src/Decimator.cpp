// LNtune - AGPL-3.0-only
#include "lntune/Decimator.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace lntune {

void Decimator::prepare (double sampleRate)
{
    D = std::max (1, (int) std::floor (sampleRate / 22050.0 + 0.01));
    outRate = sampleRate / D;
    half = D == 1 ? 0 : 8 * D;
    const int len = 2 * half + 1;
    taps.assign ((size_t) len, 1.0f);
    if (D > 1)
    {
        const double fc = 0.42 / D;
        double sum = 0;
        std::vector<double> t ((size_t) len);
        for (int i = 0; i < len; ++i)
        {
            const double x = i - half;
            const double sinc = x == 0 ? 2 * fc : std::sin (2 * std::numbers::pi * fc * x) / (std::numbers::pi * x);
            const double w = 0.42 + 0.5 * std::cos (std::numbers::pi * x / (half + 1)) + 0.08 * std::cos (2 * std::numbers::pi * x / (half + 1));
            t[(size_t) i] = sinc * w;
            sum += t[(size_t) i];
        }
        for (int i = 0; i < len; ++i) taps[(size_t) i] = (float) (t[(size_t) i] / sum);
    }
    hpCoef = (float) std::exp (-2.0 * std::numbers::pi * 30.0 / sampleRate);
    ring.prepare (len + 1);
    reset();
}

void Decimator::reset() noexcept
{
    phase = 0; pos = 0; hpState = hpPrev = 0;
    ring.clear();
}

bool Decimator::push (float x, float& y) noexcept
{
    // Coupe-continu doux : le decalage DC fausse l'autocorrelation.
    hpState = hpCoef * (hpState + x - hpPrev);
    hpPrev = x;
    ring.write (pos, hpState);
    ++pos;
    if (++phase < D) return false;
    phase = 0;
    const int len = 2 * half + 1;
    const float* s = ring.at (pos - len);
    const float* h = taps.data();
    float acc = 0;
    for (int i = 0; i < len; ++i) acc += s[i] * h[i];
    y = acc;
    return true;
}

} // namespace lntune
