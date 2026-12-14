#pragma once

#include "Sector.hpp"

#include <SFML/Graphics/Image.hpp>

inline constexpr int SectorCellPx = 9; // taille d'une case dans la texture

sf::Image paintSector(const Sector& s);
