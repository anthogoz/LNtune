// LNtune - AGPL-3.0-only
// Outil en ligne de commande : lntune-cli entree.wav sortie.wav [options]
#include "../WavFile.h"
#include "lntune/Engine.h"
#include "lntune/Presets.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace {
const char* help = R"(lntune-cli input.wav output.wav [options]

  --preset natural|robot        starting point (default: natural)
  --key C|C#|D|...|B            key (default: C)
  --scale chromatic|major|minor|phrygian
  --speed MS                    correction speed, 0 = instant
  --amount 0..100               correction amount
  --formant SEMITONES           -12..12
  --vibrato-delay MS            wait before the vibrato starts
  --vibrato-rate HZ
  --vibrato-pitch CENTS         pitch depth
  --vibrato-volume DB           volume depth
  --vibrato-formant SEMITONES   formant depth
  --mix 0..100                  blend with the original voice
  --low-latency                 low latency mode
  --keep-latency                do not realign the output with the input
)";
const char* keys[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char* scales[] = { "chromatic", "major", "minor", "phrygian" };

template <size_t N> int find (const char* const (&list)[N], const std::string& v)
{
    for (size_t i = 0; i < N; ++i) if (v == list[i]) return (int) i;
    throw std::runtime_error ("unknown value: " + v);
}
}

int run (int argc, char** argv)
{
    if (argc < 3) { std::fputs (help, stderr); return 2; }
    lntune::Params p = lntune::presets::natural();
    bool keepLatency = false;
    // Le prereglage s'applique d'abord, quel que soit son rang dans la commande.
    for (int i = 3; i + 1 < argc; ++i)
        if (std::string (argv[i]) == "--preset")
        {
            const std::string v = argv[i + 1];
            if (v == "robot") p = lntune::presets::robot();
            else if (v != "natural") throw std::runtime_error ("unknown preset: " + v);
        }
    for (int i = 3; i < argc; ++i)
    {
        const std::string o = argv[i];
        if (o == "--low-latency") { p.lowLatency = true; continue; }
        if (o == "--keep-latency") { keepLatency = true; continue; }
        if (i + 1 >= argc) throw std::runtime_error ("missing value for " + o);
        const std::string v = argv[++i];
        auto num = [&] (float lo, float hi)
        {
            char* end = nullptr;
            const float f = std::strtof (v.c_str(), &end);
            if (end == v.c_str() || *end != 0) throw std::runtime_error ("number expected for " + o);
            return std::clamp (f, lo, hi);
        };
        if (o == "--preset") {}
        else if (o == "--key") p.key = find (keys, v);
        else if (o == "--scale") p.scale = (lntune::Scale) find (scales, v);
        else if (o == "--speed") p.speedMs = num (0, 1000);
        else if (o == "--amount") p.amount = num (0, 100) / 100;
        else if (o == "--formant") p.formantSemis = num (-12, 12);
        else if (o == "--vibrato-delay") p.vibratoDelayMs = num (0, 5000);
        else if (o == "--vibrato-rate") p.vibratoRateHz = num (0.1f, 12);
        else if (o == "--vibrato-pitch") p.vibratoPitchCents = num (0, 200);
        else if (o == "--vibrato-volume") p.vibratoVolumeDb = num (0, 12);
        else if (o == "--vibrato-formant") p.vibratoFormantSemis = num (0, 6);
        else if (o == "--mix") p.mix = num (0, 100) / 100;
        else throw std::runtime_error ("unknown option: " + o);
    }

    const std::filesystem::path src = argv[1], dst = argv[2];
    if (std::filesystem::exists (dst) && std::filesystem::equivalent (src, dst)) throw std::runtime_error ("input and output are the same file");
    auto a = wav::read (src);
    if (a.channels.size() > 2) throw std::runtime_error ("mono or stereo only");
    if (a.sampleRate < 16000 || a.sampleRate > 384000) throw std::runtime_error ("unsupported sample rate");

    lntune::Engine e;
    e.setParams (p);
    e.prepare (a.sampleRate);
    const size_t n = a.length(), lat = (size_t) e.latencySamples();
    for (auto& c : a.channels) c.resize (n + lat, 0.0f);
    for (size_t i = 0; i < n + lat; i += 512)
    {
        float* io[2] = { a.channels[0].data() + i, a.channels.back().data() + i };
        e.process (io, io, (int) a.channels.size(), (int) std::min<size_t> (512, n + lat - i));
    }
    for (auto& c : a.channels)
        if (keepLatency) c.resize (n);
        else c.erase (c.begin(), c.begin() + (std::ptrdiff_t) lat);
    wav::write (dst, a);
    std::printf ("%s: %.2f s, %.0f Hz, latency %zu samples (%.1f ms)%s\n", dst.filename().string().c_str(),
                 (double) n / a.sampleRate, a.sampleRate, lat, 1000.0 * (double) lat / a.sampleRate, keepLatency ? "" : ", compensated");
    return 0;
}

int main (int argc, char** argv)
{
    try { return run (argc, argv); }
    catch (const std::exception& e) { std::fprintf (stderr, "Error: %s\n", e.what()); return 1; }
}
