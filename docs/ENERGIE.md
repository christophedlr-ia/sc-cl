# Énergie du SuperCalculateur

Le SuperCalculateur dispose d'une réserve d'énergie alimentée par une production continue. Le
fonctionnement de Lyoko et chaque système actif consomment en permanence ; certaines opérations
ont en plus un coût ponctuel. Tout le modèle est dans le cœur, sans SFML :

- `src/core/Energy.*` : la réserve et son calcul (`EnergyGrid`) ;
- `src/core/SimulationEnergy.cpp` : les charges calculées depuis l'état de la simulation, les
  alertes et le délestage.

Les tests sont dans `tests/test_energy.cpp`.

Unités : l'énergie est en **kJ**, la puissance en **kW** (1 kW = 1 kJ/s).

## Paramètres (équilibrage)

Toutes les valeurs sont regroupées dans `energyParams()` (`Energy.cpp`). C'est le seul endroit à
modifier pour rééquilibrer.

| Paramètre | Valeur |
|---|---|
| Capacité de la réserve | 5 000 kJ |
| Réserve au démarrage | 4 000 kJ |
| Production continue | 40 kW |
| Seuil bas / seuil critique | 25 % / 10 % (réarmement à +5 %) |

| Consommation continue | kW | Coupable ? |
|---|---|---|
| Noyau (SuperCalculateur + Lyoko) | 22 | non, essentiel |
| Holomap (carte des territoires) | 3 | oui |
| Superscan : en veille / pendant un balayage | 2 / 12 | oui |
| Scanners en veille (les trois) | 3 | oui |
| Par scanner en transfert ou en virtualisation | +4 | — (procédure en cours) |
| Par Lyokoguerrier sur Lyoko ou en dévirtualisation | 4 | non, essentiel |
| Overbike / Overboard / Overwing présent | 3 / 3 / 4 | non, mais délestable |
| Atelier de programmation (arrêté au démarrage) | 4 | oui |

| Coût ponctuel | kJ |
|---|---|
| Virtualisation d'un Lyokoguerrier | 150 |
| Virtualisation d'un véhicule | 120 |
| Lancement du superscan | 100 |
| Retour vers le passé | 1 500 |

Les tests vérifient une contrainte d'équilibrage : le noyau plus les quatre Lyokoguerriers
consomment au plus la production (22 + 4 × 4 = 38 ≤ 40). Une fois les systèmes secondaires
coupés, les fonctions essentielles tiennent donc indéfiniment.

Au repos, le pupitre consomme 30 kW, soit un bilan de +10 kW. Avec l'équipe sur Lyoko, trois
véhicules et un superscan en cours, il consomme 68 kW, soit un bilan de -28 kW : la réserve
pleine dure alors environ 3 minutes.

## Fonctionnement

- **Intégration** : à chaque pas, `EnergyGrid::step(dt)` ajoute `production × dt` et retire
  `consommation × dt`. Le calcul est linéaire, donc le résultat ne dépend pas du découpage
  temporel ; un test compare des pas de 1/30 s et de 1/240 s.
- **Charges continues** : `Simulation::computeLoads` les recalcule à chaque pas depuis l'état réel
  de la simulation (guerriers, scanners, véhicules, superscan). Elles ne sont donc jamais
  désynchronisées de l'état du jeu.
- **Coûts ponctuels** : `spend` prélève tout ou rien. Si la réserve ne couvre pas le coût,
  l'opération est refusée et le terminal en donne la raison :
  « Énergie insuffisante pour … : X kJ requis, Y kJ disponibles. »
  - **Virtualisation d'un Lyokoguerrier** : le coût est prélevé au départ de la virtualisation.
    En cas de refus, le guerrier reste dans son scanner ; `virtualisation` relance la tentative.
  - **Véhicule** et **superscan** : la commande est refusée.
  - **Retour vers le passé** : il est refusé, mais reste disponible pour plus tard.
- **Réserve jamais négative** : elle est bornée à [0, capacité].
  - Quand elle est vide, seule la production alimente encore les systèmes : l'énergie fournie
    est plafonnée à réserve + production, et la consommation cumulée le reflète.
  - Un coût négatif est refusé.
- **Retour vers le passé** :
  - Il coûte 1 500 kJ, prélevés dans le monde réel.
  - Il ne touche ni la réserve, ni les cumuls de consommation, ni les systèmes coupés : on ne
    peut pas récupérer de l'énergie en remontant le temps.
  - Le RVLP d'urgence, déclenché quand XANA l'emporte, est une fonction de sécurité. Il n'est
    jamais refusé et prélève ce qui reste, au plus 1 500 kJ, quitte à vider la réserve.

## Alertes

Chaque franchissement de seuil est annoncé une seule fois dans le terminal ; un hystérésis de
5 % évite de répéter l'alerte quand la réserve oscille autour du seuil.

- **Seuil bas (25 %)** : avertissement, avec le bilan et le conseil « energie economie ».
- **Seuil critique (10 %)** : alerte.
- **Réserve épuisée** avec un bilan négatif : alerte, puis délestage automatique.
- **Rétablissement** : la réserve repasse au-dessus de 30 %.

Le panneau ÉNERGIE prend la couleur du niveau (orange, puis rouge clignotant).

## Systèmes non essentiels et délestage

`energie couper <système>` et `energie activer <système>` agissent sur les systèmes non
essentiels :

- **holomap** : la carte du territoire n'est plus projetée ; on ne peut plus cliquer dessus.
- **superscan** : plus de balayage possible. Couper le système interrompt un balayage en cours.
- **scanners** : plus de transfert possible. La coupure est refusée pendant une procédure de
  transfert.
- **atelier** : le programme de Jérémie, gros consommateur de mémoire et de calcul (voir
  [RESSOURCES.md](RESSOURCES.md)). Il démarre arrêté.

Les systèmes sont aussi les programmes du module de ressources : leur état marche / arrêt est
unique. Remettre un système sous tension exige donc la mémoire qu'il occupe ; le refus est motivé.

La commande `energie economie` coupe ceux qui ne travaillent pas : elle épargne un balayage ou un
transfert en cours.

Couper un système essentiel (noyau, Lyokoguerriers, véhicules, RVLP) est refusé.

**Délestage automatique** : quand la réserve est vide et la demande supérieure à la production,
le SuperCalculateur coupe un élément par pas, dans cet ordre :

1. l'atelier ;
2. le superscan ;
3. l'holomap ;
4. la veille des scanners (sauf procédure en cours) ;
5. les véhicules vides ;
6. les véhicules occupés dont l'équipage peut descendre sans risque.

Un équipage au-dessus de la mer numérique n'est jamais largué. Dans ce cas, le déficit résiduel
est simplement non couvert : la réserve reste à 0.

**Fonctions toujours garanties**, même scanners coupés et réserve vide :

- le noyau ;
- le maintien des Lyokoguerriers sur Lyoko ;
- la **dévirtualisation de sécurité**, qui n'a pas de coût, et le retour dans les scanners ;
- le RVLP d'urgence.

## Pupitre

| Commande | Effet |
|---|---|
| `energie` (`energie etat`) | rapport : réserve, autonomie, production, consommation, bilan, détail et cumul par système |
| `energie couper <système>` | met hors tension `holomap`, `superscan`, `scanners` ou `atelier` |
| `energie activer <système>` | remet sous tension |
| `energie economie` | coupe tous les systèmes non essentiels inutilisés |
| `aide energie` | aide et coûts ponctuels |

Le panneau ÉNERGIE, en bas à droite, affiche :

- la réserve en kJ, avec sa jauge et son pourcentage ;
- la production, la consommation et le bilan ;
- l'autonomie restante ou le temps de recharge ;
- la charge de chaque système, coupé ou non, avec les systèmes essentiels marqués ;
- la ligne d'alerte : basse, critique, délestage, ou systèmes hors tension.

Le panneau de surveillance indique si le superscan est hors tension.

## Hors périmètre

Ne sont pas modélisés pour l'instant : les pannes matérielles, le sabotage énergétique par XANA
et les composants physiques du SuperCalculateur.
