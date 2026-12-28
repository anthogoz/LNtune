// LNtune - AGPL-3.0-only
#include "lntune/Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace lntune {

namespace {
constexpr double unvoicedSpacingSeconds = 0.0025;
constexpr int windowSize = 2048;

double bessel0 (double x) noexcept
{
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
    return sum;
}
} // namespace

void Engine::prepare (double sampleRate)
{
    fs = sampleRate;
    latNormal = (int) std::ceil (normalLatencySeconds * fs);
    latLow = (int) std::ceil (lowLatencySeconds * fs);
    const int history = (int) std::ceil (fs * 0.2) + 64;
    for (auto& r : ring) r.prepare (history);
    mono.prepare (history);
    analyzer.prepare (fs);
    frameSpacing = analyzer.frameSpacing();
    corrector.prepare (frameSpacing / fs);
    smooth = (float) (1 - std::exp (-1.0 / (0.01 * fs)));
    fadeStep = (float) (1.0 / (0.005 * fs));

    sinc.assign ((size_t) (tables * (phases + 1) * taps), 0.0f);
    for (int t = 0; t < tables; ++t)
    {
        // Table t : coupure adaptee a une lecture jusqu'a 2t demi-tons plus rapide, contre le repliement.
        const double fc = t == 0 ? 1.0 : 0.97 / std::exp2 (2.0 * t / 12.0);
        for (int p = 0; p <= phases; ++p)
        {
            float* row = sinc.data() + (size_t) ((t * (phases + 1) + p) * taps);
            double sum = 0;
            for (int k = 0; k < taps; ++k)
            {
                const double x = k - (taps / 2 - 1) - (double) p / phases;
                const double s = std::abs (x) < 1e-12 ? fc : std::sin (std::numbers::pi * fc * x) / (std::numbers::pi * x);
                const double e = x / (taps / 2);
                const double w = std::abs (e) < 1 ? bessel0 (7.0 * std::sqrt (1 - e * e)) / bessel0 (7.0) : 0.0;
                row[k] = (float) (s * w);
                sum += row[k];
            }
            for (int k = 0; k < taps; ++k) row[k] = (float) (row[k] / sum);
        }
    }
    window.resize (windowSize + 2);
    for (int i = 0; i < windowSize + 2; ++i)
        window[(size_t) i] = (float) (0.5 + 0.5 * std::cos (std::numbers::pi * std::min (i, windowSize) / windowSize));
    reset();
}

void Engine::reset() noexcept
{
    for (auto& r : ring) r.clear();
    mono.clear();
    activeLow = params.lowLatency;
    L = latencyFor (activeLow);
    analyzer.reset();
    analyzer.setFast (activeLow);
    corrector.reset();
    frames.fill ({});
    frameCount = 0;
    n = 0;
    last = {};
    mix = params.mix;
    fade = 1;
    restartHeads (-L);
}

void Engine::restartHeads (int64_t t) noexcept
{
    cur = {}; nxt = {};
    cur.ts = (double) t;
    nxt.ts = (double) t + unvoicedSpacingSeconds * fs;
}

void Engine::setParams (const Params& p) noexcept { params = p; }

void Engine::onFrame (const PitchFrame& f) noexcept
{
    const auto c = corrector.process (f, params);
    frames[(size_t) (frameCount++ & 255)] = c;
    last = { c.inMidi, c.outMidi, c.note, c.voiced };
}

Correction Engine::lookup (double time) const noexcept
{
    if (frameCount == 0) return {};
    const auto& newest = frames[(size_t) ((frameCount - 1) & 255)];
    const double back = (newest.time - time) / frameSpacing;
    if (back <= 0) return newest;
    const auto i = (int64_t) back;
    if (i + 1 >= std::min<int64_t> (frameCount, 255)) return {};
    const auto& b = frames[(size_t) ((frameCount - 1 - i) & 255)];
    const auto& a = frames[(size_t) ((frameCount - 2 - i) & 255)];
    const auto t = (float) (back - (double) i);     // 0 -> b, 1 -> a
    if (! (a.voiced && b.voiced)) return t < 0.5f ? b : a;
    // Pas d'interpolation a travers un saut : ce serait une glissade fantome.
    if (std::abs (a.inMidi - b.inMidi) > 2.0f || a.note != b.note) return t < 0.5f ? b : a;
    Correction c = b;
    c.inMidi += t * (a.inMidi - b.inMidi);
    c.outMidi += t * (a.outMidi - b.outMidi);
    c.vibrato += t * (a.vibrato - b.vibrato);
    c.rigidity += t * (a.rigidity - b.rigidity);
    return c;
}

/** Affine un decalage voisin de lag en maximisant la ressemblance du signal, au sous-echantillon pres. */
double Engine::refineLag (double source, double lag, double period) const noexcept
{
    const int D = analyzer.decimation();
    double c[64];

    auto search = [&c] (const MirroredRing& x, int64_t iA, int64_t newest, int len, int stride, int centre, int R, double& peak) -> double
    {
        const int count = 2 * R + 1;
        const auto after = (int) std::min<int64_t> (len / 2, newest - iA - centre - R);
        const int before = len - after;
        const float* a = x.at (iA - before);
        for (int j = 0; j < count; ++j)
        {
            const float* b = x.at (iA - before + centre - R + j);
            float ab = 0, bb = 0, aa = 0;
            for (int i = 0; i < len; i += stride) { ab += a[i] * b[i]; bb += b[i] * b[i]; aa += a[i] * a[i]; }
            c[j] = ab / std::sqrt ((double) aa * bb + 1e-20);
        }
        int m = 0;
        for (int j = 1; j < count; ++j) if (c[j] > c[m]) m = j;
        peak = c[m];
        double off = 0;
        if (m > 0 && m < count - 1)
        {
            const double den = c[m - 1] - 2 * c[m] + c[m + 1];
            if (den < 0) off = std::clamp (0.5 * (c[m - 1] - c[m + 1]) / den, -0.5, 0.5);
        }
        return centre - R + m + off;
    };

    double peak = 0;
    const int lenD = std::max (48, (int) (1.25 * period / D));
    const int RD = std::clamp ((int) std::ceil (0.05 * period / D) + 1, 2, 30);
    const auto iD = (int64_t) std::llround ((source - analyzer.timeOffset()) / D);
    const double coarse = search (analyzer.decimated(), iD, analyzer.decimatedCount() - 1, lenD, 1,
                                  (int) std::lround (lag / D), RD, peak);
    if (peak < 0.3) return lag;
    if (D == 1) return coarse;
    const int len = std::max (48 * D, (int) (1.25 * period));
    return search (mono, (int64_t) std::llround (source), n - 1, len, std::max (1, D / 2),
                   (int) std::lround (coarse * D), std::max (2, D / 2 + 1), peak);
}

/** Ecart entre la position donnee et le pic d'energie local (l'impulsion glottale). */
double Engine::pulseOffset (double source, double period, double range) const noexcept
{
    const int D = analyzer.decimation();
    const double T = period / D;
    const int half = std::max (1, (int) (T / 12));
    const int reach = std::max (1, (int) (range * T));
    double centre = (source - analyzer.timeOffset()) / D;
    const auto newest = (double) (analyzer.decimatedCount() - 1);
    while (centre + reach + half + 1 > newest) centre -= T;
    const auto i0 = (int64_t) std::llround (centre);
    const float* x = analyzer.decimated().at (i0 - reach - half);
    float sum = 0, best = -1;
    int where = 0;
    for (int i = 0; i < 2 * half + 1; ++i) sum += x[i] * x[i];
    for (int j = 0; j <= 2 * reach; ++j)
    {
        if (sum > best) { best = sum; where = j; }
        sum += x[j + 2 * half + 1] * x[j + 2 * half + 1] - x[j] * x[j];
    }
    return (double) (where - reach) * D;
}

void Engine::nextEpoch() noexcept
{
    const double before = cur.ts;
    cur = nxt;
    const double s = cur.ts + cur.d;
    const double uv = unvoicedSpacingSeconds * fs;
    const auto c = lookup (s + (cur.voiced ? cur.period : uv));
    nxt = {};

    if (! c.voiced)
    {
        // Retour au signal intact, en fondu sur une periode si la tete etait decalee.
        nxt.ts = cur.ts + (cur.plain() ? uv : std::clamp (cur.ts - before, uv, 4 * uv));
        return;
    }

    const double T = std::clamp (fs / (440.0 * std::exp2 ((c.inMidi - 69.0) / 12.0)), 4.0, fs / 50.0);
    nxt.voiced = true;
    nxt.period = T;
    const double semis = std::clamp ((double) params.formantSemis + params.vibratoFormantSemis * c.vibrato, -12.0, 12.0);
    const float vibGain = params.vibratoVolumeDb == 0 ? 1.0f : std::pow (10.0f, params.vibratoVolumeDb * c.vibrato / 20.0f);

    if (! cur.voiced)
    {
        // Attaque : premiere fenetre calee sur une impulsion, encore sans decalage.
        nxt.ts = cur.ts + T + pulseOffset (cur.ts + T, T, 0.5);
        nxt.ts = std::max (nxt.ts, cur.ts + 0.4 * T);
        nxt.gain = vibGain;
        return;
    }

    double S = std::clamp (fs / (440.0 * std::exp2 ((c.outMidi - 69.0) / 12.0)), fs / 3000.0, fs / 35.0);
    nxt.r = semis == 0 ? 1.0 : std::exp2 (semis / 12.0);
    nxt.table = nxt.r > 1 ? std::min (tables - 1, (int) std::ceil (semis / 2)) : 0;

    // Lecture toujours possible : on ne vise jamais un son qui n'est pas encore entre.
    const double dMax = L - taps / 2 - 2 - std::abs (nxt.r - 1) * 1.4 * std::max (S, T);
    const double dPref = std::min (0.0, dMax - 0.5 * T);
    int k = std::max (0, (int) std::lround ((cur.ts + S + dPref - s) / T));
    while (k > 0 && s + k * T - (cur.ts + S) > dMax) --k;

    const double lag = k > 0 ? refineLag (s, k * T, T) : 0.0;
    const double micro = k > 0 ? std::clamp (lag / (k * T), 0.95, 1.05) : 1.0;
    S *= std::pow (micro, 1.0 - c.rigidity);
    nxt.ts = cur.ts + S;
    nxt.d = s + lag - nxt.ts;
    // Recentrage de la fenetre seule : la phase, donc la hauteur, n'est pas touchee.
    nxt.ts += std::clamp (pulseOffset (nxt.ts + nxt.d, T, 0.25), -0.06 * T, 0.06 * T);
    nxt.reach = 1.15 * T / std::max (1.0, nxt.r);
    nxt.gain = vibGain * (float) std::sqrt (std::clamp (S / (T * micro), 0.25, 4.0));
}

float Engine::hann (double x) const noexcept
{
    if (x >= 1) return 0;
    const double p = x * windowSize;
    const int i = (int) p;
    const auto f = (float) (p - i);
    return window[(size_t) i] + f * (window[(size_t) i + 1] - window[(size_t) i]);
}

float Engine::read (const MirroredRing& x, double pos, int table) const noexcept
{
    pos = std::min (pos, (double) (n - 1 - taps / 2));
    const double fl = std::floor (pos);
    const auto i = (int64_t) fl;
    const double frac = pos - fl;
    if (frac == 0 && table == 0) return *x.at (i);
    const double p = frac * phases;
    const int ip = (int) p;
    const auto f = (float) (p - ip);
    const float* a = sinc.data() + (size_t) ((table * (phases + 1) + ip) * taps);
    const float* b = a + taps;
    const float* s = x.at (i - (taps / 2 - 1));
    float acc = 0;
    for (int k = 0; k < taps; ++k) acc += s[k] * (a[k] + f * (b[k] - a[k]));
    return acc;
}

void Engine::process (const float* const* in, float* const* out, int channels, int numSamples) noexcept
{
    channels = std::min (channels, maxChannels);
    if (channels <= 0) return;

    for (int i = 0; i < numSamples; ++i)
    {
        float sum = 0;
        for (int c = 0; c < channels; ++c)
        {
            float v = in[c][i];
            if (! std::isfinite (v)) v = 0;
            ring[(size_t) c].write (n, v);
            sum += v;
        }
        const float m = sum / (float) channels;
        mono.write (n, m);
        ++n;
        PitchFrame f;
        if (analyzer.push (m, f)) onFrame (f);

        if (params.lowLatency != activeLow)
        {
            fade -= fadeStep;
            if (fade <= 0)
            {
                fade = 0;
                activeLow = params.lowLatency;
                L = latencyFor (activeLow);
                analyzer.setFast (activeLow);
                restartHeads (n - 1 - L);
            }
        }
        else if (fade < 1) fade = std::min (1.0f, fade + fadeStep);

        const int64_t t = n - 1 - L;
        while ((double) t >= nxt.ts) nextEpoch();

        if (mix != params.mix) { mix += smooth * (params.mix - mix); if (std::abs (mix - params.mix) < 1e-5f) mix = params.mix; }

        const bool plain = cur.plain() && nxt.plain();
        float wf = 0, wr = 0;
        double pf = 0, pr = 0;
        if (! plain)
        {
            const double S = nxt.ts - cur.ts, u = (double) t - cur.ts, v = nxt.ts - (double) t;
            if (S <= cur.reach && S <= nxt.reach) { wf = hann (u / S); wr = 1 - wf; }
            else { wf = hann (u / std::min (S, cur.reach)); wr = hann (v / std::min (S, nxt.reach)); }
            wf *= cur.gain; wr *= nxt.gain;
            pf = (double) t + cur.d + (cur.r - 1) * u;
            pr = (double) t + nxt.d - (nxt.r - 1) * v;
        }
        for (int c = 0; c < channels; ++c)
        {
            const auto& x = ring[(size_t) c];
            const float dry = *x.at (t);
            const float wet = plain ? dry : wf * read (x, pf, cur.table) + wr * read (x, pr, nxt.table);
            const float y = mix == 1.0f ? wet : dry + mix * (wet - dry);
            out[c][i] = y * fade;
        }
    }
}

} // namespace lntune
