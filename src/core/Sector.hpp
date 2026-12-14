#pragma once

#include "Util.hpp"

#include <cstdint>
#include <vector>

enum class Territory
{
    Foret,
    Montagne,
    Desert,
    Banquise
};
inline constexpr int TerritoryCount = 4;

const char* territoryName(Territory t); // « Forêt », ...
const char* territoryKey(Territory t);  // « foret », ... (pour les commandes)
Rgb territoryAccent(Territory t);

enum class TowerState
{
    Neutre,  // halo blanc-bleuté
    Xana,    // halo rouge : tour activée
    Liberee  // halo vert : tour qu'Aelita vient de désactiver
};

struct Tower
{
    Vec2i cell;
    TowerState state = TowerState::Neutre;
    float stateTimer = 0.f;
};

// Un territoire de Lyoko : grille de plateformes générée procéduralement,
// ses tours et le point d'arrivée des virtualisations. Indépendant de SFML.
class Sector
{
public:
    static constexpr int W = 96;
    static constexpr int H = 60;

    Sector(Territory t, std::uint32_t seed);

    Territory territory() const { return m_territory; }
    std::uint32_t seed() const { return m_seed; }
    bool walkable(Vec2i c) const;
    bool inside(Vec2i c) const { return c.x >= 0 && c.y >= 0 && c.x < W && c.y < H; }
    float height(int x, int y) const;

    std::vector<Tower>& towers() { return m_towers; }
    const std::vector<Tower>& towers() const { return m_towers; }
    Vec2i arrival() const { return m_arrival; }

    // Chemin A* (8 voisins, sans couper les coins) ; vide si impossible ou si from == to.
    std::vector<Vec2i> path(Vec2i from, Vec2i to) const;
    // Case praticable aléatoire à une distance [rmin, rmax] de `around`.
    Vec2i randomWalkableNear(Rng& rng, Vec2i around, float rmin, float rmax) const;
    Vec2i nearestWalkable(Vec2i c) const;
    int walkableCount() const;

private:
    void generateShape();
    void keepLargestRegion();
    void placeTowers();

    Territory m_territory;
    std::uint32_t m_seed;
    std::vector<std::uint8_t> m_walk; // 1 = plateforme
    std::vector<float> m_height;      // relief, utilisé pour l'ombrage
    std::vector<Tower> m_towers;
    Vec2i m_arrival{};
};
