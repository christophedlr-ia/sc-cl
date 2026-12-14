// Tests du modèle énergétique : réserve, charges continues, coûts ponctuels, alertes, délestage,
// fonctions essentielles et retour vers le passé.
#include "Helpers.hpp"

#include <doctest/doctest.h>

namespace
{
constexpr int Aelita = 0, Ulrich = 1, Yumi = 2, Odd = 3;
constexpr int Wing = static_cast<int>(VehicleType::Overwing);
constexpr int Bike = static_cast<int>(VehicleType::Overbike);
const EnergyParams& P = energyParams();

// Charge au repos : noyau + holomap + veilles du superscan et des scanners.
float idleLoad()
{
    return P.noyau + P.holomap + P.superscanStandby + P.scannerStandby;
}

void placeAll(Simulation& sim, int sector)
{
    for (int i = 0; i < 4; ++i)
        sim.debugPlace(i, sector, sim.sector(sector).arrival());
}

// Désactive la tour (Aelita placée dessus) pour rendre le retour vers le passé possible.
void foilAttack(TestWorld& w, int sector)
{
    auto& sim = w.sim;
    sim.forceAttack(sector);
    sim.debugPlace(Aelita, sector, sim.sector(sector).towers()[sim.attack().tower].cell);
    w.run(0.1f);
    REQUIRE(sim.enterCode());
    w.run(Simulation::CodeDuration + 0.1f);
    REQUIRE(sim.canReturnToPast());
}
} // namespace

TEST_CASE("Paramètres : les fonctions essentielles tiennent sur la seule production")
{
    CHECK(P.initial <= P.capacity);
    CHECK(P.noyau + 4 * P.warrior <= P.production);
    CHECK(P.criticalThreshold < P.lowThreshold);
    CHECK(P.costReturnToPast < P.capacity);
    for (PowerSystem s : {PowerSystem::Noyau, PowerSystem::Lyokoguerriers, PowerSystem::Vehicules, PowerSystem::Rvlp})
        CHECK(powerSystemEssential(s));
    for (PowerSystem s : {PowerSystem::Holomap, PowerSystem::Superscan, PowerSystem::Scanners})
        CHECK_FALSE(powerSystemEssential(s));
}

TEST_CASE("Réserve : intégration indépendante du pas de temps, bornée entre 0 et la capacité")
{
    auto runGrid = [](float dt, float seconds, float load)
    {
        EnergyGrid g;
        g.setLoad(PowerSystem::Noyau, load);
        for (float t = 0.f; t < seconds - 1e-4f; t += dt)
            g.step(dt);
        return g;
    };
    // 30 s à -20 kW : 4000 - 600 = 3400, quel que soit le découpage.
    for (float dt : {1.f / 240.f, 1.f / 60.f, 1.f / 30.f, 0.5f})
        CHECK(runGrid(dt, 30.f, P.production + 20.f).reserve() == doctest::Approx(P.initial - 600.f).epsilon(1e-3));
    // Excédent : plafonnée à la capacité, la production ne se perd pas en reserve négative.
    CHECK(runGrid(0.25f, 500.f, 0.f).reserve() == doctest::Approx(P.capacity));
    // Déficit énorme et grands pas : jamais négative.
    EnergyGrid g;
    g.setLoad(PowerSystem::Noyau, 10000.f);
    for (int i = 0; i < 50; ++i)
    {
        g.step(1.f);
        CHECK(g.reserve() >= 0.f);
    }
    CHECK(g.reserve() == 0.f);
    CHECK(g.starved());
    // L'énergie réellement fournie ne dépasse pas ce qui existait (réserve + production).
    CHECK(g.consumed(PowerSystem::Noyau) == doctest::Approx(P.initial + 50.f * P.production).epsilon(1e-3));
}

TEST_CASE("Coûts ponctuels : tout ou rien, ventilés par système ; fonction de sécurité partielle")
{
    EnergyGrid g;
    g.debugSetReserve(500.f);
    CHECK(g.spend(PowerSystem::Superscan, 100.f));
    CHECK(g.reserve() == doctest::Approx(400.f));
    CHECK(g.consumed(PowerSystem::Superscan) == doctest::Approx(100.f));
    CHECK_FALSE(g.spend(PowerSystem::Rvlp, 401.f)); // refusé : rien n'est prélevé
    CHECK(g.reserve() == doctest::Approx(400.f));
    CHECK_FALSE(g.spend(PowerSystem::Rvlp, -50.f)); // pas de « coût » négatif qui recharge
    CHECK(g.spendAvailable(PowerSystem::Rvlp, 1500.f) == doctest::Approx(400.f));
    CHECK(g.reserve() == 0.f);
    CHECK(g.consumed(PowerSystem::Rvlp) == doctest::Approx(400.f));
    CHECK_FALSE(g.setEnabled(PowerSystem::Noyau, false));
    CHECK(g.setEnabled(PowerSystem::Holomap, false));
    CHECK_FALSE(g.enabled(PowerSystem::Holomap));
}

TEST_CASE("Alertes : seuil bas, seuil critique, épuisement, rétablissement — une fois chacune")
{
    EnergyGrid g;
    g.debugSetReserve(P.capacity * (P.lowThreshold + 0.01f));
    g.setLoad(PowerSystem::Noyau, P.production + 100.f); // -100 kW
    std::vector<EnergyEvent> events;
    for (int i = 0; i < 2000; ++i)
        if (auto e = g.step(0.05f); e != EnergyEvent::None)
            events.push_back(e);
    CHECK(events == std::vector<EnergyEvent>{EnergyEvent::Low, EnergyEvent::Critical, EnergyEvent::Depleted});
    // Excédent : rétablissement unique au-dessus du seuil bas + hystérésis.
    g.setLoad(PowerSystem::Noyau, 0.f);
    events.clear();
    for (int i = 0; i < 2000; ++i)
        if (auto e = g.step(0.05f); e != EnergyEvent::None)
            events.push_back(e);
    CHECK(events == std::vector<EnergyEvent>{EnergyEvent::Recovered});
    CHECK(g.ratio() > P.lowThreshold + P.rearm);
}

TEST_CASE("Consommations continues selon l'état : repos, guerriers, véhicules, superscan")
{
    TestWorld w;
    auto& sim = w.sim;
    w.run(0.1f);
    CHECK(sim.energy().consumption() == doctest::Approx(idleLoad()));
    CHECK(sim.energy().balance() == doctest::Approx(P.production - idleLoad()));
    placeAll(sim, 1);
    w.run(0.1f);
    CHECK(sim.energy().load(PowerSystem::Lyokoguerriers) == doctest::Approx(4 * P.warrior));
    REQUIRE(sim.virtualizeVehicle(Wing));
    w.run(0.1f);
    CHECK(sim.energy().load(PowerSystem::Vehicules) == doctest::Approx(P.vehicle[Wing]));
    REQUIRE(sim.startScan());
    w.run(0.1f);
    CHECK(sim.energy().load(PowerSystem::Superscan) == doctest::Approx(P.superscanActive));
    CHECK(sim.energy().consumption() ==
          doctest::Approx(idleLoad() - P.superscanStandby + P.superscanActive + 4 * P.warrior + P.vehicle[Wing]));
}

TEST_CASE("Simulation : bilan indépendant du framerate")
{
    auto reserveAfter = [](float dt)
    {
        TestWorld w;
        placeAll(w.sim, 1);
        w.sim.debugEnergy().debugSetReserve(2000.f);
        w.run(20.f, dt);
        return w.sim.energy().reserve();
    };
    const float a = reserveAfter(1.f / 30.f), b = reserveAfter(1.f / 240.f);
    CHECK(a == doctest::Approx(b).epsilon(1e-3));
    CHECK(a == doctest::Approx(2000.f + 20.f * (P.production - idleLoad() - 4 * P.warrior)).epsilon(5e-3));
}

TEST_CASE("Virtualisation : coût ponctuel, refus motivé si l'énergie manque, nouvelle tentative possible")
{
    TestWorld w;
    auto& sim = w.sim;
    // Même avec la production (bilan +10 kW pendant ~2 s), la réserve reste sous le coût.
    sim.debugEnergy().debugSetReserve(P.costVirtualization - 60.f);
    sim.requestTransfer({Ulrich}, 1, true);
    w.run(Simulation::TransferTime + Simulation::ScannerTime + 0.1f, 1.f / 60.f);
    CHECK(sim.warriors()[Ulrich].state == WState::Scanner); // il attend dans son scanner
    CHECK(w.logged("Énergie insuffisante pour virtualiser Ulrich"));
    CHECK(w.logged("requis"));
    // Réserve rechargée : Jérémie relance la virtualisation.
    sim.debugEnergy().debugSetReserve(1000.f);
    sim.virtualizeReady(1);
    w.run(0.05f);
    const float after = sim.energy().reserve();
    CHECK(after == doctest::Approx(1000.f - P.costVirtualization).epsilon(0.01));
    w.run(Simulation::VirtualizationTime + 0.1f);
    CHECK(sim.warriors()[Ulrich].state == WState::Lyoko);
}

TEST_CASE("Véhicules et superscan : coûts ponctuels et refus")
{
    TestWorld w;
    auto& sim = w.sim;
    placeAll(sim, 1);
    sim.debugEnergy().debugSetReserve(std::min(P.costVehicleVirtualization, P.costSuperscan) - 1.f);
    CHECK_FALSE(sim.virtualizeVehicle(Bike));
    CHECK_FALSE(sim.vehicle(Bike).present());
    CHECK(w.logged("Énergie insuffisante pour virtualiser l'Overbike"));
    CHECK_FALSE(sim.startScan());
    CHECK_FALSE(sim.scan().running);

    sim.debugEnergy().debugSetReserve(1000.f);
    REQUIRE(sim.virtualizeVehicle(Bike));
    CHECK(sim.energy().reserve() == doctest::Approx(1000.f - P.costVehicleVirtualization));
    REQUIRE(sim.startScan());
    CHECK(sim.energy().reserve() == doctest::Approx(1000.f - P.costVehicleVirtualization - P.costSuperscan));
    CHECK(sim.energy().consumed(PowerSystem::Superscan) == doctest::Approx(P.costSuperscan));
}

TEST_CASE("Systèmes non essentiels : coupure, refus, effets sur les commandes")
{
    TestWorld w;
    auto& sim = w.sim;
    CHECK_FALSE(sim.setPower(PowerSystem::Noyau, false));
    CHECK_FALSE(sim.setPower(PowerSystem::Lyokoguerriers, false));
    CHECK(w.logged("système essentiel"));

    // Superscan coupé : lancement refusé ; coupé pendant un balayage : interrompu.
    REQUIRE(sim.setPower(PowerSystem::Superscan, false));
    CHECK_FALSE(sim.startScan());
    CHECK(w.logged("Superscan hors tension"));
    REQUIRE(sim.setPower(PowerSystem::Superscan, true));
    REQUIRE(sim.startScan());
    REQUIRE(sim.setPower(PowerSystem::Superscan, false));
    CHECK_FALSE(sim.scan().running);
    CHECK(w.logged("Superscan interrompu"));

    // Scanners : pas de coupure pendant un transfert ; hors tension, transfert refusé.
    sim.requestTransfer({Yumi}, 1, false);
    CHECK_FALSE(sim.setPower(PowerSystem::Scanners, false));
    CHECK(w.logged("procédure de transfert est en cours"));
    sim.devirtualize({Yumi}); // annulation de la procédure
    REQUIRE(sim.setPower(PowerSystem::Scanners, false));
    sim.requestTransfer({Odd}, 1, true);
    CHECK(sim.warriors()[Odd].state == WState::Terre);
    CHECK(w.logged("Scanners hors tension"));
    w.run(0.1f);
    CHECK(sim.energy().load(PowerSystem::Scanners) == 0.f);
    CHECK(sim.energy().consumption() == doctest::Approx(P.noyau + P.holomap));
}

TEST_CASE("Mode économie : coupe ce qui est inutilisé, épargne ce qui travaille")
{
    TestWorld w;
    auto& sim = w.sim;
    REQUIRE(sim.startScan());
    sim.requestTransfer({Aelita}, 1, false);
    sim.economyMode();
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Holomap));
    CHECK(sim.energy().enabled(PowerSystem::Superscan)); // balayage en cours : laissé
    CHECK(sim.energy().enabled(PowerSystem::Scanners));  // transfert en cours : laissé
    CHECK(sim.scan().running);
    sim.devirtualize({Aelita});
    w.run(Simulation::ScanDuration + 0.2f);
    sim.economyMode();
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Superscan));
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Scanners));
}

TEST_CASE("Dévirtualisation de sécurité : toujours possible, scanners coupés et réserve vide")
{
    TestWorld w;
    auto& sim = w.sim;
    placeAll(sim, 1);
    REQUIRE(sim.setPower(PowerSystem::Scanners, false));
    sim.debugEnergy().debugSetReserve(0.f);
    sim.devirtualize({Aelita, Ulrich, Yumi, Odd});
    w.run(Simulation::DevirtualizationTime + 0.2f);
    for (const auto& wr : sim.warriors())
        CHECK(wr.state == WState::Terre);
    CHECK(sim.energy().reserve() >= 0.f);
}

TEST_CASE("Épuisement : délestage progressif, fonctions essentielles préservées, réserve jamais négative")
{
    TestWorld w;
    auto& sim = w.sim;
    placeAll(sim, 1);
    sim.debugEnergy().debugSetReserve(1000.f);
    REQUIRE(sim.virtualizeVehicle(Wing));
    REQUIRE(sim.virtualizeVehicle(Bike));
    REQUIRE(sim.startScan());
    w.run(Simulation::VehicleVirtualizationTime + 0.1f);
    sim.debugBoard(Ulrich, Bike); // l'Overbike a un pilote : délesté après les véhicules vides
    REQUIRE(sim.energy().balance() < 0.f);
    sim.debugEnergy().debugSetReserve(5.f);
    for (int i = 0; i < 600; ++i)
    {
        w.run(1.f / 30.f, 1.f / 30.f);
        REQUIRE(sim.energy().reserve() >= 0.f);
    }
    CHECK(w.logged("Réserve énergétique épuisée"));
    CHECK(w.logged("Délestage automatique : superscan"));
    CHECK(w.logged("Délestage automatique : holomap"));
    CHECK_FALSE(sim.scan().running);
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Holomap));
    // Bilan revenu à l'équilibre : les Lyokoguerriers sont toujours là.
    CHECK(sim.energy().balance() >= 0.f);
    for (const auto& wr : sim.warriors())
        CHECK(wr.state == WState::Lyoko);
}

TEST_CASE("Délestage : un équipage au-dessus du vide n'est jamais largué")
{
    TestWorld w;
    auto& sim = w.sim;
    Terrain t(Sector::W, Sector::H);
    for (int y = 20; y <= 30; ++y)
        for (int x = 5; x <= 20; ++x)
            t.addSpan({x, y}, {3.f, 5.f, true});
    t.finalize();
    sim.sector(2).debugSetTerrain(std::move(t));
    sim.debugPlace(Yumi, 2, {10, 25});
    sim.debugPlaceVehicle(Wing, 2, {40, 25}); // au-dessus de la mer numérique
    sim.debugBoard(Yumi, Wing);
    // Déficit : quatre guerriers + trois véhicules (22 + 16 + 10 = 48 kW > 40 kW de production).
    for (int i : {Aelita, Ulrich, Odd})
        sim.debugPlace(i, 1, sim.sector(1).arrival());
    sim.debugPlaceVehicle(Bike, 1, sim.sector(1).arrival());
    sim.debugPlaceVehicle(static_cast<int>(VehicleType::Overboard), 1, sim.sector(1).arrival());
    sim.debugEnergy().debugSetReserve(0.f);
    w.run(2.f);
    // Véhicules vides délestés ; l'Overwing, au-dessus du vide avec Yumi, est conservé.
    CHECK_FALSE(sim.vehicle(Bike).present());
    CHECK_FALSE(sim.vehicle(static_cast<int>(VehicleType::Overboard)).present());
    CHECK(w.logged("Délestage automatique : Overbike"));
    CHECK(sim.energy().balance() < 0.f); // déficit résiduel : seule la production alimente
    CHECK(sim.energy().reserve() == 0.f);
    CHECK(sim.vehicle(Wing).present());
    CHECK(sim.warriors()[Yumi].vehicle == Wing);
    CHECK(sim.warriors()[Yumi].state == WState::Lyoko);
}

TEST_CASE("Retour vers le passé : coûteux, refusé faute d'énergie, ne rend pas l'énergie dépensée")
{
    TestWorld w;
    auto& sim = w.sim;
    foilAttack(w, 2);
    sim.debugEnergy().debugSetReserve(P.costReturnToPast - 10.f);
    CHECK_FALSE(sim.returnToPast());
    CHECK(w.logged("Énergie insuffisante pour le retour vers le passé"));
    CHECK(sim.canReturnToPast()); // toujours disponible une fois la réserve reconstituée

    sim.debugEnergy().debugSetReserve(3000.f);
    const float consumedBefore = sim.energy().consumed(PowerSystem::Rvlp);
    REQUIRE(sim.returnToPast());
    CHECK(sim.energy().reserve() == doctest::Approx(3000.f - P.costReturnToPast));
    CHECK(sim.energy().consumed(PowerSystem::Rvlp) == doctest::Approx(consumedBefore + P.costReturnToPast));
    // Le temps est remonté, pas la réserve : aucune récupération après coup.
    const float r = sim.energy().reserve();
    w.run(0.5f);
    CHECK(sim.energy().reserve() <= r + 0.5f * P.production + 1e-3f);
    CHECK(sim.energy().reserve() < 3000.f);
    // Les systèmes coupés le restent (choix de Jérémie, monde réel).
}

TEST_CASE("Retour vers le passé d'urgence : jamais refusé, réserve vidée au plus à zéro")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    REQUIRE(w.runUntil([&] { return sim.attack().danger >= 99.f; }, Simulation::DangerDuration + 5.f, 0.25f));
    sim.debugEnergy().debugSetReserve(200.f);
    REQUIRE(w.runUntil([&] { return !sim.attack().active; }, 10.f, 0.25f));
    CHECK(w.logged("Retour vers le passé d'urgence"));
    CHECK(w.logged("Réserve énergétique vidée"));
    CHECK(sim.energy().reserve() >= 0.f);
    CHECK(sim.returnsToPast() == 1);
}

TEST_CASE("Alertes du pupitre : seuil bas puis critique annoncés une seule fois")
{
    TestWorld w;
    auto& sim = w.sim;
    placeAll(sim, 1);
    REQUIRE(sim.virtualizeVehicle(Wing));
    REQUIRE(sim.virtualizeVehicle(Bike));
    REQUIRE(sim.startScan());
    // Bilan négatif : 30 + 16 + 7 + 10 - 40 = -23 kW.
    sim.debugEnergy().debugSetReserve(P.capacity * P.lowThreshold + 20.f);
    w.run(8.f);
    auto count = [&](const std::string& n)
    {
        return std::count_if(w.logs.begin(), w.logs.end(),
                             [&](const auto& l) { return l.second.find(n) != std::string::npos; });
    };
    CHECK(count("Réserve énergétique basse") == 1);
    CHECK(w.logged("energie economie"));
    sim.debugEnergy().debugSetReserve(P.capacity * P.criticalThreshold + 20.f);
    w.run(8.f);
    CHECK(count("RÉSERVE ÉNERGÉTIQUE CRITIQUE") == 1);
}
