#include "Xana.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

const XanaParams& xanaParams()
{
    // Équilibrage de XANA : toutes les valeurs sont ici (voir docs/XANA.md).
    static const XanaParams p{
        .reviewInterval = 4.f,
        .minDwell = 12.f,
        .maxSwitches = 3,
        .switchMargin = 0.4f,
        .lossWeight = 20.f,
        .ineffective = -15.f,
        .reinforceInterval = 40.f,
        .maxWaves = 3,
        .maxMonsters = 10,
        .minSpawnDistance = 12.f,
        .sight = 14.f,
        .defendLeash = 12.f,
        .ambushTrigger = 8.f,
        .selfDefense = 3.5f,
        .escortRadius = 7.f,
        .isolation = 12.f,
        .weakLp = 40.f,
        .maxPerTarget = 3,
        .crowdPenalty = 4.f,
        .encircleRadius = 5.f,
        .coordinateTimeout = 6.f,
        .regroupTime = 6.f,
        .interceptLead = 1.5f,
        .memorySize = 5,
        .failurePenalty = 0.75f,
        .failureFloor = 0.35f,
        .successBonus = 1.1f,
        .adaptWeight = 1.f,
        .ratingWeight = 0.1f,
        .ratingMin = 0.7f,
        .ratingMax = 1.3f,
        .jitter = 0.15f,
        .roleStickiness = 0.3f,
        .spotRange = 16.f,
        .spotCooldown = 25.f,
    };
    return p;
}

const char* strategyName(Strategy s)
{
    switch (s)
    {
        case Strategy::Classique: return "classique";
        case Strategy::Embuscade: return "embuscade";
        case Strategy::Diversion: return "diversion";
        case Strategy::Encerclement: return "encerclement";
        case Strategy::Concentration: return "concentration";
        case Strategy::Interception: return "interception";
        case Strategy::Repli: return "repli";
    }
    return "?";
}

const char* roleName(MonsterRole r)
{
    switch (r)
    {
        case MonsterRole::Libre: return "libre";
        case MonsterRole::Defense: return "défense";
        case MonsterRole::Assaut: return "assaut";
        case MonsterRole::Embuscade: return "embuscade";
        case MonsterRole::Diversion: return "diversion";
        case MonsterRole::Poursuite: return "poursuite";
        case MonsterRole::Interception: return "interception";
        case MonsterRole::Encerclement: return "encerclement";
        case MonsterRole::Regroupement: return "regroupement";
    }
    return "?";
}

// ---------------------------------------------------------------------------
// Indicateurs
// ---------------------------------------------------------------------------

int presentCount(const Situation& s)
{
    return static_cast<int>(std::count_if(s.warriors.begin(), s.warriors.end(), [](const WarriorView& w) { return w.present; }));
}

int aelitaIndex(const Situation& s)
{
    for (int i = 0; i < 4; ++i)
        if (s.warriors[i].present && s.warriors[i].aelita)
            return i;
    return -1;
}

int escortCount(const Situation& s, const XanaParams& p)
{
    const int a = aelitaIndex(s);
    if (a < 0)
        return 0;
    int n = 0;
    for (int i = 0; i < 4; ++i)
        if (i != a && s.warriors[i].present && util::dist(s.warriors[i].pos, s.warriors[a].pos) <= p.escortRadius)
            ++n;
    return n;
}

int vulnerableWarrior(const Situation& s, const XanaParams& p)
{
    // Le plus faible des Lyokoguerriers isolés ou affaiblis (Aelita comprise : c'est elle que XANA veut).
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < 4; ++i)
    {
        const WarriorView& w = s.warriors[i];
        if (!w.present)
            continue;
        float nearest = 1e9f;
        for (int j = 0; j < 4; ++j)
            if (j != i && s.warriors[j].present)
                nearest = std::min(nearest, util::dist(w.pos, s.warriors[j].pos));
        const bool isolated = nearest > p.isolation && presentCount(s) > 1;
        const bool weak = w.lp < p.weakLp;
        if (!isolated && !weak)
            continue;
        const float score = w.lp - (w.aelita ? 15.f : 0.f) - (isolated && weak ? 20.f : 0.f);
        if (score < bestScore)
        {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

int movingVehicle(const Situation& s)
{
    for (int v = 0; v < 3; ++v)
        if (s.vehicles[v].present && s.vehicles[v].occupied)
            return v;
    return -1;
}

Vec2f groupCenter(const Situation& s)
{
    Vec2f c{};
    int n = 0;
    for (const auto& w : s.warriors)
        if (w.present)
        {
            c = c + w.pos;
            ++n;
        }
    return n ? c * (1.f / n) : util::center(s.tower);
}

// ---------------------------------------------------------------------------
// Mémoire
// ---------------------------------------------------------------------------

void XanaMemory::record(const AttackRecord& r, int capacity)
{
    m_records.push_back(r);
    while (static_cast<int>(m_records.size()) > std::max(1, capacity))
        m_records.pop_front();
}

float XanaMemory::escortTendency() const
{
    float sum = 0.f;
    int n = 0;
    for (const auto& r : m_records)
        if (r.observed)
        {
            sum += r.escort;
            ++n;
        }
    return n ? sum / n : 0.f;
}

float XanaMemory::vehicleTendency() const
{
    float sum = 0.f;
    int n = 0;
    for (const auto& r : m_records)
        if (r.observed)
        {
            sum += r.vehicles;
            ++n;
        }
    return n ? sum / n : 0.f;
}

int XanaMemory::failures(Strategy s) const
{
    const int i = static_cast<int>(s);
    return static_cast<int>(std::count_if(m_records.begin(), m_records.end(), [i](const AttackRecord& r) { return r.failed[i]; }));
}

int XanaMemory::successes(Strategy s) const
{
    const int i = static_cast<int>(s);
    return static_cast<int>(std::count_if(m_records.begin(), m_records.end(),
                                          [i](const AttackRecord& r) { return r.used[i] && !r.failed[i] && r.xanaWon; }));
}

bool XanaMemory::rating(Strategy s, float& out) const
{
    const int i = static_cast<int>(s);
    float gain = 0.f, time = 0.f;
    for (const auto& r : m_records)
    {
        gain += r.gain[i];
        time += r.time[i];
    }
    if (time < 5.f)
        return false;
    out = gain / time;
    return true;
}

// ---------------------------------------------------------------------------
// Décision
// ---------------------------------------------------------------------------

std::array<float, StrategyCount> scoreStrategies(const Situation& s, const XanaMemory& m, const XanaParams& p,
                                                 int current, const std::array<bool, StrategyCount>& abandoned)
{
    std::array<float, StrategyCount> sc{};
    const int present = presentCount(s);
    const int escort = escortCount(s, p);
    const int weak = vulnerableWarrior(s, p);
    const int vehicle = movingVehicle(s);
    const float escortT = m.escortTendency() / 3.f; // 0..1
    const float vehicleT = m.vehicleTendency();     // 0..1
    const float a = p.adaptWeight;

    // Lyokoguerriers encore loin de la tour : leurs itinéraires passent par des points prévisibles.
    int far = 0;
    for (const auto& w : s.warriors)
        if (w.present && util::dist(w.pos, util::center(s.tower)) > 15.f)
            ++far;

    // Aelita aux portes de la tour : tout se joue maintenant, XANA défend sa tour.
    const int ae = aelitaIndex(s);
    const bool aelitaClose = ae >= 0 && util::dist(s.warriors[ae].pos, util::center(s.tower)) < 15.f;
    auto& classique = sc[static_cast<int>(Strategy::Classique)];
    classique = 1.f + (present == 0 ? 0.3f : 0.f) + (aelitaClose ? 0.8f : 0.f);

    auto& embuscade = sc[static_cast<int>(Strategy::Embuscade)];
    if (present == 0 || far > 0)
        embuscade = 0.7f + (present == 0 ? 0.3f : 0.4f * far / present) + a * 0.3f * (1.f - vehicleT) -
                    (vehicle >= 0 ? 0.5f : 0.f);

    // Diversion : il faut du temps pour attirer les gardes à l'écart, donc Aelita encore loin.
    auto& diversion = sc[static_cast<int>(Strategy::Diversion)];
    if (ae >= 0 && escort >= 1 && util::dist(s.warriors[ae].pos, util::center(s.tower)) > 20.f)
        diversion = 0.5f + 0.35f * escort + a * 0.6f * escortT;

    auto& encerclement = sc[static_cast<int>(Strategy::Encerclement)];
    if (present >= 2 && s.monsters >= 4)
        encerclement = (0.6f + 0.2f * present + 0.05f * std::min(s.monsters, 8) - (escort >= 2 ? 0.f : 0.2f)) *
                       (aelitaClose ? 0.5f : 1.f); // trop lent à mettre en place au pied de la tour

    auto& concentration = sc[static_cast<int>(Strategy::Concentration)];
    if (weak >= 0)
    {
        float nearest = 1e9f;
        for (int j = 0; j < 4; ++j)
            if (j != weak && s.warriors[j].present)
                nearest = std::min(nearest, util::dist(s.warriors[weak].pos, s.warriors[j].pos));
        const bool isolated = present > 1 && nearest > p.isolation;
        concentration = 1.2f + (s.warriors[weak].lp < p.weakLp ? 0.3f : 0.f) + (isolated ? 0.3f : 0.f);
    }

    auto& interception = sc[static_cast<int>(Strategy::Interception)];
    if (vehicle >= 0)
        interception = 1.2f + a * 0.5f * vehicleT;
    else if (present == 0 && vehicleT >= 0.5f)
        interception = a * 1.4f * vehicleT; // posture préventive : le joueur vient souvent en véhicule

    auto& repli = sc[static_cast<int>(Strategy::Repli)];
    if (s.initialMonsters > 0 && s.monsters >= 1 && s.monsters <= std::max(2, s.initialMonsters / 2) && s.wavesLeft > 0 && present > 0)
        repli = 1.4f;

    // Rendement comparé : ce qui a le mieux réussi contre ce joueur est privilégié, ce qui a coûté
    // des monstres pour peu de résultat est délaissé (facteur borné : adaptation progressive).
    std::array<float, StrategyCount> rated{};
    std::array<bool, StrategyCount> hasRating{};
    float ratingSum = 0.f;
    int ratingCount = 0;
    for (int i = 0; i < StrategyCount; ++i)
        if ((hasRating[i] = m.rating(static_cast<Strategy>(i), rated[i])))
        {
            ratingSum += rated[i];
            ++ratingCount;
        }
    const float ratingMean = ratingCount ? ratingSum / ratingCount : 0.f;

    for (int i = 0; i < StrategyCount; ++i)
    {
        if (sc[i] <= 0.f)
        {
            sc[i] = 0.f;
            continue;
        }
        if (hasRating[i] && ratingCount >= 2)
            sc[i] *= std::clamp(1.f + p.ratingWeight * (rated[i] - ratingMean), p.ratingMin, p.ratingMax);
        const Strategy st = static_cast<Strategy>(i);
        // Mémoire : chaque échec récent pèse, sans jamais exclure ; les succès confortent un peu.
        const float fail = std::max(p.failureFloor, std::pow(p.failurePenalty, static_cast<float>(m.failures(st))));
        const float win = std::min(1.3f, std::pow(p.successBonus, static_cast<float>(m.successes(st))));
        sc[i] *= fail * win;
        if (abandoned[i])
            sc[i] *= 0.4f;
        if (i == current)
            sc[i] *= 1.1f;
    }
    return sc;
}

Strategy chooseStrategy(const std::array<float, StrategyCount>& scores, Rng& rng, const XanaParams& p)
{
    const float best = *std::max_element(scores.begin(), scores.end());
    if (best <= 0.f)
        return Strategy::Classique;
    // Candidats proches du meilleur : tirage pondéré (déterministe, graine de la simulation).
    float total = 0.f;
    for (float s : scores)
        if (s >= best * (1.f - p.jitter))
            total += s;
    float r = rng.uniform(0.f, total);
    for (int i = 0; i < StrategyCount; ++i)
        if (scores[i] >= best * (1.f - p.jitter))
        {
            if ((r -= scores[i]) <= 0.f)
                return static_cast<Strategy>(i);
        }
    for (int i = StrategyCount - 1; i >= 0; --i)
        if (scores[i] >= best * (1.f - p.jitter))
            return static_cast<Strategy>(i);
    return Strategy::Classique;
}

float effectiveness(const Situation& s, const XanaParams& p)
{
    return s.damageDealt - p.lossWeight * s.monstersLost;
}

bool strategyObsolete(Strategy st, const Situation& s, const XanaParams& p)
{
    switch (st)
    {
        case Strategy::Interception: return movingVehicle(s) < 0 && presentCount(s) > 0 && s.strategyTime > 20.f;
        case Strategy::Concentration: return vulnerableWarrior(s, p) < 0;
        case Strategy::Diversion:
            // Aelita absente, ou déjà aux portes de la tour : l'heure n'est plus à la diversion.
            return aelitaIndex(s) < 0 ||
                   util::dist(s.warriors[aelitaIndex(s)].pos, util::center(s.tower)) < p.defendLeash;
        case Strategy::Encerclement: return presentCount(s) == 0;
        case Strategy::Embuscade:
        {
            // Tout le monde est déjà près de la tour sans être tombé dans le piège : plus d'objet.
            // Une embuscade déclenchée, elle, se juge sur son efficacité.
            if (presentCount(s) == 0 || s.ambushSprung)
                return false;
            for (const auto& w : s.warriors)
                if (w.present && util::dist(w.pos, util::center(s.tower)) > 15.f)
                    return false;
            return true;
        }
        case Strategy::Repli: return s.strategyTime >= p.regroupTime;
        case Strategy::Classique: return false;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Rôles
// ---------------------------------------------------------------------------

std::array<float, RoleCount> roleShare(Strategy s)
{
    using R = MonsterRole;
    std::array<float, RoleCount> sh{};
    auto set = [&sh](R r, float v) { sh[static_cast<int>(r)] = v; };
    switch (s)
    {
        case Strategy::Classique: set(R::Defense, 0.5f); set(R::Assaut, 0.5f); break;
        case Strategy::Embuscade: set(R::Embuscade, 0.5f); set(R::Defense, 0.5f); break;
        case Strategy::Diversion: set(R::Diversion, 0.4f); set(R::Assaut, 0.3f); set(R::Defense, 0.3f); break;
        case Strategy::Encerclement: set(R::Encerclement, 0.7f); set(R::Defense, 0.3f); break;
        case Strategy::Concentration: set(R::Poursuite, 0.6f); set(R::Assaut, 0.2f); set(R::Defense, 0.2f); break;
        case Strategy::Interception: set(R::Interception, 0.5f); set(R::Assaut, 0.3f); set(R::Defense, 0.2f); break;
        case Strategy::Repli: set(R::Regroupement, 1.f); break;
    }
    return sh;
}

float roleAffinity(int type, MonsterRole r)
{
    // Kankrelat, Blok, Krabe, Frelion, Mégatank, Tarentule. Colonnes : rôles (Libre en premier).
    //                                      Lib  Déf  Ass  Emb  Div  Pou  Int  Enc  Reg
    static const float table[6][RoleCount] = {{0.f, .3f, .6f, .5f, .9f, .8f, .4f, .8f, .5f},
                                              {0.f, .6f, .7f, .6f, .5f, .5f, .4f, .7f, .5f},
                                              {0.f, .8f, .7f, .7f, .3f, .5f, .3f, .6f, .5f},
                                              {0.f, .2f, .6f, .4f, .8f, .9f, 1.f, .7f, .5f},
                                              {0.f, 1.f, .6f, .9f, .1f, .2f, .1f, .3f, .5f},
                                              {0.f, .9f, .6f, .8f, .2f, .4f, .5f, .5f, .5f}};
    if (type < 0 || type > 5)
        return 0.f;
    return table[type][static_cast<int>(r)];
}

std::vector<MonsterRole> assignRoles(Strategy s, const std::vector<int>& types, const std::vector<MonsterRole>& current)
{
    const int n = static_cast<int>(types.size());
    std::vector<MonsterRole> out(n, MonsterRole::Assaut);
    if (n == 0)
        return out;
    const auto share = roleShare(s);

    // Quotas : plus forts restes (déterministe), au moins un défenseur si la stratégie en prévoit.
    std::array<int, RoleCount> quota{};
    std::array<float, RoleCount> rest{};
    int given = 0;
    for (int r = 0; r < RoleCount; ++r)
    {
        const float exact = share[r] * n;
        quota[r] = static_cast<int>(std::floor(exact));
        rest[r] = exact - quota[r];
        given += quota[r];
    }
    while (given < n)
    {
        const int r = static_cast<int>(std::max_element(rest.begin(), rest.end()) - rest.begin());
        ++quota[r];
        rest[r] = -1.f;
        ++given;
    }
    const int def = static_cast<int>(MonsterRole::Defense);
    if (share[def] > 0.f && quota[def] == 0 && n >= 2)
    {
        const int r = static_cast<int>(std::max_element(quota.begin(), quota.end()) - quota.begin());
        --quota[r];
        ++quota[def];
    }

    // Attribution gloutonne : à chaque étape, le couple (monstre, rôle encore à pourvoir) de meilleure
    // affinité ; à égalité, le rôle le plus rare puis le plus petit index (déterministe).
    std::vector<bool> taken(n, false);
    for (int step = 0; step < n; ++step)
    {
        int bi = -1, br = -1;
        float ba = -1.f;
        for (int r = 0; r < RoleCount; ++r)
        {
            if (quota[r] <= 0)
                continue;
            for (int i = 0; i < n; ++i)
            {
                if (taken[i])
                    continue;
                float aff = roleAffinity(types[i], static_cast<MonsterRole>(r));
                if (i < static_cast<int>(current.size()) && current[i] == static_cast<MonsterRole>(r))
                    aff += xanaParams().roleStickiness;
                if (aff > ba || (aff == ba && quota[r] < quota[br]))
                {
                    ba = aff;
                    bi = i;
                    br = r;
                }
            }
        }
        if (bi < 0)
            break;
        taken[bi] = true;
        --quota[br];
        out[bi] = static_cast<MonsterRole>(br);
    }
    return out;
}
