// Tests du modèle spatial 3D (Terrain), de la caméra et de leur usage par la simulation.
#include "Camera.hpp"
#include "Helpers.hpp"
#include "Sector.hpp"
#include "Terrain.hpp"

#include <doctest/doctest.h>

#include <numbers>
#include <queue>

namespace
{
constexpr int Aelita = 0, Ulrich = 1;

// A* 2D d'origine (avant le modèle 3D), conservé comme référence : la navigation 3D
// d'un territoire généré (un seul niveau) doit donner exactement les mêmes chemins.
std::vector<Vec2i> referencePath(const Sector& s, Vec2i from, Vec2i to)
{
    constexpr int W = Sector::W, H = Sector::H;
    if (!s.walkable(from) || !s.walkable(to))
        return {};
    std::vector<float> g(W * H, 1e9f);
    std::vector<int> parent(W * H, -1);
    using Node = std::pair<float, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<>> open;
    const int start = from.y * W + from.x;
    const int goal = to.y * W + to.x;
    auto h = [&](int i) { return util::dist(Vec2f{float(i % W), float(i / W)}, Vec2f{float(to.x), float(to.y)}); };
    g[start] = 0.f;
    open.push({h(start), start});
    while (!open.empty())
    {
        const auto [f, i] = open.top();
        open.pop();
        if (i == goal)
            break;
        if (f - h(i) > g[i] + 1e-3f)
            continue;
        const int x = i % W, y = i / W;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (!dx && !dy)
                    continue;
                const Vec2i n{x + dx, y + dy};
                if (!s.walkable(n))
                    continue;
                if (dx && dy && (!s.walkable({x + dx, y}) || !s.walkable({x, y + dy})))
                    continue;
                const int j = n.y * W + n.x;
                const float cost = g[i] + ((dx && dy) ? std::numbers::sqrt2_v<float> : 1.f);
                if (cost < g[j])
                {
                    g[j] = cost;
                    parent[j] = i;
                    open.push({cost + h(j), j});
                }
            }
    }
    if (parent[goal] < 0 && goal != start)
        return {};
    std::vector<Vec2i> out;
    for (int i = goal; i != start; i = parent[i])
        out.push_back({i % W, i / W});
    std::reverse(out.begin(), out.end());
    return out;
}

// Petit monde de test : un sol bas (z = 0..1) de 12×5 cases.
Terrain floorTerrain()
{
    Terrain t(12, 5);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 12; ++x)
            t.addSpan({x, y}, {0.f, 1.f, true});
    return t;
}
} // namespace

TEST_CASE("Un territoire généré est élevé en un modèle 3D cohérent avec la carte 2D")
{
    for (int ti = 0; ti < TerritoryCount; ++ti)
    {
        const auto terr = static_cast<Territory>(ti);
        const TerritoryProfile prof = territoryProfile(terr);
        for (std::uint32_t seed : {3u, 77u, 2024u})
        {
            CAPTURE(ti);
            CAPTURE(seed);
            const Sector s(terr, seed);
            const Terrain& t = s.terrain();
            REQUIRE(t.width() == Sector::W);
            REQUIRE(t.height() == Sector::H);
            for (int y = 0; y < Sector::H; ++y)
                for (int x = 0; x < Sector::W; ++x)
                {
                    const Vec2i c{x, y};
                    // La projection vue de dessus du modèle redonne exactement l'empreinte 2D.
                    CHECK(s.walkable(c) == (t.levels(c) > 0));
                    if (!s.walkable(c))
                    {
                        CHECK(s.altitude(c) == Terrain::SeaLevel);
                        continue;
                    }
                    CHECK(t.levels(c) == 1);
                    const float z = s.altitude(c);
                    CHECK(z >= prof.baseAltitude);
                    CHECK(z <= prof.baseAltitude + prof.amplitude);
                    // Toute case voisine praticable reste gravissable : pas de mur caché.
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (s.walkable({x + dx, y + dy}))
                                CHECK(std::abs(s.altitude({x + dx, y + dy}) - z) <= Terrain::MaxStep);
                }
            // Les tours sont posées sur une plateforme.
            for (const auto& tw : s.towers())
                CHECK(t.levels(tw.cell) == 1);
        }
    }
}

TEST_CASE("La navigation 3D reproduit exactement l'ancien A* 2D")
{
    for (int ti = 0; ti < TerritoryCount; ++ti)
    {
        const Sector s(static_cast<Territory>(ti), 500u + ti);
        Rng rng(99u + ti);
        for (int i = 0; i < 60; ++i)
        {
            const Vec2i a = s.randomWalkableNear(rng, s.arrival(), 0.f, 60.f);
            const Vec2i b = s.randomWalkableNear(rng, s.towers()[i % s.towers().size()].cell, 0.f, 30.f);
            CAPTURE(ti);
            CAPTURE(i);
            CHECK(s.path(a, b) == referencePath(s, a, b));
        }
        CHECK(s.path(s.arrival(), {0, 0}).empty());
    }
}

TEST_CASE("Les arbres de la forêt sont des obstacles du modèle, hors des chemins")
{
    const Sector forest(Territory::Foret, 7u);
    REQUIRE_FALSE(forest.terrain().obstacles().empty());
    for (const Obstacle& o : forest.terrain().obstacles())
    {
        CHECK_FALSE(forest.walkable(o.cell));
        CHECK(o.top > forest.altitude(forest.arrival())); // ils dominent les plateformes
        CHECK(o.radius >= 1.f);
        CHECK(o.radius < 2.f);
        // L'obstacle occupe sa colonne par une tranche pleine.
        bool solid = false;
        for (const Span& sp : forest.terrain().column(o.cell))
            solid |= !sp.walkable;
        CHECK(solid);
    }
    CHECK(Sector(Territory::Desert, 7u).terrain().obstacles().empty());
}

TEST_CASE("Altitudes multiples : passage sous un pont, plafond trop bas, obstacle")
{
    // Sol bas + un pont (z = 4) qui enjambe la colonne x = 6 sur toute la hauteur.
    Terrain t = floorTerrain();
    for (int y = 0; y < 5; ++y)
        t.addSpan({6, y}, {3.5f, 4.f, true});
    t.finalize();

    const Vec2i under{6, 2};
    REQUIRE(t.levels(under) == 2);
    CHECK(*t.surface({under, 0}) == doctest::Approx(1.f));
    CHECK(*t.surface({under, 1}) == doctest::Approx(4.f));
    CHECK(t.levelNear(under, 0.8f) == 0);
    CHECK(t.levelNear(under, 4.2f) == 1);
    CHECK(t.topLevel(under) == 1);
    CHECK(*t.groundBelow({6.5f, 2.5f}, 1.f) == doctest::Approx(1.f));
    CHECK(*t.groundBelow({6.5f, 2.5f}, 4.f) == doctest::Approx(4.f));
    CHECK(t.overflightBase({6.5f, 2.5f}) == doctest::Approx(4.f));

    // Au sol, on passe sous le pont (hauteur libre 2,5 ≥ Clearance) en restant au niveau 0.
    const auto low = t.path({{0, 2}, 0}, {{11, 2}, 0});
    REQUIRE_FALSE(low.empty());
    for (const auto& n : low)
        CHECK(n.level == 0);
    // Le pont n'est pas relié au sol (3 > MaxStep pour monter) : inaccessible depuis le bas.
    CHECK(t.path({{0, 2}, 0}, {under, 1}).empty());
    // Mais on peut en sauter (3 ≤ MaxDrop) : le graphe est orienté.
    CHECK(t.canStep({under, 1}, {{7, 2}, 0}));
    CHECK_FALSE(t.canStep({{7, 2}, 0}, {under, 1}));

    // Un plafond trop bas supprime le sol du dessous ; un obstacle planté le bloque aussi.
    Terrain cramped = floorTerrain();
    for (int y = 0; y < 5; ++y)
        cramped.addSpan({6, y}, {2.f, 2.5f, true});
    cramped.addObstacle({{3, 1}, -2.f, 8.f, 1.f});
    cramped.finalize();
    CHECK(cramped.levels({6, 2}) == 1); // seul le dessus du pont reste
    CHECK(cramped.levelNear({6, 2}, 0.f) == 0);
    CHECK(*cramped.surface({{6, 2}, 0}) == doctest::Approx(2.5f));
    CHECK(cramped.levels({3, 1}) == 0);
    // Marche de 1,5 > MaxStep : le pont bas forme un mur, aucun chemin au sol.
    CHECK(cramped.path({{0, 2}, 0}, {{11, 2}, 0}).empty());
}

TEST_CASE("Rampe : on gravit une pente douce mais pas une marche trop haute")
{
    Terrain t(8, 1);
    for (int x = 0; x < 8; ++x)
        t.addSpan({x, 0}, {-1.f, x * 1.f, true}); // pente de 1 par case ≤ MaxStep
    t.finalize();
    CHECK(t.path({{0, 0}, 0}, {{7, 0}, 0}).size() == 7);

    Terrain wall(4, 1);
    for (int x = 0; x < 4; ++x)
        wall.addSpan({x, 0}, {-1.f, x < 2 ? 0.f : 2.f, true});
    wall.finalize();
    CHECK(wall.path({{0, 0}, 0}, {{3, 0}, 0}).empty()); // on ne monte pas
    CHECK(wall.path({{3, 0}, 0}, {{0, 0}, 0}).size() == 3); // on saute en descendant
}

TEST_CASE("Pas de raccourci en coin entre deux niveaux")
{
    Terrain t(2, 2);
    t.addSpan({0, 0}, {0.f, 1.f, true});
    t.addSpan({1, 1}, {0.f, 1.f, true});
    t.addSpan({1, 0}, {0.f, 1.f, true});
    t.addSpan({0, 1}, {5.f, 6.f, true}); // case orthogonale trop haute
    t.finalize();
    CHECK_FALSE(t.canStep({{0, 0}, 0}, {{1, 1}, 0}));
    CHECK(t.path({{0, 0}, 0}, {{1, 1}, 0}).size() == 2); // détour par (1, 0)
}

TEST_CASE("Caméra Plan : la projection de la carte 2D actuelle")
{
    const Camera cam = Camera::plan({348.f, 86.f}, 9.f);
    CHECK(cam.kind() == Camera::Kind::Plan);
    const auto p = cam.project({10.5f, 4.5f, 7.f});
    REQUIRE(p);
    CHECK(p->pos.x == doctest::Approx(348.f + 10.5f * 9.f));
    CHECK(p->pos.y == doctest::Approx(86.f + 4.5f * 9.f));
    // L'altitude ne déplace pas le point vue de dessus ; elle sert au tri (plus haut = plus près).
    CHECK(cam.project({10.5f, 4.5f, 0.f})->pos == p->pos);
    CHECK(cam.project({10.5f, 4.5f, 0.f})->depth > p->depth);
    const auto back = cam.pickPlane(p->pos);
    REQUIRE(back);
    CHECK(back->x == doctest::Approx(10.5f));
    CHECK(back->y == doctest::Approx(4.5f));
}

TEST_CASE("Caméra libre : perspective, déplacements et sélection au sol")
{
    const Vec2f vp{800.f, 600.f};
    // À 10 unités au-dessus du sol, regardant vers l'est (+x).
    Camera cam = Camera::free({0.f, 0.f, 10.f}, 0.f, 0.f, 1.f, vp);
    CHECK(cam.kind() == Camera::Kind::Perspective);
    const auto ahead = cam.project({20.f, 0.f, 10.f});
    REQUIRE(ahead);
    CHECK(ahead->pos.x == doctest::Approx(400.f));
    CHECK(ahead->pos.y == doctest::Approx(300.f));
    CHECK(ahead->depth == doctest::Approx(20.f));
    CHECK(cam.project({20.f, 5.f, 10.f})->pos.x > 400.f);  // le sud est à droite
    CHECK(cam.project({20.f, 0.f, 15.f})->pos.y < 300.f);  // plus haut = plus haut à l'écran
    CHECK(cam.project({20.f, 0.f, 5.f})->pos.y > 300.f);
    CHECK_FALSE(cam.project({-5.f, 0.f, 10.f}));           // derrière la caméra
    // Les objets lointains paraissent plus petits.
    const float near = cam.project({10.f, 1.f, 10.f})->pos.x - 400.f;
    const float far = cam.project({40.f, 1.f, 10.f})->pos.x - 400.f;
    CHECK(near > far);

    // On regarde vers le bas : un pixel de l'écran retombe sur le sol à l'endroit projeté.
    cam.turn(0.f, -0.6f);
    CHECK(cam.pitch() == doctest::Approx(-0.6f));
    const auto ground = cam.project({12.f, 3.f, 0.f});
    REQUIRE(ground);
    const auto picked = cam.pickPlane(ground->pos, 0.f);
    REQUIRE(picked);
    CHECK(picked->x == doctest::Approx(12.f).epsilon(0.001));
    CHECK(picked->y == doctest::Approx(3.f).epsilon(0.001));
    CHECK_FALSE(cam.pickPlane({400.f, 0.f}, 50.f)); // plan au-dessus de la caméra, hors du rayon

    // Avancer suit le cap horizontalement, même en regardant vers le bas.
    cam.move(2.f, 0.f, 0.f);
    CHECK(cam.eye().x == doctest::Approx(2.f));
    CHECK(cam.eye().z == doctest::Approx(10.f));
    cam.turn(std::numbers::pi_v<float> / 2.f, 0.f); // vers le sud
    cam.move(1.f, 0.f, 1.f);
    CHECK(cam.eye().y == doctest::Approx(1.f));
    CHECK(cam.eye().z == doctest::Approx(11.f));
    cam.turn(0.f, 10.f); // tangage borné
    CHECK(cam.pitch() < std::numbers::pi_v<float> / 2.f);
}

TEST_CASE("Vue subjective depuis un Lyokoguerrier")
{
    TestWorld w;
    auto& sim = w.sim;
    const Sector& s = sim.sector(1);
    const Vec2i start = s.arrival();
    sim.debugPlace(Ulrich, 1, start);
    const Warrior& u = sim.warriors()[Ulrich];

    const Camera eye = Camera::subjective(worldPos(u), {0.f, 1.f}, 1.2f, {640.f, 360.f});
    CHECK(eye.eye().z == doctest::Approx(u.alt + Camera::EyeHeight));
    CHECK(eye.yaw() == doctest::Approx(std::numbers::pi_v<float> / 2.f));
    // Ce qui est devant lui (au sud) est au centre de l'image ; ce qui est derrière, invisible.
    const auto front = eye.project(worldPos(u) + Vec3f{0.f, 5.f, Camera::EyeHeight});
    REQUIRE(front);
    CHECK(front->pos.x == doctest::Approx(320.f));
    CHECK_FALSE(eye.project(worldPos(u) + Vec3f{0.f, -5.f, Camera::EyeHeight}));
}

TEST_CASE("Les personnages suivent le relief et regardent où ils vont")
{
    TestWorld w;
    auto& sim = w.sim;
    const int sector = 1; // montagne : relief le plus marqué
    const Sector& s = sim.sector(sector);
    const Vec2i start = s.arrival();
    sim.debugPlace(Ulrich, sector, start);
    const Warrior& u = sim.warriors()[Ulrich];
    CHECK(u.alt == doctest::Approx(s.altitude(start)));

    const Vec2i goal = s.randomWalkableNear(sim.rng(), start, 12.f, 20.f);
    REQUIRE(sim.order(Ulrich, {OrderType::Move, goal}) != OrderResult::Refused);
    w.run(0.1f);
    // L'itinéraire est un chemin du graphe 3D, maillon par maillon.
    REQUIRE_FALSE(u.path.empty());
    for (std::size_t i = 1; i < u.path.size(); ++i)
        CHECK(s.terrain().canStep(u.path[i - 1], u.path[i]));
    CHECK(u.path.back().cell == goal);

    bool climbed = false;
    for (int i = 0; i < 300 && !u.path.empty(); ++i)
    {
        const Vec2f before = u.pos;
        w.run(1.f / 30.f, 1.f / 30.f);
        CHECK(u.alt == doctest::Approx(s.altitude(util::cellOf(u.pos))));
        climbed |= u.alt != s.altitude(start);
        const Vec2f moved = u.pos - before;
        if (util::length(moved) > 1e-3f)
            CHECK(util::dist(u.facing, moved / util::length(moved)) < 1e-3f);
    }
    CHECK(climbed);
    CHECK(util::length(u.facing) == doctest::Approx(1.f));
}

TEST_CASE("Les volants survolent le relief et la mer numérique")
{
    TestWorld w;
    auto& sim = w.sim;
    const Sector& s = sim.sector(0);
    const int id = sim.debugSpawn(MonsterType::Frelion, 0, s.arrival());
    const int crawler = sim.debugSpawn(MonsterType::Kankrelat, 0, s.arrival());
    sim.debugPlace(Aelita, 0, s.arrival());
    w.run(1.f / 60.f);
    const Monster* f = sim.monster(id);
    REQUIRE(f);
    CHECK(f->alt == doctest::Approx(s.terrain().overflightBase(f->pos) + Simulation::FlightHeight));
    CHECK(sim.monster(crawler)->alt == doctest::Approx(s.altitude(util::cellOf(sim.monster(crawler)->pos))));

    // Aelita déploie ses ailes : elle prend de la hauteur, puis se repose au sol.
    const Warrior& a = sim.warriors()[Aelita];
    const float ground = a.alt;
    REQUIRE(sim.useAbility(Aelita));
    w.run(1.f / 60.f);
    CHECK(a.alt > ground + 1.f);
    w.run(a.abilityDuration + 0.2f);
    CHECK(a.alt == doctest::Approx(s.altitude(util::cellOf(a.pos))));
}

// --- Non-régression (revue Codex de la PR #3) ---

TEST_CASE("On ne traverse pas le tablier continu d'un pont pour descendre")
{
    Terrain t(2, 1);
    for (int x = 0; x < 2; ++x)
    {
        t.addSpan({x, 0}, {0.f, 1.f, true});
        t.addSpan({x, 0}, {3.5f, 4.f, true});
    }
    t.finalize();
    CHECK_FALSE(t.canStep({{0, 0}, 1}, {{1, 0}, 0}));
    CHECK(t.path({{0, 0}, 1}, {{1, 0}, 0}).empty());
    CHECK(t.canStep({{0, 0}, 1}, {{1, 0}, 1})); // on reste sur le pont
    CHECK(t.canStep({{0, 0}, 0}, {{1, 0}, 0})); // ou dessous
}

TEST_CASE("Le personnage garde le niveau prévu par son itinéraire")
{
    TestWorld w;
    auto& sim = w.sim;
    // Corniche (z = 4) → sol bas (z = 0) sous une plateforme haute (6,5..7) → sol bas.
    Terrain t(Sector::W, Sector::H);
    t.addSpan({10, 10}, {3.f, 4.f, true});
    t.addSpan({11, 10}, {-1.f, 0.f, true});
    t.addSpan({11, 10}, {6.5f, 7.f, true});
    t.addSpan({12, 10}, {-1.f, 0.f, true});
    t.finalize();
    sim.sector(1).debugSetTerrain(std::move(t));
    REQUIRE(sim.sector(1).walkable({11, 10}));

    sim.debugPlace(Ulrich, 1, {10, 10});
    const Warrior& u = sim.warriors()[Ulrich];
    CHECK(u.alt == doctest::Approx(4.f));
    REQUIRE(sim.order(Ulrich, {OrderType::Move, {12, 10}}) != OrderResult::Refused);
    float highest = -1.f;
    for (int i = 0; i < 120; ++i)
    {
        w.run(1.f / 60.f);
        if (util::cellOf(u.pos).x >= 11)
            highest = std::max(highest, u.alt);
    }
    CHECK(util::cellOf(u.pos) == Vec2i{12, 10});
    CHECK(highest == doctest::Approx(0.f)); // jamais téléporté sur la plateforme à 7
}

TEST_CASE("Le relief généré respecte MaxStep pour toute graine (Montagne 203)")
{
    const Sector m(Territory::Montagne, 203u);
    Rng rng(5u);
    for (int i = 0; i < 40; ++i)
    {
        const Vec2i a = m.randomWalkableNear(rng, m.arrival(), 0.f, 60.f);
        const Vec2i b = m.randomWalkableNear(rng, {82, 19}, 0.f, 6.f);
        CHECK(m.path(a, b) == referencePath(m, a, b));
    }
    CHECK(m.path({82, 19}, {83, 20}) == referencePath(m, {82, 19}, {83, 20}));
    for (std::uint32_t seed = 1; seed < 400; ++seed)
    {
        const Sector s(Territory::Montagne, seed);
        for (int y = 1; y < Sector::H - 1; ++y)
            for (int x = 1; x < Sector::W - 1; ++x)
                if (s.walkable({x, y}))
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (s.walkable({x + dx, y + dy}) &&
                                std::abs(s.altitude({x + dx, y + dy}) - s.altitude({x, y})) > Terrain::MaxStep)
                                FAIL("pente trop forte, graine " << seed);
    }
}

TEST_CASE("Une diagonale ne contourne pas les obstacles des cases orthogonales")
{
    Terrain t(2, 2);
    t.addSpan({0, 0}, {3.f, 4.f, true});
    t.addSpan({1, 1}, {3.f, 4.f, true});
    for (Vec2i c : {Vec2i{1, 0}, Vec2i{0, 1}})
    {
        t.addSpan(c, {0.f, 1.f, true});
        t.addSpan(c, {3.5f, 6.f, false});
    }
    t.finalize();
    CHECK_FALSE(t.canStep({{0, 0}, 0}, {{1, 0}, 0}));
    CHECK_FALSE(t.canStep({{0, 0}, 0}, {{1, 1}, 0}));
    CHECK(t.path({{0, 0}, 0}, {{1, 1}, 0}).empty());
}
