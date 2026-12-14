// Gestion énergétique du SuperCalculateur (voir docs/ENERGIE.md) : charges continues
// calculées depuis l'état de la simulation, coûts ponctuels, alertes et délestage.
#include "Simulation.hpp"

#include <cmath>

namespace
{
std::string percent(float ratio)
{
    return std::to_string(static_cast<int>(std::floor(ratio * 100.f + 1e-4f))) + " %";
}
} // namespace

bool Simulation::scannersBusy() const
{
    for (const auto& w : m_warriors)
        if (w.state == WState::Attente || w.state == WState::Transfert || w.state == WState::Scanner ||
            w.state == WState::Virtualisation)
            return true;
    return false;
}

bool Simulation::payEnergy(PowerSystem s, float cost, const std::string& what)
{
    if (m_energy.spend(s, cost))
        return true;
    log(LogKind::Alert, "Énergie insuffisante pour " + what + " : " + formatEnergy(cost) + " requis, " +
                            formatEnergy(m_energy.reserve()) + " disponibles.");
    return false;
}

bool Simulation::setPower(PowerSystem s, bool on)
{
    const std::string name = powerSystemName(s);
    if (powerSystemEssential(s))
    {
        log(LogKind::Warn, name + (on ? " : système essentiel, toujours sous tension."
                                       : " : système essentiel, il ne peut pas être coupé."));
        return false;
    }
    if (m_energy.enabled(s) == on)
    {
        log(LogKind::Dim, name + (on ? " : déjà sous tension." : " : déjà hors tension."));
        return false;
    }
    if (!on && s == PowerSystem::Scanners && scannersBusy())
    {
        log(LogKind::Warn, "Impossible de couper les scanners : une procédure de transfert est en cours.");
        return false;
    }
    // Mise en marche : le programme doit tenir en mémoire.
    if (on && !reserveMemory(standbyMemory(s), s == PowerSystem::Atelier ? "lancer l'atelier"
                                                                         : "remettre sous tension : " + name))
        return false;
    if (!on && s == PowerSystem::Superscan && m_scan.running)
    {
        m_scan.running = false;
        log(LogKind::Warn, "Superscan interrompu (" + percent(m_scan.progress) + ").");
    }
    computeDemands();
    const float before = m_resources.memoryFree();
    m_energy.setEnabled(s, on);
    computeLoads();
    computeDemands();
    std::string what = s == PowerSystem::Atelier ? (on ? " : programme lancé" : " : programme arrêté")
                                                 : (on ? " : remis sous tension" : " : mis hors tension");
    const float freed = m_resources.memoryFree() - before;
    if (freed > 0.5f)
        what += " (" + formatMemory(freed) + " libérés)";
    log(on ? LogKind::Ok : LogKind::Info, name + what + ".");
    return true;
}

void Simulation::economyMode()
{
    bool any = false;
    for (PowerSystem s : {PowerSystem::Atelier, PowerSystem::Holomap, PowerSystem::Superscan, PowerSystem::Scanners})
    {
        if (!m_energy.enabled(s))
            continue;
        if (s == PowerSystem::Superscan && m_scan.running)
        {
            log(LogKind::Dim, "Superscan en cours : laissé sous tension.");
            continue;
        }
        if (s == PowerSystem::Scanners && scannersBusy())
        {
            log(LogKind::Dim, "Scanners occupés : laissés sous tension.");
            continue;
        }
        any = setPower(s, false) || any;
    }
    if (!any)
        log(LogKind::Dim, "Aucun système non essentiel à couper.");
    else
        log(LogKind::Info, "Mode économie : consommation " + formatPower(m_energy.consumption()) + ", bilan " +
                               formatPower(m_energy.balance(), true) + ", mémoire libre " +
                               formatMemory(m_resources.memoryFree()) + ".");
}

Simulation::ProgramActivity Simulation::activity() const
{
    ProgramActivity a;
    for (const auto& w : m_warriors)
    {
        if (w.state == WState::Transfert || w.state == WState::Scanner || w.state == WState::Virtualisation)
            ++a.procedures;
        if (w.state == WState::Transfert || w.state == WState::Virtualisation)
            ++a.transfers;
        if (w.state == WState::Lyoko || w.state == WState::Devirtualisation)
            ++a.warriors;
    }
    for (int v = 0; v < VehicleCount; ++v)
        a.vehicles[v] = m_vehicles[v].present();
    return a;
}

void Simulation::computeLoads()
{
    const EnergyParams& p = m_energy.params();
    const ProgramActivity a = activity();
    m_energy.setLoad(PowerSystem::Noyau, p.noyau);
    m_energy.setLoad(PowerSystem::Holomap, m_energy.enabled(PowerSystem::Holomap) ? p.holomap : 0.f);
    m_energy.setLoad(PowerSystem::Superscan, !m_energy.enabled(PowerSystem::Superscan) ? 0.f
                                             : m_scan.running                           ? p.superscanActive
                                                                                        : p.superscanStandby);
    // Scanners : veille si sous tension, plus chaque transfert / virtualisation en cours. Une
    // procédure en cours est toujours alimentée (on ne coupe pas un transfert à mi-chemin).
    m_energy.setLoad(PowerSystem::Scanners, (m_energy.enabled(PowerSystem::Scanners) ? p.scannerStandby : 0.f) +
                                                a.transfers * p.scannerActive);
    m_energy.setLoad(PowerSystem::Lyokoguerriers, a.warriors * p.warrior);
    float vehicles = 0.f;
    for (int v = 0; v < VehicleCount; ++v)
        if (a.vehicles[v])
            vehicles += p.vehicle[v];
    m_energy.setLoad(PowerSystem::Vehicules, vehicles);
    m_energy.setLoad(PowerSystem::Rvlp, 0.f); // coût ponctuel uniquement
    m_energy.setLoad(PowerSystem::Atelier, m_energy.enabled(PowerSystem::Atelier) ? p.atelier : 0.f);
}

void Simulation::shedLoad()
{
    // Délestage automatique, un élément par pas, du moins utile au plus utile. Jamais les
    // fonctions essentielles (noyau, maintien des Lyokoguerriers, dévirtualisation de sécurité).
    if (m_energy.enabled(PowerSystem::Atelier))
    {
        log(LogKind::Alert, "Délestage automatique : atelier.");
        m_energy.setEnabled(PowerSystem::Atelier, false);
        return;
    }
    if (m_energy.enabled(PowerSystem::Superscan))
    {
        log(LogKind::Alert, "Délestage automatique : superscan.");
        if (m_scan.running)
            m_scan.running = false;
        m_energy.setEnabled(PowerSystem::Superscan, false);
        return;
    }
    if (m_energy.enabled(PowerSystem::Holomap))
    {
        log(LogKind::Alert, "Délestage automatique : holomap.");
        m_energy.setEnabled(PowerSystem::Holomap, false);
        return;
    }
    if (m_energy.enabled(PowerSystem::Scanners) && !scannersBusy())
    {
        log(LogKind::Alert, "Délestage automatique : veille des scanners.");
        m_energy.setEnabled(PowerSystem::Scanners, false);
        return;
    }
    // Véhicules : d'abord ceux qui sont vides, puis ceux dont l'équipage peut descendre sans risque.
    for (int pass = 0; pass < 2; ++pass)
        for (int v = 0; v < VehicleCount; ++v)
        {
            const Vehicle& veh = m_vehicles[v];
            if (!veh.present() || (pass == 0 && !veh.riders.empty()) || !crewCanLeave(v))
                continue;
            log(LogKind::Alert, std::string("Délestage automatique : ") + veh.spec().name + ".");
            devirtualizeVehicle(v);
            return;
        }
}

void Simulation::updateEnergy(float dt)
{
    computeLoads();
    switch (m_energy.step(dt))
    {
        case EnergyEvent::Low:
            log(LogKind::Warn, "Réserve énergétique basse : " + percent(m_energy.ratio()) + " (bilan " +
                                   formatPower(m_energy.balance(), true) + "). Pensez à « energie economie ».");
            break;
        case EnergyEvent::Critical:
            log(LogKind::Alert, "RÉSERVE ÉNERGÉTIQUE CRITIQUE : " + percent(m_energy.ratio()) + " (bilan " +
                                    formatPower(m_energy.balance(), true) + ").");
            break;
        case EnergyEvent::Depleted:
            log(LogKind::Alert, "Réserve énergétique épuisée : délestage des systèmes non essentiels.");
            break;
        case EnergyEvent::Recovered:
            log(LogKind::Ok, "Réserve énergétique rétablie : " + percent(m_energy.ratio()) + ".");
            break;
        case EnergyEvent::None: break;
    }
    if (m_energy.starved())
    {
        shedLoad();
        computeDemands(); // la mémoire d'un programme délesté est rendue tout de suite
    }
}
