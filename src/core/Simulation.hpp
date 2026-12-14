#pragma once

#include "Sector.hpp"
#include "Energy.hpp"
#include "Resources.hpp"
#include "Vehicle.hpp"
#include "Voice.hpp"
#include "Xana.hpp"

#include <array>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Cœur du jeu : Lyoko, l'équipe, les monstres et XANA. Aucune dépendance à SFML :
// tout est testable unitairement (voir tests/).

enum class LogKind
{
    Info,
    Ok,
    Warn,
    Alert,
    User,
    Xana,
    Dim
};

enum class WState
{
    Terre,
    Attente,          // en file d'attente pour un scanner libre
    Transfert,
    Scanner,          // dans le scanner, prêt pour la virtualisation
    Virtualisation,
    Lyoko,
    Devirtualisation
};
const char* wstateName(WState s);
// « d'Aelita », « de Yumi » : complément de nom avec élision.
std::string ofName(const std::string& name);

enum class OrderType
{
    Auto,    // comportement autonome
    Move,    // aller à une case
    Tower,   // aller à une tour (Aelita y entre si elle est activée)
    Attack,  // attaquer un monstre précis
    Escort,  // suivre et protéger un équipier
    Defend,  // tenir une position et la défendre
    Retreat, // repli vers le point d'arrivée, sans engager
    Board    // rejoindre un véhicule et y embarquer
};
const char* orderName(OrderType t);

struct Order
{
    OrderType type = OrderType::Auto;
    Vec2i cell{-1, -1}; // Move / Defend
    int tower = -1;     // Tower / Defend (tour)
    int monster = -1;   // Attack : identifiant du monstre
    int ally = -1;      // Escort : index du coéquipier
    int vehicle = -1;   // Board : index du véhicule (VehicleType)
};

enum class Ability
{
    Supersprint, // Ulrich : vitesse et dégâts accrus
    Telekinesie, // Yumi : repousse et étourdit les monstres proches
    Bouclier,    // Odd : invulnérable quelques secondes
    Ailes        // Aelita : vole au-dessus de la mer numérique
};
const char* abilityName(Ability a);

struct Warrior
{
    Hero hero{};
    std::string name;
    std::string key; // nom normalisé pour les commandes
    Rgb color;
    bool isAelita = false;
    float damage = 10.f, range = 2.f, cooldown = 1.f, speed = 4.f;
    Ability ability{};
    float abilityCooldownMax = 15.f, abilityDuration = 0.f;

    WState state = WState::Terre;
    float timer = 0.f;      // progression de l'étape en cours (s)
    int scanner = -1;       // scanner occupé (0..2)
    bool autoVirt = false;  // enchaîner automatiquement sur la virtualisation
    int targetSector = 0;
    int sector = -1;
    Vec2f pos{};            // position horizontale, en cases (centre = x + 0.5)
    float alt = 0.f;        // altitude des pieds (modèle 3D) ; voir worldPos()
    Vec2f facing{1.f, 0.f}; // direction du regard (horizontale, normée) : vue subjective
    std::vector<NavNode> path;
    NavNode node;           // nœud de navigation où il se tient (niveau prévu par l'itinéraire)
    Vec2i pathGoal{-1, -1};
    bool pathFlying = false;
    float lp = 100.f;
    float attackTimer = 0.f;
    float hitFlash = 0.f;
    bool inTower = false;

    Order order;
    int engaged = -1;        // monstre actuellement visé (id), pour l'affichage
    float abilityCd = 0.f;   // temps avant de pouvoir réutiliser la capacité
    float abilityTime = 0.f; // durée restante de l'effet
    float lowLpWarned = 0.f;

    // Véhicule : index du véhicule occupé (-1 à pied) ; la place est l'ordre dans Vehicle::riders.
    int vehicle = -1;
    // Chute (véhicule détruit en vol...) : vitesse verticale et altitude de départ.
    bool falling = false;
    float fallSpeed = 0.f;
    float fallFrom = 0.f;
    float askCd = 0.f;   // délai avant de pouvoir redemander un véhicule
    float boardCd = 0.f; // après un débarquement voulu : pas de réembarquement spontané

    // Bulle de dialogue affichée sur la carte.
    std::string bubble;
    float bubbleTime = 0.f;
};

enum class MonsterType
{
    Kankrelat,
    Blok,
    Krabe,
    Frelion,
    Megatank,
    Tarentule
};

struct MonsterSpec
{
    const char* name;
    float hp, damage, range, cooldown, speed;
    bool flying;
};
const MonsterSpec& monsterSpec(MonsterType t);

struct Monster
{
    int id = 0;
    MonsterType type{};
    int sector = 0;
    Vec2f pos{};
    float alt = 0.f;
    Vec2f facing{1.f, 0.f};
    Vec2i home{};
    std::vector<NavNode> path;
    NavNode node;
    Vec2i pathGoal{-1, -1};
    bool pathFlying = false;
    float hp = 0.f;
    float attackTimer = 0.f;
    float wanderTimer = 0.f;
    float hitFlash = 0.f;
    float stun = 0.f;
    float phase = 0.f; // animation
    int target = -1;   // index du Lyokoguerrier visé
    int targetVehicle = -1; // véhicule visé (piloté par la cible, ou abandonné)
    // Rôle tactique confié par XANA (Libre : comportement historique, monstres posés à la main).
    MonsterRole role = MonsterRole::Libre;
    Vec2i post{-1, -1};    // poste tenu : défense, embuscade, interception, ralliement
    int focus = -1;        // Lyokoguerrier désigné (poursuite, diversion, assaut sur Aelita)
    int focusVehicle = -1; // véhicule à intercepter
    int slot = -1;         // place dans l'encerclement
    bool triggered = false; // embuscade déclenchée
};

// Position 3D (x, y horizontaux en cases, z = altitude) d'un personnage ou d'un monstre.
inline Vec3f worldPos(const Warrior& w) { return util::lift(w.pos, w.alt); }
inline Vec3f worldPos(const Monster& m) { return util::lift(m.pos, m.alt); }

struct Beam
{
    int sector;
    Vec2f from, to;
    Rgb color;
    float ttl, life;
};

struct Burst
{
    int sector;
    Vec2f at;
    Rgb color;
    float ttl, life;
};

struct Attack
{
    bool active = false;
    int sector = 0;
    int tower = 0;
    bool located = false;
    bool codeEntering = false;
    float codeTimer = 0.f;
    float danger = 0.f; // 0..100 : progression de l'attaque dans le monde réel
    float elapsed = 0.f;
    std::string realWorld;
};

struct ScanState
{
    bool running = false;
    float progress = 0.f; // 0..1 sur l'ensemble des territoires
    int currentSector() const { return std::min(3, static_cast<int>(progress * 4.f)); }
};

// Décision en cours de XANA (cerveau stratégique) : état et diagnostic. Jamais montrée au joueur
// sauf en mode diagnostic (« xana diag »).
struct XanaState
{
    Strategy strategy = Strategy::Classique;
    float strategyTime = 0.f;  // depuis l'adoption de la stratégie
    float reviewTimer = 0.f;
    float sinceWave = 0.f;
    int waves = 0;             // vagues de renfort envoyées
    int switches = 0;          // changements de stratégie pendant l'attaque
    int initialMonsters = 0;
    float damageDealt = 0.f;   // depuis l'adoption de la stratégie
    int monstersLost = 0;
    bool sighted = false;      // XANA a vu un Lyokoguerrier sur le territoire
    bool go = false;           // signal de l'assaut coordonné (encerclement)
    float coordTimer = 0.f;
    std::array<bool, StrategyCount> abandoned{};
    std::array<float, StrategyCount> scores{};
    AttackRecord record;       // observations de l'attaque, versées en mémoire à la fin
    float escortSum = 0.f, vehicleSum = 0.f;
    int escortSamples = 0, vehicleSamples = 0;
    std::array<Vec2f, 4> lastPos{}, velocity{};
    std::array<Vec2f, 3> lastVehPos{}, vehVelocity{};
    std::vector<Vec2i> anchors; // points d'embuscade / d'interception (itinéraires probables)
    Vec2i rally{-1, -1};
    float spotTimer = 0.f;
    bool changed = false;      // changement de comportement à signaler
    std::array<float, 4> spotCd{}; // regroupement, embuscade, encerclement, changement
};

// Résultat d'un ordre, utile pour l'interface et les tests.
enum class OrderResult
{
    Accepted,
    AcceptedRisky, // exécuté, mais un équipier a protesté
    Refused        // impossible (pas sur Lyoko, case inaccessible, autre territoire...)
};

class Simulation
{
public:
    using Logger = std::function<void(LogKind, const std::string&)>;
    using Speaker = std::function<void(int warrior, const std::string&)>;

    // Durées publiques (utilisées par l'interface et les tests).
    static constexpr float TransferTime = 1.2f;
    static constexpr float ScannerTime = 0.9f;
    static constexpr float VirtualizationTime = 1.6f;
    static constexpr float DevirtualizationTime = 1.1f;
    static constexpr float ScanDuration = 8.f;
    static constexpr float CodeDuration = 3.f;
    static constexpr float DangerDuration = 210.f;
    // Hauteur de vol au-dessus du relief survolé (Frelions, Aelita avec ses ailes).
    static constexpr float FlightHeight = 3.f;
    // Véhicules.
    static constexpr float VehicleVirtualizationTime = 1.f;
    static constexpr float BoardRange = 1.5f;     // distance horizontale pour monter à bord
    static constexpr float BoardReach = 5.f;      // hauteur maximale d'un véhicule pour y sauter depuis le sol
    static constexpr float DisembarkDrop = 6.f;   // hauteur maximale pour sauter d'un véhicule volant
    static constexpr float Gravity = 18.f;        // chute (cases/s²)
    static constexpr float SafeFall = 6.f;        // chute sans dommage
    static constexpr float FallDamage = 8.f;      // PV perdus par case au-delà de SafeFall
    static constexpr float VehicleLowHp = 0.35f;  // seuil d'alerte (fraction des PS)
    static constexpr float LongTrip = 30.f;       // distance à partir de laquelle on réclame un véhicule
    static constexpr float BoardCooldown = 20.f;  // délai sans réembarquement autonome après « debarque »

    explicit Simulation(std::uint32_t worldSeed);

    void setLogger(Logger l) { m_log = std::move(l); }
    void setSpeaker(Speaker s) { m_speak = std::move(s); }
    void update(float dt);

    // --- Commandes du pupitre ---
    void requestTransfer(const std::vector<int>& warriors, int sector, bool autoVirt);
    void virtualizeReady(int sector);
    void devirtualize(const std::vector<int>& warriors);
    bool startScan();
    bool enterCode();
    bool returnToPast();
    void forceAttack(int sector);
    int defaultSector() const;

    // --- Ordres tactiques ---
    OrderResult order(int warrior, const Order& o);
    bool useAbility(int warrior);
    // Monstre le plus proche d'un Lyokoguerrier (id), -1 si aucun sur son territoire.
    int nearestMonster(int warrior) const;

    // --- Véhicules ---
    // Virtualise un véhicule à côté d'un Lyokoguerrier (son pilote attitré si -1).
    // Énergie (voir docs/ENERGIE.md).
    const EnergyGrid& energy() const { return m_energy; }
    EnergyGrid& debugEnergy() { return m_energy; }
    bool setPower(PowerSystem s, bool on); // couper / rallumer un système non essentiel
    void economyMode();                    // coupe tous les systèmes non essentiels inutilisés
    bool scannersBusy() const;             // un transfert ou une virtualisation est en cours

    // Ressources informatiques (voir docs/RESSOURCES.md). Lancer / arrêter un programme : setPower.
    const ResourceGrid& resources() const { return m_resources; }
    ResourceGrid& debugResources() { return m_resources; }
    bool setPriority(Program s, Priority p);

    bool virtualizeVehicle(int vehicle, int nearWarrior = -1);
    bool devirtualizeVehicle(int vehicle);
    // Débarque immédiatement (refusé au-dessus du vide sans capacité de vol active).
    bool disembark(int warrior);
    // Embarquer : order(w, {OrderType::Board, ..., vehicle}).
    const std::array<Vehicle, VehicleCount>& vehicles() const { return m_vehicles; }
    const Vehicle& vehicle(int v) const { return m_vehicles[v]; }
    int findVehicle(const std::string& key) const;
    bool isPilot(int warrior) const;
    // Peut-il combattre maintenant (à pied, ou à une place compatible avec le combat) ?
    bool canFightNow(const Warrior& w) const;

    // --- Accès en lecture ---
    const Sector& sector(int i) const { return *m_sectors[i]; }
    Sector& sector(int i) { return *m_sectors[i]; }
    std::vector<Warrior>& warriors() { return m_warriors; }
    const std::vector<Warrior>& warriors() const { return m_warriors; }
    const std::vector<Monster>& monsters() const { return m_monsters; }
    const Monster* monster(int id) const;
    const std::vector<Beam>& beams() const { return m_beams; }
    const std::vector<Burst>& bursts() const { return m_bursts; }
    const Attack& attack() const { return m_attack; }
    const ScanState& scan() const { return m_scan; }
    const std::array<int, 3>& scanners() const { return m_scanners; }
    float time() const { return m_time; }
    float nextAttackIn() const { return m_nextAttack; }
    int attacksFoiled() const { return m_foiled; }
    int returnsToPast() const { return m_returns; }
    // XANA (diagnostic : ne pas afficher au joueur hors mode diagnostic).
    const XanaState& xana() const { return m_xana; }
    const XanaMemory& xanaMemory() const { return m_xanaMemory; }
    const std::deque<std::string>& xanaJournal() const { return m_xanaJournal; }
    Situation perceive() const; // ce que XANA observe du territoire attaqué
    bool canReturnToPast() const { return m_rvlpAvailable; }
    float flashWhite() const { return m_flashWhite; }
    float flashGreen() const { return m_flashGreen; }
    Rng& rng() { return m_rng; }

    int findWarrior(const std::string& key) const;
    int aelita() const { return 0; }

    // --- Outils de test / de mise en scène ---
    // Place directement un Lyokoguerrier sur Lyoko (sans passer par les scanners).
    void debugPlace(int warrior, int sector, Vec2i cell);
    int debugSpawn(MonsterType type, int sector, Vec2i cell);
    void debugSetNextAttack(float seconds) { m_nextAttack = seconds; }
    // Impose une stratégie (tests) : rôles et postes redistribués aussitôt.
    void debugXanaStrategy(Strategy s);
    XanaMemory& debugXanaMemory() { return m_xanaMemory; }
    XanaState& debugXana() { return m_xana; }
    std::vector<Monster>& debugMonsters() { return m_monsters; }
    // Rôles redistribués selon la stratégie courante (après des debugSpawn, par exemple).
    void debugXanaReplan() { applyPlan(); }
    // Place d'un encercleur autour du groupe (rang parmi les survivants ; diagnostic et tests).
    Vec2i encirclePlace(const Monster& m) const;
    void setChatter(bool enabled) { m_chatter = enabled; }
    // Pose directement un véhicule actif (altitude : sol, ou croisière pour un volant si alt < 0).
    void debugPlaceVehicle(int vehicle, int sector, Vec2i cell, float alt = -1.f);
    void debugHitVehicle(int vehicle, float dmg) { hitVehicle(vehicle, dmg); }
    // Embarque sans déplacement ni contrôle de distance (mise en scène des tests).
    void debugBoard(int warrior, int vehicle) { board(warrior, vehicle); }

private:
    void log(LogKind k, const std::string& s) const
    {
        if (m_log)
            m_log(k, s);
    }
    // Fait parler un Lyokoguerrier (important = ignore la limite de bavardage).
    void say(int warrior, VoiceEvent ev, bool important = false, const std::string& other = {},
             const std::string& target = {});
    int pickWarner(int ordered) const;
    float threatAt(int sector, Vec2f p, float radius) const;
    bool fighterNear(int sector, Vec2f p, float radius, int except) const;

    void updateWarriorPipeline(Warrior& w, float dt);
    void updateWarriorLyoko(int index, float dt);
    void autonomous(int index, float dt);
    void updateMonster(Monster& m, float dt);
    void updateXana(float dt);
    void updateScan(float dt);
    // XANA stratégique (SimulationXana.cpp).
    void xanaOpening();
    void updateStrategy(float dt);
    void reviewStrategy();
    void adoptStrategy(Strategy s, const std::string& why);
    void applyPlan();
    void reinforce();
    void recordAttack(bool xanaWon);
    void spotSuspicious();
    void xanaNote(const std::string& s);
    bool farFromTeam(Vec2i c, float d) const;
    std::vector<Vec2i> pickPosts(Vec2i around, float rmin, float rmax, int k, const std::vector<Vec2i>& avoid,
                                 float minFromTeam) const;
    std::vector<Vec2i> routeAnchors(float along) const;
    // Tactique individuelle des monstres.
    void updateMonsterRole(Monster& m, float dt);
    void engage(Monster& m, int target, int vehicleTarget, float dt);
    int pickTarget(const Monster& m, float radius, int focus, bool nearTowerOnly) const;
    bool visibleTo(const Monster& m, int warrior, float radius) const;
    void updateEnergy(float dt);
    void computeLoads();
    void updateResources(float dt);
    void computeDemands();
    // Vérifie qu'il reste `mo` Mo libres pour une opération ; sinon journalise le refus motivé.
    bool reserveMemory(float mo, const std::string& what);
    float standbyMemory(Program s) const; // mémoire occupée par un programme dès sa mise en marche
    // Activité des programmes, dérivée de l'état : source unique des charges et des demandes.
    struct ProgramActivity
    {
        int procedures = 0; // scanners occupés (transfert, attente dans le scanner, virtualisation)
        int transfers = 0;  // transferts et virtualisations en cours
        int warriors = 0;   // Lyokoguerriers virtualisés ou en dévirtualisation
        std::array<bool, VehicleCount> vehicles{};
    };
    ProgramActivity activity() const;
    void shedLoad();
    bool payEnergy(PowerSystem s, float cost, const std::string& what);
    bool crewCanLeave(int vehicle, int* blocking = nullptr) const;
    void launchAttack(int sector);
    void endAttack(bool deactivated);
    void spawnMonsters();
    void hitWarrior(int index, float dmg);
    void hitMonster(Monster& m, float dmg, int by);
    bool fireAt(int index, Monster& m);
    // targetLevel : niveau de la case visée (-1 : le plus proche de l'altitude actuelle).
    void moveTo(Warrior& w, Vec2i target, float dt, int targetLevel = -1);
    // Déplacement d'un Warrior ou d'un Monster (mêmes champs) vers une case.
    template <class Body>
    void moveAlong(Body& b, const Sector& s, Vec2i target, float speed, float dt, bool flying, int targetLevel = -1);
    // Recale l'altitude d'un corps sur le modèle 3D (sol suivi, ou hauteur de vol).
    template <class Body>
    void settle(Body& b, bool flying) const;
    void assignScanners();
    void materialize(int index, const char* reason);
    void tryEnterTower(int index, bool react = true);
    Monster* monsterById(int id);
    float speedOf(const Warrior& w) const;

    // Véhicules (SimulationVehicles.cpp).
    void updateVehicle(int v, float dt);
    void driveVehicle(int v, Vec2i target, float dt);
    void flyAlong(Vehicle& v, Vec2i target, float speed, float dt);
    float cruiseAltitude(const Vehicle& v, Vec2i c) const;
    void syncRiders(int v);
    void board(int warrior, int v);
    void releaseSeat(int warrior);
    void dropRider(int warrior, int v, bool controlled);
    void hitVehicle(int v, float dmg);
    void destroyVehicle(int v);
    void resetVehicles();
    void updateFall(int warrior, float dt);
    std::optional<NavNode> boardingNode(int warrior, int v) const;
    void updateBoarding(int warrior, float dt);
    void vehicleInitiative(int warrior);
    void askVehicle(int warrior, float tripLength);

    Rng m_rng;
    Logger m_log;
    Speaker m_speak;
    std::array<std::unique_ptr<Sector>, TerritoryCount> m_sectors;
    std::vector<Warrior> m_warriors;
    std::vector<Monster> m_monsters;
    std::array<Vehicle, VehicleCount> m_vehicles;
    EnergyGrid m_energy;
    XanaState m_xana;
    XanaMemory m_xanaMemory;
    Rng m_xanaRng;
    std::deque<std::string> m_xanaJournal;
    std::array<int, 4> m_targetLoad{}; // assaillants par Lyokoguerrier pendant ce pas
    ResourceGrid m_resources;
    int m_memoryWait = -1; // Lyokoguerrier bloqué dans la file faute de mémoire (alerte déjà donnée)
    std::vector<Beam> m_beams;
    std::vector<Burst> m_bursts;
    std::array<int, 3> m_scanners{-1, -1, -1};
    std::array<float, 4> m_voiceCd{};
    std::deque<int> m_queue;
    Attack m_attack;
    ScanState m_scan;
    float m_time = 0.f;
    float m_nextAttack = 0.f;
    float m_retreatTimer = -1.f;
    int m_nextMonsterId = 1;
    int m_foiled = 0;
    int m_returns = 0;
    int m_attackCount = 0;
    bool m_rvlpAvailable = false;
    bool m_chatter = true;
    float m_flashWhite = 0.f;
    float m_flashGreen = 0.f;
};
