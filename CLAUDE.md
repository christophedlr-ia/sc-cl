# CLAUDE.md — SC-CL (pupitre du SuperCalculateur)

Simulation fan-made du pupitre du SuperCalculateur (inspiré de *Code Lyoko*), C++20 + **SFML 3.1**.
Tous les graphismes sont **procéduraux** (aucun asset) ; seule une police système à chasse fixe est chargée.
Les visuels restent originaux : Lyokoguerriers = marqueurs/fiches, monstres = glyphes géométriques
(pas de reproduction des dessins de la série).

## Compilation / exécution
- SFML 3.1.0 est récupérée par `FetchContent` (le système n'a que SFML 2.6 dans /usr/local) ;
  `SFML_USE_SYSTEM_DEPS=OFF` (pas de harfbuzz-dev système). Premier configure : quelques minutes.
- `cmake -S . -B build && cmake --build build -j4` → `build/sc-cl` et `build/sc_tests`.
- Options CMake : `SC_CL_BUILD_APP` (SFML), `SC_CL_BUILD_TESTS` (doctest 2.5.2 via FetchContent).
- Tests unitaires : `./build/sc_tests` (ou `ctest --test-dir build`). Ils ne dépendent PAS de SFML.
- Police : DejaVu Sans Mono par défaut, surcharge via `SC_CL_FONT` / `SC_CL_FONT_BOLD`.
- Vérification visuelle (rendu hors écran, nécessite un DISPLAY pour le contexte GL) :
  `./build/sc-cl --seed 7 --screenshot out.png --duration 16 --script "1:xana desert;1.5:superscan;9:virtualiser tous;14:odd defends tour 2"`
  puis lire le PNG. Ajouter `--diag` pour voir les rôles des monstres et la stratégie de XANA.

## Architecture
- `src/core/` (bibliothèque `sc_core`, **sans SFML**, testée) :
  - `Util` : `Vec2i`/`Vec2f`/`Rgb` maison, `Rng` (une instance par simulation → déterminisme), `fold` (accents).
  - `Noise`, `Sector` (grille 96×60, tours, arrivée, `randomWalkableNear(rng, …)`) : forme générée en 2D
    puis élevée en modèle 3D (`terrain()`) ; `walkable()` = projection vue de dessus, en cache.
  - `Terrain` : modèle 3D (colonnes de tranches `Span` : plateformes, obstacles, plusieurs niveaux),
    navigation A* sur `NavNode{cell, level}` (`MaxStep`, `MaxDrop`, `Clearance`, coût horizontal).
  - `Vehicle` (+ `SimulationVehicles.cpp`) : Overbike / Overboard / Overwing pilotés par des données
    (`vehicleSpec`), une instance par type, places `riders[0]` = pilote, vol par `Terrain::flightPath`
    (plafond, `FlightGap`), chutes, destruction, RVLP. Règles : `docs/VEHICULES.md`.
  - `Energy` (+ `SimulationEnergy.cpp`) : réserve (kJ), production / charges continues (kW) recalculées
    chaque pas depuis l'état (`computeLoads`), coûts ponctuels tout-ou-rien (`payEnergy`), alertes,
    délestage, systèmes non essentiels coupables. Paramètres centralisés dans `energyParams()`.
    Règles : `docs/ENERGIE.md`.
  - `Resources` (+ `SimulationResources.cpp`) : mémoire (Mo : zones réservées noyau / Lyoko + programmes)
    et calcul (UC, répartition par priorité avec planchers → `speed(programme)`). Les programmes SONT les
    `PowerSystem` (`using Program`) : état marche/arrêt unique dans `EnergyGrid::enabled`, activité dérivée
    une seule fois (`activity()`) pour `computeLoads` et `computeDemands`. Paramètres : `resourceParams()`.
    Règles : `docs/RESSOURCES.md`.
  - `Xana` (+ `SimulationXana.cpp`) : stratège de XANA. Décision pure dans `Xana.cpp` (`Situation` perçue
    sans omniscience, `XanaMemory` limitée, `scoreStrategies`/`chooseStrategy`/`strategyObsolete`,
    `assignRoles`) ; dans `SimulationXana.cpp` : `perceive`, ouverture, révision, plan (postes, itinéraires,
    ralliement), renforts, signalements (`VoiceEvent::Spot*`), journal de diagnostic, et la tactique par rôle
    (`updateMonsterRole`). Paramètres : `xanaParams()`. Règles : `docs/XANA.md`.
  - `Camera` : projection Plan (carte 2D actuelle) ou perspective (caméra libre / vue subjective).
    Pas de moteur 3D : voir `docs/ARCHITECTURE-3D.md`.
  - `Voice` : répliques ORIGINALES par personnage et événement (`{nom}`, `{cible}` substitués).
  - `Simulation` : pipeline de virtualisation (3 scanners + file), ordres (`Auto/Move/Tower/Attack/Escort/
    Defend/Retreat`), évaluation du danger d'un ordre (`threatAt`, protestation de Yumi/Ulrich, parfois Odd),
    capacités (Ulrich Supersprint, Yumi Télékinésie, Odd Bouclier, Aelita Ailes), IA autonome, monstres,
    XANA, superscan, code Lyoko, RVLP. Sorties via `Logger` (journal) et `Speaker` (répliques).
    Index fixes des guerriers : 0 Aelita, 1 Ulrich, 2 Yumi, 3 Odd. Hooks de test : `debugPlace`, `debugSpawn`,
    `debugSetNextAttack`.
- `src/app/` (SFML) : `SectorPainter` (texture procédurale d'un territoire, lit relief + obstacles du modèle),
  `Console`, `Gfx` (conversions), `App` (fenêtre 1600×900 logique, commandes, souris, rendu des
  itinéraires/cibles/bulles ; positions projetées par `m_mapCamera` via `toScreen(worldPos(…))`).
- `tests/` : doctest ; `Helpers.hpp` fournit `TestWorld` (journal/répliques capturés, `runUntil`).

## Conventions
- Code et commentaires en français ; textes UTF-8 passés par `gfx::u8` côté SFML.
- Les monstres ne s'affichent que si la tour est localisée ou qu'un guerrier est sur le territoire.
- Grammaire des ordres : « <noms> <verbe> [args] » ou « <verbe> » appliqué à la sélection.
- Toute nouvelle logique de jeu va dans `core` avec un test ; `app` ne fait qu'afficher/traduire les entrées.
- Repère 3D : x est, y sud, z altitude, 1 unité = 1 case. Les entités ont `pos` (2D) + `alt` + `facing` ;
  `Simulation::settle` recale l'altitude à chaque pas. Les chemins sont des `std::vector<NavNode>`.
- Véhicules : mêmes noms de champs de déplacement que Warrior/Monster (réutilisation de `moveAlong`/`settle`,
  instanciés explicitement en fin de `Simulation.cpp`). Un occupant n'est pas recalé par `settle` : `syncRiders`.
  Les visuels des véhicules restent des glyphes géométriques originaux ; les répliques sont originales.
- Énergie : toute nouvelle opération coûteuse passe par `payEnergy` (refus motivé) ; toute charge continue
  s'ajoute dans `computeLoads`. Les fonctions de sécurité (dévirtualisation, RVLP d'urgence) ne sont jamais
  refusées. Le RVLP ne restaure jamais la réserve. Hook de test : `debugEnergy()`.
- Ressources : toute opération qui occupe de la mémoire vérifie `reserveMemory` (refus motivé, après
  `computeDemands` : deux demandes du même pas se voient) ; l'occupation n'est jamais stockée à part,
  elle se recalcule depuis l'état (libération automatique à la fin ou à l'annulation). Une opération
  minutée avance de `dt * m_resources.speed(prog)` (exactement 1 sans saturation). Les paramètres par
  défaut ne doivent jamais limiter une partie sans l'atelier (vérifié par les tests). Hooks de test :
  `debugResources()` (`debugSetMemoryCapacity`, `debugSetCpuCapacity`).
- XANA : un monstre `MonsterRole::Libre` garde le comportement historique ; seuls les monstres du territoire
  attaqué reçoivent un rôle. XANA tire avec son propre `m_xanaRng` (ses décisions ne décalent pas `m_rng`).
  Perception = observable seulement (jamais les ordres ni destinations des guerriers). Apparitions à au moins
  `minSpawnDistance` de l'équipe. Les intentions ne s'affichent qu'en diagnostic (`--diag`, `xana diag`,
  absents de l'aide). Hooks de test : `debugXanaStrategy`, `debugXanaMemory`, `debugXana`, `debugMonsters`,
  `debugXanaReplan`.
- Hooks de test véhicules : `debugPlaceVehicle`, `debugBoard`, `debugHitVehicle`, `Sector::debugSetTerrain`.
- Non-régression visuelle : comparer avec `cmp` les captures (`--screenshot`) avant/après une modification
  de structure ; elles sont déterministes à graine et script identiques.

## Workflow Git (demandé par l'utilisateur)
- Travailler sur des branches, jamais directement sur `main` ; ouvrir une PR avec `gh`.
- La revue de code est faite par **Codex** sur les PR : attendre son commentaire, corriger si besoin, puis merger.
- `gh` n'est pas connecté par défaut : utiliser le jeton du credential store git
  (`GH_TOKEN=$(printf "protocol=https\nhost=github.com\n\n" | git credential fill | sed -n 's/^password=//p')`).
- Pushs autorisés sans demander.
