#pragma once

// Utilitaires du cœur de simulation : AUCUNE dépendance à SFML.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

struct Vec2i
{
    int x = 0, y = 0;
    friend bool operator==(Vec2i a, Vec2i b) = default;
};

struct Vec2f
{
    float x = 0.f, y = 0.f;
    Vec2f& operator+=(Vec2f o) { x += o.x; y += o.y; return *this; }
    Vec2f& operator-=(Vec2f o) { x -= o.x; y -= o.y; return *this; }
    Vec2f& operator/=(float k) { x /= k; y /= k; return *this; }
    friend Vec2f operator+(Vec2f a, Vec2f b) { return {a.x + b.x, a.y + b.y}; }
    friend Vec2f operator-(Vec2f a, Vec2f b) { return {a.x - b.x, a.y - b.y}; }
    friend Vec2f operator*(Vec2f a, float k) { return {a.x * k, a.y * k}; }
    friend Vec2f operator/(Vec2f a, float k) { return {a.x / k, a.y / k}; }
    friend bool operator==(Vec2f a, Vec2f b) = default;
};

// Point ou direction dans l'espace de Lyoko. Repère : x vers l'est (colonnes de la grille),
// y vers le sud (lignes de la grille, comme l'écran), z = altitude vers le haut.
// Unité : une case horizontalement ; l'altitude utilise la même unité (repère isotrope).
struct Vec3f
{
    float x = 0.f, y = 0.f, z = 0.f;
    Vec3f& operator+=(Vec3f o) { x += o.x; y += o.y; z += o.z; return *this; }
    friend Vec3f operator+(Vec3f a, Vec3f b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend Vec3f operator-(Vec3f a, Vec3f b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend Vec3f operator*(Vec3f a, float k) { return {a.x * k, a.y * k, a.z * k}; }
    friend bool operator==(Vec3f a, Vec3f b) = default;
};

struct Rgb
{
    std::uint8_t r = 255, g = 255, b = 255;
};

// Générateur pseudo-aléatoire déterministe (une instance par simulation).
class Rng
{
public:
    explicit Rng(std::uint32_t seed = 0) : m_engine(seed) {}
    void seed(std::uint32_t s) { m_engine.seed(s); }
    float uniform(float a, float b) { return std::uniform_real_distribution<float>(a, b)(m_engine); }
    int range(int a, int b) { return std::uniform_int_distribution<int>(a, b)(m_engine); } // bornes incluses
    bool chance(float p) { return uniform(0.f, 1.f) < p; }
    template <class T>
    const T& pick(const std::vector<T>& v) { return v[static_cast<std::size_t>(range(0, static_cast<int>(v.size()) - 1))]; }
    std::mt19937& engine() { return m_engine; }

private:
    std::mt19937 m_engine;
};

namespace util
{
inline float length(Vec2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline float dist(Vec2f a, Vec2f b) { return length(a - b); }
inline Vec2f center(Vec2i c) { return {c.x + 0.5f, c.y + 0.5f}; }
inline Vec2i cellOf(Vec2f p) { return {static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y))}; }
inline float dot(Vec3f a, Vec3f b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3f cross(Vec3f a, Vec3f b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3f v) { return std::sqrt(dot(v, v)); }
inline Vec3f lift(Vec2f p, float z) { return {p.x, p.y, z}; }

// Minuscule + suppression des accents français, pour comparer les commandes.
std::string fold(const std::string& utf8);
std::vector<std::string> split(const std::string& s);
std::uint32_t hash(const std::string& s);
// Remplace toutes les occurrences de `key` par `value`.
std::string replace(std::string s, const std::string& key, const std::string& value);
} // namespace util
