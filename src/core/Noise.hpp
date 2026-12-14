#pragma once

#include <array>
#include <cstdint>

// Bruit de valeur 2D lissé + fBm : base de toute la génération procédurale.
class Noise
{
public:
    explicit Noise(std::uint32_t seed);

    // Bruit dans [0, 1].
    float value(float x, float y) const;
    // Somme fractale de plusieurs octaves, normalisée dans [0, 1].
    float fbm(float x, float y, int octaves = 5, float lacunarity = 2.f, float gain = 0.5f) const;
    // Bruit « ridged » (crêtes), utile pour les montagnes et la glace fissurée.
    float ridged(float x, float y, int octaves = 5) const;

private:
    float lattice(int x, int y) const;

    std::array<std::uint8_t, 512> m_perm{};
};
