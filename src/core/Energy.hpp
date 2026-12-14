// Modèle énergétique du SuperCalculateur (sans SFML).
//
// Unités : énergie en kJ, puissance en kW (= kJ/s). La réserve est intégrée à chaque pas
// (puissance × dt), donc indépendante du découpage temporel. Tous les paramètres d'équilibrage
// sont regroupés dans `energyParams()`.
#pragma once

#include <array>
#include <string>

// Postes de consommation, aussi utilisés pour ventiler les coûts ponctuels.
enum class PowerSystem
{
    Noyau,          // fonctionnement du SuperCalculateur et de Lyoko (essentiel)
    Holomap,        // projection des territoires sur le pupitre (non essentiel)
    Superscan,      // veille du module + balayage en cours (non essentiel)
    Scanners,       // veille des scanners + transferts / virtualisations (non essentiel au repos)
    Lyokoguerriers, // maintien des Lyokoguerriers sur Lyoko (essentiel)
    Vehicules,      // maintien des véhicules virtualisés
    Rvlp,           // retour vers le passé (coût ponctuel uniquement)
    Atelier,        // atelier de programmation de Jérémie : gros programme facultatif (non essentiel)
};
inline constexpr int PowerSystemCount = 8;
// Les « systèmes » énergétiques sont aussi les programmes du SuperCalculateur (voir Resources.hpp) :
// un seul état marche / arrêt par programme, porté par EnergyGrid::enabled.
const char* powerSystemName(PowerSystem s);
const char* powerSystemKey(PowerSystem s); // mot-clé des commandes (sans accent)
bool powerSystemEssential(PowerSystem s);   // un système essentiel ne peut pas être coupé
bool powerSystemDefaultOn(PowerSystem s);   // état au démarrage (l'atelier démarre arrêté)

struct EnergyParams
{
    float capacity;  // réserve maximale (kJ)
    float initial;   // réserve au démarrage (kJ)
    float production; // production continue (kW)

    // Consommations continues (kW).
    float noyau;
    float holomap;
    float superscanStandby, superscanActive;
    float scannerStandby;  // l'ensemble des scanners, en veille
    float scannerActive;   // par scanner en transfert ou en virtualisation
    float warrior;         // par Lyokoguerrier virtualisé
    std::array<float, 3> vehicle; // par véhicule présent (indexé par VehicleType)
    float atelier;         // atelier de programmation en marche

    // Coûts ponctuels (kJ).
    float costVirtualization;        // par Lyokoguerrier
    float costVehicleVirtualization; // par véhicule
    float costSuperscan;             // lancement d'un balayage
    float costReturnToPast;

    // Seuils d'alerte (fraction de la capacité) et hystérésis de réarmement.
    float lowThreshold, criticalThreshold, rearm;
};

const EnergyParams& energyParams();

enum class EnergyEvent
{
    None,
    Low,       // la réserve passe sous le seuil bas
    Critical,  // la réserve passe sous le seuil critique
    Depleted,  // réserve vide alors que le bilan est négatif
    Recovered, // la réserve repasse au-dessus du seuil bas (+ hystérésis)
};

// Réseau énergétique : réserve, charges continues par système, coûts ponctuels.
class EnergyGrid
{
public:
    explicit EnergyGrid(const EnergyParams& p = energyParams());

    const EnergyParams& params() const { return m_p; }
    float reserve() const { return m_reserve; }
    float capacity() const { return m_p.capacity; }
    float ratio() const { return m_reserve / m_p.capacity; }
    float production() const { return m_p.production; }
    float consumption() const; // somme des charges continues (kW)
    float balance() const { return production() - consumption(); }
    float load(PowerSystem s) const { return m_load[idx(s)]; }
    void setLoad(PowerSystem s, float kw) { m_load[idx(s)] = kw; }

    // Énergie consommée depuis le début (continu + ponctuel), par système. Jamais remise à zéro :
    // le retour vers le passé n'efface pas ce que le SuperCalculateur a réellement dépensé.
    float consumed(PowerSystem s) const { return m_consumed[idx(s)]; }
    float totalProduced() const { return m_produced; }

    bool enabled(PowerSystem s) const { return m_enabled[idx(s)]; }
    // Coupe ou rallume un système ; refusé (false) pour un système essentiel.
    bool setEnabled(PowerSystem s, bool on);

    bool canAfford(float kj) const { return kj <= m_reserve + 1e-4f; }
    // Coût ponctuel : tout ou rien. Refusé si la réserve ne le couvre pas.
    bool spend(PowerSystem s, float kj);
    // Fonction de sécurité (jamais refusée) : prélève ce qui est disponible, au plus `kj`.
    float spendAvailable(PowerSystem s, float kj);

    // Intègre la production et les charges sur dt. La réserve reste dans [0, capacité] :
    // si elle se vide, seule la production alimente encore les systèmes.
    EnergyEvent step(float dt);
    // Dernier pas : la demande dépassait-elle ce qui était disponible ?
    bool starved() const { return m_starved; }

    // Pour les tests.
    void debugSetReserve(float kj);

private:
    static int idx(PowerSystem s) { return static_cast<int>(s); }

    EnergyParams m_p;
    float m_reserve;
    float m_produced = 0.f;
    std::array<float, PowerSystemCount> m_load{};
    std::array<float, PowerSystemCount> m_consumed{};
    std::array<bool, PowerSystemCount> m_enabled{};
    bool m_lowWarned = false, m_criticalWarned = false, m_depletedWarned = false;
    bool m_starved = false;
};

// « 1 234 kJ », « +12,5 kW » : formats du pupitre.
std::string formatEnergy(float kj);
std::string formatPower(float kw, bool sign = false);
