#pragma once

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

    void handleEvent(const sf::Event& e, sf::RenderWindow& window);
    void execute(const std::string& line);
    void step(float dt);
    void print(LogKind k, const std::string& s) { m_console.print(k, s, m_sim.time()); }
    std::vector<int> parseWarriors(const std::vector<std::string>& args, std::size_t from, int* sectorOut);
    std::vector<std::string> completionWords() const;
    void printHelp();
    void printStatus();

    // Rendu
    void render(sf::RenderTarget& t);
    void buildStaticTextures();
    void drawPanel(sf::RenderTarget& t, sf::FloatRect r, const std::string& title, sf::Color edge) const;
    void drawHeader(sf::RenderTarget& t);
    void drawOverview(sf::RenderTarget& t);
    void drawThreat(sf::RenderTarget& t);
    void drawMap(sf::RenderTarget& t);
    void drawWarriors(sf::RenderTarget& t);
    void drawOverlay(sf::RenderTarget& t);
    void drawMonster(sf::RenderTarget& t, const Monster& m, sf::Vector2f p) const;
    void drawBar(sf::RenderTarget& t, sf::FloatRect r, float ratio, sf::Color c, int segments = 0) const;
    sf::Text text(const std::string& s, unsigned size, sf::Color c, sf::Vector2f pos, bool bold = false) const;
    bool sectorVisible(int s) const;

    Options m_opt;
    Simulation m_sim;
    Console m_console;
    sf::Font m_font;
    sf::Font m_fontBold;
    std::array<sf::Texture, TerritoryCount> m_sectorTex;
    sf::Texture m_background;
    std::array<sf::FloatRect, TerritoryCount> m_thumbRects{};
    sf::FloatRect m_mapRect{};

    int m_selected = 0;
    float m_speed = 1.f;
    bool m_paused = false;
    bool m_quit = false;
    bool m_wasLocated = false;
    float m_realTime = 0.f;
};
