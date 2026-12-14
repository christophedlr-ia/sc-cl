# SC-CL — Pupitre du SuperCalculateur

Simulation (fan-made, non officielle) du pupitre de contrôle du SuperCalculateur inspiré de la série *Code Lyoko*,
écrite en C++20 avec **SFML 3.1**. Tous les graphismes sont générés procéduralement.

## Fonctionnalités
- Quatre territoires générés procéduralement (Forêt, Montagne, Désert, Banquise) avec leurs tours.
- Virtualisation / dévirtualisation des Lyokoguerriers via trois scanners (transfert → scanner → virtualisation).
- Attaques régulières de XANA sur un territoire aléatoire, avec conséquences dans le monde réel.
- XANA stratège : il analyse la situation (répartition, santé, escorte d'Aelita, véhicules, ses forces),
  choisit une stratégie (défense de la tour, embuscade, diversion, encerclement, concentration, interception,
  repli), répartit des rôles entre ses monstres selon leur type, en change si elle échoue et se souvient des
  habitudes du joueur. Ses intentions restent cachées ; les Lyokoguerriers signalent ce qu'ils observent.
  Diagnostic de développement : `--diag` ou `xana diag`. Voir [docs/XANA.md](docs/XANA.md).
- Superscan pour localiser la tour activée ; code Lyoko d'Aelita ; retour vers le passé.
- **Jouez Jérémie** : sélection des Lyokoguerriers, ordres de déplacement (coordonnées, tour), d'attaque,
  d'escorte, de défense et de repli, capacités spéciales, comportement autonome sans ordre.
- Les personnages réagissent : accusés de réception, refus (« sauter dans la mer numérique ? »),
  et mises en garde de Yumi ou Ulrich quand un ordre envoie quelqu'un au casse-pipe.
- Itinéraires, destinations et cibles affichés sur la carte ; bulles de dialogue.
- Énergie du SuperCalculateur : réserve, production, consommation par système, coûts ponctuels
  (virtualisation, véhicules, superscan, RVLP), alertes, mode économie et délestage.
  Commandes : `energie`, `energie couper|activer <système>`, `energie economie`, `aide energie`.
  Voir [docs/ENERGIE.md](docs/ENERGIE.md).
- Ressources informatiques : mémoire vive (noyau, Lyoko, programmes) et puissance de calcul répartie
  par priorité ; refus motivés quand la mémoire manque (un transfert attend qu'on arrête l'atelier),
  ralentissement des programmes non prioritaires, minimum garanti, fonctions de sécurité préservées.
  Commandes : `ressources`, `ressources arreter|lancer <programme>`, `ressources priorite <programme>
  <haute|normale|basse>`, `ressources liberer`, `aide ressources`. Voir [docs/RESSOURCES.md](docs/RESSOURCES.md).
- Véhicules (Overbike, Overboard, Overwing) : virtualisation depuis le pupitre, embarquement / débarquement,
  pilotage, vol au-dessus du vide et des obstacles, combats, destruction et chutes, Aelita passagère.
  Commandes : `vehicule`, `<v> etat`, `<noms> embarque [<v>]`, `debarque`, `aide vehicules`.
  Voir [docs/VEHICULES.md](docs/VEHICULES.md).
- Modèle spatial 3D des territoires (plateformes, relief, obstacles, plusieurs niveaux) avec navigation
  et caméras (vue de dessus, libre, subjective), prêt pour un futur rendu 3D : la carte 2D en est
  une projection. Voir [docs/ARCHITECTURE-3D.md](docs/ARCHITECTURE-3D.md).

## Compilation
```sh
cmake -S . -B build
cmake --build build -j4
./build/sc-cl          # le jeu
./build/sc_tests       # tests unitaires (sans SFML)
```
SFML 3.1 et doctest sont téléchargés automatiquement (FetchContent). Il faut les en-têtes X11/OpenGL/udev habituels.

Options : `--seed N`, `--script "t:commande;…"`, `--screenshot fichier.png --duration S` (capture hors écran),
`--diag` (affiche les décisions de XANA : rôles des monstres et stratégie, pour le développement).

## Commandes du pupitre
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
| `vehicule [<v> [nom]]` | état des véhicules / virtualise `<v>` près de `<nom>` |
| `<v> etat`, `<v> devirtualiser`, `<v> va <x> <y>`, `<v> debarque` | état, retrait, ordre au pilote, équipage à terre |
| `<noms> embarque [<v>]`, `<noms> debarque` | monter / descendre (`aide vehicules`) |
| `energie [etat]`, `energie couper\|activer <système>`, `energie economie` | énergie (`aide energie`) |
| `ressources [etat]`, `ressources arreter\|lancer <prog>`, `ressources priorite <prog> <niveau>`, `ressources liberer` | mémoire et calcul (`aide ressources`) |

## Ordres tactiques (`aide ordres`)
| Ordre | Effet |
|---|---|
| `ulrich yumi` / `tous` | sélectionne |
| `<noms> va <x> <y>` / `va tour <n>` | déplacement |
| `<noms> attaque [#id\|type]` | attaque (le plus proche par défaut) |
| `<noms> escorte <nom>` | suit et protège |
| `<noms> defends [tour <n>\|<x> <y>]` | tient une position |
| `<noms> repli` | retour au point d'arrivée sans combattre |
| `<noms> pouvoir` | capacité spéciale |
| `<noms> auto` | comportement autonome |

Souris : clic gauche pour sélectionner (Maj : ajouter), clic droit pour un ordre contextuel (monstre → attaque,
tour → y aller, coéquipier → escorte, sol → déplacement ; Maj+clic droit → défendre). Ctrl+1..4, Ctrl+A, F5, Échap.
