#include "Noise.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

Noise::Noise(std::uint32_t seed)
{
    std::array<std::uint8_t, 256> p{};
    std::iota(p.begin(), p.end(), std::uint8_t{0});
    std::mt19937 g(seed);
    std::shuffle(p.begin(), p.end(), g);
    for (std::size_t i = 0; i < 512; ++i)
        m_perm[i] = p[i & 255];
}

float Noise::lattice(int x, int y) const
{
    return m_perm[(m_perm[x & 255] + y) & 255] / 255.f;
}

float Noise::value(float x, float y) const
{
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const float xf = x - xi;
    const float yf = y - yi;
    const float u = xf * xf * (3.f - 2.f * xf);
    const float v = yf * yf * (3.f - 2.f * yf);

    const float a = lattice(xi, yi);
    const float b = lattice(xi + 1, yi);
    const float c = lattice(xi, yi + 1);
    const float d = lattice(xi + 1, yi + 1);
    return std::lerp(std::lerp(a, b, u), std::lerp(c, d, u), v);
}

float Noise::fbm(float x, float y, int octaves, float lacunarity, float gain) const
{
    float sum = 0.f, amp = 1.f, norm = 0.f;
    for (int i = 0; i < octaves; ++i)
    {
        sum += amp * value(x, y);
        norm += amp;
        amp *= gain;
        x *= lacunarity;
        y *= lacunarity;
    }
    return sum / norm;
}

float Noise::ridged(float x, float y, int octaves) const
{
    float sum = 0.f, amp = 0.5f, norm = 0.f;
    for (int i = 0; i < octaves; ++i)
    {
        float n = 1.f - std::abs(value(x, y) * 2.f - 1.f);
        sum += n * n * amp;
        norm += amp;
        amp *= 0.5f;
        x *= 2.f;
        y *= 2.f;
    }
    return sum / norm;
}
