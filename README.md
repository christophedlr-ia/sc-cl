# SC-CL — Pupitre du SuperCalculateur

Simulation (fan-made, non officielle) du pupitre de contrôle du SuperCalculateur inspiré de la série *Code Lyoko*,
écrite en C++20 avec **SFML 3.1**. Tous les graphismes sont générés procéduralement.

## Fonctionnalités
- Quatre territoires générés procéduralement (Forêt, Montagne, Désert, Banquise) avec leurs tours.
- Virtualisation / dévirtualisation des Lyokoguerriers via trois scanners (transfert → scanner → virtualisation).
- Attaques régulières de XANA sur un territoire aléatoire, avec conséquences dans le monde réel.
- Superscan pour localiser la tour activée.
- Monstres de XANA simulés (patrouille, poursuite, tirs) et combats automatiques.
- Aelita rejoint la tour et la désactive avec le **code Lyoko** ; retour vers le passé ensuite.

## Compilation
```sh
cmake -S . -B build
cmake --build build -j4
./build/sc-cl
```
SFML 3.1 est téléchargée automatiquement (FetchContent). Il faut les en-têtes X11/OpenGL/udev habituels.

## Commandes principales
| Commande | Effet |
|---|---|
| `superscan` | recherche la tour activée |
| `virtualiser tous [territoire]` | transfert + scanner + virtualisation |
| `transfert <noms>` puis `virtualisation [territoire]` | procédure pas à pas |
| `devirtualiser <noms\|tous>` | retour sur Terre |
| `code lyoko` | Aelita désactive la tour (elle doit être dedans) |
| `rvlp` | retour vers le passé |
| `secteur <territoire>` / F1–F4 / clic | change la carte affichée |
| `statut`, `tours`, `monstres`, `pause`, `vitesse <1-4>`, `aide` | divers |
