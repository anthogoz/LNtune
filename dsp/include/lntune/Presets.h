// LNtune - AGPL-3.0-only
#pragma once
#include "Params.h"

namespace lntune::presets {

/** Correction discrete : le vibrato et les inflexions du chanteur passent. */
inline Params natural() noexcept
{
    Params p;
    p.speedMs = 80.0f;
    p.amount = 0.9f;
    return p;
}

/** Effet robot : la note est imposee immediatement. */
inline Params robot() noexcept
{
    Params p;
    p.speedMs = 0.0f;
    p.amount = 1.0f;
    return p;
}

} // namespace lntune::presets
