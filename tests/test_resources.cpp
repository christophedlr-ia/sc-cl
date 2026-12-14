// Tests des ressources informatiques : mémoire (réservations, allocations, refus, libérations),
// puissance de calcul (répartition par priorité, ralentissements, planchers) et interactions avec
// le système énergétique.
#include "Helpers.hpp"

#include <algorithm>

#include <doctest/doctest.h>

namespace
{
constexpr int Aelita = 0, Ulrich = 1, Yumi = 2, Odd = 3;
constexpr int Bike = static_cast<int>(VehicleType::Overbike);
constexpr int Board = static_cast<int>(VehicleType::Overboard);
constexpr int Wing = static_cast<int>(VehicleType::Overwing);
const ResourceParams& R = resourceParams();

void placeAll(Simulation& sim, int sector)
{
    for (int i = 0; i < 4; ++i)
        sim.debugPlace(i, sector, sim.sector(sector).arrival());
}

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

// Limite la mémoire de façon à laisser exactement `free` Mo libres dans l'état actuel.
void leaveFree(TestWorld& w, float free)
{
    w.run(1.f / 60.f);
    w.sim.debugResources().debugSetMemoryCapacity(w.sim.resources().memoryUsed() + free);
}

std::ptrdiff_t count(const TestWorld& w, const std::string& needle)
{
    return std::count_if(w.logs.begin(), w.logs.end(),
                         [&](const auto& l) { return l.second.find(needle) != std::string::npos; });
}
} // namespace

TEST_CASE("Paramètres : sans l'atelier, ni la mémoire ni le calcul ne limitent le jeu")
{
    float vehMem = 0.f, vehCpu = 0.f;
    for (int v = 0; v < VehicleCount; ++v)
    {
        vehMem += R.memVehicle[v];
        vehCpu += R.cpuVehicle[v];
    }
    // Pire cas : trois procédures + un guerrier sur Lyoko, ou quatre guerriers virtualisés.
    const float crew = std::max(3.f * R.memProcedure + R.memWarrior, 4.f * R.memWarrior);
    const float peakMem = R.memNoyau + R.memLyoko + R.memHolomap + R.memSuperscanActive + R.memScannerStandby + crew +
                          vehMem;
    CHECK(peakMem + R.memReturnToPast <= R.memory);
    CHECK(R.memWarrior <= R.memProcedure); // la virtualisation ne réclame jamais plus de mémoire
    const float crewCpu = std::max(3.f * R.cpuProcedure + R.cpuWarrior, 4.f * R.cpuWarrior);
    CHECK(R.cpuNoyau + R.cpuHolomap + R.cpuSuperscanActive + R.cpuScannerStandby + crewCpu + vehCpu <= R.cpu);
    // Les planchers des programmes critiques tiennent toujours dans la capacité.
    CHECK((R.cpuNoyau + 4.f * R.cpuWarrior) * R.floorCritical <= R.cpu);
    // L'atelier, lui, fait déborder : c'est le programme à arrêter.
    CHECK(peakMem + R.memAtelier > R.memory);
}

TEST_CASE("Répartition du calcul : priorités, prorata, planchers")
{
    ResourceGrid g;
    g.setCpuDemand(PowerSystem::Noyau, 30.f);
    g.setCpuDemand(PowerSystem::Scanners, 24.f);
    g.setCpuDemand(PowerSystem::Superscan, 12.f);
    g.allocate();
    CHECK_FALSE(g.saturated());
    for (Program s : {PowerSystem::Noyau, PowerSystem::Scanners, PowerSystem::Superscan, PowerSystem::Atelier})
        CHECK(g.speed(s) == 1.f); // exactement 1 : durées inchangées

    // Saturation : l'atelier (basse priorité) prend ce qui reste, les autres sont servis en entier.
    g.setCpuDemand(PowerSystem::Atelier, 50.f);
    g.allocate();
    CHECK(g.saturated());
    CHECK(g.speed(PowerSystem::Scanners) == 1.f);
    CHECK(g.speed(PowerSystem::Superscan) == 1.f);
    CHECK(g.cpu(PowerSystem::Atelier) == doctest::Approx(100.f - 66.f));
    CHECK(g.cpuUsed() == doctest::Approx(100.f));

    // Atelier en priorité haute : il partage avec les scanners ; le superscan tombe à son plancher.
    REQUIRE(g.setPriority(PowerSystem::Atelier, Priority::Haute));
    g.allocate();
    CHECK(g.speed(PowerSystem::Noyau) == 1.f);
    CHECK(g.speed(PowerSystem::Superscan) == doctest::Approx(R.floorOther));
    CHECK(g.speed(PowerSystem::Scanners) == doctest::Approx(g.speed(PowerSystem::Atelier)).epsilon(0.05));
    CHECK(g.speed(PowerSystem::Scanners) < 1.f);
    CHECK(g.cpuUsed() <= g.cpuCapacity() + 1e-3f);

    // Les programmes critiques ont une priorité fixe ; « critique » n'est pas attribuable.
    CHECK_FALSE(g.setPriority(PowerSystem::Noyau, Priority::Basse));
    CHECK_FALSE(g.setPriority(PowerSystem::Lyokoguerriers, Priority::Basse));
    CHECK_FALSE(g.setPriority(PowerSystem::Holomap, Priority::Critique));
    CHECK(g.priority(PowerSystem::Noyau) == Priority::Critique);

    // Capacité dérisoire : les critiques passent d'abord, jamais à l'arrêt complet.
    g.debugSetCpuCapacity(10.f);
    g.allocate();
    CHECK(g.speed(PowerSystem::Noyau) > 0.f);
    CHECK(g.cpu(PowerSystem::Noyau) == doctest::Approx(10.f));
    CHECK(g.cpuUsed() <= 10.f + 1e-3f);
}

TEST_CASE("Mémoire : réservations du noyau et de Lyoko, occupation selon l'état")
{
    TestWorld w;
    auto& sim = w.sim;
    w.run(1.f / 60.f);
    const ResourceGrid& r = sim.resources();
    CHECK(r.memoryReserved() == R.memNoyau + R.memLyoko);
    CHECK(r.memoryUsed() == R.memNoyau + R.memLyoko + R.memHolomap + R.memSuperscanStandby + R.memScannerStandby);
    CHECK(r.memory(PowerSystem::Atelier) == 0.f); // arrêté au démarrage
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Atelier));

    placeAll(sim, 1);
    REQUIRE(sim.virtualizeVehicle(Wing));
    REQUIRE(sim.startScan());
    w.run(1.f / 60.f);
    CHECK(r.memory(PowerSystem::Lyokoguerriers) == 4.f * R.memWarrior);
    CHECK(r.memory(PowerSystem::Vehicules) == R.memVehicle[Wing]);
    CHECK(r.memory(PowerSystem::Superscan) == R.memSuperscanActive);
    CHECK(r.memoryFree() == doctest::Approx(r.memoryCapacity() - r.memoryUsed()));
}

TEST_CASE("Comportement préservé : partie complète sans refus ni ralentissement")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    REQUIRE(sim.startScan());
    sim.requestTransfer({Ulrich, Yumi, Odd, Aelita}, 1, true);
    bool slowed = false;
    for (int i = 0; i < 60 * 12; ++i)
    {
        w.run(1.f / 60.f);
        for (int s = 0; s < PowerSystemCount; ++s)
            slowed = slowed || sim.resources().speed(static_cast<Program>(s)) != 1.f;
        if (i == 60 * 6)
            for (int v : {Bike, Board, Wing})
                CHECK(sim.virtualizeVehicle(v));
    }
    CHECK_FALSE(slowed);
    CHECK_FALSE(w.logged("Mémoire insuffisante"));
    CHECK_FALSE(w.logged("saturée"));
    for (const auto& wr : sim.warriors())
        CHECK(wr.state == WState::Lyoko);
}

TEST_CASE("Lancement refusé faute de mémoire, avec le motif ; arrêt d'un programme pour libérer")
{
    TestWorld w;
    auto& sim = w.sim;
    leaveFree(w, R.memAtelier - 20.f);
    const float load = sim.energy().consumption();
    CHECK_FALSE(sim.setPower(PowerSystem::Atelier, true));
    CHECK(w.logged("Mémoire insuffisante pour lancer l'atelier : 384 Mo requis, 364 Mo disponibles"));
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Atelier)); // état inchangé, rien de consommé
    CHECK(sim.energy().consumption() == load);

    // Jérémie arrête l'holomap (48 Mo) : l'atelier tient désormais.
    REQUIRE(sim.setPower(PowerSystem::Holomap, false));
    CHECK(w.logged("Holomap : mis hors tension (48 Mo libérés)"));
    REQUIRE(sim.setPower(PowerSystem::Atelier, true));
    w.run(1.f / 60.f);
    CHECK(sim.resources().memory(PowerSystem::Atelier) == R.memAtelier);
    CHECK(sim.energy().load(PowerSystem::Atelier) == energyParams().atelier); // même état pour l'énergie
    CHECK(sim.resources().memoryFree() == doctest::Approx(R.memAtelier - 20.f + R.memHolomap - R.memAtelier));
}

TEST_CASE("Scanners : transfert en attente faute de mémoire, repris dès qu'elle se libère")
{
    TestWorld w;
    auto& sim = w.sim;
    leaveFree(w, 2.f * R.memProcedure + 10.f);
    sim.requestTransfer({Ulrich, Yumi, Odd}, 1, false);
    w.run(0.1f);
    CHECK(sim.warriors()[Ulrich].state == WState::Transfert);
    CHECK(sim.warriors()[Yumi].state == WState::Transfert);
    CHECK(sim.warriors()[Odd].state == WState::Attente); // un scanner est libre, mais pas la mémoire
    CHECK(sim.scanners()[2] == -1);
    CHECK(count(w, "Mémoire insuffisante pour le transfert d'Odd") == 1);
    w.run(1.f); // nouvelles tentatives silencieuses
    CHECK(count(w, "Mémoire insuffisante pour le transfert d'Odd") == 1);
    CHECK_FALSE(w.logged("Odd attend qu'un scanner se libère"));
    CHECK(ofName("Yumi") == "de Yumi");
    CHECK(ofName("Aelita") == "d'Aelita");

    REQUIRE(sim.setPower(PowerSystem::Holomap, false)); // 10 + 48 < 64 : pas encore assez
    w.run(0.1f);
    CHECK(sim.warriors()[Odd].state == WState::Attente);
    REQUIRE(sim.setPower(PowerSystem::Superscan, false)); // 10 + 48 + 16 ≥ 64
    w.run(1.f / 60.f);
    CHECK(sim.warriors()[Odd].state == WState::Transfert);
    CHECK(sim.resources().memoryUsed() <= sim.resources().memoryCapacity());
}

TEST_CASE("Allocations simultanées : deux demandes dans le même pas ne dépassent jamais la capacité")
{
    TestWorld w;
    auto& sim = w.sim;
    placeAll(sim, 1);
    leaveFree(w, R.memVehicle[Bike] + 10.f);
    // Même pas de simulation : la seconde demande voit la mémoire prise par la première.
    CHECK(sim.virtualizeVehicle(Bike));
    CHECK_FALSE(sim.virtualizeVehicle(Board));
    CHECK(w.logged("Mémoire insuffisante pour virtualiser l'Overboard"));
    CHECK_FALSE(sim.vehicle(Board).present());

    // Superscan et véhicule dans le même pas : un seul passe.
    TestWorld w2;
    auto& s2 = w2.sim;
    placeAll(s2, 1);
    leaveFree(w2, R.memSuperscanActive - R.memSuperscanStandby + 10.f);
    const float reserve = s2.energy().reserve();
    CHECK(s2.startScan());
    CHECK_FALSE(s2.virtualizeVehicle(Wing));
    CHECK(s2.energy().reserve() == doctest::Approx(reserve - energyParams().costSuperscan)); // véhicule non facturé
    w2.run(1.f / 60.f);
    CHECK(s2.resources().memoryUsed() <= s2.resources().memoryCapacity() + 1e-3f);
}

TEST_CASE("Libération : fin, annulation et interruption rendent la mémoire")
{
    TestWorld w;
    auto& sim = w.sim;
    w.run(1.f / 60.f);
    const float idle = sim.resources().memoryUsed();

    // Annulation d'un transfert.
    sim.requestTransfer({Ulrich}, 1, false);
    w.run(0.1f);
    CHECK(sim.resources().memoryUsed() == idle + R.memProcedure);
    sim.devirtualize({Ulrich});
    w.run(1.f / 60.f);
    CHECK(sim.resources().memoryUsed() == idle);

    // Fin normale : la procédure laisse place au seul profil du Lyokoguerrier.
    sim.requestTransfer({Yumi}, 1, true);
    REQUIRE(w.runUntil([&] { return sim.warriors()[Yumi].state == WState::Lyoko; }, 10.f));
    w.run(1.f / 60.f);
    CHECK(sim.resources().memoryUsed() == idle + R.memWarrior);

    // Véhicule dévirtualisé, superscan interrompu, guerrier rematérialisé.
    REQUIRE(sim.virtualizeVehicle(Bike, Yumi));
    REQUIRE(sim.startScan());
    w.run(Simulation::VehicleVirtualizationTime + 0.1f);
    CHECK(sim.resources().memoryUsed() == idle + R.memWarrior + R.memVehicle[Bike] + R.memSuperscanActive -
                                              R.memSuperscanStandby);
    REQUIRE(sim.devirtualizeVehicle(Bike));
    REQUIRE(sim.setPower(PowerSystem::Superscan, false));
    sim.devirtualize({Yumi});
    w.run(Simulation::DevirtualizationTime + 0.2f);
    CHECK(sim.resources().memoryUsed() == idle - R.memSuperscanStandby);
}

TEST_CASE("Virtualisation : jamais refusée faute de mémoire une fois dans le scanner")
{
    TestWorld w;
    auto& sim = w.sim;
    leaveFree(w, R.memProcedure);
    sim.requestTransfer({Odd}, 2, true);
    REQUIRE(w.runUntil([&] { return sim.warriors()[Odd].state == WState::Lyoko; }, 10.f));
    CHECK_FALSE(w.logged("Mémoire insuffisante"));
}

TEST_CASE("Calcul saturé : opérations ralenties mais jamais bloquées ; la priorité se change")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.debugResources().debugSetCpuCapacity(60.f);
    REQUIRE(sim.setPower(PowerSystem::Atelier, true));
    REQUIRE(sim.startScan());
    w.run(1.f);
    // Atelier en basse priorité : il absorbe la saturation, le superscan va à pleine vitesse.
    CHECK(sim.resources().saturated());
    CHECK(sim.resources().speed(PowerSystem::Superscan) == 1.f);
    CHECK(sim.resources().speed(PowerSystem::Atelier) < 0.5f);
    CHECK(count(w, "Puissance de calcul saturée") == 1);

    REQUIRE(sim.setPriority(PowerSystem::Atelier, Priority::Haute));
    CHECK(w.logged("Atelier : priorité haute"));
    const float before = sim.scan().progress;
    w.run(2.f);
    CHECK(sim.resources().speed(PowerSystem::Superscan) == doctest::Approx(R.floorOther));
    CHECK(sim.scan().progress - before == doctest::Approx(2.f * R.floorOther / Simulation::ScanDuration).epsilon(0.05));
    // Plancher garanti : le balayage finit quand même.
    REQUIRE(w.runUntil([&] { return !sim.scan().running; }, Simulation::ScanDuration / R.floorOther + 1.f, 0.1f));
    CHECK(sim.scan().progress == 1.f);

    // Transfert ralenti, mais terminé.
    sim.requestTransfer({Ulrich}, 1, true);
    CHECK(w.runUntil([&] { return sim.warriors()[Ulrich].state == WState::Lyoko; }, 60.f, 0.1f));
    CHECK(count(w, "Puissance de calcul saturée") == 1); // annoncée une seule fois

    // Atelier arrêté : fin de la saturation annoncée après le délai de calme.
    REQUIRE(sim.setPower(PowerSystem::Atelier, false));
    w.run(R.cpuCalm + 0.5f);
    CHECK(w.logged("fin des ralentissements"));
    CHECK_FALSE(sim.resources().saturated());
}

TEST_CASE("Dévirtualisation de sécurité : critique, achevée même en pleine saturation")
{
    TestWorld w;
    auto& sim = w.sim;
    placeAll(sim, 1);
    sim.debugResources().debugSetCpuCapacity(20.f); // sous les planchers critiques
    sim.debugResources().debugSetMemoryCapacity(10.f); // mémoire « pleine »
    w.run(0.5f);
    sim.devirtualize({Aelita, Ulrich, Yumi, Odd});
    CHECK(w.runUntil(
        [&]
        {
            return std::all_of(sim.warriors().begin(), sim.warriors().end(),
                               [](const Warrior& wr) { return wr.state == WState::Terre; });
        },
        Simulation::DevirtualizationTime / (R.floorCritical * 0.4f) + 0.5f));
}

TEST_CASE("Retour vers le passé : pic de mémoire requis ; refus motivé sans dépense d'énergie")
{
    TestWorld w;
    auto& sim = w.sim;
    foilAttack(w, 2);
    leaveFree(w, R.memReturnToPast - 40.f);
    const float reserve = sim.energy().reserve();
    CHECK_FALSE(sim.returnToPast());
    CHECK(w.logged("Mémoire insuffisante pour le retour vers le passé"));
    CHECK(sim.energy().reserve() == reserve);
    CHECK(sim.energy().consumed(PowerSystem::Rvlp) == 0.f);
    CHECK(sim.canReturnToPast());

    REQUIRE(sim.setPower(PowerSystem::Holomap, false));
    REQUIRE(sim.returnToPast());
    w.run(1.f / 60.f);
    // Tout est rendu : plus de guerrier, plus de véhicule, plus de pic.
    CHECK(sim.resources().memory(PowerSystem::Lyokoguerriers) == 0.f);
    CHECK(sim.resources().memory(PowerSystem::Rvlp) == 0.f);
}

TEST_CASE("Retour vers le passé d'urgence : jamais refusé, même mémoire et calcul saturés")
{
    TestWorld w;
    auto& sim = w.sim;
    sim.forceAttack(1);
    placeAll(sim, 0);
    sim.debugResources().debugSetMemoryCapacity(10.f);
    sim.debugResources().debugSetCpuCapacity(5.f);
    REQUIRE(w.runUntil([&] { return !sim.attack().active; }, Simulation::DangerDuration + 10.f, 0.25f));
    CHECK(w.logged("Retour vers le passé d'urgence"));
    CHECK(sim.returnsToPast() == 1);
    for (const auto& wr : sim.warriors())
        CHECK(wr.state == WState::Terre);
}

TEST_CASE("Énergie et ressources : un seul état par programme, économie et délestage libèrent la mémoire")
{
    TestWorld w;
    auto& sim = w.sim;
    REQUIRE(sim.setPower(PowerSystem::Atelier, true));
    CHECK(w.logged("Atelier : programme lancé"));
    w.run(1.f / 60.f);
    const float used = sim.resources().memoryUsed();

    // Mode économie : l'atelier est arrêté en premier, sa mémoire est rendue.
    sim.economyMode();
    CHECK(w.logged("Atelier : programme arrêté (384 Mo libérés)"));
    CHECK(w.logged("mémoire libre"));
    w.run(1.f / 60.f);
    CHECK(sim.resources().memoryUsed() < used - R.memAtelier + 1.f);
    CHECK(sim.resources().cpuDemand(PowerSystem::Atelier) == 0.f);

    // Délestage énergétique : l'atelier part avant tout le reste (mémoire hors de cause ici).
    sim.debugResources().debugSetMemoryCapacity(4096.f);
    REQUIRE(sim.setPower(PowerSystem::Holomap, true));
    REQUIRE(sim.setPower(PowerSystem::Atelier, true));
    placeAll(sim, 1);
    for (int v : {Bike, Board, Wing})
        REQUIRE(sim.virtualizeVehicle(v));
    sim.debugEnergy().debugSetReserve(0.f);
    w.run(1.f / 60.f);
    CHECK(w.logged("Délestage automatique : atelier"));
    CHECK_FALSE(sim.energy().enabled(PowerSystem::Atelier));
    CHECK(sim.energy().enabled(PowerSystem::Holomap)); // un élément par pas
    CHECK(sim.resources().memory(PowerSystem::Atelier) == 0.f);
}

TEST_CASE("Alertes : mémoire presque saturée annoncée une fois, puis rétablie")
{
    TestWorld w;
    auto& sim = w.sim;
    REQUIRE(sim.setPower(PowerSystem::Atelier, true));
    w.run(0.5f);
    CHECK(sim.resources().memoryRatio() < R.memoryAlert);
    sim.requestTransfer({Ulrich, Yumi}, 1, false); // 864 + 128 = 992 Mo ≥ 90 %
    w.run(1.f);
    CHECK(count(w, "Mémoire presque saturée") == 1);
    w.run(1.f);
    CHECK(count(w, "Mémoire presque saturée") == 1);
    REQUIRE(sim.setPower(PowerSystem::Atelier, false));
    w.run(0.1f);
    CHECK(w.logged("Mémoire disponible"));
}
