# Lot E0-13 : menu de test (débogage)

**Tout ce lot est une Proposition** : le GDD v0.10 ne parle pas d'un menu de test. Il sert à essayer vite
la slice (outils, économie, Soleil, coop) sans jouer deux heures. Il n'existe pas dans un build Shipping.

## Ouvrir le menu

- **F7** ouvre et ferme (F4 est pris par le HUD de mesure du POC, Tab par la visière, F1 à F5 par les
  modes de vue de développement d'Unreal). Échap ferme aussi.
- Flèches haut/bas (PageUp/PageDown par 8) pour choisir une ligne, gauche/droite pour changer une valeur,
  Entrée ou Espace pour lancer. La souris marche aussi (clic sur la ligne, clic sur ‹ ›).
- Menu ouvert, le jeu ne reçoit plus le clavier (pas de nettoyage ni de pas par erreur).
- Désactiver le menu dans un build de dev : `-PanNoDevMenu`.

## Réglages (en tête du menu)

Demande d'Adrien : « surtout un menu pour que je puisse faire des réglages », au lieu d'un .bat par option.
Gauche / droite change la valeur **tout de suite** ; **Entrée remet le défaut** de la ligne ; une ligne
changée est marquée ●. Deux lignes remettent tout par défaut (ta machine, ou la partie).

| Groupe | Réglages | Portée |
|---|---|---|
| Sol nettoyé | profondeur du creusé (0 à 10 cm), relief oui / non, clarté du fond, texture sale gardée, teinte froid ↔ chaud, sol nettoyé vu de loin | ta machine |
| Geste de la brosse | largeur minimale du trait (MinWidthMm), angle qui coupe le trait (BendDeg) | la partie |
| Écarts au réel (GDD §6, 0 = réel) | Terre plus grande, étoiles plus visibles, couleurs du sol accentuées, poussière plus visible | la partie |
| Lumière | exposition, exposition de nuit, ombres débouchées | ta machine |
| Commandes et affichage | sensibilité de la souris, finesse du relief lointain (Cesium) | ta machine |

- **Défaut** = la valeur que le jeu avait avant que le menu y touche, lue sur la cible (options de lancement
  comprises). Le menu n'écrit que ce que tu as changé.
- **Sauvegarde** : `Saved/Panselinos/Reglages.txt`, une ligne `id=valeur` par réglage changé (jamais dans
  Config/). Si le POC change un défaut, il s'applique à tous ceux qui n'y ont pas touché. Au lancement, un
  message dit combien de valeurs ont été relues.
- **Essais automatiques** : avec `-RenderOffscreen`, le fichier est ignoré (les mesures ne dépendent pas de
  tes réglages) ; `-PanReglages` le force, `-PanNoReglages` le coupe toujours.
- **Coop** : « la partie » appartient à l'hôte, comme le GDD §6 le veut pour les écarts au réel (« identiques
  pour tous les joueurs »). Un client qui en change un l'envoie à l'hôte, qui renvoie la liste complète à
  tout le monde. « Ta machine » ne sort jamais de ta machine.
- **Cible absente** : la ligne est grisée, « en attente », avec le lot qui doit la fournir (voir
  INTEGRATION.md). Le menu compile sans elles.

## Le reste du menu (7 sections)

| Section | Lignes |
|---|---|
| Économie | +10 000 CA, +100 000 CA, +100 PC, +1 Dossier, fonds à volonté, acheter un nœud de la Matrice (prérequis et fonds compris), tout acheter, débloquer l'autolaveuse |
| Outils | équiper un outil, aperçu de l'autolaveuse ou du rover balayeur (ère 1), remplir, vider, réserve sans fin |
| Déplacement | aller vers (chantier, LM, Little West, dépôts, objets d'Apollo 11, bord de la slice…), vitesse à pied ×1 à ×30, vitesse en vol ×1 à ×20, passer à pied ou en vol |
| Soleil | heure lunaire, préréglages (lever, rasant du matin, matin, midi, rasant du soir, nuit), course accélérée ×60 à ×86 400 |
| Rendu | collisions, i/s, temps de trame, fil de fer, HUD de mesure, et une bascule par variable de console `pan.*` qu'un lot déclare |
| Sol | remettre à neuf le sol dans 10 m ou 30 m |
| Coop | lancer un 2e joueur local (fenêtre 960×540, ou caché en `-RenderOffscreen`) |

## Choix (tous Proposition)

- **Tout ce qui touche à l'état partagé passe par l'hôte.** Un acteur relais par joueur (répliqué au seul
  propriétaire, deux RPC fiables) porte des commandes encodées par le cœur. L'hôte les exécute avec les
  vraies autorités : les crédits sont une vraie vente au dépôt, les points une vraie certification, les achats
  de vrais achats. Les miroirs des clients restent donc identiques à l'hôte (vérifié par `test_devmenu_coop`).
  Le protocole de la coop (E0-10) n'est pas touché.
- **Ce qui est local reste local** : vitesse, Soleil, rendu, téléportation (le déplacement est déjà décidé
  par le client dans le POC).
- **L'autolaveuse est un aperçu** : l'aspirateur prend sa largeur et sa vitesse (1,5 m, 2 m/s ; rover
  3 m, 4 m/s). Ce n'est pas un véhicule. Les valeurs sont des Propositions en attendant l'ère 1.
- **Les crédits demandés** sont vendus en poussière brute au prix du catalogue, arrondis au gramme supérieur :
  le solde peut dépasser la demande de quelques CA.
- **Fonds à volonté** maintient au moins 1 000 000 CA et 10 000 PC.

## Limites connues

- **Sol à neuf en coop** : la tuile est remise à neuf sur l'hôte. Un client garde l'ancienne image d'une
  tuile tant que personne ne repasse dessus (la coop ne contrôle que les tuiles marquées sales par un
  passage). Les m² déjà comptés restent comptés. Le menu l'écrit dans sa ligne d'état. Correction possible :
  `HostSession::MarkTilesDirty` (demande au fil POC, voir INTEGRATION.md).
- **Réserves** : faute d'identifiant coop accessible depuis le menu, remplir, vider et sans fin agissent
  sur toute l'équipe.
- **Soleil** : chaque machine a le sien. Deux joueurs peuvent voir deux heures différentes.
- **Télémétrie** : les ventes et achats du menu entrent dans le journal comme les vrais. Une session de
  playtest où le menu a servi n'est pas une mesure.
- **Clients de confiance** : l'hôte accepte toute commande valide d'un client. C'est voulu pour un outil
  de dev entre amis, pas pour un serveur public.

## Tests hors moteur

```
cmake -S tools/devmenu -B build/devmenu && cmake --build build/devmenu && ctest --test-dir build/devmenu
```

- `devmenu_coeur` : 158 vérifications (paquets, bornes, économie, réserves, masque, Soleil, points, modèle).
  `EMPREINTE devmenu_hote=dc8674f180e4568f` (g++ C++17, clang C++20, clang fast-math).
- `devmenu_reglages` : 64 vérifications (liste, bornes, fichier abîmé, liste de l'hôte, lignes du menu).
  `EMPREINTE devmenu_reglages=b2e8aca50cdb4882` (change quand la liste des réglages change).
- `devmenu_coop` : hôte et 2 clients simulés avec le monde de `tools/coop`.
  `EMPREINTE devmenu_coop=50638bdc2c96fbab` sur main, `7f690d6dc16f329b` avec les règles coop de la PR 15
  (integ/cleanfeel). Elle suit les cœurs E0-1, E0-3 et E0-10 : pas de référence fixe.
- MSVC : `tools/devmenu/check_msvc.ps1` (à lancer sur le PC).
