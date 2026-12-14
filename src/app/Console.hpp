#pragma once

#include "Simulation.hpp"

#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/System/String.hpp>

#include <deque>
#include <optional>
#include <string>
#include <vector>

// Terminal du pupitre : journal coloré, ligne de saisie, historique, complétion.
class Console
{
public:
    struct Line
    {
        LogKind kind;
        sf::String text;
        float stamp; // temps réel, pour l'effet d'apparition
        std::optional<sf::Color> color; // couleur imposée (répliques des personnages)
    };

    void print(LogKind kind, const std::string& utf8, float now);
    void print(sf::Color color, const std::string& utf8, float now);
    void clear() { m_lines.clear(); m_scroll = 0; }

    // Gestion clavier ; renvoie la commande validée (vide sinon).
    void textEntered(char32_t c);
    std::string keyEnter();
    void keyBackspace();
    void keyDelete();
    void keyLeft();
    void keyRight();
    void keyHome() { m_cursor = 0; }
    void keyEnd() { m_cursor = m_input.getSize(); }
    void historyUp();
    void historyDown();
    void scroll(int lines);
    void complete(const std::vector<std::string>& words);

    void draw(sf::RenderTarget& target, const sf::Font& font, sf::FloatRect area, float now) const;

private:
    std::vector<sf::String> wrap(const sf::String& text, const sf::Font& font, unsigned size, float width) const;

    std::deque<Line> m_lines;
    sf::String m_input;
    std::size_t m_cursor = 0;
    std::vector<sf::String> m_history;
    std::size_t m_historyPos = 0;
    int m_scroll = 0;
};

sf::Color logColor(LogKind k);
