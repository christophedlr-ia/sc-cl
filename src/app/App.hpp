#pragma once

#include "Camera.hpp"
#include "Console.hpp"
#include "Simulation.hpp"

#include <SFML/Graphics.hpp>

#include <array>
#include <optional>
#include <string>
#include <vector>

struct Options
{
    std::uint32_t seed = 0;
    bool seeded = false;
    std::string screenshot;  // si non vide : rendu hors écran puis sortie
    float duration = 5.f;    // durée simulée avant la capture
    std::vector<std::pair<float, std::string>> script; // commandes horodatées
    bool diag = false;       // diagnostic de XANA (développement / tests), jamais par défaut
};

class App
{
public:
    explicit App(const Options& opt);
    int run();
    int screenshot();

private:
    static constexpr float LogicalW = 1600.f;
    static constexpr float LogicalH = 900.f;

    // --- Entrées ---
    void handleEvent(const sf::Event& e, sf::RenderWindow& window);
    void leftClick(sf::Vector2f p, bool additive);
    void rightClick(sf::Vector2f p, bool defend);
    std::optional<Vec2f> mapCell(sf::Vector2f p) const;

    // --- Commandes ---
    void execute(const std::string& line);
    bool executeOrder(const std::vector<int>& who, const std::vector<std::string>& args, std::size_t verb);
    void issue(const std::vector<int>& who, Order o);
    void step(float dt);
    void print(LogKind k, const std::string& s) { m_console.print(k, s, m_realTime); }
    std::vector<int> parseWarriors(const std::vector<std::string>& args, std::size_t from, int* sectorOut);
    int parseMonster(const std::string& s, int forWarrior) const;
    std::vector<std::string> completionWords() const;
    void printHelp(const std::string& topic);
    void printStatus();
    void printVehicle(int v);
    void printEnergy();
    void printXanaDiag();
    void executeEnergy(const std::vector<std::string>& args);
    void printResources();
    void executeResources(const std::vector<std::string>& args);
    bool executeVehicle(int v, const std::vector<std::string>& args, std::size_t from);
    int vehicleFor(int warrior) const;
    void select(const std::vector<int>& who, bool additive = false);
    bool isSelected(int w) const;

    // --- Rendu ---
    void render(sf::RenderTarget& t);
    void buildStaticTextures();
    void drawPanel(sf::RenderTarget& t, sf::FloatRect r, const std::string& title, sf::Color edge) const;
    void drawHeader(sf::RenderTarget& t);
    void drawOverview(sf::RenderTarget& t);
    void drawThreat(sf::RenderTarget& t);
    void drawMap(sf::RenderTarget& t);
    void drawOrders(sf::RenderTarget& t, int sector);
    void drawBubbles(sf::RenderTarget& t, int sector);
    void drawWarriors(sf::RenderTarget& t);
    void drawOverlay(sf::RenderTarget& t);
    void drawMonster(sf::RenderTarget& t, const Monster& m, sf::Vector2f p) const;
    void drawVehicle(sf::RenderTarget& t, const Vehicle& v, sf::Vector2f p) const;
    void drawVehicleInfo(sf::RenderTarget& t);
    void drawEnergy(sf::RenderTarget& t);
    void drawResources(sf::RenderTarget& t);
    // Décalage d'affichage d'un Lyokoguerrier à bord (pilote à gauche, passager à droite).
    sf::Vector2f riderOffset(int warrior) const;
    void drawBar(sf::RenderTarget& t, sf::FloatRect r, float ratio, sf::Color c, int segments = 0) const;
    sf::Text text(const std::string& s, unsigned size, sf::Color c, sf::Vector2f pos, bool bold = false) const;
    // Projection du monde 3D vers l'écran par la caméra de la carte (vue de dessus).
    sf::Vector2f toScreen(Vec3f world) const;
    sf::Vector2f toScreen(Vec2f cell) const { return toScreen(util::lift(cell, 0.f)); }
    bool sectorVisible(int s) const;
    std::string orderLabel(const Warrior& w) const;

    Options m_opt;
    Simulation m_sim;
    Console m_console;
    sf::Font m_font;
    sf::Font m_fontBold;
    std::array<sf::Texture, TerritoryCount> m_sectorTex;
    sf::Texture m_background;
    std::array<sf::FloatRect, TerritoryCount> m_thumbRects{};
    std::array<sf::FloatRect, 4> m_cardRects{};
    sf::FloatRect m_mapRect{};
    Camera m_mapCamera; // caméra de la carte : Plan aujourd'hui, libre/subjective demain
    std::optional<Vec2f> m_hover; // case survolée sur la carte

    int m_view = 0;               // territoire affiché
    std::vector<int> m_selection; // Lyokoguerriers sélectionnés
    int m_vehicleSel = -1;        // véhicule sélectionné (fiche d'état, ordres à son pilote)
    float m_speed = 1.f;
    bool m_paused = false;
    bool m_quit = false;
    bool m_wasLocated = false;
    bool m_diag = false; // diagnostic de XANA : stratégie, rôles, journal des décisions
    float m_realTime = 0.f;
};
