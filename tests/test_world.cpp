#include "Helpers.hpp"
#include "Noise.hpp"
#include "Sector.hpp"

#include <doctest/doctest.h>

#include <cstdlib>

TEST_CASE("Le bruit est déterministe et borné")
{
    const Noise a(42), b(42);
    for (int i = 0; i < 200; ++i)
    {
        const float x = i * 0.37f, y = i * 0.91f;
        CHECK(a.value(x, y) == b.value(x, y));
        CHECK(a.fbm(x, y) >= 0.f);
        CHECK(a.fbm(x, y) <= 1.f);
        CHECK(a.ridged(x, y) >= 0.f);
        CHECK(a.ridged(x, y) <= 1.f);
    }
}

TEST_CASE("Génération des territoires")
{
    for (int t = 0; t < TerritoryCount; ++t)
    {
        CAPTURE(t);
        const Sector s(static_cast<Territory>(t), 1234u + t);
        const Sector same(static_cast<Territory>(t), 1234u + t);

        SUBCASE("déterministe pour une même graine")
        {
            CHECK(s.arrival() == same.arrival());
            REQUIRE(s.towers().size() == same.towers().size());
            for (std::size_t i = 0; i < s.towers().size(); ++i)
                CHECK(s.towers()[i].cell == same.towers()[i].cell);
        }
        SUBCASE("surface praticable suffisante, six tours accessibles")
        {
            CHECK(s.walkableCount() > Sector::W * Sector::H / 5);
            CHECK(s.towers().size() == 6);
            CHECK(s.walkable(s.arrival()));
            for (const auto& tower : s.towers())
            {
                CHECK(s.walkable(tower.cell));
                CHECK_FALSE(s.path(s.arrival(), tower.cell).empty());
            }
        }
        SUBCASE("bords du territoire toujours vides")
        {
            for (int x = 0; x < Sector::W; ++x)
            {
                CHECK_FALSE(s.walkable({x, 0}));
                CHECK_FALSE(s.walkable({x, Sector::H - 1}));
            }
        }
    }
}

TEST_CASE("Chemins A*")
{
    const Sector s(Territory::Montagne, 99u);
    const Vec2i from = s.arrival();
    const Vec2i to = s.towers().front().cell;
    const auto path = s.path(from, to);
    REQUIRE_FALSE(path.empty());
    CHECK(path.back() == to);

    Vec2i prev = from;
    for (const auto& c : path)
    {
        CHECK(s.walkable(c));
        CHECK(std::abs(c.x - prev.x) <= 1);
        CHECK(std::abs(c.y - prev.y) <= 1);
        // Pas de coin coupé en diagonale.
        if (c.x != prev.x && c.y != prev.y)
        {
            CHECK(s.walkable({c.x, prev.y}));
            CHECK(s.walkable({prev.x, c.y}));
        }
        prev = c;
    }

    CHECK(s.path(from, {0, 0}).empty()); // case vide : impossible
    CHECK(s.path(from, from).empty());
}

TEST_CASE("Normalisation des commandes")
{
    CHECK(util::fold("Dévirtualiser") == "devirtualiser");
    CHECK(util::fold("FORÊT") == "foret");
    CHECK(util::fold("Désert") == "desert");
    CHECK(util::split("  va   tour 3 ") == std::vector<std::string>{"va", "tour", "3"});
    CHECK(util::replace("{nom} et {nom}", "{nom}", "Odd") == "Odd et Odd");
}

TEST_CASE("Les répliques existent pour chaque personnage")
{
    Rng rng(1);
    for (Hero h : {Hero::Aelita, Hero::Ulrich, Hero::Yumi, Hero::Odd})
        for (VoiceEvent e : {VoiceEvent::AckMove, VoiceEvent::AckRetreat, VoiceEvent::Unreachable, VoiceEvent::Ability,
                             VoiceEvent::Devirtualized})
            CHECK_FALSE(voiceLine(h, e, rng).empty());
    // Seuls Ulrich, Yumi et Odd mettent en garde contre un ordre dangereux.
    CHECK(voiceLine(Hero::Aelita, VoiceEvent::WarnRisky, rng).empty());
    CHECK_FALSE(voiceLine(Hero::Yumi, VoiceEvent::WarnAelitaAttack, rng).empty());
    CHECK_FALSE(voiceLine(Hero::Ulrich, VoiceEvent::WarnAelitaAttack, rng).empty());
}
