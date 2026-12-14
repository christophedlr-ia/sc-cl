#pragma once

#include "Terrain.hpp"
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

// Profil vertical d'un territoire, utilisé pour construire son modèle 3D.
struct TerritoryProfile
{
    float baseAltitude; // altitude du sol le plus bas au-dessus de la mer numérique
    float amplitude;    // amplitude du relief (multiplie le champ de relief 0..1)
    float thickness;    // épaisseur des plateformes
};
TerritoryProfile territoryProfile(Territory t);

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

// Un territoire de Lyoko : plateformes générées procéduralement, ses tours et le point
// d'arrivée des virtualisations. Indépendant de SFML.
//
// La forme est générée en 2D (empreinte au sol), puis élevée en un modèle 3D (`terrain()`)
// qui fait foi pour la géométrie et la navigation. `walkable()` est la projection de ce
// modèle vue de dessus (une colonne praticable), gardée en cache pour la logique 2D.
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
    // Relief brut 0..1 (ombrage des rendus) : délègue au modèle 3D.
    float height(int x, int y) const { return m_terrain.relief(x, y); }
    const Terrain& terrain() const { return m_terrain; }
    // Altitude du sol visible de dessus sur une case (mer numérique si vide).
    float altitude(Vec2i c) const;

    std::vector<Tower>& towers() { return m_towers; }
    const std::vector<Tower>& towers() const { return m_towers; }
    Vec2i arrival() const { return m_arrival; }

    // Chemin A* (8 voisins, sans couper les coins) ; vide si impossible ou si from == to.
    // Projection 2D de `terrain().path()` entre les sols les plus hauts des deux cases.
    std::vector<Vec2i> path(Vec2i from, Vec2i to) const;
    // Case praticable aléatoire à une distance [rmin, rmax] de `around`.
    Vec2i randomWalkableNear(Rng& rng, Vec2i around, float rmin, float rmax) const;
    Vec2i nearestWalkable(Vec2i c) const;
    // Remplace le modèle 3D (tests, futurs éditeurs) et recalcule l'empreinte 2D.
    void debugSetTerrain(Terrain t);
    int walkableCount() const;

private:
    void generateShape();
    void keepLargestRegion();
    void placeTowers();
    void buildTerrain(const std::vector<float>& relief);

    Territory m_territory;
    std::uint32_t m_seed;
    std::vector<std::uint8_t> m_walk; // 1 = plateforme (empreinte au sol, cache de terrain())
    Terrain m_terrain;
    std::vector<Tower> m_towers;
    Vec2i m_arrival{};
};
