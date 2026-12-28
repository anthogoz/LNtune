// LNtune - AGPL-3.0-only
// Calibre PitchTracker : reglage sur les extraits impairs et le synthetique, verification sur les extraits pairs.
#include "Cases.h"
#include "lntune/Decimator.h"
#include "lntune/PitchDetector.h"
#include "lntune/PitchTracker.h"
#include <atomic>
#include <cstdio>
#include <thread>

using namespace lntune;

namespace {
struct Frame { PitchCandidate c[MpmDetector::maxCandidates]; int count; float rms, ref; bool judged; };
struct Track { std::vector<Frame> frames; double rate = 0; int group = 0; };   // 0 synthetique, 1 calibrage, 2 verification
struct Tally { double v = 0, hit = 0, oct = 0, miss = 0, u = 0, fa = 0, flips = 0; };

template <class F> void parallel (size_t n, F&& f)
{
    std::atomic<size_t> next { 0 }; std::vector<std::thread> pool;
    for (int k = 0; k < 14; ++k) pool.emplace_back ([&] { for (size_t i = next++; i < n; i = next++) f (i); });
    for (auto& t : pool) t.join();
}

Track analyse (const bench::Case& c, int group)
{
    Track t; t.group = group;
    Decimator dec; dec.prepare (c.fs); t.rate = dec.outputRate();
    MpmDetector d; d.prepare (t.rate, 65, 1250);
    std::vector<float> y; for (float v : c.x) { float o; if (dec.push (v, o)) y.push_back (o); }
    const int W = d.windowLength(), D = dec.factor(); const auto g = (int64_t) (0.02 * c.fs);
    for (int e = W; e <= (int) y.size(); e += 60)
    {
        Frame f {}; f.count = d.analyse (y.data() + e - W, f.c); f.rms = d.rms();
        const auto n = (int64_t) ((e - W + 0.5 * (W - 1)) * D + D - 1 - dec.groupDelay());
        if (n >= g && n + g < (int64_t) c.f0.size())
        { f.ref = c.f0[(size_t) n]; f.judged = (f.ref > 0) == (c.f0[(size_t) (n - g)] > 0) && (f.ref > 0) == (c.f0[(size_t) (n + g)] > 0); }
        t.frames.push_back (f);
    }
    return t;
}

void evaluate (const Track& t, const PitchTracker::Tuning& p, Tally& s)
{
    PitchTracker tr; tr.prepare (t.rate, t.rate / 60, 1250, p);
    float before = 0;
    for (const auto& f : t.frames)
    {
        const auto r = tr.process (f.c, f.count, f.rms);
        s.flips += r.voiced && before > 0 && std::abs (testvoice::cents (r.period, before)) > 700;
        before = r.voiced ? r.period : 0;
        if (! f.judged) continue;
        if (f.ref <= 0) { ++s.u; s.fa += r.voiced; continue; }
        ++s.v;
        if (! r.voiced) { ++s.miss; continue; }
        const double e = std::abs (testvoice::cents (t.rate / r.period, f.ref));
        s.hit += e < 50; s.oct += e > 600;
    }
}
void show (const char* name, const Tally& s) { std::printf ("  %-14s juste %6.2f  octave %5.2f  manque %5.2f  faux %5.2f  bascules %4.0f\n", name, 100 * s.hit / s.v, 100 * s.oct / s.v, 100 * s.miss / s.v, 100 * s.fa / std::max (1.0, s.u), s.flips); }
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::puts ("lntune-tracker-tuning dossier"); return 2; }
    auto synth = bench::makeCases(); const auto real = bench::loadCases (argv[1]);
    std::erase_if (synth, [] (const bench::Case& c) { return c.name.find ("sous-harm") != std::string::npos; });   // octave ambigue par construction
    std::vector<Track> tracks (synth.size() + real.size());
    parallel (tracks.size(), [&] (size_t i) { tracks[i] = i < synth.size() ? analyse (synth[i], 0) : analyse (real[i - synth.size()], 1 + (int) ((i - synth.size()) % 2)); });

    std::vector<PitchTracker::Tuning> grid { PitchTracker::Tuning() };
    for (float b : { 0.035f, 0.05f, 0.07f, 0.1f, 0.15f, 0.2f, 0.3f }) for (float w : { 1.0f, 1.5f, 2.5f, 4.0f, 6.0f, 10.0f }) for (float j : { 0.15f, 0.3f, 0.5f, 0.9f, 1.5f }) for (float u : { 0.5f, 0.55f, 0.62f }) for (float v : { 0.03f, 0.05f, 0.1f })
        grid.push_back ({ b, w, u, j, v });
    std::vector<std::array<Tally, 3>> res (grid.size());
    parallel (grid.size(), [&] (size_t k) { for (const auto& t : tracks) evaluate (t, grid[k], res[k][(size_t) t.group]); });

    // Une erreur d'octave s'entend bien plus qu'une trame laissee sans correction.
    auto cost = [&] (size_t k) { auto part = [] (const Tally& s) { return 4 * s.oct / s.v + (s.v - s.hit) / s.v + 0.05 * s.fa / std::max (1.0, s.u); }; return part (res[k][1]) + 0.5 * part (res[k][0]); };
    std::vector<size_t> order (grid.size()); for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return cost (a) < cost (b); });
    auto print = [&] (size_t k) { const auto& g = grid[k]; std::printf ("biais %.3f  spectre %.1f  saut %.1f  seuil %.2f  voisement %.2f\n", g.octaveBias, g.flatWeight, g.jumpCost, g.unvoicedStrength, g.voicingCost); show ("synthetique", res[k][0]); show ("calibrage", res[k][1]); show ("verification", res[k][2]); };
    std::puts ("== reglage actuel"); print (0);
    std::puts ("== meilleurs"); for (size_t k = 0; k < 5; ++k) print (order[k]);
    std::puts ("== effet du cout de saut, biais 0.07, spectre 2.5, seuil 0.55, voisement 0.05");
    for (float j : { 0.3f, 0.6f, 0.9f, 1.5f, 2.5f, 4.0f, 7.0f })
    {
        std::array<Tally, 3> r; for (const auto& t : tracks) evaluate (t, { 0.07f, 2.5f, 0.55f, j, 0.05f }, r[(size_t) t.group]);
        std::printf ("saut %.1f\n", j); show ("synthetique", r[0]); show ("calibrage", r[1]); show ("verification", r[2]);
    }
    std::puts ("== extraits les plus difficiles avec le meilleur");
    std::vector<std::pair<double, size_t>> hard;
    for (size_t i = synth.size(); i < tracks.size(); ++i) { Tally t; evaluate (tracks[i], grid[order[0]], t); hard.push_back ({ t.oct / std::max (1.0, t.v), i }); }
    std::sort (hard.rbegin(), hard.rend());
    for (size_t k = 0; k < std::min<size_t> (4, hard.size()); ++k) { Tally t; evaluate (tracks[hard[k].second], grid[order[0]], t); show (real[hard[k].second - synth.size()].name.c_str(), t); }
}
