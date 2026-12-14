#include "Terrain.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <queue>

Terrain::Terrain(int w, int h) : m_w(w), m_h(h), m_columns(static_cast<std::size_t>(w * h)), m_relief(w * h, 0.f)
{
    m_firstNode.assign(static_cast<std::size_t>(w * h + 1), 0);
}

void Terrain::addSpan(Vec2i c, Span s)
{
    auto& col = m_columns[index(c)];
    col.push_back(s);
    std::sort(col.begin(), col.end(), [](const Span& a, const Span& b) { return a.top < b.top; });
}

void Terrain::addObstacle(const Obstacle& o)
{
    m_obstacles.push_back(o);
    addSpan(o.cell, {o.bottom, o.top, false});
}

void Terrain::finalize()
{
    m_nodes.clear();
    m_firstNode.assign(static_cast<std::size_t>(m_w * m_h + 1), 0);
    for (int i = 0; i < m_w * m_h; ++i)
    {
        m_firstNode[i] = static_cast<int>(m_nodes.size());
        const auto& col = m_columns[i];
        for (std::size_t k = 0; k < col.size(); ++k)
        {
            if (!col[k].walkable)
                continue;
            // Hauteur libre : jusqu'à la face inférieure de la tranche suivante qui la surplombe.
            float ceiling = 1e9f;
            for (std::size_t j = 0; j < col.size(); ++j)
                if (j != k && col[j].bottom >= col[k].top - 1e-4f)
                    ceiling = std::min(ceiling, col[j].bottom);
            // Une tranche qui traverse le sol (obstacle planté dans la plateforme) le bloque.
            bool pierced = false;
            for (std::size_t j = 0; j < col.size(); ++j)
                if (j != k && col[j].bottom < col[k].top - 1e-4f && col[j].top > col[k].top + 1e-4f)
                    pierced = true;
            if (!pierced && ceiling - col[k].top >= Clearance)
                m_nodes.push_back({{i % m_w, i / m_w}, col[k].top});
        }
    }
    m_firstNode[m_w * m_h] = static_cast<int>(m_nodes.size());
}

float Terrain::relief(int x, int y) const
{
    if (m_relief.empty())
        return 0.f;
    return m_relief[std::clamp(y, 0, m_h - 1) * m_w + std::clamp(x, 0, m_w - 1)];
}

int Terrain::levels(Vec2i c) const
{
    if (!inside(c))
        return 0;
    const int i = index(c);
    return m_firstNode[i + 1] - m_firstNode[i];
}

int Terrain::nodeId(NavNode n) const
{
    if (n.level < 0 || n.level >= levels(n.cell))
        return -1;
    return m_firstNode[index(n.cell)] + n.level;
}

std::optional<float> Terrain::surface(NavNode n) const
{
    const int id = nodeId(n);
    if (id < 0)
        return std::nullopt;
    return m_nodes[id].top;
}

int Terrain::levelNear(Vec2i c, float z) const
{
    int best = -1;
    float bestD = 1e9f;
    for (int l = 0; l < levels(c); ++l)
    {
        const float d = std::abs(m_nodes[m_firstNode[index(c)] + l].top - z);
        if (d < bestD)
        {
            bestD = d;
            best = l;
        }
    }
    return best;
}

int Terrain::levelBelow(Vec2i c, float z) const
{
    for (int l = levels(c) - 1; l >= 0; --l)
        if (m_nodes[m_firstNode[index(c)] + l].top <= z + 1e-3f)
            return l;
    return -1;
}

std::optional<float> Terrain::groundBelow(Vec2f p, float z) const
{
    const Vec2i c = util::cellOf(p);
    const int l = levelNear(c, z);
    if (l < 0)
        return std::nullopt;
    return surface({c, l});
}

float Terrain::overflightBase(Vec2f p) const
{
    return columnTop(util::cellOf(p));
}

float Terrain::columnTop(Vec2i c) const
{
    float base = SeaLevel;
    if (inside(c))
        for (const Span& s : column(c))
            base = std::max(base, s.top);
    return base;
}

bool Terrain::flyable(Vec2i c, float ceiling) const
{
    return inside(c) && columnTop(c) + FlightGap <= ceiling;
}

std::vector<Vec2i> Terrain::flightPath(Vec2i from, Vec2i to, float ceiling) const
{
    if (!flyable(from, ceiling) || !flyable(to, ceiling) || from == to)
        return {};
    const int n = m_w * m_h;
    std::vector<float> g(n, 1e9f);
    std::vector<int> parent(n, -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    const int start = index(from), goal = index(to);
    auto h = [&](int i) { return util::dist(Vec2f{float(i % m_w), float(i / m_w)}, Vec2f{float(to.x), float(to.y)}); };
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
        const int x = i % m_w, y = i / m_w;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (!dx && !dy)
                    continue;
                const Vec2i c{x + dx, y + dy};
                if (!flyable(c, ceiling))
                    continue;
                if (dx && dy && (!flyable({x + dx, y}, ceiling) || !flyable({x, y + dy}, ceiling)))
                    continue;
                const int j = index(c);
                const float cost = g[i] + ((dx && dy) ? std::numbers::sqrt2_v<float> : 1.f);
                if (cost < g[j])
                {
                    g[j] = cost;
                    parent[j] = i;
                    open.push({cost + h(j), j});
                }
            }
    }
    if (parent[goal] < 0)
        return {};
    std::vector<Vec2i> out;
    for (int i = goal; i != start; i = parent[i])
        out.push_back({i % m_w, i / m_w});
    std::reverse(out.begin(), out.end());
    return out;
}

bool Terrain::hasStepTo(NavNode a, Vec2i c) const
{
    // Déplacement orthogonal complet (dénivelé et passage vertical libre) : pas de récursion.
    for (int l = 0; l < levels(c); ++l)
        if (canStep(a, {c, l}))
            return true;
    return false;
}

bool Terrain::verticalFree(Vec2i c, float from, float to, float own) const
{
    const float lo = std::min(from, to), hi = std::max(from, to) + Clearance;
    for (const Span& s : column(c))
    {
        const bool ownFloor = s.walkable && std::abs(s.top - own) < 1e-4f;
        if (!ownFloor && s.bottom < hi - 1e-4f && s.top > lo + 1e-4f)
            return false;
    }
    return true;
}

bool Terrain::canStep(NavNode a, NavNode b) const
{
    const int ia = nodeId(a), ib = nodeId(b);
    if (ia < 0 || ib < 0)
        return false;
    const int dx = b.cell.x - a.cell.x, dy = b.cell.y - a.cell.y;
    if (std::abs(dx) > 1 || std::abs(dy) > 1 || (!dx && !dy))
        return false;
    const float from = m_nodes[ia].top;
    const float to = m_nodes[ib].top;
    if (!reachable(from, to))
        return false;
    // Rien ne doit barrer le mouvement vertical (tablier de pont continu...), ni au départ ni à l'arrivée.
    if (!verticalFree(a.cell, from, to, from) || !verticalFree(b.cell, from, to, to))
        return false;
    // Pas de raccourci en coin : les deux cases orthogonales doivent offrir un appui.
    if (dx && dy && (!hasStepTo(a, {a.cell.x + dx, a.cell.y}) || !hasStepTo(a, {a.cell.x, a.cell.y + dy})))
        return false;
    return true;
}

std::vector<NavNode> Terrain::path(NavNode from, NavNode to) const
{
    const int start = nodeId(from), goal = nodeId(to);
    if (start < 0 || goal < 0)
        return {};
    const std::size_t n = m_nodes.size();
    std::vector<float> g(n, 1e9f);
    std::vector<int> parent(n, -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    // Heuristique horizontale : admissible puisque le coût est horizontal.
    auto h = [&](int i)
    {
        return util::dist(Vec2f{float(m_nodes[i].cell.x), float(m_nodes[i].cell.y)}, Vec2f{float(to.cell.x), float(to.cell.y)});
    };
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
        const Vec2i c = m_nodes[i].cell;
        const NavNode a{c, i - m_firstNode[index(c)]};
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (!dx && !dy)
                    continue;
                const Vec2i nc{c.x + dx, c.y + dy};
                for (int l = 0; l < levels(nc); ++l)
                {
                    const NavNode b{nc, l};
                    if (!canStep(a, b))
                        continue;
                    const int j = m_firstNode[index(nc)] + l;
                    const float cost = g[i] + ((dx && dy) ? std::numbers::sqrt2_v<float> : 1.f);
                    if (cost < g[j])
                    {
                        g[j] = cost;
                        parent[j] = i;
                        open.push({cost + h(j), j});
                    }
                }
            }
    }
    if (parent[goal] < 0)
        return {};
    std::vector<NavNode> out;
    for (int i = goal; i != start; i = parent[i])
    {
        const Vec2i c = m_nodes[i].cell;
        out.push_back({c, i - m_firstNode[index(c)]});
    }
    std::reverse(out.begin(), out.end());
    return out;
}
