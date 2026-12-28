// LNtune - AGPL-3.0-only
#include "lntune/Fft.h"
#include <cmath>
#include <numbers>

namespace lntune {

void RealFft::prepare (int order)
{
    n = 1 << order;
    m = n / 2;
    rev.assign ((size_t) m, 0);
    for (int i = 1, bits = order - 1; i < m; ++i)
        rev[(size_t) i] = (rev[(size_t) (i >> 1)] >> 1) | ((i & 1) << (bits - 1));

    twRe.assign ((size_t) m + 1, 0.0f);
    twIm.assign ((size_t) m + 1, 0.0f);
    for (int half = 1; half < m; half *= 2)
        for (int j = 0; j < half; ++j)
        {
            const double a = -std::numbers::pi * j / half;
            twRe[(size_t) (half + j)] = (float) std::cos (a);
            twIm[(size_t) (half + j)] = (float) std::sin (a);
        }

    postCos.resize ((size_t) m + 1);
    postSin.resize ((size_t) m + 1);
    for (int k = 0; k <= m; ++k)
    {
        const double a = 2.0 * std::numbers::pi * k / n;
        postCos[(size_t) k] = (float) std::cos (a);
        postSin[(size_t) k] = (float) std::sin (a);
    }
    zr.assign ((size_t) m, 0.0f);
    zi.assign ((size_t) m, 0.0f);
}

void RealFft::forward (const float* in, float* re, float* im) noexcept
{
    float* __restrict ar = zr.data();
    float* __restrict ai = zi.data();
    for (int i = 0; i < m; ++i)
    {
        const int r = rev[(size_t) i];
        ar[r] = in[2 * i];
        ai[r] = in[2 * i + 1];
    }

    for (int half = 1; half < m; half *= 2)
    {
        const float* wr = twRe.data() + half;
        const float* wi = twIm.data() + half;
        for (int b = 0; b < m; b += 2 * half)
        {
            float* __restrict pr = ar + b;
            float* __restrict pi = ai + b;
            float* __restrict qr = ar + b + half;
            float* __restrict qi = ai + b + half;
            for (int j = 0; j < half; ++j)
            {
                const float tr = qr[j] * wr[j] - qi[j] * wi[j];
                const float ti = qr[j] * wi[j] + qi[j] * wr[j];
                qr[j] = pr[j] - tr;
                qi[j] = pi[j] - ti;
                pr[j] += tr;
                pi[j] += ti;
            }
        }
    }

    for (int k = 0; k <= m; ++k)
    {
        const int a = k == m ? 0 : k, b = k == 0 ? 0 : m - k;
        const float zRe = ar[a], zIm = ai[a], yRe = ar[b], yIm = -ai[b];
        const float eRe = 0.5f * (zRe + yRe), eIm = 0.5f * (zIm + yIm);
        const float oRe = 0.5f * (zIm - yIm), oIm = -0.5f * (zRe - yRe);
        const float c = postCos[(size_t) k], s = postSin[(size_t) k];
        re[k] = eRe + c * oRe + s * oIm;
        im[k] = eIm + c * oIm - s * oRe;
    }
}

} // namespace lntune
