// Tests des véhicules : virtualisation, navigation (sol / vol / altitudes / collisions),
// embarquement, débarquement, combats, destruction en vol, chutes et retour vers le passé.
#include "Helpers.hpp"

#include <doctest/doctest.h>

namespace
{
constexpr int Aelita = 0, Ulrich = 1, Yumi = 2, Odd = 3;
constexpr int Bike = static_cast<int>(VehicleType::Overbike);
constexpr int Board = static_cast<int>(VehicleType::Overboard);
constexpr int Wing = static_cast<int>(VehicleType::Overwing);
constexpr int Lab = 2; // territoire remplacé par un terrain de test

// Terrain d'essai : deux îles (sol à z = 5) séparées par la mer numérique.
//   île A : x 5..20, île B : x 40..55 (y 20..30).
Terrain islands()
{
    Terrain t(Sector::W, Sector::H);
    for (int y = 20; y <= 30; ++y)
        for (int x = 5; x <= 55; ++x)
            if (x <= 20 || x >= 40)
                t.addSpan({x, y}, {3.f, 5.f, true});
    return t;
}

Order move(Vec2i c)
{
    Order o;
    o.type = OrderType::Move;
    o.cell = c;
    return o;
}

Order boardOrder(int v)
{
    Order o;
    o.type = OrderType::Board;
    o.vehicle = v;
    return o;
}

// Invariant de collision d'un véhicule volant : toujours au-dessus de la colonne survolée.
void checkFlight(const Simulation& sim, int v)
{
    const Vehicle& veh = sim.vehicle(v);
    if (!veh.present() || !veh.spec().flying)
        return;
    const Terrain& t = sim.sector(veh.sector).terrain();
    CHECK(veh.alt >= t.columnTop(util::cellOf(veh.pos)) + Terrain::FlightGap - 1e-3f);
    CHECK(veh.alt <= veh.spec().maxAltitude + 1e-3f);
}

// Prépare le terrain d'essai et y place un guerrier.
void lab(TestWorld& w, Terrain t, int warrior, Vec2i cell)
{
    t.finalize();
    w.sim.sector(Lab).debugSetTerrain(std::move(t));
    w.sim.debugPlace(warrior, Lab, cell);
}
} // namespace

TEST_CASE("Virtualisation d'un véhicule : unique, près d'un guerrier sur Lyoko, avec réaction")
{
    TestWorld w;
    auto& sim = w.sim;
    CHECK(sim.findVehicle("overwing") == Wing);
    CHECK_FALSE(sim.virtualizeVehicle(Bike)); // Ulrich n'est pas sur Lyoko
    CHECK(w.logged("n'est pas sur Lyoko"));

    sim.debugPlace(Ulrich, 1, sim.sector(1).arrival());
    REQUIRE(sim.virtualizeVehicle(Bike));
    CHECK(sim.vehicle(Bike).state == VehicleState::Virtualisation);
    CHECK_FALSE(sim.virtualizeVehicle(Bike)); // pas de seconde instance
    CHECK(w.logged("déjà virtualisé"));
    w.lines.clear();
    w.run(Simulation::VehicleVirtualizationTime + 0.05f);
    const Vehicle& v = sim.vehicle(Bike);
    CHECK(v.state == VehicleState::Actif);
    CHECK(v.sector == 1);
    CHECK(v.hp == v.spec().maxHp);
    CHECK(w.spoke(Ulrich)); // il réagit à l'arrivée de son véhicule
    // Posé au sol, à côté de lui, sur un nœud de navigation valide.
    CHECK(util::dist(v.pos, sim.warriors()[Ulrich].pos) <= 1.5f);
    CHECK(sim.sector(1).walkable(util::cellOf(v.pos)));
    CHECK(v.alt == doctest::Approx(sim.sector(1).altitude(util::cellOf(v.pos))));

    CHECK(sim.devirtualizeVehicle(Bike));
    CHECK_FALSE(sim.vehicle(Bike).present());
    CHECK_FALSE(sim.devirtualizeVehicle(Bike));
    CHECK(w.logged("n'est pas virtualisé"));
}

TEST_CASE("Overbike : relief, obstacles et limites des plateformes respectés")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    const auto [a, b] = w.farCells(sector, 25.f);
    sim.debugPlace(Ulrich, sector, a);
    sim.debugPlaceVehicle(Bike, sector, a);
    sim.debugBoard(Ulrich, Bike);
    REQUIRE(sim.isPilot(Ulrich));
    CHECK(sim.order(Ulrich, move(w.voidCell(sector))) == OrderResult::Refused); // pas dans le vide
    REQUIRE(sim.order(Ulrich, move(b)) != OrderResult::Refused);

    const Sector& s = sim.sector(sector);
    const Vehicle& v = sim.vehicle(Bike);
    const Warrior& u = sim.warriors()[Ulrich];
    bool arrived = false;
    for (int i = 0; i < 900 && !arrived; ++i)
    {
        w.run(1.f / 30.f, 1.f / 30.f);
        CHECK(s.walkable(util::cellOf(v.pos)));
        CHECK(v.node.cell == util::cellOf(v.pos));
        CHECK(v.alt == doctest::Approx(*s.terrain().surface(v.node)));
        for (std::size_t k = 1; k < v.path.size(); ++k)
            CHECK(s.terrain().canStep(v.path[k - 1], v.path[k]));
        // Le pilote suit exactement son véhicule.
        CHECK(u.pos == v.pos);
        CHECK(u.alt == v.alt);
        arrived = util::cellOf(v.pos) == b;
    }
    CHECK(arrived);
    CHECK(u.vehicle == Bike);
}

TEST_CASE("Maniabilité : un demi-tour ralentit, le cap rattrape la route à la vitesse de virage")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t(Sector::W, Sector::H);
    for (int x = 10; x <= 40; ++x)
        t.addSpan({x, 10}, {0.f, 1.f, true});
    lab(w, std::move(t), Ulrich, {25, 10});
    sim.debugPlaceVehicle(Bike, Lab, {25, 10});
    sim.debugBoard(Ulrich, Bike);
    // Lancé vers l'est, puis demi-tour vers l'ouest.
    REQUIRE(sim.order(Ulrich, move({35, 10})) != OrderResult::Refused);
    w.run(0.6f);
    const Vehicle& v = sim.vehicle(Bike);
    REQUIRE(v.heading.x > 0.9f);
    REQUIRE(sim.order(Ulrich, move({12, 10})) != OrderResult::Refused);
    const float dt = 1.f / 60.f;
    w.run(dt, dt);
    const Vec2f p0 = v.pos;
    w.run(dt, dt);
    const float first = util::dist(v.pos, p0);
    CHECK(first < v.spec().speed * dt * 0.5f); // demi-tour : vitesse réduite
    w.run(1.f);
    const Vec2f p1 = v.pos;
    w.run(dt, dt);
    CHECK(util::dist(v.pos, p1) == doctest::Approx(v.spec().speed * dt).epsilon(0.02)); // cap rattrapé
    CHECK(v.heading.x < -0.99f);
}

TEST_CASE("Véhicules volants : franchir le vide, contourner les colonnes trop hautes, monter au-dessus des autres")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t = islands();
    // Mur infranchissable (sommet 40) au milieu du vide, sauf en haut et en bas de la carte.
    for (int y = 12; y <= 38; ++y)
        t.addObstacle({{30, y}, -5.f, 40.f, 1.f});
    // Rideau bas (sommet 12) à franchir en prenant de l'altitude.
    for (int y = 0; y < Sector::H; ++y)
        t.addObstacle({{25, y}, -5.f, 12.f, 1.f});
    lab(w, std::move(t), Odd, {10, 25});
    sim.debugPlaceVehicle(Board, Lab, {10, 25});
    sim.debugBoard(Odd, Board);
    REQUIRE(sim.order(Odd, move({50, 25})) != OrderResult::Refused);

    const Vehicle& v = sim.vehicle(Board);
    float highest = 0.f;
    bool crossedVoid = false;
    for (int i = 0; i < 1800 && util::cellOf(v.pos) != Vec2i{50, 25}; ++i)
    {
        w.run(1.f / 30.f, 1.f / 30.f);
        checkFlight(sim, Board);
        const Vec2i c = util::cellOf(v.pos);
        CHECK_FALSE((c.x == 30 && c.y >= 12 && c.y <= 38)); // jamais à travers le mur
        crossedVoid |= !sim.sector(Lab).walkable(c);
        highest = std::max(highest, v.alt);
        CHECK(sim.warriors()[Odd].alt == v.alt);
    }
    CHECK(util::cellOf(v.pos) == Vec2i{50, 25});
    CHECK(crossedVoid);
    CHECK(highest >= 12.f + Terrain::FlightGap); // il est passé au-dessus du rideau
    // Arrivé au-dessus de l'île B, il redescend à sa hauteur de croisière.
    w.run(4.f);
    CHECK(v.alt == doctest::Approx(5.f + v.spec().cruiseHeight).epsilon(0.01));
}

TEST_CASE("Plafond : l'Overboard ne franchit pas une barrière que l'Overwing survole")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t = islands();
    for (int y = 0; y < Sector::H; ++y)
        t.addObstacle({{30, y}, -5.f, 26.f, 1.f}); // 26 + marge > 24 (Overboard), < 30 (Overwing)
    lab(w, std::move(t), Odd, {10, 25});
    sim.debugPlace(Yumi, Lab, {12, 25});
    sim.debugPlaceVehicle(Board, Lab, {10, 25});
    sim.debugPlaceVehicle(Wing, Lab, {12, 25});
    sim.debugBoard(Odd, Board);
    sim.debugBoard(Yumi, Wing);
    CHECK(sim.order(Odd, move({50, 25})) == OrderResult::Refused);
    REQUIRE(sim.order(Yumi, move({50, 25})) != OrderResult::Refused);
    const Vehicle& v = sim.vehicle(Wing);
    for (int i = 0; i < 2400 && util::cellOf(v.pos) != Vec2i{50, 25}; ++i)
    {
        w.run(1.f / 30.f, 1.f / 30.f);
        checkFlight(sim, Wing);
    }
    CHECK(util::cellOf(v.pos) == Vec2i{50, 25});
}

TEST_CASE("Embarquement : rejoindre le véhicule à pied, places, refus cohérents")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Aelita, Lab, {16, 25});
    sim.debugPlace(Odd, Lab, {14, 22});
    sim.debugPlace(Ulrich, 1, sim.sector(1).arrival());
    REQUIRE(sim.virtualizeVehicle(Wing));
    // Pas encore prêt.
    CHECK(sim.order(Aelita, boardOrder(Wing)) == OrderResult::Refused);
    w.run(Simulation::VehicleVirtualizationTime + 0.05f);

    // Autre territoire : refusé.
    CHECK(sim.order(Ulrich, boardOrder(Wing)) == OrderResult::Refused);
    // Yumi, sans ordre, saute d'elle-même aux commandes de son appareil tout proche.
    REQUIRE(w.runUntil([&] { return sim.warriors()[Yumi].vehicle == Wing; }, 3.f));
    // Aelita (passagère) le rejoint à pied sur ordre.
    REQUIRE(sim.order(Aelita, boardOrder(Wing)) != OrderResult::Refused);
    REQUIRE(w.runUntil([&] { return sim.warriors()[Aelita].vehicle == Wing && sim.warriors()[Yumi].vehicle == Wing; }, 8.f));
    CHECK(sim.vehicle(Wing).pilot() == Yumi);
    CHECK(sim.isPilot(Yumi));
    CHECK_FALSE(sim.isPilot(Aelita));
    // Complet : Odd ne peut pas monter ; déjà à bord : refusé.
    CHECK(sim.order(Odd, boardOrder(Wing)) == OrderResult::Refused);
    CHECK(sim.order(Aelita, boardOrder(Wing)) == OrderResult::Refused);
    // Un passager ne pilote pas, mais peut tirer.
    CHECK(sim.order(Aelita, move({50, 25})) == OrderResult::Refused);
    // Les deux occupants suivent l'appareil (position et altitude) quand Yumi l'emmène.
    REQUIRE(sim.order(Yumi, move({50, 25})) != OrderResult::Refused);
    for (int i = 0; i < 60; ++i)
    {
        w.run(1.f / 30.f, 1.f / 30.f);
        CHECK(sim.warriors()[Aelita].pos == sim.vehicle(Wing).pos);
        CHECK(sim.warriors()[Aelita].alt == sim.vehicle(Wing).alt);
    }
}

TEST_CASE("Embarquement impossible : véhicule au-dessus du vide, hors d'atteinte")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Odd, {10, 25});
    sim.debugPlaceVehicle(Board, Lab, {30, 25}); // en plein vide
    w.lines.clear();
    CHECK(sim.order(Odd, boardOrder(Board)) == OrderResult::Refused);
    CHECK(w.spoke(Odd));
    // Au ras d'une île mais trop haut pour sauter à bord.
    sim.debugPlaceVehicle(Board, Lab, {12, 25}, 5.f + Simulation::BoardReach + 2.f);
    CHECK(sim.order(Odd, boardOrder(Board)) == OrderResult::Refused);
    // À bonne hauteur : il monte.
    sim.debugPlaceVehicle(Board, Lab, {12, 25}, 7.f);
    REQUIRE(sim.order(Odd, boardOrder(Board)) != OrderResult::Refused);
    CHECK(w.runUntil([&] { return sim.warriors()[Odd].vehicle == Board; }, 3.f));
}

TEST_CASE("Débarquement : sol sous l'appareil requis, sauf avec des ailes actives")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Aelita, Lab, {10, 25});
    sim.debugPlaceVehicle(Wing, Lab, {30, 25}); // au-dessus du vide
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Aelita, Wing);
    w.lines.clear();
    CHECK_FALSE(sim.disembark(Yumi));
    CHECK(w.spoke(Yumi)); // « pas question de sauter ici »
    CHECK(w.logged("mer numérique"));
    CHECK(sim.warriors()[Yumi].vehicle == Wing);
    CHECK_FALSE(sim.useAbility(Aelita)); // pas d'ailes à bord
    CHECK_FALSE(sim.disembark(Ulrich));  // pas à bord

    // Au-dessus d'une île : débarquement contrôlé sur le sol.
    sim.debugPlaceVehicle(Wing, Lab, {50, 25});
    sim.debugBoard(Yumi, Wing);
    REQUIRE(sim.disembark(Yumi));
    const Warrior& y = sim.warriors()[Yumi];
    CHECK(y.vehicle == -1);
    CHECK_FALSE(y.falling);
    CHECK(y.alt == doctest::Approx(5.f));
    CHECK(util::cellOf(y.pos) == Vec2i{50, 25});
    CHECK(sim.vehicle(Wing).riders.empty());
    // Trop haut au-dessus du sol : refusé.
    sim.debugPlaceVehicle(Wing, Lab, {50, 25}, 5.f + Simulation::DisembarkDrop + 3.f);
    sim.debugBoard(Yumi, Wing);
    CHECK_FALSE(sim.disembark(Yumi));
}

TEST_CASE("Aelita peut quitter un appareil au-dessus du vide si ses ailes sont déployées")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Aelita, {10, 25});
    REQUIRE(sim.useAbility(Aelita)); // ailes déployées
    sim.debugPlaceVehicle(Wing, Lab, {30, 25});
    sim.debugBoard(Aelita, Wing); // monter replie les ailes...
    CHECK(sim.warriors()[Aelita].abilityTime == 0.f);
    CHECK_FALSE(sim.disembark(Aelita)); // ... donc pas de saut dans le vide
}

TEST_CASE("Combats : les monstres visent le véhicule, alerte de dégâts, capacités compatibles")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    const Vec2i a = sim.sector(sector).arrival();
    sim.debugPlace(Ulrich, sector, a);
    sim.debugPlaceVehicle(Bike, sector, a);
    sim.debugBoard(Ulrich, Bike);
    CHECK(sim.canFightNow(sim.warriors()[Ulrich])); // l'Overbike permet le combat au corps à corps
    CHECK_FALSE(sim.useAbility(Ulrich));            // pas de Supersprint à moto
    REQUIRE(sim.order(Ulrich, {OrderType::Defend, a}) != OrderResult::Refused);
    sim.debugSpawn(MonsterType::Megatank, sector, sim.sector(sector).randomWalkableNear(sim.rng(), a, 2.f, 4.f));
    w.lines.clear();
    REQUIRE(w.runUntil([&] { return sim.vehicle(Bike).hp < sim.vehicle(Bike).spec().maxHp; }, 30.f));
    CHECK(sim.warriors()[Ulrich].lp == 100.f); // le véhicule encaisse

    sim.debugHitVehicle(Bike, sim.vehicle(Bike).hp - sim.vehicle(Bike).spec().maxHp * 0.3f);
    CHECK(w.logged("fortement endommagé"));
    const auto warned = std::count_if(w.logs.begin(), w.logs.end(),
                                      [](const auto& l) { return l.second.find("fortement endommagé") != std::string::npos; });
    sim.debugHitVehicle(Bike, 1.f);
    CHECK(std::count_if(w.logs.begin(), w.logs.end(),
                        [](const auto& l) { return l.second.find("fortement endommagé") != std::string::npos; }) == warned);

    // Destruction d'un véhicule terrestre : le pilote se retrouve à pied, au sol.
    sim.debugHitVehicle(Bike, 1000.f);
    CHECK_FALSE(sim.vehicle(Bike).present());
    const Warrior& u = sim.warriors()[Ulrich];
    CHECK(u.vehicle == -1);
    CHECK_FALSE(u.falling);
    CHECK(u.state == WState::Lyoko);
    CHECK(sim.sector(sector).walkable(util::cellOf(u.pos)));
}

TEST_CASE("Combat à bord : pilote de l'Overwing occupé, passagère et Bouclier d'Odd opérationnels")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Aelita, Lab, {10, 25});
    sim.debugPlace(Odd, Lab, {14, 25});
    sim.debugPlaceVehicle(Wing, Lab, {10, 25});
    sim.debugPlaceVehicle(Board, Lab, {14, 25});
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Aelita, Wing);
    sim.debugBoard(Odd, Board);
    CHECK_FALSE(sim.canFightNow(sim.warriors()[Yumi]));
    CHECK(sim.canFightNow(sim.warriors()[Aelita]));
    CHECK(sim.canFightNow(sim.warriors()[Odd]));
    REQUIRE(sim.useAbility(Odd)); // le Bouclier reste utilisable
    const float hp = sim.vehicle(Board).hp;
    const int tank = sim.debugSpawn(MonsterType::Megatank, Lab, {18, 25});
    // La passagère accepte l'ordre d'attaque et tire depuis sa place.
    REQUIRE(sim.order(Aelita, {OrderType::Attack, {-1, -1}, -1, tank}) != OrderResult::Refused);
    w.run(3.f);
    CHECK(sim.vehicle(Board).hp == hp); // tirs absorbés par le bouclier
    CHECK(sim.warriors()[Aelita].vehicle == Wing);
    CHECK((!sim.monster(tank) || sim.monster(tank)->hp < monsterSpec(MonsterType::Megatank).hp));
}

TEST_CASE("Destruction en vol : chute dans la mer numérique, ou atterrissage, ou ailes d'Aelita")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Aelita, Lab, {10, 25});
    sim.debugPlaceVehicle(Wing, Lab, {30, 25});
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Aelita, Wing);
    w.lines.clear();
    sim.debugHitVehicle(Wing, 1000.f);
    CHECK_FALSE(sim.vehicle(Wing).present());
    CHECK(sim.warriors()[Yumi].falling);
    CHECK(sim.warriors()[Yumi].vehicle == -1);
    CHECK(w.spoke(Yumi));
    // Yumi tombe dans la mer numérique : dévirtualisée. Aelita déploie ses ailes et s'en sort.
    REQUIRE(w.runUntil([&] { return sim.warriors()[Yumi].state != WState::Lyoko; }, 5.f));
    CHECK(sim.warriors()[Yumi].state == WState::Devirtualisation);
    CHECK(w.logged("mer numérique"));
    const Warrior& a = sim.warriors()[Aelita];
    CHECK(a.state == WState::Lyoko);
    CHECK_FALSE(a.falling);
    CHECK(a.abilityTime > 0.f);
}

TEST_CASE("Destruction au-dessus du sol : chute courte sans dégâts, chute haute avec dégâts")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Odd, Lab, {12, 25});
    sim.debugPlaceVehicle(Wing, Lab, {10, 25}); // croisière : 3,5 au-dessus du sol
    sim.debugPlaceVehicle(Board, Lab, {12, 25}, 20.f); // très haut
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Odd, Board);
    sim.debugHitVehicle(Wing, 1000.f);
    sim.debugHitVehicle(Board, 1000.f);
    REQUIRE(w.runUntil([&] { return !sim.warriors()[Yumi].falling && !sim.warriors()[Odd].falling; }, 5.f));
    CHECK(sim.warriors()[Yumi].lp == 100.f);
    CHECK(sim.warriors()[Yumi].alt == doctest::Approx(5.f));
    CHECK(sim.warriors()[Odd].lp < 100.f); // 15 cases de chute
    CHECK(sim.warriors()[Odd].state == WState::Lyoko);
    CHECK(w.logged("s'écrase"));
}

TEST_CASE("Dévirtualisation d'un occupant : la place se libère, le passager reprend les commandes")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Aelita, Lab, {10, 25});
    sim.debugPlaceVehicle(Wing, Lab, {30, 25});
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Aelita, Wing);
    sim.devirtualize({Yumi});
    CHECK(sim.warriors()[Yumi].vehicle == -1);
    CHECK(sim.vehicle(Wing).riders == std::vector<int>{Aelita});
    CHECK(sim.isPilot(Aelita));
    CHECK(w.logged("Aelita prend les commandes"));
    // Elle pilote : elle peut ramener l'appareil sur l'île B.
    CHECK(sim.order(Aelita, move({50, 25})) != OrderResult::Refused);
}

TEST_CASE("Dévirtualiser un véhicule : refusé au-dessus du vide avec équipage, sinon dépose au sol")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Odd, {10, 25});
    sim.debugPlaceVehicle(Board, Lab, {30, 25});
    sim.debugBoard(Odd, Board);
    CHECK_FALSE(sim.devirtualizeVehicle(Board));
    CHECK(w.logged("tomberait dans la mer numérique"));
    CHECK(sim.vehicle(Board).present());
    sim.debugPlaceVehicle(Board, Lab, {50, 25});
    sim.debugBoard(Odd, Board);
    REQUIRE(sim.devirtualizeVehicle(Board));
    CHECK(sim.warriors()[Odd].vehicle == -1);
    CHECK(sim.warriors()[Odd].alt == doctest::Approx(5.f));
    CHECK_FALSE(sim.warriors()[Odd].falling);
}

TEST_CASE("Retour vers le passé : véhicules réinitialisés, occupants libérés")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.debugPlace(Ulrich, 0, sim.sector(0).arrival());
    sim.debugPlaceVehicle(Bike, 0, sim.sector(0).arrival());
    sim.debugBoard(Ulrich, Bike);
    sim.debugHitVehicle(Bike, 30.f);
    // Une attaque déjouée rend le RVLP possible.
    sim.forceAttack(0);
    sim.debugPlace(Aelita, 0, sim.sector(0).towers()[sim.attack().tower].cell);
    w.run(0.1f);
    REQUIRE(sim.warriors()[Aelita].inTower);
    REQUIRE(sim.enterCode());
    w.run(Simulation::CodeDuration + 0.1f);
    REQUIRE(sim.returnToPast());
    for (const auto& v : sim.vehicles())
    {
        CHECK_FALSE(v.present());
        CHECK(v.riders.empty());
    }
    CHECK(sim.warriors()[Ulrich].vehicle == -1);
    // On peut le revirtualiser ensuite, à neuf.
    sim.debugPlace(Ulrich, 0, sim.sector(0).arrival());
    REQUIRE(sim.virtualizeVehicle(Bike));
    w.run(Simulation::VehicleVirtualizationTime + 0.05f);
    CHECK(sim.vehicle(Bike).hp == sim.vehicle(Bike).spec().maxHp);
}

TEST_CASE("Initiatives : demande de véhicule, transport d'Aelita jusqu'à la tour")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1;
    sim.forceAttack(sector);
    sim.startScan();
    REQUIRE(w.runUntil([&] { return sim.attack().located; }, 12.f));
    const Sector& s = sim.sector(sector);
    const Vec2i tower = s.towers()[sim.attack().tower].cell;
    // Le point le plus éloigné de la tour activée.
    Vec2i far = s.arrival();
    for (int y = 0; y < Sector::H; ++y)
        for (int x = 0; x < Sector::W; ++x)
            if (s.walkable({x, y}) && util::dist(util::center({x, y}), util::center(tower)) >
                                          util::dist(util::center(far), util::center(tower)))
                far = {x, y};
    REQUIRE(util::dist(util::center(far), util::center(tower)) > Simulation::LongTrip);
    sim.debugPlace(Aelita, sector, far);
    sim.debugPlace(Yumi, sector, far);
    sim.setChatter(false);
    // Long trajet sans véhicule : Yumi le réclame (une seule fois pendant un moment).
    w.lines.clear();
    REQUIRE(sim.order(Yumi, {OrderType::Tower, {-1, -1}, sim.attack().tower}) != OrderResult::Refused);
    CHECK(w.logged("vehicule overwing yumi"));
    const auto hints = w.logs.size();
    sim.order(Yumi, {OrderType::Auto});
    sim.order(Yumi, {OrderType::Tower, {-1, -1}, sim.attack().tower});
    CHECK(std::count_if(w.logs.begin() + static_cast<long>(hints), w.logs.end(),
                        [](const auto& l) { return l.second.find("Conseil : « vehicule") != std::string::npos; }) == 0);

    // Les monstres sont écartés pour isoler le comportement.
    sim.debugPlace(Yumi, sector, far);
    sim.order(Yumi, {OrderType::Auto});
    REQUIRE(sim.virtualizeVehicle(Wing));
    w.run(Simulation::VehicleVirtualizationTime + 0.05f);
    sim.debugBoard(Yumi, Wing); // sans effet si elle est déjà montée d'elle-même
    REQUIRE(sim.vehicle(Wing).riders == std::vector<int>{Yumi});
    // Aelita monte d'elle-même, Yumi l'emmène, Aelita descend et entre dans la tour.
    REQUIRE(w.runUntil([&] { return sim.warriors()[Aelita].vehicle == Wing; }, 6.f));
    CHECK(w.runUntil([&] { return sim.warriors()[Aelita].inTower; }, 60.f));
    CHECK(sim.warriors()[Aelita].vehicle == -1);
}

TEST_CASE("Pas de place fantôme : embarquer deux fois ne prend qu'une place")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Aelita, Lab, {10, 25});
    sim.debugPlaceVehicle(Wing, Lab, {10, 25});
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Yumi, Wing);
    CHECK(sim.vehicle(Wing).riders.size() == 1);
    sim.debugBoard(Aelita, Wing);
    CHECK(sim.vehicle(Wing).riders.size() == 2);
}

TEST_CASE("Un véhicule abandonné peut être pris pour cible")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 3;
    const Vec2i a = sim.sector(sector).arrival();
    sim.debugPlaceVehicle(Bike, sector, a);
    sim.debugSpawn(MonsterType::Blok, sector, sim.sector(sector).randomWalkableNear(sim.rng(), a, 3.f, 5.f));
    REQUIRE(w.runUntil([&] { return sim.vehicle(Bike).hp < sim.vehicle(Bike).spec().maxHp; }, 30.f));
    CHECK(sim.monsters().front().targetVehicle == Bike);
}

// --- Non-régression (revue Codex de la PR #4) ---

TEST_CASE("Après un obstacle haut, l'appareil arrivé redescend à sa croisière et l'on peut débarquer")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t(Sector::W, Sector::H);
    for (int x = 5; x <= 20; ++x)
        if (x != 12)
            t.addSpan({x, 25}, {0.f, 1.f, true});
    t.addObstacle({{12, 25}, -2.f, 18.f, 1.f});
    lab(w, std::move(t), Odd, {8, 25});
    sim.debugPlaceVehicle(Board, Lab, {8, 25});
    sim.debugBoard(Odd, Board);
    REQUIRE(sim.order(Odd, move({14, 25})) != OrderResult::Refused);
    REQUIRE(w.runUntil([&] { return util::cellOf(sim.vehicle(Board).pos) == Vec2i{14, 25}; }, 15.f));
    w.run(8.f);
    CHECK(sim.vehicle(Board).alt == doctest::Approx(1.f + sim.vehicle(Board).spec().cruiseHeight));
    CHECK(sim.disembark(Odd));
}

TEST_CASE("Embarquement depuis une case voisine déjà à portée, même si le dessous est inaccessible")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t(Sector::W, Sector::H);
    for (int x = 5; x <= 20; ++x)
        if (x == 12)
            t.addSpan({x, 25}, {3.f, 5.f, true}); // plateforme isolée, trop haute pour y grimper
        else
            t.addSpan({x, 25}, {0.f, 1.f, true});
    lab(w, std::move(t), Odd, {11, 25});
    sim.debugPlaceVehicle(Board, Lab, {12, 25}, 6.f);
    REQUIRE(sim.order(Odd, boardOrder(Board)) != OrderResult::Refused);
    CHECK(w.runUntil([&] { return sim.warriors()[Odd].vehicle == Board; }, 2.f));
}

TEST_CASE("Un débarquement voulu n'est pas annulé par l'initiative autonome")
{
    TestWorld w;
    auto& sim = w.sim;
    const Vec2i a = sim.sector(1).arrival();
    sim.debugPlace(Ulrich, 1, a);
    sim.debugPlaceVehicle(Bike, 1, a);
    sim.debugBoard(Ulrich, Bike);
    REQUIRE(sim.disembark(Ulrich));
    w.run(3.f);
    CHECK(sim.warriors()[Ulrich].vehicle == -1);
    // Un ordre explicite reste possible ; et l'initiative revient après le délai.
    REQUIRE(sim.order(Ulrich, boardOrder(Bike)) != OrderResult::Refused);
    CHECK(w.runUntil([&] { return sim.warriors()[Ulrich].vehicle == Bike; }, 3.f));
    REQUIRE(sim.disembark(Ulrich));
    CHECK(w.runUntil([&] { return sim.warriors()[Ulrich].vehicle == Bike; }, Simulation::BoardCooldown + 3.f));
}

// --- Non-régression (2e revue Codex de la PR #4) ---

TEST_CASE("Embarquement vers une plateforme haute reliée par une rampe : le niveau visé est conservé")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t(Sector::W, Sector::H);
    // Sol bas (z = 1) sur toute la bande ; au-dessus, une plateforme à z = 7 (x 14..18)
    // accessible par une rampe (x 9..13) qui monte de 1 en 1.
    for (int x = 5; x <= 20; ++x)
        t.addSpan({x, 25}, {0.f, 1.f, true});
    for (int x = 9; x <= 13; ++x) // rampe : surfaces 2, 3, 4, 5, 6
        t.addSpan({x, 24}, {float(x - 9) + 1.f, float(x - 9) + 2.f, true});
    for (int x = 14; x <= 18; ++x)
        for (int y = 24; y <= 26; ++y)
            t.addSpan({x, y}, {6.f, 7.f, true});
    lab(w, std::move(t), Odd, {6, 25});
    sim.debugPlaceVehicle(Board, Lab, {16, 25}, 9.5f); // trop haut depuis le sol bas (8,5 > 5)
    REQUIRE(sim.order(Odd, boardOrder(Board)) != OrderResult::Refused);
    CHECK(w.runUntil([&] { return sim.warriors()[Odd].vehicle == Board; }, 15.f));
}

TEST_CASE("Le Bouclier d'Odd passager protège tout l'Overwing")
{
    TestWorld w;
    auto& sim = w.sim;
    lab(w, islands(), Yumi, {10, 25});
    sim.debugPlace(Odd, Lab, {10, 25});
    sim.debugPlaceVehicle(Wing, Lab, {10, 25});
    sim.debugBoard(Yumi, Wing);
    sim.debugBoard(Odd, Wing);
    REQUIRE(sim.useAbility(Odd));
    sim.debugSpawn(MonsterType::Megatank, Lab, {13, 25});
    const float maxHp = sim.vehicle(Wing).spec().maxHp;
    // Tant que le bouclier tient, l'appareil (ciblé via Yumi, la pilote, premier indice à distance égale)
    // n'encaisse rien. Sans le correctif, le premier tir du Mégatank lui retirait 40 PS.
    while (sim.warriors()[Odd].abilityTime > 0.05f)
    {
        w.run(1.f / 30.f, 1.f / 30.f);
        REQUIRE(sim.vehicle(Wing).hp == maxHp);
        // Le tir absorbé n'est reporté sur aucun occupant (non-régression, 3e revue Codex).
        REQUIRE(sim.warriors()[Yumi].lp == 100.f);
        REQUIRE(sim.warriors()[Odd].lp == 100.f);
    }
}
