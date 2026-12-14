#include "App.hpp"

#include "Noise.hpp"
#include "Theme.hpp"
#include "Util.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>

namespace
{
constexpr float Pi = std::numbers::pi_v<float>;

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

std::string clock(float seconds)
{
    const int s = static_cast<int>(seconds);
    std::ostringstream os;
    os << std::setfill('0') << std::setw(2) << s / 3600 << ':' << std::setw(2) << (s / 60) % 60 << ':' << std::setw(2)
       << s % 60;
    return os.str();
}

int parseSector(const std::string& w)
{
    if (w == "foret" || w == "f" || w == "1")
        return 0;
    if (w == "montagne" || w == "m" || w == "2")
        return 1;
    if (w == "desert" || w == "d" || w == "3")
        return 2;
    if (w == "banquise" || w == "glace" || w == "b" || w == "4")
        return 3;
    return -1;
}

// Polygone régulier (glyphes des monstres, tours).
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
    const float len = util::length(d);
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
} // namespace

namespace
{
// Initialise le RNG global AVANT la construction de la simulation (qui le consomme déjà).
std::uint32_t seedRng(const Options& opt)
{
    const std::uint32_t seed = opt.seeded ? opt.seed : std::random_device{}();
    util::seed(seed);
    return seed;
}
} // namespace

App::App(const Options& opt) : m_opt(opt), m_sim(seedRng(opt))
{

    const auto regular = findFont(false);
    const auto bold = findFont(true);
    if (!regular || !m_font.openFromFile(*regular))
        throw std::runtime_error("Aucune police à chasse fixe trouvée (définissez SC_CL_FONT).");
    if (!bold || !m_fontBold.openFromFile(*bold))
        (void)m_fontBold.openFromFile(*regular);

    m_sim.setLogger([this](LogKind k, const std::string& s) { print(k, s); });
    buildStaticTextures();

    print(LogKind::Ok, "SuperCalculateur en ligne. Interface de contrôle initialisée.");
    print(LogKind::Dim, "Territoires générés : Forêt, Montagne, Désert, Banquise.");
    print(LogKind::Info, "Tapez « aide » pour la liste des commandes.");
}

void App::buildStaticTextures()
{
    for (int i = 0; i < TerritoryCount; ++i)
    {
        if (!m_sectorTex[i].loadFromImage(m_sim.sector(i).image()))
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
            sf::Color c = util::mix({2, 6, 14}, {10, 30, 60}, cloud * vig);
            bg.setPixel({x, y}, c);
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
                bg.setPixel({unsigned(x), unsigned(y)}, util::mix(old, {40, 110, 170}, 0.35f));
                x += (d == 0) - (d == 1);
                y += (d == 2) - (d == 3);
            }
            d = (d < 2) ? 2 + (g() & 1) : (g() & 1);
        }
        // Pastille au bout de la piste.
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
        m_selected = m_sim.attack().sector; // bascule automatique sur le territoire attaqué
    m_wasLocated = located;
}

void App::handleEvent(const sf::Event& e, sf::RenderWindow& window)
{
    if (const auto* t = e.getIf<sf::Event::TextEntered>())
    {
        m_console.textEntered(t->unicode);
    }
    else if (const auto* k = e.getIf<sf::Event::KeyPressed>())
    {
        using K = sf::Keyboard::Key;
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
            case K::F1: m_selected = 0; break;
            case K::F2: m_selected = 1; break;
            case K::F3: m_selected = 2; break;
            case K::F4: m_selected = 3; break;
            default: break;
        }
    }
    else if (const auto* w = e.getIf<sf::Event::MouseWheelScrolled>())
    {
        m_console.scroll(w->delta > 0 ? 3 : -3);
    }
    else if (const auto* b = e.getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f p = window.mapPixelToCoords(b->position);
        for (int i = 0; i < TerritoryCount; ++i)
            if (m_thumbRects[i].contains(p))
                m_selected = i;
    }
}

// ---------------------------------------------------------------------------
// Commandes
// ---------------------------------------------------------------------------

std::vector<std::string> App::completionWords() const
{
    return {"aide",     "statut",       "superscan", "scan",       "transfert", "virtualisation", "virtualiser",
            "devirtualiser", "code",     "lyoko",     "rvlp",       "tours",     "monstres",       "secteur",
            "foret",    "montagne",     "desert",    "banquise",   "aelita",    "ulrich",         "yumi",
            "odd",      "tous",         "effacer",   "pause",      "vitesse",   "xana",           "quitter"};
}

std::vector<int> App::parseWarriors(const std::vector<std::string>& args, std::size_t from, int* sectorOut)
{
    std::vector<int> out;
    for (std::size_t i = from; i < args.size(); ++i)
    {
        const std::string& a = args[i];
        if (a == "tous" || a == "all")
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

void App::execute(const std::string& line)
{
    std::vector<std::string> args;
    for (const auto& w : util::split(line))
    {
        std::string f = util::fold(w);
        std::erase_if(f, [](char c) { return c == ',' || c == '!' || c == '.'; });
        if (!f.empty())
            args.push_back(f);
    }
    if (args.empty())
        return;
    print(LogKind::User, "SC> " + line);
    const std::string& cmd = args[0];

    auto targetSector = [this](int explicitSector)
    {
        if (explicitSector >= 0)
            return explicitSector;
        if (const int s = m_sim.defaultSector(); s >= 0)
            return s;
        return m_selected;
    };

    if (cmd == "aide" || cmd == "help" || cmd == "?")
        printHelp();
    else if (cmd == "statut" || cmd == "status" || cmd == "lp")
        printStatus();
    else if (cmd == "effacer" || cmd == "clear" || cmd == "cls")
        m_console.clear();
    else if (cmd == "quitter" || cmd == "exit" || cmd == "quit")
        m_quit = true;
    else if (cmd == "superscan" || cmd == "scan")
        m_sim.startScan();
    else if (cmd == "secteur" || cmd == "voir" || cmd == "territoire")
    {
        const int s = args.size() > 1 ? parseSector(args[1]) : -1;
        if (s < 0)
            print(LogKind::Warn, "Usage : secteur <foret|montagne|desert|banquise>");
        else
        {
            m_selected = s;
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
        int sector = -1;
        if (args.size() > 1)
            sector = parseSector(args[1]);
        m_sim.virtualizeReady(targetSector(sector));
    }
    else if (cmd == "virtualiser" || cmd == "virt" || cmd == "go")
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
        const int s = args.size() > 1 ? parseSector(args[1]) : m_selected;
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
        if (!sectorVisible(m_selected) || m_sim.monsters().empty())
        {
            print(LogKind::Dim, "Aucun monstre détecté sur le territoire affiché.");
            return;
        }
        int n = 0;
        for (const auto& m : m_sim.monsters())
            if (m.sector == m_selected)
            {
                ++n;
                print(LogKind::Xana, "  " + std::string(monsterSpec(m.type).name) + " — " +
                                         std::to_string(static_cast<int>(std::ceil(m.hp))) + " PV");
            }
        print(LogKind::Info, std::to_string(n) + " monstre(s) sur le territoire.");
    }
    else if (cmd == "pause")
    {
        m_paused = !m_paused;
        print(LogKind::Info, m_paused ? "Simulation en pause." : "Simulation relancée.");
    }
    else if (cmd == "vitesse")
    {
        const int v = args.size() > 1 ? std::atoi(args[1].c_str()) : 0;
        if (v < 1 || v > 4)
            print(LogKind::Warn, "Usage : vitesse <1-4>");
        else
        {
            m_speed = static_cast<float>(v);
            print(LogKind::Info, "Vitesse de simulation : x" + std::to_string(v) + ".");
        }
    }
    else if (cmd == "xana")
    {
        const int s = args.size() > 1 ? parseSector(args[1]) : util::randi(0, 3);
        if (s < 0)
            print(LogKind::Warn, "Usage : xana [territoire]  (déclenche une attaque, mode test)");
        else
            m_sim.forceAttack(s);
    }
    else
        print(LogKind::Warn, "Commande inconnue : « " + args[0] + " ». Tapez « aide ».");
}

void App::printHelp()
{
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
        "  tours [territoire] | monstres   état des tours / monstres détectés",
        "  statut                          points de vie et état de l'équipe",
        "  pause | vitesse <1-4> | effacer | quitter",
        "  xana [territoire]               (test) force une attaque de XANA",
        "Territoires : foret, montagne, desert, banquise. Noms : aelita, ulrich, yumi, odd.",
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
            s += std::string(" (") + territoryName(static_cast<Territory>(w.sector)) + ") — " +
                 std::to_string(static_cast<int>(w.lp)) + " PV" + (w.inTower ? " — dans la tour" : "");
        print(w.state == WState::Lyoko ? LogKind::Ok : LogKind::Info, s);
    }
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

// ---------------------------------------------------------------------------
// Rendu
// ---------------------------------------------------------------------------

sf::Text App::text(const std::string& s, unsigned size, sf::Color c, sf::Vector2f pos, bool bold) const
{
    sf::Text t(bold ? m_fontBold : m_font, util::u8(s), size);
    t.setFillColor(c);
    t.setPosition(pos);
    return t;
}

bool App::sectorVisible(int s) const
{
    // Les monstres n'apparaissent à l'écran qu'une fois la tour localisée,
    // ou si un Lyokoguerrier se trouve sur place.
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
    s.setOutlineColor(util::alpha(edge, 0.7f));
    t.draw(s);

    // Liseré d'en-tête + titre.
    sf::RectangleShape band({w - c - 8.f, 22.f});
    band.setPosition({x + c, y + 3.f});
    band.setFillColor(util::alpha(edge, 0.12f));
    t.draw(band);
    sf::Text title_ = text(title, 13, edge, {x + c + 6.f, y + 6.f}, true);
    title_.setLetterSpacing(1.6f);
    t.draw(title_);
    // Petites graduations décoratives.
    for (int i = 0; i < 5; ++i)
    {
        sf::RectangleShape tick({6.f, 3.f});
        tick.setPosition({x + w - 16.f - i * 9.f, y + 12.f});
        tick.setFillColor(util::alpha(edge, 0.25f + 0.15f * i));
        t.draw(tick);
    }
}

void App::drawBar(sf::RenderTarget& t, sf::FloatRect r, float ratio, sf::Color c, int segments) const
{
    ratio = std::clamp(ratio, 0.f, 1.f);
    sf::RectangleShape back(r.size);
    back.setPosition(r.position);
    back.setFillColor(util::alpha(c, 0.12f));
    back.setOutlineThickness(1.f);
    back.setOutlineColor(util::alpha(c, 0.4f));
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

    const sf::FloatRect consoleRect({10.f, 652.f}, {1580.f, 238.f});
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
    line.setFillColor(util::alpha(theme::Cyan, 0.6f));
    t.draw(line);

    sf::Text title = text("SUPERCALCULATEUR  //  INTERFACE DE CONTRÔLE DE LYOKO", 18, theme::Cyan, {16.f, 9.f}, true);
    title.setLetterSpacing(1.5f);
    t.draw(title);

    t.draw(text("T+ " + clock(m_sim.time()), 18, theme::White, {760.f, 9.f}, true));
    std::string speed = m_paused ? "PAUSE" : "VITESSE x" + std::to_string(static_cast<int>(m_speed));
    t.draw(text(speed, 14, m_paused ? theme::Orange : theme::Dim, {930.f, 12.f}));

    const Attack& a = m_sim.attack();
    if (a.active && std::fmod(m_realTime, 1.f) < 0.65f)
    {
        sf::Text alert = text("ALERTE : TOUR ACTIVÉE", 18, theme::Red, {1300.f, 9.f}, true);
        t.draw(alert);
    }
    else if (!a.active)
        t.draw(text("LYOKO : STABLE", 16, theme::Green, {1400.f, 11.f}, true));
}

void App::drawOverview(sf::RenderTarget& t)
{
    const sf::FloatRect panel({10.f, 50.f}, {320.f, 384.f});
    drawPanel(t, panel, "VUE GÉNÉRALE DE LYOKO", theme::Cyan);

    const sf::Vector2f core{170.f, 250.f};
    const sf::Vector2f thumb{130.f, 81.f};
    const sf::Vector2f pos[4] = {{core.x - thumb.x / 2.f, 88.f},         // Forêt (haut)
                                 {20.f, core.y - thumb.y / 2.f},          // Montagne (gauche)
                                 {320.f - thumb.x, core.y - thumb.y / 2.f}, // Désert (droite)
                                 {core.x - thumb.x / 2.f, 328.f}};        // Banquise (bas)

    // Liaisons vers le noyau central.
    for (int i = 0; i < 4; ++i)
    {
        const sf::Vector2f c = pos[i] + thumb / 2.f;
        thickLine(t, core, c, 2.f, util::alpha(theme::Cyan, 0.25f));
        // Paquets de données qui circulent sur les liaisons.
        const float k = std::fmod(m_realTime * 0.6f + i * 0.25f, 1.f);
        disc(t, core + (c - core) * k, 2.5f, util::alpha(theme::Cyan, 0.8f));
    }
    const float pulse = 0.5f + 0.5f * std::sin(m_realTime * 2.f);
    for (int i = 3; i >= 1; --i)
        disc(t, core, 6.f + i * 5.f + pulse * 2.f, util::alpha(theme::Cyan, 0.06f * (4 - i)));
    disc(t, core, 8.f, util::mix(theme::Cyan, theme::White, pulse));
    ring(t, core, 16.f + pulse * 3.f, 1.f, util::alpha(theme::White, 0.5f));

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

        // Points des Lyokoguerriers présents.
        for (const auto& w : m_sim.warriors())
            if (w.state == WState::Lyoko && w.sector == i)
                disc(t, pos[i] + sf::Vector2f{w.pos.x / Sector::W * thumb.x, w.pos.y / Sector::H * thumb.y}, 2.5f,
                     w.color);

        // Balayage du superscan.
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
            tint.setFillColor(util::alpha(theme::Cyan, 0.18f));
            t.draw(tint);
        }

        sf::Color edge = util::alpha(territoryAccent(static_cast<Territory>(i)), 0.6f);
        float thick = 1.f;
        if (i == m_selected)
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

        const std::string label = std::string(territoryName(static_cast<Territory>(i)));
        sf::Text l = text(label, 12, territoryAccent(static_cast<Territory>(i)), {pos[i].x, pos[i].y + thumb.y + 2.f});
        t.draw(l);
        sf::Text f = text("F" + std::to_string(i + 1), 11, theme::Dim, {pos[i].x + thumb.x - 18.f, pos[i].y + thumb.y + 2.f});
        t.draw(f);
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

    t.draw(text("Monde réel", 12, theme::Dim, {x, y}));
    t.draw(text(std::to_string(static_cast<int>(a.active ? a.danger : 0.f)) + " %", 12, theme::Dim, {x + 260.f, y}));
    y += 16.f;
    const sf::Color dangerCol = util::mix(theme::Orange, theme::Red, a.danger / 100.f);
    drawBar(t, {{x, y}, {296.f, 14.f}}, a.active ? a.danger / 100.f : 0.f, dangerCol, 20);
    y += 20.f;
    if (a.active)
    {
        // Description de l'attaque, sur deux lignes max.
        std::string desc = a.realWorld;
        const std::size_t cut = desc.size() > 40 ? desc.rfind(' ', 40) : std::string::npos;
        t.draw(text(cut == std::string::npos ? desc : desc.substr(0, cut), 11, util::alpha(theme::White, 0.8f), {x, y}));
        if (cut != std::string::npos)
            t.draw(text(desc.substr(cut + 1), 11, util::alpha(theme::White, 0.8f), {x, y + 13.f}));
    }
    y += 32.f;

    const ScanState& sc = m_sim.scan();
    t.draw(text(sc.running ? "Superscan en cours..." : "Superscan : prêt", 12, sc.running ? theme::Cyan : theme::Dim, {x, y}));
    y += 16.f;
    for (int i = 0; i < 4; ++i)
    {
        const float f = std::clamp(sc.progress * 4.f - i, 0.f, 1.f);
        const sf::Color c = territoryAccent(static_cast<Territory>(i));
        drawBar(t, {{x + i * 75.f, y}, {70.f, 10.f}}, sc.running || sc.progress >= 1.f ? f : 0.f, c);
    }
    y += 20.f;
    t.draw(text("Attaques déjouées : " + std::to_string(m_sim.attacksFoiled()), 12, theme::Dim, {x, y}));
    t.draw(text("RVLP : " + std::to_string(m_sim.returnsToPast()), 12, theme::Dim, {x + 210.f, y}));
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
        case MonsterType::Krabe: body = polygon(4, r = 9.f); body.setScale({1.4f, 0.8f}); break;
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
    body.setFillColor(m.hitFlash > 0.f ? util::mix({40, 10, 15}, sf::Color::White, m.hitFlash) : sf::Color{40, 10, 15});
    body.setOutlineThickness(1.8f);
    body.setOutlineColor({255, 70, 70});
    t.draw(body);
    if (m.type == MonsterType::Megatank)
        ring(t, p, 5.f, 1.5f, {255, 150, 150});
    disc(t, p, 2.2f + 0.6f * std::sin(m.phase * 6.f), {255, 220, 220});

    const float ratio = m.hp / monsterSpec(m.type).hp;
    if (ratio < 1.f)
        drawBar(t, {{p.x - 10.f, p.y - r - 9.f}, {20.f, 3.f}}, ratio, theme::Red);
}

void App::drawMap(sf::RenderTarget& t)
{
    const int si = m_selected;
    const Sector& sector = m_sim.sector(si);
    const sf::Color accent = territoryAccent(static_cast<Territory>(si));
    const sf::FloatRect panel({340.f, 50.f}, {880.f, 592.f});
    drawPanel(t, panel, std::string("TERRITOIRE : ") + territoryName(static_cast<Territory>(si)), accent);

    const sf::Vector2f origin{348.f, 86.f};
    const sf::Vector2f size{float(Sector::W * Sector::CellPx), float(Sector::H * Sector::CellPx)};
    m_mapRect = {origin, size};
    const float cs = Sector::CellPx;
    auto toScreen = [&](sf::Vector2f cell) { return origin + cell * cs; };

    // Mer numérique animée.
    sf::RectangleShape sea(size);
    sea.setPosition(origin);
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
            waves.append({origin + sf::Vector2f{x0, y}, util::alpha({80, 170, 255}, a)});
            waves.append({origin + sf::Vector2f{x1, y}, util::alpha({80, 170, 255}, a)});
        }
    }
    t.draw(waves);

    sf::Sprite terrain(m_sectorTex[si]);
    terrain.setPosition(origin);
    t.draw(terrain);

    // Grille holographique.
    sf::VertexArray grid(sf::PrimitiveType::Lines);
    const sf::Color gc = util::alpha(theme::Cyan, 0.07f);
    for (int x = 0; x <= Sector::W; x += 4)
    {
        grid.append({origin + sf::Vector2f{x * cs, 0.f}, gc});
        grid.append({origin + sf::Vector2f{x * cs, size.y}, gc});
    }
    for (int y = 0; y <= Sector::H; y += 4)
    {
        grid.append({origin + sf::Vector2f{0.f, y * cs}, gc});
        grid.append({origin + sf::Vector2f{size.x, y * cs}, gc});
    }
    t.draw(grid);

    const Attack& a = m_sim.attack();

    // Point d'arrivée des virtualisations.
    const sf::Vector2f arrival = toScreen(util::center(sector.arrival()));
    ring(t, arrival, 7.f, 1.f, util::alpha(theme::White, 0.35f));
    for (const auto& w : m_sim.warriors())
        if (w.state == WState::Virtualisation && w.targetSector == si)
        {
            // Colonne de lumière qui se resserre pendant la virtualisation.
            const float k = std::fmod(m_realTime * 2.f, 1.f);
            ring(t, arrival, 30.f * (1.f - k) + 4.f, 2.f, util::alpha(w.color, k));
            disc(t, arrival, 6.f, util::alpha(w.color, 0.6f));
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
                ring(t, p, 10.f + f * 34.f, 2.f, util::alpha(c, 1.f - f));
            }
        disc(t, p, 14.f, util::alpha(c, 0.15f));
        auto base = polygon(8, 9.f, Pi / 8.f);
        base.setPosition(p);
        base.setFillColor({14, 22, 34});
        base.setOutlineThickness(2.f);
        base.setOutlineColor(c);
        t.draw(base);
        disc(t, p, 3.5f, c);
        t.draw(text(std::to_string(i + 1), 11, util::alpha(c, 0.9f), p + sf::Vector2f{10.f, -18.f}));
    }

    // Chemin prévu d'Aelita.
    for (const auto& w : m_sim.warriors())
        if (w.isAelita && w.state == WState::Lyoko && w.sector == si && !w.path.empty())
            for (std::size_t k = 0; k < w.path.size(); k += 2)
                disc(t, toScreen(util::center(w.path[k])), 1.5f, util::alpha(w.color, 0.6f));

    // Tirs et explosions.
    for (const auto& b : m_sim.beams())
        if (b.sector == si)
            thickLine(t, toScreen(b.from), toScreen(b.to), 2.5f, util::alpha(b.color, b.ttl / b.life));
    for (const auto& b : m_sim.bursts())
        if (b.sector == si)
        {
            const float k = 1.f - b.ttl / b.life;
            ring(t, toScreen(b.at), 4.f + k * 22.f, 2.f, util::alpha(b.color, 1.f - k));
        }

    // Monstres (visibles uniquement si le territoire est surveillé).
    if (sectorVisible(si))
        for (const auto& m : m_sim.monsters())
            if (m.sector == si)
                drawMonster(t, m, toScreen(m.pos));

    // Lyokoguerriers : marqueurs en losange avec initiale.
    for (const auto& w : m_sim.warriors())
    {
        if (w.state != WState::Lyoko || w.sector != si)
            continue;
        const sf::Vector2f p = toScreen(w.pos);
        disc(t, p, 13.f, util::alpha(w.color, 0.18f));
        auto mark = polygon(4, 9.f, -Pi / 2.f);
        mark.setPosition(p);
        mark.setFillColor(w.hitFlash > 0.f ? util::mix(w.color, sf::Color::White, w.hitFlash) : w.color);
        mark.setOutlineThickness(1.5f);
        mark.setOutlineColor(theme::White);
        t.draw(mark);
        sf::Text init = text(w.name.substr(0, 1), 11, {10, 10, 20}, {}, true);
        const auto b = init.getLocalBounds();
        init.setOrigin(b.position + b.size / 2.f);
        init.setPosition(p);
        t.draw(init);
        drawBar(t, {{p.x - 12.f, p.y - 17.f}, {24.f, 4.f}}, w.lp / 100.f,
                util::mix(theme::Red, theme::Green, w.lp / 100.f));
        if (w.inTower)
        {
            ring(t, p, 16.f + 2.f * std::sin(m_realTime * 5.f), 2.f, theme::Green);
            if (a.codeEntering)
            {
                const std::string code = "LYOKO";
                const std::size_t n = std::min<std::size_t>(code.size(), static_cast<std::size_t>(a.codeTimer / 0.5f) + 1);
                t.draw(text("CODE : " + code.substr(0, n), 16, theme::Green, p + sf::Vector2f{18.f, -10.f}, true));
            }
        }
    }

    // Balayage du superscan sur la carte.
    const ScanState& sc = m_sim.scan();
    if (sc.running && sc.currentSector() == si)
    {
        const float f = sc.progress * 4.f - si;
        sf::RectangleShape tint({f * size.x, size.y});
        tint.setPosition(origin);
        tint.setFillColor(util::alpha(theme::Cyan, 0.08f));
        t.draw(tint);
        thickLine(t, origin + sf::Vector2f{f * size.x, 0.f}, origin + sf::Vector2f{f * size.x, size.y}, 3.f, theme::White);
        t.draw(text("SUPERSCAN", 14, theme::White, origin + sf::Vector2f{f * size.x + 6.f, 6.f}, true));
    }

    // Légende.
    const float ly = origin.y + size.y + 6.f;
    const std::string legend =
        "Losange : Lyokoguerrier  Octogone : tour (blanche/rouge activée/verte libérée)  "
        "Rouge : monstres  Cercle : arrivée";
    t.draw(text(legend, 11, theme::Dim, {origin.x, ly - 2.f}));
}

void App::drawWarriors(sf::RenderTarget& t)
{
    const sf::FloatRect panel({1230.f, 50.f}, {360.f, 592.f});
    drawPanel(t, panel, "LYOKOGUERRIERS", theme::Cyan);
    const float x = panel.position.x + 10.f;
    float y = panel.position.y + 32.f;

    for (const auto& w : m_sim.warriors())
    {
        const sf::FloatRect card({x, y}, {340.f, 104.f});
        sf::RectangleShape bg(card.size);
        bg.setPosition(card.position);
        bg.setFillColor(util::alpha(w.color, w.state == WState::Lyoko ? 0.10f : 0.04f));
        bg.setOutlineThickness(1.f);
        bg.setOutlineColor(util::alpha(w.color, 0.35f));
        t.draw(bg);
        sf::RectangleShape stripe({4.f, card.size.y});
        stripe.setPosition(card.position);
        stripe.setFillColor(w.color);
        t.draw(stripe);

        t.draw(text(w.name, 18, w.color, {x + 12.f, y + 4.f}, true));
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
        t.draw(text(state, 13, sc, {x + 120.f, y + 8.f}));

        // Signature de virtualisation : onde procédurale propre à chaque profil.
        const std::uint32_t h = util::hash(w.name);
        sf::VertexArray wave(sf::PrimitiveType::LineStrip);
        const bool active = w.state != WState::Terre;
        for (int i = 0; i <= 160; ++i)
        {
            const float fx = i / 160.f;
            const float f1 = 3.f + (h % 5), f2 = 7.f + ((h >> 4) % 7), ph = (h >> 8) % 100 / 10.f;
            float v = std::sin(fx * f1 * Pi + ph + (active ? m_realTime * 3.f : 0.f)) * 0.6f +
                      std::sin(fx * f2 * Pi - (active ? m_realTime * 5.f : 0.f)) * 0.4f;
            v *= active ? 1.f : 0.25f;
            wave.append({{x + 12.f + fx * 316.f, y + 44.f + v * 9.f}, util::alpha(w.color, active ? 0.9f : 0.4f)});
        }
        t.draw(wave);

        // Points de vie ou progression de la procédure.
        float ratio = w.lp / 100.f;
        sf::Color bc = util::mix(theme::Red, theme::Green, ratio);
        std::string label = "PV " + std::to_string(static_cast<int>(w.lp));
        if (w.state == WState::Transfert || w.state == WState::Virtualisation || w.state == WState::Devirtualisation)
        {
            const float total = w.state == WState::Transfert ? 1.2f : w.state == WState::Virtualisation ? 1.6f : 1.1f;
            ratio = w.timer / total;
            bc = theme::Cyan;
            label = std::string(wstateName(w.state)) + "...";
        }
        else if (w.state == WState::Scanner)
            label = "Scanner " + std::to_string(w.scanner + 1) + " - prêt";
        t.draw(text(label, 12, theme::Dim, {x + 12.f, y + 62.f}));
        drawBar(t, {{x + 12.f, y + 80.f}, {316.f, 14.f}}, ratio, bc, w.state == WState::Lyoko || w.state == WState::Terre ? 10 : 0);
        y += 112.f;
    }

    // Les trois scanners.
    t.draw(text("SCANNERS", 13, theme::Cyan, {x, y + 2.f}, true));
    y += 22.f;
    for (int s = 0; s < 3; ++s)
    {
        const float sx = x + 10.f + s * 112.f;
        const int occ = m_sim.scanners()[s];
        const sf::Color c = occ >= 0 ? m_sim.warriors()[occ].color : theme::Dim;
        sf::RectangleShape tube({90.f, 56.f});
        tube.setPosition({sx, y});
        tube.setFillColor(util::alpha(c, occ >= 0 ? 0.15f + 0.1f * std::sin(m_realTime * 8.f) : 0.05f));
        tube.setOutlineThickness(1.5f);
        tube.setOutlineColor(util::alpha(c, 0.8f));
        t.draw(tube);
        // Anneaux lumineux qui défilent pendant le transfert.
        if (occ >= 0)
            for (int k = 0; k < 3; ++k)
            {
                const float f = std::fmod(m_realTime * 1.5f + k / 3.f, 1.f);
                sf::RectangleShape ringLine({90.f, 2.f});
                ringLine.setPosition({sx, y + 56.f - f * 56.f});
                ringLine.setFillColor(util::alpha(c, 1.f - f));
                t.draw(ringLine);
            }
        t.draw(text("S" + std::to_string(s + 1), 12, theme::Dim, {sx + 4.f, y + 2.f}));
        t.draw(text(occ >= 0 ? m_sim.warriors()[occ].name : "libre", 13, occ >= 0 ? c : theme::Dim,
                    {sx + 8.f, y + 32.f}, occ >= 0));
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

    // Cadre rouge clignotant pendant une attaque.
    if (m_sim.attack().active)
    {
        const float a = 0.25f + 0.25f * std::sin(m_realTime * 4.f);
        sf::RectangleShape frame({LogicalW - 6.f, LogicalH - 6.f});
        frame.setPosition({3.f, 3.f});
        frame.setFillColor(sf::Color::Transparent);
        frame.setOutlineThickness(3.f);
        frame.setOutlineColor(util::alpha(theme::Red, a));
        t.draw(frame);
    }

    // Flash vert (tour désactivée) et blanc (retour vers le passé).
    if (m_sim.flashGreen() > 0.f)
    {
        sf::RectangleShape f({LogicalW, LogicalH});
        f.setFillColor(util::alpha(theme::Green, m_sim.flashGreen() * 0.25f));
        t.draw(f);
    }
    if (m_sim.flashWhite() > 0.f)
    {
        const float k = m_sim.flashWhite();
        const float r = (1.f - k) * 1100.f + 40.f;
        sf::RectangleShape f({LogicalW, LogicalH});
        f.setFillColor(util::alpha(sf::Color::White, k * 0.85f));
        t.draw(f);
        ring(t, {LogicalW / 2.f, LogicalH / 2.f}, r, 30.f * k, util::alpha(sf::Color::White, k));
        if (k > 0.3f)
        {
            sf::Text rv = text("RETOUR VERS LE PASSÉ", 46, util::alpha({20, 60, 120}, k), {}, true);
            const auto b = rv.getLocalBounds();
            rv.setOrigin(b.position + b.size / 2.f);
            rv.setPosition({LogicalW / 2.f, LogicalH / 2.f});
            t.draw(rv);
        }
    }
}
