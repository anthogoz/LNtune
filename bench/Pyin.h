// LNtune - AGPL-3.0-only
// pYIN (Mauch et Dixon, 2014), decodage de Viterbi a retard fixe. Reference pour le banc de comparaison.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace bench {

class Pyin
{
public:
    Pyin (double rate, double lo, double hi, int lagFrames) : fs (rate), fMin (lo), lag (lagFrames)
    {
        tauMax = (int) std::ceil (rate / lo) + 1;
        tauMin = std::max (4, (int) std::floor (rate / hi));
        bins = (int) std::ceil (12 * std::log2 (hi / lo) * perSemi) + 1;
        d.resize ((size_t) tauMax + 2);
        double sum = 0;
        for (int i = 0; i < 100; ++i)    // loi beta(2, 18), moyenne 0,1
        {
            const double t = (i + 1) / 100.0;
            prior[i] = t * std::pow (1 - t, 17);
            sum += prior[i];
        }
        for (double& p : prior) p /= sum;
        score.assign ((size_t) bins * 2, 0.0);
        next = score;
        back.assign ((size_t) (lag + 1), std::vector<int> ((size_t) bins * 2));
        hzOf.assign ((size_t) (lag + 1), std::vector<float> ((size_t) bins, 0.0f));
    }
    int windowLength() const { return 2 * tauMax; }

    /** Retourne la hauteur (0 = non voise) de la trame situee lag trames plus tot. */
    float process (const float* x)
    {
        const int half = tauMax;
        double run = 0;
        d[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float s = 0;
            for (int j = 0; j < half; ++j) { const float e = x[j] - x[j + tau]; s += e * e; }
            run += s;
            d[(size_t) tau] = run > 1e-12 ? s * tau / run : 1.0;
        }
        d[(size_t) tauMax + 1] = d[(size_t) tauMax];

        std::vector<double> obs ((size_t) bins, 0.0);
        auto& hz = hzOf[(size_t) (frame % (lag + 1))];
        std::fill (hz.begin(), hz.end(), 0.0f);
        int global = tauMin;
        for (int t = tauMin; t <= tauMax; ++t) if (d[(size_t) t] < d[(size_t) global]) global = t;
        std::vector<double> best ((size_t) bins, 0.0);
        for (int i = 0; i < 100; ++i)
        {
            const double th = (i + 1) / 100.0;
            int pick = -1;
            for (int t = tauMin; t <= tauMax; ++t)
                if (d[(size_t) t] < th)
                {
                    while (t + 1 <= tauMax && d[(size_t) t + 1] < d[(size_t) t]) ++t;
                    pick = t;
                    break;
                }
            const double w = pick < 0 ? prior[i] * 0.01 : prior[i];
            if (pick < 0) pick = global;
            const double a = d[(size_t) pick - 1], b = d[(size_t) pick], c = d[(size_t) pick + 1];
            const double den = a - 2 * b + c;
            const double off = den > 0 ? std::clamp (0.5 * (a - c) / den, -0.5, 0.5) : 0.0;
            const double f = fs / (pick + off);
            const int bin = std::clamp ((int) std::lround (12 * std::log2 (f / fMin) * perSemi), 0, bins - 1);
            obs[(size_t) bin] += w;
            if (w > best[(size_t) bin]) { best[(size_t) bin] = w; hz[(size_t) bin] = (float) f; }
        }
        // Meme porte de silence que MPM, pour une comparaison equitable.
        double energy = 0;
        for (int j = 0; j < 2 * half; ++j) energy += (double) x[j] * x[j];
        if (std::sqrt (energy / (2 * half)) < 0.0006) std::fill (obs.begin(), obs.end(), 0.0);

        double pv = 0;
        for (double o : obs) pv += o;
        pv = std::min (pv, 1.0);

        auto& bk = back[(size_t) (frame % (lag + 1))];
        const int reach = 2 * perSemi;
        const double keep = std::log (0.99), flip = std::log (0.01);
        for (int v = 0; v < 2; ++v)
            for (int b = 0; b < bins; ++b)
            {
                double top = -1e300; int from = 0;
                for (int q = std::max (0, b - reach); q <= std::min (bins - 1, b + reach); ++q)
                {
                    const double tr = std::log (reach + 1.0 - std::abs (q - b));
                    for (int u = 0; u < 2; ++u)
                    {
                        const double s = score[(size_t) (u * bins + q)] + tr + (u == v ? keep : flip);
                        if (s > top) { top = s; from = u * bins + q; }
                    }
                }
                const double o = v == 0 ? obs[(size_t) b] : (1 - pv) / bins;
                next[(size_t) (v * bins + b)] = top + std::log (o + 1e-12);
                bk[(size_t) (v * bins + b)] = from;
            }
        const double m = *std::max_element (next.begin(), next.end());
        for (double& s : next) s -= m;
        std::swap (score, next);
        ++frame;
        if (frame <= lag) return 0;
        int st = (int) (std::max_element (score.begin(), score.end()) - score.begin());
        for (int i = 0; i < lag; ++i) st = back[(size_t) ((frame - 1 - i) % (lag + 1))][(size_t) st];
        if (st >= bins) return 0;
        const float f = hzOf[(size_t) ((frame - 1 - lag) % (lag + 1))][(size_t) st];
        return f > 0 ? f : (float) (fMin * std::exp2 (st / (12.0 * perSemi)));
    }

private:
    static constexpr int perSemi = 5;
    double fs, fMin;
    int lag, tauMin = 0, tauMax = 0, bins = 0;
    int64_t frame = 0;
    double prior[100] {};
    std::vector<double> d, score, next;
    std::vector<std::vector<int>> back;
    std::vector<std::vector<float>> hzOf;
};

} // namespace bench
