// LNtune - AGPL-3.0-only
#pragma once
#include "Decimator.h"
#include "PitchDetector.h"
#include "PitchTracker.h"

namespace lntune {

struct PitchFrame
{
    double time = 0;      // centre de la fenetre, en echantillons d'entree
    float hz = 0;
    float clarity = 0;
    float rms = 0;
    bool voiced = false;
};

/** Analyse de hauteur autonome, reutilisable hors du correcteur (par exemple pour detecter une tonalite). */
class PitchAnalyzer
{
public:
    static constexpr double lowestHz = 65.0, lowestHzFast = 85.0, highestHz = 1250.0;

    void prepare (double sampleRate);
    void reset() noexcept;
    /** Fenetre plus courte pour le mode faible latence. Sans allocation. */
    void setFast (bool fast) noexcept;

    /** Pousse un echantillon ; retourne vrai quand une nouvelle trame est disponible dans frame. */
    bool push (float x, PitchFrame& frame) noexcept;

    int decimation() const noexcept { return dec.factor(); }
    /** Signal d'analyse decime : l'echantillon k correspond a l'instant d'entree k * D + timeOffset(). */
    const MirroredRing& decimated() const noexcept { return ring; }
    /** Ecart entre deux trames, en echantillons d'entree. */
    double frameSpacing() const noexcept { return (double) hop * dec.factor(); }
    int64_t decimatedCount() const noexcept { return count; }
    double timeOffset() const noexcept { return dec.factor() - 1 - dec.groupDelay(); }
    /** Retard entre la derniere entree et le centre de la fenetre, en echantillons d'entree. */
    double frameLag() const noexcept { return 0.5 * mpm.windowLength() * dec.factor() + dec.groupDelay(); }

private:
    Decimator dec;
    MpmDetector mpm;
    PitchTracker tracker;
    MirroredRing ring;
    int64_t count = 0;
    int hop = 0, hopLeft = 0;
};

} // namespace lntune
