// LNtune - AGPL-3.0-only
#pragma once
#include "PitchDetector.h"
#include <array>

namespace lntune {

/** Suivi causal : programmation dynamique sur les candidats, etat "non voise" compris.
    Evite les sauts d'octave sans attendre la fin du signal. */
class PitchTracker
{
public:
    struct Result { float period = 0; float clarity = 0; bool voiced = false; };

    /** Valeurs calibrees avec bench/TrackerTuning.cpp. */
    struct Tuning
    {
        float octaveBias = 0.07f;        // par octave : prefere la periode la plus courte
        float flatWeight = 2.5f;         // poids du spectre compresse dans le choix de l'octave
        float unvoicedStrength = 0.55f;  // clarte au-dessous de laquelle on ne corrige pas
        float jumpCost = 0.3f;           // par octave, pour 10 ms
        float voicingCost = 0.05f;       // par changement voise / non voise, pour 10 ms
    };

    void prepare (double analysisRate, double framesPerSecond, double highestHz) noexcept { prepare (analysisRate, framesPerSecond, highestHz, Tuning()); }
    void prepare (double analysisRate, double framesPerSecond, double highestHz, const Tuning& t) noexcept;
    void reset() noexcept;
    Result process (const PitchCandidate* c, int count, float rms) noexcept;

private:
    struct State { float logPeriod = 0, cost = 0; };
    static constexpr int maxStates = MpmDetector::maxCandidates + 1;
    std::array<State, maxStates> prev {};
    int prevCount = 0;
    Tuning tune;
    float tauMinLog = 0, jumpCost = 0, voicingCost = 0;
};

} // namespace lntune
