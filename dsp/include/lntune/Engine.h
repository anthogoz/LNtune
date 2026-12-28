// LNtune - AGPL-3.0-only
#pragma once
#include "Corrector.h"
#include "MirroredRing.h"
#include "Params.h"
#include "PitchAnalyzer.h"
#include <array>
#include <vector>

namespace lntune {

/** Moteur complet. Ne depend ni de JUCE ni d'un format de plugin.

    Decalage de type PSOLA en flux : deux tetes de lecture, centrees sur les impulsions glottales,
    se relaient en fondu a chaque periode de sortie. Hors des sons voises, les deux tetes lisent
    le signal d'origine et la sortie est identique au bit pres a l'entree retardee. */
class Engine
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double normalLatencySeconds = 0.024, lowLatencySeconds = 0.006;

    struct Readout { float inMidi = 0, outMidi = 0; int note = -1; bool voiced = false; };

    void prepare (double sampleRate);
    void reset() noexcept;

    // Tout ce qui suit est utilisable dans le thread audio : ni allocation, ni verrou.
    void setParams (const Params& p) noexcept;
    int latencySamples() const noexcept { return latencyFor (params.lowLatency); }
    int latencyFor (bool low) const noexcept { return low ? latLow : latNormal; }
    /** in et out peuvent designer les memes tampons. */
    void process (const float* const* in, float* const* out, int channels, int numSamples) noexcept;
    Readout readout() const noexcept { return last; }
    /** Trames de correction deja calculees, pour l'affichage. Seules les 256 dernieres sont conservees. */
    int64_t frameTotal() const noexcept { return frameCount; }
    const Correction& frameAt (int64_t i) const noexcept { return frames[(size_t) (i & 255)]; }

private:
    struct Head
    {
        double ts = 0;        // centre de la fenetre, temps de sortie
        double d = 0;         // decalage source - sortie
        double r = 1;         // vitesse de lecture (formants)
        double reach = 1e9;   // demi-largeur maximale de la fenetre
        float gain = 1;
        int table = 0;
        bool voiced = false;
        double period = 0;
        bool plain() const noexcept { return d == 0 && r == 1 && gain == 1.0f; }
    };

    double fs = 48000;
    int latNormal = 0, latLow = 0, L = 0;
    int64_t n = 0;                  // nombre d'echantillons deja ecrits
    Params params;
    bool activeLow = false;

    std::array<MirroredRing, maxChannels> ring;
    MirroredRing mono;
    PitchAnalyzer analyzer;
    Corrector corrector;

    std::array<Correction, 256> frames {};
    int64_t frameCount = 0;
    double frameSpacing = 1;

    Head cur, nxt;
    Readout last;
    float mix = 1, smooth = 0, fade = 1, fadeStep = 0;

    static constexpr int taps = 16, phases = 512, tables = 7;
    std::vector<float> sinc;
    std::vector<float> window;      // demi-fenetre de Hann tabulee

    void onFrame (const PitchFrame& f) noexcept;
    Correction lookup (double time) const noexcept;
    void restartHeads (int64_t t) noexcept;
    void nextEpoch() noexcept;
    double refineLag (double source, double lag, double period) const noexcept;
    double pulseOffset (double source, double period, double range) const noexcept;
    float read (const MirroredRing& x, double pos, int table) const noexcept;
    float hann (double x) const noexcept;
};

} // namespace lntune
