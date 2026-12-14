#pragma once

#include "Sector.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include <array>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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

struct Warrior
{
    std::string name;
    std::string key; // nom normalisé pour les commandes
    sf::Color color;
    bool isAelita = false;
    float damage = 10.f, range = 2.f, cooldown = 1.f, speed = 4.f;

    WState state = WState::Terre;
    float timer = 0.f;      // progression de l'étape en cours (s)
    int scanner = -1;       // scanner occupé (0..2)
    bool autoVirt = false;  // enchaîner automatiquement sur la virtualisation
    int targetSector = 0;
    int sector = -1;
    sf::Vector2f pos{};     // en cases (centre = x + 0.5)
    std::vector<sf::Vector2i> path;
    sf::Vector2i pathGoal{-1, -1};
    float lp = 100.f;
    float attackTimer = 0.f;
    float hitFlash = 0.f;
    bool inTower = false;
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
    sf::Vector2f pos{};
    sf::Vector2i home{};
    std::vector<sf::Vector2i> path;
    sf::Vector2i pathGoal{-1, -1};
    float hp = 0.f;
    float attackTimer = 0.f;
    float wanderTimer = 0.f;
    float hitFlash = 0.f;
    float phase = 0.f; // animation
};

struct Beam
{
    int sector;
    sf::Vector2f from, to;
    sf::Color color;
    float ttl, life;
};

struct Burst
{
    int sector;
    sf::Vector2f at;
    sf::Color color;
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

// Le cœur du SuperCalculateur : Lyoko, ses habitants et XANA.
class Simulation
{
public:
    using Logger = std::function<void(LogKind, const std::string&)>;

    explicit Simulation(std::uint32_t worldSeed);

    void setLogger(Logger l) { m_log = std::move(l); }
    void update(float dt);

    // --- Commandes du pupitre ---
    void requestTransfer(const std::vector<int>& warriors, int sector, bool autoVirt);
    void virtualizeReady(int sector);
    void devirtualize(const std::vector<int>& warriors);
    void startScan();
    void enterCode();
    void returnToPast();
    void forceAttack(int sector);
    int defaultSector() const;

    // --- Accès en lecture pour le rendu ---
    const Sector& sector(int i) const { return *m_sectors[i]; }
    Sector& sector(int i) { return *m_sectors[i]; }
    const std::vector<Warrior>& warriors() const { return m_warriors; }
    const std::vector<Monster>& monsters() const { return m_monsters; }
    const std::vector<Beam>& beams() const { return m_beams; }
    const std::vector<Burst>& bursts() const { return m_bursts; }
    const Attack& attack() const { return m_attack; }
    const ScanState& scan() const { return m_scan; }
    const std::array<int, 3>& scanners() const { return m_scanners; }
    float time() const { return m_time; }
    int attacksFoiled() const { return m_foiled; }
    int returnsToPast() const { return m_returns; }
    bool canReturnToPast() const { return m_rvlpAvailable; }
    float flashWhite() const { return m_flashWhite; }
    float flashGreen() const { return m_flashGreen; }
    float alertPulse() const { return m_alertPulse; }

    int findWarrior(const std::string& key) const;

private:
    void log(LogKind k, const std::string& s) const
    {
        if (m_log)
            m_log(k, s);
    }
    void updateWarriorPipeline(Warrior& w, float dt);
    void updateWarriorLyoko(Warrior& w, int index, float dt);
    void updateMonster(Monster& m, float dt);
    void updateXana(float dt);
    void updateScan(float dt);
    void launchAttack(int sector);
    void endAttack(bool deactivated);
    void spawnMonsters();
    void hitWarrior(Warrior& w, float dmg);
    void hitMonster(Monster& m, float dmg, const Warrior& by);
    void moveAlong(sf::Vector2f& pos, std::vector<sf::Vector2i>& path, sf::Vector2i& goal, const Sector& s,
                   sf::Vector2i target, float speed, float dt, bool flying);
    void assignScanners();
    void materialize(Warrior& w, const char* reason);

    Logger m_log;
    std::array<std::unique_ptr<Sector>, TerritoryCount> m_sectors;
    std::vector<Warrior> m_warriors;
    std::vector<Monster> m_monsters;
    std::vector<Beam> m_beams;
    std::vector<Burst> m_bursts;
    std::array<int, 3> m_scanners{-1, -1, -1};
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
    float m_flashWhite = 0.f;
    float m_flashGreen = 0.f;
    float m_alertPulse = 0.f;
};
