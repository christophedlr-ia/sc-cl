#include "Simulation.hpp"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float WarriorAggro = 15.f;
constexpr float MonsterAggro = 14.f;
constexpr float EscortRadius = 7.f;
constexpr float DefendRadius = 8.f;

const std::vector<std::string> RealWorldEvents = {
    "Le réseau électrique de la ville subit des surtensions inexpliquées.",
    "Les feux de circulation du centre-ville deviennent incontrôlables.",
    "Un essaim de parasites électroniques envahit le réfectoire du collège.",
    "Le chauffage de l'internat s'emballe : la température grimpe en flèche.",
    "Les antennes relais de la ville émettent un signal hypnotique.",
    "Un brouillard chargé d'électricité statique se répand dans le parc.",
    "Les distributeurs automatiques de la gare se mettent à attaquer les passants.",
    "Une usine chimique voisine ne répond plus aux commandes de sécurité.",
};

bool isFighter(const Warrior& w)
{
    return !w.isAelita;
}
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

const char* orderName(OrderType t)
{
    switch (t)
    {
        case OrderType::Auto: return "Autonome";
        case OrderType::Move: return "Déplacement";
        case OrderType::Tower: return "Vers la tour";
        case OrderType::Attack: return "Attaque";
        case OrderType::Escort: return "Escorte";
        case OrderType::Defend: return "Défense";
        case OrderType::Retreat: return "Repli";
        case OrderType::Board: return "Embarquement";
    }
    return "?";
}

const char* abilityName(Ability a)
{
    switch (a)
    {
        case Ability::Supersprint: return "Supersprint";
        case Ability::Telekinesie: return "Télékinésie";
        case Ability::Bouclier: return "Bouclier";
        case Ability::Ailes: return "Ailes";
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

Simulation::Simulation(std::uint32_t worldSeed) : m_rng(worldSeed), m_xanaRng(worldSeed * 2654435761u + 0x58414eu)
{
    for (int i = 0; i < TerritoryCount; ++i)
        m_sectors[i] = std::make_unique<Sector>(static_cast<Territory>(i), worldSeed * 31u + i * 7919u);

    auto add = [this](Hero hero, const char* name, const char* key, Rgb c, float dmg, float range, float cd,
                      float speed, Ability ab, float abCd, float abDur)
    {
        Warrior w;
        w.hero = hero;
        w.name = name;
        w.key = key;
        w.color = c;
        w.isAelita = hero == Hero::Aelita;
        w.damage = dmg;
        w.range = range;
        w.cooldown = cd;
        w.speed = speed;
        w.ability = ab;
        w.abilityCooldownMax = abCd;
        w.abilityDuration = abDur;
        m_warriors.push_back(w);
    };
    // L'ordre des index est utilisé partout : 0 Aelita, 1 Ulrich, 2 Yumi, 3 Odd.
    add(Hero::Aelita, "Aelita", "aelita", {255, 140, 200}, 15.f, 6.f, 1.5f, 3.6f, Ability::Ailes, 20.f, 6.f);
    add(Hero::Ulrich, "Ulrich", "ulrich", {240, 210, 90}, 20.f, 1.6f, 0.7f, 5.2f, Ability::Supersprint, 14.f, 4.f);
    add(Hero::Yumi, "Yumi", "yumi", {235, 90, 110}, 20.f, 6.f, 1.1f, 4.2f, Ability::Telekinesie, 16.f, 0.5f);
    add(Hero::Odd, "Odd", "odd", {190, 130, 255}, 10.f, 8.f, 0.5f, 4.6f, Ability::Bouclier, 16.f, 5.f);

    for (int v = 0; v < VehicleCount; ++v)
        m_vehicles[v].type = static_cast<VehicleType>(v);
    m_nextAttack = m_rng.uniform(25.f, 40.f);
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

const Monster* Simulation::monster(int id) const
{
    for (const auto& m : m_monsters)
        if (m.id == id && m.hp > 0.f)
            return &m;
    return nullptr;
}

Monster* Simulation::monsterById(int id)
{
    return const_cast<Monster*>(static_cast<const Simulation*>(this)->monster(id));
}

int Simulation::nearestMonster(int index) const
{
    const Warrior& w = m_warriors[index];
    int best = -1;
    float bestD = 1e9f;
    for (const auto& m : m_monsters)
        if (m.sector == w.sector && m.hp > 0.f)
        {
            const float d = util::dist(m.pos, w.pos);
            if (d < bestD)
            {
                bestD = d;
                best = m.id;
            }
        }
    return best;
}

// ---------------------------------------------------------------------------
// Dialogues
// ---------------------------------------------------------------------------

void Simulation::say(int index, VoiceEvent ev, bool important, const std::string& other, const std::string& target)
{
    if (!m_speak || index < 0)
        return;
    if (!important && (!m_chatter || m_voiceCd[index] > 0.f))
        return;
    std::string line = voiceLine(m_warriors[index].hero, ev, m_rng);
    if (line.empty())
        return;
    line = util::replace(util::replace(line, "{nom}", other), "{cible}", target);
    Warrior& w = m_warriors[index];
    w.bubble = line;
    w.bubbleTime = 3.5f;
    m_voiceCd[index] = 5.f;
    m_speak(index, line);
}

int Simulation::pickWarner(int ordered) const
{
    // Yumi ou Ulrich rappellent presque toujours le danger ; Odd s'en charge parfois.
    std::vector<int> candidates;
    for (int i : {2, 1})
        if (i != ordered)
            candidates.push_back(i);
    std::stable_sort(candidates.begin(), candidates.end(), [this](int a, int b)
                     { return (m_warriors[a].state == WState::Lyoko) > (m_warriors[b].state == WState::Lyoko); });
    if (ordered != 3 && const_cast<Rng&>(m_rng).chance(0.2f))
        return 3;
    return candidates.empty() ? -1 : candidates.front();
}

float Simulation::threatAt(int sector, Vec2f p, float radius) const
{
    // Dégâts par seconde attendus des monstres proches (précision ~55 %).
    float dps = 0.f;
    for (const auto& m : m_monsters)
        if (m.sector == sector && m.hp > 0.f && util::dist(m.pos, p) <= radius)
        {
            const MonsterSpec& s = monsterSpec(m.type);
            dps += s.damage / s.cooldown * 0.55f;
        }
    return dps;
}

bool Simulation::fighterNear(int sector, Vec2f p, float radius, int except) const
{
    for (std::size_t i = 0; i < m_warriors.size(); ++i)
    {
        const Warrior& f = m_warriors[i];
        if (static_cast<int>(i) == except || !isFighter(f) || f.state != WState::Lyoko || f.sector != sector)
            continue;
        if (f.order.type == OrderType::Retreat)
            continue;
        if (util::dist(f.pos, p) <= radius ||
            (f.order.type == OrderType::Escort && f.order.ally == 0))
            return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Ordres tactiques
// ---------------------------------------------------------------------------

OrderResult Simulation::order(int index, const Order& o)
{
    if (index < 0 || index >= static_cast<int>(m_warriors.size()))
        return OrderResult::Refused;
    Warrior& w = m_warriors[index];
    if (w.state != WState::Lyoko)
    {
        log(LogKind::Warn, w.name + " n'est pas sur Lyoko : ordre impossible.");
        return OrderResult::Refused;
    }
    if (w.inTower && m_attack.codeEntering)
    {
        log(LogKind::Warn, "Aelita est en train de saisir le code, impossible de l'interrompre.");
        return OrderResult::Refused;
    }
    if (w.falling)
    {
        log(LogKind::Warn, w.name + " est en pleine chute !");
        return OrderResult::Refused;
    }
    // Un passager ne pilote pas : seuls « auto » et « attaque » (tir depuis sa place) ont un sens.
    if (w.vehicle >= 0 && !isPilot(index) && o.type != OrderType::Auto && o.type != OrderType::Attack)
    {
        say(index, VoiceEvent::NotPilot, true);
        return OrderResult::Refused;
    }

    const Sector& s = *m_sectors[w.sector];
    // Pilote d'un véhicule volant : il peut viser une case au-dessus du vide.
    const Vehicle* flyer = w.vehicle >= 0 && m_vehicles[w.vehicle].spec().flying ? &m_vehicles[w.vehicle] : nullptr;
    auto reachableCell = [&](Vec2i c)
    {
        if (flyer)
            return s.terrain().flyable(c, flyer->spec().maxAltitude) &&
                   (c == util::cellOf(w.pos) ||
                    !s.terrain().flightPath(util::cellOf(w.pos), c, flyer->spec().maxAltitude).empty());
        return s.walkable(c);
    };
    Order next = o;
    Vec2f dest = w.pos;
    VoiceEvent ack = VoiceEvent::AckAuto;
    std::string other, target;

    switch (o.type)
    {
        case OrderType::Auto: break;
        case OrderType::Move:
            if (!s.inside(o.cell))
            {
                log(LogKind::Warn, "Coordonnées hors du territoire (0-" + std::to_string(Sector::W - 1) + ", 0-" +
                                       std::to_string(Sector::H - 1) + ").");
                return OrderResult::Refused;
            }
            if (!reachableCell(o.cell))
            {
                say(index, VoiceEvent::Unreachable, true);
                return OrderResult::Refused;
            }
            if (util::cellOf(w.pos) == o.cell)
            {
                say(index, VoiceEvent::AlreadyThere, true);
                next = {OrderType::Defend, o.cell};
                w.order = next;
                return OrderResult::Accepted;
            }
            dest = util::center(o.cell);
            ack = VoiceEvent::AckMove;
            break;
        case OrderType::Tower:
            if (o.tower < 0 || o.tower >= static_cast<int>(s.towers().size()))
            {
                log(LogKind::Warn, "Tour n°" + std::to_string(o.tower + 1) + " inexistante sur ce territoire.");
                return OrderResult::Refused;
            }
            dest = util::center(s.towers()[o.tower].cell);
            ack = VoiceEvent::AckTower;
            break;
        case OrderType::Attack:
        {
            const Monster* m = monster(o.monster);
            if (!m)
            {
                log(LogKind::Warn, "Monstre #" + std::to_string(o.monster) + " introuvable.");
                return OrderResult::Refused;
            }
            if (m->sector != w.sector)
            {
                say(index, VoiceEvent::WrongSector, true);
                return OrderResult::Refused;
            }
            dest = m->pos;
            target = monsterSpec(m->type).name;
            ack = w.isAelita ? VoiceEvent::AelitaAttack : VoiceEvent::AckAttack;
            break;
        }
        case OrderType::Escort:
        {
            if (o.ally < 0 || o.ally >= static_cast<int>(m_warriors.size()) || o.ally == index)
            {
                log(LogKind::Warn, "Escorte impossible : coéquipier invalide.");
                return OrderResult::Refused;
            }
            const Warrior& a = m_warriors[o.ally];
            if (a.state != WState::Lyoko)
            {
                log(LogKind::Warn, a.name + " n'est pas sur Lyoko.");
                return OrderResult::Refused;
            }
            if (a.sector != w.sector)
            {
                say(index, VoiceEvent::WrongSector, true);
                return OrderResult::Refused;
            }
            dest = a.pos;
            other = a.name;
            ack = VoiceEvent::AckEscort;
            break;
        }
        case OrderType::Defend:
            if (o.tower >= 0)
            {
                if (o.tower >= static_cast<int>(s.towers().size()))
                {
                    log(LogKind::Warn, "Tour n°" + std::to_string(o.tower + 1) + " inexistante sur ce territoire.");
                    return OrderResult::Refused;
                }
                next.cell = s.towers()[o.tower].cell;
            }
            else if (o.cell.x < 0)
                next.cell = util::cellOf(w.pos);
            if (!reachableCell(next.cell))
            {
                say(index, VoiceEvent::Unreachable, true);
                return OrderResult::Refused;
            }
            dest = util::center(next.cell);
            ack = VoiceEvent::AckDefend;
            break;
        case OrderType::Retreat:
            dest = util::center(s.arrival());
            ack = VoiceEvent::AckRetreat;
            break;
        case OrderType::Board:
        {
            if (o.vehicle < 0 || o.vehicle >= VehicleCount)
            {
                log(LogKind::Warn, "Véhicule inconnu.");
                return OrderResult::Refused;
            }
            const Vehicle& v = m_vehicles[o.vehicle];
            const std::string vname = v.spec().name;
            if (w.vehicle == o.vehicle)
            {
                say(index, VoiceEvent::AlreadyThere, true);
                return OrderResult::Refused;
            }
            if (w.vehicle >= 0)
            {
                log(LogKind::Warn, w.name + " est déjà à bord du " + m_vehicles[w.vehicle].spec().name +
                                       " : faites-le d'abord débarquer.");
                return OrderResult::Refused;
            }
            if (v.state != VehicleState::Actif)
            {
                log(LogKind::Warn, vname + (v.present() ? " n'est pas encore prêt." : " n'est pas virtualisé."));
                return OrderResult::Refused;
            }
            if (v.sector != w.sector)
            {
                say(index, VoiceEvent::WrongSector, true);
                return OrderResult::Refused;
            }
            if (!v.hasFreeSeat())
            {
                say(index, VoiceEvent::VehicleFull, true);
                return OrderResult::Refused;
            }
            if (!boardingNode(index, o.vehicle))
            {
                say(index, VoiceEvent::VehicleUnreachable, true, {}, vname);
                log(LogKind::Warn, w.name + " ne peut pas atteindre le " + vname + ".");
                return OrderResult::Refused;
            }
            dest = v.pos;
            ack = VoiceEvent::AckMove;
            break;
        }
    }

    // --- Évaluation du danger de l'ordre ---
    bool risky = false;
    VoiceEvent warn = VoiceEvent::WarnRisky;
    const float threat = threatAt(w.sector, dest, 7.f);
    if (w.isAelita && o.type == OrderType::Attack)
    {
        risky = true;
        warn = VoiceEvent::WarnAelitaAttack;
    }
    else if (w.isAelita && threat > 0.f && o.type != OrderType::Retreat && o.type != OrderType::Auto &&
             !fighterNear(w.sector, dest, 8.f, index))
        risky = true;
    else if (!w.isAelita && o.type != OrderType::Retreat && o.type != OrderType::Auto && threat * 6.f >= w.lp)
        risky = true;

    bool abandon = false;
    if (!w.isAelita && o.type == OrderType::Retreat)
    {
        const Warrior& a = m_warriors[0];
        if (a.state == WState::Lyoko && a.sector == w.sector && !a.inTower && threatAt(a.sector, a.pos, 9.f) > 0.f &&
            !fighterNear(a.sector, a.pos, 8.f, index))
            abandon = true;
    }

    if (w.inTower)
    {
        // Aelita ne reste dans la tour que si l'ordre la garde exactement là.
        const Vec2i here = s.towers()[m_attack.tower].cell;
        const bool stays = o.type == OrderType::Auto || (o.type == OrderType::Tower && o.tower == m_attack.tower) ||
                           (o.type == OrderType::Defend && next.cell == here);
        if (!stays)
            w.inTower = false; // elle ressort de la tour pour obéir
    }

    w.order = next;
    w.path.clear();
    w.pathGoal = {-1, -1};
    w.engaged = -1;
    say(index, ack, true, other, target);
    if (o.type == OrderType::Move || o.type == OrderType::Tower || o.type == OrderType::Retreat)
        askVehicle(index, util::dist(w.pos, dest));

    if (risky || abandon)
    {
        const int warner = pickWarner(index);
        const VoiceEvent ev = abandon ? VoiceEvent::WarnAbandon : warn;
        if (warner >= 0 && warner != index)
        {
            say(warner, ev, true, w.name);
            if (risky && !w.isAelita && m_rng.chance(0.5f))
            {
                m_voiceCd[index] = 0.f;
                say(index, VoiceEvent::RiskySelf, true);
            }
        }
        else
            say(index, VoiceEvent::RiskySelf, true);
        log(LogKind::Warn, abandon ? "Attention : Aelita reste exposée sans protection."
                                   : "Ordre risqué pour " + w.name + ".");
        return OrderResult::AcceptedRisky;
    }
    return OrderResult::Accepted;
}

bool Simulation::useAbility(int index)
{
    Warrior& w = m_warriors[index];
    if (w.state != WState::Lyoko)
    {
        log(LogKind::Warn, w.name + " n'est pas sur Lyoko.");
        return false;
    }
    if (w.inTower)
    {
        log(LogKind::Warn, "Aelita est dans la tour.");
        return false;
    }
    if (w.vehicle >= 0 && w.ability != Ability::Bouclier)
    {
        say(index, VoiceEvent::AbilityBlocked, true);
        log(LogKind::Warn, std::string(abilityName(w.ability)) + " indisponible à bord d'un véhicule.");
        return false;
    }
    if (w.abilityCd > 0.f)
    {
        say(index, VoiceEvent::AbilityNotReady, true);
        log(LogKind::Dim, std::string(abilityName(w.ability)) + " disponible dans " +
                              std::to_string(static_cast<int>(std::ceil(w.abilityCd))) + " s.");
        return false;
    }
    w.abilityCd = w.abilityCooldownMax;
    w.abilityTime = w.abilityDuration;
    m_bursts.push_back({w.sector, w.pos, w.color, 0.6f, 0.6f});
    log(LogKind::Info, w.name + " : " + abilityName(w.ability) + " !");
    say(index, VoiceEvent::Ability, true);

    if (w.ability == Ability::Telekinesie)
    {
        const Sector& s = *m_sectors[w.sector];
        for (auto& m : m_monsters)
        {
            if (m.sector != w.sector || m.hp <= 0.f)
                continue;
            const float d = util::dist(m.pos, w.pos);
            if (d > 7.f)
                continue;
            // Repousse le monstre à l'opposé, sur une case valide, puis l'étourdit.
            const Vec2f dir = d > 0.01f ? (m.pos - w.pos) / d : Vec2f{1.f, 0.f};
            for (float push = 5.f; push >= 0.f; push -= 1.f)
            {
                const Vec2f np = m.pos + dir * push;
                if (monsterSpec(m.type).flying ? s.inside(util::cellOf(np)) : s.walkable(util::cellOf(np)))
                {
                    m.pos = np;
                    break;
                }
            }
            m.path.clear();
            m.pathGoal = {-1, -1};
            m.stun = 3.f;
            m_beams.push_back({w.sector, w.pos, m.pos, w.color, 0.3f, 0.3f});
            hitMonster(m, 10.f, index);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Commandes du pupitre
// ---------------------------------------------------------------------------

void Simulation::requestTransfer(const std::vector<int>& list, int sector, bool autoVirt)
{
    if (!m_energy.enabled(PowerSystem::Scanners))
    {
        log(LogKind::Warn, "Scanners hors tension : transfert impossible. Tapez « energie activer scanners ».");
        return;
    }
    for (int i : list)
    {
        Warrior& w = m_warriors[i];
        if (w.state != WState::Terre)
        {
            if (w.state == WState::Scanner || w.state == WState::Transfert || w.state == WState::Attente)
            {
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
    if (m_queue.empty())
        m_memoryWait = -1;
    for (int s = 0; s < 3 && !m_queue.empty(); ++s)
    {
        if (m_scanners[s] >= 0)
            continue;
        const int i = m_queue.front();
        Warrior& w = m_warriors[i];
        // Une procédure occupe la mémoire du scanner et du profil du Lyokoguerrier. Faute de place,
        // la file attend (nouvelle tentative à chaque pas) ; l'alerte n'est donnée qu'une fois.
        computeDemands();
        const float need = m_resources.params().memProcedure;
        if (!m_resources.fits(need))
        {
            if (m_memoryWait != i)
            {
                m_memoryWait = i;
                reserveMemory(need, "le transfert " + ofName(w.name));
            }
            w.timer = std::max(w.timer, 0.001f); // pas de « attend qu'un scanner se libère »
            break;
        }
        if (m_memoryWait == i)
            m_memoryWait = -1;
        m_queue.pop_front();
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
        if (w.state == WState::Scanner || w.state == WState::Transfert || w.state == WState::Attente)
        {
            w.targetSector = sector;
            w.autoVirt = true;
            if (w.state == WState::Scanner)
                w.timer = ScannerTime; // déclenchement immédiat
            any = true;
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
            materialize(i, "Matérialisation");
        else if (w.state == WState::Scanner || w.state == WState::Transfert || w.state == WState::Attente)
        {
            if (w.scanner >= 0)
                m_scanners[w.scanner] = -1;
            w.scanner = -1;
            std::erase(m_queue, i);
            if (m_memoryWait == i)
                m_memoryWait = -1;
            w.state = WState::Terre;
            log(LogKind::Info, "Procédure annulée pour " + w.name + ".");
        }
        else
            log(LogKind::Warn, w.name + " n'est pas sur Lyoko.");
    }
    assignScanners();
}

void Simulation::materialize(int index, const char* reason)
{
    releaseSeat(index); // la place se libère (le passager reprend les commandes)
    Warrior& w = m_warriors[index];
    w.falling = false;
    if (w.isAelita && m_attack.codeEntering)
    {
        m_attack.codeEntering = false;
        log(LogKind::Alert, "Saisie du code interrompue !");
    }
    w.state = WState::Devirtualisation;
    w.timer = 0.f;
    w.inTower = false;
    w.path.clear();
    w.order = {};
    w.engaged = -1;
    w.abilityTime = 0.f;
    m_bursts.push_back({w.sector, w.pos, w.color, 0.8f, 0.8f});
    log(LogKind::Info, std::string(reason) + " de " + w.name + ".");
    // Les escortes de ce Lyokoguerrier redeviennent autonomes.
    for (auto& other : m_warriors)
        if (other.order.type == OrderType::Escort && other.order.ally == index)
            other.order = {};
}

bool Simulation::startScan()
{
    if (m_scan.running)
    {
        log(LogKind::Warn, "Superscan déjà en cours (" + std::to_string(int(m_scan.progress * 100)) + " %).");
        return false;
    }
    if (!m_energy.enabled(PowerSystem::Superscan))
    {
        log(LogKind::Warn, "Superscan hors tension. Tapez « energie activer superscan ».");
        return false;
    }
    const ResourceParams& rp = m_resources.params();
    if (!reserveMemory(rp.memSuperscanActive - rp.memSuperscanStandby, "lancer le superscan"))
        return false;
    if (!payEnergy(PowerSystem::Superscan, m_energy.params().costSuperscan, "lancer le superscan"))
        return false;
    m_scan.running = true;
    m_scan.progress = 0.f;
    log(LogKind::Info, "Lancement du superscan sur les quatre territoires...");
    return true;
}

bool Simulation::enterCode()
{
    Warrior& a = m_warriors[0];
    if (!m_attack.active)
    {
        log(LogKind::Warn, "Aucune tour activée : rien à désactiver.");
        return false;
    }
    if (a.state != WState::Lyoko)
    {
        log(LogKind::Warn, "Aelita doit être virtualisée sur Lyoko pour saisir le code.");
        return false;
    }
    if (!a.inTower)
    {
        log(LogKind::Warn, "Aelita n'est pas encore dans la tour activée.");
        return false;
    }
    if (m_attack.codeEntering)
        return false;
    m_attack.codeEntering = true;
    m_attack.codeTimer = 0.f;
    log(LogKind::Ok, "Aelita : identification... Code : LYOKO.");
    return true;
}

bool Simulation::returnToPast()
{
    if (m_attack.active)
    {
        log(LogKind::Alert, "Impossible : la tour activée doit d'abord être désactivée.");
        return false;
    }
    if (!m_rvlpAvailable)
    {
        log(LogKind::Warn, "Aucune attaque récente à effacer.");
        return false;
    }
    // Le calcul du retour occupe un pic de mémoire, rendu dès la fin de l'opération (instantanée).
    if (!reserveMemory(m_resources.params().memReturnToPast, "le retour vers le passé"))
        return false;
    // L'énergie est dépensée dans le monde réel : le retour vers le passé ne la rend pas.
    if (!payEnergy(PowerSystem::Rvlp, m_energy.params().costReturnToPast, "le retour vers le passé"))
        return false;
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
        w.order = {};
        w.abilityTime = 0.f;
    }
    m_queue.clear();
    m_memoryWait = -1;
    m_monsters.clear();
    resetVehicles();
    log(LogKind::Ok, "Retour vers le passé !");
    log(LogKind::Dim, "Le temps est revenu en arrière : seuls les Lyokoguerriers se souviennent.");
    return true;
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

void Simulation::debugPlace(int index, int sector, Vec2i cell)
{
    releaseSeat(index);
    Warrior& w = m_warriors[index];
    w.falling = false;
    if (w.scanner >= 0)
        m_scanners[w.scanner] = -1;
    w.scanner = -1;
    w.state = WState::Lyoko;
    w.sector = sector;
    w.pos = util::center(cell);
    w.alt = m_sectors[sector]->altitude(cell);
    w.lp = 100.f;
    w.order = {};
    w.path.clear();
    w.pathGoal = {-1, -1};
    w.inTower = false;
}

int Simulation::debugSpawn(MonsterType type, int sector, Vec2i cell)
{
    Monster m;
    m.id = m_nextMonsterId++;
    m.type = type;
    m.sector = sector;
    m.home = cell;
    m.pos = util::center(cell);
    m.alt = m_sectors[sector]->altitude(cell);
    m.hp = monsterSpec(type).hp;
    m_monsters.push_back(m);
    return m.id;
}

// ---------------------------------------------------------------------------
// Boucle de simulation
// ---------------------------------------------------------------------------

void Simulation::update(float dt)
{
    m_time += dt;
    m_flashWhite = std::max(0.f, m_flashWhite - dt * 0.7f);
    m_flashGreen = std::max(0.f, m_flashGreen - dt * 0.8f);
    for (auto& cd : m_voiceCd)
        cd = std::max(0.f, cd - dt);
    // Répartition du calcul pour ce pas ; la file des scanners retente sa chance (mémoire libérée).
    updateResources(dt);
    if (!m_queue.empty())
        assignScanners();

    for (auto& w : m_warriors)
    {
        w.bubbleTime = std::max(0.f, w.bubbleTime - dt);
        w.abilityCd = std::max(0.f, w.abilityCd - dt);
        w.askCd = std::max(0.f, w.askCd - dt);
        w.boardCd = std::max(0.f, w.boardCd - dt);
        updateWarriorPipeline(w, dt);
    }
    for (std::size_t i = 0; i < m_warriors.size(); ++i)
        if (m_warriors[i].state == WState::Lyoko)
            updateWarriorLyoko(static_cast<int>(i), dt);
    m_targetLoad.fill(0);
    for (auto& m : m_monsters)
        if (m.hp > 0.f) // un monstre détruit ce tour-ci ne doit plus agir
            updateMonster(m, dt);

    std::erase_if(m_monsters, [](const Monster& m) { return m.hp <= 0.f; });
    for (int v = 0; v < VehicleCount; ++v)
        updateVehicle(v, dt);

    // Altitudes : chacun suit le sol du modèle 3D (ou vole au-dessus). Les passagers suivent
    // leur véhicule, ceux qui tombent sont gérés par updateFall.
    for (auto& w : m_warriors)
        if (w.state == WState::Lyoko && w.vehicle < 0 && !w.falling)
            settle(w, w.ability == Ability::Ailes && w.abilityTime > 0.f);
    for (auto& m : m_monsters)
        settle(m, monsterSpec(m.type).flying);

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
    updateEnergy(dt);
}

void Simulation::updateWarriorPipeline(Warrior& w, float dt)
{
    w.hitFlash = std::max(0.f, w.hitFlash - dt * 3.f);
    // Les procédures avancent au rythme du calcul qui leur est attribué (1 sans saturation).
    const float scanDt = dt * m_resources.speed(PowerSystem::Scanners);
    switch (w.state)
    {
        case WState::Transfert:
            if ((w.timer += scanDt) >= TransferTime)
            {
                w.state = WState::Scanner;
                w.timer = 0.f;
                log(LogKind::Info, "Scanner " + w.name + ".");
            }
            break;
        case WState::Scanner:
            if (w.autoVirt && (w.timer += scanDt) >= ScannerTime)
            {
                if (!payEnergy(PowerSystem::Lyokoguerriers, m_energy.params().costVirtualization,
                               "virtualiser " + w.name))
                {
                    w.autoVirt = false; // reste dans son scanner ; « virtualisation » pour réessayer
                    w.timer = 0.f;
                    break;
                }
                w.state = WState::Virtualisation;
                w.timer = 0.f;
                log(LogKind::Ok, "Virtualisation ! " + w.name + " → " +
                                     territoryName(static_cast<Territory>(w.targetSector)) + ".");
            }
            break;
        case WState::Virtualisation:
            if ((w.timer += scanDt) >= VirtualizationTime)
            {
                const Sector& s = *m_sectors[w.targetSector];
                w.state = WState::Lyoko;
                w.sector = w.targetSector;
                w.lp = 100.f;
                w.lowLpWarned = 0.f;
                w.abilityTime = 0.f;
                w.inTower = false;
                w.order = {};
                w.path.clear();
                w.pathGoal = {-1, -1};
                w.pos = util::center(s.randomWalkableNear(m_rng, s.arrival(), 0.f, 2.5f));
                w.alt = s.altitude(util::cellOf(w.pos));
                m_scanners[w.scanner] = -1;
                w.scanner = -1;
                w.autoVirt = false;
                m_bursts.push_back({w.sector, w.pos, w.color, 1.f, 1.f});
                say(static_cast<int>(&w - m_warriors.data()), VoiceEvent::Virtualized);
                assignScanners();
            }
            break;
        case WState::Devirtualisation:
            // Fonction de sécurité : programme critique, jamais bloqué (plancher garanti).
            if ((w.timer += dt * m_resources.speed(PowerSystem::Lyokoguerriers)) >= DevirtualizationTime)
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

float Simulation::speedOf(const Warrior& w) const
{
    float s = w.speed;
    if (w.ability == Ability::Supersprint && w.abilityTime > 0.f)
        s *= 2.4f;
    if (w.order.type == OrderType::Retreat)
        s *= 1.15f;
    return s;
}

template <class Body>
void Simulation::moveAlong(Body& b, const Sector& s, Vec2i target, float speed, float dt, bool flying, int targetLevel)
{
    const Vec2f before = b.pos;
    float step = speed * dt;
    if (flying)
    {
        // Vol : ligne droite, la « route » se résume à la destination.
        if (!b.pathFlying || b.pathGoal != target)
        {
            b.path = {NavNode{target, 0}};
            b.pathGoal = target;
            b.pathFlying = true;
        }
        const Vec2f d = util::center(target) - b.pos;
        const float len = util::length(d);
        if (len > 0.02f)
            b.pos += d / len * std::min(step, len);
        if (len <= step)
            b.path.clear();
    }
    else
    {
        const Vec2i here = util::cellOf(b.pos);
        // Un niveau imposé qui n'est pas celui de l'itinéraire en cours oblige à le recalculer.
        const bool levelChanged =
            targetLevel >= 0 && (b.path.empty() ? b.node.cell == target && b.node.level != targetLevel
                                                : b.path.back().level != targetLevel);
        if (b.pathFlying || b.pathGoal != target || (b.path.empty() && here != target) || levelChanged)
        {
            b.pathFlying = false;
            b.pathGoal = target;
            b.path.clear();
            if (here != target || levelChanged)
            {
                // Navigation 3D : départ et arrivée sur le niveau le plus proche de l'altitude actuelle.
                const Terrain& t = s.terrain();
                const Vec2i from = s.walkable(here) ? here : s.nearestWalkable(here);
                const NavNode start = b.node.cell == from ? b.node : NavNode{from, t.levelNear(from, b.alt)};
                b.path = t.path(start, {target, targetLevel >= 0 ? targetLevel : t.levelNear(target, b.alt)});
            }
        }
        while (step > 0.f && !b.path.empty())
        {
            const Vec2f next = util::center(b.path.front().cell);
            const Vec2f d = next - b.pos;
            const float len = util::length(d);
            if (len <= step)
            {
                b.pos = next;
                step -= len;
                b.node = b.path.front();
                b.path.erase(b.path.begin());
            }
            else
            {
                b.pos += d / len * step;
                step = 0.f;
                // Entré dans la case du prochain maillon : on est sur le niveau prévu.
                if (util::cellOf(b.pos) == b.path.front().cell)
                    b.node = b.path.front();
            }
        }
        if (b.path.empty() && util::cellOf(b.pos) == target)
        {
            const Vec2f d = util::center(target) - b.pos;
            const float len = util::length(d);
            if (len > 0.02f)
                b.pos += d / len * std::min(step, len);
        }
    }
    const Vec2f moved = b.pos - before;
    const float len = util::length(moved);
    if (len > 1e-4f)
        b.facing = moved / len;
}

template <class Body>
void Simulation::settle(Body& b, bool flying) const
{
    const Sector& s = *m_sectors[b.sector];
    if (flying)
        b.alt = s.terrain().overflightBase(b.pos) + FlightHeight;
    else
    {
        // Au sol : le niveau prévu par l'itinéraire fait foi ; sinon (poussé, posé...),
        // le niveau le plus proche de l'altitude actuelle.
        const Terrain& t = s.terrain();
        const Vec2i c = util::cellOf(b.pos);
        if (b.node.cell != c || !t.surface(b.node))
            b.node = {c, t.levelNear(c, b.alt)};
        if (const auto g = t.surface(b.node))
            b.alt = *g;
    }
}

void Simulation::moveTo(Warrior& w, Vec2i target, float dt, int targetLevel)
{
    if (w.vehicle >= 0)
    {
        // À bord : le pilote conduit le véhicule, les passagers se laissent porter.
        if (isPilot(static_cast<int>(&w - m_warriors.data())))
            driveVehicle(w.vehicle, target, dt);
        return;
    }
    const Sector& s = *m_sectors[w.sector];
    const bool flying = w.ability == Ability::Ailes && w.abilityTime > 0.f;
    if (!flying && !s.walkable(target))
        target = s.nearestWalkable(target);
    moveAlong(w, s, target, speedOf(w), dt, flying, flying ? -1 : targetLevel);
}

bool Simulation::fireAt(int index, Monster& m)
{
    Warrior& w = m_warriors[index];
    w.engaged = m.id;
    if (w.attackTimer > 0.f || !canFightNow(w))
        return false;
    w.attackTimer = w.cooldown;
    const bool melee = w.range < 2.f;
    const bool sprint = w.ability == Ability::Supersprint && w.abilityTime > 0.f;
    const Rgb c{static_cast<std::uint8_t>((w.color.r + 255) / 2), static_cast<std::uint8_t>((w.color.g + 255) / 2),
                static_cast<std::uint8_t>((w.color.b + 255) / 2)};
    m_beams.push_back({w.sector, w.pos, m.pos, c, melee ? 0.12f : 0.25f, melee ? 0.12f : 0.25f});
    const float accuracy = melee ? 0.9f : (w.isAelita ? 0.7f : 0.75f);
    if (m_rng.chance(accuracy))
        hitMonster(m, w.damage * (sprint ? 1.5f : 1.f), index);
    return true;
}

void Simulation::tryEnterTower(int index, bool react)
{
    Warrior& w = m_warriors[index];
    const Sector& s = *m_sectors[w.sector];
    for (std::size_t t = 0; t < s.towers().size(); ++t)
    {
        if (util::dist(util::center(s.towers()[t].cell), w.pos) >= 0.6f)
            continue;
        if (m_attack.active && m_attack.sector == w.sector && m_attack.tower == static_cast<int>(t))
        {
            if (w.vehicle >= 0 && !disembark(index))
                return; // on n'entre dans une tour qu'à pied
            w.inTower = true;
            w.path.clear();
            w.order = {OrderType::Tower, {-1, -1}, static_cast<int>(t)};
            log(LogKind::Ok, "Aelita est entrée dans la tour. Prête pour le code Lyoko.");
            say(index, VoiceEvent::TowerEntered, true);
        }
        else if (react)
        {
            // Réaction unique à l'arrivée ; ensuite elle garde simplement la tour.
            say(index, VoiceEvent::WrongTower, true);
            w.order = {OrderType::Defend, s.towers()[t].cell, static_cast<int>(t)};
        }
        return;
    }
}

void Simulation::updateWarriorLyoko(int index, float dt)
{
    Warrior& w = m_warriors[index];
    const Sector& s = *m_sectors[w.sector];
    w.attackTimer = std::max(0.f, w.attackTimer - dt);
    if (w.abilityTime > 0.f)
    {
        w.abilityTime = std::max(0.f, w.abilityTime - dt);
        // Fin du vol : atterrissage sur la plateforme la plus proche.
        if (w.abilityTime <= 0.f && w.ability == Ability::Ailes && !s.walkable(util::cellOf(w.pos)))
        {
            w.pos = util::center(s.nearestWalkable(util::cellOf(w.pos)));
            w.path.clear();
            w.pathGoal = {-1, -1};
        }
    }
    if (w.falling)
    {
        updateFall(index, dt);
        return;
    }
    if (w.inTower)
        return;
    if (w.lp <= 30.f && w.lowLpWarned == 0.f)
    {
        w.lowLpWarned = 1.f;
        say(index, VoiceEvent::LowLp, true);
    }
    w.engaged = -1;

    // Tir d'opportunité pendant un déplacement : sur le monstre le plus proche à portée.
    auto opportunistic = [&]
    {
        Monster* m = monsterById(nearestMonster(index));
        if (m && util::dist(m->pos, w.pos) <= w.range)
            fireAt(index, *m);
    };

    if (w.vehicle >= 0)
    {
        const Vehicle& v = m_vehicles[w.vehicle];
        // Aelita descend d'elle-même à l'aplomb de la tour activée.
        if (w.isAelita && m_attack.active && m_attack.sector == w.sector &&
            util::dist(util::center(s.towers()[m_attack.tower].cell), w.pos) < 1.5f)
            tryEnterTower(index, false);
        if (w.vehicle >= 0 && v.pilot() != index)
        {
            // Passager : il tire depuis sa place sur sa cible, ou sur le monstre le plus proche.
            Monster* m = w.order.type == OrderType::Attack ? monsterById(w.order.monster) : nullptr;
            if (w.order.type == OrderType::Attack && (!m || m->sector != w.sector))
                w.order = {};
            if (m && util::dist(m->pos, w.pos) <= w.range)
                fireAt(index, *m);
            else
                opportunistic();
            return;
        }
        if (w.vehicle < 0)
            return; // vient de débarquer
    }

    switch (w.order.type)
    {
        case OrderType::Auto: autonomous(index, dt); break;
        case OrderType::Move:
            if (util::dist(w.pos, util::center(w.order.cell)) < 0.15f)
            {
                say(index, VoiceEvent::Arrived);
                w.order = {OrderType::Defend, w.order.cell};
            }
            else
            {
                moveTo(w, w.order.cell, dt);
                opportunistic();
            }
            break;
        case OrderType::Tower:
        {
            const Vec2i cell = s.towers()[w.order.tower].cell;
            if (util::dist(w.pos, util::center(cell)) < 0.6f)
            {
                if (w.isAelita)
                    tryEnterTower(index);
                else
                {
                    say(index, VoiceEvent::Arrived);
                    w.order = {OrderType::Defend, cell, w.order.tower};
                }
            }
            else
            {
                moveTo(w, cell, dt);
                opportunistic();
            }
            break;
        }
        case OrderType::Attack:
        {
            Monster* m = monsterById(w.order.monster);
            if (!m || m->sector != w.sector)
            {
                if (m)
                    say(index, VoiceEvent::TargetGone);
                w.order = {};
                break;
            }
            w.engaged = m->id;
            if (util::dist(m->pos, w.pos) > w.range * 0.9f)
                moveTo(w, util::cellOf(m->pos), dt);
            else
                fireAt(index, *m);
            break;
        }
        case OrderType::Escort:
        {
            const Warrior& a = m_warriors[w.order.ally];
            if (a.state != WState::Lyoko || a.sector != w.sector)
            {
                w.order = {};
                break;
            }
            // Le monstre le plus proche du protégé est la priorité.
            Monster* threat = nullptr;
            float best = EscortRadius;
            for (auto& m : m_monsters)
                if (m.sector == w.sector && m.hp > 0.f && util::dist(m.pos, a.pos) <= best)
                {
                    best = util::dist(m.pos, a.pos);
                    threat = &m;
                }
            if (threat)
            {
                w.engaged = threat->id;
                if (util::dist(threat->pos, w.pos) <= w.range)
                    fireAt(index, *threat);
                else
                    moveTo(w, util::cellOf(threat->pos), dt);
            }
            else if (util::dist(a.pos, w.pos) > 2.5f)
                moveTo(w, util::cellOf(a.pos), dt);
            break;
        }
        case OrderType::Defend:
        {
            const Vec2f point = util::center(w.order.cell);
            Monster* threat = nullptr;
            float best = 1e9f;
            for (auto& m : m_monsters)
                if (m.sector == w.sector && m.hp > 0.f && util::dist(m.pos, point) <= DefendRadius)
                {
                    const float d = util::dist(m.pos, w.pos);
                    if (d < best)
                    {
                        best = d;
                        threat = &m;
                    }
                }
            if (threat && best <= w.range)
                fireAt(index, *threat);
            else if (threat)
            {
                w.engaged = threat->id;
                moveTo(w, util::cellOf(threat->pos), dt);
            }
            else if (util::dist(w.pos, point) > 0.5f)
                moveTo(w, w.order.cell, dt);
            if (w.isAelita)
                tryEnterTower(index, false); // défendre la tour activée = y entrer, sans commentaire
            break;
        }
        case OrderType::Retreat:
            if (util::dist(w.pos, util::center(s.arrival())) < 0.6f)
            {
                say(index, VoiceEvent::Arrived);
                w.order = {OrderType::Defend, s.arrival()};
            }
            else
                moveTo(w, s.arrival(), dt);
            break;
        case OrderType::Board: updateBoarding(index, dt); break;
    }
    vehicleInitiative(index);
}

void Simulation::autonomous(int index, float dt)
{
    Warrior& w = m_warriors[index];
    const Sector& s = *m_sectors[w.sector];
    const bool attackHere = m_attack.active && m_attack.located && m_attack.sector == w.sector;
    const Vec2i towerCell = attackHere ? s.towers()[m_attack.tower].cell : Vec2i{-1, -1};

    Monster* target = canFightNow(w) ? monsterById(nearestMonster(index)) : nullptr;
    const float best = target ? util::dist(target->pos, w.pos) : 1e9f;

    // Pilote transportant Aelita : cap sur la tour activée.
    if (w.vehicle >= 0 && !w.isAelita && attackHere)
    {
        const auto& riders = m_vehicles[w.vehicle].riders;
        if (std::find(riders.begin(), riders.end(), 0) != riders.end())
        {
            moveTo(w, towerCell, dt);
            if (target && best <= w.range)
                fireAt(index, *target);
            return;
        }
    }

    if (w.isAelita)
    {
        if (target && best <= w.range)
            fireAt(index, *target);
        if (attackHere)
        {
            // Aelita avance vers la tour tant qu'aucun monstre ne la menace de près.
            if (!target || best > 5.f || util::dist(util::center(towerCell), w.pos) < 4.f)
                moveTo(w, towerCell, dt);
        }
        // Posée sur la tour activée (localisée ou non) : elle y entre d'elle-même.
        if (m_attack.active && m_attack.sector == w.sector)
            tryEnterTower(index, false);
        return;
    }

    // Instinct de survie : à bout de forces, on recule vers le point d'arrivée.
    if (w.lp <= 20.f && target && best <= 6.f)
    {
        moveTo(w, s.arrival(), dt);
        return;
    }
    if (target && best <= WarriorAggro)
    {
        w.engaged = target->id;
        if (best > w.range * 0.9f)
            moveTo(w, util::cellOf(target->pos), dt);
        else
            fireAt(index, *target);
        return;
    }
    if (attackHere)
    {
        // Escorte spontanée : autour de la tour, ou à côté d'Aelita si elle est en route.
        const Warrior& a = m_warriors[0];
        Vec2i dest = towerCell;
        if (a.state == WState::Lyoko && a.sector == w.sector && !a.inTower)
            dest = util::cellOf(a.pos);
        if (util::dist(util::center(dest), w.pos) > 2.5f)
            moveTo(w, dest, dt);
    }
}

void Simulation::updateMonster(Monster& m, float dt)
{
    const MonsterSpec& spec = monsterSpec(m.type);
    const Sector& s = *m_sectors[m.sector];
    m.phase += dt;
    m.hitFlash = std::max(0.f, m.hitFlash - dt * 3.f);
    m.attackTimer = std::max(0.f, m.attackTimer - dt);
    m.target = -1;
    m.targetVehicle = -1;
    if (m.stun > 0.f)
    {
        m.stun -= dt;
        return;
    }
    // Monstre engagé par XANA : comportement de son rôle (SimulationXana.cpp).
    if (m.role != MonsterRole::Libre)
    {
        updateMonsterRole(m, dt);
        return;
    }

    // Cible : Aelita en priorité (c'est elle que XANA veut), sinon le plus proche.
    int target = -1;
    float best = 1e9f;
    for (std::size_t i = 0; i < m_warriors.size(); ++i)
    {
        const Warrior& w = m_warriors[i];
        if (w.state != WState::Lyoko || w.sector != m.sector || w.inTower || w.falling)
            continue;
        const float d = util::dist(w.pos, m.pos);
        const float score = w.isAelita ? d * 0.6f : d;
        if (d <= MonsterAggro && score < best)
        {
            best = score;
            target = static_cast<int>(i);
        }
    }
    // Un véhicule abandonné est aussi une cible, mais moins prioritaire qu'un Lyokoguerrier.
    int vehicleTarget = target >= 0 ? m_warriors[target].vehicle : -1;
    for (int vi = 0; vi < VehicleCount; ++vi)
    {
        const Vehicle& v = m_vehicles[vi];
        if (v.state != VehicleState::Actif || v.sector != m.sector || !v.riders.empty())
            continue;
        const float d = util::dist(v.pos, m.pos);
        if (d <= MonsterAggro && d * 1.5f < best)
        {
            best = d * 1.5f;
            target = -1;
            vehicleTarget = vi;
        }
    }

    if (target >= 0 || vehicleTarget >= 0)
    {
        engage(m, target, vehicleTarget, dt);
        return;
    }

    // Patrouille autour de la tour gardée.
    if ((m.wanderTimer -= dt) <= 0.f)
    {
        m.wanderTimer = m_rng.uniform(2.f, 4.5f);
        m.pathGoal = {-1, -1};
        m.path.clear();
        m.home = s.randomWalkableNear(m_rng, m.home, 0.f, 4.f);
    }
    moveAlong(m, s, m.home, spec.speed * 0.4f, dt, spec.flying);
}

void Simulation::engage(Monster& m, int target, int vehicleTarget, float dt)
{
    // Règles de combat communes à tous les monstres : s'approcher à portée, puis tirer.
    const MonsterSpec& spec = monsterSpec(m.type);
    const Sector& s = *m_sectors[m.sector];
    m.target = target;
    m.targetVehicle = vehicleTarget;
    // Sur un véhicule, la portée se mesure en 3D : un appareil haut perché est plus difficile à toucher.
    const Vec2f tp = vehicleTarget >= 0 ? m_vehicles[vehicleTarget].pos : m_warriors[target].pos;
    const float d = vehicleTarget >= 0 ? util::length(worldPos(m_vehicles[vehicleTarget]) - worldPos(m))
                                       : util::dist(tp, m.pos);
    if (d > spec.range * 0.85f)
    {
        const Vec2i tc = util::cellOf(tp);
        moveAlong(m, s, spec.flying ? tc : s.nearestWalkable(tc), spec.speed, dt, spec.flying);
    }
    else if (m.attackTimer <= 0.f)
    {
        m.attackTimer = spec.cooldown * m_rng.uniform(0.85f, 1.2f);
        m_beams.push_back({m.sector, m.pos, tp, {255, 60, 60}, 0.3f, 0.3f});
        if (m_rng.chance(0.55f))
        {
            // Un Bouclier actif protège sa cible et, à bord, tout l'appareil (mêmes occupants, même position).
            auto shieldOn = [this](int i)
            { return m_warriors[i].ability == Ability::Bouclier && m_warriors[i].abilityTime > 0.f; };
            bool shielded = target >= 0 && shieldOn(target);
            if (vehicleTarget >= 0)
                for (int r : m_vehicles[vehicleTarget].riders)
                    shielded = shielded || shieldOn(r);
            if (m_attack.active && m.sector == m_attack.sector && !shielded)
                m_xana.damageDealt += spec.damage; // bilan de la stratégie en cours
            if (vehicleTarget < 0)
                hitWarrior(target, spec.damage); // à pied : il gère lui-même son Bouclier
            else if (shielded)                   // tir absorbé : ni l'appareil ni l'équipage ne sont touchés
                m_bursts.push_back({m.sector, m_vehicles[vehicleTarget].pos, {150, 220, 255}, 0.3f, 0.3f});
            else
                hitVehicle(vehicleTarget, spec.damage); // le véhicule encaisse pour son équipage
        }
    }
}

void Simulation::hitWarrior(int index, float dmg)
{
    Warrior& w = m_warriors[index];
    if (w.ability == Ability::Bouclier && w.abilityTime > 0.f)
    {
        m_bursts.push_back({w.sector, w.pos, {150, 220, 255}, 0.3f, 0.3f}); // tir absorbé
        return;
    }
    w.lp = std::max(0.f, w.lp - dmg);
    w.hitFlash = 1.f;
    if (w.lp <= 0.f)
    {
        log(LogKind::Alert, w.name + " a perdu tous ses points de vie !");
        say(index, VoiceEvent::Devirtualized, true);
        materialize(index, "Dévirtualisation");
    }
}

void Simulation::hitMonster(Monster& m, float dmg, int by)
{
    if (m.hp <= 0.f)
        return;
    m.hp -= dmg;
    m.hitFlash = 1.f;
    if (m.hp <= 0.f)
    {
        if (m_attack.active && m.sector == m_attack.sector)
            ++m_xana.monstersLost;
        m_bursts.push_back({m.sector, m.pos, {255, 120, 60}, 0.7f, 0.7f});
        log(LogKind::Dim, m_warriors[by].name + " a détruit un " + monsterSpec(m.type).name + ".");
        if (m_rng.chance(0.5f))
            say(by, VoiceEvent::Kill);
    }
}

void Simulation::updateScan(float dt)
{
    if (!m_scan.running)
        return;
    const float before = m_scan.progress;
    m_scan.progress = std::min(1.f, m_scan.progress + dt * m_resources.speed(PowerSystem::Superscan) / ScanDuration);
    if (m_attack.active && !m_attack.located)
    {
        const float end = (m_attack.sector + 1) / 4.f;
        const float start = m_attack.sector / 4.f;
        // Le territoire n'est couvert que si le balayage l'a traversé entièrement.
        if (before < end && m_scan.progress >= end && m_attack.elapsed >= (m_scan.progress - start) * ScanDuration - dt)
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
    m_attack.tower = m_rng.range(0, static_cast<int>(s.towers().size()) - 1);
    m_attack.realWorld = m_rng.pick(RealWorldEvents);
    s.towers()[m_attack.tower].state = TowerState::Xana;
    m_rvlpAvailable = false;
    ++m_attackCount;
    log(LogKind::Xana, "ALERTE : activité anormale détectée sur Lyoko !");
    log(LogKind::Xana, "Monde réel : " + m_attack.realWorld);
    log(LogKind::Dim, "Conseil : lancez un « superscan » pour localiser la tour.");
    spawnMonsters();
    xanaOpening();
}

void Simulation::spawnMonsters()
{
    const Sector& s = *m_sectors[m_attack.sector];
    const Vec2i tower = s.towers()[m_attack.tower].cell;
    static const MonsterType pools[TerritoryCount][3] = {
        {MonsterType::Kankrelat, MonsterType::Frelion, MonsterType::Blok},
        {MonsterType::Blok, MonsterType::Krabe, MonsterType::Frelion},
        {MonsterType::Krabe, MonsterType::Kankrelat, MonsterType::Megatank},
        {MonsterType::Blok, MonsterType::Megatank, MonsterType::Tarentule}};
    const int count = 3 + std::min(m_attackCount - 1, 4) + m_rng.range(0, 2);
    const float keepOff = xanaParams().minSpawnDistance;
    for (int i = 0; i < count; ++i)
    {
        const MonsterType type = pools[m_attack.sector][m_rng.range(0, 2)];
        Vec2i c = s.randomWalkableNear(m_rng, tower, 2.f, 9.f);
        // Jamais d'apparition sous le nez d'un Lyokoguerrier (déjà sur place au déclenchement).
        for (int tries = 0; tries < 8 && !farFromTeam(c, keepOff); ++tries)
            c = s.randomWalkableNear(m_rng, tower, 2.f, 14.f);
        if (!farFromTeam(c, keepOff))
            continue;
        const int id = debugSpawn(type, m_attack.sector, c);
        monsterById(id)->phase = m_rng.uniform(0.f, 6.f);
    }
}

void Simulation::endAttack(bool deactivated)
{
    recordAttack(!deactivated);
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
                w.order = {};
                w.pos = util::center(s.randomWalkableNear(m_rng, t.cell, 1.f, 2.f));
                w.alt = s.altitude(util::cellOf(w.pos));
            }
    }
    else
    {
        t.state = TowerState::Neutre;
        m_monsters.clear();
    }
    m_attack.active = false;
    m_attack.codeEntering = false;
    m_nextAttack = m_rng.uniform(70.f, 130.f);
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
            launchAttack(m_rng.range(0, TerritoryCount - 1));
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

    // Analyse, révision de la stratégie, renforts placés (SimulationXana.cpp).
    updateStrategy(dt);

    if (m_attack.danger >= 100.f)
    {
        log(LogKind::Alert, "XANA a pris le dessus dans le monde réel...");
        log(LogKind::Alert, "Retour vers le passé d'urgence déclenché par le SuperCalculateur !");
        // Fonction de sécurité : jamais refusée, elle prélève ce qui reste (au plus son coût).
        const float cost = m_energy.params().costReturnToPast;
        if (m_energy.spendAvailable(PowerSystem::Rvlp, cost) < cost - 1e-3f)
            log(LogKind::Alert, "Réserve énergétique vidée par le retour vers le passé d'urgence.");
        for (auto& w : m_warriors)
        {
            if (w.scanner >= 0)
                m_scanners[w.scanner] = -1;
            w.scanner = -1;
            w.state = WState::Terre;
            w.lp = 100.f;
            w.inTower = false;
            w.order = {};
            w.abilityTime = 0.f;
        }
        m_queue.clear();
        m_memoryWait = -1;
        resetVehicles();
        endAttack(false);
        ++m_returns;
        m_flashWhite = 1.f;
    }
}

// Instanciations utilisées par SimulationVehicles.cpp (véhicules : mêmes champs que Warrior/Monster).
template void Simulation::moveAlong<Vehicle>(Vehicle&, const Sector&, Vec2i, float, float, bool, int);
template void Simulation::settle<Vehicle>(Vehicle&, bool) const;
// … et par SimulationXana.cpp (tactique des monstres).
template void Simulation::moveAlong<Monster>(Monster&, const Sector&, Vec2i, float, float, bool, int);
