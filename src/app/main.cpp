#include "App.hpp"

#include <cstring>
#include <exception>
#include <iostream>
#include <string>

namespace
{
void usage()
{
    std::cout << "Usage : sc-cl [--seed N] [--screenshot fichier.png --duration S --script \"t:cmd;t:cmd\"]\n"
                 "  --seed N          graine de génération (territoires et XANA)\n"
                 "  --screenshot F    simule hors écran puis enregistre une capture\n"
                 "  --duration S      durée simulée avant la capture (défaut 5 s)\n"
                 "  --script S        commandes horodatées, ex. \"1:xana montagne;2:superscan\"\n"
                 "  --diag            mode diagnostic : décisions de XANA et rôles des monstres affichés\n";
}
} // namespace

int main(int argc, char** argv)
{
    Options opt;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> std::string
        {
            if (i + 1 >= argc)
                throw std::runtime_error("Argument manquant après " + a);
            return argv[++i];
        };
        try
        {
            if (a == "--seed")
            {
                opt.seed = static_cast<std::uint32_t>(std::stoul(next()));
                opt.seeded = true;
            }
            else if (a == "--diag")
                opt.diag = true;
            else if (a == "--screenshot")
                opt.screenshot = next();
            else if (a == "--duration")
                opt.duration = std::stof(next());
            else if (a == "--script")
            {
                const std::string s = next();
                std::size_t start = 0;
                while (start < s.size())
                {
                    std::size_t end = s.find(';', start);
                    if (end == std::string::npos)
                        end = s.size();
                    const std::string item = s.substr(start, end - start);
                    const auto colon = item.find(':');
                    if (colon != std::string::npos)
                        opt.script.emplace_back(std::stof(item.substr(0, colon)), item.substr(colon + 1));
                    start = end + 1;
                }
            }
            else if (a == "--help" || a == "-h")
            {
                usage();
                return 0;
            }
            else
            {
                std::cerr << "Option inconnue : " << a << '\n';
                usage();
                return 2;
            }
        }
        catch (const std::exception& e)
        {
            std::cerr << "Argument invalide (" << a << ") : " << e.what() << '\n';
            return 2;
        }
    }

    try
    {
        App app(opt);
        return opt.screenshot.empty() ? app.run() : app.screenshot();
    }
    catch (const std::exception& e)
    {
        std::cerr << "Erreur : " << e.what() << '\n';
        return 1;
    }
}
