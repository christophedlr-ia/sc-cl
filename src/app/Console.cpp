#include "Console.hpp"

#include "Theme.hpp"
#include "Gfx.hpp"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Text.hpp>

#include <algorithm>
#include <cmath>

sf::Color logColor(LogKind k)
{
    switch (k)
    {
        case LogKind::Info: return theme::Cyan;
        case LogKind::Ok: return theme::Green;
        case LogKind::Warn: return theme::Orange;
        case LogKind::Alert: return theme::Red;
        case LogKind::User: return theme::White;
        case LogKind::Xana: return {255, 70, 120};
        case LogKind::Dim: return theme::Dim;
    }
    return theme::White;
}

void Console::print(sf::Color color, const std::string& utf8, float now)
{
    m_lines.push_back({LogKind::Info, gfx::u8(utf8), now, color});
    while (m_lines.size() > 400)
        m_lines.pop_front();
    m_scroll = 0;
}

void Console::print(LogKind kind, const std::string& utf8, float now)
{
    m_lines.push_back({kind, gfx::u8(utf8), now, std::nullopt});
    while (m_lines.size() > 400)
        m_lines.pop_front();
    m_scroll = 0;
}

void Console::textEntered(char32_t c)
{
    if (c < 32 || c == 127)
        return;
    if (m_input.getSize() >= 120)
        return;
    m_input.insert(m_cursor, sf::String(c));
    ++m_cursor;
}

std::string Console::keyEnter()
{
    const std::string cmd = gfx::toUtf8(m_input);
    if (!m_input.isEmpty() && (m_history.empty() || m_history.back() != m_input))
        m_history.push_back(m_input);
    m_historyPos = m_history.size();
    m_input.clear();
    m_cursor = 0;
    return cmd;
}

void Console::keyBackspace()
{
    if (m_cursor == 0)
        return;
    m_input.erase(m_cursor - 1);
    --m_cursor;
}

void Console::keyDelete()
{
    if (m_cursor < m_input.getSize())
        m_input.erase(m_cursor);
}

void Console::keyLeft()
{
    if (m_cursor > 0)
        --m_cursor;
}

void Console::keyRight()
{
    if (m_cursor < m_input.getSize())
        ++m_cursor;
}

void Console::historyUp()
{
    if (m_history.empty() || m_historyPos == 0)
        return;
    --m_historyPos;
    m_input = m_history[m_historyPos];
    m_cursor = m_input.getSize();
}

void Console::historyDown()
{
    if (m_historyPos >= m_history.size())
        return;
    ++m_historyPos;
    m_input = m_historyPos < m_history.size() ? m_history[m_historyPos] : sf::String();
    m_cursor = m_input.getSize();
}

void Console::scroll(int lines)
{
    m_scroll = std::clamp(m_scroll + lines, 0, std::max(0, static_cast<int>(m_lines.size()) - 1));
}

void Console::complete(const std::vector<std::string>& words)
{
    // Complète le mot en cours (le dernier) avec le premier candidat correspondant.
    const std::string in = gfx::toUtf8(m_input);
    const auto space = in.find_last_of(' ');
    const std::string prefix = space == std::string::npos ? in : in.substr(space + 1);
    const std::string head = space == std::string::npos ? "" : in.substr(0, space + 1);
    if (prefix.empty())
        return;
    const std::string key = util::fold(prefix);
    std::vector<std::string> matches;
    for (const auto& w : words)
        if (util::fold(w).rfind(key, 0) == 0)
            matches.push_back(w);
    if (matches.empty())
        return;
    // Plus long préfixe commun des candidats.
    std::string common = matches.front();
    for (const auto& m : matches)
    {
        std::size_t n = 0;
        while (n < common.size() && n < m.size() && common[n] == m[n])
            ++n;
        common.resize(n);
    }
    if (common.size() < prefix.size())
        return;
    m_input = gfx::u8(head + common + (matches.size() == 1 ? " " : ""));
    m_cursor = m_input.getSize();
}

std::vector<sf::String> Console::wrap(const sf::String& text, const sf::Font& font, unsigned size, float width) const
{
    // Police à chasse fixe : on découpe par nombre de caractères.
    const float adv = font.getGlyph(U'M', size, false).advance;
    const std::size_t cols = std::max<std::size_t>(10, static_cast<std::size_t>(width / adv));
    std::vector<sf::String> out;
    std::size_t start = 0;
    while (start < text.getSize())
    {
        std::size_t len = std::min(cols, text.getSize() - start);
        if (start + len < text.getSize())
        {
            // Coupe au dernier espace si possible.
            std::size_t cut = len;
            while (cut > 0 && text[start + cut] != U' ')
                --cut;
            if (cut > cols / 2)
                len = cut;
        }
        out.push_back(text.substring(start, len));
        start += len;
        while (start < text.getSize() && text[start] == U' ')
            ++start;
    }
    if (out.empty())
        out.emplace_back();
    return out;
}

void Console::draw(sf::RenderTarget& target, const sf::Font& font, sf::FloatRect area, float now) const
{
    constexpr unsigned Size = 15;
    const float lineH = 19.f;
    const float inputY = area.position.y + area.size.y - lineH - 4.f;

    // Ligne de saisie.
    sf::RectangleShape bar({area.size.x, lineH + 6.f});
    bar.setPosition({area.position.x, inputY - 3.f});
    bar.setFillColor(gfx::alpha(theme::Cyan, 0.08f));
    target.draw(bar);

    sf::Text prompt(font, gfx::u8("SC> "), Size);
    prompt.setFillColor(theme::Cyan);
    prompt.setPosition({area.position.x + 6.f, inputY});
    target.draw(prompt);

    const float promptW = prompt.getLocalBounds().size.x + 14.f;
    sf::Text input(font, m_input, Size);
    input.setFillColor(theme::White);
    input.setPosition({area.position.x + promptW, inputY});
    target.draw(input);

    // Curseur clignotant.
    if (std::fmod(now, 1.f) < 0.6f)
    {
        // Police à chasse fixe : position du curseur = nombre de caractères × avance.
        const sf::Vector2f p{input.getPosition().x + m_cursor * font.getGlyph(U'M', Size, false).advance, inputY};
        sf::RectangleShape cursor({9.f, 17.f});
        cursor.setPosition({p.x, inputY + 1.f});
        cursor.setFillColor(gfx::alpha(theme::Cyan, 0.75f));
        target.draw(cursor);
    }

    // Journal, du bas vers le haut.
    float y = inputY - lineH - 6.f;
    int skipped = 0;
    for (auto it = m_lines.rbegin(); it != m_lines.rend() && y >= area.position.y; ++it)
    {
        if (skipped < m_scroll)
        {
            ++skipped;
            continue;
        }
        const auto parts = wrap(it->text, font, Size, area.size.x - 20.f);
        for (auto p = parts.rbegin(); p != parts.rend() && y >= area.position.y; ++p)
        {
            sf::Text t(font, *p, Size);
            // Apparition progressive des nouvelles lignes.
            const float age = std::clamp((now - it->stamp) * 6.f, 0.f, 1.f);
            t.setFillColor(gfx::alpha(it->color.value_or(logColor(it->kind)), 0.35f + 0.65f * age));
            t.setPosition({area.position.x + 8.f, y});
            target.draw(t);
            y -= lineH;
        }
    }
    if (m_scroll > 0)
    {
        sf::Text s(font, gfx::u8("▲ défilement : " + std::to_string(m_scroll) + " (Fin pour revenir)"), 12);
        s.setFillColor(theme::Orange);
        s.setPosition({area.position.x + area.size.x - 300.f, area.position.y});
        target.draw(s);
    }
}
