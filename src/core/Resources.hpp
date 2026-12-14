// Ressources informatiques du SuperCalculateur (sans SFML) : mémoire vive et puissance de calcul.
//
// Les programmes sont les mêmes que les systèmes énergétiques (PowerSystem) : leur état
// marche / arrêt est celui d'EnergyGrid::enabled, et leur activité (scanners occupés, guerriers
// virtualisés, véhicules...) est dérivée de l'état de la simulation, comme les charges électriques.
// Ce module ne garde donc que ce qui lui est propre : occupation mémoire, demande et répartition
// du calcul, priorités, alertes. Unités : mémoire en Mo, calcul en UC (unités de calcul).
// Tous les paramètres d'équilibrage sont dans `resourceParams()`. Règles : docs/RESSOURCES.md.
#pragma once

#include "Energy.hpp"

#include <array>
#include <string>

using Program = PowerSystem;

// Priorité d'exécution : la puissance de calcul est servie de la plus haute à la plus basse.
enum class Priority
{
    Basse,
    Normale,
    Haute,
    Critique, // réservée aux programmes essentiels ; non modifiable
};
const char* priorityName(Priority p);
bool programCritical(Program s); // noyau, maintien des Lyokoguerriers, RVLP : priorité Critique fixe
Priority defaultPriority(Program s);

struct ResourceParams
{
    // Mémoire vive (Mo).
    float memory;        // capacité totale
    float memNoyau;      // réservée au noyau du SuperCalculateur
    float memLyoko;      // réservée à Lyoko (les quatre territoires chargés)
    float memHolomap;
    float memSuperscanStandby, memSuperscanActive;
    float memScannerStandby; // pilotes des scanners, sous tension
    float memProcedure;      // par procédure en cours (scanner occupé + profil du Lyokoguerrier)
    float memWarrior;        // par Lyokoguerrier virtualisé (≤ memProcedure : la virtualisation ne coûte rien de plus)
    std::array<float, 3> memVehicle; // par véhicule présent (indexé par VehicleType)
    float memAtelier;
    float memReturnToPast;   // pic temporaire pendant le calcul du retour vers le passé

    // Puissance de calcul (UC).
    float cpu;               // capacité maximale
    float cpuNoyau;          // noyau + simulation de Lyoko
    float cpuHolomap;
    float cpuSuperscanStandby, cpuSuperscanActive;
    float cpuScannerStandby;
    float cpuProcedure;      // par transfert / virtualisation en cours
    float cpuWarrior;        // par Lyokoguerrier virtualisé (ou en dévirtualisation)
    std::array<float, 3> cpuVehicle;
    float cpuAtelier;

    // Progression minimale garantie (fraction de la demande), même en pleine saturation.
    float floorCritical, floorOther;
    // Alerte mémoire (fraction de la capacité) et hystérésis de réarmement.
    float memoryAlert, rearm;
    // Fin de saturation du calcul annoncée après ce délai sans saturation (s) : pas de clignotement
    // du journal quand une procédure commence et finit.
    float cpuCalm;
};

const ResourceParams& resourceParams();

// Alertes émises par un pas (une seule fois par franchissement).
struct ResourceEvents
{
    bool memoryHigh = false, memoryOk = false;
    bool cpuSaturated = false, cpuOk = false;
};

class ResourceGrid
{
public:
    explicit ResourceGrid(const ResourceParams& p = resourceParams());

    const ResourceParams& params() const { return m_p; }

    // --- Mémoire ---
    float memoryCapacity() const { return m_memCapacity; }
    float memoryReserved() const { return m_p.memNoyau + m_p.memLyoko; }
    float memoryPrograms() const;
    float memoryUsed() const { return memoryReserved() + memoryPrograms(); }
    float memoryFree() const;
    float memoryRatio() const { return memoryUsed() / m_memCapacity; }
    float memory(Program s) const { return m_mem[idx(s)]; }
    void setMemory(Program s, float mo) { m_mem[idx(s)] = mo; }
    bool fits(float mo) const { return mo <= memoryFree() + 1e-3f; }

    // --- Calcul ---
    float cpuCapacity() const { return m_cpuCapacity; }
    float cpuDemand(Program s) const { return m_demand[idx(s)]; }
    void setCpuDemand(Program s, float uc) { m_demand[idx(s)] = uc; }
    float cpuDemandTotal() const;
    float cpu(Program s) const { return m_alloc[idx(s)]; } // part attribuée au dernier `allocate`
    float cpuUsed() const;
    float cpuLoad() const { return cpuUsed() / m_cpuCapacity; }
    // Vitesse d'exécution (part servie / demande) : 1 sans ralentissement, jamais 0 si demande.
    float speed(Program s) const { return m_speed[idx(s)]; }
    bool saturated() const { return cpuDemandTotal() > m_cpuCapacity + 1e-3f; }

    Priority priority(Program s) const { return m_priority[idx(s)]; }
    // Refusé (false) pour un programme critique, ou pour donner la priorité Critique à un autre.
    bool setPriority(Program s, Priority p);

    // Répartit la puissance de calcul (voir docs/RESSOURCES.md) :
    //   1. planchers des programmes critiques, 2. planchers des autres,
    //   3. le reste par niveau de priorité décroissant, au prorata des besoins à l'intérieur d'un niveau.
    void allocate();
    // allocate() + alertes de saturation (hystérésis).
    ResourceEvents step(float dt);

    // Pour les tests.
    void debugSetMemoryCapacity(float mo) { m_memCapacity = mo; }
    void debugSetCpuCapacity(float uc) { m_cpuCapacity = uc; }

private:
    static int idx(Program s) { return static_cast<int>(s); }

    ResourceParams m_p;
    float m_memCapacity, m_cpuCapacity;
    std::array<float, PowerSystemCount> m_mem{};
    std::array<float, PowerSystemCount> m_demand{};
    std::array<float, PowerSystemCount> m_alloc{};
    std::array<float, PowerSystemCount> m_speed{};
    std::array<Priority, PowerSystemCount> m_priority{};
    bool m_memoryWarned = false, m_cpuWarned = false;
    float m_cpuCalmTime = 0.f;
};

// « 1 024 Mo », « 12,5 UC » : formats du pupitre.
std::string formatMemory(float mo);
std::string formatCpu(float uc);
