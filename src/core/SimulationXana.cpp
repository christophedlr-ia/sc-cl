// XANA stratège (voir docs/XANA.md) : perception, révision de la stratégie, plan (rôles et postes),
// renforts placés, tactique individuelle des monstres selon leur rôle, signalements des
// Lyokoguerriers. La décision pure (scores, mémoire, rôles) est dans Xana.cpp.
#include "Simulation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
constexpr float Pi = 3.14159265f;

std::string fixed1(float v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", v);
    return buf;
}

Vec2f normalized(Vec2f v)
{
    const float l = util::length(v);
    return l > 1e-4f ? v * (1.f / l) : Vec2f{1.f, 0.f};
}
} // namespace

// ---------------------------------------------------------------------------
// Perception
// ---------------------------------------------------------------------------

Situation Simulation::perceive() const
{
    Situation s;
    s.sector = m_attack.sector;
    const Sector& sec = *m_sectors[m_attack.sector];
    s.tower = sec.towers()[m_attack.tower].cell;
    s.arrival = sec.arrival();
    s.elapsed = m_attack.elapsed;
    for (int i = 0; i < 4; ++i)
    {
        const Warrior& w = m_warriors[i];
        WarriorView& v = s.warriors[i];
        v.present = w.state == WState::Lyoko && w.sector == m_attack.sector && !w.inTower && !w.falling;
        v.aelita = w.isAelita;
        v.pos = w.pos;
        v.alt = w.alt;
        v.velocity = m_xana.velocity[i];
        v.lp = w.lp;
        v.vehicle = w.vehicle;
    }
    for (int i = 0; i < VehicleCount; ++i)
    {
        const Vehicle& veh = m_vehicles[i];
        VehicleView& v = s.vehicles[i];
        v.present = veh.state == VehicleState::Actif && veh.sector == m_attack.sector;
        v.occupied = !veh.riders.empty();
        v.flying = veh.spec().flying;
        v.pos = veh.pos;
        v.velocity = m_xana.vehVelocity[i];
    }
    for (const auto& m : m_monsters)
        if (m.sector == m_attack.sector && m.hp > 0.f)
        {
            ++s.monsters;
            s.ambushSprung = s.ambushSprung || (m.role == MonsterRole::Embuscade && m.triggered);
        }
    s.initialMonsters = m_xana.initialMonsters;
    s.wavesLeft = xanaParams().maxWaves - m_xana.waves;
    s.damageDealt = m_xana.damageDealt;
    s.monstersLost = m_xana.monstersLost;
    s.strategyTime = m_xana.strategyTime;
    return s;
}

bool Simulation::farFromTeam(Vec2i c, float d) const
{
    const Vec2f p = util::center(c);
    for (const auto& w : m_warriors)
        if (w.state == WState::Lyoko && w.sector == m_attack.sector && util::dist(w.pos, p) < d)
            return false;
    for (const auto& v : m_vehicles)
        if (v.present() && v.sector == m_attack.sector && util::dist(v.pos, p) < d)
            return false;
    return true;
}

void Simulation::xanaNote(const std::string& s)
{
    m_xanaJournal.push_back("[" + fixed1(m_attack.elapsed) + " s] " + s);
    while (m_xanaJournal.size() > 40)
        m_xanaJournal.pop_front();
}

// ---------------------------------------------------------------------------
// Stratégie
// ---------------------------------------------------------------------------

void Simulation::xanaOpening()
{
    m_xana = {};
    m_xana.initialMonsters = static_cast<int>(
        std::count_if(m_monsters.begin(), m_monsters.end(), [this](const Monster& m) { return m.sector == m_attack.sector; }));
    for (int i = 0; i < 4; ++i)
        m_xana.lastPos[i] = m_warriors[i].pos;
    for (int i = 0; i < VehicleCount; ++i)
        m_xana.lastVehPos[i] = m_vehicles[i].pos;
    m_xanaJournal.clear();
    const Situation s = perceive();
    m_xana.sighted = presentCount(s) > 0;
    m_xana.scores = scoreStrategies(s, m_xanaMemory, xanaParams());
    const Strategy first = chooseStrategy(m_xana.scores, m_xanaRng, xanaParams());
    m_xana.record.opening = first;
    adoptStrategy(first, "ouverture (mémoire : escorte " + fixed1(m_xanaMemory.escortTendency()) + ", véhicules " +
                             fixed1(m_xanaMemory.vehicleTendency()) + ")");
}

void Simulation::adoptStrategy(Strategy st, const std::string& why)
{
    // Bilan de la stratégie qu'on quitte, pour la mémoire (rendement par stratégie).
    if (m_xana.strategyTime > 0.f)
    {
        const int cur = static_cast<int>(m_xana.strategy);
        m_xana.record.gain[cur] += effectiveness(perceive(), xanaParams());
        m_xana.record.time[cur] += m_xana.strategyTime;
    }
    m_xana.strategy = st;
    m_xana.strategyTime = 0.f;
    m_xana.damageDealt = 0.f;
    m_xana.monstersLost = 0;
    m_xana.record.used[static_cast<int>(st)] = true;
    std::string scores;
    for (int i = 0; i < StrategyCount; ++i)
        if (m_xana.scores[i] > 0.f)
            scores += std::string(scores.empty() ? "" : ", ") + strategyName(static_cast<Strategy>(i)) + " " +
                      fixed1(m_xana.scores[i]);
    xanaNote(std::string("stratégie ") + strategyName(st) + " — " + why + " [" + scores + "]");
    applyPlan();
}

void Simulation::debugXanaStrategy(Strategy s)
{
    if (!m_attack.active)
        return;
    adoptStrategy(s, "imposée (test)");
}

void Simulation::updateStrategy(float dt)
{
    const XanaParams& p = xanaParams();
    // Observation des déplacements (vitesses lissées) : ce que XANA voit, pas ce que le joueur a ordonné.
    if (dt > 0.f)
    {
        for (int i = 0; i < 4; ++i)
        {
            const Vec2f v = (m_warriors[i].pos - m_xana.lastPos[i]) / dt;
            m_xana.velocity[i] = util::length(v) > 20.f ? Vec2f{} : m_xana.velocity[i] * 0.8f + v * 0.2f;
            m_xana.lastPos[i] = m_warriors[i].pos;
        }
        for (int i = 0; i < VehicleCount; ++i)
        {
            const Vec2f v = (m_vehicles[i].pos - m_xana.lastVehPos[i]) / dt;
            m_xana.vehVelocity[i] = util::length(v) > 30.f ? Vec2f{} : m_xana.vehVelocity[i] * 0.8f + v * 0.2f;
            m_xana.lastVehPos[i] = m_vehicles[i].pos;
        }
    }
    m_xana.strategyTime += dt;
    m_xana.sinceWave += dt;
    for (float& cd : m_xana.spotCd)
        cd = std::max(0.f, cd - dt);
    if (m_xana.strategy == Strategy::Encerclement && !m_xana.go)
        m_xana.coordTimer += dt;

    // Premier contact : XANA réagit sans attendre la révision périodique, et les arrivants observent la
    // formation telle qu'ils la découvrent (les signalements passent avant la réaction de XANA).
    if (!m_xana.sighted)
        for (const auto& w : m_warriors)
            if (w.state == WState::Lyoko && w.sector == m_attack.sector && !w.inTower)
                m_xana.reviewTimer = m_xana.spotTimer = 0.f;
    if ((m_xana.spotTimer -= dt) <= 0.f)
    {
        m_xana.spotTimer = 0.5f;
        spotSuspicious();
    }
    if ((m_xana.reviewTimer -= dt) <= 0.f)
    {
        m_xana.reviewTimer = p.reviewInterval;
        // Observations pour la mémoire : escorte d'Aelita, usage des véhicules.
        const Situation s = perceive();
        if (aelitaIndex(s) >= 0)
        {
            m_xana.escortSum += static_cast<float>(escortCount(s, p));
            ++m_xana.escortSamples;
        }
        if (presentCount(s) > 0)
        {
            m_xana.vehicleSum += movingVehicle(s) >= 0 ? 1.f : 0.f;
            ++m_xana.vehicleSamples;
        }
        reviewStrategy();
    }
    reinforce();
}

void Simulation::reviewStrategy()
{
    const XanaParams& p = xanaParams();
    const Situation s = perceive();
    const int cur = static_cast<int>(m_xana.strategy);
    const bool firstSight = !m_xana.sighted && presentCount(s) > 0;
    if (firstSight)
        m_xana.sighted = true;

    const bool obsolete = strategyObsolete(m_xana.strategy, s, p);
    const bool ineffective = s.strategyTime >= p.minDwell && effectiveness(s, p) < p.ineffective;
    if (ineffective)
    {
        m_xana.abandoned[cur] = true;
        m_xana.record.failed[cur] = true;
    }
    m_xana.scores = scoreStrategies(s, m_xanaMemory, p, cur, m_xana.abandoned);
    if (!firstSight && m_xana.switches >= p.maxSwitches)
        return; // XANA a épuisé ses changements de plan pour cette attaque

    std::string why;
    if (firstSight)
        why = "premiers Lyokoguerriers repérés";
    else if (obsolete)
        why = std::string(strategyName(m_xana.strategy)) + " sans objet";
    else if (ineffective)
        why = std::string(strategyName(m_xana.strategy)) + " inefficace (bilan " + fixed1(effectiveness(s, p)) + ")";
    else if (s.strategyTime >= p.minDwell)
    {
        const float best = *std::max_element(m_xana.scores.begin(), m_xana.scores.end());
        if (best > m_xana.scores[cur] * (1.f + p.switchMargin))
            why = "occasion plus favorable";
    }
    if (why.empty())
        return;

    // Une stratégie sans objet ne peut pas se succéder à elle-même (sinon un regroupement expiré, encore
    // bien noté, durerait indéfiniment) ; à défaut d'autre option, retour à la défense classique.
    std::array<float, StrategyCount> candidates = m_xana.scores;
    if (obsolete && !firstSight)
    {
        candidates[cur] = 0.f;
        if (*std::max_element(candidates.begin(), candidates.end()) <= 0.f)
            candidates[static_cast<int>(Strategy::Classique)] = 1.f;
    }
    const Strategy next = chooseStrategy(candidates, m_xanaRng, p);
    if (next == m_xana.strategy && !firstSight)
    {
        if (ineffective)
        {
            // Aucune meilleure option : on persiste, mais le bilan repart de zéro. L'intervalle écoulé
            // est d'abord versé à la mémoire, comme lors d'un changement (rendement par stratégie).
            m_xana.record.gain[cur] += effectiveness(s, p);
            m_xana.record.time[cur] += m_xana.strategyTime;
            m_xana.strategyTime = 0.f;
            m_xana.damageDealt = 0.f;
            m_xana.monstersLost = 0;
            xanaNote(std::string("persiste en ") + strategyName(next) + " (" + why + ")");
        }
        return;
    }
    if (!firstSight)
    {
        ++m_xana.switches;
        m_xana.changed = true;
    }
    adoptStrategy(next, why);
}

void Simulation::recordAttack(bool xanaWon)
{
    if (!m_attack.active)
        return;
    AttackRecord r = m_xana.record;
    const int cur = static_cast<int>(m_xana.strategy);
    r.gain[cur] += effectiveness(perceive(), xanaParams());
    r.time[cur] += m_xana.strategyTime;
    r.xanaWon = xanaWon;
    if (!xanaWon)
        r.failed[static_cast<int>(m_xana.strategy)] = true; // la stratégie finale n'a pas suffi
    r.observed = m_xana.sighted;
    r.escort = m_xana.escortSamples ? m_xana.escortSum / m_xana.escortSamples : 0.f;
    r.vehicles = m_xana.vehicleSamples ? m_xana.vehicleSum / m_xana.vehicleSamples : 0.f;
    m_xanaMemory.record(r, xanaParams().memorySize);
    xanaNote(std::string(xanaWon ? "attaque réussie" : "attaque déjouée") + " ; escorte " + fixed1(r.escort) +
             ", véhicules " + fixed1(r.vehicles));
}

// ---------------------------------------------------------------------------
// Plan : rôles et postes
// ---------------------------------------------------------------------------

std::vector<Vec2i> Simulation::pickPosts(Vec2i around, float rmin, float rmax, int k, const std::vector<Vec2i>& avoid,
                                         float minFromTeam) const
{
    // Balayage déterministe : on préfère les hauteurs (portée, vue) et les cases abritées par un
    // relief ou un obstacle voisin, à distance moyenne du point visé.
    const Sector& sec = *m_sectors[m_attack.sector];
    const Terrain& t = sec.terrain();
    struct Cand
    {
        Vec2i c;
        float score;
    };
    std::vector<Cand> cands;
    const int r = static_cast<int>(std::ceil(rmax));
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx)
        {
            const Vec2i c{around.x + dx, around.y + dy};
            const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            if (d < rmin || d > rmax || !sec.inside(c) || !sec.walkable(c))
                continue;
            if (std::find(avoid.begin(), avoid.end(), c) != avoid.end() || !farFromTeam(c, minFromTeam))
                continue;
            const float alt = sec.altitude(c);
            bool cover = false;
            for (int ny = -1; ny <= 1 && !cover; ++ny)
                for (int nx = -1; nx <= 1 && !cover; ++nx)
                {
                    const Vec2i n{c.x + nx, c.y + ny};
                    cover = sec.inside(n) && t.columnTop(n) > alt + 1.5f;
                }
            cands.push_back({c, alt * 0.5f + (cover ? 1.5f : 0.f) - 0.15f * std::abs(d - (rmin + rmax) * 0.5f)});
        }
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    std::vector<Vec2i> out;
    for (const Cand& c : cands)
    {
        if (static_cast<int>(out.size()) >= k)
            break;
        bool spaced = true;
        for (Vec2i o : out)
            spaced = spaced && util::dist(util::center(o), util::center(c.c)) >= 2.5f;
        if (spaced)
            out.push_back(c.c);
    }
    // Pas assez de place : on double les postes plutôt que d'en inventer hors du territoire.
    for (std::size_t i = 0; !out.empty() && static_cast<int>(out.size()) < k; ++i)
        out.push_back(out[i]);
    if (out.empty())
        out.assign(std::max(0, k), sec.nearestWalkable(around));
    return out;
}

std::vector<Vec2i> Simulation::routeAnchors(float along) const
{
    // Itinéraires probables vers la tour : depuis le point d'arrivée des virtualisations et depuis
    // la position de chaque Lyokoguerrier encore loin. XANA connaît sa tour, pas les ordres donnés.
    const Sector& sec = *m_sectors[m_attack.sector];
    const Vec2i tower = sec.towers()[m_attack.tower].cell;
    std::vector<Vec2i> origins{sec.arrival()};
    for (const auto& w : m_warriors)
        if (w.state == WState::Lyoko && w.sector == m_attack.sector && util::dist(w.pos, util::center(tower)) > 15.f)
            origins.push_back(util::cellOf(w.pos));
    std::vector<Vec2i> anchors;
    for (Vec2i o : origins)
    {
        const auto route = sec.path(o, sec.nearestWalkable(tower));
        if (route.size() < 6)
            continue;
        const Vec2i a = route[static_cast<std::size_t>(route.size() * along)];
        bool known = false;
        for (Vec2i k : anchors)
            known = known || util::dist(util::center(k), util::center(a)) < 6.f;
        if (!known)
            anchors.push_back(a);
    }
    return anchors;
}

void Simulation::applyPlan()
{
    const XanaParams& p = xanaParams();
    const Sector& sec = *m_sectors[m_attack.sector];
    const Vec2i tower = sec.towers()[m_attack.tower].cell;
    std::vector<Monster*> forces;
    std::vector<int> types;
    std::vector<MonsterRole> current;
    for (auto& m : m_monsters)
        if (m.sector == m_attack.sector && m.hp > 0.f)
        {
            forces.push_back(&m);
            types.push_back(static_cast<int>(m.type));
            current.push_back(m.role);
        }
    const std::vector<MonsterRole> roles = assignRoles(m_xana.strategy, types, current);
    auto count = [&roles](MonsterRole r) { return static_cast<int>(std::count(roles.begin(), roles.end(), r)); };

    const Situation s = perceive();
    const int aelita = aelitaIndex(s);
    const int weak = vulnerableWarrior(s, p);
    const int vehicle = movingVehicle(s);

    // Postes de défense : hauteurs et abris autour de la tour.
    const auto defense = pickPosts(tower, 2.f, 6.f, count(MonsterRole::Defense), {}, 6.f);
    // Itinéraires probables : embuscades à mi-chemin, interceptions plus en amont.
    m_xana.anchors = routeAnchors(m_xana.strategy == Strategy::Interception ? 0.35f : 0.65f);
    if (m_xana.anchors.empty())
        m_xana.anchors.push_back(tower);
    std::vector<Vec2i> lying;
    {
        const int k = count(MonsterRole::Embuscade) + count(MonsterRole::Interception);
        std::vector<Vec2i> route;
        for (std::size_t a = 0; a < m_xana.anchors.size(); ++a)
        {
            const int share = static_cast<int>((k + m_xana.anchors.size() - 1 - a) / m_xana.anchors.size());
            const auto posts = pickPosts(m_xana.anchors[a], 3.f, 5.5f, share, {m_xana.anchors[a]}, 8.f);
            lying.insert(lying.end(), posts.begin(), posts.end());
        }
    }
    // Ralliement : point haut près de la tour, du côté opposé au groupe.
    {
        const Vec2f away = normalized(util::center(tower) - groupCenter(s));
        const Vec2i side = sec.nearestWalkable(util::cellOf(util::center(tower) + away * 5.f));
        m_xana.rally = pickPosts(side, 0.f, 3.f, 1, {}, 6.f).front();
    }
    const auto rallyPosts = pickPosts(m_xana.rally, 0.f, 3.f, count(MonsterRole::Regroupement), {}, 0.f);
    // Escortes d'Aelita (cibles des diversions), du plus proche au plus lointain.
    std::vector<int> escorts;
    if (aelita >= 0)
    {
        for (int i = 0; i < 4; ++i)
            if (i != aelita && s.warriors[i].present)
                escorts.push_back(i);
        std::stable_sort(escorts.begin(), escorts.end(), [&](int a, int b)
                         { return util::dist(s.warriors[a].pos, s.warriors[aelita].pos) <
                                  util::dist(s.warriors[b].pos, s.warriors[aelita].pos); });
    }
    // Attente des assaillants d'une diversion : près de la tour, hors de vue.
    const auto staging = pickPosts(tower, 3.f, 7.f, count(MonsterRole::Assaut), {}, 8.f);

    int iDef = 0, iLie = 0, iRally = 0, iDiv = 0, iSlot = 0, iStage = 0;
    for (std::size_t i = 0; i < forces.size(); ++i)
    {
        Monster& m = *forces[i];
        const MonsterRole r = roles[i];
        if (m.role != r)
        {
            // Nouveau rôle : nouvel itinéraire. Un monstre qui garde son rôle poursuit sur sa lancée.
            m.triggered = false;
            m.path.clear();
            m.pathGoal = {-1, -1};
        }
        m.role = r;
        m.post = {-1, -1};
        m.focus = -1;
        m.focusVehicle = -1;
        m.slot = -1;
        switch (r)
        {
            case MonsterRole::Defense: m.post = defense[iDef++ % defense.size()]; break;
            case MonsterRole::Embuscade: m.post = lying[iLie++ % lying.size()]; break;
            case MonsterRole::Interception:
                m.post = lying[iLie++ % lying.size()];
                m.focusVehicle = vehicle;
                break;
            case MonsterRole::Regroupement: m.post = rallyPosts[iRally++ % rallyPosts.size()]; break;
            case MonsterRole::Diversion: m.focus = escorts.empty() ? -1 : escorts[iDiv++ % escorts.size()]; break;
            case MonsterRole::Poursuite: m.focus = weak; break;
            case MonsterRole::Encerclement: m.slot = iSlot++; break;
            case MonsterRole::Assaut:
                if (m_xana.strategy == Strategy::Diversion)
                {
                    m.focus = aelita;
                    m.post = staging[iStage++ % staging.size()];
                }
                else if (m_xana.strategy == Strategy::Concentration)
                    m.focus = weak;
                break;
            case MonsterRole::Libre: break;
        }
    }
    m_xana.go = false;
    m_xana.coordTimer = 0.f;
    std::string summary;
    for (int r = 1; r < RoleCount; ++r)
        if (const int n = count(static_cast<MonsterRole>(r)))
            summary += std::string(summary.empty() ? "" : ", ") + std::to_string(n) + " " +
                       roleName(static_cast<MonsterRole>(r));
    xanaNote("rôles : " + (summary.empty() ? std::string("aucun monstre") : summary));
}

void Simulation::reinforce()
{
    const XanaParams& p = xanaParams();
    if (m_xana.waves >= p.maxWaves || m_xana.sinceWave < p.reinforceInterval)
        return;
    const int alive = static_cast<int>(std::count_if(m_monsters.begin(), m_monsters.end(), [this](const Monster& m)
                                                     { return m.sector == m_attack.sector && m.hp > 0.f; }));
    if (alive >= p.maxMonsters)
    {
        m_xana.sinceWave = p.reinforceInterval - 5.f; // nouvel essai plus tard, sans vague perdue
        return;
    }
    const int count = std::min(3 + std::min(m_attackCount - 1, 2) + m_xanaRng.range(0, 1), p.maxMonsters - alive);

    // Placement selon la stratégie : sur les itinéraires, sur les flancs du groupe, ou à la tour.
    const Sector& sec = *m_sectors[m_attack.sector];
    const Vec2i tower = sec.towers()[m_attack.tower].cell;
    const Situation s = perceive();
    Vec2i around = tower;
    float rmin = 2.f, rmax = 9.f;
    const char* where = "à la tour";
    switch (m_xana.strategy)
    {
        case Strategy::Embuscade:
        case Strategy::Interception:
            if (!m_xana.anchors.empty())
            {
                around = m_xana.anchors[m_xanaRng.range(0, static_cast<int>(m_xana.anchors.size()) - 1)];
                rmin = 3.f;
                rmax = 7.f;
                where = "sur un itinéraire";
            }
            break;
        case Strategy::Encerclement:
        case Strategy::Concentration:
        {
            const int weak = vulnerableWarrior(s, p);
            if (presentCount(s) > 0)
            {
                around = util::cellOf(weak >= 0 && m_xana.strategy == Strategy::Concentration ? s.warriors[weak].pos
                                                                                               : groupCenter(s));
                rmin = p.minSpawnDistance + 1.f;
                rmax = p.minSpawnDistance + 6.f;
                where = "sur les flancs";
            }
            break;
        }
        default: break;
    }
    static const MonsterType pools[TerritoryCount][3] = {
        {MonsterType::Kankrelat, MonsterType::Frelion, MonsterType::Blok},
        {MonsterType::Blok, MonsterType::Krabe, MonsterType::Frelion},
        {MonsterType::Krabe, MonsterType::Kankrelat, MonsterType::Megatank},
        {MonsterType::Blok, MonsterType::Megatank, MonsterType::Tarentule}};
    int spawned = 0;
    std::vector<Vec2i> used;
    for (int i = 0; i < count; ++i)
    {
        Vec2i c{-1, -1};
        for (int tries = 0; tries < 30; ++tries)
        {
            const Vec2i cand = tries < 20 ? sec.randomWalkableNear(m_xanaRng, around, rmin, rmax)
                                          : sec.randomWalkableNear(m_xanaRng, tower, 2.f, 14.f);
            bool spaced = true;
            for (Vec2i u : used)
                spaced = spaced && !(u == cand);
            if (spaced && farFromTeam(cand, p.minSpawnDistance))
            {
                c = cand;
                break;
            }
        }
        if (c.x < 0)
            continue; // aucune case assez loin de l'équipe : pas d'apparition arbitraire
        used.push_back(c);
        const int id = debugSpawn(pools[m_attack.sector][m_xanaRng.range(0, 2)], m_attack.sector, c);
        monsterById(id)->phase = m_xanaRng.uniform(0.f, 6.f);
        ++spawned;
    }
    m_xana.sinceWave = 0.f;
    if (spawned == 0)
    {
        m_xana.sinceWave = p.reinforceInterval - 5.f;
        return;
    }
    ++m_xana.waves;
    log(LogKind::Xana, "XANA envoie des renforts !");
    xanaNote("renforts : " + std::to_string(spawned) + " monstres " + where + " (vague " +
             std::to_string(m_xana.waves) + "/" + std::to_string(p.maxWaves) + ")");
    applyPlan();
}

// ---------------------------------------------------------------------------
// Tactique individuelle
// ---------------------------------------------------------------------------

bool Simulation::visibleTo(const Monster& m, int i, float radius) const
{
    const Warrior& w = m_warriors[i];
    return w.state == WState::Lyoko && w.sector == m.sector && !w.inTower && !w.falling &&
           util::dist(w.pos, m.pos) <= radius;
}

Vec2i Simulation::encirclePlace(const Monster& m) const
{
    // Place autour du groupe, du côté opposé à la tour d'abord pour couper la retraite. Le rang parmi
    // les encercleurs survivants (et non l'indice initial) garde des places distinctes et régulières
    // même après une perte.
    const Situation sit = perceive();
    const Vec2f c = groupCenter(sit);
    const Vec2f towerPos = util::center(m_sectors[m.sector]->towers()[m_attack.tower].cell);
    const float base = std::atan2(c.y - towerPos.y, c.x - towerPos.x);
    int rank = 0, total = 0;
    for (const auto& o : m_monsters)
        if (o.role == MonsterRole::Encerclement && o.sector == m.sector && o.hp > 0.f)
        {
            ++total;
            if (o.slot < m.slot)
                ++rank;
        }
    const float ang = base + 2.f * Pi * static_cast<float>(rank) / static_cast<float>(std::max(1, total));
    return util::cellOf(c + Vec2f{std::cos(ang), std::sin(ang)} * xanaParams().encircleRadius);
}

int Simulation::pickTarget(const Monster& m, float radius, int focus, bool nearTowerOnly) const
{
    // Cibles réparties : Aelita reste la priorité de XANA, la cible désignée aussi, mais chaque
    // assaillant déjà engagé sur un Lyokoguerrier rend celui-ci moins attirant pour les suivants.
    const XanaParams& p = xanaParams();
    const Vec2f tower = util::center(m_sectors[m.sector]->towers()[m_attack.tower].cell);
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < 4; ++i)
    {
        if (!visibleTo(m, i, radius))
            continue;
        const Warrior& w = m_warriors[i];
        if (nearTowerOnly && util::dist(w.pos, tower) > p.defendLeash)
            continue;
        // Aelita, objectif de XANA, admet un assaillant de plus.
        if (i != focus && m_targetLoad[i] >= p.maxPerTarget + (w.isAelita ? 1 : 0))
            continue;
        float score = util::dist(w.pos, m.pos) * (w.isAelita ? 0.6f : 1.f) + p.crowdPenalty * m_targetLoad[i];
        if (i == focus)
            score *= 0.3f;
        if (score < bestScore)
        {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

void Simulation::updateMonsterRole(Monster& m, float dt)
{
    const XanaParams& p = xanaParams();
    const MonsterSpec& spec = monsterSpec(m.type);
    const Sector& s = *m_sectors[m.sector];
    auto go = [&](Vec2i cell, float speedFactor)
    {
        if (cell.x < 0)
            return;
        const Vec2i dest = spec.flying ? cell : s.nearestWalkable(cell);
        if (util::dist(util::center(dest), m.pos) > 0.6f)
            moveAlong(m, s, dest, spec.speed * speedFactor, dt, spec.flying);
    };
    auto attack = [&](int target)
    {
        ++m_targetLoad[target];
        engage(m, target, m_warriors[target].vehicle, dt);
    };
    // Légitime défense : quel que soit son rôle, un monstre riposte à bout portant.
    auto selfDefense = [&]() -> bool
    {
        const int t = pickTarget(m, p.selfDefense, -1, false);
        if (t < 0)
            return false;
        attack(t);
        return true;
    };
    auto assault = [&](int focus) -> bool
    {
        const int t = pickTarget(m, focus >= 0 ? 1e9f : p.sight, focus, false);
        if (t < 0)
            return false;
        attack(t);
        return true;
    };
    const bool outsideAttack = !m_attack.active || m.sector != m_attack.sector;
    if (outsideAttack)
    {
        // Plus d'attaque en cours sur ce territoire : comportement historique.
        m.role = MonsterRole::Libre;
        return;
    }

    // Position stratégique avant tout : Aelita dans le périmètre de la tour attire tous les monstres
    // qui la voient, sauf ceux occupés à harceler ou à traquer une autre cible.
    if (m.role != MonsterRole::Diversion && m.role != MonsterRole::Poursuite &&
        !(m.role == MonsterRole::Interception && m.focusVehicle >= 0))
    {
        const Vec2f tower = util::center(s.towers()[m_attack.tower].cell);
        for (int i = 0; i < 4; ++i)
            if (m_warriors[i].isAelita && visibleTo(m, i, p.sight + 4.f) &&
                util::dist(m_warriors[i].pos, tower) <= p.defendLeash + 4.f &&
                m_targetLoad[i] < p.maxPerTarget + 1)
            {
                attack(i);
                return;
            }
    }

    // Véhicule abandonné à portée et aucun Lyokoguerrier en vue : cible secondaire, quel que soit le rôle
    // (même règle que le comportement historique, voir docs/VEHICULES.md).
    {
        bool warriorInSight = false;
        for (int i = 0; i < 4 && !warriorInSight; ++i)
            warriorInSight = visibleTo(m, i, p.sight);
        if (!warriorInSight)
        {
            int vehicle = -1;
            float best = p.sight;
            for (int vi = 0; vi < VehicleCount; ++vi)
            {
                const Vehicle& v = m_vehicles[vi];
                if (v.state != VehicleState::Actif || v.sector != m.sector || !v.riders.empty())
                    continue;
                const float d = util::dist(v.pos, m.pos);
                if (d <= best)
                {
                    best = d;
                    vehicle = vi;
                }
            }
            if (vehicle >= 0)
            {
                engage(m, -1, vehicle, dt);
                return;
            }
        }
    }

    switch (m.role)
    {
        case MonsterRole::Defense:
        {
            const int t = pickTarget(m, p.sight, -1, true);
            if (t >= 0)
                attack(t);
            else if (!selfDefense()) // hors du périmètre (retour au poste), il riposte à bout portant
                go(m.post, 0.6f);
            return;
        }
        case MonsterRole::Embuscade:
            if (!m.triggered)
            {
                // Déclenchement : un Lyokoguerrier passe à portée, ou il a déjà dépassé le poste en
                // direction de la tour (le piège se referme par l'arrière) ; tout le groupe posté suit.
                const Vec2f tower = util::center(s.towers()[m_attack.tower].cell);
                for (int i = 0; i < 4 && !m.triggered; ++i)
                    if (visibleTo(m, i, p.ambushTrigger) ||
                        (visibleTo(m, i, 1e9f) &&
                         util::dist(m_warriors[i].pos, tower) < util::dist(util::center(m.post), tower) - 2.f))
                        m.triggered = true;
                if (m.triggered)
                {
                    for (auto& o : m_monsters)
                        if (o.role == MonsterRole::Embuscade && o.sector == m.sector &&
                            util::dist(util::center(o.post), util::center(m.post)) < 9.f)
                            o.triggered = true;
                    xanaNote("embuscade déclenchée");
                }
            }
            if (!m.triggered)
            {
                if (!selfDefense())
                    go(m.post, 0.8f);
                return;
            }
            if (!assault(-1))
                go(m.post, 0.6f);
            return;
        case MonsterRole::Diversion:
        {
            // Harceler un garde d'Aelita et l'attirer à l'écart : tirer à portée, reculer s'il approche.
            int t = m.focus >= 0 && visibleTo(m, m.focus, 1e9f) ? m.focus : -1;
            if (t < 0)
                t = pickTarget(m, p.sight * 1.5f, -1, false);
            if (t < 0)
            {
                go(util::cellOf(groupCenter(perceive())), 0.8f);
                return;
            }
            const Warrior& w = m_warriors[t];
            const float d = util::dist(w.pos, m.pos);
            const int a = aelitaIndex(perceive());
            if (d < spec.range * 0.5f && a >= 0)
            {
                ++m_targetLoad[t];
                m.target = t;
                const Vec2f away = normalized(m.pos - m_warriors[a].pos) + normalized(m.pos - w.pos);
                go(util::cellOf(m.pos + normalized(away) * 4.f), 1.f);
                return;
            }
            attack(t);
            return;
        }
        case MonsterRole::Poursuite:
            // Cible disparue (dévirtualisée, réfugiée dans une tour) : on reprend la proie vulnérable du
            // moment, sans attendre un nouveau plan.
            if (m.focus < 0 || !visibleTo(m, m.focus, 1e9f))
                m.focus = vulnerableWarrior(perceive(), p);
            if (m.focus >= 0 && visibleTo(m, m.focus, 1e9f))
            {
                attack(m.focus);
                return;
            }
            if (!assault(-1))
                go(m.home, 0.5f);
            return;
        case MonsterRole::Interception:
        {
            // Appareil visé détruit ou retiré (ou posture préventive) : on reprend le véhicule occupé du
            // moment, sans attendre un nouveau plan.
            auto valid = [&](int v)
            { return v >= 0 && m_vehicles[v].state == VehicleState::Actif && m_vehicles[v].sector == m.sector; };
            if (!valid(m.focusVehicle))
                m.focusVehicle = movingVehicle(perceive());
            const int vi = m.focusVehicle;
            if (vi >= 0 && m_vehicles[vi].state == VehicleState::Actif && m_vehicles[vi].sector == m.sector)
            {
                const Vehicle& v = m_vehicles[vi];
                const float d = util::length(worldPos(v) - worldPos(m));
                if (d <= spec.range * 0.85f)
                {
                    engage(m, v.riders.empty() ? -1 : v.riders.front(), vi, dt);
                    return;
                }
                // Couper la route : viser là où l'appareil sera, pas là où il est.
                go(util::cellOf(v.pos + m_xana.vehVelocity[vi] * p.interceptLead), 1.f);
                return;
            }
            // Sans véhicule à intercepter : posté sur l'itinéraire, il frappe ce qui passe.
            for (int i = 0; i < 4 && !m.triggered; ++i)
                m.triggered = visibleTo(m, i, p.ambushTrigger);
            if (m.triggered && assault(-1))
                return;
            if (!selfDefense())
                go(m.post, 0.8f);
            return;
        }
        case MonsterRole::Encerclement:
        {
            const Situation sit = perceive();
            if (presentCount(sit) == 0)
            {
                go(s.towers()[m_attack.tower].cell, 0.6f);
                return;
            }
            if (m_xana.go)
            {
                if (!assault(-1))
                    go(util::cellOf(groupCenter(sit)), 1.f);
                return;
            }
            int total = 0, ready = 0;
            for (const auto& o : m_monsters)
                if (o.role == MonsterRole::Encerclement && o.sector == m.sector && o.hp > 0.f)
                {
                    ++total;
                    const Vec2i cell = encirclePlace(o);
                    const Vec2i dest = monsterSpec(o.type).flying ? cell : s.nearestWalkable(cell);
                    if (util::dist(util::center(dest), o.pos) < 2.5f)
                        ++ready;
                }
            // Signal de l'assaut coordonné : la plupart en place, ou délai dépassé.
            if (ready * 10 >= total * 6 || m_xana.coordTimer >= p.coordinateTimeout)
            {
                m_xana.go = true;
                xanaNote("assaut coordonné (" + std::to_string(ready) + "/" + std::to_string(total) + " en place)");
            }
            if (!selfDefense())
                go(encirclePlace(m), 1.f);
            return;
        }
        case MonsterRole::Regroupement:
        {
            // Regroupement défensif : on rallie le point près de la tour, en défendant ses abords.
            const int t = pickTarget(m, p.sight, -1, true);
            if (t >= 0)
                attack(t);
            else if (!selfDefense())
                go(m.post, 1.f);
            return;
        }
        case MonsterRole::Assaut:
            if (m.focus >= 0 && m_xana.strategy == Strategy::Diversion)
            {
                // Attente hors de vue : on ne frappe Aelita que si sa garde s'est dispersée.
                const int escort = escortCount(perceive(), p);
                if (visibleTo(m, m.focus, p.sight) && (escort < 2 || visibleTo(m, m.focus, spec.range)))
                {
                    attack(m.focus);
                    return;
                }
                // En attendant, ils gardent les abords de la tour.
                const int t = pickTarget(m, p.sight, -1, true);
                if (t >= 0)
                    attack(t);
                else if (!selfDefense())
                    go(m.post, 0.8f);
                return;
            }
            if (!assault(m.focus))
            {
                // Attaque classique : sans cible à portée, on tient les abords de la tour ; sinon on
                // marche sur le groupe.
                const Situation sit = perceive();
                const bool hold = m_xana.strategy == Strategy::Classique || presentCount(sit) == 0;
                go(hold ? m.home : util::cellOf(groupCenter(sit)), 0.6f);
            }
            return;
        case MonsterRole::Libre: return;
    }
}

// ---------------------------------------------------------------------------
// Signalements des Lyokoguerriers (ce qu'ils voient, jamais le plan de XANA)
// ---------------------------------------------------------------------------

void Simulation::spotSuspicious()
{
    const XanaParams& p = xanaParams();
    enum Kind
    {
        Gathering,
        Ambush,
        Encircle,
        Change
    };
    auto report = [&](Kind k, int who, VoiceEvent ev)
    {
        if (m_xana.spotCd[k] > 0.f || who < 0)
            return false;
        m_xana.spotCd[k] = p.spotCooldown;
        say(who, ev, true);
        return true;
    };
    auto present = [&](int i)
    {
        const Warrior& w = m_warriors[i];
        return w.state == WState::Lyoko && w.sector == m_attack.sector && !w.inTower && !w.falling;
    };

    for (int i = 0; i < 4; ++i)
    {
        if (!present(i))
            continue;
        const Vec2f wp = m_warriors[i].pos;
        // Monstres immobiles postés près de l'itinéraire (embuscade pas encore déclenchée).
        int lying = 0;
        // Monstres regroupés au même endroit.
        int gathered = 0;
        // Angles des monstres proches : couverture de l'encerclement.
        std::vector<float> angles;
        for (const auto& m : m_monsters)
        {
            if (m.sector != m_attack.sector || m.hp <= 0.f)
                continue;
            const float d = util::dist(m.pos, wp);
            if (d > p.spotRange)
                continue;
            if ((m.role == MonsterRole::Embuscade || m.role == MonsterRole::Interception) && !m.triggered &&
                util::dist(m.pos, util::center(m.post)) < 1.5f)
                ++lying;
            if (m.role == MonsterRole::Regroupement && util::dist(m.pos, util::center(m.post)) < 3.f)
                ++gathered;
            if (d < 12.f)
                angles.push_back(std::atan2(m.pos.y - wp.y, m.pos.x - wp.x));
        }
        if (lying >= 2)
            report(Ambush, i, VoiceEvent::SpotAmbush);
        if (gathered >= 3)
            report(Gathering, i, VoiceEvent::SpotGathering);
        if (angles.size() >= 3)
        {
            std::sort(angles.begin(), angles.end());
            float gap = angles.front() + 2.f * Pi - angles.back();
            for (std::size_t k = 1; k < angles.size(); ++k)
                gap = std::max(gap, angles[k] - angles[k - 1]);
            if (gap < Pi * 0.9f) // les monstres couvrent plus d'un demi-tour autour de lui
                report(Encircle, i, VoiceEvent::SpotEncircle);
        }
        if (m_xana.changed)
        {
            bool seen = false;
            for (const auto& m : m_monsters)
                seen = seen || (m.sector == m_attack.sector && util::dist(m.pos, wp) <= p.spotRange);
            if (seen && report(Change, i, VoiceEvent::SpotChange))
                m_xana.changed = false;
        }
    }
}
