#include "Helpers.hpp"

#include <doctest/doctest.h>

namespace
{
constexpr int Aelita = 0, Ulrich = 1, Yumi = 2, Odd = 3;
}

TEST_CASE("Procédure de virtualisation et scanners")
{
    TestWorld w;
    auto& sim = w.sim;

    sim.requestTransfer({Ulrich, Yumi, Odd, Aelita}, 1, true);
    // Trois scanners seulement : Aelita attend son tour.
    CHECK(sim.warriors()[Ulrich].state == WState::Transfert);
    CHECK(sim.warriors()[Aelita].state == WState::Attente);
    int used = 0;
    for (int s : sim.scanners())
        used += s >= 0;
    CHECK(used == 3);

    const float pipeline = Simulation::TransferTime + Simulation::ScannerTime + Simulation::VirtualizationTime;
    w.run(pipeline + 0.1f);
    CHECK(sim.warriors()[Ulrich].state == WState::Lyoko);
    CHECK(sim.warriors()[Ulrich].sector == 1);
    CHECK(sim.sector(1).walkable(util::cellOf(sim.warriors()[Ulrich].pos)));
    CHECK(sim.warriors()[Aelita].state != WState::Attente); // un scanner s'est libéré

    w.run(pipeline + 0.1f);
    for (const auto& war : sim.warriors())
        CHECK(war.state == WState::Lyoko);

    sim.devirtualize({Odd});
    CHECK(sim.warriors()[Odd].state == WState::Devirtualisation);
    w.run(Simulation::DevirtualizationTime + 0.1f);
    CHECK(sim.warriors()[Odd].state == WState::Terre);
    CHECK(sim.warriors()[Odd].lp == 100.f);
}

TEST_CASE("Transfert pas à pas")
{
    TestWorld w;
    w.sim.requestTransfer({Yumi}, 2, false);
    w.run(Simulation::TransferTime + 2.f);
    CHECK(w.sim.warriors()[Yumi].state == WState::Scanner); // attend l'ordre
    w.sim.virtualizeReady(3);
    w.run(Simulation::VirtualizationTime + 0.2f);
    CHECK(w.sim.warriors()[Yumi].state == WState::Lyoko);
    CHECK(w.sim.warriors()[Yumi].sector == 3);
}

TEST_CASE("Superscan, code Lyoko et retour vers le passé")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(2);
    REQUIRE(sim.attack().active);
    CHECK_FALSE(sim.attack().located);

    CHECK_FALSE(sim.returnToPast()); // refusé tant que la tour est activée
    CHECK_FALSE(sim.enterCode());    // Aelita n'est pas sur Lyoko

    sim.startScan();
    w.run(Simulation::ScanDuration + 0.1f);
    CHECK(sim.attack().located);
    CHECK_FALSE(sim.scan().running);

    // Aelita placée directement dans la tour activée.
    const Vec2i tower = sim.sector(2).towers()[sim.attack().tower].cell;
    sim.debugPlace(Aelita, 2, tower);
    w.run(0.1f);
    REQUIRE(sim.warriors()[Aelita].inTower);
    CHECK(sim.enterCode());
    w.run(Simulation::CodeDuration + 0.1f);
    CHECK_FALSE(sim.attack().active);
    CHECK(sim.attacksFoiled() == 1);
    CHECK(sim.sector(2).towers()[sim.attack().tower].state == TowerState::Liberee);

    CHECK(sim.returnToPast());
    CHECK(sim.returnsToPast() == 1);
    CHECK(sim.warriors()[Aelita].state == WState::Terre);
    CHECK_FALSE(sim.returnToPast()); // une seule fois par attaque
}

TEST_CASE("XANA l'emporte si l'attaque dure trop")
{
    TestWorld w;
    w.sim.forceAttack(0);
    w.sim.debugPlace(Odd, 0, w.sim.sector(0).arrival());
    w.run(Simulation::DangerDuration + 1.f, 0.05f);
    CHECK(w.sim.returnsToPast() == 1);
    CHECK_FALSE(w.sim.attack().active);
    CHECK(w.sim.warriors()[Odd].state == WState::Terre);
}

TEST_CASE("Ordre de déplacement")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(1);
    sim.debugPlace(Ulrich, 1, from);

    CHECK(sim.order(Ulrich, {OrderType::Move, to}) == OrderResult::Accepted);
    CHECK(w.spoke(Ulrich)); // accusé de réception
    CHECK(w.runUntil([&] { return util::cellOf(sim.warriors()[Ulrich].pos) == to; }, 30.f));
    w.run(0.5f);
    // Arrivé : il tient la position.
    CHECK(sim.warriors()[Ulrich].order.type == OrderType::Defend);
    CHECK(sim.warriors()[Ulrich].order.cell == to);
}

TEST_CASE("Ordres impossibles")
{
    TestWorld w;
    auto& sim = w.sim;

    // Pas sur Lyoko.
    CHECK(sim.order(Odd, {OrderType::Move, {10, 10}}) == OrderResult::Refused);

    sim.debugPlace(Odd, 0, sim.sector(0).arrival());
    // Dans la mer numérique : refus avec une réplique.
    w.lines.clear();
    CHECK(sim.order(Odd, {OrderType::Move, w.voidCell(0)}) == OrderResult::Refused);
    CHECK(w.spoke(Odd));
    // Hors limites.
    CHECK(sim.order(Odd, {OrderType::Move, {500, 3}}) == OrderResult::Refused);
    // Tour inexistante.
    CHECK(sim.order(Odd, {OrderType::Tower, {-1, -1}, 42}) == OrderResult::Refused);
    // Monstre sur un autre territoire.
    const int m = sim.debugSpawn(MonsterType::Blok, 1, sim.sector(1).arrival());
    Order attack;
    attack.type = OrderType::Attack;
    attack.monster = m;
    CHECK(sim.order(Odd, attack) == OrderResult::Refused);
    // Escorter quelqu'un qui n'est pas virtualisé.
    Order escort;
    escort.type = OrderType::Escort;
    escort.ally = Aelita;
    CHECK(sim.order(Odd, escort) == OrderResult::Refused);
    CHECK(sim.warriors()[Odd].order.type == OrderType::Auto);
}

TEST_CASE("Ordre d'attaque")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(0, 12.f);
    sim.debugPlace(Ulrich, 0, from);
    const int id = sim.debugSpawn(MonsterType::Kankrelat, 0, to);

    Order o;
    o.type = OrderType::Attack;
    o.monster = id;
    CHECK(sim.order(Ulrich, o) != OrderResult::Refused);
    CHECK(w.runUntil([&] { return sim.monster(id) == nullptr; }, 40.f));
    w.run(0.1f);
    CHECK(sim.warriors()[Ulrich].order.type == OrderType::Auto); // cible détruite
    CHECK(sim.warriors()[Ulrich].state == WState::Lyoko);
}

TEST_CASE("Envoyer Aelita au combat déclenche une protestation")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.debugPlace(Aelita, 0, sim.sector(0).arrival());
    sim.debugPlace(Yumi, 0, sim.sector(0).arrival());
    const int id = sim.debugSpawn(MonsterType::Megatank, 0, sim.sector(0).towers()[0].cell);
    Order o;
    o.type = OrderType::Attack;
    o.monster = id;
    CHECK(sim.order(Aelita, o) == OrderResult::AcceptedRisky);
    // Yumi ou Ulrich (voire Odd) rappelle le danger.
    CHECK((w.spoke(Yumi) || w.spoke(Ulrich) || w.spoke(Odd)));
}

TEST_CASE("Ordre suicidaire pour un combattant affaibli")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(2, 15.f);
    sim.debugPlace(Odd, 2, from);
    sim.warriors()[Odd].lp = 20.f;
    for (int i = 0; i < 3; ++i)
        sim.debugSpawn(MonsterType::Megatank, 2, to);
    CHECK(sim.order(Odd, {OrderType::Move, to}) == OrderResult::AcceptedRisky);
    CHECK((w.spoke(Yumi) || w.spoke(Ulrich)));
    CHECK(w.logged("risqué"));
}

TEST_CASE("Repli en laissant Aelita exposée")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(1, 15.f);
    sim.debugPlace(Aelita, 1, to);
    sim.debugPlace(Ulrich, 1, to);
    sim.debugSpawn(MonsterType::Krabe, 1, sim.sector(1).nearestWalkable({to.x + 3, to.y}));
    Order retreat;
    retreat.type = OrderType::Retreat;
    CHECK(sim.order(Ulrich, retreat) == OrderResult::AcceptedRisky);
    CHECK(w.logged("Aelita reste exposée"));
}

TEST_CASE("Repli vers le point d'arrivée")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(3, 15.f);
    sim.debugPlace(Yumi, 3, to);
    Order retreat;
    retreat.type = OrderType::Retreat;
    sim.order(Yumi, retreat);
    CHECK(w.runUntil([&] { return sim.warriors()[Yumi].order.type == OrderType::Defend; }, 40.f));
    CHECK(util::dist(sim.warriors()[Yumi].pos, util::center(sim.sector(3).arrival())) < 1.f);
}

TEST_CASE("Escorte : suit le coéquipier")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(0, 20.f);
    sim.debugPlace(Aelita, 0, from);
    sim.debugPlace(Ulrich, 0, from);
    Order escort;
    escort.type = OrderType::Escort;
    escort.ally = Aelita;
    CHECK(sim.order(Ulrich, escort) == OrderResult::Accepted);
    sim.order(Aelita, {OrderType::Move, to});
    w.runUntil([&] { return util::cellOf(sim.warriors()[Aelita].pos) == to; }, 40.f);
    w.run(3.f);
    CHECK(util::dist(sim.warriors()[Ulrich].pos, sim.warriors()[Aelita].pos) <= 3.5f);
}

TEST_CASE("Défense d'une position")
{
    TestWorld w;
    auto& sim = w.sim;
    const auto [from, to] = w.farCells(1, 10.f);
    sim.debugPlace(Odd, 1, from);
    Order d;
    d.type = OrderType::Defend;
    d.cell = from;
    CHECK(sim.order(Odd, d) == OrderResult::Accepted);
    const int id = sim.debugSpawn(MonsterType::Kankrelat, 1, sim.sector(1).nearestWalkable({from.x + 4, from.y}));
    CHECK(w.runUntil([&] { return sim.monster(id) == nullptr; }, 30.f));
    w.run(5.f);
    CHECK(util::dist(sim.warriors()[Odd].pos, util::center(from)) < 1.f); // revenu à son poste
}

TEST_CASE("Capacités spécifiques")
{
    TestWorld w;
    auto& sim = w.sim;
    const Vec2i a = sim.sector(0).arrival();

    SUBCASE("Supersprint d'Ulrich : plus rapide, puis recharge")
    {
        const auto [from, to] = w.farCells(0, 25.f);
        sim.debugPlace(Ulrich, 0, from);
        sim.order(Ulrich, {OrderType::Move, to});
        w.run(1.f);
        const float normal = util::dist(sim.warriors()[Ulrich].pos, util::center(from));
        sim.debugPlace(Ulrich, 0, from);
        sim.order(Ulrich, {OrderType::Move, to});
        CHECK(sim.useAbility(Ulrich));
        w.run(1.f);
        const float sprint = util::dist(sim.warriors()[Ulrich].pos, util::center(from));
        CHECK(sprint > normal * 1.5f);
        CHECK_FALSE(sim.useAbility(Ulrich)); // en recharge
    }
    SUBCASE("Bouclier d'Odd : aucun dégât")
    {
        sim.debugPlace(Odd, 0, a);
        sim.debugSpawn(MonsterType::Tarentule, 0, sim.sector(0).nearestWalkable({a.x + 2, a.y}));
        CHECK(sim.useAbility(Odd));
        w.run(4.5f);
        CHECK(sim.warriors()[Odd].lp == 100.f);
    }
    SUBCASE("Télékinésie de Yumi : repousse et étourdit")
    {
        sim.debugPlace(Yumi, 0, a);
        const int id = sim.debugSpawn(MonsterType::Megatank, 0, sim.sector(0).nearestWalkable({a.x + 2, a.y}));
        const float before = util::dist(sim.monster(id)->pos, sim.warriors()[Yumi].pos);
        CHECK(sim.useAbility(Yumi));
        REQUIRE(sim.monster(id) != nullptr);
        CHECK(sim.monster(id)->stun > 0.f);
        CHECK(sim.monster(id)->hp < monsterSpec(MonsterType::Megatank).hp);
        CHECK(util::dist(sim.monster(id)->pos, sim.warriors()[Yumi].pos) >= before);
    }
    SUBCASE("Ailes d'Aelita : survole le vide puis atterrit")
    {
        sim.debugPlace(Aelita, 0, a);
        CHECK(sim.useAbility(Aelita));
        w.run(7.f);
        CHECK(sim.sector(0).walkable(util::cellOf(sim.warriors()[Aelita].pos)));
    }
    SUBCASE("Impossible hors de Lyoko")
    {
        CHECK_FALSE(sim.useAbility(Yumi));
    }
}

TEST_CASE("Comportement autonome : Aelita rejoint la tour activée")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    sim.startScan();
    w.run(Simulation::ScanDuration + 0.1f);
    REQUIRE(sim.attack().located);
    sim.debugPlace(Aelita, 1, sim.sector(1).arrival());
    sim.debugPlace(Ulrich, 1, sim.sector(1).arrival());
    sim.debugPlace(Yumi, 1, sim.sector(1).arrival());
    sim.debugPlace(Odd, 1, sim.sector(1).arrival());
    // Sans aucun ordre, l'équipe nettoie la zone et Aelita entre dans la tour.
    CHECK(w.runUntil([&] { return sim.warriors()[Aelita].inTower; }, 150.f));
    CHECK(sim.enterCode());
    w.run(Simulation::CodeDuration + 0.1f);
    CHECK_FALSE(sim.attack().active);
}

TEST_CASE("Un monstre détruit n'agit plus")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.debugPlace(Ulrich, 0, sim.sector(0).arrival());
    const int id = sim.debugSpawn(MonsterType::Kankrelat, 0, sim.sector(0).arrival());
    Order o;
    o.type = OrderType::Attack;
    o.monster = id;
    sim.order(Ulrich, o);
    w.runUntil([&] { return sim.monster(id) == nullptr; }, 20.f);
    CHECK(sim.monsters().empty());
}

TEST_CASE("Déterminisme : même graine, même partie")
{
    auto play = []
    {
        TestWorld w(1234);
        w.sim.debugSetNextAttack(2.f);
        w.sim.requestTransfer({Ulrich, Yumi, Odd, Aelita}, 0, true);
        w.run(30.f);
        std::vector<float> state;
        for (const auto& war : w.sim.warriors())
        {
            state.push_back(war.pos.x);
            state.push_back(war.pos.y);
            state.push_back(war.lp);
        }
        state.push_back(static_cast<float>(w.sim.monsters().size()));
        state.push_back(static_cast<float>(w.sim.attack().sector));
        return state;
    };
    CHECK(play() == play());
}

TEST_CASE("Aelita sort de la tour pour un nouvel ordre")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(0);
    const auto& towers = sim.sector(0).towers();
    const int active = sim.attack().tower;
    const int other = active == 0 ? 1 : 0;
    sim.debugPlace(Aelita, 0, towers[active].cell);
    w.run(0.1f);
    REQUIRE(sim.warriors()[Aelita].inTower);

    // Rester sur la tour activée ne la fait pas sortir.
    Order stay;
    stay.type = OrderType::Tower;
    stay.tower = active;
    sim.order(Aelita, stay);
    CHECK(sim.warriors()[Aelita].inTower);

    // Une autre tour : elle sort et se déplace.
    Order go;
    go.type = OrderType::Tower;
    go.tower = other;
    sim.order(Aelita, go);
    CHECK_FALSE(sim.warriors()[Aelita].inTower);
    const Vec2f start = sim.warriors()[Aelita].pos;
    w.run(1.f);
    CHECK(util::dist(start, sim.warriors()[Aelita].pos) > 1.f);
}

TEST_CASE("Réplique « mauvaise tour » une seule fois")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    const int neutral = sim.attack().tower == 0 ? 1 : 0;
    const Vec2i cell = sim.sector(1).towers()[neutral].cell;
    sim.debugPlace(Aelita, 1, sim.sector(1).nearestWalkable({cell.x + 1, cell.y}));
    Order o;
    o.type = OrderType::Tower;
    o.tower = neutral;
    sim.order(Aelita, o);
    w.lines.clear();
    w.run(5.f);
    int count = 0;
    for (const auto& [who, line] : w.lines)
        count += who == Aelita;
    CHECK(count <= 2); // « arrivée » éventuelle + « pas activée », pas un message par image
    CHECK(sim.warriors()[Aelita].order.type == OrderType::Defend);
    CHECK_FALSE(sim.warriors()[Aelita].inTower);
}

TEST_CASE("Le retour vers le passé annule les capacités actives")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(2);
    sim.debugPlace(Odd, 2, sim.sector(2).arrival());
    REQUIRE(sim.useAbility(Odd));
    // Désactivation de la tour puis RVLP.
    const Vec2i tower = sim.sector(2).towers()[sim.attack().tower].cell;
    sim.debugPlace(Aelita, 2, tower);
    w.run(0.1f);
    REQUIRE(sim.enterCode());
    w.run(Simulation::CodeDuration + 0.1f);
    REQUIRE(sim.returnToPast());
    CHECK(sim.warriors()[Odd].abilityTime == 0.f);

    w.run(20.f);
    sim.requestTransfer({Odd}, 0, true);
    w.run(Simulation::TransferTime + Simulation::ScannerTime + Simulation::VirtualizationTime + 0.2f);
    REQUIRE(sim.warriors()[Odd].state == WState::Lyoko);
    CHECK(sim.warriors()[Odd].abilityTime == 0.f);
}
