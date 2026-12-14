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

sf::Color territoryAccent(Territory t)
{
    switch (t)
    {
        case Territory::Foret: return {120, 230, 120};
        case Territory::Montagne: return {200, 160, 255};
        case Territory::Desert: return {255, 190, 90};
        case Territory::Banquise: return {150, 220, 255};
    }
    return sf::Color::White;
}

Sector::Sector(Territory t, std::uint32_t seed) : m_territory(t), m_seed(seed)
{
    generateShape();
    placeTowers();
    paint();
}

bool Sector::walkable(sf::Vector2i c) const
{
    return inside(c) && m_walk[c.y * W + c.x] != 0;
}

void Sector::generateShape()
{
    const Noise n(m_seed);
    const Noise warp(m_seed * 7u + 13u);
    std::vector<float> field(W * H);
    m_height.assign(W * H, 0.f);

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
            m_height[y * W + x] = n.fbm(x * 0.08f + 100.f, y * 0.08f, 4);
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
    auto open = [this](sf::Vector2i c)
    {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (!walkable({c.x + dx, c.y + dy}))
                    return false;
        return true;
    };

    std::vector<sf::Vector2i> candidates;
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
    sf::Vector2f mean{};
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

std::vector<sf::Vector2i> Sector::path(sf::Vector2i from, sf::Vector2i to) const
{
    if (!walkable(from) || !walkable(to))
        return {};
    std::vector<float> g(W * H, 1e9f);
    std::vector<int> parent(W * H, -1);
    using Node = std::pair<float, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<>> open;
    const int start = from.y * W + from.x;
    const int goal = to.y * W + to.x;
    auto h = [&](int i) { return util::dist({float(i % W), float(i / W)}, {float(to.x), float(to.y)}); };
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
                const sf::Vector2i n{x + dx, y + dy};
                if (!walkable(n))
                    continue;
                if (dx && dy && (!walkable({x + dx, y}) || !walkable({x, y + dy})))
                    continue; // pas de raccourci en coin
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
    std::vector<sf::Vector2i> out;
    for (int i = goal; i != start; i = parent[i])
        out.push_back({i % W, i / W});
    std::reverse(out.begin(), out.end());
    return out;
}

sf::Vector2i Sector::nearestWalkable(sf::Vector2i c) const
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

sf::Vector2i Sector::randomWalkableNear(sf::Vector2i around, float rmin, float rmax) const
{
    for (int i = 0; i < 300; ++i)
    {
        const float a = util::randf(0.f, 2.f * std::numbers::pi_v<float>);
        const float r = util::randf(rmin, rmax);
        const sf::Vector2i c{around.x + static_cast<int>(std::cos(a) * r), around.y + static_cast<int>(std::sin(a) * r)};
        if (walkable(c))
            return c;
    }
    return nearestWalkable(around);
}

void Sector::paint()
{
    const unsigned pw = W * CellPx, ph = H * CellPx;
    m_image = sf::Image({pw, ph}, sf::Color::Transparent);
    const Noise fine(m_seed + 1001u);
    const Noise detail(m_seed + 2002u);
    const sf::Color rim = territoryAccent(m_territory);

    auto cellWalk = [this](int x, int y) -> float
    {
        x = std::clamp(x, 0, W - 1);
        y = std::clamp(y, 0, H - 1);
        return m_walk[y * W + x] ? 1.f : 0.f;
    };
    auto heightAt = [this](float x, float y)
    {
        // Interpolation bilinéaire du relief : évite l'effet d'escalier par case.
        auto at = [this](int xi, int yi)
        { return m_height[std::clamp(yi, 0, H - 1) * W + std::clamp(xi, 0, W - 1)]; };
        const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
        const float tx = x - xi, ty = y - yi;
        return std::lerp(std::lerp(at(xi, yi), at(xi + 1, yi), tx), std::lerp(at(xi, yi + 1), at(xi + 1, yi + 1), tx), ty);
    };

    for (unsigned py = 0; py < ph; ++py)
        for (unsigned px = 0; px < pw; ++px)
        {
            // Champ de présence lissé (bilinéaire) + bruit fin pour des bords organiques.
            const float cx = (px + 0.5f) / CellPx - 0.5f;
            const float cy = (py + 0.5f) / CellPx - 0.5f;
            const int x0 = static_cast<int>(std::floor(cx));
            const int y0 = static_cast<int>(std::floor(cy));
            const float tx = cx - x0, ty = cy - y0;
            float w = std::lerp(std::lerp(cellWalk(x0, y0), cellWalk(x0 + 1, y0), tx),
                                std::lerp(cellWalk(x0, y0 + 1), cellWalk(x0 + 1, y0 + 1), tx), ty);
            w += (fine.value(px * 0.15f, py * 0.15f) - 0.5f) * 0.25f;
            if (w < 0.5f)
                continue;

            const float fx = static_cast<float>(px), fy = static_cast<float>(py);
            // Ombrage : lumière venant du haut-gauche, calculée sur le relief.
            const float hx = heightAt(cx + 0.6f, cy) - heightAt(cx - 0.6f, cy);
            const float hy = heightAt(cx, cy + 0.6f) - heightAt(cx, cy - 0.6f);
            const float shade = std::clamp(1.f - (hx + hy) * 2.2f, 0.65f, 1.3f);
            const float n = fine.fbm(fx * 0.02f, fy * 0.02f, 4);
            sf::Color c;
            switch (m_territory)
            {
                case Territory::Foret:
                    c = util::mix({52, 120, 58}, {120, 186, 84}, n);
                    if (detail.value(fx * 0.4f, fy * 0.4f) > 0.82f)
                        c = util::scale(c, 1.2f); // brins d'herbe lumineux
                    break;
                case Territory::Montagne:
                {
                    const float strata = detail.ridged(fx * 0.012f, fy * 0.03f, 4);
                    c = util::mix({118, 92, 110}, {196, 170, 160}, n * 0.6f + strata * 0.5f);
                    break;
                }
                case Territory::Desert:
                {
                    const float warp = detail.fbm(fx * 0.01f, fy * 0.01f, 3) * 60.f;
                    const float dune = 0.5f + 0.5f * std::sin((fx + fy * 0.4f + warp) * 0.09f);
                    c = util::mix({206, 140, 70}, {240, 196, 120}, n * 0.5f + dune * 0.5f);
                    break;
                }
                case Territory::Banquise:
                {
                    const float crack = detail.ridged(fx * 0.015f, fy * 0.015f, 4);
                    c = util::mix({176, 214, 240}, {244, 250, 255}, n);
                    if (crack > 0.72f)
                        c = util::mix(c, {90, 150, 210}, (crack - 0.72f) * 3.f);
                    break;
                }
            }
            c = util::scale(c, shade);
            // Liseré lumineux en bordure de plateforme (falaise numérique).
            if (w < 0.62f)
                c = util::mix(c, rim, 0.75f);
            else if (w < 0.7f)
                c = util::scale(c, 0.7f);
            m_image.setPixel({px, py}, c);
        }

    // Forêt : grands arbres dont la canopée surplombe les chemins (non praticables).
    if (m_territory == Territory::Foret)
    {
        std::mt19937 g(m_seed + 77u);
        std::uniform_int_distribution<int> rx(0, W - 1), ry(0, H - 1);
        std::vector<sf::Vector2f> trees;
        for (int i = 0; i < 4000 && trees.size() < 140; ++i)
        {
            const sf::Vector2i c{rx(g), ry(g)};
            if (walkable(c))
                continue;
            bool nearPath = false;
            for (int dy = -2; dy <= 2 && !nearPath; ++dy)
                for (int dx = -2; dx <= 2 && !nearPath; ++dx)
                    nearPath = walkable({c.x + dx, c.y + dy});
            if (!nearPath)
                continue;
            const sf::Vector2f p{(c.x + 0.5f) * CellPx, (c.y + 0.5f) * CellPx};
            bool tooClose = false;
            for (const auto& t : trees)
                tooClose |= util::dist(t, p) < 24.f;
            if (!tooClose)
                trees.push_back(p);
        }
        for (const auto& t : trees)
        {
            const float r = 9.f + (util::hash(std::to_string(t.x + t.y * 1000)) % 6);
            for (int dy = -int(r) - 2; dy <= int(r) + 2; ++dy)
                for (int dx = -int(r) - 2; dx <= int(r) + 2; ++dx)
                {
                    const int px = int(t.x) + dx, py = int(t.y) + dy;
                    if (px < 0 || py < 0 || px >= int(pw) || py >= int(ph))
                        continue;
                    const float d = std::sqrt(float(dx * dx + dy * dy));
                    const float wob = (fine.value(px * 0.3f, py * 0.3f) - 0.5f) * 3.f;
                    if (d > r + wob)
                        continue;
                    // Canopée éclairée par le haut-gauche.
                    const float light = std::clamp(1.f - ((dx + dy) / (r * 2.f)), 0.3f, 1.4f);
                    sf::Color c = util::scale(util::mix({20, 70, 34}, {60, 130, 60}, light * 0.6f), light);
                    if (d > r + wob - 1.5f)
                        c = {140, 255, 150};
                    m_image.setPixel({unsigned(px), unsigned(py)}, c);
                }
        }
    }
}
