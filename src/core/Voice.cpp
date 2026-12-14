#include "Voice.hpp"

#include <map>
#include <utility>
#include <vector>

namespace
{
using Lines = std::vector<std::string>;
using Table = std::map<VoiceEvent, Lines>;

const Table& aelita()
{
    static const Table t = {
        {VoiceEvent::AckMove, {"J'y vais.", "D'accord, je me déplace.", "Bien reçu, Jérémie."}},
        {VoiceEvent::AckTower, {"Je file vers la tour.", "En route pour la tour !"}},
        {VoiceEvent::AckAttack, {"Je vais essayer...", "Champ d'énergie prêt."}},
        {VoiceEvent::AckEscort, {"Je reste près de {nom}.", "Je suis {nom}."}},
        {VoiceEvent::AckDefend, {"Je tiens ma position.", "Je ne bouge plus."}},
        {VoiceEvent::AckRetreat, {"Je me replie !", "Je recule."}},
        {VoiceEvent::AckAuto, {"Je me débrouille.", "Compris, je fais au mieux."}},
        {VoiceEvent::Arrived, {"Je suis en position.", "C'est bon, j'y suis."}},
        {VoiceEvent::Unreachable, {"Impossible, il n'y a que le vide par là !", "Aucun passage, Jérémie."}},
        {VoiceEvent::WrongSector, {"Ce n'est pas sur ce territoire !"}},
        {VoiceEvent::AlreadyThere, {"J'y suis déjà."}},
        {VoiceEvent::RiskySelf, {"Ça ne me rassure pas du tout...", "J'espère que tu sais ce que tu fais."}},
        {VoiceEvent::AelitaAttack, {"Moi ? En première ligne ? Si tu le dis...", "Je ne suis pas faite pour ça, mais bon."}},
        {VoiceEvent::Ability, {"Ailes activées !", "Je décolle !"}},
        {VoiceEvent::AbilityNotReady, {"Mes ailes ne sont pas encore rechargées."}},
        {VoiceEvent::LowLp, {"Jérémie, je ne tiendrai plus longtemps !", "Il me reste très peu de points de vie !"}},
        {VoiceEvent::Devirtualized, {"Désolée...", "Je n'ai pas pu..."}},
        {VoiceEvent::Kill, {"Et un de moins.", "Touché !"}},
        {VoiceEvent::TargetGone, {"Ma cible a disparu."}},
        {VoiceEvent::TowerEntered, {"Je suis dans la tour.", "J'entre dans la tour."}},
        {VoiceEvent::WrongTower, {"Cette tour n'est pas activée, Jérémie."}},
        {VoiceEvent::Virtualized, {"Bien arrivée.", "Je suis sur Lyoko."}},
        {VoiceEvent::VehicleReady, {"Merci, Jérémie !", "Le {cible} est là, parfait."}},
        {VoiceEvent::VehicleBoard, {"Je monte !", "C'est bon, je suis à bord.", "Je m'accroche."}},
        {VoiceEvent::VehicleLeave, {"Je descends ici.", "Merci pour la balade."}},
        {VoiceEvent::VehicleUnreachable, {"Je ne peux pas l'atteindre d'ici.", "Il est trop loin, ou trop haut pour moi."}},
        {VoiceEvent::VehicleFull, {"Il n'y a plus de place pour moi."}},
        {VoiceEvent::NoGround, {"Descendre ici ? Il n'y a que la mer numérique en dessous !"}},
        {VoiceEvent::NotPilot, {"Je ne suis que passagère, demande au pilote.", "Ce n'est pas moi qui conduis !"}},
        {VoiceEvent::AskVehicle, {"La tour est loin... quelqu'un pourrait m'emmener ?", "Jérémie, un véhicule nous ferait gagner du temps."}},
        {VoiceEvent::VehicleDamaged, {"Le {cible} ne va pas tenir longtemps !"}},
        {VoiceEvent::VehicleDestroyed, {"Le véhicule a lâché !", "Oh non, on n'a plus de véhicule !"}},
        {VoiceEvent::Falling, {"Je tombe !", "Jérémie, je tombe !"}},
        {VoiceEvent::AbilityBlocked, {"Je ne peux pas déployer mes ailes à bord."}},
        {VoiceEvent::TakeControls, {"Je prends les commandes. Je vais essayer.", "Bon... c'est moi qui pilote."}},
        {VoiceEvent::SpotGathering, {"Jérémie, les monstres se regroupent par ici. Ça sent le coup monté.", "Ils se rassemblent... je n'aime pas ça."}},
        {VoiceEvent::SpotAmbush, {"Il y a des monstres immobiles le long du passage. On dirait qu'ils nous attendent.", "Attention, je crois qu'ils nous guettent."}},
        {VoiceEvent::SpotEncircle, {"Ils arrivent de tous les côtés !", "Jérémie, ils essaient de m'encercler !"}},
        {VoiceEvent::SpotChange, {"Les monstres ne se comportent plus pareil, Jérémie.", "Tiens... ils ont changé de tactique."}},
    };
    return t;
}

const Table& ulrich()
{
    static const Table t = {
        {VoiceEvent::AckMove, {"Ok.", "J'y vais.", "Compris."}},
        {VoiceEvent::AckTower, {"Direction la tour.", "Je fonce vers la tour."}},
        {VoiceEvent::AckAttack, {"Je m'occupe du {cible}.", "Il est pour moi.", "Laisse-le-moi."}},
        {VoiceEvent::AckEscort, {"Je couvre {nom}.", "Personne ne touchera à {nom}."}},
        {VoiceEvent::AckDefend, {"Rien ne passera.", "Je garde la position."}},
        {VoiceEvent::AckRetreat, {"Repli. Ça ne me plaît pas.", "Je recule, mais c'est bien parce que tu insistes."}},
        {VoiceEvent::AckAuto, {"Je gère.", "Laisse-moi faire."}},
        {VoiceEvent::Arrived, {"En place.", "J'y suis."}},
        {VoiceEvent::Unreachable, {"Tu veux que je saute dans le vide ? Non merci.", "Y a pas de chemin, Jérémie."}},
        {VoiceEvent::WrongSector, {"Il n'est même pas sur ce territoire !"}},
        {VoiceEvent::AlreadyThere, {"Je suis déjà là, Jérémie."}},
        {VoiceEvent::RiskySelf, {"C'est risqué, mais j'y vais.", "Si je me fais dévirtualiser, ce sera ta faute."}},
        {VoiceEvent::WarnRisky, {"Jérémie, tu envoies {nom} au casse-pipe là !", "Attends, {nom} ne tiendra jamais seul là-bas !"}},
        {VoiceEvent::WarnAelitaAttack, {"Aelita au combat ? Mais c'est elle qui doit désactiver la tour !", "Jérémie, si on perd Aelita, on perd tout !"}},
        {VoiceEvent::WarnAbandon, {"On ne peut pas laisser Aelita toute seule face aux monstres !"}},
        {VoiceEvent::Ability, {"Supersprint !", "Accroche-toi, ça va aller vite."}},
        {VoiceEvent::AbilityNotReady, {"Pas encore, faut que je récupère."}},
        {VoiceEvent::LowLp, {"Je commence à fatiguer...", "Plus beaucoup de points de vie, là."}},
        {VoiceEvent::Devirtualized, {"Raté... je suis dehors.", "Grr, dévirtualisé."}},
        {VoiceEvent::Kill, {"Au suivant.", "Trop facile.", "Un de moins."}},
        {VoiceEvent::TargetGone, {"Il a disparu.", "Plus de cible."}},
        {VoiceEvent::Virtualized, {"Prêt.", "C'est parti."}},
        {VoiceEvent::VehicleReady, {"Enfin ! Je l'attendais, celle-là.", "Mon {cible}. Là, on va pouvoir rigoler."}},
        {VoiceEvent::VehicleBoard, {"En selle.", "C'est parti.", "Je monte."}},
        {VoiceEvent::VehicleLeave, {"Je continue à pied.", "Pied à terre."}},
        {VoiceEvent::VehicleUnreachable, {"Je ne peux pas l'atteindre d'ici, Jérémie.", "Il est hors de portée."}},
        {VoiceEvent::VehicleFull, {"C'est complet là-dessus."}},
        {VoiceEvent::NoGround, {"Descendre là ? Y a que du vide, Jérémie."}},
        {VoiceEvent::NotPilot, {"Je ne suis pas aux commandes, là."}},
        {VoiceEvent::AskVehicle, {"C'est loin. Tu me virtualises l'Overbike ?", "Jérémie, l'Overbike, ce serait pas du luxe."}},
        {VoiceEvent::VehicleDamaged, {"Le {cible} en prend plein la carrosserie, Jérémie !", "Mon {cible} ne tiendra plus longtemps !"}},
        {VoiceEvent::VehicleDestroyed, {"Ils m'ont eu le {cible} !", "Plus de véhicule. Bon, à pied alors."}},
        {VoiceEvent::Falling, {"Je tombe !"}},
        {VoiceEvent::AbilityBlocked, {"Le Supersprint, à moto ? Ça ne sert à rien."}},
        {VoiceEvent::TakeControls, {"Je prends le volant."}},
        {VoiceEvent::SpotGathering, {"Ils se regroupent. Ils préparent quelque chose.", "Regarde-moi ce rassemblement..."}},
        {VoiceEvent::SpotAmbush, {"Des monstres planqués près du chemin. Classique.", "Ça sent l'embuscade, Jérémie."}},
        {VoiceEvent::SpotEncircle, {"Ils veulent m'encercler. Qu'ils essaient.", "Ils sont partout autour de moi !"}},
        {VoiceEvent::SpotChange, {"Ils ont changé de méthode.", "Quelque chose a changé dans leur façon de bouger."}},
    };
    return t;
}

const Table& yumi()
{
    static const Table t = {
        {VoiceEvent::AckMove, {"J'y vais.", "D'accord.", "Bien reçu."}},
        {VoiceEvent::AckTower, {"Je me dirige vers la tour."}},
        {VoiceEvent::AckAttack, {"Je m'occupe du {cible}.", "Mes éventails sont prêts."}},
        {VoiceEvent::AckEscort, {"Je reste avec {nom}.", "Je protège {nom}."}},
        {VoiceEvent::AckDefend, {"Je tiens la position.", "Je surveille le secteur."}},
        {VoiceEvent::AckRetreat, {"Je me replie.", "Repli, d'accord."}},
        {VoiceEvent::AckAuto, {"Je m'adapte.", "Je fais au mieux."}},
        {VoiceEvent::Arrived, {"Je suis en position.", "C'est bon."}},
        {VoiceEvent::Unreachable, {"Jérémie, c'est la mer numérique, là. On n'en revient pas.", "Il n'y a aucun chemin."}},
        {VoiceEvent::WrongSector, {"Ce n'est pas sur notre territoire."}},
        {VoiceEvent::AlreadyThere, {"J'y suis déjà."}},
        {VoiceEvent::RiskySelf, {"Ce n'est pas très prudent...", "Je n'aime pas ça du tout."}},
        {VoiceEvent::WarnRisky, {"Jérémie, réfléchis : {nom} va se faire dévirtualiser !", "C'est du suicide pour {nom}, là !"}},
        {VoiceEvent::WarnAelitaAttack, {"Tu es sérieux ? Aelita doit rester à l'abri !", "Non, Jérémie. Aelita n'a rien à faire en première ligne."}},
        {VoiceEvent::WarnAbandon, {"Et Aelita ? On ne va pas la laisser seule !"}},
        {VoiceEvent::Ability, {"Télékinésie !", "Reculez !"}},
        {VoiceEvent::AbilityNotReady, {"Je dois me concentrer encore un peu."}},
        {VoiceEvent::LowLp, {"Je suis touchée, je ne tiendrai plus longtemps.", "Mes points de vie sont au plus bas."}},
        {VoiceEvent::Devirtualized, {"Je suis dévirtualisée...", "Désolée, je suis hors jeu."}},
        {VoiceEvent::Kill, {"Un de moins.", "Bien visé."}},
        {VoiceEvent::TargetGone, {"Il n'est plus là."}},
        {VoiceEvent::Virtualized, {"Je suis là.", "Prête."}},
        {VoiceEvent::VehicleReady, {"L'{cible} est prêt. Merci, Jérémie.", "Parfait, je décolle quand tu veux."}},
        {VoiceEvent::VehicleBoard, {"Je monte à bord.", "C'est bon, je suis à bord.", "On décolle."}},
        {VoiceEvent::VehicleLeave, {"Je descends.", "Je continue à pied."}},
        {VoiceEvent::VehicleUnreachable, {"Je ne peux pas l'atteindre d'ici.", "Il est trop loin, Jérémie."}},
        {VoiceEvent::VehicleFull, {"Il n'y a plus de place, Jérémie."}},
        {VoiceEvent::NoGround, {"Pas question de sauter ici, il n'y a rien en dessous."}},
        {VoiceEvent::NotPilot, {"Je ne pilote pas, là."}},
        {VoiceEvent::AskVehicle, {"Jérémie, l'Overwing nous ferait gagner du temps.", "C'est loin à pied. Tu peux m'envoyer l'Overwing ?"}},
        {VoiceEvent::VehicleDamaged, {"L'{cible} est très abîmé, Jérémie !", "Encore un tir et l'{cible} lâche !"}},
        {VoiceEvent::VehicleDestroyed, {"L'{cible} est détruit !", "On a perdu l'{cible} !"}},
        {VoiceEvent::Falling, {"Je tombe !"}},
        {VoiceEvent::AbilityBlocked, {"Je ne peux pas me concentrer en pilotant."}},
        {VoiceEvent::TakeControls, {"Je prends les commandes."}},
        {VoiceEvent::SpotGathering, {"Les monstres se rassemblent, Jérémie. Méfiance.", "Ils se regroupent là-bas."}},
        {VoiceEvent::SpotAmbush, {"Ils attendent, cachés. C'est un piège.", "Des monstres en embuscade devant nous."}},
        {VoiceEvent::SpotEncircle, {"On est en train de se faire encercler !", "Ils se referment autour de moi."}},
        {VoiceEvent::SpotChange, {"Ils ont modifié leur manœuvre.", "XANA a changé ses plans, on dirait."}},
    };
    return t;
}

const Table& odd()
{
    static const Table t = {
        {VoiceEvent::AckMove, {"Ok chef !", "J'y cours. Enfin, j'y marche.", "Tout de suite, mon général !", "Je fonce, mais je réclame une pause goûter après."}},
        {VoiceEvent::AckTower, {"Visite guidée de la tour, c'est parti !", "Une tour ? Encore ? On en a vu mille."}},
        {VoiceEvent::AckAttack, {"Le {cible} va goûter à mes flèches laser !", "Un {cible} ? Pas de problème, j'en mange trois au petit-déj.", "Viens par là, mon gros {cible}..."}},
        {VoiceEvent::AckEscort, {"Garde du corps de {nom}, c'est payé combien ?", "Je colle {nom} comme un chewing-gum."}},
        {VoiceEvent::AckDefend, {"Je campe ici. Quelqu'un a des chips ?", "Personne ne passe. Sauf peut-être un monstre très poli."}},
        {VoiceEvent::AckRetreat, {"Repli stratégique ! Ça veut dire « on court », c'est ça ?", "Je recule, mais avec classe."}},
        {VoiceEvent::AckAuto, {"Mode improvisation : mon préféré.", "Laisse faire le génie."}},
        {VoiceEvent::Arrived, {"Arrivé ! Je mérite une médaille.", "J'y suis. C'est joli, mais un peu vide."}},
        {VoiceEvent::Unreachable, {"Tu veux que je nage dans la mer numérique ? J'ai pas mon maillot !", "Euh, Jérémie, y a rien par là. Même pas un sol."}},
        {VoiceEvent::WrongSector, {"Il est même pas sur notre territoire, ton truc !"}},
        {VoiceEvent::AlreadyThere, {"J'y suis déjà, Einstein."}},
        {VoiceEvent::RiskySelf, {"Super, une mission suicide. Mon passe-temps préféré.", "Si je reviens, je veux une double ration de purée."}},
        {VoiceEvent::WarnRisky, {"Hé, Jérémie, {nom} va finir en confettis numériques là !"}},
        {VoiceEvent::WarnAelitaAttack, {"Aelita au combat ? Et la tour, elle se désactive toute seule ?"}},
        {VoiceEvent::WarnAbandon, {"Euh... et Aelita, on la laisse en pique-nique avec les monstres ?"}},
        {VoiceEvent::Ability, {"Bouclier ! Essayez de me toucher, pour voir.", "Bouclier activé. Je suis invincible ! Enfin, cinq secondes."}},
        {VoiceEvent::AbilityNotReady, {"Mon bouclier recharge, faut patienter.", "Pas encore, il est en pause café."}},
        {VoiceEvent::LowLp, {"Aïe aïe aïe, je suis en mode brochette là !", "Plus beaucoup de vie, Jérémie. Genre, vraiment."}},
        {VoiceEvent::Devirtualized, {"Bon ben... je vais vous attendre au chaud.", "Retour au scanner. Quelqu'un a vu mon goûter ?"}},
        {VoiceEvent::Kill, {"Et un de moins ! Qui c'est le meilleur ?", "Boum ! En plein dans le mille.", "Trop fort. Je sais."}},
        {VoiceEvent::TargetGone, {"Il s'est enfui. Normal, il a vu qui j'étais."}},
        {VoiceEvent::Virtualized, {"Le beau gosse est arrivé.", "Me voilà ! Vous pouvez applaudir."}},
        {VoiceEvent::VehicleReady, {"Mon {cible} ! Tu m'as manqué, mon pote.", "Livraison express ! Merci Einstein.", "Le roi de la glisse est de retour."}},
        {VoiceEvent::VehicleBoard, {"Accrochez vos ceintures. Ah non, y en a pas.", "Je monte. Prochain arrêt : la victoire !", "En voiture ! Enfin, en planche."}},
        {VoiceEvent::VehicleLeave, {"Terminus, tout le monde descend.", "Je pose le pied. Pas mal, le parking."}},
        {VoiceEvent::VehicleUnreachable, {"Tu veux que je l'attrape au lasso ? Il est trop loin !", "Il est où, là ? Je ne peux pas l'atteindre."}},
        {VoiceEvent::VehicleFull, {"C'est complet ! Même pour un chat."}},
        {VoiceEvent::NoGround, {"Sauter là ? Je sais pas nager dans la mer numérique, moi !", "Non merci, j'ai déjà fait le plein de vide aujourd'hui."}},
        {VoiceEvent::NotPilot, {"Je suis juste passager, moi. Je profite de la vue."}},
        {VoiceEvent::AskVehicle, {"C'est loin ! On pourrait pas avoir l'Overboard ? Mes pattes fatiguent.", "Einstein, un petit Overboard pour le chat ?"}},
        {VoiceEvent::VehicleDamaged, {"L'{cible} fait un bruit bizarre... c'est normal ?", "Jérémie, mon {cible} a besoin d'un garagiste !"}},
        {VoiceEvent::VehicleDestroyed, {"Mon {cible} ! Il était même pas assuré !", "Adieu, planche chérie..."}},
        {VoiceEvent::Falling, {"Aaaaah ! Les chats retombent toujours sur leurs pattes, hein ?", "Je toooombe !"}},
        {VoiceEvent::AbilityBlocked, {"Je peux pas faire ça en surfant, je suis doué mais pas à ce point."}},
        {VoiceEvent::TakeControls, {"C'est moi le pilote ! Tout le monde s'accroche."}},
        {VoiceEvent::SpotGathering, {"Réunion de famille chez les monstres. On n'est pas invités, j'espère ?", "Ils se rassemblent, c'est louche."}},
        {VoiceEvent::SpotAmbush, {"Des monstres qui ne bougent pas ? Ils jouent à cache-cache avec nous.", "Je parie qu'ils nous tendent un piège."}},
        {VoiceEvent::SpotEncircle, {"Euh... ils sont devant, derrière, à gauche, à droite...", "Encerclé ! Super..."}},
        {VoiceEvent::SpotChange, {"Ils ont changé de stratégie, ces bestioles.", "Bizarre, ils ne font plus pareil."}},
    };
    return t;
}
} // namespace

std::string voiceLine(Hero h, VoiceEvent e, Rng& rng)
{
    const Table* table = nullptr;
    switch (h)
    {
        case Hero::Aelita: table = &aelita(); break;
        case Hero::Ulrich: table = &ulrich(); break;
        case Hero::Yumi: table = &yumi(); break;
        case Hero::Odd: table = &odd(); break;
    }
    const auto it = table->find(e);
    if (it == table->end() || it->second.empty())
        return {};
    return rng.pick(it->second);
}
