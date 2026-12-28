// LNtune - AGPL-3.0-only
// Voix synthetique a hauteur exactement connue : harmoniques additives filtrees par des formants.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <numbers>
#include <random>
#include <vector>

namespace testvoice {

struct Vowel { double f[5]; double b[5]; };
inline const Vowel vowelA { { 700, 1200, 2600, 3500, 4500 }, { 80, 90, 120, 150, 200 } };
inline const Vowel vowelI { { 300, 2200, 3000, 3700, 4600 }, { 60, 100, 130, 160, 200 } };
inline const Vowel vowelO { { 450, 800, 2500, 3400, 4500 }, { 70, 80, 120, 150, 200 } };

inline std::complex<double> formantResponse (const Vowel& v, double hz)
{
    std::complex<double> h (1, 0);
    for (int i = 0; i < 5; ++i)
    {
        const double r = hz / v.f[i];
        h /= std::complex<double> (1 - r * r, hz * v.b[i] / (v.f[i] * v.f[i]));
    }
    return h;
}

struct VoiceOptions
{
    Vowel vowel = vowelA;
    double breath = 0.01;         // bruit relatif au niveau de la voix
    double jitterCents = 5;       // variation lente et aleatoire
    double subharmonic = 0;       // voix craquee : une impulsion sur deux plus faible
    double highpassHz = 0;        // fondamentale affaiblie
    double level = 0.15;          // rms vise
};

class Synth
{
public:
    explicit Synth (double sampleRate, unsigned seed = 1) : fs (sampleRate), rng (seed) {}
    std::vector<float> x;
    std::vector<float> f0;        // verite terrain par echantillon, 0 = non voise

    void silence (double seconds) { const auto n = count (seconds); x.resize (x.size() + n, 0.0f); f0.resize (x.size(), 0.0f); }

    /** Bruit passe-haut facon "s" ou, tres court, facon "t". */
    void noise (double seconds, double level, double cornerHz = 5000)
    {
        const auto n = count (seconds);
        std::normal_distribution<double> g;
        const double a = std::exp (-2 * std::numbers::pi * std::min (cornerHz, fs * 0.4) / fs);
        double l1 = 0, l2 = 0;
        for (size_t i = 0; i < n; ++i)
        {
            double v = g (rng);
            l1 = a * l1 + (1 - a) * v; v -= l1;
            l2 = a * l2 + (1 - a) * v; v -= l2;
            x.push_back ((float) (v * level * edge (i, n, 0.004)));
            f0.push_back (0.0f);
        }
    }

    void voiced (double seconds, const std::function<double (double)>& hz, const VoiceOptions& o = {})
    {
        const auto n = count (seconds);
        std::normal_distribution<double> g;
        std::vector<double> freq (n), out (n, 0.0), phase (n);
        double wander = 0, ph = 0;
        const double wc = std::exp (-2 * std::numbers::pi * 12.0 / fs);
        const double wg = std::sqrt (1 - wc * wc);
        for (size_t i = 0; i < n; ++i)
        {
            wander = wc * wander + wg * g (rng);
            freq[i] = hz ((double) i / fs) * std::exp2 (o.jitterCents * wander / 1200.0);
            phase[i] = ph;
            ph += freq[i] / fs;
            ph -= std::floor (ph / 2) * 2;   // modulo 2 pour la sous-harmonique
        }
        const double top = std::min (fs * 0.45, 9000.0);
        const double fMin = *std::min_element (freq.begin(), freq.end());
        const int step = o.subharmonic > 0 ? 1 : 2;     // en demi-harmoniques
        constexpr size_t block = 64;
        for (int h2 = step; h2 * 0.5 * fMin < top; h2 += step)
        {
            const double k = h2 * 0.5;
            const double base = (h2 & 1) ? o.subharmonic : 1.0;
            std::complex<double> a = amp (o, k * freq[0], top) * base / k;
            for (size_t s = 0; s < n; s += block)
            {
                const size_t e = std::min (n, s + block);
                const std::complex<double> b = amp (o, k * freq[e - 1], top) * base / k;
                for (size_t i = s; i < e; ++i)
                {
                    const double t = (double) (i - s) / (double) block;
                    const double p = 2 * std::numbers::pi * k * phase[i];
                    const double re = a.real() + t * (b.real() - a.real()), im = a.imag() + t * (b.imag() - a.imag());
                    out[i] += re * std::cos (p) - im * std::sin (p);
                }
                a = b;
            }
        }
        double e = 0;
        for (double v : out) e += v * v;
        const double gain = o.level / std::sqrt (e / (double) n + 1e-20);
        for (size_t i = 0; i < n; ++i)
        {
            const double w = edge (i, n, 0.015);
            x.push_back ((float) ((out[i] * gain + g (rng) * o.breath * o.level) * w));
            f0.push_back ((float) freq[i]);
        }
    }

private:
    double fs;
    std::mt19937 rng;
    size_t count (double s) const { return (size_t) std::llround (s * fs); }
    double edge (size_t i, size_t n, double sec) const
    {
        const double r = std::max (1.0, std::min (sec * fs, n * 0.4));
        const double d = std::min ((double) i, (double) (n - 1 - i));
        return d >= r ? 1.0 : 0.5 - 0.5 * std::cos (std::numbers::pi * d / r);
    }
    static std::complex<double> amp (const VoiceOptions& o, double hz, double top)
    {
        if (hz >= top) return 0;
        double g = std::min (1.0, (top - hz) / 500.0);
        if (o.highpassHz > 0) { const double r = hz / o.highpassHz; g *= r * r * r / (1 + r * r * r); }
        return formantResponse (o.vowel, hz) * g;
    }
};

inline double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

} // namespace testvoice
