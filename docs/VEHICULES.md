# Véhicules des Lyokoguerriers

Trois véhicules s'appuient sur le modèle spatial 3D (`docs/ARCHITECTURE-3D.md`). Tout est
dans le cœur (`src/core/Vehicle.*`, `src/core/SimulationVehicles.cpp`, sans SFML) et
testé dans `tests/test_vehicles.cpp`. Le rendu reste en 2D : les véhicules sont des
symboles géométriques originaux, projetés par la caméra Plan.

## Caractéristiques

| | Overbike | Overboard | Overwing |
|---|---|---|---|
| Pilote attitré | Ulrich | Odd | Yumi |
| Type | terrestre | volant | volant |
| Vitesse (cases/s) | 9 | 8 | 7 |
| Maniabilité (virage, rad/s) | 6 | 7 | 3 |
| Résistance (PS) | 80 | 50 | 90 |
| Places (pilote compris) | 1 | 1 | 2 |
| Hauteur de croisière | sol | +2,5 | +3,5 |
| Plafond (altitude max.) | — | 24 | 30 |
| Vitesse verticale | — | 5 | 3,5 |
| Le pilote combat | oui (corps à corps) | oui | non |

Toutes ces valeurs sont dans `vehicleSpec()` (`Vehicle.cpp`). **Ajouter un véhicule**
revient à ajouter une valeur à `VehicleType` et une ligne au tableau. Le reste (navigation,
places, combat, rendu générique) est piloté par ces données, sauf le glyphe, qui se
dessine dans `App::drawVehicle`.

## Modèle

- **`Vehicle`** porte les mêmes champs de déplacement que `Warrior` et `Monster` (`pos`, `alt`,
  `facing`, `node`, `path`, `pathGoal`, `pathFlying`, `sector`). Les fonctions modèles
  `Simulation::moveAlong` et `settle` le prennent donc en charge sans code nouveau.
- **Une instance par type** (`Simulation::m_vehicles`, indexé par `VehicleType`). Une seconde
  virtualisation du même véhicule est refusée.
- **États** : `Absent`, puis `Virtualisation` (1 s), puis `Actif`.
- **Places** : `riders`, où `riders[0]` est le pilote. Côté guerrier, `Warrior::vehicle`
  donne l'index du véhicule occupé.
- **Maniabilité** : en plus de `facing` (direction du dernier déplacement), le véhicule a
  un cap réel, `heading`, qui rattrape `facing` à `turnRate`. Tant que le cap n'est pas
  aligné, la vitesse est multipliée par `cos(écart)`, avec un plancher de 25 %.
  - Un demi-tour freine donc nettement.
  - Le tracé reste celui de l'itinéraire : on ne sort jamais du graphe de navigation.

## Déplacements

- **Overbike (terrestre)** : il emprunte exactement la navigation 3D au sol (`Terrain::path`).
  - Il respecte la marche maximale, les sauts, la hauteur libre, les obstacles et les
    bords de plateforme.
  - Son altitude suit le sol (`settle`).
  - Un ordre vers le vide est refusé.
- **Volants** : ils ont leur propre itinéraire aérien, `Terrain::flightPath` (A* sur 8
  voisins, sans couper les coins).
  - Une colonne n'est survolable que si son sommet (plateforme ou obstacle) plus
    `FlightGap` reste sous le plafond du véhicule. Sinon, elle est contournée.
  - Ils franchissent la mer numérique entre les plateformes.
  - Ils volent à la hauteur de croisière au-dessus du relief survolé, bornée par le plafond.
  - L'altitude change à la vitesse verticale. L'appareil monte *avant* d'entrer dans une
    colonne plus haute (case courante, case suivante, et les deux cases frôlées en
    diagonale) et s'arrête au besoin le temps de prendre de la hauteur.
  - **Invariant**, vérifié à chaque image par les tests : `alt ≥ columnTop + FlightGap` et
    `alt ≤ plafond`. Un véhicule volant ne traverse donc jamais un obstacle solide.
  - **À l'arrêt** (arrivé, ou sans pilote), il rejoint sa hauteur de croisière au-dessus de
    la case. Il redescend donc après avoir franchi un obstacle haut, ce qui permet ensuite
    de débarquer.
  - Un pilote d'appareil volant peut viser une case au-dessus du vide si elle est
    survolable et atteignable.
  - Limite actuelle : un volant passe au-dessus d'une colonne, jamais sous un pont.
- **Occupants** : `syncRiders` leur recopie position, altitude, cap et territoire à chaque
  pas. Ils ne sont plus recalés par `settle`.
  - Le pilote obéit aux ordres habituels : `moveTo` conduit le véhicule à sa place.
  - Le passager n'accepte que `auto` et `attaque` (il tire depuis sa place) ; tout autre
    ordre est refusé avec une réplique.

## Embarquer / débarquer

- **Embarquer** (`OrderType::Board`) : le guerrier marche jusqu'à une case au sol au contact
  du véhicule.
  - Conditions sur cette case : à `BoardRange` (1,5) horizontalement, et le véhicule au
    plus `BoardReach` (5) au-dessus. Aelita, ailes déployées, vole jusqu'à l'appareil.
  - Choix de la case : celle où se tient déjà le guerrier si elle convient, sinon la plus
    proche du véhicule **qu'il peut atteindre à pied**.
  - Refusé avec une réplique : véhicule absent ou en cours de virtualisation, autre
    territoire, plus de place, hors d'atteinte (au-dessus du vide ou trop haut), guerrier
    déjà à bord.
  - La première place libre est celle du pilote.
  - Monter met fin aux capacités incompatibles : les ailes se replient, le sprint s'arrête.
- **Débarquer** (`disembark`) :
  - Overbike : sur son nœud de sol.
  - Volant : saut contrôlé sur le sol situé sous l'appareil, si la chute fait au plus
    `DisembarkDrop` (6).
  - **Au-dessus du vide ou trop haut : refusé**, sauf si le guerrier a une capacité de vol
    active (ailes d'Aelita).
- **Place libérée** : quand le pilote débarque ou est dévirtualisé, le passager prend les
  commandes avec une réplique. Toute dévirtualisation de guerrier (`materialize`) libère
  sa place.
- **Tours** : on n'entre dans une tour qu'à pied. Aelita débarque d'elle-même au-dessus de
  la tour activée.

## Combats

- **Ciblage** : un monstre qui vise un guerrier à bord touche le **véhicule**, qui encaisse
  pour l'équipage. Les monstres visent aussi les véhicules abandonnés, avec une priorité
  moindre.
- **Portée** : contre un véhicule, elle se mesure en **3D**, donc un appareil haut perché est
  plus difficile à atteindre. Contre un guerrier à pied, le calcul 2D d'origine est
  inchangé.
- **Bouclier** : le Bouclier d'Odd absorbe aussi les tirs visant son véhicule.
- **Capacités à bord** : seul le Bouclier reste utilisable. Supersprint, Télékinésie et
  Ailes sont refusés avec une réplique.
- **Combat du pilote** : il combat si `pilotFights`. La pilote de l'Overwing, occupée à
  piloter, ne tire pas ; sa passagère, oui.
- **Dégâts** :
  - À 35 % de résistance (`VehicleLowHp`), une seule alerte : journal, et réplique du
    pilote ou du propriétaire.
  - À 0 : destruction (`destroyVehicle`).
    - Overbike : l'équipage se retrouve à pied sur place.
    - Volant : l'équipage **tombe** (`Warrior::falling`, gravité `Gravity`). Aelita
      déploie ses ailes d'elle-même si elles sont rechargées.
    - Atterrissage sur le sol situé dessous : sans dégâts jusqu'à `SafeFall` (6 cases),
      puis `FallDamage` PV par case.
    - Sans sol : **chute dans la mer numérique**, donc dévirtualisation. Dans ce jeu,
      tomber dans la mer numérique ramène au scanner (choix de jeu).
- **Pendant une chute** : aucun ordre, pas de ciblage par les monstres.

## Pupitre (Jérémie)

| Commande | Effet |
|---|---|
| `vehicule` | état des trois véhicules |
| `vehicule <v> [nom]` | virtualise `<v>` à côté de `<nom>` (par défaut son pilote attitré) |
| `<v>` / `<v> etat` | sélectionne le véhicule, affiche son état |
| `<v> devirtualiser` / `devirtualiser <v>` | dévirtualise ; refusé si un occupant tomberait dans le vide |
| `<v> va <x> <y>`, `<v> tour <n>`, `<v> attaque`… | ordre à son pilote |
| `<v> debarque` | tout l'équipage descend |
| `<noms> embarque [<v>]` | monter (son propre véhicule, sinon le plus proche avec une place) |
| `<noms> debarque` | descendre |
| `aide vehicules` | aide |

- **Virtualisation** : conditions et placement.
  - Refusée si le guerrier n'est pas sur Lyoko, s'il est dans la tour ou en chute, ou si
    le véhicule est déjà présent.
  - L'Overbike apparaît sur une case voisine accessible à pied.
  - Les volants apparaissent en vol stationnaire, juste au-dessus du guerrier.
- **Autocomplétion** (Tab) : noms des véhicules et nouveaux verbes.
- **Souris** :
  - clic gauche sur un véhicule : le sélectionne et affiche sa fiche ;
  - clic droit sur un véhicule : la sélection y embarque ;
  - véhicule sélectionné, clic droit sur la carte : ordre à son pilote.
- **Affichage** :
  - glyphes orientés par le cap : roue à rayons avec éperon (Overbike), planche
    hexagonale (Overboard), aile delta échancrée avec ses deux places (Overwing) ;
  - ombre portée proportionnelle à la hauteur, altitude `zNN`, barre de résistance ;
  - occupants en petits losanges décalés (pilote à gauche, passager à droite) ;
  - itinéraires aériens en pointillés plus épais, visées des monstres sur les véhicules
    (orange) ;
  - fiche du véhicule sélectionné, ligne « véhicule » sur les fiches des guerriers,
    marqueurs sur les vignettes, aide contextuelle sous la carte.

## Comportements autonomes et répliques

- Arrivée de son véhicule : réaction du guerrier auprès duquel il apparaît.
- Sans ordre et au calme, un combattant reprend son propre véhicule libre à moins de 12 cases.
  Exception : pendant `BoardCooldown` (20 s) après un débarquement voulu, il ne remonte
  pas de lui-même. Un ordre explicite reste possible.
- Quand la tour activée est à plus de 15 cases, Aelita monte en passagère dans un
  appareil piloté proche. Le pilote l'emmène alors à la tour, où elle débarque et entre.
- **Demande de véhicule** : sur un ordre de déplacement de plus de `LongTrip` (30 cases), ou
  pour Aelita loin de la tour activée.
  - Le guerrier réclame son véhicule (Aelita, l'Overwing) s'il n'est pas virtualisé.
  - Un conseil de commande s'affiche, au plus une fois toutes les 45 s.
- Répliques originales, Odd compris (`Voice.cpp`, événements `Vehicle*`, `NoGround`,
  `NotPilot`, `AskVehicle`, `Falling`, `AbilityBlocked`, `TakeControls`).

## Retour vers le passé

Le RVLP, manuel ou d'urgence, appelle `resetVehicles()`.
- Tous les véhicules redeviennent `Absent`, à pleine résistance, sans occupants.
- Les guerriers sont libérés : plus de véhicule, plus de chute, ordres d'embarquement annulés.
