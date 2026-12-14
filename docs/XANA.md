# Intelligence stratégique de XANA

XANA n'est plus une simple horde qui fonce sur le Lyokoguerrier le plus proche. Pendant chaque attaque, il
**analyse** la situation, **choisit une stratégie**, **répartit des rôles** entre ses monstres et **révise** son
plan s'il échoue. Il **se souvient** aussi, dans une mémoire limitée, de la manière de jouer du joueur.

Tout est déterministe à graine identique : XANA tire au sort avec son propre générateur (`m_xanaRng`), dérivé
de la graine du monde. Ses décisions ne perturbent donc pas les autres tirages de la simulation.

## Architecture

| Couche | Fichiers | Rôle |
|---|---|---|
| Décision pure | `src/core/Xana.hpp/.cpp` | perception (`Situation`), mémoire (`XanaMemory`), scores des stratégies, choix, obsolescence, répartition des rôles ; sans `Simulation`, testable isolément |
| Stratège | `src/core/SimulationXana.cpp` | `perceive()`, ouverture, révision périodique, plan (postes, itinéraires, ralliement, places d'encerclement), renforts, mémoire, signalements, journal de diagnostic |
| Tactique | `Simulation::updateMonsterRole` (même fichier) | comportement individuel d'un monstre selon son rôle, avec les règles de déplacement (`moveAlong`, A* 3D) et de combat (`engage`) existantes |

La décision stratégique (une stratégie et des rôles) est séparée du comportement tactique (ce que fait chaque
monstre de son rôle). Un monstre sans rôle (`MonsterRole::Libre`, hors attaque ou sur un autre territoire)
garde exactement le comportement historique.

### Perception sans omniscience

`perceive()` ne lit que l'**observable** : positions, altitudes, vitesses lissées, points de vie, véhicules
présents ou occupés, monstres restants. XANA ne lit **jamais** les ordres donnés aux Lyokoguerriers, leurs
destinations ni leurs itinéraires. Il n'anticipe un mouvement qu'à partir de la vitesse observée (interception)
ou des itinéraires *probables* (arrivée → tour, guerriers éloignés → tour).

## Stratégies

| Stratégie | Situation favorable | Rôles dominants |
|---|---|---|
| Classique | toujours possible ; renforcée quand Aelita arrive à moins de 15 cases de la tour | défense + assaut |
| Embuscade | Lyokoguerriers encore loin de la tour, ou pas encore arrivés | embusqués sur les itinéraires probables, postés sur les hauteurs et à l'abri des obstacles |
| Diversion | Aelita escortée et encore à plus de 20 cases de la tour | harceleurs qui attirent les gardes loin d'Aelita, assaillants qui attendent qu'elle soit découverte |
| Encerclement | au moins 2 guerriers présents et 4 monstres | places réparties en cercle autour du groupe, assaut coordonné (signal `go`) |
| Concentration | un guerrier isolé (à plus de 12 cases du plus proche coéquipier) ou affaibli (moins de 40 PV) | poursuite de la cible désignée |
| Interception | véhicule en mouvement (ou posture préventive si le joueur vient souvent en véhicule) | intercepteurs qui visent la position anticipée (position + vitesse × 1,5 s) |
| Repli | forces réduites de moitié, renforts encore disponibles | regroupement au ralliement, près de la tour, en tenant ses abords |

Chaque stratégie reçoit un **score** (`scoreStrategies`) à partir de la situation, de la mémoire et de ses
résultats passés. `chooseStrategy` tire ensuite au sort, avec un tirage pondéré, parmi les stratégies proches
de la meilleure (à moins de 15 % de son score). XANA reste ainsi imprévisible sans jamais jouer une stratégie
absurde.

### Révision en cours d'attaque

- **Premier contact** : dès qu'un Lyokoguerrier arrive sur le territoire, XANA réévalue immédiatement. Ce
  premier choix ne compte pas parmi les changements.
- **Révision toutes les 4 s**. On quitte une stratégie qui :
  - est devenue **sans objet** : véhicule disparu, cible vulnérable rétablie, Aelita aux portes de la tour
    pour la diversion, embuscade dépassée sans avoir été déclenchée, regroupement terminé ;
  - est **inefficace** : au moins 12 s d'emploi pour un bilan inférieur à −15, où bilan = dégâts infligés
    − 20 × monstres perdus. Elle est alors notée comme échouée ;
  - cède la place à une **occasion nettement plus favorable** : après 12 s, un score supérieur de plus de
    40 %.
- Une stratégie sans objet n'est jamais reconduite (à défaut d'autre option : défense classique). Une
  stratégie inefficace mais sans alternative est reconduite, et son bilan est d'abord versé à la mémoire.
- **Au plus 3 changements par attaque.** Une stratégie abandonnée garde 40 % de son score jusqu'à la fin de
  l'attaque, ce qui évite les allers-retours.
- Lors d'un nouveau plan, les monstres gardent autant que possible leur rôle et leur itinéraire en cours.

## Rôles et coordination

`assignRoles` répartit les monstres selon les quotas de la stratégie, au plus fort reste. Il y a toujours au
moins une défense dès que XANA dispose de deux monstres. L'attribution suit ensuite l'**affinité** de chaque
type pour chaque rôle :
- Frelions : rapides et volants, ils excellent en interception et en harcèlement ;
- Mégatanks et Tarentules : lents mais avec de la portée, ils tiennent les positions défensives ;
- Kankrelats : ils font la masse ;
- Krabes et Bloks : rôles intermédiaires.

| Rôle | Comportement |
|---|---|
| Défense | tient un poste choisi autour de la tour (altitude, abri derrière un relief, espacement) ; ne poursuit que les menaces à moins de 12 cases de la tour (riposte à bout portant ailleurs) |
| Assaut | attaque une cible en tenant compte de la répartition ; en classique, garde les abords de la tour quand personne n'est en vue |
| Embuscade | immobile sur un poste d'itinéraire ; le groupe se déclenche ensemble quand un guerrier passe à 8 cases ou dépasse le poste vers la tour (piège refermé par l'arrière) |
| Diversion | harcèle les gardes d'Aelita à distance de tir, en reculant à l'écart d'elle |
| Poursuite | traque la cible désignée ; si elle disparaît, reprend la proie vulnérable du moment |
| Interception | vise le point où le véhicule va passer, puis l'engage ; si l'appareil disparaît, reprend le véhicule occupé restant |
| Encerclement | occupe sa place sur le cercle ; attaque au signal (60 % en place ou délai de 6 s) |
| Regroupement | rallie le point de regroupement en défendant ses abords |

Règles communes :
- **Priorité stratégique** : Aelita aux abords de la tour attire tous les monstres qui la voient, sauf les
  harceleurs, les poursuivants et les intercepteurs déjà lancés sur un véhicule.
- **Légitime défense** : tout monstre riposte quand un guerrier est à moins de 3,5 cases.
- **Véhicule abandonné** : sans Lyokoguerrier en vue, tout monstre engage un véhicule vide à portée
  (même règle qu'hors attaque).
- **Répartition des cibles** : au plus 3 monstres par Lyokoguerrier (4 pour Aelita). Chaque assaillant déjà
  engagé ajoute une pénalité de distance de 4 cases (`pickTarget`). Les monstres ne poursuivent donc jamais
  tous la même cible.

## Mémoire et adaptation

`XanaMemory` conserve les **5 dernières attaques** (`AttackRecord`) :
- stratégie d'ouverture, stratégies employées, stratégies échouées, issue de l'attaque ;
- escorte moyenne d'Aelita et part du temps passé en véhicule (les attaques sans Lyokoguerrier n'apprennent
  rien sur le joueur) ;
- bilan et durée d'emploi de chaque stratégie (`gain`, `time`).

Effets sur les scores, tous bornés et progressifs (moyennes sur la mémoire) :
- **escorte systématique** d'Aelita : la diversion monte, pour séparer le groupe ;
- **véhicules fréquents** : l'interception monte ; elle devient même une posture d'ouverture préventive ;
  l'embuscade sur des piétons baisse ;
- **échecs répétés** d'une stratégie : facteur 0,75 par échec, plancher 0,35 (jamais exclue) ;
- **succès** : facteur 1,1 par succès, plafond 1,3 ;
- **rendement comparé** (`XanaMemory::rating`) : bilan par seconde d'emploi, rapporté à la moyenne des
  stratégies déjà notées ; facteur borné entre 0,7 et 1,3.

## Équilibrage

Tous les paramètres sont centralisés dans `xanaParams()` (`src/core/Xana.cpp`).
- XANA respecte les règles de déplacement (A* sur le modèle 3D) et de combat existantes : mêmes portées,
  dégâts, cadences et vitesses par type.
- **Apparitions** : jamais à moins de 12 cases d'un Lyokoguerrier ou d'un véhicule, y compris pour la
  garnison initiale. Huit essais de repli sont faits, sinon le monstre n'apparaît pas.
- **Renforts** : au plus 3 vagues, espacées de 40 s, dans la limite de 10 monstres sur le territoire. Ils
  sont placés selon la stratégie (itinéraires, ralliement, tour), pas systématiquement autour de la tour.
- **Changements de stratégie** : au plus 3 par attaque, au moins 12 s de persistance (hors sans-objet).
- **Possibilités de réaction** : délais de coordination, signalements des Lyokoguerriers et limite de
  monstres par cible laissent au joueur le temps de contre-attaquer.

Repère mesuré par une sonde (200 graines × 8 attaques, équipe complète en autonomie, superscan
immédiat) :
- les attaques sont déjouées dans les mêmes proportions qu'avant (75 %) ;
- les dégâts reçus par l'équipe progressent au fil des attaques, à mesure que la mémoire se remplit
  (environ 58 PV à la première attaque, 175 à la huitième) ;
- ils restent inférieurs à ceux de l'ancienne horde (environ −40 %), qui submergeait la cible la plus
  proche avec tous ses monstres.

## Ce que voit le joueur

Les intentions de XANA ne sont **jamais affichées**. Les Lyokoguerriers signalent ce qu'ils **voient** à moins
de 16 cases : regroupement de monstres, embuscade (guetteurs immobiles), tentative d'encerclement, changement de
comportement. Ce sont des répliques originales (`VoiceEvent::Spot*`), espacées de 25 s par type.

## Diagnostic (développement et tests)

- `--diag` au lancement ou `xana diag on|off` : affiche le rôle de chaque monstre sur la carte (`DEF`, `ASS`,
  `EMB`, `DIV`, `POU`, `INT`, `ENC`, `REG`) et la stratégie en cours dans le panneau XANA.
- `xana diag` (ou `xana journal`) : stratégie, scores, rôles, mémoire et journal horodaté des décisions dans
  la console. Ces commandes n'apparaissent pas dans l'aide.
- API : `Simulation::xana()`, `xanaMemory()`, `xanaJournal()`, `perceive()`. Points d'accès de test :
  - `debugXanaStrategy(Strategy)` impose une stratégie ;
  - `debugXanaMemory()`, `debugXana()` et `debugMonsters()` donnent accès à la mémoire, à l'état et aux
    monstres ;
  - `debugXanaReplan()` relance le plan.

## Hors périmètre

Ces fonctions ne sont pas implémentées :
- attaques simultanées de plusieurs tours ;
- sabotage du SuperCalculateur ;
- possession des personnages ;
- xanatification ;
- Carthage ;
- Réplikas.
