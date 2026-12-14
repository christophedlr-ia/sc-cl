#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/String.hpp>
#include <SFML/System/Vector2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

// Petits utilitaires partagés : aléatoire, couleurs, texte UTF-8, géométrie.

namespace util
{
// Générateur pseudo-aléatoire global (graine fixable pour les tests).
std::mt19937& rng();
void seed(std::uint32_t s);
float randf(float a, float b);
int randi(int a, int b); // bornes incluses
bool chance(float p);

// Convertit une chaîne UTF-8 (littéraux du code source) en sf::String.
inline sf::String u8(const std::string& s)
{
    return sf::String::fromUtf8(s.begin(), s.end());
}
std::string toUtf8(const sf::String& s);

// Minuscule + suppression des accents français, pour comparer les commandes.
std::string fold(const std::string& utf8);
std::vector<std::string> split(const std::string& s);

inline sf::Color mix(sf::Color a, sf::Color b, float t)
{
    t = std::clamp(t, 0.f, 1.f);
    auto l = [t](std::uint8_t x, std::uint8_t y)
    { return static_cast<std::uint8_t>(std::lround(x + (y - x) * t)); };
    return {l(a.r, b.r), l(a.g, b.g), l(a.b, b.b), l(a.a, b.a)};
}
inline sf::Color alpha(sf::Color c, float a)
{
    c.a = static_cast<std::uint8_t>(std::clamp(a, 0.f, 1.f) * 255.f);
    return c;
}
inline sf::Color scale(sf::Color c, float k)
{
    auto s = [k](std::uint8_t x) { return static_cast<std::uint8_t>(std::clamp(x * k, 0.f, 255.f)); };
    return {s(c.r), s(c.g), s(c.b), c.a};
}

inline float length(sf::Vector2f v)
{
    return std::sqrt(v.x * v.x + v.y * v.y);
}
inline float dist(sf::Vector2f a, sf::Vector2f b)
{
    return length(a - b);
}
inline sf::Vector2f center(sf::Vector2i cell)
{
    return {cell.x + 0.5f, cell.y + 0.5f};
}

std::uint32_t hash(const std::string& s);
} // namespace util
