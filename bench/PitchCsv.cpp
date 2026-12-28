// LNtune - AGPL-3.0-only
// lntune-pitch entree.wav > hauteur.csv : temps, frequence (0 = non voise), clarte.
#include "../tools/WavFile.h"
#include "lntune/PitchAnalyzer.h"
#include <cstdio>

int main (int argc, char** argv)
{
    if (argc < 2) { std::fputs ("lntune-pitch entree.wav\n", stderr); return 2; }
    try
    {
        const auto a = wav::read (argv[1]);
        lntune::PitchAnalyzer p; p.prepare (a.sampleRate);
        std::puts ("temps,hz,clarte");
        for (size_t i = 0; i < a.length(); ++i)
        {
            float v = 0; for (const auto& c : a.channels) v += c[i];
            lntune::PitchFrame f;
            if (p.push (v / (float) a.channels.size(), f)) std::printf ("%.5f,%.3f,%.3f\n", f.time / a.sampleRate, f.hz, f.clarity);
        }
        return 0;
    }
    catch (const std::exception& e) { std::fprintf (stderr, "Erreur : %s\n", e.what()); return 1; }
}
