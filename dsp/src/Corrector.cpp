// LNtune - AGPL-3.0-only
#include "lntune/Corrector.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace lntune {

void Corrector::prepare (double secondsPerFrame) noexcept { dt = secondsPerFrame; reset(); }

void Corrector::reset() noexcept
{
    note = -1; corr = decide = held = vibPhase = 0; gap = 1; active = false;
}

int Corrector::nearest (double midi, uint16_t mask, int current, double hysteresis) noexcept
{
    int best = -1;
    double bestDist = 1e9;
    const int centre = (int) std::lround (midi);
    for (int n = centre - 12; n <= centre + 12; ++n)
    {
        if (n < 0 || ((mask >> (n % 12)) & 1) == 0) continue;
        const double d = std::abs (midi - n) - (n == current ? hysteresis : 0.0);
        if (d < bestDist) { bestDist = d; best = n; }
    }
    return best;
}

Correction Corrector::process (const PitchFrame& f, const Params& p) noexcept
{
    Correction out;
    out.time = f.time;
    if (! f.voiced)
    {
        // Une coupure tres breve ne relance ni la note ni le vibrato.
        gap += dt;
        if (gap > 0.03) { active = false; note = -1; corr = 0; held = 0; vibPhase = 0; }
        return out;
    }
    gap = 0;
    const double midi = 69.0 + 12.0 * std::log2 (f.hz / 440.0);
    const double slowness = std::clamp ((double) p.speedMs / 100.0, 0.0, 1.0);
    if (! active) { active = true; decide = midi; }
    // Le choix de la note suit la hauteur moyenne, pour qu'un vibrato ne fasse pas osciller la cible.
    // Un vrai changement de note, lui, est suivi tout de suite.
    const double tauDecide = 0.12 * slowness;
    if (std::abs (midi - decide) > 0.8) decide = midi;
    decide += (midi - decide) * (tauDecide > 0 ? 1 - std::exp (-dt / tauDecide) : 1.0);

    const int target = nearest (decide, scaleMask (p.scale, p.key, p.customNotes), note, 0.10 + 0.15 * slowness);
    if (target != note) { note = target; held = 0; vibPhase = 0; }
    held += dt;

    const double tau = 0.001 * p.speedMs;
    const double wanted = target >= 0 ? p.amount * (target - midi) : 0.0;
    corr += (wanted - corr) * (tau > 1e-4 ? 1 - std::exp (-dt / tau) : 1.0);

    const double sinceDelay = held - 0.001 * p.vibratoDelayMs;
    double vib = 0;
    if (sinceDelay > 0)
    {
        vibPhase += dt * p.vibratoRateHz;
        vibPhase -= std::floor (vibPhase);
        const double e = std::min (1.0, sinceDelay / 0.25);     // entree douce, 250 ms
        vib = std::sin (2 * std::numbers::pi * vibPhase) * e * e * (3 - 2 * e);
    }

    out.voiced = true;
    out.note = note;
    out.inMidi = (float) midi;
    out.vibrato = (float) vib;
    out.outMidi = (float) (midi + corr + 0.01 * p.vibratoPitchCents * vib);
    out.rigidity = (float) (p.amount * std::exp (-tau / 0.02));
    return out;
}

} // namespace lntune
