#include "App.hpp"

#include "Gfx.hpp"
#include "Noise.hpp"
#include "SectorPainter.hpp"
#include "Theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <sstream>

using gfx::alpha;
using gfx::mix;

namespace
{
constexpr float Pi = std::numbers::pi_v<float>;
const sf::Vector2f MapOrigin{348.f, 86.f};
constexpr float Cell = static_cast<float>(SectorCellPx);

std::optional<std::string> findFont(bool bold)
{
    if (const char* env = std::getenv(bold ? "SC_CL_FONT_BOLD" : "SC_CL_FONT"))
        if (std::filesystem::exists(env))
            return env;
    const char* regular[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
                             "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
                             "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
                             "/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf",
                             "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
                             "C:/Windows/Fonts/consola.ttf",
                             "/System/Library/Fonts/Menlo.ttc"};
    const char* boldFonts[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
                               "/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf",
                               "/usr/share/fonts/dejavu/DejaVuSansMono-Bold.ttf",
                               "/usr/share/fonts/truetype/noto/NotoSansMono-Bold.ttf",
                               "/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf",
                               "C:/Windows/Fonts/consolab.ttf"};
    if (bold)
        for (const char* p : boldFonts)
            if (std::filesystem::exists(p))
                return p;
    for (const char* p : regular)
        if (std::filesystem::exists(p))
            return p;
    return std::nullopt;
}

std::string clockText(float seconds)
{
    const int s = static_cast<int>(seconds);
    std::ostringstream os;
    os << std::setfill('0') << std::setw(2) << s / 3600 << ':' << std::setw(2) << (s / 60) % 60 << ':' << std::setw(2)
       << s % 60;
    return os.str();
}

int parseSector(const std::string& w)
{
    if (w == "foret" || w == "f")
        return 0;
    if (w == "montagne" || w == "m")
        return 1;
    if (w == "desert" || w == "d")
        return 2;
    if (w == "banquise" || w == "glace" || w == "b")
        return 3;
    return -1;
}

int parseInt(const std::string& s)
{
    if (s.empty() || s.size() > 6)
        return -1;
    for (char c : s)
        if (c < '0' || c > '9')
            return -1;
    return std::atoi(s.c_str());
}

bool is(const std::string& w, std::initializer_list<const char*> options)
{
    for (const char* o : options)
        if (w == o)
            return true;
    return false;
}

// Polygone régulier (glyphes des monstres, tours, marqueurs).
sf::ConvexShape polygon(int n, float r, float rot = 0.f)
{
    sf::ConvexShape s(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
    {
        const float a = rot + 2.f * Pi * i / n;
        s.setPoint(static_cast<std::size_t>(i), {std::cos(a) * r, std::sin(a) * r});
    }
    return s;
}

void thickLine(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b, float w, sf::Color c)
{
    const sf::Vector2f d = b - a;
    const float len = d.length();
    if (len < 0.01f)
        return;
    const sf::Vector2f n = sf::Vector2f{-d.y, d.x} / len * (w / 2.f);
    sf::VertexArray q(sf::PrimitiveType::TriangleStrip, 4);
    q[0] = {a + n, c};
    q[1] = {a - n, c};
    q[2] = {b + n, c};
    q[3] = {b - n, c};
    t.draw(q);
}

void dashedLine(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b, float w, sf::Color c, float dash, float offset)
{
    const sf::Vector2f d = b - a;
    const float len = d.length();
    if (len < 0.01f)
        return;
    const sf::Vector2f u = d / len;
    for (float s = std::fmod(offset, dash * 2.f) - dash * 2.f; s < len; s += dash * 2.f)
    {
        const float s0 = std::max(0.f, s), s1 = std::min(len, s + dash);
        if (s1 > s0)
            thickLine(t, a + u * s0, a + u * s1, w, c);
    }
}

void ring(sf::RenderTarget& t, sf::Vector2f c, float r, float w, sf::Color col)
{
    sf::CircleShape s(r, 48);
    s.setOrigin({r, r});
    s.setPosition(c);
    s.setFillColor(sf::Color::Transparent);
    s.setOutlineThickness(w);
    s.setOutlineColor(col);
    t.draw(s);
}

void disc(sf::RenderTarget& t, sf::Vector2f c, float r, sf::Color col)
{
    sf::CircleShape s(r, 32);
    s.setOrigin({r, r});
    s.setPosition(c);
    s.setFillColor(col);
    t.draw(s);
}

// Anneau en pointillés tournant (sélection, cibles).
void dashedRing(sf::RenderTarget& t, sf::Vector2f c, float r, float w, sf::Color col, float rot, int segments = 8)
{
    for (int i = 0; i < segments; ++i)
    {
        const float a0 = rot + 2.f * Pi * i / segments;
        const float a1 = a0 + Pi / segments;
        thickLine(t, c + sf::Vector2f{std::cos(a0), std::sin(a0)} * r, c + sf::Vector2f{std::cos(a1), std::sin(a1)} * r,
                  w, col);
    }
}

// Initialise le RNG AVANT la construction de la simulation (graine reproductible).
std::uint32_t worldSeed(const Options& opt)
{
    return opt.seeded ? opt.seed : std::random_device{}();
}
} // namespace

App::App(const Options& opt) : m_opt(opt), m_sim(worldSeed(opt))
{
    m_diag = opt.diag;
    const auto regular = findFont(false);
    const auto bold = findFont(true);
    if (!regular || !m_font.openFromFile(*regular))
        throw std::runtime_error("Aucune police à chasse fixe trouvée (définissez SC_CL_FONT).");
    if (!bold || !m_fontBold.openFromFile(*bold))
        (void)m_fontBold.openFromFile(*regular);

    m_mapCamera = Camera::plan({MapOrigin.x, MapOrigin.y}, Cell);
    m_sim.setLogger([this](LogKind k, const std::string& s) { print(k, s); });
    m_sim.setSpeaker(
        [this](int w, const std::string& s)
        {
            const Warrior& war = m_sim.warriors()[w];
            m_console.print(gfx::toSf(war.color), war.name + " : « " + s + " »", m_realTime);
        });
    buildStaticTextures();

    print(LogKind::Ok, "SuperCalculateur en ligne. Interface de contrôle initialisée.");
    print(LogKind::Dim, "Territoires générés : Forêt, Montagne, Désert, Banquise.");
    print(LogKind::Info, "Tapez « aide » pour les commandes, « aide ordres » pour diriger l'équipe.");
}

void App::buildStaticTextures()
{
    for (int i = 0; i < TerritoryCount; ++i)
    {
        if (!m_sectorTex[i].loadFromImage(paintSector(m_sim.sector(i))))
            throw std::runtime_error("Création de texture impossible.");
        m_sectorTex[i].setSmooth(true);
    }

    // Fond : dégradé, pistes de circuit procédurales et vignettage.
    const unsigned W = static_cast<unsigned>(LogicalW), H = static_cast<unsigned>(LogicalH);
    sf::Image bg({W, H}, theme::Background);
    const Noise n(1234u);
    for (unsigned y = 0; y < H; ++y)
        for (unsigned x = 0; x < W; ++x)
        {
            const float fx = x / LogicalW - 0.5f, fy = y / LogicalH - 0.5f;
            const float vig = std::clamp(1.1f - (fx * fx + fy * fy) * 1.6f, 0.f, 1.f);
            const float cloud = n.fbm(x * 0.004f, y * 0.004f, 4);
            bg.setPixel({x, y}, mix({2, 6, 14}, {10, 30, 60}, cloud * vig));
        }
    std::mt19937 g(42u);
    std::uniform_int_distribution<int> rx(0, W / 8 - 1), ry(0, H / 8 - 1), len(4, 30), dir(0, 3);
    for (int trace = 0; trace < 260; ++trace)
    {
        int x = rx(g) * 8, y = ry(g) * 8;
        int d = dir(g);
        for (int seg = 0; seg < 3; ++seg)
        {
            const int l = len(g) * 4;
            for (int i = 0; i < l; ++i)
            {
                if (x < 1 || y < 1 || x >= int(W) - 1 || y >= int(H) - 1)
                    break;
                const sf::Color old = bg.getPixel({unsigned(x), unsigned(y)});
                bg.setPixel({unsigned(x), unsigned(y)}, mix(old, {40, 110, 170}, 0.35f));
                x += (d == 0) - (d == 1);
                y += (d == 2) - (d == 3);
            }
            d = (d < 2) ? 2 + (g() & 1) : (g() & 1);
        }
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (x + dx > 0 && y + dy > 0 && x + dx < int(W) && y + dy < int(H))
                    bg.setPixel({unsigned(x + dx), unsigned(y + dy)}, {60, 150, 210});
    }
    if (!m_background.loadFromImage(bg))
        throw std::runtime_error("Création de texture impossible.");
}

// ---------------------------------------------------------------------------
// Boucle principale
// ---------------------------------------------------------------------------

int App::run()
{
    sf::ContextSettings settings;
    settings.antiAliasingLevel = 4;
    sf::RenderWindow window(sf::VideoMode({1600u, 900u}), "SuperCalculateur - Interface de controle",
                            sf::Style::Default, sf::State::Windowed, settings);
    window.setFramerateLimit(60);
    window.setKeyRepeatEnabled(true);

    auto updateView = [&window]
    {
        // Letterbox : on garde le ratio 16:9 de l'interface.
        const sf::Vector2f size(window.getSize());
        const float scale = std::min(size.x / LogicalW, size.y / LogicalH);
        sf::View view(sf::FloatRect({0.f, 0.f}, {LogicalW, LogicalH}));
        const float vw = LogicalW * scale / size.x, vh = LogicalH * scale / size.y;
        view.setViewport(sf::FloatRect({(1.f - vw) / 2.f, (1.f - vh) / 2.f}, {vw, vh}));
        window.setView(view);
    };
    updateView();

    sf::Clock clock;
    while (window.isOpen() && !m_quit)
    {
        while (const std::optional event = window.pollEvent())
        {
            if (event->is<sf::Event::Closed>())
                window.close();
            else if (event->is<sf::Event::Resized>())
                updateView();
            else
                handleEvent(*event, window);
        }
        const float dt = std::min(clock.restart().asSeconds(), 0.1f);
        step(dt);

        window.clear(sf::Color::Black);
        render(window);
        window.display();
    }
    return 0;
}

int App::screenshot()
{
    std::size_t next = 0;
    const float dt = 1.f / 60.f;
    for (float t = 0.f; t < m_opt.duration; t += dt)
    {
        while (next < m_opt.script.size() && m_opt.script[next].first <= t)
            execute(m_opt.script[next++].second);
        step(dt);
    }
    sf::RenderTexture rt({1600u, 900u});
    rt.clear(sf::Color::Black);
    render(rt);
    rt.display();
    if (!rt.getTexture().copyToImage().saveToFile(m_opt.screenshot))
        return 1;
    std::cout << "Capture enregistrée : " << m_opt.screenshot << '\n';
    return 0;
}

void App::step(float dt)
{
    m_realTime += dt;
    if (!m_paused)
    {
        // Sous-pas pour garder une simulation stable en vitesse rapide.
        const int sub = static_cast<int>(std::ceil(m_speed));
        for (int i = 0; i < sub; ++i)
            m_sim.update(dt * m_speed / sub);
    }
    const bool located = m_sim.attack().active && m_sim.attack().located;
    if (located && !m_wasLocated)
        m_view = m_sim.attack().sector; // bascule automatique sur le territoire attaqué
    m_wasLocated = located;
}

// ---------------------------------------------------------------------------
// Entrées
// ---------------------------------------------------------------------------

std::optional<Vec2f> App::mapCell(sf::Vector2f p) const
{
    if (!m_mapRect.contains(p))
        return std::nullopt;
    const auto g = m_mapCamera.pickPlane({p.x, p.y});
    if (!g)
        return std::nullopt;
    return Vec2f{g->x, g->y};
}

sf::Vector2f App::toScreen(Vec3f world) const
{
    const auto s = m_mapCamera.project(world);
    return s ? gfx::toSf(s->pos) : sf::Vector2f{-1e4f, -1e4f}; // hors champ
}

void App::handleEvent(const sf::Event& e, sf::RenderWindow& window)
{
    using K = sf::Keyboard::Key;
    const bool ctrl = sf::Keyboard::isKeyPressed(K::LControl) || sf::Keyboard::isKeyPressed(K::RControl);
    const bool shift = sf::Keyboard::isKeyPressed(K::LShift) || sf::Keyboard::isKeyPressed(K::RShift);

    if (const auto* t = e.getIf<sf::Event::TextEntered>())
    {
        if (!ctrl)
            m_console.textEntered(t->unicode);
    }
    else if (const auto* k = e.getIf<sf::Event::KeyPressed>())
    {
        if (ctrl)
        {
            // Ctrl+1..4 : sélection directe (Maj pour ajouter), Ctrl+A : toute l'équipe.
            const K digits[] = {K::Num1, K::Num2, K::Num3, K::Num4};
            const int order[] = {0, 1, 2, 3};
            for (int i = 0; i < 4; ++i)
                if (k->code == digits[i])
                    select({order[i]}, shift);
            if (k->code == K::A)
                select({0, 1, 2, 3});
            return;
        }
        switch (k->code)
        {
            case K::Enter: execute(m_console.keyEnter()); break;
            case K::Backspace: m_console.keyBackspace(); break;
            case K::Delete: m_console.keyDelete(); break;
            case K::Left: m_console.keyLeft(); break;
            case K::Right: m_console.keyRight(); break;
            case K::Up: m_console.historyUp(); break;
            case K::Down: m_console.historyDown(); break;
            case K::Home: m_console.keyHome(); break;
            case K::End:
                m_console.keyEnd();
                m_console.scroll(-100000);
                break;
            case K::PageUp: m_console.scroll(5); break;
            case K::PageDown: m_console.scroll(-5); break;
            case K::Tab: m_console.complete(completionWords()); break;
            case K::Escape:
                m_selection.clear();
                m_vehicleSel = -1;
                break;
            case K::F1: m_view = 0; break;
            case K::F2: m_view = 1; break;
            case K::F3: m_view = 2; break;
            case K::F4: m_view = 3; break;
            case K::F5:
                for (int w : m_selection)
                    m_sim.useAbility(w);
                break;
            default: break;
        }
    }
    else if (const auto* w = e.getIf<sf::Event::MouseWheelScrolled>())
        m_console.scroll(w->delta > 0 ? 3 : -3);
    else if (const auto* m = e.getIf<sf::Event::MouseMoved>())
        m_hover = mapCell(window.mapPixelToCoords(m->position));
    else if (const auto* b = e.getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f p = window.mapPixelToCoords(b->position);
        if (b->button == sf::Mouse::Button::Left)
            leftClick(p, shift);
        else if (b->button == sf::Mouse::Button::Right)
            rightClick(p, shift);
    }
}

void App::leftClick(sf::Vector2f p, bool additive)
{
    for (int i = 0; i < TerritoryCount; ++i)
        if (m_thumbRects[i].contains(p))
            m_view = i;
    for (int i = 0; i < 4; ++i)
        if (m_cardRects[i].contains(p))
            select({i}, additive);
    if (const auto cell = mapCell(p))
    {
        // Priorité : guerriers à pied, puis véhicules, puis guerriers à bord.
        for (int pass = 0; pass < 2; ++pass)
        {
            for (std::size_t i = 0; i < m_sim.warriors().size(); ++i)
            {
                const Warrior& w = m_sim.warriors()[i];
                if (w.state == WState::Lyoko && w.sector == m_view && (w.vehicle >= 0) == (pass == 1) &&
                    util::dist(w.pos, *cell) < 1.6f)
                {
                    select({static_cast<int>(i)}, additive);
                    return;
                }
            }
            if (pass == 0)
                for (int v = 0; v < VehicleCount; ++v)
                {
                    const Vehicle& veh = m_sim.vehicle(v);
                    if (veh.present() && veh.sector == m_view && util::dist(veh.pos, *cell) < 1.8f)
                    {
                        m_selection.clear();
                        m_vehicleSel = v;
                        printVehicle(v);
                        return;
                    }
                }
        }
        if (!additive)
        {
            m_selection.clear(); // clic dans le vide : désélection
            m_vehicleSel = -1;
        }
    }
}

void App::rightClick(sf::Vector2f p, bool defend)
{
    const auto cell = mapCell(p);
    if (!cell)
        return;
    std::vector<int> selection = m_selection;
    if (selection.empty() && m_vehicleSel >= 0)
    {
        // Véhicule sélectionné : l'ordre va à son pilote.
        const int pilot = m_sim.vehicle(m_vehicleSel).pilot();
        if (pilot < 0)
        {
            print(LogKind::Warn, std::string(m_sim.vehicle(m_vehicleSel).spec().name) + " n'a pas de pilote.");
            return;
        }
        selection = {pilot};
    }
    if (selection.empty())
    {
        print(LogKind::Warn, "Aucun Lyokoguerrier sélectionné (clic gauche sur un marqueur ou une fiche).");
        return;
    }
    // Ordres donnés uniquement aux membres de la sélection présents sur ce territoire.
    std::vector<int> who;
    for (int w : selection)
    {
        const Warrior& war = m_sim.warriors()[w];
        if (war.state == WState::Lyoko && war.sector == m_view)
            who.push_back(w);
        else
            print(LogKind::Dim, war.name + " n'est pas sur ce territoire.");
    }
    if (who.empty())
        return;

    Order o;
    // 1) un monstre visible sous le curseur → attaque
    if (sectorVisible(m_view))
        for (const auto& m : m_sim.monsters())
            if (m.sector == m_view && util::dist(m.pos, *cell) < 1.5f)
            {
                o.type = OrderType::Attack;
                o.monster = m.id;
                issue(who, o);
                return;
            }
    // 2) un véhicule → y embarquer (sauf s'il s'agit du véhicule de l'unique sélectionné)
    for (int v = 0; v < VehicleCount; ++v)
    {
        const Vehicle& veh = m_sim.vehicle(v);
        if (veh.present() && veh.sector == m_view && util::dist(veh.pos, *cell) < 1.5f &&
            !(who.size() == 1 && m_sim.warriors()[who[0]].vehicle == v))
        {
            o.type = OrderType::Board;
            o.vehicle = v;
            issue(who, o);
            return;
        }
    }
    // 3) une tour → s'y rendre (Maj : la défendre)
    const auto& towers = m_sim.sector(m_view).towers();
    for (std::size_t t = 0; t < towers.size(); ++t)
        if (util::dist(util::center(towers[t].cell), *cell) < 1.5f)
        {
            o.type = defend ? OrderType::Defend : OrderType::Tower;
            o.tower = static_cast<int>(t);
            issue(who, o);
            return;
        }
    // 4) un coéquipier → l'escorter
    for (std::size_t i = 0; i < m_sim.warriors().size(); ++i)
    {
        const Warrior& w = m_sim.warriors()[i];
        if (w.state == WState::Lyoko && w.sector == m_view && util::dist(w.pos, *cell) < 1.5f && !isSelected(int(i)))
        {
            o.type = OrderType::Escort;
            o.ally = static_cast<int>(i);
            issue(who, o);
            return;
        }
    }
    // 5) sinon, une case → s'y rendre (Maj : défendre la position)
    o.type = defend ? OrderType::Defend : OrderType::Move;
    o.cell = util::cellOf(*cell);
    issue(who, o);
}

void App::select(const std::vector<int>& who, bool additive)
{
    m_vehicleSel = -1;
    if (!additive)
        m_selection.clear();
    for (int w : who)
    {
        const auto it = std::find(m_selection.begin(), m_selection.end(), w);
        if (it == m_selection.end())
            m_selection.push_back(w);
        else if (additive && who.size() == 1)
            m_selection.erase(it); // Maj+clic sur un sélectionné : le retire
    }
    // Centrer la vue sur le territoire du premier sélectionné.
    for (int w : m_selection)
        if (m_sim.warriors()[w].state == WState::Lyoko)
        {
            m_view = m_sim.warriors()[w].sector;
            break;
        }
}

bool App::isSelected(int w) const
{
    return std::find(m_selection.begin(), m_selection.end(), w) != m_selection.end();
}

// ---------------------------------------------------------------------------
// Commandes
// ---------------------------------------------------------------------------

std::vector<std::string> App::completionWords() const
{
    return {"aide",     "statut",      "superscan", "scan",      "transfert", "virtualisation", "virtualiser",
            "devirtualiser", "code",   "lyoko",     "rvlp",      "tours",     "monstres",       "secteur",
            "foret",    "montagne",    "desert",    "banquise",  "aelita",    "ulrich",         "yumi",
            "odd",      "tous",        "effacer",   "pause",     "vitesse",   "xana",           "quitter",
            "va",       "tour",        "attaque",   "escorte",   "defends",   "repli",          "auto",
            "pouvoir",  "selection",   "ordres",    "arrivee",   "vehicule",  "vehicules",      "overbike",
            "overboard", "overwing",   "embarque",  "debarque",  "etat",      "energie",        "couper",
            "activer",  "economie",    "holomap",   "scanners",  "ressources", "lancer",        "arreter",
            "priorite", "haute",       "normale",   "basse",     "atelier",   "liberer"};
}

std::vector<int> App::parseWarriors(const std::vector<std::string>& args, std::size_t from, int* sectorOut)
{
    std::vector<int> out;
    for (std::size_t i = from; i < args.size(); ++i)
    {
        const std::string& a = args[i];
        if (a == "et")
            continue;
        if (a == "tous" || a == "all" || a == "equipe")
        {
            // Aelita en dernier : les combattants partent en éclaireurs.
            for (int w : {1, 2, 3, 0})
                if (std::find(out.begin(), out.end(), w) == out.end())
                    out.push_back(w);
            continue;
        }
        if (const int s = parseSector(a); s >= 0 && sectorOut)
        {
            *sectorOut = s;
            continue;
        }
        const int w = m_sim.findWarrior(a);
        if (w < 0)
            print(LogKind::Warn, "Lyokoguerrier inconnu : « " + a + " ».");
        else if (std::find(out.begin(), out.end(), w) == out.end())
            out.push_back(w);
    }
    return out;
}

int App::parseMonster(const std::string& s, int forWarrior) const
{
    // « #12 » ou « 12 » : identifiant ; sinon un nom de type (le plus proche de ce type).
    std::string id = s;
    if (!id.empty() && id[0] == '#')
        id = id.substr(1);
    if (const int n = parseInt(id); n >= 0)
        return n;
    const Warrior& w = m_sim.warriors()[forWarrior];
    int best = -1;
    float bestD = 1e9f;
    for (const auto& m : m_sim.monsters())
        if (m.sector == w.sector && util::fold(monsterSpec(m.type).name) == s)
        {
            const float d = util::dist(m.pos, w.pos);
            if (d < bestD)
            {
                bestD = d;
                best = m.id;
            }
        }
    return best;
}

void App::issue(const std::vector<int>& who, Order o)
{
    for (int w : who)
    {
        Order per = o;
        if (per.type == OrderType::Escort && per.ally == w)
            continue;
        m_sim.order(w, per);
    }
}

bool App::executeOrder(const std::vector<int>& who, const std::vector<std::string>& args, std::size_t v)
{
    const std::string& verb = args[v];
    auto arg = [&](std::size_t k) -> std::string { return v + k < args.size() ? args[v + k] : std::string(); };
    auto towerNumber = [&](std::size_t k) { return parseInt(arg(k)) - 1; };

    Order o;
    if (is(verb, {"va", "aller", "vas", "deplace", "deplacer", "bouge", "rejoins", "rejoindre"}))
    {
        if (arg(1) == "tour")
        {
            o.type = OrderType::Tower;
            o.tower = towerNumber(2);
            if (o.tower < 0)
            {
                print(LogKind::Warn, "Usage : <noms> va tour <n>");
                return true;
            }
        }
        else if (is(arg(1), {"arrivee", "depart", "base"}))
            o.type = OrderType::Retreat;
        else if (parseInt(arg(1)) >= 0 && parseInt(arg(2)) >= 0)
        {
            o.type = OrderType::Move;
            o.cell = {parseInt(arg(1)), parseInt(arg(2))};
        }
        else if (const int ally = m_sim.findWarrior(arg(1)); ally >= 0)
        {
            o.type = OrderType::Escort;
            o.ally = ally;
        }
        else
        {
            print(LogKind::Warn, "Usage : <noms> va <x> <y> | va tour <n> | va arrivee | va <coéquipier>");
            return true;
        }
    }
    else if (verb == "tour")
    {
        o.type = OrderType::Tower;
        o.tower = towerNumber(1);
        if (o.tower < 0)
        {
            print(LogKind::Warn, "Usage : <noms> tour <n>");
            return true;
        }
    }
    else if (is(verb, {"attaque", "attaquer", "attaquez", "tire", "frappe", "detruis"}))
    {
        o.type = OrderType::Attack;
        for (int w : who)
        {
            Order per = o;
            per.monster = arg(1).empty() ? m_sim.nearestMonster(w) : parseMonster(arg(1), w);
            if (per.monster < 0)
            {
                print(LogKind::Warn, m_sim.warriors()[w].name + " : aucune cible correspondante.");
                continue;
            }
            m_sim.order(w, per);
        }
        return true;
    }
    else if (is(verb, {"escorte", "escorter", "protege", "proteger", "suis", "suivre", "couvre", "couvrir"}))
    {
        o.type = OrderType::Escort;
        o.ally = m_sim.findWarrior(arg(1));
        if (o.ally < 0)
        {
            print(LogKind::Warn, "Usage : <noms> escorte <coéquipier>");
            return true;
        }
    }
    else if (is(verb, {"defends", "defend", "defendre", "garde", "garder", "tiens", "tenir", "reste"}))
    {
        o.type = OrderType::Defend;
        if (arg(1) == "tour")
            o.tower = towerNumber(2);
        else if (parseInt(arg(1)) >= 0 && parseInt(arg(2)) >= 0)
            o.cell = {parseInt(arg(1)), parseInt(arg(2))};
        else if (const int ally = m_sim.findWarrior(arg(1)); ally >= 0)
        {
            o.type = OrderType::Escort; // défendre quelqu'un = l'escorter
            o.ally = ally;
        }
    }
    else if (is(verb, {"repli", "replie", "repliez", "recule", "reculez", "retraite", "fuis", "fuyez"}))
        o.type = OrderType::Retreat;
    else if (is(verb, {"auto", "libre", "stop", "autonome", "improvise"}))
        o.type = OrderType::Auto;
    else if (is(verb, {"pouvoir", "capacite", "power", "special"}))
    {
        for (int w : who)
            m_sim.useAbility(w);
        return true;
    }
    else if (is(verb, {"embarque", "embarquer", "embarquez", "monte", "monter", "montez"}))
    {
        o.type = OrderType::Board;
        for (int w : who)
        {
            Order per = o;
            per.vehicle = arg(1).empty() ? vehicleFor(w) : m_sim.findVehicle(arg(1));
            if (per.vehicle < 0)
            {
                print(LogKind::Warn, arg(1).empty() ? m_sim.warriors()[w].name + " : aucun véhicule disponible."
                                                    : "Véhicule inconnu : « " + arg(1) + " » (overbike, overboard, overwing).");
                continue;
            }
            m_sim.order(w, per);
        }
        return true;
    }
    else if (is(verb, {"debarque", "debarquer", "debarquez", "descends", "descendre", "descendez"}))
    {
        for (int w : who)
            m_sim.disembark(w);
        return true;
    }
    else
        return false;

    issue(who, o);
    return true;
}

void App::execute(const std::string& line)
{
    std::vector<std::string> args;
    for (const auto& w : util::split(line))
    {
        std::string f = util::fold(w);
        std::erase_if(f, [](char c) { return c == ',' || c == '!' || c == '.' || c == ':' || c == '?'; });
        if (!f.empty())
            args.push_back(f);
    }
    if (args.empty())
        return;
    print(LogKind::User, "SC> " + line);

    // --- Ordres : « <noms> <verbe> ... » ou « <verbe> ... » pour la sélection ---
    std::size_t first = 0;
    std::vector<int> named;
    while (first < args.size() &&
           (m_sim.findWarrior(args[first]) >= 0 || is(args[first], {"tous", "equipe", "et"})))
        ++first;
    if (first > 0)
    {
        named = parseWarriors(std::vector<std::string>(args.begin(), args.begin() + first), 0, nullptr);
        if (first == args.size())
        {
            select(named);
            std::string names;
            for (int w : named)
                names += (names.empty() ? "" : ", ") + m_sim.warriors()[w].name;
            print(LogKind::Info, "Sélection : " + names + ".");
            return;
        }
        if (executeOrder(named, args, first))
            return;
        print(LogKind::Warn, "Ordre inconnu : « " + args[first] + " ». Tapez « aide ordres ».");
        return;
    }

    // --- Véhicule nommé en tête : « overwing », « overwing etat », « overwing va 40 20 »... ---
    if (const int v = m_sim.findVehicle(args[0]); v >= 0)
    {
        m_selection.clear();
        m_vehicleSel = v;
        if (args.size() == 1)
            printVehicle(v);
        else
            executeVehicle(v, args, 1);
        return;
    }

    const std::string& cmd = args[0];
    auto targetSector = [this](int explicitSector)
    {
        if (explicitSector >= 0)
            return explicitSector;
        if (const int s = m_sim.defaultSector(); s >= 0)
            return s;
        return m_view;
    };

    if (cmd == "aide" || cmd == "help" || cmd == "?")
        printHelp(args.size() > 1 ? args[1] : "");
    else if (cmd == "statut" || cmd == "status" || cmd == "lp")
        printStatus();
    else if (cmd == "effacer" || cmd == "clear" || cmd == "cls")
        m_console.clear();
    else if (cmd == "quitter" || cmd == "exit" || cmd == "quit")
        m_quit = true;
    else if (cmd == "superscan" || cmd == "scan")
        m_sim.startScan();
    else if (cmd == "energie" || cmd == "energy" || cmd == "nrj")
        executeEnergy(args);
    else if (is(cmd, {"ressources", "ressource", "res", "memoire", "ram", "cpu", "programmes"}))
        executeResources(args);
    else if (cmd == "selection" || cmd == "sel")
    {
        if (args.size() == 1)
        {
            m_selection.clear();
            print(LogKind::Info, "Sélection effacée.");
        }
        else
            select(parseWarriors(args, 1, nullptr));
    }
    else if (cmd == "secteur" || cmd == "voir" || cmd == "territoire")
    {
        const int s = args.size() > 1 ? parseSector(args[1]) : -1;
        if (s < 0)
            print(LogKind::Warn, "Usage : secteur <foret|montagne|desert|banquise>");
        else
        {
            m_view = s;
            print(LogKind::Info, std::string("Affichage du territoire : ") + territoryName(static_cast<Territory>(s)) + ".");
        }
    }
    else if (cmd == "transfert")
    {
        int sector = -1;
        const auto list = parseWarriors(args, 1, &sector);
        if (list.empty())
            print(LogKind::Warn, "Usage : transfert <aelita|ulrich|yumi|odd|tous> ...");
        else
            m_sim.requestTransfer(list, targetSector(sector), false);
    }
    else if (cmd == "virtualisation")
    {
        const int sector = args.size() > 1 ? parseSector(args[1]) : -1;
        m_sim.virtualizeReady(targetSector(sector));
    }
    else if (cmd == "virtualiser" || cmd == "virt")
    {
        int sector = -1;
        const auto list = parseWarriors(args, 1, &sector);
        if (list.empty())
            print(LogKind::Warn, "Usage : virtualiser <noms|tous> [territoire]");
        else
        {
            const int s = targetSector(sector);
            print(LogKind::Info, std::string("Procédure de virtualisation vers : ") + territoryName(static_cast<Territory>(s)) + ".");
            m_sim.requestTransfer(list, s, true);
        }
    }
    else if (cmd == "vehicule" || cmd == "vehicules" || cmd == "vehicle")
    {
        if (args.size() == 1)
        {
            for (int v = 0; v < VehicleCount; ++v)
                printVehicle(v);
            return;
        }
        const int v = m_sim.findVehicle(args[1]);
        if (v < 0)
        {
            print(LogKind::Warn, "Usage : vehicule [overbike|overboard|overwing] [<nom> | etat | devirtualiser]");
            return;
        }
        m_selection.clear();
        m_vehicleSel = v;
        // « vehicule overwing » ou « vehicule overwing aelita » : virtualisation.
        if (args.size() == 2 || m_sim.findWarrior(args[2]) >= 0)
            m_sim.virtualizeVehicle(v, args.size() > 2 ? m_sim.findWarrior(args[2]) : -1);
        else
            executeVehicle(v, args, 2);
    }
    else if ((cmd == "devirtualiser" || cmd == "devirt") && args.size() > 1 && m_sim.findVehicle(args[1]) >= 0)
        m_sim.devirtualizeVehicle(m_sim.findVehicle(args[1]));
    else if ((cmd == "devirtualiser" || cmd == "devirt") && args.size() == 1 && m_vehicleSel >= 0 &&
             m_selection.empty())
        m_sim.devirtualizeVehicle(m_vehicleSel); // véhicule sélectionné (aide contextuelle)
    else if (cmd == "devirtualiser" || cmd == "devirt" || cmd == "materialiser" || cmd == "materialisation")
    {
        const auto list = parseWarriors(args, 1, nullptr);
        if (list.empty())
            print(LogKind::Warn, "Usage : devirtualiser <noms|tous>");
        else
            m_sim.devirtualize(list);
    }
    else if (cmd == "code")
    {
        if (args.size() < 2 || args[1] != "lyoko")
            print(LogKind::Warn, "Code inconnu. (Indice : le code de désactivation porte le nom du monde virtuel.)");
        else
            m_sim.enterCode();
    }
    else if (cmd == "rvlp" || (cmd == "retour" && args.size() > 1))
        m_sim.returnToPast();
    else if (cmd == "tours")
    {
        const int s = args.size() > 1 ? parseSector(args[1]) : m_view;
        if (s < 0)
        {
            print(LogKind::Warn, "Territoire inconnu.");
            return;
        }
        print(LogKind::Info, std::string("Tours du territoire ") + territoryName(static_cast<Territory>(s)) + " :");
        const auto& towers = m_sim.sector(s).towers();
        for (std::size_t i = 0; i < towers.size(); ++i)
        {
            std::string st = "neutre";
            LogKind k = LogKind::Dim;
            if (towers[i].state == TowerState::Liberee)
            {
                st = "désactivée (verte)";
                k = LogKind::Ok;
            }
            else if (towers[i].state == TowerState::Xana && m_sim.attack().located)
            {
                st = "ACTIVÉE PAR XANA";
                k = LogKind::Alert;
            }
            print(k, "  Tour n°" + std::to_string(i + 1) + " [" + std::to_string(towers[i].cell.x) + "," +
                         std::to_string(towers[i].cell.y) + "] : " + st);
        }
    }
    else if (cmd == "monstres")
    {
        int n = 0;
        if (sectorVisible(m_view))
            for (const auto& m : m_sim.monsters())
                if (m.sector == m_view)
                {
                    ++n;
                    const Vec2i c = util::cellOf(m.pos);
                    print(LogKind::Xana, "  #" + std::to_string(m.id) + " " + monsterSpec(m.type).name + " — " +
                                             std::to_string(static_cast<int>(std::ceil(m.hp))) + " PV [" +
                                             std::to_string(c.x) + "," + std::to_string(c.y) + "]");
                }
        print(n ? LogKind::Info : LogKind::Dim, n ? std::to_string(n) + " monstre(s) sur le territoire."
                                                  : "Aucun monstre détecté sur le territoire affiché.");
    }
    else if (cmd == "pause")
    {
        m_paused = !m_paused;
        print(LogKind::Info, m_paused ? "Simulation en pause." : "Simulation relancée.");
    }
    else if (cmd == "vitesse")
    {
        const int v = args.size() > 1 ? parseInt(args[1]) : 0;
        if (v < 1 || v > 4)
            print(LogKind::Warn, "Usage : vitesse <1-4>");
        else
        {
            m_speed = static_cast<float>(v);
            print(LogKind::Info, "Vitesse de simulation : x" + std::to_string(v) + ".");
        }
    }
    else if (cmd == "xana" && args.size() > 1 && is(args[1], {"diag", "diagnostic", "journal"}))
    {
        // Outil de développement, absent de l'aide : révèle les intentions de XANA.
        if (args.size() > 2 && is(args[2], {"on", "off"}))
        {
            m_diag = args[2] == "on";
            print(LogKind::Dim, std::string("Diagnostic de XANA : ") + (m_diag ? "affiché." : "masqué."));
        }
        else
            printXanaDiag();
    }
    else if (cmd == "xana")
    {
        const int s = args.size() > 1 ? parseSector(args[1]) : m_sim.rng().range(0, 3);
        if (s < 0)
            print(LogKind::Warn, "Usage : xana [territoire]  (déclenche une attaque, mode test)");
        else
            m_sim.forceAttack(s);
    }
    else if (!m_selection.empty() && executeOrder(m_selection, args, 0))
        return; // verbe d'ordre appliqué à la sélection
    else if (m_selection.empty() && m_vehicleSel >= 0 && executeVehicle(m_vehicleSel, args, 0))
        return; // verbe appliqué au véhicule sélectionné
    else
        print(LogKind::Warn, "Commande inconnue : « " + args[0] + " ». Tapez « aide ».");
}

int App::vehicleFor(int warrior) const
{
    // Son propre véhicule s'il est présent, sinon le plus proche avec une place libre.
    const Warrior& w = m_sim.warriors()[warrior];
    int best = -1;
    float bestD = 1e9f;
    for (int v = 0; v < VehicleCount; ++v)
    {
        const Vehicle& veh = m_sim.vehicle(v);
        if (!veh.present() || veh.sector != w.sector || !veh.hasFreeSeat())
            continue;
        const float d = veh.spec().owner == warrior ? -1.f : util::dist(veh.pos, w.pos);
        if (d < bestD)
        {
            bestD = d;
            best = v;
        }
    }
    return best;
}

bool App::executeVehicle(int v, const std::vector<std::string>& args, std::size_t from)
{
    const Vehicle& veh = m_sim.vehicle(v);
    const std::string& verb = args[from];
    if (is(verb, {"etat", "statut", "info"}))
        printVehicle(v);
    else if (is(verb, {"virtualiser", "virt", "appeler"}))
        m_sim.virtualizeVehicle(v, args.size() > from + 1 ? m_sim.findWarrior(args[from + 1]) : -1);
    else if (is(verb, {"devirtualiser", "devirt", "off", "retirer"}))
        m_sim.devirtualizeVehicle(v);
    else if (is(verb, {"debarque", "debarquer", "descendez", "videz"}))
    {
        // Tout l'équipage descend (passagers d'abord).
        const std::vector<int> riders(veh.riders.rbegin(), veh.riders.rend());
        if (riders.empty())
            print(LogKind::Warn, std::string(veh.spec().name) + " est vide.");
        for (int r : riders)
            m_sim.disembark(r);
    }
    else
    {
        // Autre verbe : un ordre pour le pilote.
        if (veh.pilot() < 0)
        {
            print(LogKind::Warn, std::string(veh.spec().name) + (veh.present() ? " n'a pas de pilote." : " n'est pas virtualisé."));
            return true;
        }
        if (!executeOrder({veh.pilot()}, args, from))
        {
            print(LogKind::Warn, "Ordre inconnu pour le " + std::string(veh.spec().name) + " : « " + verb + " ».");
            return false;
        }
    }
    return true;
}

namespace
{
// Systèmes affichés dans le détail (le RVLP n'a pas de consommation continue).
constexpr PowerSystem ShownSystems[] = {PowerSystem::Noyau,    PowerSystem::Lyokoguerriers, PowerSystem::Vehicules,
                                        PowerSystem::Scanners, PowerSystem::Superscan,      PowerSystem::Holomap,
                                        PowerSystem::Atelier};

// Complète à droite jusqu'à `width` caractères (et non octets : les noms sont en UTF-8).
std::string padRight(std::string s, std::size_t width)
{
    const std::size_t chars = gfx::u8(s).getSize();
    return chars < width ? s.append(width - chars, ' ') : s;
}

// Abréviations de priorité (pupitre) et lecture d'une priorité tapée au terminal.
const char* priorityShort(Priority p)
{
    switch (p)
    {
        case Priority::Basse: return "BAS";
        case Priority::Normale: return "NOR";
        case Priority::Haute: return "HAU";
        case Priority::Critique: return "CRI";
    }
    return "?";
}

int findPriority(const std::string& key)
{
    if (key.empty())
        return -1;
    for (Priority p : {Priority::Basse, Priority::Normale, Priority::Haute, Priority::Critique})
        if (std::string(priorityName(p)).starts_with(key))
            return static_cast<int>(p);
    return -1;
}

// État d'exécution d'un programme, tel qu'affiché au pupitre et au terminal.
std::string programState(const Simulation& sim, PowerSystem s)
{
    const ResourceGrid& r = sim.resources();
    if (!sim.energy().enabled(s))
        return "arrêté";
    if (r.cpuDemand(s) <= 0.f && r.memory(s) <= 0.f)
        return "inactif";
    if (r.speed(s) < 0.999f)
        return "ralenti " + std::to_string(static_cast<int>(r.speed(s) * 100.f)) + " %";
    return "actif";
}

std::string durationText(float seconds)
{
    const int s = static_cast<int>(seconds);
    if (s >= 3600)
        return std::to_string(s / 3600) + " h " + std::to_string((s % 3600) / 60) + " min";
    if (s >= 60)
        return std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
    return std::to_string(s) + " s";
}

// Autonomie (bilan négatif) ou temps de recharge complète (bilan positif), en texte.
std::string energyOutlook(const EnergyGrid& e)
{
    const float b = e.balance();
    if (b < -1e-3f)
        return e.reserve() <= 0.f ? "réserve vide" : "autonomie " + durationText(e.reserve() / -b);
    if (b > 1e-3f && e.reserve() < e.capacity() - 0.5f)
        return "pleine dans " + durationText((e.capacity() - e.reserve()) / b);
    return e.reserve() >= e.capacity() - 0.5f ? "réserve pleine" : "stable";
}

int findPowerSystem(const std::string& key)
{
    if (key.size() < 3)
        return -1;
    for (int i = 0; i < PowerSystemCount; ++i)
        if (std::string(powerSystemKey(static_cast<PowerSystem>(i))).starts_with(key))
            return i;
    return key.starts_with("scanner") ? static_cast<int>(PowerSystem::Scanners) : -1;
}
} // namespace

void App::printResources()
{
    const ResourceGrid& r = m_sim.resources();
    const ResourceParams& p = r.params();
    print(LogKind::Ok, "Mémoire : " + formatMemory(r.memoryUsed()) + " / " + formatMemory(r.memoryCapacity()) + " (" +
                           std::to_string(static_cast<int>(r.memoryRatio() * 100.f)) + " %) — " +
                           formatMemory(r.memoryFree()) + " libres");
    print(LogKind::Info, "  réservée : noyau " + formatMemory(p.memNoyau) + ", Lyoko " + formatMemory(p.memLyoko) +
                             " · programmes " + formatMemory(r.memoryPrograms()));
    print(r.saturated() ? LogKind::Warn : LogKind::Ok,
          "Calcul : " + std::to_string(static_cast<int>(r.cpuLoad() * 100.f)) + " % — demande " +
              formatCpu(r.cpuDemandTotal()) + " / " + formatCpu(r.cpuCapacity()) +
              (r.saturated() ? " (saturé : programmes non prioritaires ralentis)" : ""));
    for (PowerSystem s : ShownSystems)
    {
        const std::string name = padRight(powerSystemName(s), 16);
        std::string mem = formatMemory(r.memory(s) + (s == PowerSystem::Noyau ? r.memoryReserved() : 0.f));
        mem.insert(0, mem.size() < 7 ? 7 - mem.size() : 0, ' ');
        const std::string cpu = padRight(formatCpu(r.cpu(s)) + " / " + formatCpu(r.cpuDemand(s)), 17);
        const std::string state = programState(m_sim, s);
        print(state == "arrêté" || state.starts_with("ralenti") ? LogKind::Warn : LogKind::Info,
              "  " + name + " " + mem + "   " + cpu + "  " + priorityName(r.priority(s)) + ", " + state);
    }
    print(LogKind::Dim, "  Retour vers le passé : pic de " + formatMemory(p.memReturnToPast) +
                            " pendant son calcul (critique)");
}

void App::executeResources(const std::vector<std::string>& args)
{
    if (args.size() == 1 || is(args[1], {"etat", "rapport", "detail", "liste"}))
    {
        printResources();
        return;
    }
    const std::string& verb = args[1];
    if (is(verb, {"liberer", "economie", "eco"}))
    {
        m_sim.economyMode();
        return;
    }
    const bool stop = is(verb, {"arreter", "stop", "tuer", "kill", "couper", "supprimer"});
    const bool start = is(verb, {"lancer", "demarrer", "start", "activer"});
    const bool prio = is(verb, {"priorite", "prio"});
    if (!stop && !start && !prio)
    {
        print(LogKind::Warn, "Usage : ressources [etat | lancer <prog> | arreter <prog> | priorite <prog> "
                             "<haute|normale|basse> | liberer]");
        return;
    }
    const int s = args.size() > 2 ? findPowerSystem(args[2]) : -1;
    if (s < 0)
    {
        print(LogKind::Warn, "Programme inconnu : atelier, holomap, superscan, scanners, vehicules, "
                             "lyokoguerriers, noyau.");
        return;
    }
    if (!prio)
    {
        m_sim.setPower(static_cast<PowerSystem>(s), start);
        return;
    }
    const int level = args.size() > 3 ? findPriority(args[3]) : -1;
    if (level < 0)
    {
        print(LogKind::Warn, "Priorité attendue : haute, normale ou basse.");
        return;
    }
    m_sim.setPriority(static_cast<PowerSystem>(s), static_cast<Priority>(level));
}

void App::printEnergy()
{
    const EnergyGrid& e = m_sim.energy();
    print(LogKind::Ok, "Énergie : " + formatEnergy(e.reserve()) + " / " + formatEnergy(e.capacity()) + " (" +
                           std::to_string(static_cast<int>(e.ratio() * 100.f)) + " %) — " + energyOutlook(e));
    print(LogKind::Info, "  production " + formatPower(e.production()) + " · consommation " +
                             formatPower(e.consumption()) + " · bilan " + formatPower(e.balance(), true));
    for (PowerSystem s : ShownSystems)
    {
        const std::string name = padRight(powerSystemName(s), 16);
        std::string kw = formatPower(e.load(s));
        kw.insert(0, kw.size() < 8 ? 8 - kw.size() : 0, ' ');
        const std::string tag = powerSystemEssential(s) ? "essentiel" : e.enabled(s) ? "sous tension" : "HORS TENSION";
        print(e.enabled(s) ? LogKind::Info : LogKind::Warn,
              "  " + name + " " + kw + "   cumul " + formatEnergy(e.consumed(s)) + "   [" + tag + "]");
    }
    print(LogKind::Dim, "  Retour vers le passé : cumul " + formatEnergy(e.consumed(PowerSystem::Rvlp)) +
                            " (coût ponctuel " + formatEnergy(e.params().costReturnToPast) + ")");
}

void App::executeEnergy(const std::vector<std::string>& args)
{
    if (args.size() == 1 || is(args[1], {"etat", "rapport", "detail", "bilan"}))
    {
        printEnergy();
        return;
    }
    const std::string& verb = args[1];
    if (is(verb, {"economie", "eco"}))
    {
        m_sim.economyMode();
        return;
    }
    const bool off = is(verb, {"couper", "off", "eteindre", "arreter"});
    const bool on = is(verb, {"activer", "allumer", "on", "retablir"});
    if (!off && !on)
    {
        print(LogKind::Warn, "Usage : energie [etat | couper <système> | activer <système> | economie]");
        return;
    }
    const int s = args.size() > 2 ? findPowerSystem(args[2]) : -1;
    if (s < 0)
    {
        print(LogKind::Warn, "Système inconnu. Non essentiels : holomap, superscan, scanners, atelier.");
        return;
    }
    m_sim.setPower(static_cast<PowerSystem>(s), on);
}

void App::printXanaDiag()
{
    const XanaState& x = m_sim.xana();
    const XanaMemory& mem = m_sim.xanaMemory();
    print(LogKind::Xana, std::string("[diag] XANA : ") + (m_sim.attack().active ? "attaque en cours" : "en sommeil") +
                             " — stratégie " + strategyName(x.strategy) + ", changements " +
                             std::to_string(x.switches) + ", vagues " + std::to_string(x.waves));
    std::array<int, RoleCount> roles{};
    for (const auto& m : m_sim.monsters())
        ++roles[static_cast<int>(m.role)];
    std::string r;
    for (int i = 0; i < RoleCount; ++i)
        if (roles[i])
            r += std::string(r.empty() ? "" : ", ") + std::to_string(roles[i]) + " " +
                 roleName(static_cast<MonsterRole>(i));
    print(LogKind::Dim, "  rôles : " + (r.empty() ? std::string("aucun") : r));
    print(LogKind::Dim, "  mémoire : " + std::to_string(mem.records().size()) + " attaque(s), escorte " +
                            std::to_string(mem.escortTendency()).substr(0, 4) + ", véhicules " +
                            std::to_string(mem.vehicleTendency()).substr(0, 4));
    for (const auto& line : m_sim.xanaJournal())
        print(LogKind::Dim, "  " + line);
}

void App::printVehicle(int v)
{
    const Vehicle& veh = m_sim.vehicle(v);
    const VehicleSpec& spec = veh.spec();
    const Warrior& owner = m_sim.warriors()[spec.owner];
    std::string s = std::string("  ") + spec.name + " (" + owner.name + ") : " + vehicleStateName(veh.state);
    if (veh.present())
    {
        const Vec2i c = util::cellOf(veh.pos);
        s += std::string(" — ") + territoryName(static_cast<Territory>(veh.sector)) + " " + std::to_string(c.x) + "," +
             std::to_string(c.y) + " alt. " + std::to_string(static_cast<int>(std::round(veh.alt))) + " — " +
             std::to_string(static_cast<int>(std::ceil(veh.hp))) + "/" + std::to_string(static_cast<int>(spec.maxHp)) +
             " PS — ";
        if (veh.riders.empty())
            s += "vide";
        for (std::size_t i = 0; i < veh.riders.size(); ++i)
            s += (i ? ", " : "") + m_sim.warriors()[veh.riders[i]].name + (i == 0 ? " (pilote)" : " (passager)");
    }
    print(veh.present() ? LogKind::Ok : LogKind::Dim, s);
}

void App::printHelp(const std::string& topic)
{
    if (topic == "vehicules" || topic == "vehicule")
    {
        const char* lines[] = {
            "Véhicules — Overbike (Ulrich, terrestre), Overboard (Odd, volant), Overwing (Yumi, volant, 2 places) :",
            "  vehicule                        état des trois véhicules",
            "  vehicule <v> [nom]              virtualise <v> à côté de <nom> (par défaut : son pilote)",
            "  <v> | <v> etat                  sélectionne le véhicule et affiche son état",
            "  <v> devirtualiser               dévirtualise (refusé si l'équipage tomberait dans le vide)",
            "  <v> va <x> <y> | <v> tour <n>   ordre au pilote (tous les ordres : « aide ordres »)",
            "  <v> debarque                    tout l'équipage descend",
            "  <noms> embarque [<v>]           monte à bord (son véhicule par défaut ; Aelita : passagère)",
            "  <noms> debarque                 descend (pas au-dessus du vide, sauf avec des ailes actives)",
            "Souris : clic gauche sur un véhicule = sélection ; clic droit dessus = embarquer la sélection ;",
            "  véhicule sélectionné + clic droit sur la carte = ordre à son pilote.",
        };
        for (const char* l : lines)
            print(l[0] == ' ' ? LogKind::Info : LogKind::Ok, l);
        return;
    }
    if (topic == "energie" || topic == "energy")
    {
        const EnergyParams& p = m_sim.energy().params();
        const char* lines[] = {
            "Énergie du SuperCalculateur — réserve (kJ), production et consommations continues (kW) :",
            "  energie                         rapport détaillé : réserve, bilan, consommation par système",
            "  energie couper <système>        met hors tension un système non essentiel",
            "  energie activer <système>       le remet sous tension",
            "  energie economie                coupe tous les systèmes non essentiels inutilisés",
            "  systèmes non essentiels : holomap (carte), superscan, scanners (veille ; transferts impossibles),",
            "    atelier (programme de Jérémie, arrêté au démarrage)",
            "Réserve vide : délestage automatique (atelier, superscan, holomap, scanners, véhicules sans risque).",
            "  Toujours garantis : noyau, maintien sur Lyoko, dévirtualisation de sécurité, RVLP d'urgence.",
        };
        for (const char* l : lines)
            print(l[0] == ' ' ? LogKind::Info : LogKind::Ok, l);
        print(LogKind::Info, "  coûts ponctuels : virtualisation " + formatEnergy(p.costVirtualization) + ", véhicule " +
                                 formatEnergy(p.costVehicleVirtualization) + ", superscan " +
                                 formatEnergy(p.costSuperscan) + ", RVLP " + formatEnergy(p.costReturnToPast));
        return;
    }
    if (is(topic, {"ressources", "ressource", "memoire", "cpu", "programmes"}))
    {
        const ResourceParams& p = m_sim.resources().params();
        const char* lines[] = {
            "Ressources informatiques — mémoire vive (Mo) et puissance de calcul (UC) des programmes :",
            "  ressources                      mémoire, charge de calcul, programmes (priorité, état)",
            "  ressources arreter <prog>       arrête un programme non essentiel et libère sa mémoire",
            "  ressources lancer <prog>        le lance (refusé si la mémoire libre ne suffit pas)",
            "  ressources priorite <prog> <p>  priorité haute, normale ou basse (critique : fixe)",
            "  ressources liberer              arrête tous les programmes non essentiels inutilisés",
            "  programmes : atelier, holomap, superscan, scanners, vehicules ; critiques : noyau,",
            "    lyokoguerriers (maintien et dévirtualisation), rvlp",
            "Mémoire pleine : transfert, véhicule, superscan ou RVLP refusés (le motif s'affiche).",
            "Calcul saturé : les programmes de basse priorité ralentissent ; chacun garde un minimum.",
            "  Toujours garantis : noyau, Lyoko, dévirtualisation de sécurité, RVLP d'urgence.",
        };
        for (const char* l : lines)
            print(l[0] == ' ' ? LogKind::Info : LogKind::Ok, l);
        print(LogKind::Info, "  capacités : " + formatMemory(p.memory) + ", " + formatCpu(p.cpu) + " ; atelier " +
                                 formatMemory(p.memAtelier) + " et " + formatCpu(p.cpuAtelier));
        return;
    }
    if (topic == "ordres" || topic == "ordre" || topic == "jeu")
    {
        const char* lines[] = {
            "Diriger l'équipe (sur Lyoko) — « <noms> <ordre> » ou « <ordre> » pour la sélection :",
            "  <noms>                          sélectionne (ex. « ulrich yumi », « tous »)",
            "  va <x> <y> | va tour <n>        déplacement vers une case ou une tour",
            "  va arrivee | repli              repli vers le point d'arrivée, sans combattre",
            "  attaque [#id | type]            attaque un monstre (le plus proche par défaut)",
            "  escorte <nom>                   suit et protège un coéquipier",
            "  defends [tour <n> | <x> <y>]    tient et défend une position",
            "  auto                            rend l'initiative (comportement autonome)",
            "  pouvoir                         capacité : Supersprint, Télékinésie, Bouclier, Ailes",
            "  embarque [<v>] | debarque       monter dans un véhicule / en descendre (« aide vehicules »)",
            "Souris : clic gauche = sélection (Maj : ajout), clic droit = ordre contextuel",
            "  (monstre → attaque, tour → y aller, coéquipier → escorte, sol → déplacement ;",
            "   Maj+clic droit = défendre). Ctrl+1..4 / Ctrl+A : sélection, F5 : capacité, Échap.",
        };
        for (const char* l : lines)
            print(l[0] == ' ' ? LogKind::Info : LogKind::Ok, l);
        return;
    }
    const char* lines[] = {
        "Commandes du SuperCalculateur (accents facultatifs, Tab pour compléter) :",
        "  superscan                       recherche les tours activées",
        "  virtualiser <noms|tous> [terr.] transfert + scanner + virtualisation",
        "  transfert <noms|tous>           place les Lyokoguerriers dans les scanners",
        "  virtualisation [territoire]     virtualise ceux qui sont dans les scanners",
        "  devirtualiser <noms|tous>       rematérialise sur Terre",
        "  code lyoko                      Aelita désactive la tour où elle se trouve",
        "  rvlp                            retour vers le passé (après désactivation)",
        "  secteur <territoire>            change le territoire affiché (ou F1-F4, clic)",
        "  tours [territoire] | monstres   état des tours / monstres détectés (avec #id)",
        "  statut                          points de vie, ordres et capacités",
        "  vehicule [<v> [nom]]            véhicules : état / virtualisation (« aide vehicules »)",
        "  energie [couper|activer <s>]    réserve, bilan, systèmes (« aide energie »)",
        "  ressources [arreter|lancer <p>] mémoire, calcul, programmes (« aide ressources »)",
        "  pause | vitesse <1-4> | effacer | quitter | xana [territoire] (test)",
        "Tapez « aide ordres » pour diriger l'équipe sur Lyoko.",
    };
    for (const char* l : lines)
        print(l[0] == ' ' ? LogKind::Info : LogKind::Ok, l);
}

void App::printStatus()
{
    for (const auto& w : m_sim.warriors())
    {
        std::string s = "  " + w.name + " : " + wstateName(w.state);
        if (w.state == WState::Lyoko)
        {
            const Vec2i c = util::cellOf(w.pos);
            s += std::string(" (") + territoryName(static_cast<Territory>(w.sector)) + " " + std::to_string(c.x) +
                 "," + std::to_string(c.y) + ") — " + std::to_string(static_cast<int>(w.lp)) + " PV — " + orderLabel(w) +
                 (w.inTower ? " — dans la tour" : "") +
                 (w.vehicle >= 0 ? std::string(" — ") + (m_sim.isPilot(int(&w - m_sim.warriors().data())) ? "pilote le " : "à bord du ") +
                                       m_sim.vehicle(w.vehicle).spec().name
                                 : std::string()) +
                 (w.falling ? " — EN CHUTE" : "");
            s += std::string(" — ") + abilityName(w.ability) +
                 (w.abilityCd > 0.f ? " " + std::to_string(static_cast<int>(std::ceil(w.abilityCd))) + " s" : " prêt");
        }
        print(w.state == WState::Lyoko ? LogKind::Ok : LogKind::Info, s);
    }
    for (int v = 0; v < VehicleCount; ++v)
        if (m_sim.vehicle(v).present())
            printVehicle(v);
    const Attack& a = m_sim.attack();
    if (!a.active)
        print(LogKind::Ok, "  Aucune activité de XANA en cours.");
    else if (!a.located)
        print(LogKind::Xana, "  Tour activée non localisée — danger " + std::to_string(static_cast<int>(a.danger)) + " %.");
    else
        print(LogKind::Xana, std::string("  Tour activée : ") + territoryName(static_cast<Territory>(a.sector)) +
                                 " n°" + std::to_string(a.tower + 1) + " — danger " +
                                 std::to_string(static_cast<int>(a.danger)) + " %.");
}

std::string App::orderLabel(const Warrior& w) const
{
    const Order& o = w.order;
    switch (o.type)
    {
        case OrderType::Auto: return "Autonome";
        case OrderType::Move: return "Va en " + std::to_string(o.cell.x) + "," + std::to_string(o.cell.y);
        case OrderType::Tower: return "Vers la tour n°" + std::to_string(o.tower + 1);
        case OrderType::Attack:
            if (const Monster* m = m_sim.monster(o.monster))
                return std::string("Attaque ") + monsterSpec(m->type).name + " #" + std::to_string(m->id);
            return "Attaque";
        case OrderType::Escort: return "Escorte " + m_sim.warriors()[o.ally].name;
        case OrderType::Defend:
            if (o.tower >= 0)
                return "Défend la tour n°" + std::to_string(o.tower + 1);
            return "Défend " + std::to_string(o.cell.x) + "," + std::to_string(o.cell.y);
        case OrderType::Retreat: return "Repli";
        case OrderType::Board: return std::string("Embarque : ") + m_sim.vehicle(o.vehicle).spec().name;
    }
    return "?";
}

// ---------------------------------------------------------------------------
// Rendu
// ---------------------------------------------------------------------------

sf::Text App::text(const std::string& s, unsigned size, sf::Color c, sf::Vector2f pos, bool bold) const
{
    sf::Text t(bold ? m_fontBold : m_font, gfx::u8(s), size);
    t.setFillColor(c);
    t.setPosition(pos);
    return t;
}

bool App::sectorVisible(int s) const
{
    // Les monstres n'apparaissent qu'une fois la tour localisée, ou si un Lyokoguerrier est sur place.
    if (m_sim.attack().active && m_sim.attack().located && m_sim.attack().sector == s)
        return true;
    for (const auto& w : m_sim.warriors())
        if (w.state == WState::Lyoko && w.sector == s)
            return true;
    return false;
}

void App::drawPanel(sf::RenderTarget& t, sf::FloatRect r, const std::string& title, sf::Color edge) const
{
    const float c = 14.f; // coins biseautés
    const auto [x, y] = r.position;
    const auto [w, h] = r.size;
    sf::ConvexShape s(6);
    s.setPoint(0, {x + c, y});
    s.setPoint(1, {x + w, y});
    s.setPoint(2, {x + w, y + h - c});
    s.setPoint(3, {x + w - c, y + h});
    s.setPoint(4, {x, y + h});
    s.setPoint(5, {x, y + c});
    s.setFillColor(theme::Panel);
    s.setOutlineThickness(1.5f);
    s.setOutlineColor(alpha(edge, 0.7f));
    t.draw(s);

    sf::RectangleShape band({w - c - 8.f, 22.f});
    band.setPosition({x + c, y + 3.f});
    band.setFillColor(alpha(edge, 0.12f));
    t.draw(band);
    sf::Text title_ = text(title, 13, edge, {x + c + 6.f, y + 6.f}, true);
    title_.setLetterSpacing(1.6f);
    t.draw(title_);
    for (int i = 0; i < 5; ++i)
    {
        sf::RectangleShape tick({6.f, 3.f});
        tick.setPosition({x + w - 16.f - i * 9.f, y + 12.f});
        tick.setFillColor(alpha(edge, 0.25f + 0.15f * i));
        t.draw(tick);
    }
}

void App::drawBar(sf::RenderTarget& t, sf::FloatRect r, float ratio, sf::Color c, int segments) const
{
    ratio = std::clamp(ratio, 0.f, 1.f);
    sf::RectangleShape back(r.size);
    back.setPosition(r.position);
    back.setFillColor(alpha(c, 0.12f));
    back.setOutlineThickness(1.f);
    back.setOutlineColor(alpha(c, 0.4f));
    t.draw(back);
    if (segments <= 0)
    {
        sf::RectangleShape fill({r.size.x * ratio, r.size.y});
        fill.setPosition(r.position);
        fill.setFillColor(c);
        t.draw(fill);
        return;
    }
    const float gap = 2.f;
    const float sw = (r.size.x - gap * (segments - 1)) / segments;
    for (int i = 0; i < segments; ++i)
    {
        const float on = std::clamp(ratio * segments - i, 0.f, 1.f);
        if (on <= 0.f)
            break;
        sf::RectangleShape seg({sw * on, r.size.y - 4.f});
        seg.setPosition({r.position.x + i * (sw + gap), r.position.y + 2.f});
        seg.setFillColor(c);
        t.draw(seg);
    }
}

void App::render(sf::RenderTarget& t)
{
    sf::Sprite bg(m_background);
    t.draw(bg);
    drawHeader(t);
    drawOverview(t);
    drawThreat(t);
    drawMap(t);
    drawWarriors(t);

    const sf::FloatRect consoleRect({10.f, 652.f}, {800.f, 238.f});
    drawResources(t);
    drawEnergy(t);
    drawPanel(t, consoleRect, "TERMINAL DE COMMANDE", theme::Cyan);
    m_console.draw(t, m_font, {{consoleRect.position.x + 6.f, consoleRect.position.y + 30.f},
                               {consoleRect.size.x - 12.f, consoleRect.size.y - 36.f}},
                   m_realTime);
    drawOverlay(t);
}

void App::drawHeader(sf::RenderTarget& t)
{
    sf::RectangleShape bar({LogicalW, 40.f});
    bar.setFillColor({6, 18, 38, 230});
    t.draw(bar);
    sf::RectangleShape line({LogicalW, 2.f});
    line.setPosition({0.f, 40.f});
    line.setFillColor(alpha(theme::Cyan, 0.6f));
    t.draw(line);

    sf::Text title = text("SUPERCALCULATEUR  //  INTERFACE DE CONTRÔLE DE LYOKO", 18, theme::Cyan, {16.f, 9.f}, true);
    title.setLetterSpacing(1.5f);
    t.draw(title);

    t.draw(text("T+ " + clockText(m_sim.time()), 18, theme::White, {760.f, 9.f}, true));
    const std::string speed = m_paused ? "PAUSE" : "VITESSE x" + std::to_string(static_cast<int>(m_speed));
    t.draw(text(speed, 14, m_paused ? theme::Orange : theme::Dim, {930.f, 12.f}));

    // Sélection courante.
    float sx = 1060.f;
    if (m_selection.empty() && m_vehicleSel >= 0)
    {
        t.draw(text("SÉL.", 12, theme::Dim, {sx, 13.f}));
        const VehicleSpec& spec = m_sim.vehicle(m_vehicleSel).spec();
        t.draw(text(spec.name, 13, gfx::toSf(m_sim.warriors()[spec.owner].color), {sx + 38.f, 12.f}, true));
    }
    if (!m_selection.empty())
    {
        t.draw(text("SÉL.", 12, theme::Dim, {sx, 13.f}));
        sx += 38.f;
        for (int w : m_selection)
        {
            const Warrior& war = m_sim.warriors()[w];
            t.draw(text(war.name, 13, gfx::toSf(war.color), {sx, 12.f}, true));
            sx += 12.f + war.name.size() * 8.f;
        }
    }

    const Attack& a = m_sim.attack();
    if (a.active && std::fmod(m_realTime, 1.f) < 0.65f)
        t.draw(text("ALERTE : TOUR ACTIVÉE", 16, theme::Red, {1370.f, 11.f}, true));
    else if (!a.active)
        t.draw(text("LYOKO : STABLE", 16, theme::Green, {1430.f, 11.f}, true));
}

void App::drawOverview(sf::RenderTarget& t)
{
    const sf::FloatRect panel({10.f, 50.f}, {320.f, 384.f});
    drawPanel(t, panel, "VUE GÉNÉRALE DE LYOKO", theme::Cyan);

    const sf::Vector2f core{170.f, 250.f};
    const sf::Vector2f thumb{130.f, 81.f};
    const sf::Vector2f pos[4] = {{core.x - thumb.x / 2.f, 88.f},
                                 {20.f, core.y - thumb.y / 2.f},
                                 {320.f - thumb.x, core.y - thumb.y / 2.f},
                                 {core.x - thumb.x / 2.f, 328.f}};

    for (int i = 0; i < 4; ++i)
    {
        const sf::Vector2f c = pos[i] + thumb / 2.f;
        thickLine(t, core, c, 2.f, alpha(theme::Cyan, 0.25f));
        const float k = std::fmod(m_realTime * 0.6f + i * 0.25f, 1.f);
        disc(t, core + (c - core) * k, 2.5f, alpha(theme::Cyan, 0.8f));
    }
    const float pulse = 0.5f + 0.5f * std::sin(m_realTime * 2.f);
    for (int i = 3; i >= 1; --i)
        disc(t, core, 6.f + i * 5.f + pulse * 2.f, alpha(theme::Cyan, 0.06f * (4 - i)));
    disc(t, core, 8.f, mix(theme::Cyan, theme::White, pulse));
    ring(t, core, 16.f + pulse * 3.f, 1.f, alpha(theme::White, 0.5f));

    const Attack& a = m_sim.attack();
    for (int i = 0; i < TerritoryCount; ++i)
    {
        m_thumbRects[i] = sf::FloatRect(pos[i], thumb);
        sf::RectangleShape sea(thumb);
        sea.setPosition(pos[i]);
        sea.setFillColor(theme::Sea);
        t.draw(sea);
        sf::Sprite s(m_sectorTex[i]);
        s.setPosition(pos[i]);
        s.setScale({thumb.x / m_sectorTex[i].getSize().x, thumb.y / m_sectorTex[i].getSize().y});
        t.draw(s);

        for (const auto& v : m_sim.vehicles())
            if (v.present() && v.sector == i)
            {
                sf::RectangleShape mark({5.f, 5.f});
                mark.setOrigin({2.5f, 2.5f});
                mark.setRotation(sf::degrees(45.f));
                mark.setPosition(pos[i] + sf::Vector2f{v.pos.x / Sector::W * thumb.x, v.pos.y / Sector::H * thumb.y});
                mark.setFillColor(sf::Color::Transparent);
                mark.setOutlineThickness(1.f);
                mark.setOutlineColor(gfx::toSf(m_sim.warriors()[v.spec().owner].color));
                t.draw(mark);
            }
        for (const auto& w : m_sim.warriors())
            if (w.state == WState::Lyoko && w.sector == i)
                disc(t, pos[i] + sf::Vector2f{w.pos.x / Sector::W * thumb.x, w.pos.y / Sector::H * thumb.y}, 2.5f,
                     gfx::toSf(w.color));

        const ScanState& sc = m_sim.scan();
        if (sc.running && sc.currentSector() == i)
        {
            const float f = sc.progress * 4.f - i;
            sf::RectangleShape sweep({3.f, thumb.y});
            sweep.setPosition({pos[i].x + f * thumb.x, pos[i].y});
            sweep.setFillColor(theme::White);
            t.draw(sweep);
            sf::RectangleShape tint({f * thumb.x, thumb.y});
            tint.setPosition(pos[i]);
            tint.setFillColor(alpha(theme::Cyan, 0.18f));
            t.draw(tint);
        }

        const sf::Color accent = gfx::toSf(territoryAccent(static_cast<Territory>(i)));
        sf::Color edge = alpha(accent, 0.6f);
        float thick = 1.f;
        if (i == m_view)
        {
            edge = theme::White;
            thick = 2.f;
        }
        if (a.active && a.located && a.sector == i && std::fmod(m_realTime, 0.8f) < 0.5f)
        {
            edge = theme::Red;
            thick = 3.f;
        }
        sf::RectangleShape frame(thumb);
        frame.setPosition(pos[i]);
        frame.setFillColor(sf::Color::Transparent);
        frame.setOutlineThickness(thick);
        frame.setOutlineColor(edge);
        t.draw(frame);

        t.draw(text(territoryName(static_cast<Territory>(i)), 12, accent, {pos[i].x, pos[i].y + thumb.y + 2.f}));
        t.draw(text("F" + std::to_string(i + 1), 11, theme::Dim, {pos[i].x + thumb.x - 18.f, pos[i].y + thumb.y + 2.f}));
    }
}

void App::drawThreat(sf::RenderTarget& t)
{
    const sf::FloatRect panel({10.f, 442.f}, {320.f, 200.f});
    const Attack& a = m_sim.attack();
    drawPanel(t, panel, "SURVEILLANCE XANA", a.active ? theme::Red : theme::Cyan);
    float y = panel.position.y + 32.f;
    const float x = panel.position.x + 12.f;

    if (!a.active)
        t.draw(text("Aucune tour activée.", 14, theme::Green, {x, y}));
    else if (!a.located)
        t.draw(text("Tour activée : position inconnue", 14, theme::Orange, {x, y}));
    else
        t.draw(text(std::string("Tour n°") + std::to_string(a.tower + 1) + " - " +
                        territoryName(static_cast<Territory>(a.sector)),
                    14, theme::Red, {x, y}, true));
    y += 22.f;

    if (m_diag && a.active)
        t.draw(text(std::string("[diag] ") + strategyName(m_sim.xana().strategy), 11, theme::Orange,
                    {x + 190.f, y - 20.f}));
    t.draw(text("Monde réel", 12, theme::Dim, {x, y}));
    t.draw(text(std::to_string(static_cast<int>(a.active ? a.danger : 0.f)) + " %", 12, theme::Dim, {x + 260.f, y}));
    y += 16.f;
    drawBar(t, {{x, y}, {296.f, 14.f}}, a.active ? a.danger / 100.f : 0.f, mix(theme::Orange, theme::Red, a.danger / 100.f),
            20);
    y += 20.f;
    if (a.active)
    {
        const std::string& desc = a.realWorld;
        const std::size_t cut = desc.size() > 40 ? desc.rfind(' ', 40) : std::string::npos;
        t.draw(text(cut == std::string::npos ? desc : desc.substr(0, cut), 11, alpha(theme::White, 0.8f), {x, y}));
        if (cut != std::string::npos)
            t.draw(text(desc.substr(cut + 1), 11, alpha(theme::White, 0.8f), {x, y + 13.f}));
    }
    y += 32.f;

    const ScanState& sc = m_sim.scan();
    const bool scanPowered = m_sim.energy().enabled(PowerSystem::Superscan);
    t.draw(text(sc.running ? "Superscan en cours..." : scanPowered ? "Superscan : prêt" : "Superscan : hors tension", 12,
                sc.running ? theme::Cyan : scanPowered ? theme::Dim : theme::Orange, {x, y}));
    y += 16.f;
    for (int i = 0; i < 4; ++i)
    {
        const float f = std::clamp(sc.progress * 4.f - i, 0.f, 1.f);
        drawBar(t, {{x + i * 75.f, y}, {70.f, 10.f}}, sc.running || sc.progress >= 1.f ? f : 0.f,
                gfx::toSf(territoryAccent(static_cast<Territory>(i))));
    }
    y += 20.f;
    t.draw(text("Attaques déjouées : " + std::to_string(m_sim.attacksFoiled()), 12, theme::Dim, {x, y}));
    t.draw(text("RVLP : " + std::to_string(m_sim.returnsToPast()), 12, theme::Dim, {x + 210.f, y}));
}

void App::drawEnergy(sf::RenderTarget& t)
{
    const EnergyGrid& e = m_sim.energy();
    const EnergyParams& p = e.params();
    const float r = e.ratio();
    const bool critical = r < p.criticalThreshold, low = r < p.lowThreshold;
    const bool blink = std::fmod(m_realTime, 1.f) < 0.6f;
    const sf::FloatRect panel({1200.f, 652.f}, {390.f, 238.f});
    drawPanel(t, panel, "ÉNERGIE", critical ? theme::Red : low ? theme::Orange : theme::Cyan);
    const float x = panel.position.x + 12.f, w = panel.size.x - 24.f;
    float y = panel.position.y + 30.f;

    // Réserve.
    const sf::Color level = critical ? theme::Red : low ? theme::Orange : theme::Green;
    t.draw(text("Réserve", 12, theme::Dim, {x, y}));
    const std::string amount = formatEnergy(e.reserve()) + " / " + formatEnergy(e.capacity());
    t.draw(text(amount, 12, theme::White, {x + w - amount.size() * 7.2f + 8.f, y}));
    y += 17.f;
    drawBar(t, {{x, y}, {w - 46.f, 14.f}}, r, level, 24);
    t.draw(text(std::to_string(static_cast<int>(r * 100.f)) + " %", 13, level, {x + w - 40.f, y - 1.f}, true));
    y += 20.f;

    // Bilan.
    const float b = e.balance();
    const sf::Color bc = b < -1e-3f ? theme::Orange : theme::Green;
    t.draw(text("Prod. " + formatPower(e.production()), 12, theme::Green, {x, y}));
    t.draw(text("Conso. " + formatPower(e.consumption()), 12, theme::Cyan, {x + 128.f, y}));
    t.draw(text("Bilan " + formatPower(b, true), 12, bc, {x + 258.f, y}, true));
    y += 16.f;
    t.draw(text(energyOutlook(e), 11, alpha(bc, 0.85f), {x, y}));
    y += 20.f;

    // Détail par système : charge actuelle, part de la consommation, état.
    const float total = std::max(1.f, e.consumption());
    for (PowerSystem s : ShownSystems)
    {
        const bool powered = e.enabled(s);
        const sf::Color c = powered ? theme::White : theme::Dim;
        t.draw(text(powerSystemName(s), 11, alpha(c, 0.9f), {x, y}));
        drawBar(t, {{x + 128.f, y + 2.f}, {120.f, 9.f}}, e.load(s) / total, alpha(theme::Cyan, powered ? 0.9f : 0.3f));
        t.draw(text(powered ? formatPower(e.load(s)) : "coupé", 11, powered ? theme::Cyan : theme::Orange,
                    {x + 258.f, y}));
        if (powerSystemEssential(s))
            t.draw(text("ess.", 10, theme::Dim, {x + w - 26.f, y + 1.f}));
        y += 15.f;
    }

    // Alerte.
    y = panel.position.y + panel.size.y - 22.f;
    if (e.starved() || e.reserve() <= 0.f)
    {
        if (blink)
            t.draw(text("RÉSERVE ÉPUISÉE : DÉLESTAGE", 13, theme::Red, {x, y}, true));
    }
    else if (critical)
    {
        if (blink)
            t.draw(text("RÉSERVE CRITIQUE", 13, theme::Red, {x, y}, true));
    }
    else if (low)
        t.draw(text("Réserve basse : « energie economie »", 12, theme::Orange, {x, y}));
    else
    {
        int off = 0;
        for (PowerSystem s : ShownSystems)
            off += !e.enabled(s) && powerSystemDefaultOn(s); // l'atelier arrêté est l'état normal
        t.draw(text(off ? std::to_string(off) + " système(s) hors tension" : "Systèmes nominaux", 12,
                    off ? theme::Orange : alpha(theme::Green, 0.8f), {x, y}));
    }
}

void App::drawResources(sf::RenderTarget& t)
{
    const ResourceGrid& r = m_sim.resources();
    const ResourceParams& p = r.params();
    const float mr = r.memoryRatio();
    const bool memFull = mr >= p.memoryAlert, cpuFull = r.saturated();
    const bool blink = std::fmod(m_realTime, 1.f) < 0.6f;
    const sf::FloatRect panel({820.f, 652.f}, {370.f, 238.f});
    drawPanel(t, panel, "RESSOURCES", memFull ? theme::Red : cpuFull ? theme::Orange : theme::Cyan);
    const float x = panel.position.x + 12.f, w = panel.size.x - 24.f;
    float y = panel.position.y + 30.f;
    const auto right = [&](const std::string& s, unsigned size, sf::Color c, float yy)
    { t.draw(text(s, size, c, {x + w - gfx::u8(s).getSize() * size * 0.6f, yy})); };

    // Mémoire : totale, utilisée, disponible, et ce qui est réservé.
    const sf::Color mc = memFull ? theme::Red : mr >= p.memoryAlert - 0.15f ? theme::Orange : theme::Green;
    t.draw(text("Mémoire", 12, theme::Dim, {x, y}));
    right(formatMemory(r.memoryUsed()) + " / " + formatMemory(r.memoryCapacity()), 12, theme::White, y);
    y += 17.f;
    drawBar(t, {{x, y}, {w - 46.f, 14.f}}, std::min(1.f, mr), mc, 24);
    t.draw(text(std::to_string(static_cast<int>(mr * 100.f)) + " %", 13, mc, {x + w - 40.f, y - 1.f}, true));
    y += 19.f;
    t.draw(text("Réservé " + formatMemory(r.memoryReserved()) + " · progr. " + formatMemory(r.memoryPrograms()) +
                    " · libre " + formatMemory(r.memoryFree()),
                11, alpha(mc, 0.85f), {x, y}));
    y += 18.f;

    // Calcul : charge globale et demande.
    const sf::Color cc = cpuFull ? theme::Orange : theme::Green;
    t.draw(text("Calcul", 12, theme::Dim, {x, y}));
    right("demande " + formatCpu(r.cpuDemandTotal()) + " / " + formatCpu(r.cpuCapacity()), 12,
          cpuFull ? theme::Orange : theme::White, y);
    y += 17.f;
    drawBar(t, {{x, y}, {w - 46.f, 14.f}}, std::min(1.f, r.cpuLoad()), cc, 24);
    t.draw(text(std::to_string(static_cast<int>(r.cpuLoad() * 100.f)) + " %", 13, cc, {x + w - 40.f, y - 1.f}, true));
    y += 21.f;

    // Programmes : mémoire, calcul attribué, priorité, état d'exécution.
    for (PowerSystem s : ShownSystems)
    {
        const std::string state = programState(m_sim, s);
        const bool off = state == "arrêté", slow = state.starts_with("ralenti");
        const sf::Color c = off ? theme::Dim : theme::White;
        t.draw(text(s == PowerSystem::Noyau ? "Noyau et Lyoko" : powerSystemName(s), 11, alpha(c, 0.9f), {x, y}));
        const std::string mem = formatMemory(r.memory(s) + (s == PowerSystem::Noyau ? r.memoryReserved() : 0.f));
        t.draw(text(mem, 11, off ? theme::Dim : theme::Cyan, {x + 150.f - mem.size() * 6.6f, y}));
        t.draw(text(formatCpu(r.cpu(s)), 11, slow ? theme::Orange : off ? theme::Dim : theme::Cyan, {x + 160.f, y}));
        t.draw(text(priorityShort(r.priority(s)), 10, r.priority(s) == Priority::Critique ? theme::Dim : theme::White,
                    {x + 228.f, y + 1.f}));
        t.draw(text(state, 11, off ? theme::Orange : slow ? theme::Orange : alpha(theme::Green, 0.85f),
                    {x + 258.f, y}));
        y += 13.f;
    }

    // Alertes de saturation.
    y = panel.position.y + panel.size.y - 22.f;
    if (memFull)
    {
        if (blink)
            t.draw(text("MÉMOIRE SATURÉE", 13, theme::Red, {x, y}, true));
    }
    else if (cpuFull)
        t.draw(text("Calcul saturé : ralentissements", 12, theme::Orange, {x, y}));
    else
        t.draw(text("Ressources nominales", 12, alpha(theme::Green, 0.8f), {x, y}));
}

void App::drawMonster(sf::RenderTarget& t, const Monster& m, sf::Vector2f p) const
{
    // Glyphes géométriques originaux : un par famille de monstre.
    const float bob = std::sin(m.phase * 4.f) * 1.2f;
    sf::ConvexShape body;
    float r = 7.f;
    switch (m.type)
    {
        case MonsterType::Kankrelat: body = polygon(3, r = 6.f, -Pi / 2.f); break;
        case MonsterType::Blok: body = polygon(4, r = 7.5f, Pi / 4.f); break;
        case MonsterType::Krabe:
            body = polygon(4, r = 9.f);
            body.setScale({1.4f, 0.8f});
            break;
        case MonsterType::Frelion:
        {
            body = sf::ConvexShape(8);
            for (int i = 0; i < 8; ++i)
            {
                const float a = i * Pi / 4.f + m.phase;
                const float rr = (i % 2) ? 3.f : 8.f;
                body.setPoint(i, {std::cos(a) * rr, std::sin(a) * rr});
            }
            r = 8.f;
            p.y += bob * 2.f;
            break;
        }
        case MonsterType::Megatank: body = polygon(16, r = 10.f); break;
        case MonsterType::Tarentule: body = polygon(6, r = 9.f, m.phase * 0.5f); break;
    }
    disc(t, p, r + 6.f, {255, 40, 40, 40});
    body.setPosition(p);
    body.setFillColor(m.hitFlash > 0.f ? mix({40, 10, 15}, sf::Color::White, m.hitFlash) : sf::Color{40, 10, 15});
    body.setOutlineThickness(1.8f);
    body.setOutlineColor({255, 70, 70});
    t.draw(body);
    if (m.type == MonsterType::Megatank)
        ring(t, p, 5.f, 1.5f, {255, 150, 150});
    disc(t, p, 2.2f + 0.6f * std::sin(m.phase * 6.f), {255, 220, 220});

    // Étourdi : petites étincelles qui tournent.
    if (m.stun > 0.f)
        for (int i = 0; i < 3; ++i)
        {
            const float a = m_realTime * 6.f + i * 2.f * Pi / 3.f;
            disc(t, p + sf::Vector2f{std::cos(a) * (r + 5.f), std::sin(a) * 4.f - r - 4.f}, 1.8f, theme::Cyan);
        }

    const float ratio = m.hp / monsterSpec(m.type).hp;
    if (ratio < 1.f)
        drawBar(t, {{p.x - 10.f, p.y - r - 9.f}, {20.f, 3.f}}, ratio, theme::Red);
}

sf::Vector2f App::riderOffset(int warrior) const
{
    const Warrior& w = m_sim.warriors()[warrior];
    if (w.vehicle < 0)
        return {};
    return m_sim.isPilot(warrior) ? sf::Vector2f{-8.f, -13.f} : sf::Vector2f{9.f, -13.f};
}

void App::drawVehicle(sf::RenderTarget& t, const Vehicle& v, sf::Vector2f p) const
{
    // Symboles géométriques originaux, orientés selon le cap du véhicule.
    const VehicleSpec& spec = v.spec();
    const sf::Color col = gfx::toSf(m_sim.warriors()[spec.owner].color);
    const float heading = std::atan2(v.heading.y, v.heading.x);
    const bool appearing = v.state == VehicleState::Virtualisation;
    const float k = appearing ? std::min(1.f, v.timer / Simulation::VehicleVirtualizationTime) : 1.f;
    const sf::Color body = v.hitFlash > 0.f ? mix({16, 22, 34}, sf::Color::White, v.hitFlash) : sf::Color{16, 22, 34};

    // Altitude : ombre portée au sol, d'autant plus large que le véhicule vole haut.
    const Terrain& terrain = m_sim.sector(v.sector).terrain();
    const float height = v.alt - terrain.columnTop(util::cellOf(v.pos));
    if (spec.flying)
    {
        sf::CircleShape shadow(10.f + height * 1.5f);
        shadow.setOrigin({shadow.getRadius(), shadow.getRadius()});
        shadow.setScale({1.f, 0.55f});
        shadow.setPosition(p + sf::Vector2f{3.f, 5.f});
        shadow.setFillColor({0, 0, 0, static_cast<std::uint8_t>(std::max(25.f, 90.f - height * 6.f))});
        t.draw(shadow);
    }
    if (appearing)
        for (int i = 0; i < 2; ++i)
            ring(t, p, 6.f + (1.f - k) * 26.f + i * 6.f, 1.5f, alpha(col, k));

    auto oriented = [&](std::initializer_list<sf::Vector2f> pts)
    {
        sf::ConvexShape shape(pts.size());
        std::size_t i = 0;
        for (const auto& q : pts)
            shape.setPoint(i++, q);
        shape.setRotation(sf::radians(heading));
        shape.setPosition(p);
        shape.setScale({k, k});
        shape.setFillColor(body);
        shape.setOutlineThickness(2.f);
        shape.setOutlineColor(col);
        return shape;
    };
    switch (v.type)
    {
        case VehicleType::Overbike:
        {
            // Roue unique à rayons qui tournent, avec un éperon vers l'avant.
            const float spin = m_realTime * 8.f;
            disc(t, p, 10.f * k, body);
            ring(t, p, 10.f * k, 2.f, col);
            for (int i = 0; i < 3; ++i)
            {
                const float a = spin + i * 2.f * Pi / 3.f;
                thickLine(t, p, p + sf::Vector2f{std::cos(a), std::sin(a)} * 8.f * k, 1.5f, alpha(col, 0.7f));
            }
            t.draw(oriented({{10.f, -4.f}, {17.f, 0.f}, {10.f, 4.f}}));
            break;
        }
        case VehicleType::Overboard:
            // Planche hexagonale allongée, halo de sustentation dessous.
            disc(t, p, 11.f, alpha(col, 0.12f + 0.06f * std::sin(m_realTime * 6.f)));
            t.draw(oriented({{-11.f, -3.f}, {-6.f, -6.f}, {12.f, -4.f}, {15.f, 0.f}, {12.f, 4.f}, {-6.f, 6.f}, {-11.f, 3.f}}));
            break;
        case VehicleType::Overwing:
        {
            // Aile delta échancrée à deux places.
            t.draw(oriented({{16.f, 0.f}, {-9.f, -14.f}, {-4.f, 0.f}, {-9.f, 14.f}}));
            const sf::Vector2f fwd{std::cos(heading), std::sin(heading)};
            for (int seat = 0; seat < spec.seats; ++seat)
                disc(t, p + fwd * (5.f - seat * 7.f), 2.2f,
                     seat < static_cast<int>(v.riders.size()) ? theme::White : alpha(col, 0.5f));
            break;
        }
    }
    // État : résistance et altitude.
    const float ratio = v.hp / spec.maxHp;
    drawBar(t, {{p.x - 12.f, p.y + 15.f}, {24.f, 3.f}}, ratio, mix(theme::Red, theme::Orange, ratio));
    if (spec.flying)
        t.draw(text("z" + std::to_string(static_cast<int>(std::round(v.alt))), 9, alpha(col, 0.9f), p + sf::Vector2f{13.f, 4.f}));
}

void App::drawVehicleInfo(sf::RenderTarget& t)
{
    // Fiche contextuelle du véhicule sélectionné, en bas à gauche de la carte.
    if (m_vehicleSel < 0)
        return;
    const Vehicle& v = m_sim.vehicle(m_vehicleSel);
    const VehicleSpec& spec = v.spec();
    const sf::Color col = gfx::toSf(m_sim.warriors()[spec.owner].color);
    const sf::FloatRect box({MapOrigin.x + 6.f, MapOrigin.y + Sector::H * Cell - 96.f}, {300.f, 90.f});
    sf::RectangleShape bg(box.size);
    bg.setPosition(box.position);
    bg.setFillColor({4, 14, 30, 225});
    bg.setOutlineThickness(1.5f);
    bg.setOutlineColor(col);
    t.draw(bg);
    const float x = box.position.x + 8.f;
    float y = box.position.y + 5.f;
    t.draw(text(std::string(spec.name) + (spec.flying ? "  · volant" : "  · terrestre") +
                    (spec.seats > 1 ? "  · " + std::to_string(spec.seats) + " places" : ""),
                13, col, {x, y}, true));
    y += 18.f;
    std::string st = vehicleStateName(v.state);
    if (v.present())
    {
        const Vec2i c = util::cellOf(v.pos);
        st += std::string(" · ") + territoryName(static_cast<Territory>(v.sector)) + " " + std::to_string(c.x) + "," +
              std::to_string(c.y) + " · alt. " + std::to_string(static_cast<int>(std::round(v.alt)));
    }
    t.draw(text(st, 11, v.present() ? theme::White : theme::Dim, {x, y}));
    y += 15.f;
    std::string crew = "Équipage : ";
    if (v.riders.empty())
        crew += "aucun";
    for (std::size_t i = 0; i < v.riders.size(); ++i)
        crew += (i ? ", " : "") + m_sim.warriors()[v.riders[i]].name + (i == 0 ? " (pilote)" : " (passager)");
    t.draw(text(crew, 11, theme::White, {x, y}));
    y += 15.f;
    t.draw(text("PS " + std::to_string(static_cast<int>(std::ceil(v.hp))) + "/" + std::to_string(int(spec.maxHp)) +
                    "   vit. " + std::to_string(int(spec.speed)) +
                    (spec.flying ? "   plafond " + std::to_string(int(spec.maxAltitude)) : ""),
                11, theme::Dim, {x, y}));
    y += 15.f;
    drawBar(t, {{x, y}, {284.f, 7.f}}, v.present() ? v.hp / spec.maxHp : 0.f,
            mix(theme::Red, theme::Green, v.hp / spec.maxHp), 10);
}

void App::drawMap(sf::RenderTarget& t)
{
    const int si = m_view;
    const Sector& sector = m_sim.sector(si);
    const sf::Color accent = gfx::toSf(territoryAccent(static_cast<Territory>(si)));
    const sf::FloatRect panel({340.f, 50.f}, {880.f, 592.f});
    drawPanel(t, panel, std::string("TERRITOIRE : ") + territoryName(static_cast<Territory>(si)), accent);

    const sf::Vector2f size{float(Sector::W * SectorCellPx), float(Sector::H * SectorCellPx)};
    m_mapRect = {MapOrigin, size};

    // Holomap hors tension : plus de projection (ni survol ni clic sur la carte).
    if (!m_sim.energy().enabled(PowerSystem::Holomap))
    {
        m_mapRect = {};
        m_hover.reset();
        sf::RectangleShape off(size);
        off.setPosition(MapOrigin);
        off.setFillColor({3, 10, 22});
        t.draw(off);
        const sf::Vector2f c = MapOrigin + size / 2.f;
        t.draw(text("HOLOMAP HORS TENSION", 22, alpha(theme::Dim, 0.9f), {c.x - 130.f, c.y - 24.f}, true));
        t.draw(text("« energie activer holomap » pour rétablir la projection", 13, theme::Dim, {c.x - 215.f, c.y + 10.f}));
        return;
    }

    // Mer numérique animée.
    sf::RectangleShape sea(size);
    sea.setPosition(MapOrigin);
    sea.setFillColor(theme::Sea);
    t.draw(sea);
    sf::VertexArray waves(sf::PrimitiveType::Lines);
    for (float y = 0.f; y < size.y; y += 6.f)
    {
        const float a = 0.05f + 0.05f * std::sin(y * 0.05f + m_realTime * 1.5f);
        const float off = std::fmod(m_realTime * 30.f + y * 3.f, 60.f);
        for (float x = -off; x < size.x; x += 60.f)
        {
            const float x0 = std::max(0.f, x), x1 = std::min(size.x, x + 34.f);
            if (x1 <= x0)
                continue;
            waves.append({MapOrigin + sf::Vector2f{x0, y}, alpha({80, 170, 255}, a)});
            waves.append({MapOrigin + sf::Vector2f{x1, y}, alpha({80, 170, 255}, a)});
        }
    }
    t.draw(waves);

    sf::Sprite terrain(m_sectorTex[si]);
    terrain.setPosition(MapOrigin);
    t.draw(terrain);

    // Grille holographique + graduations tous les 8 cases (pour les ordres « va x y »).
    sf::VertexArray grid(sf::PrimitiveType::Lines);
    const sf::Color gc = alpha(theme::Cyan, 0.07f);
    for (int x = 0; x <= Sector::W; x += 4)
    {
        grid.append({MapOrigin + sf::Vector2f{x * Cell, 0.f}, gc});
        grid.append({MapOrigin + sf::Vector2f{x * Cell, size.y}, gc});
    }
    for (int y = 0; y <= Sector::H; y += 4)
    {
        grid.append({MapOrigin + sf::Vector2f{0.f, y * Cell}, gc});
        grid.append({MapOrigin + sf::Vector2f{size.x, y * Cell}, gc});
    }
    t.draw(grid);
    for (int x = 0; x < Sector::W; x += 8)
        t.draw(text(std::to_string(x), 9, alpha(theme::Cyan, 0.45f), MapOrigin + sf::Vector2f{x * Cell + 2.f, 1.f}));
    for (int y = 8; y < Sector::H; y += 8)
        t.draw(text(std::to_string(y), 9, alpha(theme::Cyan, 0.45f), MapOrigin + sf::Vector2f{2.f, y * Cell + 1.f}));

    const Attack& a = m_sim.attack();

    // Point d'arrivée des virtualisations.
    const sf::Vector2f arrival = toScreen(util::center(sector.arrival()));
    ring(t, arrival, 7.f, 1.f, alpha(theme::White, 0.35f));
    for (const auto& w : m_sim.warriors())
        if (w.state == WState::Virtualisation && w.targetSector == si)
        {
            const float k = std::fmod(m_realTime * 2.f, 1.f);
            ring(t, arrival, 30.f * (1.f - k) + 4.f, 2.f, gfx::toSf(w.color, static_cast<std::uint8_t>(255 * k)));
            disc(t, arrival, 6.f, gfx::toSf(w.color, 150));
        }

    // Tours.
    for (std::size_t i = 0; i < sector.towers().size(); ++i)
    {
        const Tower& tw = sector.towers()[i];
        const sf::Vector2f p = toScreen(util::center(tw.cell));
        sf::Color c = {200, 235, 255};
        const bool xanaVisible = tw.state == TowerState::Xana && a.located;
        if (xanaVisible)
            c = theme::Red;
        else if (tw.state == TowerState::Liberee)
            c = theme::Green;

        if (xanaVisible || tw.state == TowerState::Liberee)
            for (int k = 0; k < 3; ++k)
            {
                const float f = std::fmod(m_realTime * 0.7f + k / 3.f, 1.f);
                ring(t, p, 10.f + f * 34.f, 2.f, alpha(c, 1.f - f));
            }
        disc(t, p, 14.f, alpha(c, 0.15f));
        auto base = polygon(8, 9.f, Pi / 8.f);
        base.setPosition(p);
        base.setFillColor({14, 22, 34});
        base.setOutlineThickness(2.f);
        base.setOutlineColor(c);
        t.draw(base);
        disc(t, p, 3.5f, c);
        t.draw(text(std::to_string(i + 1), 11, alpha(c, 0.9f), p + sf::Vector2f{10.f, -18.f}));
    }

    drawOrders(t, si);

    // Tirs et explosions.
    for (const auto& b : m_sim.beams())
        if (b.sector == si)
            thickLine(t, toScreen(b.from), toScreen(b.to), 2.5f,
                      gfx::toSf(b.color, static_cast<std::uint8_t>(255 * b.ttl / b.life)));
    for (const auto& b : m_sim.bursts())
        if (b.sector == si)
        {
            const float k = 1.f - b.ttl / b.life;
            ring(t, toScreen(b.at), 4.f + k * 22.f, 2.f, gfx::toSf(b.color, static_cast<std::uint8_t>(255 * (1.f - k))));
        }

    // Monstres (visibles uniquement si le territoire est surveillé).
    const bool visible = sectorVisible(si);
    if (visible)
        for (const auto& m : m_sim.monsters())
            if (m.sector == si)
            {
                drawMonster(t, m, toScreen(worldPos(m)));
                if (m_diag && m.role != MonsterRole::Libre)
                {
                    // Diagnostic : rôle confié par XANA (deux lettres) et poste tenu.
                    static const char* tags[RoleCount] = {"", "DEF", "ASS", "EMB", "DIV", "POU", "INT", "ENC", "REG"};
                    const std::string tag = tags[static_cast<int>(m.role)];
                    sf::Text label = text(tag, 11, theme::Orange, toScreen(worldPos(m)) + sf::Vector2f{8.f, -16.f}, true);
                    label.setOutlineColor(sf::Color::Black);
                    label.setOutlineThickness(2.f);
                    t.draw(label);
                }
            }

    // Véhicules.
    for (int v = 0; v < VehicleCount; ++v)
    {
        const Vehicle& veh = m_sim.vehicle(v);
        if (!veh.present() || veh.sector != si)
            continue;
        const sf::Vector2f p = toScreen(worldPos(veh));
        if (m_vehicleSel == v)
            dashedRing(t, p, 21.f, 2.f, theme::White, m_realTime * 1.5f);
        drawVehicle(t, veh, p);
    }

    // Lyokoguerriers : marqueurs en losange avec initiale (réduits et décalés à bord d'un véhicule).
    for (std::size_t i = 0; i < m_sim.warriors().size(); ++i)
    {
        const Warrior& w = m_sim.warriors()[i];
        if (w.state != WState::Lyoko || w.sector != si)
            continue;
        const sf::Vector2f p = toScreen(worldPos(w)) + riderOffset(static_cast<int>(i));
        const sf::Color col = gfx::toSf(w.color);
        const bool active = w.abilityTime > 0.f;

        if (isSelected(static_cast<int>(i)))
            dashedRing(t, p, 17.f, 2.f, theme::White, m_realTime * 1.5f);
        disc(t, p, 13.f, alpha(col, 0.18f));
        if (active && w.ability == Ability::Bouclier)
        {
            disc(t, p, 15.f, alpha(theme::Cyan, 0.25f));
            ring(t, p, 15.f, 2.f, alpha(theme::Cyan, 0.8f));
        }
        if (active && w.ability == Ability::Ailes)
            for (float side : {-1.f, 1.f})
            {
                sf::ConvexShape wing(3);
                const float flap = 3.f * std::sin(m_realTime * 12.f);
                wing.setPoint(0, p + sf::Vector2f{side * 6.f, 0.f});
                wing.setPoint(1, p + sf::Vector2f{side * 22.f, -10.f + flap});
                wing.setPoint(2, p + sf::Vector2f{side * 16.f, 6.f});
                wing.setFillColor(alpha(col, 0.6f));
                t.draw(wing);
            }
        if (active && w.ability == Ability::Supersprint)
            for (int k = 1; k <= 3; ++k)
                disc(t, p - sf::Vector2f{0.f, 0.f} + sf::Vector2f{std::sin(m_realTime * 20.f + k) * 2.f, 0.f}, 13.f + k * 3.f,
                     alpha(col, 0.08f));

        auto mark = polygon(4, w.vehicle >= 0 ? 7.f : 9.f, -Pi / 2.f);
        mark.setPosition(p);
        if (w.falling)
            mark.setRotation(sf::radians(m_realTime * 12.f)); // chute : il tourbillonne
        mark.setFillColor(w.hitFlash > 0.f ? mix(col, sf::Color::White, w.hitFlash) : col);
        mark.setOutlineThickness(1.5f);
        mark.setOutlineColor(theme::White);
        t.draw(mark);
        sf::Text init = text(w.name.substr(0, 1), 11, {10, 10, 20}, {}, true);
        const auto b = init.getLocalBounds();
        init.setOrigin(b.position + b.size / 2.f);
        init.setPosition(p);
        t.draw(init);
        drawBar(t, {{p.x - 12.f, p.y - 17.f}, {24.f, 4.f}}, w.lp / 100.f, mix(theme::Red, theme::Green, w.lp / 100.f));
        if (w.inTower)
        {
            ring(t, p, 16.f + 2.f * std::sin(m_realTime * 5.f), 2.f, theme::Green);
            if (a.codeEntering)
            {
                const std::string code = "LYOKO";
                const std::size_t n = std::min<std::size_t>(code.size(), static_cast<std::size_t>(a.codeTimer / 0.5f) + 1);
                sf::Text ct = text("CODE : " + code.substr(0, n), 16, theme::Green, p + sf::Vector2f{20.f, -12.f}, true);
                sf::RectangleShape back(ct.getLocalBounds().size + sf::Vector2f{10.f, 8.f});
                back.setPosition(ct.getPosition() + ct.getLocalBounds().position - sf::Vector2f{5.f, 4.f});
                back.setFillColor({0, 20, 10, 200});
                t.draw(back);
                t.draw(ct);
            }
        }
    }

    drawBubbles(t, si);
    drawVehicleInfo(t);

    // Balayage du superscan sur la carte.
    const ScanState& sc = m_sim.scan();
    if (sc.running && sc.currentSector() == si)
    {
        const float f = sc.progress * 4.f - si;
        sf::RectangleShape tint({f * size.x, size.y});
        tint.setPosition(MapOrigin);
        tint.setFillColor(alpha(theme::Cyan, 0.08f));
        t.draw(tint);
        thickLine(t, MapOrigin + sf::Vector2f{f * size.x, 0.f}, MapOrigin + sf::Vector2f{f * size.x, size.y}, 3.f,
                  theme::White);
        t.draw(text("SUPERSCAN", 14, theme::White, MapOrigin + sf::Vector2f{f * size.x + 6.f, 6.f}, true));
    }

    // Survol : case, et infobulle sur un monstre.
    if (m_hover)
    {
        const Vec2i c = util::cellOf(*m_hover);
        sf::RectangleShape h({Cell, Cell});
        h.setPosition(toScreen(Vec2f{float(c.x), float(c.y)}));
        h.setFillColor(sf::Color::Transparent);
        h.setOutlineThickness(1.f);
        h.setOutlineColor(alpha(theme::White, 0.7f));
        t.draw(h);
        std::string info = "x " + std::to_string(c.x) + "  y " + std::to_string(c.y);
        if (!sector.walkable(c))
            info += "  (vide)";
        else
            info += "  alt. " + std::to_string(static_cast<int>(std::round(sector.altitude(c))));
        for (int v = 0; v < VehicleCount; ++v)
        {
            const Vehicle& veh = m_sim.vehicle(v);
            if (veh.present() && veh.sector == si && util::dist(veh.pos, *m_hover) < 1.5f)
                info += std::string("  ") + veh.spec().name + " " + std::to_string(static_cast<int>(std::ceil(veh.hp))) + " PS";
        }
        if (visible)
            for (const auto& m : m_sim.monsters())
                if (m.sector == si && util::dist(m.pos, *m_hover) < 1.5f)
                    info += "  #" + std::to_string(m.id) + " " + monsterSpec(m.type).name + " " +
                            std::to_string(static_cast<int>(std::ceil(m.hp))) + " PV";
        t.draw(text(info, 12, theme::White, {panel.position.x + 420.f, panel.position.y + 7.f}));
    }

    // Aide contextuelle selon la sélection.
    std::string hint = "Clic gauche : sélection   Clic droit : ordre (Maj : défendre)   Ctrl+1-4 : équipier   F5 : capacité";
    if (m_vehicleSel >= 0 && m_selection.empty())
        hint = std::string(m_sim.vehicle(m_vehicleSel).spec().name) +
               " sélectionné : clic droit = ordre au pilote   « debarque » / « devirtualiser »   Échap";
    else if (!m_selection.empty())
        for (int w : m_selection)
            if (m_sim.warriors()[w].vehicle >= 0)
            {
                hint = "À bord : clic droit = ordre au pilote   « debarque » pour descendre   F5 : Bouclier seulement";
                break;
            }
    t.draw(text(hint, 11, theme::Dim, {MapOrigin.x, MapOrigin.y + size.y + 4.f}));
}

void App::drawOrders(sf::RenderTarget& t, int si)
{
    // Itinéraires, destinations et cibles de chaque Lyokoguerrier.
    for (std::size_t i = 0; i < m_sim.warriors().size(); ++i)
    {
        const Warrior& w = m_sim.warriors()[i];
        if (w.state != WState::Lyoko || w.sector != si || w.inTower)
            continue;
        if (w.vehicle >= 0 && !m_sim.isPilot(static_cast<int>(i)))
            continue; // passager : c'est le pilote qui décide de la route
        const sf::Color col = gfx::toSf(w.color);
        const bool sel = isSelected(static_cast<int>(i)) || (w.vehicle >= 0 && m_vehicleSel == w.vehicle);
        const float a = sel ? 0.9f : 0.45f;
        const sf::Vector2f p = toScreen(worldPos(w));

        // Itinéraire en pointillés lumineux qui défilent (celui du véhicule pour un pilote ;
        // trait plus épais pour une route aérienne).
        const auto& route = w.vehicle >= 0 ? m_sim.vehicle(w.vehicle).path : w.path;
        const bool air = w.vehicle >= 0 && m_sim.vehicle(w.vehicle).spec().flying;
        if (!route.empty())
        {
            sf::Vector2f prev = p;
            float travelled = 0.f;
            for (const auto& c : route)
            {
                const float z = m_sim.sector(w.sector).terrain().surface(c).value_or(Terrain::SeaLevel);
                const sf::Vector2f q = toScreen(util::lift(util::center(c.cell), z));
                dashedLine(t, prev, q, (sel ? 2.f : 1.5f) + (air ? 1.f : 0.f), alpha(col, a), air ? 8.f : 5.f,
                           travelled - m_realTime * 20.f);
                travelled += (q - prev).length();
                prev = q;
            }
        }

        const Order& o = w.order;
        switch (o.type)
        {
            case OrderType::Move:
            {
                const sf::Vector2f d = toScreen(util::center(o.cell));
                thickLine(t, d + sf::Vector2f{-6.f, -6.f}, d + sf::Vector2f{6.f, 6.f}, 2.5f, alpha(col, a));
                thickLine(t, d + sf::Vector2f{-6.f, 6.f}, d + sf::Vector2f{6.f, -6.f}, 2.5f, alpha(col, a));
                break;
            }
            case OrderType::Tower:
                dashedRing(t, toScreen(util::center(m_sim.sector(si).towers()[o.tower].cell)), 20.f, 2.f, alpha(col, a),
                           -m_realTime);
                break;
            case OrderType::Escort:
            {
                const Warrior& ally = m_sim.warriors()[o.ally];
                dashedLine(t, p, toScreen(worldPos(ally)), 1.5f, alpha(col, a * 0.8f), 3.f, 0.f);
                dashedRing(t, toScreen(worldPos(ally)), 22.f, 1.5f, alpha(col, a), m_realTime * 0.8f, 6);
                break;
            }
            case OrderType::Defend:
            {
                const sf::Vector2f d = toScreen(util::center(o.cell));
                ring(t, d, 8.f * Cell, 1.f, alpha(col, a * 0.35f));
                auto shield = polygon(6, 6.f, Pi / 6.f);
                shield.setPosition(d);
                shield.setFillColor(alpha(col, a * 0.5f));
                shield.setOutlineThickness(1.5f);
                shield.setOutlineColor(alpha(col, a));
                t.draw(shield);
                break;
            }
            case OrderType::Retreat:
                dashedRing(t, toScreen(util::center(m_sim.sector(si).arrival())), 12.f, 2.f, alpha(col, a), m_realTime * 2.f);
                break;
            case OrderType::Board:
            {
                const Vehicle& veh = m_sim.vehicle(o.vehicle);
                if (veh.present() && veh.sector == si)
                {
                    dashedLine(t, p, toScreen(worldPos(veh)), 1.5f, alpha(col, a * 0.8f), 3.f, 0.f);
                    dashedRing(t, toScreen(worldPos(veh)), 24.f, 1.5f, alpha(col, a), -m_realTime, 4);
                }
                break;
            }
            default: break;
        }

        // Cible engagée : réticule.
        const int target = o.type == OrderType::Attack ? o.monster : w.engaged;
        if (const Monster* m = m_sim.monster(target); m && m->sector == si && sectorVisible(si))
        {
            const sf::Vector2f mp = toScreen(worldPos(*m));
            dashedLine(t, p, mp, 1.5f, alpha(col, a * 0.7f), 4.f, m_realTime * 30.f);
            dashedRing(t, mp, 15.f, 2.f, alpha(col, a), m_realTime * 3.f, 4);
        }
    }

    // Visées des monstres (fines lignes rouges).
    if (sectorVisible(si))
        for (const auto& m : m_sim.monsters())
        {
            if (m.sector == si && m.targetVehicle >= 0)
            {
                const Vehicle& v = m_sim.vehicle(m.targetVehicle);
                if (util::dist(v.pos, m.pos) <= monsterSpec(m.type).range * 1.2f)
                    dashedLine(t, toScreen(worldPos(m)), toScreen(worldPos(v)), 1.f, {255, 120, 60, 110}, 3.f, 0.f);
            }
            else if (m.sector == si && m.target >= 0)
            {
                const Warrior& w = m_sim.warriors()[m.target];
                if (util::dist(w.pos, m.pos) <= monsterSpec(m.type).range * 1.2f)
                    dashedLine(t, toScreen(worldPos(m)), toScreen(worldPos(w)), 1.f, {255, 60, 60, 90}, 3.f, 0.f);
            }
        }
}

void App::drawBubbles(sf::RenderTarget& t, int si)
{
    std::vector<sf::FloatRect> placed; // bulles déjà posées : on empile pour éviter les chevauchements
    for (const auto& w : m_sim.warriors())
    {
        if (w.bubbleTime <= 0.f || w.state != WState::Lyoko || w.sector != si)
            continue;
        const float a = std::min(1.f, w.bubbleTime / 0.5f);
        std::string s = w.bubble;
        if (s.size() > 46)
        {
            const std::size_t cut = s.rfind(' ', 44);
            s = s.substr(0, cut == std::string::npos ? 44 : cut) + "…";
        }
        sf::Text tx = text(s, 12, alpha(theme::White, a), {}, false);
        const auto b = tx.getLocalBounds();
        sf::Vector2f p = toScreen(worldPos(w)) + sf::Vector2f{14.f, -40.f};
        p.x = std::clamp(p.x, m_mapRect.position.x + 4.f, m_mapRect.position.x + m_mapRect.size.x - b.size.x - 12.f);
        p.y = std::max(p.y, m_mapRect.position.y + 14.f);
        for (bool moved = true; moved;)
        {
            moved = false;
            const sf::FloatRect r(p + b.position - sf::Vector2f{6.f, 5.f}, b.size + sf::Vector2f{12.f, 10.f});
            for (const auto& o : placed)
                if (r.findIntersection(o))
                {
                    p.y = o.position.y - r.size.y - 4.f - b.position.y + 5.f;
                    moved = true;
                }
        }
        placed.emplace_back(p + b.position - sf::Vector2f{6.f, 5.f}, b.size + sf::Vector2f{12.f, 10.f});
        sf::RectangleShape box(b.size + sf::Vector2f{12.f, 10.f});
        box.setPosition(p - sf::Vector2f{6.f, 5.f} + b.position);
        box.setFillColor({4, 14, 30, static_cast<std::uint8_t>(220 * a)});
        box.setOutlineThickness(1.5f);
        box.setOutlineColor(gfx::toSf(w.color, static_cast<std::uint8_t>(255 * a)));
        t.draw(box);
        thickLine(t, toScreen(worldPos(w)) + sf::Vector2f{6.f, -8.f}, p + sf::Vector2f{4.f, b.size.y + 6.f}, 1.5f,
                  gfx::toSf(w.color, static_cast<std::uint8_t>(255 * a)));
        tx.setPosition(p);
        t.draw(tx);
    }
}

void App::drawWarriors(sf::RenderTarget& t)
{
    const sf::FloatRect panel({1230.f, 50.f}, {360.f, 592.f});
    drawPanel(t, panel, "LYOKOGUERRIERS", theme::Cyan);
    const float x = panel.position.x + 10.f;
    float y = panel.position.y + 32.f;

    for (std::size_t i = 0; i < m_sim.warriors().size(); ++i)
    {
        const Warrior& w = m_sim.warriors()[i];
        const sf::Color col = gfx::toSf(w.color);
        const bool sel = isSelected(static_cast<int>(i));
        const sf::FloatRect card({x, y}, {340.f, 104.f});
        m_cardRects[i] = card;
        sf::RectangleShape bg(card.size);
        bg.setPosition(card.position);
        bg.setFillColor(alpha(col, w.state == WState::Lyoko ? 0.10f : 0.04f));
        bg.setOutlineThickness(sel ? 2.f : 1.f);
        bg.setOutlineColor(sel ? theme::White : alpha(col, 0.35f));
        t.draw(bg);
        sf::RectangleShape stripe({4.f, card.size.y});
        stripe.setPosition(card.position);
        stripe.setFillColor(col);
        t.draw(stripe);

        t.draw(text(w.name, 18, col, {x + 12.f, y + 4.f}, true));
        t.draw(text("Ctrl+" + std::to_string(i + 1), 10, theme::Dim, {x + 290.f, y + 4.f}));
        sf::Color sc = theme::Dim;
        std::string state = wstateName(w.state);
        if (w.state == WState::Lyoko)
        {
            sc = theme::Green;
            state += std::string(" · ") + territoryName(static_cast<Territory>(w.sector));
            if (w.inTower)
                state += " · TOUR";
        }
        else if (w.state != WState::Terre)
            sc = theme::Orange;
        t.draw(text(state, 13, sc, {x + 110.f, y + 8.f}));

        if (w.state == WState::Lyoko)
        {
            // Ordre en cours et capacité.
            t.draw(text("» " + orderLabel(w), 12, theme::White, {x + 12.f, y + 30.f}));
            const bool ready = w.abilityCd <= 0.f;
            const std::string ab = std::string(abilityName(w.ability)) +
                                   (w.abilityTime > 0.f ? " (actif)" : ready ? " : prêt" : "");
            t.draw(text(ab, 11, ready || w.abilityTime > 0.f ? theme::Cyan : theme::Dim, {x + 12.f, y + 47.f}));
            drawBar(t, {{x + 190.f, y + 50.f}, {138.f, 6.f}}, 1.f - w.abilityCd / w.abilityCooldownMax,
                    ready ? theme::Cyan : alpha(theme::Cyan, 0.5f));
        }
        else
        {
            // Signature de virtualisation : onde procédurale propre à chaque profil.
            const std::uint32_t h = util::hash(w.name);
            sf::VertexArray wave(sf::PrimitiveType::LineStrip);
            const bool active = w.state != WState::Terre;
            for (int k = 0; k <= 160; ++k)
            {
                const float fx = k / 160.f;
                const float f1 = 3.f + (h % 5), f2 = 7.f + ((h >> 4) % 7), ph = (h >> 8) % 100 / 10.f;
                float v = std::sin(fx * f1 * Pi + ph + (active ? m_realTime * 3.f : 0.f)) * 0.6f +
                          std::sin(fx * f2 * Pi - (active ? m_realTime * 5.f : 0.f)) * 0.4f;
                v *= active ? 1.f : 0.25f;
                wave.append({{x + 12.f + fx * 316.f, y + 42.f + v * 8.f}, alpha(col, active ? 0.9f : 0.4f)});
            }
            t.draw(wave);
        }

        float ratio = w.lp / 100.f;
        sf::Color bc = mix(theme::Red, theme::Green, ratio);
        std::string label = "PV " + std::to_string(static_cast<int>(w.lp));
        if (w.state == WState::Transfert || w.state == WState::Virtualisation || w.state == WState::Devirtualisation)
        {
            const float total = w.state == WState::Transfert      ? Simulation::TransferTime
                                : w.state == WState::Virtualisation ? Simulation::VirtualizationTime
                                                                    : Simulation::DevirtualizationTime;
            ratio = w.timer / total;
            bc = theme::Cyan;
            label = std::string(wstateName(w.state)) + "...";
        }
        else if (w.state == WState::Scanner)
            label = "Scanner " + std::to_string(w.scanner + 1) + " - prêt";
        t.draw(text(label, 12, theme::Dim, {x + 12.f, y + 62.f}));
        // Véhicule : celui qu'il occupe, sinon le sien s'il est virtualisé.
        {
            int vi = w.vehicle;
            bool aboard = vi >= 0;
            if (!aboard)
                for (int v = 0; v < VehicleCount; ++v)
                    if (m_sim.vehicle(v).spec().owner == static_cast<int>(i) && m_sim.vehicle(v).present())
                        vi = v;
            if (vi >= 0 && w.state == WState::Lyoko)
            {
                const Vehicle& veh = m_sim.vehicle(vi);
                const int pct = static_cast<int>(std::ceil(veh.hp / veh.spec().maxHp * 100.f));
                std::string vs = std::string(veh.spec().name) + " " + std::to_string(pct) + " %";
                if (aboard)
                    vs = (m_sim.isPilot(static_cast<int>(i)) ? "► pilote " : "► à bord ") + vs;
                const sf::Color vc = veh.hp <= veh.spec().maxHp * Simulation::VehicleLowHp ? theme::Orange
                                     : aboard                                             ? theme::Cyan
                                                                                          : theme::Dim;
                t.draw(text(vs, 12, vc, {x + 150.f, y + 62.f}, aboard));
            }
            else if (w.falling)
                t.draw(text("EN CHUTE !", 12, theme::Red, {x + 150.f, y + 62.f}, true));
        }
        drawBar(t, {{x + 12.f, y + 80.f}, {316.f, 14.f}}, ratio, bc,
                w.state == WState::Lyoko || w.state == WState::Terre ? 10 : 0);
        y += 112.f;
    }

    // Les trois scanners.
    t.draw(text("SCANNERS", 13, theme::Cyan, {x, y + 2.f}, true));
    y += 22.f;
    for (int s = 0; s < 3; ++s)
    {
        const float sx = x + 10.f + s * 112.f;
        const int occ = m_sim.scanners()[s];
        const sf::Color c = occ >= 0 ? gfx::toSf(m_sim.warriors()[occ].color) : theme::Dim;
        sf::RectangleShape tube({90.f, 56.f});
        tube.setPosition({sx, y});
        tube.setFillColor(alpha(c, occ >= 0 ? 0.15f + 0.1f * std::sin(m_realTime * 8.f) : 0.05f));
        tube.setOutlineThickness(1.5f);
        tube.setOutlineColor(alpha(c, 0.8f));
        t.draw(tube);
        if (occ >= 0)
            for (int k = 0; k < 3; ++k)
            {
                const float f = std::fmod(m_realTime * 1.5f + k / 3.f, 1.f);
                sf::RectangleShape ringLine({90.f, 2.f});
                ringLine.setPosition({sx, y + 56.f - f * 56.f});
                ringLine.setFillColor(alpha(c, 1.f - f));
                t.draw(ringLine);
            }
        t.draw(text("S" + std::to_string(s + 1), 12, theme::Dim, {sx + 4.f, y + 2.f}));
        t.draw(text(occ >= 0 ? m_sim.warriors()[occ].name : "libre", 13, occ >= 0 ? c : theme::Dim, {sx + 8.f, y + 32.f},
                    occ >= 0));
    }
}

void App::drawOverlay(sf::RenderTarget& t)
{
    // Lignes de balayage façon écran cathodique.
    sf::VertexArray lines(sf::PrimitiveType::Lines);
    for (float y = 0.f; y < LogicalH; y += 3.f)
    {
        lines.append({{0.f, y}, {0, 0, 0, 40}});
        lines.append({{LogicalW, y}, {0, 0, 0, 40}});
    }
    t.draw(lines);
    const float band = std::fmod(m_realTime * 120.f, LogicalH + 200.f) - 100.f;
    sf::RectangleShape glow({LogicalW, 60.f});
    glow.setPosition({0.f, band});
    glow.setFillColor({120, 200, 255, 8});
    t.draw(glow);

    if (m_sim.attack().active)
    {
        const float a = 0.25f + 0.25f * std::sin(m_realTime * 4.f);
        sf::RectangleShape frame({LogicalW - 6.f, LogicalH - 6.f});
        frame.setPosition({3.f, 3.f});
        frame.setFillColor(sf::Color::Transparent);
        frame.setOutlineThickness(3.f);
        frame.setOutlineColor(alpha(theme::Red, a));
        t.draw(frame);
    }

    if (m_sim.flashGreen() > 0.f)
    {
        sf::RectangleShape f({LogicalW, LogicalH});
        f.setFillColor(alpha(theme::Green, m_sim.flashGreen() * 0.25f));
        t.draw(f);
    }
    if (m_sim.flashWhite() > 0.f)
    {
        const float k = m_sim.flashWhite();
        const float r = (1.f - k) * 1100.f + 40.f;
        sf::RectangleShape f({LogicalW, LogicalH});
        f.setFillColor(alpha(sf::Color::White, k * 0.85f));
        t.draw(f);
        ring(t, {LogicalW / 2.f, LogicalH / 2.f}, r, 30.f * k, alpha(sf::Color::White, k));
        if (k > 0.3f)
        {
            sf::Text rv = text("RETOUR VERS LE PASSÉ", 46, alpha({20, 60, 120}, k), {}, true);
            const auto b = rv.getLocalBounds();
            rv.setOrigin(b.position + b.size / 2.f);
            rv.setPosition({LogicalW / 2.f, LogicalH / 2.f});
            t.draw(rv);
        }
    }
}
