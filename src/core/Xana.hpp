// Intelligence stratégique de XANA (sans SFML, sans dépendance à Simulation).
//
// Deux niveaux séparés :
//  - ici, la décision STRATÉGIQUE : perception de la situation (`Situation`, uniquement des faits
//    observables : positions, santé, véhicules, forces — jamais les ordres du joueur), mémoire
//    limitée des attaques passées (`XanaMemory`), évaluation et choix d'une stratégie, répartition
//    des rôles entre les monstres ;
//  - dans SimulationXana.cpp, le comportement TACTIQUE de chaque monstre selon son rôle, qui
//    réutilise la navigation et le combat existants.
// Tous les paramètres d'équilibrage sont dans `xanaParams()`. Règles : docs/XANA.md.
#pragma once

#include "Util.hpp"

#include <array>
#include <deque>
#include <string>
#include <vector>

enum class Strategy
{
    Classique,     // défense de la tour activée, assaut sur qui s'en approche
    Embuscade,     // monstres postés sur les itinéraires probables
    Diversion,     // harceler les gardes d'Aelita pour les éloigner, puis frapper Aelita
    Encerclement,  // encercler le groupe et attaquer ensemble
    Concentration, // tout sur un Lyokoguerrier isolé ou affaibli
    Interception,  // intercepter les véhicules en mouvement
    Repli,         // retraite tactique et regroupement avant une nouvelle offensive
};
inline constexpr int StrategyCount = 7;
const char* strategyName(Strategy s);

// Rôle tactique d'un monstre. `Libre` = comportement historique (monstres posés à la main, tests).
enum class MonsterRole
{
    Libre,
    Defense,      // tient un poste autour de la tour, intervient dans son périmètre
    Assaut,       // attaque (cible répartie entre les monstres)
    Embuscade,    // attend, caché à son poste, qu'un Lyokoguerrier passe à portée
    Diversion,    // harcèle un garde d'Aelita et l'attire à l'écart
    Poursuite,    // traque une cible désignée, partout sur le territoire
    Interception, // coupe la route d'un véhicule
    Encerclement, // rejoint sa place autour du groupe, attaque au signal
    Regroupement, // se replie au point de ralliement (légitime défense seulement)
};
inline constexpr int RoleCount = 9;
const char* roleName(MonsterRole r);

struct XanaParams
{
    // Révision de la stratégie.
    float reviewInterval;  // période d'évaluation (s)
    float minDwell;        // durée minimale d'une stratégie avant un changement pour inefficacité (s)
    int maxSwitches;       // changements de stratégie par attaque
    float switchMargin;    // avance de score exigée pour changer
    float lossWeight;      // poids d'un monstre perdu face aux dégâts infligés (efficacité)
    float ineffective;     // efficacité sous laquelle une stratégie est jugée inefficace

    // Renforts.
    float reinforceInterval; // délai minimal entre deux vagues (s)
    int maxWaves;            // vagues de renfort par attaque
    int maxMonsters;         // monstres simultanés sur le territoire attaqué
    float minSpawnDistance;  // aucune apparition plus près d'un Lyokoguerrier ou d'un véhicule (cases)

    // Tactique.
    float sight;           // portée de détection d'un monstre (cases)
    float defendLeash;     // un défenseur ne s'éloigne pas plus de la tour
    float ambushTrigger;   // déclenchement d'une embuscade
    float selfDefense;     // un monstre en repli riposte sous cette distance
    float escortRadius;    // un Lyokoguerrier « escorte » Aelita sous cette distance
    float isolation;       // isolé : aucun coéquipier sous cette distance
    float weakLp;          // affaibli : points de vie sous ce seuil
    int maxPerTarget;      // assaillants par cible (hors concentration)
    float crowdPenalty;    // pénalité de score par assaillant déjà sur une cible
    float encircleRadius;  // rayon de l'encerclement autour du groupe
    float coordinateTimeout; // l'assaut coordonné part au plus tard après ce délai (s)
    float regroupTime;     // durée maximale d'un regroupement avant réévaluation (s)
    float interceptLead;   // anticipation de la trajectoire d'un véhicule (s)

    // Mémoire et adaptation.
    int memorySize;        // attaques retenues
    float failurePenalty;  // facteur appliqué par échec récent d'une stratégie
    float failureFloor;    // facteur minimal (une stratégie n'est jamais exclue)
    float successBonus;    // facteur par succès récent
    float adaptWeight;     // poids des tendances observées du joueur
    float ratingWeight;    // poids du rendement observé de chaque stratégie (par point de bilan/s)
    float ratingMin, ratingMax; // bornes du facteur de rendement
    float jitter;          // part aléatoire (déterministe) du choix
    float roleStickiness;  // prime d'affinité pour garder son rôle lors d'un nouveau plan

    // Signalements des Lyokoguerriers.
    float spotRange;       // un Lyokoguerrier remarque ce qui se passe sous cette distance
    float spotCooldown;    // délai entre deux signalements du même type (s)
};
const XanaParams& xanaParams();

// --- Perception (faits observables uniquement) ---
struct WarriorView
{
    bool present = false; // virtualisé sur le territoire attaqué, hors tour, hors chute
    bool aelita = false;
    Vec2f pos{};
    float alt = 0.f;
    Vec2f velocity{};     // déplacement observé (cases/s)
    float lp = 0.f;
    int vehicle = -1;
};

struct VehicleView
{
    bool present = false; // actif sur le territoire attaqué
    bool occupied = false;
    bool flying = false;
    Vec2f pos{};
    Vec2f velocity{};
};

struct Situation
{
    int sector = 0;
    Vec2i tower{};
    Vec2i arrival{};
    float elapsed = 0.f;
    std::array<WarriorView, 4> warriors{};
    std::array<VehicleView, 3> vehicles{};
    int monsters = 0;       // forces de XANA sur le territoire
    int initialMonsters = 0;
    int wavesLeft = 0;
    bool ambushSprung = false; // une embuscade a été déclenchée (le combat est engagé)
    // Bilan depuis le début de la stratégie courante.
    float damageDealt = 0.f;
    int monstersLost = 0;
    float strategyTime = 0.f;
};

// Indicateurs dérivés de la situation.
int presentCount(const Situation& s);
int aelitaIndex(const Situation& s);           // -1 si Aelita n'est pas là
int escortCount(const Situation& s, const XanaParams& p); // coéquipiers proches d'Aelita
int vulnerableWarrior(const Situation& s, const XanaParams& p); // isolé ou affaibli, -1 sinon
int movingVehicle(const Situation& s);         // véhicule occupé sur le territoire, -1 sinon
Vec2f groupCenter(const Situation& s);

// --- Mémoire stratégique limitée ---
struct AttackRecord
{
    Strategy opening = Strategy::Classique;
    std::array<bool, StrategyCount> used{};
    std::array<bool, StrategyCount> failed{}; // abandonnée pour inefficacité ou attaque perdue
    bool xanaWon = false;
    bool observed = false; // des Lyokoguerriers sont venus : les tendances sont significatives
    float escort = 0.f;  // escorte moyenne d'Aelita observée (0..3)
    float vehicles = 0.f; // part du temps où un véhicule était utilisé (0..1)
    // Rendement de chaque stratégie employée : bilan (dégâts - pertes) et durée d'emploi.
    std::array<float, StrategyCount> gain{};
    std::array<float, StrategyCount> time{};
};

class XanaMemory
{
public:
    void record(const AttackRecord& r, int capacity);
    const std::deque<AttackRecord>& records() const { return m_records; }
    // Tendances du joueur, moyennées sur les attaques retenues (adaptation progressive).
    float escortTendency() const;
    float vehicleTendency() const;
    int failures(Strategy s) const;
    int successes(Strategy s) const;
    // Rendement moyen observé (bilan par seconde d'emploi) ; false si jamais employée assez longtemps.
    bool rating(Strategy s, float& out) const;

private:
    std::deque<AttackRecord> m_records;
};

// --- Décision ---
// Score de chaque stratégie (≥ 0 ; 0 = inapplicable). `current` reçoit une petite prime de
// stabilité ; une stratégie jugée inefficace pendant cette attaque est pénalisée.
std::array<float, StrategyCount> scoreStrategies(const Situation& s, const XanaMemory& m, const XanaParams& p,
                                                 int current = -1,
                                                 const std::array<bool, StrategyCount>& abandoned = {});
// Choix pondéré déterministe (le meilleur score, départagé par un tirage borné `jitter`).
Strategy chooseStrategy(const std::array<float, StrategyCount>& scores, Rng& rng, const XanaParams& p);
// Efficacité de la stratégie en cours : dégâts infligés moins la valeur des monstres perdus.
float effectiveness(const Situation& s, const XanaParams& p);
// La stratégie courante n'a plus d'objet (plus de véhicule à intercepter, cible disparue...).
bool strategyObsolete(Strategy st, const Situation& s, const XanaParams& p);

// Rôles : part de chaque rôle pour une stratégie, affinité d'un type de monstre pour un rôle.
std::array<float, RoleCount> roleShare(Strategy s);
float roleAffinity(int monsterType, MonsterRole r);
// Répartit les rôles entre `types.size()` monstres (déterministe : quotas puis affinités). `current`
// (facultatif, même taille) : rôles actuels, légèrement favorisés pour éviter les volte-face inutiles.
std::vector<MonsterRole> assignRoles(Strategy s, const std::vector<int>& types,
                                     const std::vector<MonsterRole>& current = {});
