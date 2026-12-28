// LNtune - AGPL-3.0-only
#pragma once
#include "Scale.h"

namespace lntune {

struct Params
{
    int key = 0;                    // 0 = do
    Scale scale = Scale::chromatic;
    uint16_t customNotes = 0x0fff;  // utilise quand scale == custom
    float speedMs = 0.0f;           // 0 = instantane
    float amount = 1.0f;            // 0..1
    float formantSemis = 0.0f;

    // Vibrato : une seule sinusoide, qui demarre apres un delai sur chaque note tenue.
    float vibratoDelayMs = 400.0f;
    float vibratoRateHz = 5.5f;
    float vibratoPitchCents = 0.0f;
    float vibratoVolumeDb = 0.0f;
    float vibratoFormantSemis = 0.0f;

    float mix = 1.0f;
    bool lowLatency = false;
};

} // namespace lntune
