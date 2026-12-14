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
    Virtualized,
    // --- Véhicules ({cible} = nom du véhicule, {nom} = coéquipier concerné) ---
    VehicleReady,       // son véhicule vient d'être virtualisé à côté de lui
    VehicleBoard,       // embarque
    VehicleLeave,       // débarque
    VehicleUnreachable, // véhicule hors d'atteinte (vide, trop haut, autre territoire...)
    VehicleFull,        // plus de place à bord
    NoGround,           // refuse de débarquer au-dessus du vide
    NotPilot,           // passager à qui l'on demande de piloter
    AskVehicle,         // demande un véhicule (long trajet...)
    VehicleDamaged,     // véhicule fortement endommagé
    VehicleDestroyed,   // véhicule détruit sous lui
    Falling,            // chute vers la mer numérique
    AbilityBlocked,     // capacité incompatible avec le véhicule
    TakeControls,       // le passager reprend les commandes
    // --- Comportements suspects de XANA, tels que les Lyokoguerriers les observent ---
    SpotGathering,      // des monstres se regroupent
    SpotAmbush,         // des monstres immobiles guettent près du passage
    SpotEncircle,       // des monstres l'entourent
    SpotChange          // les monstres changent brusquement de comportement
};

// Renvoie une réplique (vide si le personnage n'a rien à dire pour cet événement).
std::string voiceLine(Hero h, VoiceEvent e, Rng& rng);
