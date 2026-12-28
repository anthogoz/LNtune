// LNtune - AGPL-3.0-only
// Suites independantes : lntune-tests <suite>. Chacune est un test CTest distinct.
#include "SynthVoice.h"
#include "lntune/Engine.h"
#include "lntune/Presets.h"
#include "../tools/WavFile.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <string>

static std::atomic<long> allocations { 0 };
void* operator new (std::size_t n) { ++allocations; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

using namespace lntune;
using namespace testvoice;
using Signal = std::vector<float>;

static int failures = 0;
static void check (bool ok, const char* what, double value, const char* rule)
{
    std::printf ("  [%s] %-58s %10.3f   (%s)\n", ok ? "ok" : "ECHEC", what, value, rule);
    if (! ok) ++failures;
}

namespace {
const double rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };

/** Rendu mono, recale sur l'entree. */
Signal render (const Signal& x, double fs, const Params& p, int block = 256)
{
    Engine e; e.setParams (p); e.prepare (fs);
    const auto lat = (size_t) e.latencySamples();
    Signal in = x, out (x.size() + lat);
    in.resize (out.size(), 0.0f);
    for (size_t i = 0; i < in.size();)
    {
        const size_t len = std::min ((size_t) block, in.size() - i);
        const float* a[] = { in.data() + i }; float* b[] = { out.data() + i };
        e.process (a, b, 1, (int) len);
        i += len;
    }
    out.erase (out.begin(), out.begin() + (std::ptrdiff_t) lat);
    return out;
}

/** Mesure independante du moteur : autocorrelation normalisee a pleine resolution autour de la valeur attendue. */
double measureHz (const Signal& y, size_t centre, double fs, double expected, double rangeSemis = 3)
{
    const double T = fs / expected;
    const int lo = (int) (T * std::exp2 (-rangeSemis / 12)), hi = (int) (T * std::exp2 (rangeSemis / 12)) + 1;
    const int len = (int) std::max (3 * T, 0.008 * fs);
    const auto s = (int64_t) centre - (len + hi) / 2;
    if (s < 0 || (size_t) (s + len + hi + 1) >= y.size()) return 0;
    std::vector<double> c ((size_t) (hi - lo + 1));
    for (int L = lo; L <= hi; ++L)
    {
        double ab = 0, aa = 0, bb = 0;
        for (int i = 0; i < len; ++i) { const double a = y[(size_t) (s + i)], b = y[(size_t) (s + i + L)]; ab += a * b; aa += a * a; bb += b * b; }
        c[(size_t) (L - lo)] = ab / std::sqrt (aa * bb + 1e-20);
    }
    auto m = (int) (std::max_element (c.begin(), c.end()) - c.begin());
    // Sur une large plage, 2T ressemble autant que T : on garde le plus court des maxima equivalents.
    if (rangeSemis > 6)
        for (int i = 1; i < m; ++i)
            if (c[(size_t) i] > 0.93 * c[(size_t) m] && c[(size_t) i] >= c[(size_t) i - 1] && c[(size_t) i] >= c[(size_t) i + 1]) { m = i; break; }
    if (c[(size_t) m] < 0.5) return 0;
    double off = 0;
    if (m > 0 && m + 1 < (int) c.size()) { const double a = c[(size_t) m - 1], b = c[(size_t) m], d = c[(size_t) m + 1]; off = 0.5 * (a - d) / (a - 2 * b + d - 1e-20); }
    return fs / (lo + m + off);
}

double percentile (std::vector<double> v, double p) { if (v.empty()) return 1e9; std::sort (v.begin(), v.end()); return v[(size_t) (p * (double) (v.size() - 1))]; }
double midiHz (double m) { return 440 * std::exp2 ((m - 69) / 12); }
double rms (const Signal& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / (double) (b - a)); }
auto vibrato (double f, double centsDepth, double rate = 5.5) { return [=] (double t) { return f * std::exp2 (centsDepth / 1200 * std::sin (2 * std::numbers::pi * rate * t)); }; }

Signal phrase (Synth& s)
{
    s.silence (0.1);
    int i = 0;
    for (double m : { 48.3, 52.2, 55.4, 60.3, 57.8, 64.35, 67.2, 72.3 })
    {
        s.noise (0.12, 0.06);
        VoiceOptions o; o.vowel = i % 3 == 0 ? vowelA : i % 3 == 1 ? vowelI : vowelO; ++i;
        s.voiced (0.35, vibrato (midiHz (m), 25), o);
        s.noise (0.015, 0.15, 3000);
        s.silence (0.07);
    }
    s.silence (0.2);
    return s.x;
}

void passthrough()
{
    for (double fs : rates)
        for (bool low : { false, true })
        {
            Synth s (fs, 7); s.silence (0.05); s.noise (0.6, 0.1); s.silence (0.1);
            for (int i = 0; i < 6; ++i) { s.noise (0.012, 0.3, 2500); s.silence (0.09); }
            s.noise (0.5, 0.1, 200);
            Params p = presets::robot(); p.lowLatency = low; p.formantSemis = 3;
            const auto y = render (s.x, fs, p);
            size_t diff = 0; for (size_t i = 0; i < y.size(); ++i) diff += y[i] != s.x[i];
            char t[96]; std::snprintf (t, sizeof t, "bruits s/t/souffle a %.0f Hz%s", fs, low ? ", faible latence" : "");
            check (diff == 0, t, (double) diff, "0 echantillon different, latence declaree exacte");
        }
    Synth s (48000, 3); phrase (s);
    const auto y = render (s.x, 48000, presets::robot());
    size_t diff = 0, total = 0; const size_t g = 1900;
    for (size_t i = g; i + g < y.size(); ++i)
        if (s.f0[i] == 0 && s.f0[i - g] == 0 && s.f0[i + g] == 0) { ++total; diff += y[i] != s.x[i]; }
    check (diff == 0 && total > 10000, "consonnes dans une phrase (a 40 ms des voyelles)", (double) diff, "0 echantillon different");
}

void blocks()
{
    Synth s (48000, 2); phrase (s);
    Params p = presets::natural(); p.vibratoPitchCents = 40; p.vibratoVolumeDb = 2; p.vibratoFormantSemis = 1; p.vibratoDelayMs = 100;
    const auto ref = render (s.x, 48000, p, 512);
    for (int b : { 1, 7, 32, 64, 333, 1024, 4096, 16384 })
    {
        const auto y = render (s.x, 48000, p, b);
        size_t diff = 0; for (size_t i = 0; i < y.size(); ++i) diff += y[i] != ref[i];
        char t[64]; std::snprintf (t, sizeof t, "tampon de %d echantillons", b);
        check (diff == 0, t, (double) diff, "resultat identique au bit pres");
    }
}

void realtime()
{
    for (double fs : { 44100.0, 192000.0 })
    {
        Synth s (fs, 5); phrase (s);
        Engine e; Params p = presets::robot(); e.setParams (p); e.prepare (fs);
        Signal out (512);
        const long before = allocations.load();
        for (size_t i = 0; i + 128 <= s.x.size(); i += 128)
        {
            const size_t k = i / 128;
            p.lowLatency = (k / 200) % 2 != 0; p.formantSemis = (float) (k % 24) - 12;
            p.vibratoPitchCents = (float) (k % 100); p.scale = (Scale) (k % (int) Scale::count);
            e.setParams (p);
            const float* a[] = { s.x.data() + i, s.x.data() + i }; float* b[] = { out.data(), out.data() + 128 };
            e.process (a, b, 2, 128);
        }
        e.reset();
        const auto count = (double) (allocations.load() - before);
        char t[64]; std::snprintf (t, sizeof t, "allocations pendant le traitement a %.0f Hz", fs);
        check (count == 0, t, count, "0");
    }
}

void detection()
{
    for (double fs : rates)
    {
        PitchAnalyzer a; a.prepare (fs);
        Synth s (fs, 11);
        for (double f : { 75.0, 98.0, 147.0, 220.0, 330.0, 494.0, 740.0, 1046.5 })
        { VoiceOptions o; o.vowel = f > 300 ? vowelI : vowelA; s.voiced (0.5, vibrato (f, 40), o); s.silence (0.05); s.noise (0.1, 0.08); s.silence (0.03); }
        std::vector<double> err; int octave = 0, missed = 0, voiced = 0, wrong = 0, unvoiced = 0, jumps = 0; double prev = 0;
        const auto g = (size_t) (0.02 * fs);
        for (float v : s.x)
        {
            PitchFrame f;
            if (! a.push (v, f) || f.time < (double) g || f.time + (double) g >= (double) s.x.size()) continue;
            const auto c = (size_t) std::llround (f.time);
            const double r = s.f0[c];
            const bool solid = (r > 0) == (s.f0[c - g] > 0) && (r > 0) == (s.f0[c + g] > 0);
            if (! solid) { prev = 0; continue; }
            if (r > 0)
            {
                ++voiced;
                if (! f.voiced) { ++missed; prev = 0; continue; }
                const double e = std::abs (cents (f.hz, r)); err.push_back (e); octave += e > 600;
                if (prev > 0 && std::abs (cents (f.hz, prev)) > 600) ++jumps;
                prev = f.hz;
            }
            else { ++unvoiced; wrong += f.voiced; prev = 0; }
        }
        std::printf (" %.0f Hz\n", fs);
        check (percentile (err, .5) < 5, "erreur mediane (cents)", percentile (err, .5), "< 5");
        check (percentile (err, .95) < 15, "erreur au 95e centile (cents)", percentile (err, .95), "< 15");
        check (octave + jumps == 0, "erreurs et sauts d'octave", octave + jumps, "0");
        check (100.0 * missed / voiced < 1, "voix manquee (%)", 100.0 * missed / voiced, "< 1");
        check (100.0 * wrong / unvoiced < 1, "bruit pris pour de la voix (%)", 100.0 * wrong / unvoiced, "< 1");
    }
}

void robot()
{
    for (double fs : rates)
        for (bool low : { false, true })
        {
            Synth s (fs, 21); std::vector<double> notes { 45, 50, 55, 60, 64, 69, 74, 79 };
            std::vector<size_t> starts;
            for (double m : notes) { starts.push_back (s.x.size()); s.voiced (0.5, vibrato (midiHz (m + 0.2), 18)); s.silence (0.08); }
            Params p = presets::robot(); p.lowLatency = low;
            const auto y = render (s.x, fs, p);
            std::vector<double> err; double level = 0;
            for (size_t k = 0; k < notes.size(); ++k)
            {
                for (double t = 0.08; t < 0.42; t += 0.01)
                { const double f = measureHz (y, starts[k] + (size_t) (t * fs), fs, midiHz (notes[k])); err.push_back (f > 0 ? std::abs (cents (f, midiHz (notes[k]))) : 1200); }
                const size_t a = starts[k] + (size_t) (0.08 * fs), b = starts[k] + (size_t) (0.42 * fs);
                level = std::max (level, std::abs (20 * std::log10 (rms (y, a, b) / rms (s.x, a, b))));
            }
            std::printf (" %.0f Hz%s\n", fs, low ? ", faible latence" : "");
            check (percentile (err, .5) < 2, "ecart median a la note (cents)", percentile (err, .5), "< 2");
            check (percentile (err, .95) < 6, "ecart au 95e centile (cents)", percentile (err, .95), "< 6");
            check (level < 1, "variation de niveau maximale (dB)", level, "< 1");
        }
}

void natural()
{
    const double fs = 48000;
    Synth s (fs, 31); s.voiced (3.0, vibrato (midiHz (57.35), 50));
    Params p = presets::natural(); p.amount = 1;
    const auto y = render (s.x, fs, p);
    std::vector<double> in, out;
    for (double t = 1.0; t < 2.8; t += 0.005)
    { const auto c = (size_t) (t * fs); in.push_back (cents (measureHz (s.x, c, fs, midiHz (57)), midiHz (57))); out.push_back (cents (measureHz (y, c, fs, midiHz (57)), midiHz (57))); }
    auto mean = [] (const std::vector<double>& v) { double m = 0; for (double x : v) m += x; return m / (double) v.size(); };
    auto depth = [&] (const std::vector<double>& v) { return 0.5 * (percentile (v, .98) - percentile (v, .02)); };
    std::printf ("  entree : moyenne %.1f cents, vibrato +/-%.1f cents\n", mean (in), depth (in));
    check (std::abs (mean (out)) < 6, "justesse moyenne apres correction (cents)", mean (out), "|x| < 6");
    check (depth (out) > 0.7 * depth (in), "vibrato conserve (part de l'original)", depth (out) / depth (in), "> 0,7");

    Params off = presets::natural(); off.amount = 0;
    const auto z = render (s.x, fs, off);
    double e = 0, r = 0; for (size_t i = 4800; i < z.size() - 4800; ++i) { e += std::pow ((double) z[i] - s.x[i], 2); r += std::pow ((double) s.x[i], 2); }
    const double snr = 10 * std::log10 (r / (e + 1e-30));
    check (snr > 60, "transparence a 0 % de correction (RSB, dB)", snr, "> 60");
}

/** Ecart moyen entre les niveaux des harmoniques et ceux d'une voix ideale a la meme hauteur. */
double envelopeError (const Signal& y, const Signal& ideal, double fs, double hz, double from, double to, double* valleys = nullptr)
{
    double sum = 0, vsum = 0, top = -300; int count = 0, vcount = 0;
    auto level = [&] (const Signal& x, double f)
    {
        double re = 0, im = 0; const auto a = (size_t) (from * fs), b = (size_t) (to * fs);
        for (size_t i = a; i < b; ++i)
        { const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (double) (i - a) / (double) (b - a)), p = 2 * std::numbers::pi * f * (double) i / fs; re += w * x[i] * std::cos (p); im += w * x[i] * std::sin (p); }
        return 20 * std::log10 (std::sqrt (re * re + im * im) + 1e-9);
    };
    for (double f = hz; f < 4000; f += hz) top = std::max (top, level (ideal, f));
    for (double f = hz; f < 4000; f += hz)
    {
        const double want = level (ideal, f), e = std::abs (level (y, f) - want);
        if (want > top - 30) { sum += e; ++count; } else { vsum += e; ++vcount; }
    }
    if (valleys != nullptr) *valleys = vcount > 0 ? vsum / vcount : 0;
    return sum / std::max (1, count);
}

void formants()
{
    const double fs = 48000;
    double mean = 0, meanWitness = 0; int cases = 0;
    for (const auto* v : { &vowelA, &vowelI, &vowelO })
        for (int shift : { -5, -3, -1, 1, 3, 5 })     // une seule note permise : jamais plus de 6 demi-tons
        {
            VoiceOptions o; o.vowel = *v; o.jitterCents = 0; o.breath = 0;
            const double m = 53;
            Synth a (fs, 1), b (fs, 1);
            a.voiced (1.0, [=] (double) { return midiHz (m); }, o);
            b.voiced (1.0, [=] (double) { return midiHz (m + shift); }, o);
            Params p = presets::robot(); p.scale = Scale::custom; p.customNotes = (uint16_t) (1 << (((int) m + shift) % 12));
            const auto y = render (a.x, fs, p, 256);
            double valley = 0;
            const double e = envelopeError (y, b.x, fs, midiHz (m + shift), 0.3, 0.8, &valley);
            Signal res (a.x.size());     // temoin : simple reechantillonnage, qui deplace les formants
            const double r = std::exp2 (shift / 12.0);
            for (size_t i = 0; i < res.size(); ++i) { const double q = std::fmod ((double) i * r, (double) a.x.size() - 2); const auto k = (size_t) q; res[i] = a.x[k] + (float) (q - (double) k) * (a.x[k + 1] - a.x[k]); }
            const double w = envelopeError (res, b.x, fs, midiHz (m + shift), 0.3, r > 1 ? 0.6 : 0.8);
            char t[96]; std::snprintf (t, sizeof t, "/%s/ %+d demi-tons, ecart (dB), creux %.1f, temoin %.1f", v == &vowelA ? "a" : v == &vowelI ? "i" : "o", shift, valley, w);
            check (e < 5, t, e, "< 5");
            if (std::abs (shift) <= 3) { mean += e; meanWitness += w; ++cases; }
        }
    // Limite connue du PSOLA : un pic de formant etroit situe entre deux harmoniques n'est pas reconstruit exactement.
    check (mean / cases < 3, "moyenne jusqu'a 3 demi-tons (dB)", mean / cases, "< 3");
    check (mean < meanWitness, "part de l'ecart du temoin sans preservation", mean / meanWitness, "< 1");
    // Le reglage de formants doit deplacer le premier pic sans toucher a la hauteur.
    VoiceOptions o; o.jitterCents = 0; o.breath = 0;
    Synth a (fs, 1); a.voiced (1.0, [] (double) { return midiHz (53); }, o);
    for (int shift : { -4, 4 })
    {
        VoiceOptions w = o; for (double& f : w.vowel.f) f *= std::exp2 (shift / 12.0); for (double& f : w.vowel.b) f *= std::exp2 (shift / 12.0);
        Synth b (fs, 1); b.voiced (1.0, [] (double) { return midiHz (53); }, w);
        Params p = presets::robot(); p.formantSemis = (float) shift;
        const auto y = render (a.x, fs, p);
        char t[80]; std::snprintf (t, sizeof t, "formants %+d demi-tons, ecart d'enveloppe (dB)", shift);
        const double e = envelopeError (y, b.x, fs, midiHz (53), 0.3, 0.8);
        check (e < 5, t, e, "< 5");
        const double c = std::abs (cents (measureHz (y, 24000, fs, midiHz (53)), midiHz (53)));
        check (c < 3, "  hauteur inchangee (cents)", c, "< 3");
    }
}

/** Sinusoide pure : toute rupture de forme d'onde ressort dans la derivee seconde. */
void clicks()
{
    for (double fs : { 44100.0, 96000.0, 192000.0 })
        for (bool low : { false, true })
            for (double m : { 46.3, 57.4, 69.3, 77.4 })
            {
                Signal x ((size_t) (1.5 * fs), 0.0f); double ph = 0;
                for (size_t i = 0; i < x.size(); ++i)
                {
                    const double t = (double) i / fs, w = std::clamp (std::min (t - 0.1, 1.4 - t) / 0.03, 0.0, 1.0);
                    ph += midiHz (m + 0.6 * std::sin (2 * std::numbers::pi * 0.9 * t)) / fs;
                    x[i] = (float) (0.3 * (0.5 - 0.5 * std::cos (std::numbers::pi * w)) * std::sin (2 * std::numbers::pi * ph));
                }
                Params p = presets::robot(); p.lowLatency = low;
                const auto y = render (x, fs, p);
                double top = 0, lim = 0.3 * std::pow (2 * std::numbers::pi * midiHz (m + 1.5) / fs, 2);
                for (size_t i = 1; i + 1 < y.size(); ++i) top = std::max (top, std::abs ((double) y[i + 1] - 2.0 * y[i] + y[i - 1]));
                char t[96]; std::snprintf (t, sizeof t, "sinus %.0f Hz a %.0f Hz%s : courbure max / sinus ideal", midiHz (m), fs, low ? ", faible latence" : "");
                check (top / lim < 4, t, top / lim, "< 4");
            }
}

/** Phrase chantee : aucun saut d'octave en sortie, aucun pic que l'entree ne contient pas. */
void phrases()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (bool low : { false, true })
        {
            Synth s (fs, 17); phrase (s);
            Params p = presets::robot(); p.lowLatency = low;
            const auto y = render (s.x, fs, p);
            int bad = 0, total = 0, witness = 0;
            const auto g = (size_t) (0.05 * fs);
            for (size_t i = g; i + g < y.size(); i += (size_t) (0.005 * fs))
            {
                if (s.f0[i] <= 0 || s.f0[i - g] <= 0 || s.f0[i + g] <= 0) continue;
                const double f = measureHz (y, i, fs, s.f0[i], 14); ++total;
                bad += f <= 0 || std::abs (cents (f, s.f0[i])) > 200;
                const double w = measureHz (s.x, i, fs, s.f0[i], 14);      // la mesure elle-meme est-elle fiable ?
                witness += w <= 0 || std::abs (cents (w, s.f0[i])) > 200;
            }
            const auto win = (size_t) (0.002 * fs); double worst = 0;
            auto hf = [&] (const Signal& v, size_t a, size_t n) { double e = 0; for (size_t i = std::max<size_t> (a, 2); i < a + n; ++i) { const double d = (double) v[i] - 2.0 * v[i - 1] + v[i - 2]; e = std::max (e, std::abs (d)); } return e; };
            double floorHf = 0; for (size_t i = win; i + win < y.size(); i += win) floorHf = std::max (floorHf, hf (s.x, i, win));
            for (size_t i = 10 * win; i + 10 * win < y.size(); i += win) worst = std::max (worst, hf (y, i, win) / (hf (s.x, i - 8 * win, 17 * win) + 0.02 * floorHf));
            std::printf (" %.0f Hz%s\n", fs, low ? ", faible latence" : "");
            check (witness == 0, "temoin : erreurs de la mesure sur l'entree", witness, "0");
            check (bad == 0 && total > 100, "trames hors de la bonne octave ou note", bad, "0");
            check (worst < 1.6, "pic aigu ajoute, rapport au voisinage de l'entree", worst, "< 1,6");
        }
}

void vibratoSuite()
{
    const double fs = 48000, f = midiHz (57);
    VoiceOptions o; o.jitterCents = 0; o.breath = 0;
    Synth s (fs, 1); s.voiced (2.5, [=] (double) { return f; }, o);
    Params p = presets::robot(); p.vibratoDelayMs = 600; p.vibratoRateHz = 5; p.vibratoPitchCents = 50;
    auto y = render (s.x, fs, p);
    double early = 0, top = 0; int turns = 0; double prev = 0;
    for (double t = 0.05; t < 2.4; t += 0.002)
    {
        const double c = cents (measureHz (y, (size_t) (t * fs), fs, f), f);
        if (t < 0.57) early = std::max (early, std::abs (c));
        if (t > 1.2 && t < 2.2) { top = std::max (top, std::abs (c)); if (prev < 0 && c >= 0) ++turns; prev = c; }
    }
    check (early < 3, "avant le delai : deviation (cents)", early, "< 3");
    check (std::abs (top - 50) < 6, "apres le delai : profondeur pour 50 demandes (cents)", top, "44..56");
    check (std::abs (turns - 5) <= 1, "cycles mesures en 1 s pour 5 Hz", turns, "4..6");

    p.vibratoPitchCents = 0; p.vibratoVolumeDb = 3; y = render (s.x, fs, p);
    double lo = 99, hi = -99, flatV = 0;
    for (double t = 0.1; t < 2.3; t += 0.005)
    {
        const auto a = (size_t) (t * fs); const double db = 20 * std::log10 (rms (y, a, a + 960) / rms (s.x, a, a + 960));
        if (t < 0.55) flatV = std::max (flatV, std::abs (db)); else if (t > 1.2) { lo = std::min (lo, db); hi = std::max (hi, db); }
    }
    check (flatV < 0.3, "volume avant le delai (dB)", flatV, "< 0,3");
    check (hi > 2.4 && hi < 3.3 && lo < -2.4 && lo > -3.3, "volume apres le delai, crete a crete (dB) pour 6", hi - lo, "+/-2,4 a 3,3");

    p.vibratoVolumeDb = 0; p.vibratoFormantSemis = 2; y = render (s.x, fs, p);
    double dev = 0; for (double t = 1.2; t < 2.2; t += 0.01) dev = std::max (dev, std::abs (cents (measureHz (y, (size_t) (t * fs), fs, f), f)));
    double moved = 0; for (double t = 1.2; t < 2.0; t += 0.02) moved = std::max (moved, envelopeError (y, s.x, fs, f, t, t + 0.05));
    const double still = envelopeError (y, s.x, fs, f, 0.2, 0.5);
    check (dev < 5, "vibrato de formants : hauteur stable (cents)", dev, "< 5");
    check (moved > still + 1, "vibrato de formants : timbre qui bouge (dB)", moved - still, "> 1");
}

void robustness()
{
    std::mt19937 rng (99); std::uniform_real_distribution<float> u (-1, 1);
    int bad = 0; double top = 0; long blocksRun = 0;
    for (double fs : { 16000.0, 22050.0, 32000.0, 44100.0, 48000.0, 192000.0 })
    {
        Synth s (fs, 41); phrase (s); for (int i = 0; i < 4000; ++i) s.x.push_back (u (rng));
        for (int i = 0; i < 2000; ++i) s.x.push_back (i % 2 ? 1.0f : -1.0f);
        s.x[5000] = std::numeric_limits<float>::quiet_NaN(); s.x[9000] = std::numeric_limits<float>::infinity();
        Engine e; e.prepare (fs); Signal out (4096);
        for (size_t i = 0; i < s.x.size();)
        {
            Params p; p.key = (int) (rng() % 12); p.scale = (Scale) (rng() % (unsigned) Scale::count); p.customNotes = (uint16_t) (rng() & 0xfff);
            p.speedMs = 200 * std::abs (u (rng)); p.amount = std::abs (u (rng)); p.formantSemis = 12 * u (rng);
            p.vibratoDelayMs = 200 * std::abs (u (rng)); p.vibratoRateHz = 12 * std::abs (u (rng)); p.vibratoPitchCents = 200 * std::abs (u (rng)); p.vibratoVolumeDb = 6 * std::abs (u (rng)); p.vibratoFormantSemis = 6 * std::abs (u (rng));
            p.mix = std::abs (u (rng)); p.lowLatency = rng() % 20 == 0;
            e.setParams (p);
            const size_t len = std::min ({ (size_t) (rng() % 2048), s.x.size() - i, out.size() });
            const float* a[] = { s.x.data() + i }; float* b[] = { out.data() };
            e.process (a, b, 1, (int) len);
            for (size_t k = 0; k < len; ++k) { bad += ! std::isfinite (out[k]); top = std::max (top, (double) std::abs (out[k])); }
            i += std::max<size_t> (len, 1); ++blocksRun;
        }
    }
    std::printf ("  %ld blocs, reglages tires au hasard a chaque bloc, NaN et infini injectes\n", blocksRun);
    check (bad == 0, "echantillons non finis en sortie", bad, "0");
    check (top < 8, "crete maximale", top, "< 8");
}

/** Vraies voix : pas de verite terrain, on verifie donc la coherence du resultat. Dossier test-audio/ ou LNTUNE_TEST_AUDIO. */
int voicesFound = 0, voicesShard = 0, voicesShards = 1;
void voices()
{
    const char* env = std::getenv ("LNTUNE_TEST_AUDIO");
    const std::filesystem::path dir = env != nullptr ? env : LNTUNE_TEST_AUDIO_DIR;
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator (dir, ec))
    {
        auto ext = entry.path().extension().string();
        for (char& c : ext) c = (char) std::tolower ((unsigned char) c);
        if (ext == ".wav") files.push_back (entry.path());
    }
    std::sort (files.begin(), files.end());
    for (size_t index = 0; index < files.size(); ++index)
    {
        if ((int) index % voicesShards != voicesShard) continue;
        const std::filesystem::directory_entry entry (files[index]);
        ++voicesFound;
        const auto a = wav::read (entry.path());
        const double fs = a.sampleRate;
        Signal x (std::min (a.length(), (size_t) (60 * fs)), 0.0f);     // une minute par fichier suffit
        for (const auto& c : a.channels) for (size_t i = 0; i < x.size(); ++i) x[i] += c[i] / (float) a.channels.size();
        PitchAnalyzer an; an.prepare (fs);
        std::vector<PitchFrame> fr; PitchFrame f;
        for (float v : x) if (an.push (v, f)) fr.push_back (f);
        int voicedCount = 0, jumps = 0;
        for (size_t i = 1; i < fr.size(); ++i)
        { voicedCount += fr[i].voiced; if (fr[i].voiced && fr[i - 1].voiced && std::abs (cents (fr[i].hz, fr[i - 1].hz)) > 700) ++jumps; }
        std::printf (" %s : %.1f s, %.0f %% voise\n", entry.path().filename().string().c_str(), (double) x.size() / fs, 100.0 * voicedCount / (double) std::max<size_t> (1, fr.size()));
        if (voicedCount < 100) { check (false, "voix detectee (trames)", voicedCount, ">= 100"); continue; }
        // Une voix eraillee est ambigue a l'octave pres : le detecteur peut basculer, c'est la sortie qui fait foi plus bas.
        check (100.0 * jumps / voicedCount < 1.5, "bascules d'octave du detecteur (% des trames voisees)", 100.0 * jumps / voicedCount, "< 1,5");

        const auto y = render (x, fs, presets::robot());
        std::vector<double> off; size_t diff = 0, dry = 0;
        const int g = 8;     // 20 ms de part et d'autre
        for (int i = 2 * g; i + 2 * g < (int) fr.size(); i += 2)
        {
            bool allV = true, allU = true; double lo = 1e9, hi = 0;
            for (int k = -2 * g; k <= 2 * g; ++k) { const auto& q = fr[(size_t) (i + k)]; allU &= ! q.voiced; if (std::abs (k) <= g) { allV &= q.voiced; lo = std::min (lo, (double) q.hz); hi = std::max (hi, (double) q.hz); } }
            const auto c = (size_t) std::max (0.0, fr[(size_t) i].time);
            if (allU) { for (size_t k = c; k < c + (size_t) (0.004 * fs) && k < y.size(); ++k) { ++dry; diff += y[k] != x[k]; } }
            if (allV && cents (hi, lo) < 40)      // note assez stable pour etre jugee
            { const double q = measureHz (y, c, fs, fr[(size_t) i].hz, 1.5); if (q > 0) { const double m = 69 + 12 * std::log2 (q / 440); off.push_back (100 * std::abs (m - std::round (m))); } }
        }
        check (diff == 0, "sons non voises modifies (echantillons)", (double) diff, "0");
        if (off.size() > 20) check (percentile (off, .5) < 5, "robot : ecart median au demi-ton (cents)", percentile (off, .5), "< 5");

        // Avec une annotation x_f0.csv, on juge la hauteur reellement produite, y compris sur les voix eraillees.
        auto csv = entry.path(); csv.replace_filename (entry.path().stem().string() + "_f0.csv");
        if (std::ifstream in (csv); in)
        {
            std::vector<std::pair<double, double>> refs; double t = 0, hz = 0; char comma = 0;
            while (in >> t >> comma >> hz) refs.push_back ({ t, hz });
            int judged = 0, wrong = 0;
            for (size_t i = 5; i + 5 < refs.size(); i += 2)
            {
                double lo = 1e9, hi = 0; for (size_t k = i - 5; k <= i + 5; ++k) { lo = std::min (lo, refs[k].second); hi = std::max (hi, refs[k].second); }
                if (lo <= 0 || cents (hi, lo) > 60) continue;
                const double q = measureHz (y, (size_t) (refs[i].first * fs), fs, refs[i].second, 1.5);
                ++judged; wrong += q <= 0 || std::abs (cents (q, refs[i].second)) > 130;
            }
            if (judged > 50) check (100.0 * wrong / judged < 1, "sortie hors de la note annotee (% des trames stables)", 100.0 * wrong / judged, "< 1");
        }

        const auto win = (size_t) (0.002 * fs); double worst = 0, ref = 0, at = 0;
        auto hf = [&] (const Signal& v, size_t s0, size_t n) { double e = 0; for (size_t i = std::max<size_t> (s0, 2); i < s0 + n; ++i) e = std::max (e, std::abs ((double) v[i] - 2.0 * v[i - 1] + v[i - 2])); return e; };
        for (size_t i = win; i + win < x.size(); i += win) ref = std::max (ref, hf (x, i, win));
        for (size_t i = 12 * win; i + 12 * win < y.size(); i += win) { const double r = hf (y, i, win) / (hf (x, i - 10 * win, 21 * win) + 0.02 * ref); if (r > worst) { worst = r; at = (double) i / fs; } }
        check (worst < 2, "pic aigu ajoute, rapport au voisinage de l'entree", worst, "< 2");
        std::printf ("       (maximum a %.2f s)\n", at);
    }
    if (voicesFound == 0) std::printf ("aucun WAV dans %s\n", dir.string().c_str());
}

void cpu()
{
    for (double fs : rates)
    {
        Synth s (fs, 13); phrase (s);
        Engine e; Params p = presets::robot(); p.formantSemis = 2; p.vibratoPitchCents = 30; e.setParams (p); e.prepare (fs);
        Signal l (64), r (64); std::vector<double> times;
        const auto t0 = std::chrono::steady_clock::now(); size_t done = 0;
        for (int rep = 0; rep < 3; ++rep)
            for (size_t i = 0; i + 64 <= s.x.size(); i += 64)
            {
                const float* a[] = { s.x.data() + i, s.x.data() + i }; float* b[] = { l.data(), r.data() };
                const auto q = std::chrono::steady_clock::now();
                e.process (a, b, 2, 64);
                times.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - q).count()); done += 64;
            }
        const double load = 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / ((double) done / fs);
        char t[80]; std::snprintf (t, sizeof t, "stereo a %.0f Hz, charge d'un coeur (%%)", fs);
        check (load < 5, t, load, "< 5");
        check (100 * percentile (times, .999) * fs / 64 < 50, "  bloc de 64 le plus lent, 99,9e centile (% du delai)", 100 * percentile (times, .999) * fs / 64, "< 50");
    }
}
} // namespace

int main (int argc, char** argv)
{
    const std::map<std::string, void (*)()> suites {
        { "passthrough", passthrough }, { "blocks", blocks }, { "realtime", realtime }, { "detection", detection }, { "robot", robot },
        { "natural", natural }, { "formants", formants }, { "clicks", clicks }, { "phrases", phrases }, { "vibrato", vibratoSuite },
        { "robustness", robustness }, { "voices", voices }, { "cpu", cpu } };
    if (argc < 2 || ! suites.count (argv[1])) { for (const auto& s : suites) std::printf ("%s\n", s.first.c_str()); return 2; }
    if (argc >= 4) { voicesShard = std::atoi (argv[2]); voicesShards = std::max (1, std::atoi (argv[3])); }
    suites.at (argv[1])();
    if (std::string (argv[1]) == "voices" && voicesFound == 0) return 77;     // ignore, et non reussi
    std::printf ("%s : %d echec(s)\n", argv[1], failures);
    return failures == 0 ? 0 : 1;
}
