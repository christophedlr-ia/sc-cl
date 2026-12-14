#include "Resources.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

const ResourceParams& resourceParams()
{
    // Équilibrage : toutes les valeurs de mémoire et de calcul sont ici. Contraintes vérifiées par
    // les tests (comportement inchangé tant que l'atelier est arrêté) :
    //  - pic d'occupation sans l'atelier + pic du RVLP ≤ capacité mémoire ;
    //  - demande de calcul maximale sans l'atelier ≤ capacité de calcul ;
    //  - memWarrior ≤ memProcedure (la virtualisation n'échoue jamais faute de mémoire).
    static const ResourceParams p{
        .memory = 1024.f,
        .memNoyau = 128.f,
        .memLyoko = 256.f,
        .memHolomap = 48.f,
        .memSuperscanStandby = 16.f,
        .memSuperscanActive = 96.f,
        .memScannerStandby = 32.f,
        .memProcedure = 64.f,
        .memWarrior = 48.f,
        .memVehicle = {32.f, 32.f, 48.f}, // Overbike, Overboard, Overwing
        .memAtelier = 384.f,
        .memReturnToPast = 96.f,
        .cpu = 100.f,
        .cpuNoyau = 30.f,
        .cpuHolomap = 5.f,
        .cpuSuperscanStandby = 2.f,
        .cpuSuperscanActive = 12.f,
        .cpuScannerStandby = 2.f,
        .cpuProcedure = 8.f,
        .cpuWarrior = 5.f,
        .cpuVehicle = {3.f, 3.f, 4.f},
        .cpuAtelier = 50.f,
        .floorCritical = 0.5f,
        .floorOther = 0.1f,
        .memoryAlert = 0.9f,
        .rearm = 0.05f,
        .cpuCalm = 3.f,
    };
    return p;
}

const char* priorityName(Priority p)
{
    switch (p)
    {
        case Priority::Basse: return "basse";
        case Priority::Normale: return "normale";
        case Priority::Haute: return "haute";
        case Priority::Critique: return "critique";
    }
    return "?";
}

bool programCritical(Program s)
{
    return s == PowerSystem::Noyau || s == PowerSystem::Lyokoguerriers || s == PowerSystem::Rvlp;
}

Priority defaultPriority(Program s)
{
    if (programCritical(s))
        return Priority::Critique;
    switch (s)
    {
        case PowerSystem::Scanners: return Priority::Haute;
        case PowerSystem::Atelier: return Priority::Basse;
        default: return Priority::Normale;
    }
}

ResourceGrid::ResourceGrid(const ResourceParams& p) : m_p(p), m_memCapacity(p.memory), m_cpuCapacity(p.cpu)
{
    for (int i = 0; i < PowerSystemCount; ++i)
        m_priority[i] = defaultPriority(static_cast<Program>(i));
    m_speed.fill(1.f);
}

float ResourceGrid::memoryPrograms() const
{
    float sum = 0.f;
    for (float m : m_mem)
        sum += m;
    return sum;
}

float ResourceGrid::memoryFree() const
{
    return std::max(0.f, m_memCapacity - memoryUsed());
}

float ResourceGrid::cpuDemandTotal() const
{
    float sum = 0.f;
    for (float d : m_demand)
        sum += d;
    return sum;
}

float ResourceGrid::cpuUsed() const
{
    float sum = 0.f;
    for (float a : m_alloc)
        sum += a;
    return sum;
}

bool ResourceGrid::setPriority(Program s, Priority p)
{
    if (programCritical(s) || p == Priority::Critique)
        return false;
    m_priority[idx(s)] = p;
    return true;
}

void ResourceGrid::allocate()
{
    float left = std::max(0.f, m_cpuCapacity);
    m_alloc.fill(0.f);

    // Planchers : d'abord les programmes critiques, puis les autres. Si la capacité ne suffit
    // pas à les couvrir, chacun reçoit la même fraction de son plancher.
    for (bool critical : {true, false})
    {
        float want = 0.f;
        for (int i = 0; i < PowerSystemCount; ++i)
            if (programCritical(static_cast<Program>(i)) == critical)
                want += m_demand[i] * (critical ? m_p.floorCritical : m_p.floorOther);
        const float scale = want > left ? left / want : 1.f;
        for (int i = 0; i < PowerSystemCount; ++i)
            if (programCritical(static_cast<Program>(i)) == critical)
                m_alloc[i] = m_demand[i] * (critical ? m_p.floorCritical : m_p.floorOther) * scale;
        left = std::max(0.f, left - want * scale);
    }

    // Le reste, par priorité décroissante ; au prorata des besoins restants dans un même niveau.
    for (int level = static_cast<int>(Priority::Critique); level >= 0; --level)
    {
        float want = 0.f;
        for (int i = 0; i < PowerSystemCount; ++i)
            if (static_cast<int>(m_priority[i]) == level)
                want += m_demand[i] - m_alloc[i];
        if (want <= 0.f)
            continue;
        const float scale = want > left ? left / want : 1.f;
        for (int i = 0; i < PowerSystemCount; ++i)
            if (static_cast<int>(m_priority[i]) == level)
                m_alloc[i] += (m_demand[i] - m_alloc[i]) * scale;
        left = std::max(0.f, left - want * scale);
    }

    // Vitesse exactement 1 sans saturation : les durées restent identiques au comportement historique.
    for (int i = 0; i < PowerSystemCount; ++i)
        m_speed[i] = m_demand[i] <= 0.f || m_alloc[i] >= m_demand[i] - 1e-4f ? 1.f : m_alloc[i] / m_demand[i];
}

ResourceEvents ResourceGrid::step(float dt)
{
    allocate();
    ResourceEvents ev;
    const float r = memoryRatio();
    if (r >= m_p.memoryAlert && !m_memoryWarned)
        m_memoryWarned = ev.memoryHigh = true;
    else if (r < m_p.memoryAlert - m_p.rearm && m_memoryWarned)
    {
        m_memoryWarned = false;
        ev.memoryOk = true;
    }
    m_cpuCalmTime = saturated() ? 0.f : m_cpuCalmTime + dt;
    if (saturated() && !m_cpuWarned)
        m_cpuWarned = ev.cpuSaturated = true;
    else if (m_cpuWarned && m_cpuCalmTime >= m_p.cpuCalm)
    {
        m_cpuWarned = false;
        ev.cpuOk = true;
    }
    return ev;
}

std::string formatMemory(float mo)
{
    const long v = std::lround(mo);
    std::string digits = std::to_string(std::labs(v));
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i)
    {
        if (i > 0 && (digits.size() - i) % 3 == 0)
            out += ' ';
        out += digits[i];
    }
    return (v < 0 ? "-" : "") + out + " Mo";
}

std::string formatCpu(float uc)
{
    char buf[32];
    const float r = std::round(uc * 10.f) / 10.f;
    std::snprintf(buf, sizeof buf, "%.1f UC", r == 0.f ? 0.f : r);
    std::string s = buf;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}
