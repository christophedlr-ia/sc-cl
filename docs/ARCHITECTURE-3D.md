# Préparation à la 3D : modèle spatial et caméras

Ce document décrit comment le projet est prêt à recevoir une représentation 3D des
territoires de Lyoko. **Il n'y a ni moteur de rendu 3D, ni OpenGL/Vulkan, ni modèle 3D** :
seulement le modèle de données, la navigation et les mathématiques de caméra, tous dans
`src/core` (sans SFML) et couverts par `tests/test_space.cpp`.

## Principes

1. **Le cœur décrit le monde en 3D ; chaque vue le projette.** La carte 2D actuelle n'est
   qu'une projection orthogonale vue de dessus (`Camera::plan`). Un futur rendu 3D
   utilisera le même modèle avec une caméra en perspective.
2. **Réutiliser plutôt que remplacer.** La génération procédurale 2D de `Sector` (forme,
   tours, point d'arrivée) est inchangée ; elle est simplement *élevée* en volume à la fin
   de la génération (`Sector::buildTerrain`).
3. **Aucun changement visible.** La navigation 3D reproduit exactement l'ancien A* 2D, et
   les arbres sont générés avec le même tirage aléatoire. Les captures d'écran de
   l'application sont identiques au pixel près avant et après l'introduction du modèle
   (4 territoires × 2 graines, 30 s de jeu avec ordres et déplacements).

## Repère et unités

- `x` vers l'est (colonnes de la grille), `y` vers le sud (lignes, comme l'écran), `z` vers
  le haut (altitude).
- 1 unité = 1 case horizontalement, et la même unité verticalement (repère isotrope, prêt
  pour une caméra 3D sans déformation).
- `Terrain::SeaLevel = 0` : la mer numérique.
- `Vec3f` (dans `Util.hpp`) s'ajoute à `Vec2i`/`Vec2f`. Les entités gardent leur `Vec2f pos`
  horizontal, plus un champ `alt`. `worldPos(entité)` renvoie le `Vec3f` complet.

## Modèle spatial : `Terrain` (`src/core/Terrain.hpp`)

Grille de **colonnes**, une par case. Chaque colonne empile des **tranches** (`Span`) :

| Élément | Représentation |
|---|---|
| Plateforme, sol, corniche, pont | `Span{bottom, top, walkable = true}` ; le sol est `top` |
| Relief | altitude `top` variable d'une case à l'autre, plus un champ continu `relief()` (ombrage) |
| Obstacle plein (arbre, pilier) | `Span{…, walkable = false}` + entrée `Obstacle` (rayon visuel) |
| Mer numérique, vide | absence de tranche |
| Altitudes multiples | plusieurs tranches praticables dans la même colonne (passer sous un pont) |

Pourquoi des colonnes de tranches plutôt qu'un maillage ou des voxels :
- cela prolonge directement la grille 2D existante (même indexation, mêmes algorithmes) ;
- cela suffit pour des plateformes flottantes superposées, ce qui fait le style de Lyoko ;
- un rendu 3D pourra produire ses maillages à partir des tranches (dessus, faces
  latérales, dessous) sans que le cœur connaisse la moindre API graphique.

`Sector::buildTerrain` élève chaque case praticable en une plateforme :
`top = baseAltitude + relief × amplitude`, avec une épaisseur fixée par territoire
(`territoryProfile()` : la Montagne est haute et accidentée, la Banquise basse et plate).
Une **limitation de pente** abaisse ensuite les sols jusqu'à ce que deux voisines praticables
ne diffèrent jamais de plus de `MaxStep`. Sans elle, certaines graines (Montagne 203)
dépassaient la limite et changeaient les chemins ; avec elle, l'équivalence avec l'ancienne
grille est garantie pour toute graine, et pas seulement pour les graines testées.
`Sector::debugSetTerrain` permet aux tests (et à un futur éditeur) d'imposer un modèle ;
l'empreinte 2D est alors recalculée.
En Forêt, les arbres (auparavant tirés par le peintre SFML) sont des obstacles du modèle.

`Sector::walkable()` reste la projection vue de dessus du modèle (« une colonne
praticable »). Elle est gardée en cache parce que toute la logique 2D l'utilise.
Un test vérifie qu'elle coïncide avec `Terrain::levels(c) > 0`.

## Navigation 3D

- **Nœud** : `NavNode{cell, level}`, le dessus d'une tranche praticable. Le niveau 0 est
  le plus bas. Une tranche ne donne un nœud que si la hauteur libre au-dessus atteint
  `Clearance`, et si aucun obstacle ne la transperce.
- **Arêtes** : 8 voisins. On peut monter d'au plus `MaxStep` (marche, rampe) et descendre
  d'au plus `MaxDrop` (saut). Le graphe est donc **orienté** : on peut sauter d'un pont,
  pas y grimper. Comme en 2D, on ne coupe pas les coins : les deux cases orthogonales
  doivent offrir un appui où le passage orthogonal complet est possible. Le passage vertical d'un niveau à l'autre doit être
  libre dans les deux colonnes, sans traverser d'autre tranche que le sol de départ ou
  d'arrivée et en gardant `Clearance` au-dessus de la tête. On ne peut pas, par exemple,
  « descendre » à travers le tablier continu d'un pont (`Terrain::verticalFree`).
- **Coût** : la distance horizontale seule. La verticale *contraint* sans *pénaliser*.
  C'est ce qui garantit, sur un territoire à un seul niveau, des chemins identiques à ceux
  de l'ancien A* 2D. Les nœuds sont numérotés dans l'ordre des cases, ce qui donne les
  mêmes départages d'égalité. Le test « La navigation 3D reproduit exactement l'ancien A*
  2D » garde une copie de l'ancien algorithme comme référence.
- **Entités** : `Warrior::path` et `Monster::path` sont des `std::vector<NavNode>`.
  `Simulation::moveAlong` est un modèle de fonction commun aux deux. Le départ et
  l'arrivée se font sur le niveau le plus proche de l'altitude courante.
- **Nœud courant** : `node` est le `NavNode` sur lequel se tient l'entité. Il est mis à jour
  dès qu'elle entre dans la case du maillon suivant de son itinéraire, si bien que le
  niveau prévu par l'A* fait foi.
- **Altitude** : après chaque pas de simulation, `Simulation::settle` recale `alt`.
  - Au sol, sur la surface de `node`. Si l'entité a été déplacée hors itinéraire (posée,
    repoussée), c'est le niveau le plus proche de son altitude actuelle.
  - En vol (Frelions, Aelita avec ses ailes), à `FlightHeight` au-dessus de
    `overflightBase()`, c'est-à-dire du sol le plus haut ou de la mer numérique.
- **Regard** : `facing`, unitaire et horizontal, suit la direction du dernier
  déplacement. Il sert à la vue subjective.

Les territoires générés n'ont aujourd'hui qu'un seul niveau. Les tests construisent à la
main des terrains à plusieurs niveaux : pont, plafond trop bas, rampe, mur, obstacle
planté. La génération de ponts ou de plateformes superposées pourra donc être ajoutée
sans toucher à la navigation.

## Caméras : `Camera` (`src/core/Camera.hpp`)

Une seule classe, deux natures :

- `Camera::plan(origine, pixelsParUnité)` : la vue de dessus orthogonale.
  - C'est celle de la carte : `App::toScreen(Vec3f)` et `App::mapCell` (sélection à la
    souris) passent par `project` et `pickPlane`.
  - L'altitude ne déplace pas le point ; elle sert de profondeur pour le tri.
- `Camera::free(œil, lacet, tangage, champ, viewport)` : la **caméra libre** en
  perspective.
  - `turn` et `move` la pilotent ; avancer suit le cap horizontal.
  - `pickPlane` lance un rayon pour la sélection au sol.
- `Camera::subjective(worldPos(guerrier), guerrier.facing, champ, viewport)` : la **vue
  subjective** depuis un Lyokoguerrier, avec les yeux à `EyeHeight` au-dessus des pieds.

`project` renvoie la position écran et une profondeur, ou `nullopt` si le point est
derrière la caméra. C'est tout ce qu'un rendu, même logiciel avec SFML, doit savoir pour
dessiner des sprites ou des polygones à l'écran.

## Ce que l'application utilise déjà

- `App` possède une `Camera m_mapCamera` en mode Plan. Toutes les positions dessinées
  (guerriers, monstres, itinéraires avec l'altitude de leurs nœuds) passent par
  `toScreen(worldPos(…))`.
- `SectorPainter` lit le relief (`terrain().relief`) et les obstacles
  (`terrain().obstacles()`) du modèle.

## Pistes pour la suite (non implémentées)

1. Générer des niveaux supplémentaires (ponts, corniches) dans `Sector::buildTerrain`.
2. Construire un rendu 3D, par exemple un module `src/render3d/` ou une autre bibliothèque.
   - Il transforme les colonnes de `Terrain` en maillages.
   - Il anime une `Camera` libre ou subjective (`Camera::subjective(worldPos(w), w.facing, …)`).
3. Rendre les tirs (`Beam`) en 3D : ils sont encore en 2D, de `pos` à `pos`. Il suffira de
   les élever avec `alt` au moment où un rendu 3D existera.
