# Format du journal de session (télémétrie, lot E0-11), version 1

Un fichier par machine et par partie : `PanselinosPOC/Saved/Telemetry/session_<AAAAMMJJ-HHMMSS>_<pid>.jsonl`, une ligne JSON par fait (JSON Lines, UTF-8). Écrit par `Pan::Telemetry::SessionRecorder` (`Public/Telemetry/PanTelemetry.h`), lu par `tools/playtest/rapport_session.py`.

Le journal ne contient aucun nom de personne, aucun chemin de fichier, aucun réglage du moteur, et jamais le jeton Cesium.

Toute ligne porte `tr` (temps réel en ms depuis le début de la session sur cette machine) et `ev` (sa nature).

| `ev` | Quand | Autres champs |
|---|---|---|
| `entete` | première ligne | `format` (1), `contrats` (version des contrats E0-0), `session` (clé de partie, la même sur toutes les machines), `debut_utc`, `build`, `carte`, `joueur_local` (PlayerId), `hote` (booléen), `joueurs` (au départ), `reglages` (seuils d'activité) |
| nom d'un événement de jeu | chaque événement du bus (contrat 6), avec son nom stable de `kGameEventInfos` : `premier_m2`, `palier_surface`, `achat`, `machine_debloquee`... | `t` (instant de jeu, horloge de l'hôte), `j` (joueur, 0 = équipe), `v` (Value), `r` (Ref), `pos_mm` (position lune-fixe en mm entiers, si l'événement en a une) ; un type inconnu s'écrit `inconnu_<n>` |
| `touche` | premier appui d'une touche ou d'un bouton par le joueur local | `nom` (nom de touche du moteur : `W`, `LeftMouseButton`, `Gamepad_FaceButton_Bottom`), `distinctes` (nombre de touches distinctes jusqu'ici) |
| `activite` | toutes les 10 s | `activite` : temps cumulés, voir ci-dessous |
| `fin` | dernière ligne (absente après un plantage) | `activite` ; `touches` (nombre d'appuis par touche) |

Temps cumulés de `activite` (ms réelles du joueur local) :

- `action_ms` : outil en marche, ou moins de 3 s après une action (outil équipé, dépôt, vente, achat, scan) ;
- `deplacement_sans_action_ms` : se déplace à 0,3 m/s ou plus, sans action (seuil du document de gameplay : moins de 20 % du temps joué) ;
- `immobile_sans_action_ms` ; `absent_ms` : trous de plus de 5 s entre deux échantillons (pause, chargement), exclus du temps joué ;
- `images`, `images_ms`, `ips_min`, `sous_60_ips_ms`, `sous_30_ips_ms` : images par seconde, échantillonnées chaque seconde.

Les seuils de 0,3 m/s, 3 s et 5 s sont une **Proposition** E0-11 (`ActivitySettings`), à caler au premier playtest ; l'en-tête les rappelle.

Le journal est poussé sur le disque à chaque jalon (premier m², palier, achat, déblocage, objectif atteint) et à chaque ligne `activite` : un plantage ne perd que les dernières secondes. Un champ ajouté ne change pas `format` ; un champ retiré ou changé de sens l'incrémente.
