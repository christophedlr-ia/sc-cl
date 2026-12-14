#pragma once

#include "Util.hpp"

#include <string>

// Répliques des Lyokoguerriers (textes originaux écrits pour ce jeu).
// Les marqueurs {nom} (coéquipier concerné) et {cible} (monstre) sont remplacés à l'exécution.

enum class Hero
{
    Aelita,
    Ulrich,
    Yumi,
    Odd
};

enum class VoiceEvent
{
    AckMove,
    AckTower,
    AckAttack,
    AckEscort,
    AckDefend,
    AckRetreat,
    AckAuto,
    Arrived,
    Unreachable,     // case dans la mer numérique / sans chemin
    WrongSector,     // cible sur un autre territoire
    AlreadyThere,
    RiskySelf,       // l'ordre est dangereux, mais on y va
    WarnRisky,       // un coéquipier proteste ({nom} = celui qu'on envoie au casse-pipe)
    WarnAelitaAttack,// un coéquipier proteste : Aelita envoyée au combat
    WarnAbandon,     // repli général alors qu'Aelita est exposée
    AelitaAttack,    // réaction d'Aelita à qui l'on demande de se battre
    Ability,
    AbilityNotReady,
    LowLp,
    Devirtualized,
    Kill,
    TargetGone,
    TowerEntered,
    WrongTower,
    Virtualized
};

// Renvoie une réplique (vide si le personnage n'a rien à dire pour cet événement).
std::string voiceLine(Hero h, VoiceEvent e, Rng& rng);
