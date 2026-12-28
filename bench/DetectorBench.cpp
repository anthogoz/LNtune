// LNtune - AGPL-3.0-only
// Compare MPM et pYIN a fenetre et pas identiques, sur des signaux a hauteur connue.
#include "Cases.h"
#include "Pyin.h"
#include "lntune/Decimator.h"
#include "lntune/PitchDetector.h"
#include "lntune/PitchTracker.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

using namespace lntune;
using namespace testvoice;
using namespace bench;

namespace {
struct Score { std::vector<double> err; int voiced = 0, hit = 0, octave = 0, gross = 0, missed = 0, unvoiced = 0, falseAlarm = 0; double seconds = 0; };

constexpr double lo = 65, hi = 1250;

template <class Detect>
Score run (const Case& c, int W, int lagFrames, bool yinCentre, Detect&& detect)
{
    const double fs = c.fs;
    Decimator dec; dec.prepare (fs);
    const int D = dec.factor(), hop = 60;
    std::vector<float> y;
    for (float v : c.x) { float o; if (dec.push (v, o)) y.push_back (o); }
    Score s;
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<float> est; std::vector<int> start;
    for (int e = W; e <= (int) y.size(); e += hop) { est.push_back (detect (y.data() + e - W)); start.push_back (e - W); }
    s.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    for (size_t i = 0; i + (size_t) lagFrames < est.size(); ++i)
    {
        const float f = est[i + (size_t) lagFrames];
        // Centre effectif : W/2 pour la NSDF ; (W/2 + periode) / 2 pour YIN, qui integre sur une demi-fenetre fixe.
        const double mid = yinCentre && f > 0 ? 0.5 * (W / 2 + dec.outputRate() / f) : 0.5 * (W - 1);
        const auto n = (int64_t) ((start[i] + mid) * D + D - 1 - dec.groupDelay());
        const int guard = (int) (0.02 * fs);
        if (n < guard || n + guard >= (int64_t) c.f0.size()) continue;
        const float ref = c.f0[(size_t) n];
        const bool solid = (ref > 0) == (c.f0[(size_t) (n - guard)] > 0) && (ref > 0) == (c.f0[(size_t) (n + guard)] > 0);
        if (! solid) continue;      // les transitions sont jugees par les tests du moteur
        if (ref > 0)
        {
            ++s.voiced;
            if (f <= 0) { ++s.missed; continue; }
            const double e = cents (f, ref);
            if (std::abs (e) < 50) { ++s.hit; s.err.push_back (std::abs (e)); }
            else { ++s.gross; if (std::abs (std::abs (e) - 1200) < 100 || std::abs (std::abs (e) - 1902) < 100 || std::abs (std::abs (e) - 2400) < 100) ++s.octave; }
        }
        else { ++s.unvoiced; if (f > 0) ++s.falseAlarm; }
    }
    return s;
}

double pct (std::vector<double> v, double p) { if (v.empty()) return 0; std::sort (v.begin(), v.end()); return v[(size_t) (p * (double) (v.size() - 1))]; }
} // namespace

int main (int argc, char** argv)
{
    const bool real = argc > 1;
    const auto cases = real ? loadCases (argv[1]) : makeCases();
    if (cases.empty()) { std::puts ("aucun cas"); return 1; }
    const char* names[] = { "MPM brut", "MPM + suivi", "pYIN retard 0", "pYIN retard 4 (10 ms)" };
    std::vector<std::vector<Score>> all (4, std::vector<Score> (cases.size()));
    auto job = [&] (size_t m, size_t i)
    {
        Decimator probe; probe.prepare (cases[i].fs);
        const double r = probe.outputRate();
        if (m < 2)
        {
            MpmDetector d; d.prepare (r, lo, hi);
            PitchTracker t; t.prepare (r, r / 60, hi);
            all[m][i] = run (cases[i], d.windowLength(), 0, false, [&] (const float* x) {
                PitchCandidate c[MpmDetector::maxCandidates];
                const int n = d.analyse (x, c);
                if (m == 0) { const auto p = MpmDetector::pickClassic (c, n); return p.clarity > 0.62f && d.rms() > 0.0006f ? (float) (r / p.period) : 0.0f; }
                const auto q = t.process (c, n, d.rms());
                return q.voiced ? (float) (r / q.period) : 0.0f; });
        }
        else { const int lag = m == 2 ? 0 : 4; Pyin p (r, lo, hi, lag); all[m][i] = run (cases[i], p.windowLength(), lag, true, [&] (const float* x) { return p.process (x); }); }
    };
    // Precision : un fil par cas. Le cout CPU est remesure ensuite, seul.
    std::vector<std::thread> pool;
    std::atomic<size_t> next { 0 };
    for (size_t k = 0; k < std::min<size_t> (12, cases.size()); ++k)
        pool.emplace_back ([&] { for (size_t i = next++; i < cases.size(); i = next++) for (size_t m = 0; m < 4; ++m) job (m, i); });
    for (auto& t : pool) t.join();
    if (real)
    {
        std::printf ("%zu extraits de vrai chant\n  %-24s %8s %8s %8s %8s %8s %8s\n", cases.size(), "", "mediane", "p95", "juste%", "octave%", "manque%", "faux%");
        for (size_t m = 0; m < 4; ++m)
        {
            Score s;
            for (const auto& q : all[m]) { s.err.insert (s.err.end(), q.err.begin(), q.err.end()); s.voiced += q.voiced; s.hit += q.hit; s.octave += q.octave; s.missed += q.missed; s.unvoiced += q.unvoiced; s.falseAlarm += q.falseAlarm; }
            const double v = std::max (1, s.voiced) / 100.0, u = std::max (1, s.unvoiced) / 100.0;
            std::printf ("  %-24s %7.2fc %7.2fc %8.2f %8.2f %8.2f %8.2f\n", names[m], pct (s.err, .5), pct (s.err, .95), s.hit / v, s.octave / v, s.missed / v, s.falseAlarm / u);
        }
        std::puts ("  extraits les plus difficiles pour MPM + suivi :");
        std::vector<size_t> order (cases.size()); for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        auto rate = [&] (size_t i) { return (double) all[1][i].hit / std::max (1, all[1][i].voiced); };
        std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return rate (a) < rate (b); });
        for (size_t k = 0; k < std::min<size_t> (6, order.size()); ++k)
        { const auto& q = all[1][order[k]]; const double v = std::max (1, q.voiced) / 100.0; std::printf ("    %-14s juste %6.2f %%  octave %5.2f %%  manque %5.2f %%\n", cases[order[k]].name.c_str(), q.hit / v, q.octave / v, q.missed / v); }
        return 0;
    }
    for (size_t i = 0; i < cases.size(); ++i)
    {
        std::printf ("\n%s\n  %-24s %8s %8s %8s %8s %8s %8s\n", cases[i].name.c_str(), "", "mediane", "p95", "juste%", "octave%", "manque%", "faux%");
        for (size_t m = 0; m < 4; ++m)
        {
            const auto& s = all[m][i];
            const double v = std::max (1, s.voiced) / 100.0, u = std::max (1, s.unvoiced) / 100.0;
            std::printf ("  %-24s %7.2fc %7.2fc %8.2f %8.2f %8.2f %8.2f\n", names[m], pct (s.err, .5), pct (s.err, .95), s.hit / v, s.octave / v, s.missed / v, s.falseAlarm / u);
        }
    }
    std::printf ("\nCout (un seul fil, %% du temps reel a 48 kHz)\n");
    for (size_t m = 0; m < 4; ++m) { job (m, 0); std::printf ("  %-24s %.2f %%\n", names[m], 100 * all[m][0].seconds / ((double) cases[0].x.size() / cases[0].fs)); }
}
