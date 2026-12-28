// LNtune - AGPL-3.0-only
#pragma once
#include "MirroredRing.h"

namespace lntune {

/** Ramene le signal d'analyse vers 22-24 kHz pour un cout independant de la frequence d'echantillonnage. */
class Decimator
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    int factor() const noexcept { return D; }
    double outputRate() const noexcept { return outRate; }
    /** Retard de groupe, en echantillons d'entree. */
    int groupDelay() const noexcept { return half; }

    /** Retourne vrai quand un echantillon decime est disponible. */
    bool push (float x, float& y) noexcept;

private:
    int D = 1, half = 0, phase = 0;
    double outRate = 0;
    int64_t pos = 0;
    float hpState = 0, hpPrev = 0, hpCoef = 0;
    std::vector<float> taps;
    MirroredRing ring;
};

} // namespace lntune
