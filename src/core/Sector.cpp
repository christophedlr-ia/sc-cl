#include "Sector.hpp"

#include "Noise.hpp"
#include "Util.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <queue>

const char* territoryName(Territory t)
{
    switch (t)
    {
        case Territory::Foret: return "Forêt";
        case Territory::Montagne: return "Montagne";
        case Territory::Desert: return "Désert";
        case Territory::Banquise: return "Banquise";
    }
    return "?";
}

const char* territoryKey(Territory t)
{
    switch (t)
    {
        case Territory::Foret: return "foret";
        case Territory::Montagne: return "montagne";
        case Territory::Desert: return "desert";
        case Territory::Banquise: return "banquise";
    }
    return "?";
}

Rgb territoryAccent(Territory t)
{
    switch (t)
    {
        case Territory::Foret: return {120, 230, 120};
        case Territory::Montagne: return {200, 160, 255};
        case Territory::Desert: return {255, 190, 90};
        case Territory::Banquise: return {150, 220, 255};
    }
    return {};
}

TerritoryProfile territoryProfile(Territory t)
{
    switch (t)
    {
        case Territory::Foret: return {6.f, 3.f, 2.f};
        case Territory::Montagne: return {10.f, 6.f, 4.f};
        case Territory::Desert: return {8.f, 4.f, 3.f};
        case Territory::Banquise: return {5.f, 1.5f, 1.5f};
    }
    return {6.f, 3.f, 2.f};
}

Sector::Sector(Territory t, std::uint32_t seed) : m_territory(t), m_seed(seed)
{
    generateShape();
    placeTowers();
}

bool Sector::walkable(Vec2i c) const
{
    return inside(c) && m_walk[c.y * W + c.x] != 0;
}

void Sector::generateShape()
{
    const Noise n(m_seed);
    const Noise warp(m_seed * 7u + 13u);
    std::vector<float> field(W * H);
    std::vector<float> relief(W * H, 0.f);

    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
        {
            // Atténuation sur les bords : le territoire flotte au milieu de la mer numérique.
            const float dx = (x - W / 2.f) / (W / 2.f);
            const float dy = (y - H / 2.f) / (H / 2.f);
            const float fall = std::pow(std::max(std::abs(dx), std::abs(dy)), 6.f) * 0.9f;
            const float wx = warp.fbm(x * 0.04f, y * 0.04f, 3) * 10.f;
            const float wy = warp.fbm(x * 0.04f + 31.f, y * 0.04f + 17.f, 3) * 10.f;
            float v = 0.f;
            switch (m_territory)
            {
                case Territory::Foret: // réseau de chemins entre les arbres + quelques clairières
                    v = std::max(n.ridged((x + wx) * 0.035f, (y + wy) * 0.035f, 2),
                                 n.fbm(x * 0.06f, y * 0.06f, 3) - 0.12f);
                    break;
                case Territory::Montagne: // crêtes et plateaux escarpés
                    v = n.ridged((x + wx) * 0.03f, (y + wy) * 0.03f, 3) * 0.75f + n.fbm(x * 0.08f, y * 0.08f, 3) * 0.25f;
                    break;
                case Territory::Desert: // mesas séparées par des canyons
                    v = n.fbm((x + wx * 0.5f) * 0.045f, (y + wy * 0.5f) * 0.045f, 4);
                    break;
                case Territory::Banquise: // plaques de glace reliées par des ponts
                    v = n.fbm((x + wx) * 0.055f, (y + wy) * 0.055f, 4);
                    break;
            }
            field[y * W + x] = v - fall;
            relief[y * W + x] = n.fbm(x * 0.08f + 100.f, y * 0.08f, 4);
        }

    // Seuil choisi par quantile pour obtenir une surface praticable raisonnable.
    std::vector<float> sorted = field;
    std::sort(sorted.begin(), sorted.end());
    for (float ratio = 0.40f; ratio < 0.8f; ratio += 0.04f)
    {
        const float threshold = sorted[static_cast<std::size_t>((1.f - ratio) * (sorted.size() - 1))];
        m_walk.assign(W * H, 0);
        for (int i = 0; i < W * H; ++i)
            m_walk[i] = field[i] > threshold ? 1 : 0;
        // Bordure toujours vide.
        for (int x = 0; x < W; ++x)
            m_walk[x] = m_walk[(H - 1) * W + x] = 0;
        for (int y = 0; y < H; ++y)
            m_walk[y * W] = m_walk[y * W + W - 1] = 0;
        keepLargestRegion();
        const auto count = std::count(m_walk.begin(), m_walk.end(), std::uint8_t{1});
        if (count > W * H * 0.26f)
            break;
    }
    buildTerrain(relief);
}

void Sector::buildTerrain(const std::vector<float>& relief)
{
    // Chaque case praticable devient une plateforme dont le sol suit le relief.
    // L'empreinte 2D (m_walk) est un seul niveau : les écarts entre voisins restent sous
    // Terrain::MaxStep (vérifié par les tests), donc la navigation 3D équivaut à l'ancienne grille.
    const TerritoryProfile prof = territoryProfile(m_territory);
    m_terrain = Terrain(W, H);
    m_terrain.setRelief(relief);
    std::vector<float> top(W * H, 0.f);
    for (int i = 0; i < W * H; ++i)
        top[i] = prof.baseAltitude + relief[i] * prof.amplitude;
    // Limitation de pente : on abaisse les sols jusqu'à ce que deux cases voisines
    // praticables ne diffèrent jamais de plus de MaxStep (marge pour les arrondis).
    // L'équivalence avec l'ancienne grille 2D est ainsi garantie pour toute graine.
    constexpr float Slope = Terrain::MaxStep - 0.01f;
    for (bool changed = true; changed;)
    {
        changed = false;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                if (!m_walk[y * W + x])
                    continue;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if ((dx || dy) && walkable({x + dx, y + dy}) &&
                            top[y * W + x] > top[(y + dy) * W + x + dx] + Slope)
                        {
                            top[y * W + x] = top[(y + dy) * W + x + dx] + Slope;
                            changed = true;
                        }
            }
    }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (m_walk[y * W + x])
                m_terrain.addSpan({x, y}, {top[y * W + x] - prof.thickness, top[y * W + x], true});

    // Forêt : grands arbres plantés dans le vide en bordure des chemins. Ce sont des
    // obstacles pleins dont la canopée surplombe les chemins (sans les bloquer).
    if (m_territory == Territory::Foret)
    {
        std::mt19937 g(m_seed + 77u);
        std::uniform_int_distribution<int> rx(0, W - 1), ry(0, H - 1);
        std::vector<Vec2i> trees;
        for (int i = 0; i < 4000 && trees.size() < 140; ++i)
        {
            const Vec2i c{rx(g), ry(g)};
            if (walkable(c))
                continue;
            bool nearPath = false;
            for (int dy = -2; dy <= 2 && !nearPath; ++dy)
                for (int dx = -2; dx <= 2 && !nearPath; ++dx)
                    nearPath = walkable({c.x + dx, c.y + dy});
            if (!nearPath)
                continue;
            bool tooClose = false; // moins de 24 px à l'échelle historique de 9 px par case
            for (const auto& t : trees)
                tooClose |= (t.x - c.x) * (t.x - c.x) + (t.y - c.y) * (t.y - c.y) <= 7;
            if (tooClose)
                continue;
            trees.push_back(c);
            // Rayon de canopée : formule historique (exprimée à 9 px par case) conservée
            // pour que le rendu 2D reste identique.
            const float px = (c.x + 0.5f) * 9.f, py = (c.y + 0.5f) * 9.f;
            const float r = 9.f + static_cast<float>(util::hash(std::to_string(px + py * 1000)) % 6);
            const float top = prof.baseAltitude + prof.amplitude + 10.f;
            m_terrain.addObstacle({c, Terrain::SeaLevel - 6.f, top, r / 9.f});
        }
    }
    m_terrain.finalize();
}

void Sector::keepLargestRegion()
{
    std::vector<int> label(W * H, -1);
    int best = -1;
    std::size_t bestSize = 0;
    int current = 0;
    for (int start = 0; start < W * H; ++start)
    {
        if (!m_walk[start] || label[start] >= 0)
            continue;
        std::size_t size = 0;
        std::queue<int> q;
        q.push(start);
        label[start] = current;
        while (!q.empty())
        {
            const int i = q.front();
            q.pop();
            ++size;
            const int x = i % W, y = i / W;
            const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (auto& d : nb)
            {
                const int nx = x + d[0], ny = y + d[1];
                if (nx < 0 || ny < 0 || nx >= W || ny >= H)
                    continue;
                const int j = ny * W + nx;
                if (m_walk[j] && label[j] < 0)
                {
                    label[j] = current;
                    q.push(j);
                }
            }
        }
        if (size > bestSize)
        {
            bestSize = size;
            best = current;
        }
        ++current;
    }
    for (int i = 0; i < W * H; ++i)
        m_walk[i] = (label[i] == best && best >= 0) ? 1 : 0;
}

void Sector::placeTowers()
{
    // Une case est « dégagée » si ses 8 voisines sont praticables.
    auto open = [this](Vec2i c)
    {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (!walkable({c.x + dx, c.y + dy}))
                    return false;
        return true;
    };

    std::vector<Vec2i> candidates;
    for (int y = 2; y < H - 2; ++y)
        for (int x = 2; x < W - 2; ++x)
            if (open({x, y}))
                candidates.push_back({x, y});

    std::mt19937 g(m_seed ^ 0x9e3779b9u);
    std::shuffle(candidates.begin(), candidates.end(), g);

    for (float minDist = 20.f; minDist > 4.f && m_towers.size() < 6; minDist -= 3.f)
        for (const auto& c : candidates)
        {
            if (m_towers.size() >= 6)
                break;
            bool ok = true;
            for (const auto& t : m_towers)
                if (util::dist(util::center(c), util::center(t.cell)) < minDist)
                    ok = false;
            if (ok)
                m_towers.push_back({c});
        }

    // Point d'arrivée : case dégagée la plus éloignée de la moyenne des tours,
    // pour que les Lyokoguerriers aient un peu de chemin à faire.
    Vec2f mean{};
    for (const auto& t : m_towers)
        mean += util::center(t.cell);
    if (!m_towers.empty())
        mean /= static_cast<float>(m_towers.size());
    float best = -1.f;
    for (const auto& c : candidates)
    {
        float d = util::dist(util::center(c), mean);
        for (const auto& t : m_towers)
            d = std::min(d, util::dist(util::center(c), util::center(t.cell)) * 1.5f);
        if (d > best)
        {
            best = d;
            m_arrival = c;
        }
    }
}

std::vector<Vec2i> Sector::path(Vec2i from, Vec2i to) const
{
    const auto nodes = m_terrain.path({from, m_terrain.topLevel(from)}, {to, m_terrain.topLevel(to)});
    std::vector<Vec2i> out;
    out.reserve(nodes.size());
    for (const auto& n : nodes)
        out.push_back(n.cell);
    return out;
}

void Sector::debugSetTerrain(Terrain t)
{
    m_terrain = std::move(t);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            m_walk[y * W + x] = m_terrain.levels({x, y}) > 0 ? 1 : 0;
}

float Sector::altitude(Vec2i c) const
{
    return m_terrain.surface({c, m_terrain.topLevel(c)}).value_or(Terrain::SeaLevel);
}

Vec2i Sector::nearestWalkable(Vec2i c) const
{
    c.x = std::clamp(c.x, 0, W - 1);
    c.y = std::clamp(c.y, 0, H - 1);
    for (int r = 0; r < W; ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if ((std::abs(dx) == r || std::abs(dy) == r) && walkable({c.x + dx, c.y + dy}))
                    return {c.x + dx, c.y + dy};
    return m_arrival;
}

Vec2i Sector::randomWalkableNear(Rng& rng, Vec2i around, float rmin, float rmax) const
{
    for (int i = 0; i < 300; ++i)
    {
        const float a = rng.uniform(0.f, 2.f * std::numbers::pi_v<float>);
        const float r = rng.uniform(rmin, rmax);
        const Vec2i c{around.x + static_cast<int>(std::cos(a) * r), around.y + static_cast<int>(std::sin(a) * r)};
        if (walkable(c))
            return c;
    }
    return nearestWalkable(around);
}


int Sector::walkableCount() const
{
    return static_cast<int>(std::count(m_walk.begin(), m_walk.end(), std::uint8_t{1}));
}
