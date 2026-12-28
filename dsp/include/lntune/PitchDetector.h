// LNtune - AGPL-3.0-only
#pragma once
#include "Fft.h"
#include <vector>

namespace lntune {

struct PitchCandidate
{
    float period = 0;    // en echantillons du signal d'analyse
    float clarity = 0;   // 0..1, maximum de la NSDF
    float flat = 0;      // meme mesure sur un spectre compresse, moins sensible aux formants
};

/** Methode de McLeod (MPM) : fonction de difference normalisee au carre (NSDF) calculee par FFT.
    Fournit tous les maxima utiles ; le choix final revient a PitchTracker. */
class MpmDetector
{
public:
    static constexpr int maxCandidates = 12;

    /** Alloue pour la plus grave des frequences ; configure() peut ensuite etre appele en temps reel. */
    void prepare (double rate, double lowestHz, double highestHz);
    void configure (double lowestHz) noexcept;

    int windowLength() const noexcept { return W; }

    /** x : windowLength() echantillons contigus. Retourne le nombre de candidats. */
    int analyse (const float* x, PitchCandidate* out) noexcept;

    /** Regle d'origine de McLeod : premier maximum >= k * maximum global. */
    static PitchCandidate pickClassic (const PitchCandidate* c, int count, float k = 0.93f) noexcept;

    float rms() const noexcept { return lastRms; }

private:
    double fs = 0, fHigh = 0;
    int W = 0, tauMin = 0, tauMax = 0;
    float lastRms = 0;
    RealFft fft;
    std::vector<float> buf, re, im, acf, nsdf, flatAcf;
};

} // namespace lntune
