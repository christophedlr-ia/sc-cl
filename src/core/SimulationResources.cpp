// Ressources informatiques du SuperCalculateur (voir docs/RESSOURCES.md) : occupation mémoire et
// demandes de calcul dérivées de l'état (comme les charges électriques), refus motivés, priorités.
#include "Simulation.hpp"

#include <cctype>
#include <cmath>

namespace
{
std::string percent(float ratio)
{
    return std::to_string(static_cast<int>(std::floor(ratio * 100.f + 1e-4f))) + " %";
}
} // namespace

std::string ofName(const std::string& name)
{
    const char c = name.empty() ? 'x' : static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
    return (std::string("aeiouyh").find(c) != std::string::npos && c != 'y' ? "d'" : "de ") + name;
}

float Simulation::standbyMemory(Program s) const
{
    const ResourceParams& p = m_resources.params();
    switch (s)
    {
        case PowerSystem::Holomap: return p.memHolomap;
        case PowerSystem::Superscan: return p.memSuperscanStandby;
        case PowerSystem::Scanners: return p.memScannerStandby;
        case PowerSystem::Atelier: return p.memAtelier;
        default: return 0.f;
    }
}

void Simulation::computeDemands()
{
    const ResourceParams& p = m_resources.params();
    const ProgramActivity a = activity();
    const auto on = [this](Program s) { return m_energy.enabled(s); };

    // Le noyau et Lyoko occupent leurs zones réservées (hors programmes) ; ils calculent en continu.
    m_resources.setMemory(PowerSystem::Noyau, 0.f);
    m_resources.setCpuDemand(PowerSystem::Noyau, p.cpuNoyau);

    m_resources.setMemory(PowerSystem::Holomap, on(PowerSystem::Holomap) ? p.memHolomap : 0.f);
    m_resources.setCpuDemand(PowerSystem::Holomap, on(PowerSystem::Holomap) ? p.cpuHolomap : 0.f);

    const bool scan = on(PowerSystem::Superscan);
    m_resources.setMemory(PowerSystem::Superscan, !scan          ? 0.f
                                                  : m_scan.running ? p.memSuperscanActive
                                                                   : p.memSuperscanStandby);
    m_resources.setCpuDemand(PowerSystem::Superscan, !scan          ? 0.f
                                                     : m_scan.running ? p.cpuSuperscanActive
                                                                      : p.cpuSuperscanStandby);

    // Une procédure en cours garde sa mémoire même si les scanners sont coupés ensuite (refusé de
    // toute façon pendant une procédure) : la mémoire suit l'occupation réelle des scanners.
    const bool scanners = on(PowerSystem::Scanners);
    m_resources.setMemory(PowerSystem::Scanners,
                          (scanners ? p.memScannerStandby : 0.f) + a.procedures * p.memProcedure);
    m_resources.setCpuDemand(PowerSystem::Scanners,
                             (scanners ? p.cpuScannerStandby : 0.f) + a.transfers * p.cpuProcedure);

    m_resources.setMemory(PowerSystem::Lyokoguerriers, a.warriors * p.memWarrior);
    m_resources.setCpuDemand(PowerSystem::Lyokoguerriers, a.warriors * p.cpuWarrior);

    float mem = 0.f, cpu = 0.f;
    for (int v = 0; v < VehicleCount; ++v)
        if (a.vehicles[v])
        {
            mem += p.memVehicle[v];
            cpu += p.cpuVehicle[v];
        }
    m_resources.setMemory(PowerSystem::Vehicules, mem);
    m_resources.setCpuDemand(PowerSystem::Vehicules, cpu);

    // Le retour vers le passé n'occupe la mémoire que le temps de son calcul (instantané).
    m_resources.setMemory(PowerSystem::Rvlp, 0.f);
    m_resources.setCpuDemand(PowerSystem::Rvlp, 0.f);

    m_resources.setMemory(PowerSystem::Atelier, on(PowerSystem::Atelier) ? p.memAtelier : 0.f);
    m_resources.setCpuDemand(PowerSystem::Atelier, on(PowerSystem::Atelier) ? p.cpuAtelier : 0.f);
}

bool Simulation::reserveMemory(float mo, const std::string& what)
{
    computeDemands(); // état à jour : deux opérations lancées dans le même pas se voient
    if (m_resources.fits(mo))
        return true;
    log(LogKind::Alert, "Mémoire insuffisante pour " + what + " : " + formatMemory(mo) + " requis, " +
                            formatMemory(m_resources.memoryFree()) + " disponibles. Arrêtez un programme " +
                            "(« ressources »).");
    return false;
}

bool Simulation::setPriority(Program s, Priority p)
{
    const std::string name = powerSystemName(s);
    if (programCritical(s))
    {
        log(LogKind::Warn, name + " : programme critique, priorité fixe.");
        return false;
    }
    if (p == Priority::Critique)
    {
        log(LogKind::Warn, "La priorité critique est réservée aux programmes essentiels.");
        return false;
    }
    if (m_resources.priority(s) == p)
    {
        log(LogKind::Dim, name + " : déjà en priorité " + priorityName(p) + ".");
        return false;
    }
    m_resources.setPriority(s, p);
    m_resources.allocate();
    log(LogKind::Info, name + " : priorité " + priorityName(p) + ".");
    return true;
}

void Simulation::updateResources(float dt)
{
    computeDemands();
    const ResourceEvents ev = m_resources.step(dt);
    if (ev.memoryHigh)
        log(LogKind::Warn, "Mémoire presque saturée : " + percent(m_resources.memoryRatio()) + " utilisés, " +
                               formatMemory(m_resources.memoryFree()) + " libres.");
    if (ev.memoryOk)
        log(LogKind::Ok, "Mémoire disponible : " + formatMemory(m_resources.memoryFree()) + " libres.");
    if (ev.cpuSaturated)
        log(LogKind::Warn, "Puissance de calcul saturée (demande " + formatCpu(m_resources.cpuDemandTotal()) + " / " +
                               formatCpu(m_resources.cpuCapacity()) +
                               ") : programmes non prioritaires ralentis.");
    if (ev.cpuOk)
        log(LogKind::Ok, "Puissance de calcul suffisante : fin des ralentissements.");
}
