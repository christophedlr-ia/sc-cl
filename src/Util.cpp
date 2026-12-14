#include "Util.hpp"

#include <sstream>
#include <utility>

namespace util
{
std::mt19937& rng()
{
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

void seed(std::uint32_t s)
{
    rng().seed(s);
}

float randf(float a, float b)
{
    return std::uniform_real_distribution<float>(a, b)(rng());
}

int randi(int a, int b)
{
    return std::uniform_int_distribution<int>(a, b)(rng());
}

bool chance(float p)
{
    return randf(0.f, 1.f) < p;
}

std::string toUtf8(const sf::String& s)
{
    const auto bytes = s.toUtf8();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::string fold(const std::string& in)
{
    static const std::pair<const char*, char> table[] = {
        {"é", 'e'}, {"è", 'e'}, {"ê", 'e'}, {"ë", 'e'}, {"É", 'e'}, {"È", 'e'}, {"Ê", 'e'},
        {"à", 'a'}, {"â", 'a'}, {"ä", 'a'}, {"À", 'a'}, {"Â", 'a'}, {"î", 'i'}, {"ï", 'i'},
        {"Î", 'i'}, {"ô", 'o'}, {"ö", 'o'}, {"Ô", 'o'}, {"ù", 'u'}, {"û", 'u'}, {"ü", 'u'},
        {"Û", 'u'}, {"ç", 'c'}, {"Ç", 'c'}, {"œ", 'o'}};

    std::string out;
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size();)
    {
        const auto c = static_cast<unsigned char>(in[i]);
        if (c < 0x80)
        {
            out += static_cast<char>(std::tolower(c));
            ++i;
            continue;
        }
        bool matched = false;
        for (const auto& [seq, repl] : table)
        {
            const std::string_view sv{seq};
            if (in.compare(i, sv.size(), sv) == 0)
            {
                out += repl;
                i += sv.size();
                matched = true;
                break;
            }
        }
        if (!matched)
        {
            // Caractère non géré : on saute la séquence UTF-8 complète.
            std::size_t len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
            i += len;
        }
    }
    return out;
}

std::vector<std::string> split(const std::string& s)
{
    std::istringstream iss(s);
    std::vector<std::string> out;
    for (std::string w; iss >> w;)
        out.push_back(w);
    return out;
}

std::uint32_t hash(const std::string& s)
{
    std::uint32_t h = 2166136261u;
    for (unsigned char c : s)
    {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}
} // namespace util
