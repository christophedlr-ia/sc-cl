#pragma once

// Pont entre le cœur (types maison) et SFML, plus quelques utilitaires de couleur/texte.

#include "Util.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/String.hpp>
#include <SFML/System/Vector2.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace gfx
{
inline sf::Color toSf(Rgb c, std::uint8_t a = 255)
{
    return {c.r, c.g, c.b, a};
}
inline sf::Vector2f toSf(Vec2f v)
{
    return {v.x, v.y};
}

// Convertit une chaîne UTF-8 (littéraux du code source) en sf::String.
inline sf::String u8(const std::string& s)
{
    return sf::String::fromUtf8(s.begin(), s.end());
}
inline std::string toUtf8(const sf::String& s)
{
    const auto bytes = s.toUtf8();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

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
} // namespace gfx
