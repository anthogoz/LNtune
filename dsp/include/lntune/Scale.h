// LNtune - AGPL-3.0-only
#pragma once
#include <cstdint>

namespace lntune {

enum class Scale { chromatic, major, minor, phrygian, custom, count };

/** Masque de 12 bits : bit 0 = do, bit 11 = si. */
constexpr uint16_t scaleMask (Scale s, int key, uint16_t customNotes) noexcept
{
    uint16_t rel = 0x0fff;
    switch (s)
    {
        case Scale::major:     rel = 0b101010110101; break;
        case Scale::minor:     rel = 0b010110101101; break;
        case Scale::phrygian:  rel = 0b010110101011; break;     // mineur, deuxieme note un demi-ton plus bas
        case Scale::custom:    return (uint16_t) (customNotes & 0x0fff);
        case Scale::chromatic:
        case Scale::count:     return 0x0fff;
    }
    const int k = ((key % 12) + 12) % 12;
    return (uint16_t) (((rel << k) | (rel >> (12 - k))) & 0x0fff);
}

} // namespace lntune
