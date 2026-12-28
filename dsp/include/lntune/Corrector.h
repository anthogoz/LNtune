// LNtune - AGPL-3.0-only
#pragma once
#include "Params.h"
#include "PitchAnalyzer.h"

namespace lntune {

struct Correction
{
    double time = 0;
    bool voiced = false;
    float inMidi = 0, outMidi = 0;
    int note = -1;
    float rigidity = 0;   // 1 = hauteur imposee (robot), 0 = micro-variations conservees
    float vibrato = 0;    // -1..1, enveloppe de demarrage comprise
};

/** Transforme la hauteur mesuree en hauteur cible. Un appel par trame d'analyse. */
class Corrector
{
public:
    void prepare (double secondsPerFrame) noexcept;
    void reset() noexcept;
    Correction process (const PitchFrame& f, const Params& p) noexcept;

private:
    double dt = 0.0025;
    int note = -1;
    double corr = 0, decide = 0, held = 0, gap = 1, vibPhase = 0;
    bool active = false;

    static int nearest (double midi, uint16_t mask, int current, double hysteresis) noexcept;
};

} // namespace lntune
