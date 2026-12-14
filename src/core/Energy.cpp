#include "Energy.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

const EnergyParams& energyParams()
{
    // Équilibrage : toutes les valeurs énergétiques du jeu sont ici.
    // Contrainte (vérifiée par les tests) : noyau + quatre Lyokoguerriers ≤ production, pour que
    // les fonctions essentielles tiennent indéfiniment une fois les systèmes secondaires coupés.
    static const EnergyParams p{
        .capacity = 5000.f,
        .initial = 4000.f,
        .production = 40.f,
        .noyau = 22.f,
        .holomap = 3.f,
        .superscanStandby = 2.f,
        .superscanActive = 12.f,
        .scannerStandby = 3.f,
        .scannerActive = 4.f,
        .warrior = 4.f,
        .vehicle = {3.f, 3.f, 4.f}, // Overbike, Overboard, Overwing
        .atelier = 4.f,
        .costVirtualization = 150.f,
        .costVehicleVirtualization = 120.f,
        .costSuperscan = 100.f,
        .costReturnToPast = 1500.f,
        .lowThreshold = 0.25f,
        .criticalThreshold = 0.10f,
        .rearm = 0.05f,
    };
    return p;
}

const char* powerSystemName(PowerSystem s)
{
    switch (s)
    {
        case PowerSystem::Noyau: return "Noyau et Lyoko";
        case PowerSystem::Holomap: return "Holomap";
        case PowerSystem::Superscan: return "Superscan";
        case PowerSystem::Scanners: return "Scanners";
        case PowerSystem::Lyokoguerriers: return "Lyokoguerriers";
        case PowerSystem::Vehicules: return "Véhicules";
        case PowerSystem::Rvlp: return "Retour vers le passé";
        case PowerSystem::Atelier: return "Atelier";
    }
    return "?";
}

const char* powerSystemKey(PowerSystem s)
{
    switch (s)
    {
        case PowerSystem::Noyau: return "noyau";
        case PowerSystem::Holomap: return "holomap";
        case PowerSystem::Superscan: return "superscan";
        case PowerSystem::Scanners: return "scanners";
        case PowerSystem::Lyokoguerriers: return "lyokoguerriers";
        case PowerSystem::Vehicules: return "vehicules";
        case PowerSystem::Rvlp: return "rvlp";
        case PowerSystem::Atelier: return "atelier";
    }
    return "?";
}

bool powerSystemEssential(PowerSystem s)
{
    return !(s == PowerSystem::Holomap || s == PowerSystem::Superscan || s == PowerSystem::Scanners ||
             s == PowerSystem::Atelier);
}

bool powerSystemDefaultOn(PowerSystem s)
{
    return s != PowerSystem::Atelier;
}

EnergyGrid::EnergyGrid(const EnergyParams& p) : m_p(p), m_reserve(std::clamp(p.initial, 0.f, p.capacity))
{
    for (int i = 0; i < PowerSystemCount; ++i)
        m_enabled[i] = powerSystemDefaultOn(static_cast<PowerSystem>(i));
    m_lowWarned = ratio() < m_p.lowThreshold;
    m_criticalWarned = ratio() < m_p.criticalThreshold;
}

float EnergyGrid::consumption() const
{
    float sum = 0.f;
    for (float l : m_load)
        sum += l;
    return sum;
}

bool EnergyGrid::setEnabled(PowerSystem s, bool on)
{
    if (!on && powerSystemEssential(s))
        return false;
    m_enabled[idx(s)] = on;
    if (!on)
        m_load[idx(s)] = 0.f;
    return true;
}

bool EnergyGrid::spend(PowerSystem s, float kj)
{
    if (kj < 0.f || !canAfford(kj))
        return false;
    kj = std::min(kj, m_reserve);
    m_reserve -= kj;
    m_consumed[idx(s)] += kj;
    return true;
}

float EnergyGrid::spendAvailable(PowerSystem s, float kj)
{
    const float taken = std::clamp(kj, 0.f, m_reserve);
    m_reserve -= taken;
    m_consumed[idx(s)] += taken;
    return taken;
}

EnergyEvent EnergyGrid::step(float dt)
{
    if (dt <= 0.f)
        return EnergyEvent::None;
    const float demand = consumption() * dt;
    const float produced = m_p.production * dt;
    const float available = m_reserve + produced;
    // Ce qui est réellement fourni : la demande, dans la limite de la réserve et de la production.
    const float delivered = std::min(demand, available);
    m_starved = demand > available + 1e-5f;
    const float scale = demand > 0.f ? delivered / demand : 0.f;
    for (int i = 0; i < PowerSystemCount; ++i)
        m_consumed[i] += m_load[i] * dt * scale;
    m_produced += produced;
    m_reserve = std::clamp(available - delivered, 0.f, m_p.capacity);

    // Alertes : franchissements de seuils, avec hystérésis (aucune répétition à chaque pas).
    const float r = ratio();
    if (r <= 0.f && balance() < 0.f && !m_depletedWarned)
    {
        m_depletedWarned = m_criticalWarned = m_lowWarned = true;
        return EnergyEvent::Depleted;
    }
    if (r < m_p.criticalThreshold && !m_criticalWarned)
    {
        m_criticalWarned = m_lowWarned = true;
        return EnergyEvent::Critical;
    }
    if (r < m_p.lowThreshold && !m_lowWarned)
    {
        m_lowWarned = true;
        return EnergyEvent::Low;
    }
    if (r > m_p.criticalThreshold + m_p.rearm)
        m_criticalWarned = m_depletedWarned = false;
    if (r > m_p.lowThreshold + m_p.rearm && m_lowWarned)
    {
        m_lowWarned = false;
        return EnergyEvent::Recovered;
    }
    if (r > 0.f + m_p.rearm)
        m_depletedWarned = false;
    return EnergyEvent::None;
}

void EnergyGrid::debugSetReserve(float kj)
{
    m_reserve = std::clamp(kj, 0.f, m_p.capacity);
    m_lowWarned = ratio() < m_p.lowThreshold;
    m_criticalWarned = ratio() < m_p.criticalThreshold;
    m_depletedWarned = false;
}

std::string formatEnergy(float kj)
{
    const long v = std::lround(kj);
    std::string digits = std::to_string(std::labs(v));
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i)
    {
        if (i > 0 && (digits.size() - i) % 3 == 0)
            out += ' ';
        out += digits[i];
    }
    return (v < 0 ? "-" : "") + out + " kJ";
}

std::string formatPower(float kw, bool sign)
{
    char buf[32];
    const float r = std::round(kw * 10.f) / 10.f;
    std::snprintf(buf, sizeof buf, sign ? "%+.1f kW" : "%.1f kW", r == 0.f ? 0.f : r);
    std::string s = buf;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}
