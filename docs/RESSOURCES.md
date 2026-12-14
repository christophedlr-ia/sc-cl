# Ressources informatiques du SuperCalculateur

Ce module complète le système énergétique ([ENERGIE.md](ENERGIE.md)). Il gère :

- la **mémoire vive**, en Mo ;
- la **puissance de calcul**, en UC (unités de calcul).

Comme Jérémie quand il doit effacer un gros programme pour qu'un scanner puisse fonctionner, le
joueur doit arbitrer entre les programmes : les arrêter, ou changer leur priorité.

Code : `src/core/Resources.hpp/.cpp` (modèle pur, sans SFML) et
`src/core/SimulationResources.cpp` (intégration à la simulation). Tests :
`tests/test_resources.cpp`.

## Choix d'architecture

**Une seule liste de programmes.** Les programmes sont les systèmes énergétiques
(`using Program = PowerSystem`) :

| Programme | Critique ? |
|---|---|
| Noyau et Lyoko | oui |
| Holomap | non |
| Superscan | non |
| Scanners | non |
| Lyokoguerriers | oui |
| Véhicules | non |
| RVLP | oui |
| Atelier | non |

L'**atelier** de programmation de Jérémie est le seul programme ajouté. Il est facultatif et
démarre arrêté.

**Un seul état marche / arrêt.** Il est porté par `EnergyGrid::enabled`. Deux commandes le
modifient, et elles agissent sur le même programme :

- `energie couper holomap` ;
- `ressources arreter holomap`.

Le module de ressources ne duplique pas cet état.

**Une seule dérivation de l'activité.** `Simulation::activity()` compte une fois pour toutes :

- les scanners occupés ;
- les transferts en cours ;
- les Lyokoguerriers virtualisés ;
- les véhicules présents.

À partir de ce décompte, `computeLoads()` calcule les charges électriques, et `computeDemands()`
la mémoire occupée et le calcul demandé.

**L'occupation mémoire n'est pas stockée : elle se recalcule depuis l'état.** Les conséquences :

- **Libération automatique.** Quand une opération se termine, est annulée ou interrompue, la
  mémoire est rendue au calcul suivant. Cela couvre la fin d'un transfert, une procédure annulée,
  un superscan coupé, un véhicule dévirtualisé et le RVLP. Aucune fuite n'est possible.
- **Allocations simultanées.** `reserveMemory()` recalcule l'occupation avant chaque vérification.
  Deux demandes dans le même pas se voient donc : la seconde est refusée si la première a pris la
  place.

Ce module ne garde en propre que trois choses :

- les priorités ;
- la répartition du calcul ;
- les alertes, avec leur hystérésis.

## Paramètres (équilibrage)

Tout est dans `resourceParams()` (`Resources.cpp`).

### Mémoire

La capacité totale est de **1 024 Mo**. Le noyau et Lyoko disposent chacun d'une zone réservée,
toujours occupée :

| Zone réservée | Mo |
|---|---|
| Noyau du SuperCalculateur | 128 |
| Lyoko (les quatre territoires) | 256 |

Les programmes se partagent le reste, soit 640 Mo :

| Programme | Mo |
|---|---|
| Holomap | 48 |
| Superscan, en veille | 16 |
| Superscan, pendant un balayage | 96 |
| Scanners en veille (pilotes) | 32 |
| Procédure en cours (scanner occupé + profil du guerrier) | +64 |
| Lyokoguerrier virtualisé | 48 |
| Overbike | 32 |
| Overboard | 32 |
| Overwing | 48 |
| Atelier | 384 |
| RVLP (pic temporaire pendant le calcul) | 96 |

### Calcul

La capacité est de **100 UC**.

| Programme | UC | Priorité par défaut |
|---|---|---|
| Noyau et Lyoko | 30 | critique |
| Lyokoguerrier virtualisé ou en dévirtualisation | 5 | critique |
| Scanners en veille | 2 | haute |
| Transfert ou virtualisation en cours | +8 | haute |
| Holomap | 5 | normale |
| Superscan, en veille | 2 | normale |
| Superscan, pendant un balayage | 12 | normale |
| Overbike | 3 | normale |
| Overboard | 3 | normale |
| Overwing | 4 | normale |
| Atelier | 50 | basse |

### Garanties et seuils

- **Progression minimale garantie :**
  - 50 % de la demande pour un programme critique ;
  - 10 % pour les autres.
- **Alerte mémoire :** à 90 % d'occupation. Elle se réarme sous 85 %.
- **Fin de saturation du calcul :** annoncée après 3 s sans saturation.

### Contraintes vérifiées par les tests

Le comportement d'avant ce module est préservé : **sans l'atelier, les ressources ne limitent
jamais une partie.** Les tests le vérifient avec quatre contraintes :

- **Mémoire au pic :** le pic d'occupation sans l'atelier, plus le pic du RVLP, tient dans la
  capacité (1 008 ≤ 1 024 Mo). Ce pic réunit :
  - un superscan en cours ;
  - trois procédures et un guerrier sur Lyoko ;
  - les trois véhicules.
- **Calcul au pic :** la demande maximale sans l'atelier tient dans la capacité (88 ≤ 100 UC).
- **Virtualisation :** `memWarrior ≤ memProcedure`. Une fois un guerrier dans le scanner, sa
  virtualisation n'échoue jamais faute de mémoire.
- **Planchers critiques :** ils tiennent toujours dans la capacité.

Sans saturation, la vitesse vaut **exactement 1**. Les durées et les captures sont donc identiques
à celles d'avant ce module.

## Mémoire : allocations et refus

Chaque opération vérifie que la mémoire libre suffit. Sinon, elle est refusée avec son motif :

« Mémoire insuffisante pour … : X Mo requis, Y Mo disponibles. »

| Opération | Mémoire demandée |
|---|---|
| Entrée dans un scanner | une procédure |
| Lancement d'un programme (`ressources lancer` / `energie activer`) | sa mémoire de veille |
| Superscan | passage de la veille au balayage |
| Virtualisation d'un véhicule | le véhicule |
| Retour vers le passé | son pic temporaire |

Points particuliers :

- **Entrée dans un scanner.** Faute de mémoire, le Lyokoguerrier reste dans la file d'attente,
  même si un scanner est libre :
  - l'alerte n'est donnée qu'une fois ;
  - la file retente sa chance à chaque pas, et le transfert part dès que Jérémie a libéré assez de
    mémoire.
- **Retour vers le passé.** Le refus intervient avant le paiement : aucune énergie n'est dépensée,
  et le RVLP reste disponible.

Ordre des vérifications : la mémoire d'abord, l'énergie ensuite. Un refus pour manque de mémoire
ne coûte donc jamais d'énergie.

## Calcul : répartition par priorité

`ResourceGrid::allocate()` est appelé au début de chaque pas. Il procède en trois temps :

1. Il attribue les **planchers des programmes critiques**.
2. Il attribue les **planchers des autres programmes**, sur ce qui reste.
3. Il distribue le reste **par niveau de priorité décroissant** : critique, haute, normale, puis
   basse. À l'intérieur d'un niveau, le partage se fait au prorata des besoins restants.

Si un groupe de planchers dépasse ce qui reste, chacun reçoit la même fraction de son plancher.

La vitesse d'un programme est le rapport entre ce qu'il reçoit et ce qu'il demande. Les opérations
minutées avancent de `dt × vitesse` :

| Opération | Vitesse appliquée |
|---|---|
| Transfert, attente dans le scanner, virtualisation | Scanners |
| Dévirtualisation | Lyokoguerriers (critique) |
| Balayage du superscan | Superscan |
| Apparition d'un véhicule | Véhicules |

Le déplacement des Lyokoguerriers et des véhicules n'est pas ralenti, pour que le jeu sur Lyoko
reste lisible. Le ralentissement de l'holomap n'est qu'affiché.

Grâce aux planchers, **aucune opération n'est bloquée indéfiniment**. Exemple : un superscan
réduit à son plancher de 10 % finit en 80 s au lieu de 8 s.

`ressources priorite <prog> <haute|normale|basse>` change la priorité d'un programme non
critique. Les programmes critiques gardent une priorité fixe, et la priorité « critique » ne peut
pas être attribuée à un autre programme.

## Interactions avec l'énergie

- Arrêter un programme coupe à la fois sa consommation électrique et sa mémoire.
- `energie economie` (alias `ressources liberer`) arrête d'abord l'atelier, puis les systèmes non
  essentiels inutilisés. Son bilan indique la mémoire libre.
- Le délestage automatique, quand la réserve est vide, coupe d'abord l'atelier. Sa mémoire est
  rendue aussitôt.
- Si la virtualisation d'un véhicule est refusée faute d'énergie, aucune mémoire n'est occupée.

## Opérations de sécurité

- **Dévirtualisation.** Elle ne demande aucune mémoire : elle en libère. Elle relève du programme
  critique Lyokoguerriers, servi en premier avec un plancher de 50 %. Elle s'achève même quand le
  calcul est sous les planchers critiques.
- **RVLP d'urgence.** Il n'est jamais refusé, ni pour la mémoire ni pour le calcul.

## Pupitre

| Commande | Effet |
|---|---|
| `ressources` (`res`, `memoire`, `cpu`, `programmes`) | rapport : mémoire totale, réservée, utilisée et libre ; charge et demande de calcul ; puis, par programme, mémoire, calcul attribué / demandé, priorité et état |
| `ressources arreter <prog>` | arrête un programme non essentiel et indique la mémoire libérée |
| `ressources lancer <prog>` | lance un programme (refus motivé si la mémoire manque) |
| `ressources priorite <prog> <niveau>` | niveaux : `haute`, `normale`, `basse` |
| `ressources liberer` | arrête les programmes non essentiels inutilisés |
| `aide ressources` | aide et capacités |

Les mots-clés ont tous l'autocomplétion (Tab).

Le panneau **RESSOURCES**, entre le terminal et l'énergie, affiche :

- la mémoire utilisée / totale, avec sa jauge ;
- la mémoire réservée, celle des programmes et la mémoire libre ;
- la charge de calcul et la demande totale ;
- pour chaque programme : sa mémoire, son calcul attribué, sa priorité (`CRI`, `HAU`, `NOR`,
  `BAS`) et son état :
  - `actif` ;
  - `inactif` ;
  - `ralenti N %` ;
  - `arrêté` ;
- l'alerte de saturation : « MÉMOIRE SATURÉE » clignotant, ou « Calcul saturé ».

Le journal annonce une seule fois chaque franchissement :

- la mémoire presque saturée, puis disponible ;
- le calcul saturé, puis la fin des ralentissements.

## Hors périmètre

Ne sont pas modélisés : un système de fichiers, un système d'exploitation complet, les pannes
matérielles et le sabotage par XANA.
