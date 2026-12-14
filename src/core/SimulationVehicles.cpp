// Véhicules des Lyokoguerriers : virtualisation, embarquement, pilotage, vol, combats et chutes.
// Règles détaillées : docs/VEHICULES.md.
#include "Simulation.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
float angleBetween(Vec2f a, Vec2f b)
{
    const float la = util::length(a), lb = util::length(b);
    if (la < 1e-6f || lb < 1e-6f)
        return 0.f;
    return std::acos(std::clamp((a.x * b.x + a.y * b.y) / (la * lb), -1.f, 1.f));
}

// Fait tourner `from` vers `to` d'au plus `maxAngle` radians.
Vec2f rotateToward(Vec2f from, Vec2f to, float maxAngle)
{
    const float a0 = std::atan2(from.y, from.x), a1 = std::atan2(to.y, to.x);
    float d = a1 - a0;
    while (d > std::numbers::pi_v<float>)
        d -= 2.f * std::numbers::pi_v<float>;
    while (d < -std::numbers::pi_v<float>)
        d += 2.f * std::numbers::pi_v<float>;
    const float a = a0 + std::clamp(d, -maxAngle, maxAngle);
    return {std::cos(a), std::sin(a)};
}

// Capacités utilisables à bord : seul le Bouclier d'Odd ne gêne pas le pilotage.
bool abilityOnBoard(Ability a)
{
    return a == Ability::Bouclier;
}

bool wingsActive(const Warrior& w)
{
    return w.ability == Ability::Ailes && w.abilityTime > 0.f;
}
} // namespace

// ---------------------------------------------------------------------------
// Accès
// ---------------------------------------------------------------------------

int Simulation::findVehicle(const std::string& key) const
{
    for (int v = 0; v < VehicleCount; ++v)
        if (key == vehicleSpec(static_cast<VehicleType>(v)).key)
            return v;
    return -1;
}

bool Simulation::isPilot(int warrior) const
{
    const Warrior& w = m_warriors[warrior];
    return w.vehicle >= 0 && m_vehicles[w.vehicle].pilot() == warrior;
}

bool Simulation::canFightNow(const Warrior& w) const
{
    if (w.falling)
        return false;
    if (w.vehicle < 0)
        return true;
    const Vehicle& v = m_vehicles[w.vehicle];
    const int index = static_cast<int>(&w - m_warriors.data());
    return v.pilot() != index || v.spec().pilotFights;
}

float Simulation::cruiseAltitude(const Vehicle& v, Vec2i c) const
{
    const VehicleSpec& spec = v.spec();
    const float top = m_sectors[v.sector]->terrain().columnTop(c);
    return std::clamp(top + spec.cruiseHeight, top + Terrain::FlightGap, spec.maxAltitude);
}

// ---------------------------------------------------------------------------
// Commandes du pupitre
// ---------------------------------------------------------------------------

bool Simulation::virtualizeVehicle(int vi, int near)
{
    if (vi < 0 || vi >= VehicleCount)
        return false;
    Vehicle& v = m_vehicles[vi];
    const VehicleSpec& spec = v.spec();
    if (v.present())
    {
        log(LogKind::Warn, std::string(spec.name) + " est déjà virtualisé (" +
                               territoryName(static_cast<Territory>(v.sector)) + ").");
        return false;
    }
    if (near < 0)
        near = spec.owner;
    if (near < 0 || near >= static_cast<int>(m_warriors.size()))
        return false;
    const Warrior& w = m_warriors[near];
    if (w.state != WState::Lyoko)
    {
        log(LogKind::Warn, w.name + " n'est pas sur Lyoko : impossible d'y virtualiser le " + spec.name + ".");
        return false;
    }
    if (w.inTower || w.falling)
    {
        log(LogKind::Warn, w.name + (w.inTower ? " est dans la tour." : " est en pleine chute.") +
                               " Virtualisation du " + spec.name + " impossible.");
        return false;
    }

    const Sector& s = *m_sectors[w.sector];
    const Terrain& t = s.terrain();
    const Vec2i here = util::cellOf(w.pos);
    Vec2f pos;
    float alt;
    NavNode node;
    if (!spec.flying)
    {
        // Véhicule terrestre : sur une case voisine où l'on peut marcher, de préférence devant.
        NavNode from = w.node;
        if (from.cell != here || !t.surface(from))
            from = {here, t.levelNear(here, w.alt)};
        if (from.level < 0 || !t.surface(from) || w.vehicle >= 0)
        {
            log(LogKind::Warn, "Pas de sol praticable sous " + w.name + " pour le " + spec.name + ".");
            say(near, VoiceEvent::VehicleUnreachable, true, {}, spec.name);
            return false;
        }
        std::vector<Vec2i> cells{util::cellOf(w.pos + w.facing * 1.2f)};
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (dx || dy)
                    cells.push_back({here.x + dx, here.y + dy});
        node = from;
        for (const Vec2i c : cells)
        {
            bool found = false;
            for (int l = 0; l < t.levels(c) && !found; ++l)
                if (c != here && t.canStep(from, {c, l}))
                {
                    node = {c, l};
                    found = true;
                }
            if (found)
                break;
        }
        pos = util::center(node.cell);
        alt = *t.surface(node);
    }
    else
    {
        // Véhicule volant : en vol stationnaire à côté du guerrier, au-dessus du relief.
        Vec2i c = util::cellOf(w.pos + w.facing * 1.2f);
        if (!t.flyable(c, spec.maxAltitude))
            c = here;
        if (!t.flyable(c, spec.maxAltitude))
        {
            log(LogKind::Warn, "Espace trop encombré pour le " + std::string(spec.name) + ".");
            return false;
        }
        pos = util::center(c);
        alt = std::clamp(w.alt + 1.f, t.columnTop(c) + Terrain::FlightGap, spec.maxAltitude);
    }

    if (!reserveMemory(m_resources.params().memVehicle[vi], std::string("virtualiser l'") + spec.name))
        return false;
    if (!payEnergy(PowerSystem::Vehicules, m_energy.params().costVehicleVirtualization,
                   std::string("virtualiser l'") + spec.name))
        return false;
    v = Vehicle{};
    v.type = static_cast<VehicleType>(vi);
    v.state = VehicleState::Virtualisation;
    v.sector = w.sector;
    v.pos = pos;
    v.alt = alt;
    v.node = node;
    v.facing = v.heading = w.facing;
    v.hp = spec.maxHp;
    v.caller = near;
    m_bursts.push_back({v.sector, v.pos, m_warriors[spec.owner].color, 1.f, 1.f});
    log(LogKind::Ok, std::string("Virtualisation du ") + spec.name + " auprès de " + w.name + ".");
    return true;
}

bool Simulation::crewCanLeave(int vi, int* blocking) const
{
    const Vehicle& v = m_vehicles[vi];
    if (!v.spec().flying || v.state != VehicleState::Actif)
        return true;
    const Terrain& t = m_sectors[v.sector]->terrain();
    const bool ground = t.levelBelow(util::cellOf(v.pos), v.alt) >= 0;
    for (int r : v.riders)
        if (!ground && !wingsActive(m_warriors[r]))
        {
            if (blocking)
                *blocking = r;
            return false;
        }
    return true;
}

bool Simulation::devirtualizeVehicle(int vi)
{
    if (vi < 0 || vi >= VehicleCount)
        return false;
    Vehicle& v = m_vehicles[vi];
    const VehicleSpec& spec = v.spec();
    if (!v.present())
    {
        log(LogKind::Warn, std::string(spec.name) + " n'est pas virtualisé.");
        return false;
    }
    // Opération incohérente : larguer un équipage au-dessus de la mer numérique.
    if (int r = -1; !crewCanLeave(vi, &r))
    {
        log(LogKind::Warn, "Dévirtualisation refusée : " + m_warriors[r].name + " tomberait dans la mer numérique.");
        say(r, VoiceEvent::NoGround, true);
        return false;
    }
    const std::vector<int> riders = v.riders;
    v.riders.clear();
    for (int r : riders)
    {
        m_warriors[r].vehicle = -1;
        dropRider(r, vi, true);
    }
    m_bursts.push_back({v.sector, v.pos, {200, 235, 255}, 0.8f, 0.8f});
    log(LogKind::Info, std::string("Dévirtualisation du ") + spec.name + ".");
    for (auto& w : m_warriors)
        if (w.order.type == OrderType::Board && w.order.vehicle == vi)
            w.order = {};
    v.state = VehicleState::Absent;
    v.path.clear();
    return true;
}

// ---------------------------------------------------------------------------
// Embarquement / débarquement
// ---------------------------------------------------------------------------

std::optional<NavNode> Simulation::boardingNode(int warrior, int vi) const
{
    const Warrior& w = m_warriors[warrior];
    const Vehicle& v = m_vehicles[vi];
    const Terrain& t = m_sectors[v.sector]->terrain();
    const Vec2i vc = util::cellOf(v.pos);
    if (wingsActive(w))
        return NavNode{vc, Terrain::FlightLevel}; // elle vole jusqu'au véhicule
    auto fits = [&](NavNode n)
    {
        const auto g = t.surface(n);
        return g && util::dist(util::center(n.cell), v.pos) <= BoardRange && v.alt - *g <= BoardReach &&
               *g - v.alt <= 1.f;
    };
    // Déjà au contact : il saute à bord d'où il est.
    const Vec2i here = util::cellOf(w.pos);
    const NavNode from = w.node.cell == here && t.surface(w.node) ? w.node : NavNode{here, t.levelNear(here, w.alt)};
    if (fits(from))
        return from;
    // Sinon, la case au sol la plus proche du véhicule QU'IL PEUT ATTEINDRE à pied.
    std::vector<std::pair<float, NavNode>> candidates;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const Vec2i c{vc.x + dx, vc.y + dy};
            for (int l = 0; l < t.levels(c); ++l)
                if (fits({c, l}))
                    candidates.push_back({util::dist(util::center(c), v.pos), NavNode{c, l}});
        }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [d, n] : candidates)
        if (n == from || !t.path(from, n).empty())
            return n;
    return std::nullopt;
}

void Simulation::board(int warrior, int vi)
{
    Warrior& w = m_warriors[warrior];
    Vehicle& v = m_vehicles[vi];
    if (w.vehicle >= 0 || v.state != VehicleState::Actif || !v.hasFreeSeat())
        return; // déjà à bord, véhicule absent ou complet : aucune place fantôme
    v.riders.push_back(warrior);
    w.vehicle = vi;
    w.path.clear();
    w.pathGoal = {-1, -1};
    w.order = {};
    w.engaged = -1;
    if (w.abilityTime > 0.f && !abilityOnBoard(w.ability))
        w.abilityTime = 0.f; // les ailes se replient, le sprint s'arrête
    syncRiders(vi);
    const bool pilot = v.pilot() == warrior;
    log(LogKind::Info, w.name + (pilot ? " prend les commandes du " : " monte à bord du ") + v.spec().name + ".");
    say(warrior, VoiceEvent::VehicleBoard, true, {}, v.spec().name);
}

void Simulation::releaseSeat(int warrior)
{
    Warrior& w = m_warriors[warrior];
    if (w.vehicle < 0)
        return;
    Vehicle& v = m_vehicles[w.vehicle];
    const bool wasPilot = v.pilot() == warrior;
    std::erase(v.riders, warrior);
    w.vehicle = -1;
    if (wasPilot && !v.riders.empty())
    {
        const int next = v.pilot();
        log(LogKind::Info, m_warriors[next].name + " prend les commandes du " + v.spec().name + ".");
        say(next, VoiceEvent::TakeControls, true);
    }
    if (wasPilot)
    {
        v.path.clear();
        v.pathGoal = {-1, -1};
    }
}

void Simulation::dropRider(int warrior, int vi, bool controlled)
{
    Warrior& w = m_warriors[warrior];
    const Vehicle& v = m_vehicles[vi];
    const Terrain& t = m_sectors[v.sector]->terrain();
    w.pos = v.pos;
    w.alt = v.alt;
    w.path.clear();
    w.pathGoal = {-1, -1};
    w.order = {};
    if (!v.spec().flying)
    {
        w.node = v.node;
        w.alt = t.surface(v.node).value_or(v.alt);
        return;
    }
    if (wingsActive(w))
        return; // elle continue en vol
    const Vec2i c = util::cellOf(v.pos);
    const int l = t.levelBelow(c, v.alt);
    if (controlled && l >= 0 && v.alt - *t.surface({c, l}) <= DisembarkDrop)
    {
        w.node = {c, l};
        w.alt = *t.surface(w.node);
        return;
    }
    w.falling = true;
    w.fallSpeed = 0.f;
    w.fallFrom = w.alt;
}

bool Simulation::disembark(int warrior)
{
    Warrior& w = m_warriors[warrior];
    if (w.state != WState::Lyoko || w.vehicle < 0)
    {
        log(LogKind::Warn, w.name + " n'est à bord d'aucun véhicule.");
        return false;
    }
    const int vi = w.vehicle;
    const Vehicle& v = m_vehicles[vi];
    if (v.spec().flying && !wingsActive(w))
    {
        const Terrain& t = m_sectors[v.sector]->terrain();
        const Vec2i c = util::cellOf(v.pos);
        const int l = t.levelBelow(c, v.alt);
        if (l < 0 || v.alt - *t.surface({c, l}) > DisembarkDrop)
        {
            log(LogKind::Warn, std::string("Débarquement impossible : le ") + v.spec().name +
                                   (l < 0 ? " survole la mer numérique." : " vole trop haut."));
            say(warrior, VoiceEvent::NoGround, true);
            return false;
        }
    }
    releaseSeat(warrior);
    dropRider(warrior, vi, true);
    w.boardCd = BoardCooldown; // il ne remonte pas de lui-même juste après
    log(LogKind::Info, w.name + " descend du " + v.spec().name + ".");
    say(warrior, VoiceEvent::VehicleLeave, true, {}, v.spec().name);
    return true;
}

void Simulation::updateBoarding(int index, float dt)
{
    Warrior& w = m_warriors[index];
    const int vi = w.order.vehicle;
    const Vehicle& v = m_vehicles[vi];
    if (v.state != VehicleState::Actif || v.sector != w.sector || !v.hasFreeSeat())
    {
        if (v.present() && !v.hasFreeSeat())
            say(index, VoiceEvent::VehicleFull, true);
        w.order = {};
        return;
    }
    const auto node = boardingNode(index, vi);
    if (!node)
    {
        say(index, VoiceEvent::VehicleUnreachable, true, {}, v.spec().name);
        w.order = {};
        return;
    }
    // À portée : il saute à bord.
    const bool inReach = util::dist(w.pos, v.pos) <= BoardRange && v.alt - w.alt <= BoardReach + 1e-3f &&
                         w.alt - v.alt <= 1.f + 1e-3f;
    if (inReach && (wingsActive(w) || util::cellOf(w.pos) == node->cell))
    {
        board(index, vi);
        return;
    }
    // On vise la case ET son niveau (plateforme haute plutôt que le sol en dessous).
    moveTo(w, node->cell, dt, node->level);
    if (!wingsActive(w) && w.path.empty() && (util::cellOf(w.pos) != node->cell || w.node.level != node->level))
    {
        say(index, VoiceEvent::VehicleUnreachable, true, {}, v.spec().name);
        w.order = {};
    }
}

// ---------------------------------------------------------------------------
// Déplacements
// ---------------------------------------------------------------------------

void Simulation::syncRiders(int vi)
{
    const Vehicle& v = m_vehicles[vi];
    for (int r : v.riders)
    {
        Warrior& w = m_warriors[r];
        w.sector = v.sector;
        w.pos = v.pos;
        w.alt = v.alt;
        w.facing = v.heading;
        w.node = v.spec().flying ? NavNode{util::cellOf(v.pos), Terrain::FlightLevel} : v.node;
        w.path.clear();
    }
}

void Simulation::driveVehicle(int vi, Vec2i target, float dt)
{
    Vehicle& v = m_vehicles[vi];
    if (v.state != VehicleState::Actif)
        return;
    const VehicleSpec& spec = v.spec();
    const Sector& s = *m_sectors[v.sector];
    // Maniabilité : la vitesse chute tant que l'orientation n'a pas rattrapé la direction de marche.
    const float factor = std::clamp(std::cos(angleBetween(v.heading, v.facing)), 0.25f, 1.f);
    const float speed = spec.speed * factor;
    if (spec.flying)
        flyAlong(v, target, speed, dt);
    else
    {
        if (!s.walkable(target))
            target = s.nearestWalkable(target);
        moveAlong(v, s, target, speed, dt, false);
    }
    v.heading = rotateToward(v.heading, v.facing, spec.turnRate * dt);
    syncRiders(vi);
}

void Simulation::flyAlong(Vehicle& v, Vec2i target, float speed, float dt)
{
    const VehicleSpec& spec = v.spec();
    const Terrain& t = m_sectors[v.sector]->terrain();
    const Vec2i here = util::cellOf(v.pos);
    if (!v.pathFlying || v.pathGoal != target || (v.path.empty() && here != target))
    {
        v.pathFlying = true;
        v.pathGoal = target;
        v.path.clear();
        for (const Vec2i c : t.flightPath(here, target, spec.maxAltitude))
            v.path.push_back({c, Terrain::FlightLevel});
    }
    // Altitude visée : la croisière au-dessus de la case courante, de la prochaine et, en
    // diagonale, des deux cases frôlées. On monte AVANT d'entrer dans une colonne plus haute.
    const Vec2i next = v.path.empty() ? here : v.path.front().cell;
    float want = std::max(cruiseAltitude(v, here), cruiseAltitude(v, next));
    if (next.x != here.x && next.y != here.y)
        want = std::max({want, cruiseAltitude(v, {next.x, here.y}), cruiseAltitude(v, {here.x, next.y})});
    const float climb = spec.climbRate * dt;
    v.alt += std::clamp(want - v.alt, -climb, climb);
    v.alt = std::max(v.alt, t.columnTop(here) + Terrain::FlightGap);
    v.flewThisStep = true;

    const Vec2f before = v.pos;
    float step = speed * dt;
    // Collision : on n'entre jamais dans une colonne sans la survoler avec la marge FlightGap.
    auto clear = [&](Vec2f p)
    {
        const Vec2i c = util::cellOf(p);
        return c == util::cellOf(v.pos) || v.alt >= t.columnTop(c) + Terrain::FlightGap - 1e-4f;
    };
    while (step > 0.f && !v.path.empty())
    {
        const Vec2f nextPos = util::center(v.path.front().cell);
        const Vec2f d = nextPos - v.pos;
        const float len = util::length(d);
        const Vec2f cand = len <= step ? nextPos : v.pos + d / len * step;
        if (!clear(cand))
            break; // on attend d'avoir pris assez d'altitude
        v.pos = cand;
        if (len <= step)
        {
            step -= len;
            v.path.erase(v.path.begin());
        }
        else
            step = 0.f;
    }
    if (v.path.empty() && util::cellOf(v.pos) == target)
    {
        const Vec2f d = util::center(target) - v.pos;
        const float len = util::length(d);
        if (len > 0.02f)
            v.pos += d / len * std::min(step, len);
    }
    const Vec2f moved = v.pos - before;
    const float len = util::length(moved);
    if (len > 1e-4f)
        v.facing = moved / len;
}

void Simulation::updateVehicle(int vi, float dt)
{
    Vehicle& v = m_vehicles[vi];
    if (!v.present())
        return;
    const VehicleSpec& spec = v.spec();
    v.hitFlash = std::max(0.f, v.hitFlash - dt * 3.f);
    if (v.state == VehicleState::Virtualisation)
    {
        if ((v.timer += dt * m_resources.speed(PowerSystem::Vehicules)) >= VehicleVirtualizationTime)
        {
            v.state = VehicleState::Actif;
            log(LogKind::Ok, std::string(spec.name) + " opérationnel.");
            const int c = v.caller;
            if (c >= 0 && m_warriors[c].state == WState::Lyoko && m_warriors[c].sector == v.sector)
                say(c, VoiceEvent::VehicleReady, true, {}, spec.name);
        }
        return;
    }
    const Terrain& t = m_sectors[v.sector]->terrain();
    if (!spec.flying)
        settle(v, false);
    else if (!v.flewThisStep)
    {
        // En vol stationnaire (arrivé, ou sans pilote) : il rejoint sa hauteur de croisière
        // au-dessus de la case, sans jamais descendre sous la marge de sécurité.
        const Vec2i here = util::cellOf(v.pos);
        const float climb = spec.climbRate * dt;
        v.alt += std::clamp(cruiseAltitude(v, here) - v.alt, -climb, climb);
        v.alt = std::max(v.alt, t.columnTop(here) + Terrain::FlightGap);
    }
    v.flewThisStep = false;
    syncRiders(vi);
}

// ---------------------------------------------------------------------------
// Combats, destruction, chute
// ---------------------------------------------------------------------------

void Simulation::hitVehicle(int vi, float dmg)
{
    Vehicle& v = m_vehicles[vi];
    if (v.state != VehicleState::Actif)
        return;
    const VehicleSpec& spec = v.spec();
    v.hp = std::max(0.f, v.hp - dmg);
    v.hitFlash = 1.f;
    if (v.hp > 0.f && !v.damagedWarned && v.hp <= spec.maxHp * VehicleLowHp)
    {
        v.damagedWarned = true;
        log(LogKind::Warn, std::string(spec.name) + " fortement endommagé (" +
                               std::to_string(static_cast<int>(v.hp / spec.maxHp * 100.f)) + " %).");
        int who = v.pilot();
        const Warrior& owner = m_warriors[spec.owner];
        if (who < 0 && owner.state == WState::Lyoko && owner.sector == v.sector)
            who = spec.owner;
        if (who >= 0)
            say(who, VoiceEvent::VehicleDamaged, true, {}, spec.name);
    }
    if (v.hp <= 0.f)
        destroyVehicle(vi);
}

void Simulation::destroyVehicle(int vi)
{
    Vehicle& v = m_vehicles[vi];
    const VehicleSpec& spec = v.spec();
    log(LogKind::Alert, std::string("Le ") + spec.name + " est détruit !");
    m_bursts.push_back({v.sector, v.pos, {255, 160, 60}, 0.9f, 0.9f});
    const std::vector<int> riders = v.riders;
    v.riders.clear();
    for (int r : riders)
    {
        m_warriors[r].vehicle = -1;
        dropRider(r, vi, false);
        say(r, m_warriors[r].falling ? VoiceEvent::Falling : VoiceEvent::VehicleDestroyed, true, {}, spec.name);
    }
    for (auto& w : m_warriors)
        if (w.order.type == OrderType::Board && w.order.vehicle == vi)
            w.order = {};
    v.state = VehicleState::Absent;
    v.path.clear();
}

void Simulation::updateFall(int index, float dt)
{
    Warrior& w = m_warriors[index];
    // Aelita déploie ses ailes d'elle-même si elles sont rechargées.
    if (w.ability == Ability::Ailes && w.abilityCd <= 0.f && !wingsActive(w))
    {
        w.falling = false;
        useAbility(index);
        return;
    }
    if (wingsActive(w))
    {
        w.falling = false;
        return;
    }
    const Terrain& t = m_sectors[w.sector]->terrain();
    const Vec2i c = util::cellOf(w.pos);
    const float before = w.alt;
    w.fallSpeed += Gravity * dt;
    w.alt -= w.fallSpeed * dt;
    if (const int l = t.levelBelow(c, before); l >= 0)
    {
        const float ground = *t.surface({c, l});
        if (w.alt <= ground)
        {
            w.alt = ground;
            w.node = {c, l};
            w.falling = false;
            const float height = w.fallFrom - ground;
            if (height > SafeFall)
            {
                log(LogKind::Warn, w.name + " s'écrase au sol après une chute de " +
                                       std::to_string(static_cast<int>(height)) + " cases.");
                hitWarrior(index, (height - SafeFall) * FallDamage);
            }
        }
    }
    else if (w.alt <= Terrain::SeaLevel)
    {
        w.falling = false;
        log(LogKind::Alert, w.name + " est tombé dans la mer numérique !");
        materialize(index, "Chute dans la mer numérique : dévirtualisation");
    }
}

void Simulation::resetVehicles()
{
    for (int vi = 0; vi < VehicleCount; ++vi)
    {
        m_vehicles[vi] = Vehicle{};
        m_vehicles[vi].type = static_cast<VehicleType>(vi);
    }
    for (auto& w : m_warriors)
    {
        w.vehicle = -1;
        w.falling = false;
        if (w.order.type == OrderType::Board)
            w.order = {};
    }
}

void Simulation::debugPlaceVehicle(int vi, int sector, Vec2i cell, float alt)
{
    Vehicle& v = m_vehicles[vi];
    for (int r : std::vector<int>(v.riders))
        releaseSeat(r);
    v = Vehicle{};
    v.type = static_cast<VehicleType>(vi);
    v.state = VehicleState::Actif;
    v.sector = sector;
    v.pos = util::center(cell);
    v.hp = v.spec().maxHp;
    const Terrain& t = m_sectors[sector]->terrain();
    v.node = {cell, t.topLevel(cell)};
    if (!v.spec().flying)
        v.alt = m_sectors[sector]->altitude(cell);
    else
        v.alt = alt >= 0.f ? alt : cruiseAltitude(v, cell);
}

// ---------------------------------------------------------------------------
// Initiatives des Lyokoguerriers
// ---------------------------------------------------------------------------

void Simulation::askVehicle(int index, float trip)
{
    Warrior& w = m_warriors[index];
    if (w.askCd > 0.f || w.vehicle >= 0 || trip < LongTrip)
        return;
    // Le véhicule demandé : le sien, ou l'Overwing (biplace) pour Aelita.
    int wanted = -1;
    for (int vi = 0; vi < VehicleCount; ++vi)
        if (vehicleSpec(static_cast<VehicleType>(vi)).owner == index)
            wanted = vi;
    if (w.isAelita)
        wanted = static_cast<int>(VehicleType::Overwing);
    if (wanted < 0 || m_vehicles[wanted].present())
        return;
    w.askCd = 45.f;
    say(index, VoiceEvent::AskVehicle, true);
    log(LogKind::Dim, std::string("Conseil : « vehicule ") + vehicleSpec(static_cast<VehicleType>(wanted)).key + " " +
                          (w.isAelita ? m_warriors[vehicleSpec(static_cast<VehicleType>(wanted)).owner].key : w.key) +
                          " » pour virtualiser le " + vehicleSpec(static_cast<VehicleType>(wanted)).name + ".");
}

void Simulation::vehicleInitiative(int index)
{
    Warrior& w = m_warriors[index];
    if (w.vehicle >= 0 || w.order.type != OrderType::Auto || w.falling || w.inTower)
        return;
    const bool mayBoard = w.boardCd <= 0.f;
    const Sector& s = *m_sectors[w.sector];
    const bool attackHere = m_attack.active && m_attack.located && m_attack.sector == w.sector;
    const Monster* close = monster(nearestMonster(index));
    const bool calm = !close || util::dist(close->pos, w.pos) > 6.f;
    for (int vi = 0; vi < VehicleCount; ++vi)
    {
        const Vehicle& v = m_vehicles[vi];
        if (v.state != VehicleState::Actif || v.sector != w.sector || !v.hasFreeSeat() || !calm)
            continue;
        const float d = util::dist(v.pos, w.pos);
        // Un combattant reprend son propre véhicule s'il est libre et pas trop loin.
        const bool mine = v.spec().owner == index && v.pilot() < 0 && d <= 12.f;
        // Aelita monte en passagère quand la tour activée est loin et qu'un pilote est là.
        const bool ride = w.isAelita && attackHere && v.pilot() >= 0 && d <= 10.f &&
                          util::dist(util::center(s.towers()[m_attack.tower].cell), w.pos) > 15.f;
        if (mayBoard && (mine || ride) && boardingNode(index, vi))
        {
            w.order = {};
            w.order.type = OrderType::Board;
            w.order.vehicle = vi;
            return;
        }
    }
    if (w.isAelita && attackHere)
        askVehicle(index, util::dist(util::center(s.towers()[m_attack.tower].cell), w.pos));
}
