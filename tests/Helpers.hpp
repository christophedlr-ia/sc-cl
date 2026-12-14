#pragma once

#include "Simulation.hpp"

#include <string>
#include <utility>
#include <vector>

// Outils communs aux tests : simulation avec journal et répliques capturés.
struct TestWorld
{
    Simulation sim;
    std::vector<std::pair<LogKind, std::string>> logs;
    std::vector<std::pair<int, std::string>> lines;

    explicit TestWorld(std::uint32_t seed = 7) : sim(seed)
    {
        sim.setLogger([this](LogKind k, const std::string& s) { logs.emplace_back(k, s); });
        sim.setSpeaker([this](int w, const std::string& s) { lines.emplace_back(w, s); });
        sim.debugSetNextAttack(1e9f); // pas d'attaque spontanée pendant les tests
    }

    void run(float seconds, float dt = 1.f / 60.f)
    {
        for (float t = 0.f; t < seconds; t += dt)
            sim.update(dt);
    }

    // Avance jusqu'à ce que la condition soit vraie (ou expiration) ; renvoie la condition.
    template <class F>
    bool runUntil(F cond, float maxSeconds, float dt = 1.f / 60.f)
    {
        for (float t = 0.f; t < maxSeconds; t += dt)
        {
            if (cond())
                return true;
            sim.update(dt);
        }
        return cond();
    }

    bool spoke(int warrior) const
    {
        for (const auto& [w, s] : lines)
            if (w == warrior)
                return true;
        return false;
    }

    bool logged(const std::string& needle) const
    {
        for (const auto& [k, s] : logs)
            if (s.find(needle) != std::string::npos)
                return true;
        return false;
    }

    // Deux cases praticables reliées et éloignées d'au moins `minDist`.
    std::pair<Vec2i, Vec2i> farCells(int sector, float minDist = 20.f)
    {
        const Sector& s = sim.sector(sector);
        const Vec2i a = s.arrival();
        for (int y = 0; y < Sector::H; ++y)
            for (int x = 0; x < Sector::W; ++x)
                if (s.walkable({x, y}) && util::dist(util::center(a), util::center({x, y})) >= minDist)
                    return {a, {x, y}};
        return {a, a};
    }

    Vec2i voidCell(int sector) const
    {
        const Sector& s = sim.sector(sector);
        for (int y = 0; y < Sector::H; ++y)
            for (int x = 0; x < Sector::W; ++x)
                if (!s.walkable({x, y}))
                    return {x, y};
        return {0, 0};
    }
};
