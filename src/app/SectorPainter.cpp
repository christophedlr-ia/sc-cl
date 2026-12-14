#include "SectorPainter.hpp"

#include "Gfx.hpp"
#include "Noise.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Rendu procédural d'un territoire : relief ombré, textures par biome, liseré
// lumineux en bordure et, pour la forêt, canopées des grands arbres.
sf::Image paintSector(const Sector& s)
{
    constexpr int W = Sector::W, H = Sector::H, CellPx = SectorCellPx;

    const unsigned pw = W * CellPx, ph = H * CellPx;
    sf::Image image({pw, ph}, sf::Color::Transparent);
    const Noise fine(s.seed() + 1001u);
    const Noise detail(s.seed() + 2002u);
    const sf::Color rim = gfx::toSf(territoryAccent(s.territory()));

    auto cellWalk = [&s](int x, int y) -> float { return s.walkable({x, y}) ? 1.f : 0.f; };
    auto heightAt = [&terrain = s.terrain()](float x, float y)
    {
        // Interpolation bilinéaire du relief : évite l'effet d'escalier par case.
        const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
        const float tx = x - xi, ty = y - yi;
        return std::lerp(std::lerp(terrain.relief(xi, yi), terrain.relief(xi + 1, yi), tx),
                         std::lerp(terrain.relief(xi, yi + 1), terrain.relief(xi + 1, yi + 1), tx), ty);
    };

    for (unsigned py = 0; py < ph; ++py)
        for (unsigned px = 0; px < pw; ++px)
        {
            // Champ de présence lissé (bilinéaire) + bruit fin pour des bords organiques.
            const float cx = (px + 0.5f) / CellPx - 0.5f;
            const float cy = (py + 0.5f) / CellPx - 0.5f;
            const int x0 = static_cast<int>(std::floor(cx));
            const int y0 = static_cast<int>(std::floor(cy));
            const float tx = cx - x0, ty = cy - y0;
            float w = std::lerp(std::lerp(cellWalk(x0, y0), cellWalk(x0 + 1, y0), tx),
                                std::lerp(cellWalk(x0, y0 + 1), cellWalk(x0 + 1, y0 + 1), tx), ty);
            w += (fine.value(px * 0.15f, py * 0.15f) - 0.5f) * 0.25f;
            if (w < 0.5f)
                continue;

            const float fx = static_cast<float>(px), fy = static_cast<float>(py);
            // Ombrage : lumière venant du haut-gauche, calculée sur le relief.
            const float hx = heightAt(cx + 0.6f, cy) - heightAt(cx - 0.6f, cy);
            const float hy = heightAt(cx, cy + 0.6f) - heightAt(cx, cy - 0.6f);
            const float shade = std::clamp(1.f - (hx + hy) * 2.2f, 0.65f, 1.3f);
            const float n = fine.fbm(fx * 0.02f, fy * 0.02f, 4);
            sf::Color c;
            switch (s.territory())
            {
                case Territory::Foret:
                    c = gfx::mix({52, 120, 58}, {120, 186, 84}, n);
                    if (detail.value(fx * 0.4f, fy * 0.4f) > 0.82f)
                        c = gfx::scale(c, 1.2f); // brins d'herbe lumineux
                    break;
                case Territory::Montagne:
                {
                    const float strata = detail.ridged(fx * 0.012f, fy * 0.03f, 4);
                    c = gfx::mix({118, 92, 110}, {196, 170, 160}, n * 0.6f + strata * 0.5f);
                    break;
                }
                case Territory::Desert:
                {
                    const float warp = detail.fbm(fx * 0.01f, fy * 0.01f, 3) * 60.f;
                    const float dune = 0.5f + 0.5f * std::sin((fx + fy * 0.4f + warp) * 0.09f);
                    c = gfx::mix({206, 140, 70}, {240, 196, 120}, n * 0.5f + dune * 0.5f);
                    break;
                }
                case Territory::Banquise:
                {
                    const float crack = detail.ridged(fx * 0.015f, fy * 0.015f, 4);
                    c = gfx::mix({176, 214, 240}, {244, 250, 255}, n);
                    if (crack > 0.72f)
                        c = gfx::mix(c, {90, 150, 210}, (crack - 0.72f) * 3.f);
                    break;
                }
            }
            c = gfx::scale(c, shade);
            // Liseré lumineux en bordure de plateforme (falaise numérique).
            if (w < 0.62f)
                c = gfx::mix(c, rim, 0.75f);
            else if (w < 0.7f)
                c = gfx::scale(c, 0.7f);
            image.setPixel({px, py}, c);
        }

    // Obstacles du modèle 3D (arbres de la forêt) vus de dessus : leur canopée surplombe
    // les chemins. Projection orthogonale : seule la position horizontale compte.
    for (const Obstacle& o : s.terrain().obstacles())
    {
        const sf::Vector2f t{(o.cell.x + 0.5f) * CellPx, (o.cell.y + 0.5f) * CellPx};
        const float r = std::round(o.radius * CellPx);
        for (int dy = -int(r) - 2; dy <= int(r) + 2; ++dy)
            for (int dx = -int(r) - 2; dx <= int(r) + 2; ++dx)
            {
                const int px = int(t.x) + dx, py = int(t.y) + dy;
                if (px < 0 || py < 0 || px >= int(pw) || py >= int(ph))
                    continue;
                const float d = std::sqrt(float(dx * dx + dy * dy));
                const float wob = (fine.value(px * 0.3f, py * 0.3f) - 0.5f) * 3.f;
                if (d > r + wob)
                    continue;
                // Canopée éclairée par le haut-gauche.
                const float light = std::clamp(1.f - ((dx + dy) / (r * 2.f)), 0.3f, 1.4f);
                sf::Color c = gfx::scale(gfx::mix({20, 70, 34}, {60, 130, 60}, light * 0.6f), light);
                if (d > r + wob - 1.5f)
                    c = {140, 255, 150};
                image.setPixel({unsigned(px), unsigned(py)}, c);
            }
    }
    return image;
}
