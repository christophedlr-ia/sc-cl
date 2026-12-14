# CLAUDE.md — SC-CL (pupitre du SuperCalculateur)

Simulation fan-made du pupitre du SuperCalculateur (inspiré de *Code Lyoko*), C++20 + **SFML 3.1**.
Tous les graphismes sont **procéduraux** (aucun asset) ; seule une police système à chasse fixe est chargée.
Les visuels restent originaux : Lyokoguerriers = marqueurs/fiches, monstres = glyphes géométriques
(pas de reproduction des dessins de la série).

## Compilation / exécution
- SFML 3.1.0 est récupérée par `FetchContent` (le système n'a que SFML 2.6 dans /usr/local) ;
  `SFML_USE_SYSTEM_DEPS=OFF` (pas de harfbuzz-dev système). Premier configure : quelques minutes.
- `cmake -S . -B build && cmake --build build -j4` → `build/sc-cl`
- Police : DejaVu Sans Mono par défaut, surcharge via `SC_CL_FONT` / `SC_CL_FONT_BOLD`.
- Test sans fenêtre (rendu hors écran, nécessite un DISPLAY pour le contexte GL) :
  `./build/sc-cl --seed 7 --screenshot out.png --duration 40 --script "1:xana desert;2:superscan;9:virtualiser tous;38:code lyoko"`
  → c'est la méthode de vérification visuelle à utiliser (lire le PNG ensuite).

## Architecture (src/)
- `Noise` : bruit de valeur, fBm, ridged.
- `Sector` : un territoire (grille 96×60, cases de 9 px) — forme générée par bruit + seuil par quantile,
  plus grande région connexe conservée, 6 tours, point d'arrivée, A* 8-voisins, peinture de la texture.
- `Simulation` : Lyokoguerriers (pipeline Terre→Attente→Transfert→Scanner→Virtualisation→Lyoko→Dévirtualisation,
  3 scanners + file), IA de combat, monstres, XANA (attaques aléatoires, danger monde réel, renforts),
  superscan, code Lyoko, retour vers le passé. Communique via un `Logger`.
- `Console` : terminal (historique ↑/↓, Tab, PageUp/PageDown, curseur).
- `App` : fenêtre 1600×900 logique (letterbox), commandes (`execute`, accents ignorés via `util::fold`), rendu.
- `Util` : RNG global (graine `--seed`), UTF-8 (`util::u8` obligatoire pour tout texte accentué), couleurs.

## Conventions
- Code et commentaires en français ; textes UTF-8 passés par `util::u8`.
- Les monstres ne s'affichent que si la tour est localisée ou qu'un guerrier est sur le territoire.

## Workflow Git (demandé par l'utilisateur)
- Travailler sur des branches, jamais directement sur `main` ; ouvrir une PR avec `gh`.
- La revue de code est faite par **Codex** sur les PR : attendre son commentaire, corriger si besoin, puis merger.
- `gh` n'est pas connecté par défaut : utiliser le jeton du credential store git
  (`GH_TOKEN=$(printf "protocol=https\nhost=github.com\n\n" | git credential fill | sed -n 's/^password=//p')`).
- Pushs autorisés sans demander.
