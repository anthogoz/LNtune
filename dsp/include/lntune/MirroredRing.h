// LNtune - AGPL-3.0-only
#pragma once
#include <cstdint>
#include <vector>

namespace lntune {

/** Historique circulaire ecrit en double : toute plage de longueur <= capacity() se lit de facon contigue. */
class MirroredRing
{
public:
    void prepare (int minCapacity)
    {
        cap = 1;
        while (cap < minCapacity) cap *= 2;
        data.assign ((size_t) cap * 2, 0.0f);
    }
    void clear() noexcept { for (auto& v : data) v = 0.0f; }
    int capacity() const noexcept { return cap; }

    void write (int64_t index, float v) noexcept
    {
        const auto i = (size_t) (index & (cap - 1));
        data[i] = v;
        data[i + (size_t) cap] = v;
    }
    /** Pointeur contigu a partir de l'indice absolu donne. */
    const float* at (int64_t index) const noexcept { return data.data() + (size_t) (index & (cap - 1)); }

private:
    int cap = 0;
    std::vector<float> data;
};

} // namespace lntune
