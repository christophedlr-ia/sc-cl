#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Vector2.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

enum class Territory
{
    Foret,
    Montagne,
    Desert,
    Banquise
};
inline constexpr int TerritoryCount = 4;

const char* territoryName(Territory t);   // « Forêt », ...
const char* territoryKey(Territory t);    // « foret », ... (pour les commandes)
sf::Color territoryAccent(Territory t);

enum class TowerState
{
    Neutre,   // halo blanc-bleuté
    Xana,     // halo rouge : tour activée
    Liberee   // halo vert : tour que Aelita vient de désactiver
};

struct Tower
{
    sf::Vector2i cell;
    TowerState state = TowerState::Neutre;
    float stateTimer = 0.f;
};

// Un territoire de Lyoko : grille de plateformes générée procéduralement,
// ses tours et le point d'arrivée des virtualisations.
class Sector
{
public:
    static constexpr int W = 96;
    static constexpr int H = 60;
    static constexpr int CellPx = 9; // taille d'une case dans la texture

    Sector(Territory t, std::uint32_t seed);

    Territory territory() const { return m_territory; }
    bool walkable(sf::Vector2i c) const;
    bool inside(sf::Vector2i c) const { return c.x >= 0 && c.y >= 0 && c.x < W && c.y < H; }

    std::vector<Tower>& towers() { return m_towers; }
    const std::vector<Tower>& towers() const { return m_towers; }
    sf::Vector2i arrival() const { return m_arrival; }

    // Chemin A* (8 voisins) entre deux cases praticables ; vide si impossible.
    std::vector<sf::Vector2i> path(sf::Vector2i from, sf::Vector2i to) const;
    // Case praticable aléatoire à une distance [rmin, rmax] de `around`.
    sf::Vector2i randomWalkableNear(sf::Vector2i around, float rmin, float rmax) const;
    sf::Vector2i nearestWalkable(sf::Vector2i c) const;

    // Rendu procédural du terrain (vide transparent = mer numérique).
    const sf::Image& image() const { return m_image; }

private:
    void generateShape();
    void keepLargestRegion();
    void placeTowers();
    void paint();

    Territory m_territory;
    std::uint32_t m_seed;
    std::vector<std::uint8_t> m_walk; // 1 = plateforme
    std::vector<float> m_height;      // relief, utilisé pour l'ombrage
    std::vector<Tower> m_towers;
    sf::Vector2i m_arrival{};
    sf::Image m_image;
};
