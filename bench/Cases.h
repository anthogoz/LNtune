// LNtune - AGPL-3.0-only
// Signaux de reference partages par les bancs : synthetiques, ou vraies voix annotees.
#pragma once
#include "../tests/SynthVoice.h"
#include "../tools/WavFile.h"
#include <filesystem>
#include <sstream>
#include <string>

namespace bench {
using namespace testvoice;

struct Case { std::string name; std::vector<float> x, f0; double fs = 48000; };
std::vector<Case> makeCases()
{
    std::vector<Case> out;
    auto add = [&] (std::string name, auto fill) { Synth s (48000, (unsigned) out.size() + 1); fill (s); out.push_back ({ std::move (name), s.x, s.f0 }); };
    auto vib = [] (double f) { return [f] (double t) { return f * std::exp2 (0.5 * std::sin (2 * std::numbers::pi * 5.5 * t) / 12.0); }; };
    add ("vibrato 82-1047 Hz", [&] (Synth& s) {
        int i = 0;
        for (double f : { 82.4, 110.0, 164.8, 220.0, 329.6, 440.0, 659.3, 880.0, 1046.5 })
        { VoiceOptions o; o.vowel = i % 3 == 0 ? vowelA : i % 3 == 1 ? vowelI : vowelO; ++i; s.voiced (0.7, vib (f), o); s.silence (0.1); } });
    add ("glissandos d'octave", [&] (Synth& s) {
        for (double f : { 90.0, 150.0, 300.0, 500.0 })
        { s.voiced (0.6, [f] (double t) { return f * std::exp2 (t / 0.6); }); s.silence (0.1); s.voiced (0.6, [f] (double t) { return 2 * f * std::exp2 (-t / 0.6); }); s.silence (0.1); } });
    add ("voix craquee", [&] (Synth& s) {
        for (double f : { 85.0, 120.0, 180.0, 240.0 }) { VoiceOptions o; o.subharmonic = 0.12; o.jitterCents = 20; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("fondamentale faible", [&] (Synth& s) {
        for (double f : { 85.0, 110.0, 150.0, 200.0 }) { VoiceOptions o; o.highpassHz = 400; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("souffle et bruit", [&] (Synth& s) {
        for (double f : { 100.0, 180.0, 320.0, 600.0 }) { VoiceOptions o; o.breath = 0.25; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("syllabes s/t + voyelles", [&] (Synth& s) {
        int i = 0;
        for (double f : { 130.0, 196.0, 147.0, 262.0, 98.0, 330.0, 220.0, 392.0 })
        { s.noise (0.12, 0.08); VoiceOptions o; o.vowel = i++ % 2 ? vowelI : vowelA; s.voiced (0.25, vib (f), o); s.noise (0.015, 0.2, 3000); s.silence (0.06); } });
    add ("tres craquee (sous-harm. 35 %)", [&] (Synth& s) {
        for (double f : { 95.0, 140.0, 200.0, 280.0 }) { VoiceOptions o; o.subharmonic = 0.35; o.jitterCents = 25; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("bruit fort (RSB 6 dB)", [&] (Synth& s) {
        for (double f : { 90.0, 150.0, 260.0, 500.0, 900.0 }) { VoiceOptions o; o.breath = 0.5; s.voiced (0.8, vib (f), o); s.silence (0.1); } });
    add ("premier formant sur l'harmonique 2", [&] (Synth& s) {
        for (double f : { 150.0, 225.0, 350.0 }) { VoiceOptions o; o.vowel.f[0] = 2 * f; o.vowel.b[0] = 30; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("formant sur H2, largeur realiste", [&] (Synth& s) {
        for (double f : { 150.0, 225.0, 350.0, 450.0 }) { VoiceOptions o; o.vowel.f[0] = 2 * f; o.vowel.b[0] = 70; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("formant sur H3, largeur realiste", [&] (Synth& s) {
        for (double f : { 110.0, 160.0, 230.0, 300.0 }) { VoiceOptions o; o.vowel.f[0] = 3 * f; o.vowel.b[0] = 60; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    add ("sous-harmonique 20 %", [&] (Synth& s) {
        for (double f : { 95.0, 140.0, 200.0, 280.0 }) { VoiceOptions o; o.subharmonic = 0.2; o.jitterCents = 20; s.voiced (1.0, vib (f), o); s.silence (0.1); } });
    return out;
}

/** Vraies voix annotees : x.wav et x_f0.csv (temps en secondes, frequence, 0 = non voise). */
std::vector<Case> loadCases (const std::filesystem::path& dir)
{
    std::vector<Case> out;
    for (const auto& e : std::filesystem::directory_iterator (dir))
    {
        if (e.path().extension() != ".wav") continue;
        auto csv = e.path(); csv.replace_filename (e.path().stem().string() + "_f0.csv");
        std::ifstream f (csv);
        if (! f) continue;
        const auto a = wav::read (e.path());
        Case c; c.name = e.path().stem().string(); c.x = a.channels[0]; c.fs = a.sampleRate; c.f0.assign (c.x.size(), 0.0f);
        std::vector<std::pair<double, float>> ref;
        for (std::string line; std::getline (f, line);) { double t; float hz; char comma; std::istringstream is (line); if (is >> t >> comma >> hz) ref.push_back ({ t, hz }); }
        size_t k = 0;
        for (size_t i = 0; i < c.f0.size() && ! ref.empty(); ++i)
        { const double t = (double) i / c.fs; while (k + 1 < ref.size() && std::abs (ref[k + 1].first - t) <= std::abs (ref[k].first - t)) ++k; c.f0[i] = ref[k].second; }
        out.push_back (std::move (c));
    }
    return out;
}

} // namespace bench
