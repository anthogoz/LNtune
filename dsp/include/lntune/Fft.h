// LNtune - AGPL-3.0-only
#pragma once
#include <vector>

namespace lntune {

/** FFT directe d'un signal reel, taille puissance de deux. Aucune allocation apres prepare(). */
class RealFft
{
public:
    void prepare (int order);
    int size() const noexcept { return n; }

    /** in : n reels ; re/im : n/2 + 1 valeurs. */
    void forward (const float* in, float* re, float* im) noexcept;

private:
    int n = 0, m = 0;
    std::vector<int> rev;
    std::vector<float> twRe, twIm;     // facteurs par etage, ranges a l'indice [half + j]
    std::vector<float> postCos, postSin;
    std::vector<float> zr, zi;
};

} // namespace lntune
