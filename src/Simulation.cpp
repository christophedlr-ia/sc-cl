#include "Simulation.hpp"

#include "Util.hpp"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float TransferTime = 1.2f;
constexpr float ScannerTime = 0.9f;
constexpr float VirtualizationTime = 1.6f;
constexpr float DevirtualizationTime = 1.1f;
constexpr float ScanDuration = 8.f;
constexpr float CodeDuration = 3.f;
constexpr float DangerDuration = 210.f; // secondes avant que XANA ne l'emporte
constexpr float WarriorAggro = 15.f;
constexpr float MonsterAggro = 14.f;

const char* const RealWorldEvents[] = {
    "Le réseau électrique de la ville subit des surtensions inexpliquées.",
    "Les feux de circulation du centre-ville deviennent incontrôlables.",
    "Un essaim de parasites électroniques envahit le réfectoire du collège.",
    "Le chauffage de l'internat s'emballe : la température grimpe en flèche.",
    "Les antennes relais de la ville émettent un signal hypnotique.",
    "Un brouillard chargé d'électricité statique se répand dans le parc.",
    "Les distributeurs automatiques de la gare se mettent à attaquer les passants.",
    "Une usine chimique voisine ne répond plus aux commandes de sécurité.",
};
} // namespace

const char* wstateName(WState s)
{
    switch (s)
    {
        case WState::Terre: return "Terre";
        case WState::Attente: return "En attente";
        case WState::Transfert: return "Transfert";
        case WState::Scanner: return "Scanner";
        case WState::Virtualisation: return "Virtualisation";
        case WState::Lyoko: return "Lyoko";
        case WState::Devirtualisation: return "Dévirtualisation";
    }
    return "?";
}

const MonsterSpec& monsterSpec(MonsterType t)
{
    //                                   nom          pv   dégâts portée cadence vitesse volant
    static const MonsterSpec specs[] = {{"Kankrelat", 20.f, 10.f, 5.f, 1.6f, 3.4f, false},
                                        {"Blok", 40.f, 10.f, 6.f, 1.8f, 2.4f, false},
                                        {"Krabe", 60.f, 20.f, 7.f, 2.2f, 2.0f, false},
                                        {"Frelion", 20.f, 10.f, 6.f, 1.3f, 4.2f, true},
                                        {"Mégatank", 90.f, 40.f, 8.f, 3.6f, 1.5f, false},
                                        {"Tarentule", 70.f, 20.f, 9.f, 1.1f, 2.0f, false}};
    return specs[static_cast<int>(t)];
}

Simulation::Simulation(std::uint32_t worldSeed)
{
    for (int i = 0; i < TerritoryCount; ++i)
        m_sectors[i] = std::make_unique<Sector>(static_cast<Territory>(i), worldSeed * 31u + i * 7919u);

    auto add = [this](const char* name, const char* key, sf::Color c, bool aelita, float dmg, float range, float cd,
                      float speed)
    {
        Warrior w;
        w.name = name;
        w.key = key;
        w.color = c;
        w.isAelita = aelita;
        w.damage = dmg;
        w.range = range;
        w.cooldown = cd;
        w.speed = speed;
        m_warriors.push_back(w);
    };
    add("Aelita", "aelita", {255, 140, 200}, true, 15.f, 6.f, 1.5f, 3.6f);
    add("Ulrich", "ulrich", {240, 210, 90}, false, 20.f, 1.6f, 0.7f, 5.2f);
    add("Yumi", "yumi", {235, 90, 110}, false, 20.f, 6.f, 1.1f, 4.2f);
    add("Odd", "odd", {190, 130, 255}, false, 10.f, 8.f, 0.5f, 4.6f);

    m_nextAttack = util::randf(25.f, 40.f);
}

int Simulation::findWarrior(const std::string& key) const
{
    for (std::size_t i = 0; i < m_warriors.size(); ++i)
        if (m_warriors[i].key == key)
            return static_cast<int>(i);
    return -1;
}

int Simulation::defaultSector() const
{
    return (m_attack.active && m_attack.located) ? m_attack.sector : -1;
}

// ---------------------------------------------------------------------------
// Commandes
// ---------------------------------------------------------------------------

void Simulation::requestTransfer(const std::vector<int>& list, int sector, bool autoVirt)
{
    for (int i : list)
    {
        Warrior& w = m_warriors[i];
        if (w.state != WState::Terre)
        {
            if (w.state == WState::Scanner || w.state == WState::Transfert || w.state == WState::Attente)
            {
                // Déjà en route : on met simplement à jour la destination.
                w.targetSector = sector;
                w.autoVirt = w.autoVirt || autoVirt;
            }
            else
                log(LogKind::Warn, w.name + " n'est pas disponible (" + wstateName(w.state) + ").");
            continue;
        }
        w.targetSector = sector;
        w.autoVirt = autoVirt;
        w.state = WState::Attente;
        w.timer = 0.f;
        m_queue.push_back(i);
    }
    assignScanners();
}

void Simulation::assignScanners()
{
    for (int s = 0; s < 3 && !m_queue.empty(); ++s)
    {
        if (m_scanners[s] >= 0)
            continue;
        const int i = m_queue.front();
        m_queue.pop_front();
        Warrior& w = m_warriors[i];
        m_scanners[s] = i;
        w.scanner = s;
        w.state = WState::Transfert;
        w.timer = 0.f;
        log(LogKind::Info, "Transfert " + w.name + ".");
    }
    for (int i : m_queue)
        if (m_warriors[i].state == WState::Attente && m_warriors[i].timer == 0.f)
        {
            m_warriors[i].timer = 0.001f; // message affiché une seule fois
            log(LogKind::Dim, m_warriors[i].name + " attend qu'un scanner se libère.");
        }
}

void Simulation::virtualizeReady(int sector)
{
    bool any = false;
    for (auto& w : m_warriors)
    {
        if (w.state == WState::Scanner || w.state == WState::Transfert || w.state == WState::Attente)
        {
            w.targetSector = sector;
            w.autoVirt = true;
            if (w.state == WState::Scanner)
                w.timer = ScannerTime; // déclenchement immédiat
            any = true;
        }
    }
    if (!any)
        log(LogKind::Warn, "Aucun Lyokoguerrier dans les scanners. Utilisez d'abord « transfert ».");
}

void Simulation::devirtualize(const std::vector<int>& list)
{
    for (int i : list)
    {
        Warrior& w = m_warriors[i];
        if (w.state == WState::Lyoko)
            materialize(w, "Matérialisation");
        else if (w.state == WState::Scanner || w.state == WState::Transfert || w.state == WState::Attente)
        {
            // Annulation de la procédure : retour direct sur Terre.
            if (w.scanner >= 0)
                m_scanners[w.scanner] = -1;
            w.scanner = -1;
            std::erase(m_queue, i);
            w.state = WState::Terre;
            log(LogKind::Info, "Procédure annulée pour " + w.name + ".");
        }
        else
            log(LogKind::Warn, w.name + " n'est pas sur Lyoko.");
    }
    assignScanners();
}

void Simulation::materialize(Warrior& w, const char* reason)
{
    if (w.isAelita && m_attack.codeEntering)
    {
        m_attack.codeEntering = false;
        log(LogKind::Alert, "Saisie du code interrompue !");
    }
    w.state = WState::Devirtualisation;
    w.timer = 0.f;
    w.inTower = false;
    w.path.clear();
    m_bursts.push_back({w.sector, w.pos, w.color, 0.8f, 0.8f});
    log(LogKind::Info, std::string(reason) + " de " + w.name + ".");
}

void Simulation::startScan()
{
    if (m_scan.running)
    {
        log(LogKind::Warn, "Superscan déjà en cours (" + std::to_string(int(m_scan.progress * 100)) + " %).");
        return;
    }
    m_scan.running = true;
    m_scan.progress = 0.f;
    log(LogKind::Info, "Lancement du superscan sur les quatre territoires...");
}

void Simulation::enterCode()
{
    Warrior& a = m_warriors[findWarrior("aelita")];
    if (!m_attack.active)
    {
        log(LogKind::Warn, "Aucune tour activée : rien à désactiver.");
        return;
    }
    if (a.state != WState::Lyoko)
    {
        log(LogKind::Warn, "Aelita doit être virtualisée sur Lyoko pour saisir le code.");
        return;
    }
    if (!a.inTower)
    {
        log(LogKind::Warn, "Aelita n'est pas encore dans la tour activée.");
        return;
    }
    if (m_attack.codeEntering)
        return;
    m_attack.codeEntering = true;
    m_attack.codeTimer = 0.f;
    log(LogKind::Ok, "Aelita : identification... Code : LYOKO.");
}

void Simulation::returnToPast()
{
    if (m_attack.active)
    {
        log(LogKind::Alert, "Impossible : la tour activée doit d'abord être désactivée.");
        return;
    }
    if (!m_rvlpAvailable)
    {
        log(LogKind::Warn, "Aucune attaque récente à effacer.");
        return;
    }
    m_rvlpAvailable = false;
    ++m_returns;
    m_flashWhite = 1.f;
    for (auto& w : m_warriors)
    {
        if (w.scanner >= 0)
            m_scanners[w.scanner] = -1;
        w.scanner = -1;
        w.state = WState::Terre;
        w.lp = 100.f;
        w.inTower = false;
        w.path.clear();
    }
    m_queue.clear();
    log(LogKind::Ok, "Retour vers le passé !");
    log(LogKind::Dim, "Le temps est revenu en arrière : seuls les Lyokoguerriers se souviennent.");
}

void Simulation::forceAttack(int sector)
{
    if (m_attack.active)
    {
        log(LogKind::Warn, "Une attaque est déjà en cours.");
        return;
    }
    launchAttack(sector);
}

// ---------------------------------------------------------------------------
// Boucle de simulation
// ---------------------------------------------------------------------------

void Simulation::update(float dt)
{
    m_time += dt;
    m_flashWhite = std::max(0.f, m_flashWhite - dt * 0.7f);
    m_flashGreen = std::max(0.f, m_flashGreen - dt * 0.8f);
    m_alertPulse += dt;

    for (auto& w : m_warriors)
        updateWarriorPipeline(w, dt);
    for (std::size_t i = 0; i < m_warriors.size(); ++i)
        if (m_warriors[i].state == WState::Lyoko)
            updateWarriorLyoko(m_warriors[i], static_cast<int>(i), dt);
    for (auto& m : m_monsters)
        if (m.hp > 0.f) // un monstre détruit ce tour-ci ne doit plus agir
            updateMonster(m, dt);

    std::erase_if(m_monsters, [](const Monster& m) { return m.hp <= 0.f; });

    for (auto& b : m_beams)
        b.ttl -= dt;
    std::erase_if(m_beams, [](const Beam& b) { return b.ttl <= 0.f; });
    for (auto& b : m_bursts)
        b.ttl -= dt;
    std::erase_if(m_bursts, [](const Burst& b) { return b.ttl <= 0.f; });

    for (auto& s : m_sectors)
        for (auto& t : s->towers())
            if (t.state == TowerState::Liberee && (t.stateTimer -= dt) <= 0.f)
                t.state = TowerState::Neutre;

    updateScan(dt);
    updateXana(dt);
}

void Simulation::updateWarriorPipeline(Warrior& w, float dt)
{
    w.hitFlash = std::max(0.f, w.hitFlash - dt * 3.f);
    switch (w.state)
    {
        case WState::Transfert:
            if ((w.timer += dt) >= TransferTime)
            {
                w.state = WState::Scanner;
                w.timer = 0.f;
                log(LogKind::Info, "Scanner " + w.name + ".");
            }
            break;
        case WState::Scanner:
            if (w.autoVirt && (w.timer += dt) >= ScannerTime)
            {
                w.state = WState::Virtualisation;
                w.timer = 0.f;
                log(LogKind::Ok, "Virtualisation ! " + w.name + " → " +
                                     territoryName(static_cast<Territory>(w.targetSector)) + ".");
            }
            break;
        case WState::Virtualisation:
            if ((w.timer += dt) >= VirtualizationTime)
            {
                const Sector& s = *m_sectors[w.targetSector];
                w.state = WState::Lyoko;
                w.sector = w.targetSector;
                w.lp = 100.f;
                w.inTower = false;
                w.path.clear();
                w.pathGoal = {-1, -1};
                w.pos = util::center(s.randomWalkableNear(s.arrival(), 0.f, 2.5f));
                m_scanners[w.scanner] = -1;
                w.scanner = -1;
                w.autoVirt = false;
                m_bursts.push_back({w.sector, w.pos, w.color, 1.f, 1.f});
                assignScanners();
            }
            break;
        case WState::Devirtualisation:
            if ((w.timer += dt) >= DevirtualizationTime)
            {
                w.state = WState::Terre;
                w.lp = 100.f;
                w.sector = -1;
                log(LogKind::Dim, w.name + " est de retour dans un scanner, sur Terre.");
            }
            break;
        default: break;
    }
}

void Simulation::moveAlong(sf::Vector2f& pos, std::vector<sf::Vector2i>& path, sf::Vector2i& goal, const Sector& s,
                           sf::Vector2i target, float speed, float dt, bool flying)
{
    float step = speed * dt;
    if (flying)
    {
        const sf::Vector2f t = util::center(target);
        const sf::Vector2f d = t - pos;
        const float len = util::length(d);
        if (len > 0.05f)
            pos += d / len * std::min(step, len);
        return;
    }
    const sf::Vector2i here{static_cast<int>(pos.x), static_cast<int>(pos.y)};
    if (goal != target || path.empty())
    {
        if (here == target)
        {
            path.clear();
            goal = target;
        }
        else
        {
            path = s.path(s.walkable(here) ? here : s.nearestWalkable(here), target);
            goal = target;
        }
    }
    while (step > 0.f && !path.empty())
    {
        const sf::Vector2f next = util::center(path.front());
        const sf::Vector2f d = next - pos;
        const float len = util::length(d);
        if (len <= step)
        {
            pos = next;
            step -= len;
            path.erase(path.begin());
        }
        else
        {
            pos += d / len * step;
            step = 0.f;
        }
    }
    if (path.empty() && here == target)
    {
        const sf::Vector2f d = util::center(target) - pos;
        const float len = util::length(d);
        if (len > 0.02f)
            pos += d / len * std::min(step, len);
    }
}

void Simulation::updateWarriorLyoko(Warrior& w, int index, float dt)
{
    (void)index;
    const Sector& s = *m_sectors[w.sector];
    w.attackTimer = std::max(0.f, w.attackTimer - dt);

    const bool attackHere = m_attack.active && m_attack.located && m_attack.sector == w.sector;
    const sf::Vector2i towerCell = attackHere ? s.towers()[m_attack.tower].cell : sf::Vector2i{-1, -1};

    // Monstre le plus proche.
    Monster* target = nullptr;
    float best = 1e9f;
    for (auto& m : m_monsters)
    {
        if (m.sector != w.sector || m.hp <= 0.f)
            continue;
        const float d = util::dist(m.pos, w.pos);
        if (d < best)
        {
            best = d;
            target = &m;
        }
    }

    auto fire = [&](Monster& m)
    {
        if (w.attackTimer > 0.f)
            return;
        w.attackTimer = w.cooldown;
        const bool melee = w.range < 2.f;
        m_beams.push_back({w.sector, w.pos, m.pos, util::mix(w.color, sf::Color::White, 0.4f), melee ? 0.12f : 0.25f,
                           melee ? 0.12f : 0.25f});
        if (util::chance(melee ? 0.9f : 0.75f))
            hitMonster(m, w.damage, w);
    };
    auto cellOf = [](sf::Vector2f p) { return sf::Vector2i{static_cast<int>(p.x), static_cast<int>(p.y)}; };

    if (w.isAelita)
    {
        if (w.inTower)
            return;
        if (target && best <= w.range)
            fire(*target);
        if (attackHere)
        {
            // Aelita avance vers la tour tant qu'aucun monstre ne la menace de près.
            if (!target || best > 5.f || util::dist(util::center(towerCell), w.pos) < 4.f)
                moveAlong(w.pos, w.path, w.pathGoal, s, towerCell, w.speed, dt, false);
            if (util::dist(util::center(towerCell), w.pos) < 0.6f)
            {
                w.inTower = true;
                w.path.clear();
                log(LogKind::Ok, "Aelita est entrée dans la tour. Prête pour le code Lyoko.");
            }
        }
        return;
    }

    if (target && best <= WarriorAggro)
    {
        if (best > w.range * 0.9f)
            moveAlong(w.pos, w.path, w.pathGoal, s, s.nearestWalkable(cellOf(target->pos)), w.speed, dt, false);
        else
            fire(*target);
        return;
    }
    if (attackHere)
    {
        // Escorte : se placer autour de la tour, ou à côté d'Aelita si elle est en route.
        const Warrior& a = m_warriors[findWarrior("aelita")];
        sf::Vector2i dest = towerCell;
        if (a.state == WState::Lyoko && a.sector == w.sector && !a.inTower)
            dest = cellOf(a.pos);
        if (util::dist(util::center(dest), w.pos) > 2.5f)
            moveAlong(w.pos, w.path, w.pathGoal, s, s.nearestWalkable(dest), w.speed, dt, false);
    }
}

void Simulation::updateMonster(Monster& m, float dt)
{
    const MonsterSpec& spec = monsterSpec(m.type);
    const Sector& s = *m_sectors[m.sector];
    m.phase += dt;
    m.hitFlash = std::max(0.f, m.hitFlash - dt * 3.f);
    m.attackTimer = std::max(0.f, m.attackTimer - dt);

    // Cible : Aelita en priorité (c'est elle que XANA veut), sinon le plus proche.
    Warrior* target = nullptr;
    float best = 1e9f;
    for (auto& w : m_warriors)
    {
        if (w.state != WState::Lyoko || w.sector != m.sector || w.inTower)
            continue;
        float d = util::dist(w.pos, m.pos);
        const float score = w.isAelita ? d * 0.6f : d;
        if (d <= MonsterAggro && score < best)
        {
            best = score;
            target = &w;
        }
    }

    if (target)
    {
        const float d = util::dist(target->pos, m.pos);
        if (d > spec.range * 0.85f)
        {
            const sf::Vector2i tc{static_cast<int>(target->pos.x), static_cast<int>(target->pos.y)};
            moveAlong(m.pos, m.path, m.pathGoal, s, spec.flying ? tc : s.nearestWalkable(tc), spec.speed, dt,
                      spec.flying);
        }
        else if (m.attackTimer <= 0.f)
        {
            m.attackTimer = spec.cooldown * util::randf(0.85f, 1.2f);
            m_beams.push_back({m.sector, m.pos, target->pos, {255, 60, 60}, 0.3f, 0.3f});
            if (util::chance(0.55f))
                hitWarrior(*target, spec.damage);
        }
        return;
    }

    // Patrouille autour de la tour gardée.
    if ((m.wanderTimer -= dt) <= 0.f)
    {
        m.wanderTimer = util::randf(2.f, 4.5f);
        m.pathGoal = {-1, -1};
        m.path.clear();
        m.home = s.randomWalkableNear(m.home, 0.f, 4.f);
    }
    moveAlong(m.pos, m.path, m.pathGoal, s, m.home, spec.speed * 0.4f, dt, spec.flying);
}

void Simulation::hitWarrior(Warrior& w, float dmg)
{
    w.lp = std::max(0.f, w.lp - dmg);
    w.hitFlash = 1.f;
    if (w.lp <= 0.f)
    {
        log(LogKind::Alert, w.name + " a perdu tous ses points de vie !");
        materialize(w, "Dévirtualisation");
    }
}

void Simulation::hitMonster(Monster& m, float dmg, const Warrior& by)
{
    m.hp -= dmg;
    m.hitFlash = 1.f;
    if (m.hp <= 0.f)
    {
        m_bursts.push_back({m.sector, m.pos, {255, 120, 60}, 0.7f, 0.7f});
        log(LogKind::Dim, by.name + " a détruit un " + monsterSpec(m.type).name + ".");
    }
}

void Simulation::updateScan(float dt)
{
    if (!m_scan.running)
        return;
    const float before = m_scan.progress;
    m_scan.progress = std::min(1.f, m_scan.progress + dt / ScanDuration);
    if (m_attack.active && !m_attack.located)
    {
        const float end = (m_attack.sector + 1) / 4.f;
        const float start = m_attack.sector / 4.f;
        if (before < end && m_scan.progress >= end && before >= start - 0.001f)
        {
            m_attack.located = true;
            log(LogKind::Alert, "Tour activée localisée ! Territoire : " +
                                    std::string(territoryName(static_cast<Territory>(m_attack.sector))) +
                                    ", tour n°" + std::to_string(m_attack.tower + 1) + ".");
        }
    }
    if (m_scan.progress >= 1.f)
    {
        m_scan.running = false;
        if (!(m_attack.active && m_attack.located))
            log(LogKind::Ok, "Superscan terminé : aucune tour activée détectée.");
        else
            log(LogKind::Info, "Superscan terminé.");
    }
}

void Simulation::launchAttack(int sector)
{
    Sector& s = *m_sectors[sector];
    // Nettoyage des restes de l'attaque précédente (sinon le retrait différé
    // effacerait aussi les défenseurs de la nouvelle vague).
    m_retreatTimer = -1.f;
    m_monsters.clear();
    m_attack = {};
    m_attack.active = true;
    m_attack.sector = sector;
    m_attack.tower = util::randi(0, static_cast<int>(s.towers().size()) - 1);
    m_attack.realWorld = RealWorldEvents[util::randi(0, std::size(RealWorldEvents) - 1)];
    s.towers()[m_attack.tower].state = TowerState::Xana;
    m_rvlpAvailable = false;
    ++m_attackCount;
    m_alertPulse = 0.f;
    log(LogKind::Xana, "ALERTE : activité anormale détectée sur Lyoko !");
    log(LogKind::Xana, "Monde réel : " + m_attack.realWorld);
    log(LogKind::Dim, "Conseil : lancez un « superscan » pour localiser la tour.");
    spawnMonsters();
}

void Simulation::spawnMonsters()
{
    const Sector& s = *m_sectors[m_attack.sector];
    const sf::Vector2i tower = s.towers()[m_attack.tower].cell;
    static const MonsterType pools[TerritoryCount][3] = {
        {MonsterType::Kankrelat, MonsterType::Frelion, MonsterType::Blok},
        {MonsterType::Blok, MonsterType::Krabe, MonsterType::Frelion},
        {MonsterType::Krabe, MonsterType::Kankrelat, MonsterType::Megatank},
        {MonsterType::Blok, MonsterType::Megatank, MonsterType::Tarentule}};
    const int count = 3 + std::min(m_attackCount - 1, 4) + util::randi(0, 2);
    for (int i = 0; i < count; ++i)
    {
        Monster m;
        m.id = m_nextMonsterId++;
        m.type = pools[m_attack.sector][util::randi(0, 2)];
        m.sector = m_attack.sector;
        m.home = s.randomWalkableNear(tower, 2.f, 9.f);
        m.pos = util::center(m.home);
        m.hp = monsterSpec(m.type).hp;
        m.phase = util::randf(0.f, 6.f);
        m_monsters.push_back(m);
    }
}

void Simulation::endAttack(bool deactivated)
{
    Sector& s = *m_sectors[m_attack.sector];
    Tower& t = s.towers()[m_attack.tower];
    if (deactivated)
    {
        t.state = TowerState::Liberee;
        t.stateTimer = 6.f;
        ++m_foiled;
        m_rvlpAvailable = true;
        m_flashGreen = 1.f;
        m_retreatTimer = 2.f;
        log(LogKind::Ok, "Tour désactivée. L'attaque de XANA est neutralisée.");
        log(LogKind::Dim, "Tapez « rvlp » pour lancer un retour vers le passé.");
        for (auto& w : m_warriors)
            if (w.isAelita && w.inTower)
            {
                w.inTower = false;
                w.pos = util::center(s.randomWalkableNear(t.cell, 1.f, 2.f));
            }
    }
    else
    {
        t.state = TowerState::Neutre;
        m_monsters.clear();
    }
    m_attack.active = false;
    m_attack.codeEntering = false;
    m_nextAttack = util::randf(70.f, 130.f);
}

void Simulation::updateXana(float dt)
{
    if (m_retreatTimer >= 0.f && (m_retreatTimer -= dt) < 0.f)
    {
        for (const auto& m : m_monsters)
            m_bursts.push_back({m.sector, m.pos, {255, 80, 80}, 0.6f, 0.6f});
        if (!m_monsters.empty())
            log(LogKind::Dim, "Les monstres de XANA se désagrègent.");
        m_monsters.clear();
    }

    if (!m_attack.active)
    {
        if ((m_nextAttack -= dt) <= 0.f)
            launchAttack(util::randi(0, TerritoryCount - 1));
        return;
    }

    m_attack.elapsed += dt;
    if (m_attack.codeEntering)
    {
        if ((m_attack.codeTimer += dt) >= CodeDuration)
            endAttack(true);
        return; // l'attaque est figée pendant la saisie du code
    }

    const float before = m_attack.danger;
    m_attack.danger = std::min(100.f, m_attack.danger + dt * 100.f / DangerDuration);
    for (int step : {25, 50, 75})
        if (before < step && m_attack.danger >= step)
            log(LogKind::Xana, "L'attaque s'aggrave dans le monde réel : " + std::to_string(step) + " %.");

    // Renforts réguliers tant que l'attaque dure.
    if (static_cast<int>(m_attack.elapsed / 40.f) != static_cast<int>((m_attack.elapsed - dt) / 40.f))
    {
        const auto alive = std::count_if(m_monsters.begin(), m_monsters.end(),
                                         [this](const Monster& m) { return m.sector == m_attack.sector; });
        if (alive < 10)
        {
            log(LogKind::Xana, "XANA envoie des renforts !");
            spawnMonsters();
        }
    }

    if (m_attack.danger >= 100.f)
    {
        log(LogKind::Alert, "XANA a pris le dessus dans le monde réel...");
        log(LogKind::Alert, "Retour vers le passé d'urgence déclenché par le SuperCalculateur !");
        for (auto& w : m_warriors)
        {
            if (w.scanner >= 0)
                m_scanners[w.scanner] = -1;
            w.scanner = -1;
            w.state = WState::Terre;
            w.lp = 100.f;
            w.inTower = false;
        }
        m_queue.clear();
        endAttack(false);
        ++m_returns;
        m_flashWhite = 1.f;
    }
}
