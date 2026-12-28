// LNtune - AGPL-3.0-only
#include "lntune/PitchDetector.h"
#include <algorithm>
#include <cmath>

namespace lntune {

void MpmDetector::prepare (double rate, double lowestHz, double highestHz)
{
    fs = rate;
    fHigh = highestHz;
    const int maxTau = (int) std::ceil (rate / lowestHz) + 2;
    int order = 1;
    while ((1 << order) < 3 * maxTau + 8) ++order;
    fft.prepare (order);
    const auto n = (size_t) fft.size();
    buf.assign (n, 0.0f);
    re.assign (n / 2 + 1, 0.0f);
    im.assign (n / 2 + 1, 0.0f);
    acf.assign (n / 2 + 1, 0.0f);
    flatAcf.assign (n / 2 + 1, 0.0f);
    nsdf.assign ((size_t) maxTau + 4, 0.0f);
    configure (lowestHz);
}

void MpmDetector::configure (double lowestHz) noexcept
{
    tauMax = std::min ((int) std::ceil (fs / lowestHz) + 1, (int) nsdf.size() - 2);
    tauMin = std::max (4, (int) std::floor (fs / fHigh));
    W = 2 * tauMax;
}

int MpmDetector::analyse (const float* x, PitchCandidate* out) noexcept
{
    const int N = fft.size();
    float mean = 0;
    for (int i = 0; i < W; ++i) mean += x[i];
    mean /= (float) W;
    double energy = 0;
    for (int i = 0; i < W; ++i)
    {
        buf[(size_t) i] = x[i] - mean;
        energy += (double) buf[(size_t) i] * buf[(size_t) i];
    }
    std::fill (buf.begin() + W, buf.end(), 0.0f);
    lastRms = (float) std::sqrt (energy / W);
    if (energy < 1e-12) return 0;

    // m(tau) se calcule par recurrence, a partir du signal encore present dans buf.
    double mt = 2.0 * energy;
    for (int tau = 0; tau <= tauMax + 1; ++tau)
    {
        nsdf[(size_t) tau] = (float) mt;
        const double a = buf[(size_t) (W - 1 - tau)], b = buf[(size_t) tau];
        mt -= a * a + b * b;
    }

    fft.forward (buf.data(), re.data(), im.data());
    auto mirror = [&] { for (int k = 1; k < N / 2; ++k) buf[(size_t) (N - k)] = buf[(size_t) k]; };
    for (int k = 0; k <= N / 2; ++k)
        buf[(size_t) k] = re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k];
    for (int k = 0; k <= N / 2; ++k) re[(size_t) k] = std::sqrt (buf[(size_t) k]);
    mirror();
    fft.forward (buf.data(), acf.data(), im.data());   // |X|2 est pair : directe = inverse a l'echelle pres
    std::copy (re.begin(), re.end(), buf.begin());
    mirror();
    fft.forward (buf.data(), flatAcf.data(), im.data());
    const float scale = 2.0f / (float) N;
    const float floorM = (float) (energy * 1e-6);
    for (int tau = 0; tau <= tauMax + 1; ++tau)
        nsdf[(size_t) tau] = acf[(size_t) tau] * scale / std::max (nsdf[(size_t) tau], floorM);

    // Un maximum par lobe positif, apres le premier passage par zero.
    int count = 0, tau = 1;
    while (tau <= tauMax && nsdf[(size_t) tau] > 0) ++tau;
    while (tau <= tauMax && count < maxCandidates)
    {
        while (tau <= tauMax && nsdf[(size_t) tau] <= 0) ++tau;
        int best = -1;
        while (tau <= tauMax && nsdf[(size_t) tau] > 0)
        {
            const float v = nsdf[(size_t) tau];
            if (tau >= tauMin && v > nsdf[(size_t) (tau - 1)] && v >= nsdf[(size_t) (tau + 1)]
                && (best < 0 || v > nsdf[(size_t) best]))
                best = tau;
            ++tau;
        }
        if (best > 0)
        {
            const float a = nsdf[(size_t) (best - 1)], b = nsdf[(size_t) best], c = nsdf[(size_t) (best + 1)];
            const float den = a - 2 * b + c;
            const float d = den < 0 ? std::clamp (0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
            const float peak = std::min (1.0f, b - 0.25f * (a - c) * d);
            const float flat = std::max ({ flatAcf[(size_t) (best - 1)], flatAcf[(size_t) best], flatAcf[(size_t) (best + 1)] })
                             / (flatAcf[0] + 1e-20f) * (float) W / (float) (W - best);
            if (peak > 0.2f) out[count++] = { (float) best + d, peak, flat };
        }
    }
    return count;
}

PitchCandidate MpmDetector::pickClassic (const PitchCandidate* c, int count, float k) noexcept
{
    float best = 0;
    for (int i = 0; i < count; ++i) best = std::max (best, c[i].clarity);
    for (int i = 0; i < count; ++i)
        if (c[i].clarity >= k * best) return c[i];
    return {};
}

} // namespace lntune
