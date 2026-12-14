#include "Util.hpp"

#include <cctype>
#include <sstream>
#include <string_view>
#include <utility>

namespace util
{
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
std::string replace(std::string s, const std::string& key, const std::string& value)
{
    for (std::size_t pos = s.find(key); pos != std::string::npos; pos = s.find(key, pos + value.size()))
        s.replace(pos, key.size(), value);
    return s;
}
} // namespace util
