// LNtune - AGPL-3.0-only
// Genere un chant synthetique volontairement faux, en do majeur, pour les fichiers avant/apres.
#include "../tests/SynthVoice.h"
#include "../tools/WavFile.h"
#include <cstdio>

int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    using namespace testvoice;
    const double fs = 48000;
    Synth s (fs, 4);
    struct Note { double midi, off, sec; int vowel; bool s; };
    const Note song[] = { { 60, -35, .45, 0, true }, { 62, 30, .4, 1, false }, { 64, -40, .7, 0, true }, { 67, 35, .45, 2, false }, { 65, 25, .4, 1, true },
                          { 64, -30, .45, 0, false }, { 62, 40, 1.3, 2, true }, { 57, -30, .45, 0, true }, { 59, 35, .4, 1, false }, { 60, -25, 2.2, 0, true } };
    s.silence (0.3);
    for (const auto& n : song)
    {
        if (n.s) s.noise (0.11, 0.035); else s.noise (0.012, 0.09, 3000);
        VoiceOptions o; o.vowel = n.vowel == 0 ? vowelA : n.vowel == 1 ? vowelI : vowelO; o.breath = 0.03; o.jitterCents = 9;
        s.voiced (n.sec, [n] (double t)
        {
            const double scoop = -90 * std::exp (-t / 0.05), vib = t > 0.5 ? 18 * std::sin (2 * std::numbers::pi * 5.2 * t) : 0;
            return 440 * std::exp2 ((n.midi - 69) / 12 + (n.off + scoop + vib) / 1200);
        }, o);
        s.silence (0.05);
    }
    s.silence (0.3);
    wav::Audio a; a.sampleRate = fs; a.channels = { s.x };
    try { wav::write (argv[1], a); } catch (const std::exception& e) { std::fprintf (stderr, "%s\n", e.what()); return 1; }
}
