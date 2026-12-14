// Tests de l'intelligence stratégique de XANA : perception, choix et révision des stratégies,
// mémoire et adaptation, répartition des rôles, tactique des monstres, limites d'équilibrage,
// signalements des Lyokoguerriers et déterminisme.
#include "Helpers.hpp"

#include <algorithm>
#include <map>

#include <doctest/doctest.h>

namespace
{
constexpr int Aelita = 0, Ulrich = 1, Yumi = 2, Odd = 3;
constexpr int Bike = static_cast<int>(VehicleType::Overbike);
constexpr int Board = static_cast<int>(VehicleType::Overboard);
const XanaParams& P = xanaParams();

float score(const std::array<float, StrategyCount>& s, Strategy st)
{
    return s[static_cast<int>(st)];
}

Strategy best(const std::array<float, StrategyCount>& s)
{
    return static_cast<Strategy>(std::max_element(s.begin(), s.end()) - s.begin());
}

WarriorView view(Vec2f pos, float lp = 100.f, bool aelita = false)
{
    WarriorView w;
    w.present = true;
    w.pos = pos;
    w.lp = lp;
    w.aelita = aelita;
    return w;
}

Situation baseSituation()
{
    Situation s;
    s.tower = {50, 30};
    s.arrival = {10, 30};
    s.monsters = 6;
    s.initialMonsters = 6;
    s.wavesLeft = P.maxWaves;
    return s;
}

AttackRecord observed(float escort, float vehicles, bool won = false)
{
    AttackRecord r;
    r.observed = true;
    r.escort = escort;
    r.vehicles = vehicles;
    r.xanaWon = won;
    return r;
}

int monstersWith(const Simulation& sim, MonsterRole r)
{
    return static_cast<int>(std::count_if(sim.monsters().begin(), sim.monsters().end(),
                                          [r](const Monster& m) { return m.role == r; }));
}

// Une case praticable à `dist` cases environ de la tour attaquée.
Vec2i nearTower(Simulation& sim, float rmin, float rmax)
{
    const Sector& s = sim.sector(sim.attack().sector);
    return s.randomWalkableNear(sim.rng(), s.towers()[sim.attack().tower].cell, rmin, rmax);
}

Vec2f towerPos(const Simulation& sim)
{
    return util::center(sim.sector(sim.attack().sector).towers()[sim.attack().tower].cell);
}
} // namespace

// ---------------------------------------------------------------------------
// Décision pure
// ---------------------------------------------------------------------------

TEST_CASE("Paramètres de XANA centralisés et cohérents")
{
    CHECK(P.maxWaves >= 1);
    CHECK(P.maxSwitches >= 1);
    CHECK(P.minDwell > P.reviewInterval);
    CHECK(P.minSpawnDistance > P.sight * 0.5f);
    CHECK(P.failureFloor > 0.f); // une stratégie n'est jamais exclue
    CHECK(P.memorySize >= 2);
    CHECK(P.maxPerTarget >= 2);
}

TEST_CASE("Analyse : chaque stratégie dépend de faits observables")
{
    XanaMemory none;
    Situation s = baseSituation();

    // Personne sur le territoire : défense de la tour ou embuscade, rien d'autre n'a de cible.
    auto sc = scoreStrategies(s, none, P);
    CHECK(score(sc, Strategy::Classique) > 0.f);
    CHECK(score(sc, Strategy::Embuscade) > 0.f);
    for (Strategy st : {Strategy::Diversion, Strategy::Encerclement, Strategy::Concentration, Strategy::Interception,
                        Strategy::Repli})
        CHECK(score(sc, st) == 0.f);

    // Aelita escortée de près, encore loin de la tour : la diversion devient possible, d'autant plus que
    // l'escorte est nombreuse.
    s.warriors[Aelita] = view({25.f, 30.f}, 100.f, true);
    s.warriors[Ulrich] = view({27.f, 30.f});
    const float oneEscort = score(scoreStrategies(s, none, P), Strategy::Diversion);
    s.warriors[Yumi] = view({25.f, 33.f});
    s.warriors[Odd] = view({23.f, 29.f});
    sc = scoreStrategies(s, none, P);
    CHECK(oneEscort > 0.f);
    CHECK(score(sc, Strategy::Diversion) > oneEscort);
    CHECK(escortCount(s, P) == 3);
    CHECK(score(sc, Strategy::Encerclement) > 0.f);

    // Un Lyokoguerrier isolé et affaibli : la concentration des forces l'emporte.
    s.warriors[Odd] = view({12.f, 50.f}, 25.f);
    CHECK(vulnerableWarrior(s, P) == Odd);
    CHECK(best(scoreStrategies(s, none, P)) == Strategy::Concentration);

    // Un véhicule occupé : l'interception devient possible.
    s.warriors[Odd] = view({23.f, 29.f});
    s.vehicles[Bike].present = s.vehicles[Bike].occupied = true;
    CHECK(movingVehicle(s) == Bike);
    CHECK(score(scoreStrategies(s, none, P), Strategy::Interception) > 1.f);

    // Forces décimées, renforts disponibles : retraite et regroupement.
    s.monsters = 2;
    CHECK(score(scoreStrategies(s, none, P), Strategy::Repli) > 0.f);
    s.wavesLeft = 0;
    CHECK(score(scoreStrategies(s, none, P), Strategy::Repli) == 0.f);
    // Sans monstre, il n'y a rien à regrouper.
    s.wavesLeft = P.maxWaves;
    s.monsters = 0;
    CHECK(score(scoreStrategies(s, none, P), Strategy::Repli) == 0.f);
}

TEST_CASE("Analyse : Aelita aux portes de la tour, XANA défend sa tour")
{
    XanaMemory none;
    Situation s = baseSituation();
    s.warriors[Aelita] = view({25.f, 30.f}, 100.f, true);
    s.warriors[Ulrich] = view({27.f, 30.f});
    s.warriors[Yumi] = view({25.f, 33.f});
    CHECK(score(scoreStrategies(s, none, P), Strategy::Diversion) > 0.f);
    // Le groupe arrive à 6 cases de la tour : trop tard pour attirer les gardes à l'écart.
    s.warriors[Aelita].pos = {44.f, 30.f};
    s.warriors[Ulrich].pos = {46.f, 30.f};
    s.warriors[Yumi].pos = {44.f, 33.f};
    const auto sc = scoreStrategies(s, none, P);
    CHECK(score(sc, Strategy::Diversion) == 0.f);
    CHECK(best(sc) == Strategy::Classique);
    Situation late = s;
    CHECK(strategyObsolete(Strategy::Diversion, late, P));
}

TEST_CASE("Mémoire limitée : les plus anciennes attaques sont oubliées")
{
    XanaMemory m;
    for (int i = 0; i < P.memorySize + 3; ++i)
        m.record(observed(i < 3 ? 3.f : 0.f, 0.f), P.memorySize);
    CHECK(static_cast<int>(m.records().size()) == P.memorySize);
    CHECK(m.escortTendency() == 0.f); // les trois attaques escortées sont sorties de la mémoire

    // Une attaque sans Lyokoguerrier n'apprend rien sur le joueur.
    XanaMemory n;
    n.record(observed(3.f, 1.f), P.memorySize);
    AttackRecord empty;
    n.record(empty, P.memorySize);
    CHECK(n.escortTendency() == 3.f);
    CHECK(n.vehicleTendency() == 1.f);
}

TEST_CASE("Adaptation progressive : escorte systématique → diversion ; véhicules → interception")
{
    Situation s = baseSituation();
    s.warriors[Aelita] = view({25.f, 30.f}, 100.f, true);
    s.warriors[Ulrich] = view({27.f, 30.f});

    XanaMemory m;
    float previous = score(scoreStrategies(s, m, P), Strategy::Diversion);
    for (int i = 0; i < 3; ++i)
    {
        m.record(observed(3.f, 0.f), P.memorySize);
        const float now = score(scoreStrategies(s, m, P), Strategy::Diversion);
        CHECK(now >= previous); // la tendance se renforce, sans saut (moyenne sur la mémoire)
        previous = now;
    }
    // Progressif : une seule attaque escortée parmi plusieurs pèse moins que trois sur trois.
    XanaMemory mixed;
    mixed.record(observed(3.f, 0.f), P.memorySize);
    mixed.record(observed(0.f, 0.f), P.memorySize);
    mixed.record(observed(0.f, 0.f), P.memorySize);
    CHECK(score(scoreStrategies(s, mixed, P), Strategy::Diversion) < previous);

    // Le joueur vient souvent en véhicule : posture d'interception dès l'ouverture.
    Situation opening = baseSituation();
    XanaMemory riders;
    CHECK(score(scoreStrategies(opening, riders, P), Strategy::Interception) == 0.f);
    for (int i = 0; i < 3; ++i)
        riders.record(observed(0.f, 1.f), P.memorySize);
    CHECK(score(scoreStrategies(opening, riders, P), Strategy::Interception) > 0.f);
    CHECK(score(scoreStrategies(opening, riders, P), Strategy::Embuscade) <
          score(scoreStrategies(opening, XanaMemory{}, P), Strategy::Embuscade));
}

TEST_CASE("Échecs répétés : la stratégie est délaissée sans jamais être exclue")
{
    Situation s = baseSituation();
    s.warriors[Odd] = view({12.f, 50.f}, 25.f);
    s.warriors[Aelita] = view({40.f, 30.f}, 100.f, true);
    XanaMemory m;
    const float fresh = score(scoreStrategies(s, m, P), Strategy::Concentration);
    for (int i = 0; i < P.memorySize; ++i)
    {
        AttackRecord r = observed(0.f, 0.f);
        r.used[static_cast<int>(Strategy::Concentration)] = true;
        r.failed[static_cast<int>(Strategy::Concentration)] = true;
        m.record(r, P.memorySize);
    }
    const float failed = score(scoreStrategies(s, m, P), Strategy::Concentration);
    CHECK(failed < fresh * 0.5f);
    CHECK(failed >= fresh * P.failureFloor - 1e-4f);
    CHECK(best(scoreStrategies(s, m, P)) != Strategy::Concentration);

    // Abandonnée pendant l'attaque en cours : pénalisée elle aussi.
    std::array<bool, StrategyCount> abandoned{};
    abandoned[static_cast<int>(Strategy::Concentration)] = true;
    CHECK(score(scoreStrategies(s, XanaMemory{}, P, -1, abandoned), Strategy::Concentration) < fresh);
}

TEST_CASE("Choix déterministe à graine identique, toujours parmi les meilleures stratégies")
{
    std::array<float, StrategyCount> sc{};
    sc[0] = 1.f;
    sc[1] = 0.95f; // à moins de `jitter` du meilleur : candidat
    sc[2] = 0.5f;  // trop loin : jamais choisi
    Rng a(42), b(42);
    std::map<int, int> seen;
    for (int i = 0; i < 200; ++i)
    {
        const Strategy x = chooseStrategy(sc, a, P);
        CHECK(x == chooseStrategy(sc, b, P));
        ++seen[static_cast<int>(x)];
    }
    CHECK(seen[2] == 0);
    CHECK(seen[0] > 0);
    CHECK(seen[1] > 0);
}

TEST_CASE("Rôles : quotas, défense préservée, affinités des types, pas de comportement unique")
{
    const int Kank = 0, Frelion = 3, Megatank = 4, Tarentule = 5;
    const std::vector<int> types{Kank, Frelion, Megatank, Kank, Tarentule, Frelion};
    for (int st = 0; st < StrategyCount; ++st)
    {
        const auto roles = assignRoles(static_cast<Strategy>(st), types);
        REQUIRE(roles.size() == types.size());
        CHECK(roles == assignRoles(static_cast<Strategy>(st), types)); // déterministe
        if (static_cast<Strategy>(st) != Strategy::Repli)
        {
            CHECK(std::count(roles.begin(), roles.end(), MonsterRole::Defense) >= 1);
            CHECK(std::count(roles.begin(), roles.end(), roles.front()) < static_cast<long>(roles.size()));
        }
        CHECK(std::count(roles.begin(), roles.end(), MonsterRole::Libre) == 0);
    }
    // Interception : les Frelions (volants, rapides) ; défense : Mégatank et Tarentule (lents, portée).
    const auto inter = assignRoles(Strategy::Interception, types);
    CHECK(inter[1] == MonsterRole::Interception);
    CHECK(inter[5] == MonsterRole::Interception);
    const auto classic = assignRoles(Strategy::Classique, types);
    CHECK(classic[2] == MonsterRole::Defense);
    CHECK(classic[4] == MonsterRole::Defense);
    // Diversion : les plus rapides harcèlent.
    const auto div = assignRoles(Strategy::Diversion, types);
    CHECK(div[2] != MonsterRole::Diversion);
}

TEST_CASE("Rôles : un nouveau plan garde autant que possible les rôles en cours")
{
    // Deux Kankrelats identiques : sans historique, l'ordre décide ; avec, chacun garde son rôle.
    const int Kank = 0;
    const std::vector<int> types{Kank, Kank};
    const auto fresh = assignRoles(Strategy::Classique, types);
    std::vector<MonsterRole> swapped{fresh[1], fresh[0]};
    REQUIRE(swapped != fresh);
    CHECK(assignRoles(Strategy::Classique, types, swapped) == swapped);
    // Les quotas de la stratégie restent prioritaires : un rôle sans objet n'est pas conservé.
    const std::vector<MonsterRole> ambush{MonsterRole::Embuscade, MonsterRole::Embuscade};
    const auto roles = assignRoles(Strategy::Classique, types, ambush);
    CHECK(std::count(roles.begin(), roles.end(), MonsterRole::Embuscade) == 0);
}

TEST_CASE("Mémoire : rendement comparé des stratégies, borné et progressif")
{
    Situation s = baseSituation(); // personne : classique et embuscade possibles
    XanaMemory none;
    const auto base = scoreStrategies(s, none, P);

    // L'embuscade a coûté des monstres pour rien, la défense classique a porté ses fruits.
    AttackRecord r = observed(0.f, 0.f);
    r.gain[static_cast<int>(Strategy::Embuscade)] = -60.f;
    r.time[static_cast<int>(Strategy::Embuscade)] = 30.f;
    r.gain[static_cast<int>(Strategy::Classique)] = 90.f;
    r.time[static_cast<int>(Strategy::Classique)] = 30.f;
    XanaMemory m;
    m.record(r, P.memorySize);
    float rate = 0.f;
    REQUIRE(m.rating(Strategy::Embuscade, rate));
    CHECK(rate == doctest::Approx(-2.f));
    CHECK_FALSE(m.rating(Strategy::Diversion, rate)); // jamais employée : pas d'avis
    const auto sc = scoreStrategies(s, m, P);
    CHECK(score(sc, Strategy::Embuscade) < score(base, Strategy::Embuscade));
    CHECK(score(sc, Strategy::Classique) > score(base, Strategy::Classique));
    // Facteur borné : jamais d'exclusion ni d'emballement.
    CHECK(score(sc, Strategy::Embuscade) >= score(base, Strategy::Embuscade) * P.ratingMin - 1e-4f);
    CHECK(score(sc, Strategy::Classique) <= score(base, Strategy::Classique) * P.ratingMax * 1.1f + 1e-4f);
}

TEST_CASE("Embuscade engagée : elle se juge sur son efficacité, pas sur la position des Lyokoguerriers")
{
    Situation s = baseSituation();
    s.warriors[Ulrich] = view({46.f, 30.f}); // près de la tour
    CHECK(strategyObsolete(Strategy::Embuscade, s, P));
    s.ambushSprung = true;
    CHECK_FALSE(strategyObsolete(Strategy::Embuscade, s, P));
}

// ---------------------------------------------------------------------------
// Dans la simulation
// ---------------------------------------------------------------------------

TEST_CASE("Ouverture : stratégie choisie, rôles distribués, journal de diagnostic")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(2);
    REQUIRE(sim.xanaJournal().size() >= 2);
    CHECK(sim.xanaJournal().front().find("ouverture") != std::string::npos);
    CHECK(monstersWith(sim, MonsterRole::Libre) == 0);
    CHECK(monstersWith(sim, MonsterRole::Defense) >= 1);
    // Les intentions de XANA ne passent jamais par le journal du pupitre.
    for (const auto& [k, s] : w.logs)
    {
        CHECK(s.find("embuscade") == std::string::npos);
        CHECK(s.find("stratégie") == std::string::npos);
    }
    // Un monstre posé hors attaque garde le comportement historique.
    const int id = sim.debugSpawn(MonsterType::Blok, 0, sim.sector(0).arrival());
    CHECK(sim.monster(id)->role == MonsterRole::Libre);
}

TEST_CASE("Apparitions : jamais sous le nez des Lyokoguerriers, renforts limités et espacés")
{
    for (std::uint32_t seed : {7u, 21u})
    {
        TestWorld w(seed);
        auto& sim = w.sim;
        const int sector = 1;
        const Vec2i tower = sim.sector(sector).towers()[0].cell;
        // L'équipe campe déjà à proximité quand l'attaque se déclenche.
        for (int i = 1; i < 4; ++i)
            sim.debugPlace(i, sector, sim.sector(sector).nearestWalkable({tower.x + 2 * i, tower.y}));
        sim.forceAttack(sector);
        auto checkFar = [&](std::size_t from)
        {
            for (std::size_t k = from; k < sim.monsters().size(); ++k)
                for (const auto& wr : sim.warriors())
                    if (wr.state == WState::Lyoko && wr.sector == sector)
                        CHECK(util::dist(wr.pos, sim.monsters()[k].pos) >= P.minSpawnDistance - 0.75f);
        };
        checkFar(0);
        float lastWave = 0.f;
        int waves = 0;
        for (int step = 0; step < 4 * 200 && sim.attack().active; ++step)
        {
            for (auto& wr : sim.warriors())
                wr.lp = 100.f; // personne ne tombe : l'attaque dure
            const std::size_t before = sim.monsters().size();
            w.run(0.25f, 0.25f);
            if (sim.monsters().size() > before)
            {
                ++waves;
                if (waves > 1)
                    CHECK(sim.attack().elapsed - lastWave >= P.reinforceInterval - 0.5f);
                lastWave = sim.attack().elapsed;
                checkFar(before);
            }
            CHECK(static_cast<int>(sim.monsters().size()) <= P.maxMonsters);
        }
        CHECK(waves <= P.maxWaves);
        CHECK(sim.xana().waves <= P.maxWaves);
    }
}

TEST_CASE("Révision : premier contact, persistance minimale, abandon d'une stratégie inefficace, changements limités")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(0);
    sim.debugPlace(Ulrich, 0, sim.sector(0).arrival());
    w.run(P.reviewInterval + 0.1f);
    CHECK(sim.xana().sighted);
    CHECK(sim.xana().switches == 0); // le premier contact n'est pas un changement de plan

    // Bilan désastreux, mais trop tôt : XANA persiste.
    sim.debugXanaStrategy(Strategy::Classique);
    sim.debugXana().monstersLost = 5;
    w.run(P.reviewInterval + 0.1f);
    CHECK(sim.xana().strategy == Strategy::Classique);

    // Après `minDwell`, la stratégie inefficace est abandonnée (et retenue comme telle).
    sim.debugXanaStrategy(Strategy::Classique);
    for (float t = 0.f; t < P.minDwell + P.reviewInterval + 0.5f; t += 0.5f)
    {
        sim.debugXana().monstersLost = 5;
        sim.debugXana().damageDealt = 0.f;
        for (auto& wr : sim.warriors())
            wr.lp = 100.f;
        w.run(0.5f, 0.5f);
    }
    CHECK(sim.xana().abandoned[static_cast<int>(Strategy::Classique)]);
    CHECK(sim.xana().record.failed[static_cast<int>(Strategy::Classique)]);
    bool noted = false;
    for (const auto& l : sim.xanaJournal())
        noted = noted || l.find("inefficace") != std::string::npos;
    CHECK(noted);

    // Quoi qu'il arrive, jamais plus de `maxSwitches` changements par attaque.
    for (int i = 0; i < 60 && sim.attack().active; ++i)
    {
        sim.debugXana().monstersLost = 5;
        for (auto& wr : sim.warriors())
            wr.lp = 100.f;
        w.run(2.f, 0.25f);
        CHECK(sim.xana().switches <= P.maxSwitches);
    }
}

TEST_CASE("Mémoire : chaque attaque terminée est retenue, avec l'escorte et les véhicules observés")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    const Vec2i a = sim.sector(1).arrival();
    for (int i = 0; i < 4; ++i)
        sim.debugPlace(i, 1, a);
    w.run(P.reviewInterval * 3.f);
    // Fin de l'attaque : Aelita désactive la tour.
    sim.debugPlace(Aelita, 1, sim.sector(1).towers()[sim.attack().tower].cell);
    w.run(0.1f);
    REQUIRE(sim.enterCode());
    w.run(Simulation::CodeDuration + 0.2f);
    REQUIRE_FALSE(sim.attack().active);
    REQUIRE(sim.xanaMemory().records().size() == 1);
    const AttackRecord& r = sim.xanaMemory().records().back();
    CHECK(r.observed);
    CHECK_FALSE(r.xanaWon);
    CHECK(r.escort > 2.f); // les quatre groupés : trois gardes autour d'Aelita
    CHECK(r.failed[static_cast<int>(sim.xana().strategy)]);
}

TEST_CASE("Tactique : cibles réparties, jamais tous sur le même Lyokoguerrier")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(2);
    const Vec2i spot = sim.sector(2).nearestWalkable(sim.sector(2).arrival());
    sim.debugPlace(Ulrich, 2, spot);
    sim.debugPlace(Odd, 2, sim.sector(2).nearestWalkable({spot.x + 2, spot.y}));
    for (int i = 0; i < 6; ++i)
        sim.debugSpawn(MonsterType::Kankrelat, 2, sim.sector(2).randomWalkableNear(sim.rng(), spot, 3.f, 5.f));
    sim.debugXanaStrategy(Strategy::Classique);
    sim.debugXana().sighted = true;
    for (auto& m : sim.debugMonsters())
        if (m.sector == 2)
            m.role = MonsterRole::Assaut;
    bool both = false;
    for (int i = 0; i < 60; ++i)
    {
        for (auto& wr : sim.warriors())
            wr.lp = 100.f;
        w.run(1.f / 30.f, 1.f / 30.f);
        std::array<int, 4> load{};
        for (const auto& m : sim.monsters())
            if (m.target >= 0)
                ++load[m.target];
        for (int k = 0; k < 4; ++k)
            CHECK(load[k] <= P.maxPerTarget);
        both = both || (load[Ulrich] > 0 && load[Odd] > 0);
    }
    CHECK(both);
}

TEST_CASE("Embuscade : postés hors du passage, signalée par un Lyokoguerrier, déclenchée à portée")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    sim.debugPlace(Yumi, 1, sim.sector(1).arrival());
    sim.debugXanaStrategy(Strategy::Embuscade);
    sim.debugXana().sighted = true;
    REQUIRE(monstersWith(sim, MonsterRole::Embuscade) >= 1);
    // Les guetteurs rejoignent leurs postes sans attaquer Yumi, restée loin.
    w.run(8.f);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Embuscade)
        {
            CHECK_FALSE(m.triggered);
            CHECK(util::dist(m.pos, sim.warriors()[Yumi].pos) > P.ambushTrigger);
        }
    // Yumi s'approche d'un guetteur : il l'aperçoit, puis l'embuscade se déclenche.
    const Monster* lurker = nullptr;
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Embuscade)
            lurker = &m;
    REQUIRE(lurker);
    const Vec2i post = lurker->post;
    const int id = lurker->id;
    sim.debugPlace(Yumi, 1, sim.sector(1).randomWalkableNear(sim.rng(), post, P.ambushTrigger + 2.f, P.spotRange - 2.f));
    w.run(1.f);
    sim.debugPlace(Yumi, 1, sim.sector(1).randomWalkableNear(sim.rng(), post, 1.f, 3.f));
    w.run(1.f);
    REQUIRE(sim.monster(id));
    CHECK(sim.monster(id)->role == MonsterRole::Embuscade);
    CHECK(sim.monster(id)->triggered);
}

TEST_CASE("Interception : les monstres coupent la route du véhicule et le prennent pour cible")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    const Vec2i a = sim.sector(sector).arrival();
    sim.debugPlace(Ulrich, sector, a);
    sim.debugPlaceVehicle(Bike, sector, a);
    sim.debugBoard(Ulrich, Bike);
    sim.debugXanaStrategy(Strategy::Interception);
    sim.debugXana().sighted = true;
    REQUIRE(monstersWith(sim, MonsterRole::Interception) >= 1);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Interception)
            CHECK(m.focusVehicle == Bike);
    bool aimed = false;
    for (int i = 0; i < 40 * 30 && !aimed; ++i)
    {
        sim.warriors()[Ulrich].lp = 100.f;
        w.run(1.f / 30.f, 1.f / 30.f);
        for (const auto& m : sim.monsters())
            aimed = aimed || (m.role == MonsterRole::Interception && m.targetVehicle == Bike);
    }
    CHECK(aimed);
}

TEST_CASE("Concentration : les poursuivants traquent le Lyokoguerrier isolé et affaibli")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 3;
    sim.forceAttack(sector);
    const auto [nearCell, farCell] = w.farCells(sector, 30.f);
    sim.debugPlace(Aelita, sector, nearCell);
    sim.debugPlace(Ulrich, sector, nearCell);
    sim.debugPlace(Odd, sector, farCell);
    sim.warriors()[Odd].lp = 30.f;
    sim.debugXanaStrategy(Strategy::Concentration);
    sim.debugXana().sighted = true;
    REQUIRE(monstersWith(sim, MonsterRole::Poursuite) >= 1);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Poursuite)
            CHECK(m.focus == Odd);
    // Ils prennent le chemin d'Odd, pas celui du groupe.
    float before = 0.f;
    int n = 0;
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Poursuite)
        {
            before += util::dist(m.pos, sim.warriors()[Odd].pos);
            ++n;
        }
    for (int i = 0; i < 5 * 30; ++i)
    {
        sim.warriors()[Odd].lp = 30.f;
        w.run(1.f / 30.f, 1.f / 30.f);
    }
    float after = 0.f;
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Poursuite)
            after += util::dist(m.pos, sim.warriors()[Odd].pos);
    CHECK(after < before);
}

TEST_CASE("Défense : les gardes ne quittent pas le périmètre de la tour pour une cible lointaine")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    sim.debugXanaStrategy(Strategy::Classique);
    const auto [a, b] = w.farCells(sector, 25.f);
    const Vec2f tower = towerPos(sim);
    const Vec2i far = util::dist(util::center(a), tower) > util::dist(util::center(b), tower) ? a : b;
    sim.debugPlace(Ulrich, sector, far);
    w.run(10.f);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Defense)
            CHECK(util::dist(m.pos, tower) <= P.defendLeash + monsterSpec(m.type).range + 1.f);
}

TEST_CASE("Encerclement : places réparties autour du groupe, assaut coordonné, signalement")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    const Vec2i spot = sim.sector(sector).arrival();
    sim.debugPlace(Ulrich, sector, spot);
    sim.debugPlace(Yumi, sector, spot);
    for (int i = 0; i < 4; ++i)
        sim.debugSpawn(MonsterType::Kankrelat, sector,
                       sim.sector(sector).randomWalkableNear(sim.rng(), spot, 14.f, 18.f));
    sim.debugXanaStrategy(Strategy::Encerclement);
    sim.debugXana().sighted = true;
    std::vector<int> slots;
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Encerclement)
            slots.push_back(m.slot);
    REQUIRE(slots.size() >= 3);
    std::sort(slots.begin(), slots.end());
    CHECK(std::adjacent_find(slots.begin(), slots.end()) == slots.end()); // une place chacun
    bool go = false;
    for (int i = 0; i < 30 * (static_cast<int>(P.coordinateTimeout) + 2) && !go; ++i)
    {
        for (auto& wr : sim.warriors())
            wr.lp = 100.f;
        w.run(1.f / 30.f, 1.f / 30.f);
        go = sim.xana().go;
    }
    CHECK(go); // au plus tard après le délai : jamais d'attente indéfinie
}

TEST_CASE("Repli : regroupement au point de ralliement, signalé, puis réévaluation")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 2;
    sim.forceAttack(sector);
    sim.debugXanaStrategy(Strategy::Repli);
    REQUIRE(monstersWith(sim, MonsterRole::Regroupement) >= 1);
    const Vec2i rally = sim.xana().rally;
    w.run(P.regroupTime - 1.5f);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Regroupement)
            CHECK(util::dist(m.pos, util::center(rally)) < 6.f);
    // Un Lyokoguerrier qui voit le rassemblement le signale.
    sim.debugPlace(Odd, sector, sim.sector(sector).randomWalkableNear(sim.rng(), rally, 8.f, 12.f));
    w.run(1.f);
    CHECK(w.spoke(Odd));
    // Le regroupement ne dure pas indéfiniment : une fois Odd parti, XANA réévalue.
    sim.devirtualize({Odd});
    w.run(P.regroupTime + P.reviewInterval);
    CHECK(sim.xana().strategy != Strategy::Repli);
}

TEST_CASE("Diversion : les harceleurs visent les gardes d'Aelita, pas Aelita")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    const Vec2i spot = sim.sector(sector).arrival();
    sim.debugPlace(Aelita, sector, spot);
    sim.debugPlace(Ulrich, sector, spot);
    sim.debugPlace(Yumi, sector, spot);
    sim.debugXanaStrategy(Strategy::Diversion);
    sim.debugXana().sighted = true;
    REQUIRE(monstersWith(sim, MonsterRole::Diversion) >= 1);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Diversion)
            CHECK((m.focus == Ulrich || m.focus == Yumi));
    for (int i = 0; i < 20 * 30; ++i)
    {
        for (auto& wr : sim.warriors())
            wr.lp = 100.f;
        w.run(1.f / 30.f, 1.f / 30.f);
        for (const auto& m : sim.monsters())
            if (m.role == MonsterRole::Diversion)
                CHECK(m.target != Aelita);
    }
}

TEST_CASE("Signalement d'un changement de comportement")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    const Vec2i tower = sim.sector(1).towers()[sim.attack().tower].cell;
    sim.debugPlace(Ulrich, 1, sim.sector(1).randomWalkableNear(sim.rng(), tower, 12.f, 15.f));
    sim.debugXana().changed = true;
    w.run(1.f);
    CHECK(w.spoke(Ulrich));
    CHECK_FALSE(sim.xana().changed);
}

TEST_CASE("Déterminisme : même graine, mêmes décisions de XANA")
{
    auto play = [](std::uint32_t seed)
    {
        TestWorld w(seed);
        auto& sim = w.sim;
        std::vector<std::string> journal;
        for (int round = 0; round < 2; ++round)
        {
            sim.forceAttack(round + 1);
            sim.requestTransfer({Ulrich, Yumi, Odd, Aelita}, round + 1, true);
            w.run(60.f, 0.05f);
            journal.insert(journal.end(), sim.xanaJournal().begin(), sim.xanaJournal().end());
            sim.devirtualize({Aelita, Ulrich, Yumi, Odd});
            w.run(3.f, 0.05f);
            if (sim.attack().active)
                sim.debugXana(); // l'attaque continue : on enchaîne quand même
        }
        return journal;
    };
    const auto a = play(11), b = play(11);
    CHECK(a == b);
    CHECK_FALSE(a.empty());
}

// --- Non-régression (revue Codex de la PR #7) ---

TEST_CASE("Repli expiré : jamais reconduit, même s'il reste le mieux noté")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 2;
    sim.forceAttack(sector);
    // Deux survivants sur six, renforts disponibles, un guerrier en pleine forme : le repli reste bien noté.
    auto& ms = sim.debugMonsters();
    int alive = 0;
    for (auto& m : ms)
        if (m.sector == sector && ++alive > 2)
            m.hp = 0.f;
    sim.debugXana().initialMonsters = 6;
    sim.debugPlace(Odd, sector, nearTower(sim, 4.f, 8.f));
    sim.debugXana().sighted = true;
    sim.debugXanaStrategy(Strategy::Repli);
    const Situation s = sim.perceive();
    REQUIRE(score(scoreStrategies(s, sim.xanaMemory(), P, static_cast<int>(Strategy::Repli), {}), Strategy::Repli) > 0.f);
    for (int i = 0; i < 30 * static_cast<int>(P.regroupTime + 2 * P.reviewInterval); ++i)
    {
        sim.warriors()[Odd].lp = 100.f;
        for (auto& m : sim.debugMonsters())
            if (m.hp > 0.f)
                m.hp = 1e6f; // les survivants tiennent : le repli reste bien noté jusqu'au bout
        w.run(1.f / 30.f, 1.f / 30.f);
    }
    CHECK(sim.xana().strategy != Strategy::Repli);
    CHECK(sim.perceive().monsters == 2);
}

TEST_CASE("Stratégie inefficace reconduite : l'intervalle écoulé est versé à la mémoire")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 2;
    sim.forceAttack(sector);
    sim.debugPlace(Odd, sector, nearTower(sim, 4.f, 8.f));
    sim.debugXana().sighted = true;
    sim.debugXanaStrategy(Strategy::Classique);
    // Seule option possible (aucun renfort, aucune autre stratégie applicable) et bilan négatif.
    sim.debugXana().waves = P.maxWaves;
    sim.debugXana().strategyTime = P.minDwell;
    sim.debugXana().monstersLost = 1;
    sim.debugXana().reviewTimer = 0.f;
    for (auto& m : sim.debugMonsters())
        m.stun = 5.f; // pas de dégâts pendant la révision
    w.run(1.f / 30.f, 1.f / 30.f);
    const auto& r = sim.xana().record;
    const int c = static_cast<int>(Strategy::Classique);
    if (sim.xana().strategy == Strategy::Classique)
    {
        CHECK(r.time[c] >= P.minDwell);
        CHECK(r.gain[c] <= -P.lossWeight + 1e-3f);
    }
    else // XANA a changé de plan : adoptStrategy a fait le même versement
        CHECK(r.time[c] >= P.minDwell);
}

TEST_CASE("Un véhicule abandonné reste une cible pour les monstres engagés par XANA")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 3;
    sim.forceAttack(sector);
    const Vec2i a = sim.sector(sector).arrival();
    sim.debugPlaceVehicle(Bike, sector, a);
    sim.debugSpawn(MonsterType::Blok, sector, sim.sector(sector).randomWalkableNear(sim.rng(), a, 3.f, 5.f));
    sim.debugXanaReplan();
    REQUIRE(sim.monsters().back().role != MonsterRole::Libre);
    REQUIRE(w.runUntil([&] { return sim.vehicle(Bike).hp < sim.vehicle(Bike).spec().maxHp; }, 30.f));
}

TEST_CASE("Encerclement : après une perte, les survivants gardent des places distinctes et régulières")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    const Vec2i spot = sim.sector(sector).arrival();
    sim.debugPlace(Ulrich, sector, spot);
    sim.debugPlace(Yumi, sector, spot);
    for (int i = 0; i < 4; ++i)
        sim.debugSpawn(MonsterType::Kankrelat, sector, sim.sector(sector).randomWalkableNear(sim.rng(), spot, 14.f, 18.f));
    sim.debugXanaStrategy(Strategy::Encerclement);
    std::vector<Monster*> enc;
    for (auto& m : sim.debugMonsters())
        if (m.role == MonsterRole::Encerclement)
            enc.push_back(&m);
    REQUIRE(enc.size() >= 3);
    std::sort(enc.begin(), enc.end(), [](Monster* a, Monster* b) { return a->slot < b->slot; });
    enc[1]->hp = 0.f; // un encercleur tombe pendant la formation
    std::vector<Vec2i> places;
    for (Monster* m : enc)
        if (m->hp > 0.f)
            places.push_back(sim.encirclePlace(*m));
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t j = i + 1; j < places.size(); ++j)
            CHECK(places[i] != places[j]);
}

TEST_CASE("Concentration : la cible disparue, les poursuivants reprennent la proie vulnérable du moment")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 3;
    sim.forceAttack(sector);
    const auto [nearCell, farCell] = w.farCells(sector, 30.f);
    sim.debugPlace(Aelita, sector, nearCell);
    sim.debugPlace(Ulrich, sector, nearCell);
    sim.debugPlace(Odd, sector, farCell);
    sim.warriors()[Odd].lp = 30.f;
    sim.debugXanaStrategy(Strategy::Concentration);
    sim.debugXana().sighted = true;
    REQUIRE(monstersWith(sim, MonsterRole::Poursuite) >= 1);
    // Odd quitte Lyoko ; c'est maintenant Ulrich, affaibli, qui est la proie (Concentration reste valable).
    sim.devirtualize({Odd});
    sim.warriors()[Ulrich].lp = 30.f;
    w.run(1.f / 30.f, 1.f / 30.f);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Poursuite)
            CHECK(m.focus == Ulrich);
}

TEST_CASE("Défense : en regagnant son poste, un défenseur riposte à bout portant")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 2;
    sim.forceAttack(sector);
    sim.debugXanaStrategy(Strategy::Classique);
    Monster* def = nullptr;
    for (auto& m : sim.debugMonsters())
        if (m.role == MonsterRole::Defense)
            def = &m;
    REQUIRE(def != nullptr);
    // Le défenseur est loin du périmètre de la tour ; Yumi l'attaque au contact.
    const Vec2i far = nearTower(sim, P.defendLeash + 8.f, P.defendLeash + 14.f);
    def->pos = util::center(far);
    def->path.clear();
    def->pathGoal = {-1, -1};
    sim.debugPlace(Yumi, sector, far);
    sim.debugXana().sighted = true;
    w.run(1.f / 30.f, 1.f / 30.f);
    CHECK(def->target == Yumi);
}

TEST_CASE("Interception : le véhicule visé disparu, les intercepteurs reprennent l'appareil occupé restant")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    const Vec2i a = sim.sector(sector).arrival();
    sim.debugPlace(Ulrich, sector, a);
    sim.debugPlace(Odd, sector, a);
    sim.debugPlaceVehicle(Bike, sector, a);
    sim.debugPlaceVehicle(Board, sector, a);
    sim.debugBoard(Ulrich, Bike);
    sim.debugBoard(Odd, Board);
    sim.debugXanaStrategy(Strategy::Interception);
    sim.debugXana().sighted = true;
    REQUIRE(monstersWith(sim, MonsterRole::Interception) >= 1);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Interception)
            REQUIRE(m.focusVehicle == Bike);
    // L'Overbike est détruit ; l'Overboard d'Odd reste en jeu (l'interception garde son objet).
    sim.debugHitVehicle(Bike, 1e6f);
    REQUIRE(sim.vehicle(Bike).state != VehicleState::Actif);
    w.run(1.f / 30.f, 1.f / 30.f);
    for (const auto& m : sim.monsters())
        if (m.role == MonsterRole::Interception)
            CHECK(m.focusVehicle == Board);
}
