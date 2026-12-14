#pragma once

#include "Terrain.hpp"
#include "Util.hpp"

#include <vector>

// Véhicules des Lyokoguerriers (voir docs/VEHICULES.md). Données pures, sans SFML.
// Ajouter un véhicule = ajouter une valeur à VehicleType et une ligne à vehicleSpec().

enum class VehicleType
{
    Overbike, // terrestre, Ulrich
    Overboard, // volant, Odd
    Overwing // volant biplace, Yumi
};
inline constexpr int VehicleCount = 3;

struct VehicleSpec
{
    const char* name;      // « Overbike »
    const char* key;       // nom normalisé pour les commandes
    int owner;             // index du pilote attitré (1 Ulrich, 2 Yumi, 3 Odd)
    float speed;           // vitesse de croisière (cases/s)
    float turnRate;        // maniabilité : vitesse de virage (rad/s)
    float maxHp;           // résistance (points de structure)
    int seats;             // places, pilote compris
    bool flying;           // vole (franchit le vide) ou roule (navigation au sol)
    float cruiseHeight;    // hauteur de vol au-dessus du relief survolé
    float maxAltitude;     // plafond : une colonne plus haute doit être contournée
    float climbRate;       // vitesse verticale (cases/s)
    bool pilotFights;      // le pilote peut-il combattre en conduisant ?
};
const VehicleSpec& vehicleSpec(VehicleType t);

enum class VehicleState
{
    Absent,         // non virtualisé
    Virtualisation, // en cours d'apparition sur Lyoko
    Actif
};
const char* vehicleStateName(VehicleState s);

// Un véhicule. Ses champs de déplacement portent les mêmes noms que ceux de Warrior et
// Monster, ce qui permet de réutiliser Simulation::moveAlong / settle (navigation 3D).
struct Vehicle
{
    VehicleType type{};
    VehicleState state = VehicleState::Absent;
    float timer = 0.f;      // progression de la virtualisation
    int sector = -1;
    Vec2f pos{};
    float alt = 0.f;
    Vec2f facing{1.f, 0.f}; // direction du dernier déplacement
    Vec2f heading{1.f, 0.f}; // orientation réelle : rattrape `facing` à la vitesse de virage
    NavNode node;           // nœud de sol (véhicule terrestre)
    std::vector<NavNode> path; // au sol : nœuds du graphe ; en vol : cases (niveau FlightLevel)
    Vec2i pathGoal{-1, -1};
    bool pathFlying = false;
    float hp = 0.f;
    float hitFlash = 0.f;
    bool damagedWarned = false;
    bool flewThisStep = false; // flyAlong a déjà ajusté l'altitude pendant ce pas
    int caller = -1;         // Lyokoguerrier auprès duquel il a été virtualisé (réaction à l'arrivée)
    std::vector<int> riders; // index des Lyokoguerriers à bord ; riders[0] = pilote

    const VehicleSpec& spec() const { return vehicleSpec(type); }
    bool present() const { return state != VehicleState::Absent; }
    int pilot() const { return riders.empty() ? -1 : riders.front(); }
    bool hasFreeSeat() const { return static_cast<int>(riders.size()) < spec().seats; }
};

inline Vec3f worldPos(const Vehicle& v) { return util::lift(v.pos, v.alt); }
