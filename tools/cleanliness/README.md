# Lot E0-1 : propreté (cellules et masque fin)

**Ce que fait le lot.** Il transforme chaque passage d'outil en cm² nettoyés exacts, mémorisés dans un masque fin autour des joueurs et dans le cumul de la cellule de propreté (GDD §2.4). C'est l'autorité de nettoyage de l'hôte (GDD §4.1) : un passage entre (`CleanStroke` + `StrokeLimits`), un résultat sort (`CleanResult`). Le cœur est en C++17 pur, sans Unreal, et implémente les contrats `ICleanAuthority` et `IMaskTiles` du lot E0-0 sans les modifier.

**Branche.** `lot/e0-1-proprete`, partie de `claude/project-thread-krksq5` (contrats E0-0), vers `main` par PR. Le fil POC intègre.

## Fichiers

| Fichier | Contenu |
|---|---|
| `Public/Cleanliness/PanCleanliness.h` | `CleanlinessAuthority` (contrats + résidence, cellules, sauvegarde), `CellEntryTracker`, constantes du masque |
| `Private/Cleanliness/PanCleanliness.cpp` | Validation des passages, tracé, cumuls, résidence, instantanés, sauvegarde |
| `Private/Cleanliness/PanCleanlinessGeometry.cpp` | Seul fichier en double : repère des tuiles, projections, zones (flottant strict) |
| `Private/Cleanliness/PanCleanlinessRaster.cpp` | Tracé entier par lignes de sous-échantillons, codage des tuiles (aucun flottant) |
| `Private/Cleanliness/PanCleanlinessDetail.h` | Outils internes |
| `tools/cleanliness/` | Tests (`test_cleanliness`), banc (`bench_cleanliness`), aperçu (`apercu_cleanliness`), script MSVC |

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public/` et `.../Private/`. On inclut `"Cleanliness/PanCleanliness.h"`. Espace de noms : `Pan::Cleanliness`.

## Choix du lot (Proposition : le GDD ne les fixe pas)

- **Une tuile du masque = une cellule de la cube-sphère de niveau 17** (~21 m de côté au centre d'une face, un peu moins vers les coins du cube), posée à plat sur le plan tangent à la sphère de référence au centre de la cellule. Chaque tuile est donc dans une seule cellule de propreté (niveau 11), et `MaskTileId` est le `CellId` de niveau 17. Le découpage proposait des tuiles de 32 × 32 m sans dire comment paver la sphère : la cube-sphère le fait sans trou.
- **4 cm par texel** (GDD : 2 à 5 cm), **768 × 768 texels** (30,72 m, 576 Ko) : le carré couvre la cellule la plus déformée (demi-étendue mesurée 14,7 m) plus une marge. Les marges recouvrent les tuiles voisines et y reçoivent aussi les traces : le rendu peut lire un point dans n'importe quelle tuile qui le couvre.
- **8 sous-échantillons par texel**, un bit chacun, en motif « tour » sur une grille 8 × 8 : la brosse à dents de 2 cm laisse une trace continue. Un sous-échantillon vaut exactement 2 cm². `CopyTexels` renvoie la couverture : 0, 32, 64, … 223, 255.
- **Tracé en entiers.** Les extrémités du passage sont projetées sur la tuile en double (fichier en flottant strict, comme le lot B), arrondies en unités de 1/256 de texel (0,16 mm), puis tout le reste est entier : intervalles exacts par ligne de sous-échantillons, sans racine ni flottant. Même résultat partout, y compris en `/fp:fast` ou `-ffast-math`.
- **Empreinte** : rectangle balayé par une tête de largeur W perpendiculaire au déplacement, de `From` à `To` (débit = largeur × vitesse, comme le GDD §3.4.1). La direction du passage est arrondie à 2⁻¹⁶ : deux passages enchaînés sur une droite partagent exactement leur bord, sans trou, même à 60 Hz (aspirateur : 1,3 cm × 1 m).
- **Aire comptée une seule fois** : seulement dans la tuile « propriétaire » (celle dont la cellule contient le sous-échantillon), bords bas et gauche compris, haut et droit exclus. Les marges ne servent qu'au rendu.
- **Projection centrale** (depuis le centre de la Lune) sur le plan de la tuile, la même pour le tracé et pour le rendu (`WorldToTexel`). Conséquence : les longueurs sont comptées sur la sphère de référence, soit +0,11 % à Apollo 11 (sol à −1 900 m) ; l'aire est planimétrique (une pente de 10° compte 1,5 % de moins).
- **Réserve pleine** : le passage nettoie quand même, la poussière est plafonnée à `MaxDustG` (drapeau `ClippedByReserve`, surplus perdu). Ainsi le masque ne dépend pas de la réserve, et un client qui rejoue obtient les mêmes octets.
- **Poussière** : `cm² × densité (g/m²) / 10 000`, avec un reste par joueur reporté d'un passage à l'autre (déterministe, sauvegardé) : la brosse à dents remplit bien sa réserve. La densité vient de `dust.surface_density_g_per_m2` de `Data/Balance/ere0.json` (E0-5), passée par la colle (`CleanlinessConfig::DustDensityGPerM2` ou `SetDustDensity` ; 100 g/m² par défaut, la valeur actuelle d'E0-5).
- **Résidence** : tuiles chargées à moins de 160 m d'un joueur (le rendu montre les traces jusqu'à 150 m), au repos au-delà de 200 m. Une tuile chargée n'a de texels en mémoire que si elle n'est pas uniforme ; au-delà de 48 m de tout joueur, ses texels sont compressés en mémoire (plages). Au repos, l'hôte garde la tuile compressée (32 Mo au plus) ; au-delà, les plus anciennes se « fondent » dans leur cellule (GDD §2.4) : l'aire reste comptée, le dessin est perdu, seule la part de propre de la tuile est gardée (1/65 536 près, une douzaine d'octets, sauvegardée), et la tuile renaît mouchetée à cette part (motif déterministe). Une tuile jamais nettoyée renaît toujours sale.
- **Paliers d'équipe** : `premier_m2` à 1 m², puis `palier_surface` à 10, 100, 1 000 m², etc. (puissances de 10).
- **Bornes** : un passage de plus de 4 m ou de plus de 10 m de large est mal formé ; tolérance de 25 % sur la vitesse de tête (gigue des durées).

## Comment tester

```
cmake -S tools/cleanliness -B build/cleanliness -DCMAKE_BUILD_TYPE=Release
cmake --build build/cleanliness
ctest --test-dir build/cleanliness --output-on-failure
```

Le dossier suit les règles de la CI du lot E0-11 (cibles et tests préfixés, `PAN_FAST_FP`, empreinte) : il est pris tout seul par `tools/CMakeLists.txt`. Sur une machine de CI (variable `CI`), les critères de temps du banc sont signalés sans faire échouer.

Sous Windows : `powershell -ExecutionPolicy Bypass -File tools/cleanliness/check_msvc.ps1` (MSVC en `/fp:precise` puis `/fp:fast /arch:AVX2`).

Aperçu : `build/cleanliness/apercu_cleanliness masque.pgm`, puis `python -c "from PIL import Image; Image.open('masque.pgm').save('masque.png')"`. Résultat (non versionné : les PNG passent par Git LFS, inaccessible depuis le cloud ; image jointe à la PR et au fil du projet) : spirale de brosse à dents, bandes de balayette, balai-brosse coupé par une zone interdite, virage d'aspirateur (les traits fins sont les bords des tuiles).

## Résultats (5 décembre 2026, cloud, g++ 13 et clang 18)

| Critère du découpage | Mesure |
|---|---|
| Aire à ±1 % sur 1 000 passages de 2 cm à 1 m | −0,02 % (Apollo 11), +0,09 % (sol à −1 900 m), −0,02 % (coin du cube) ; brosse à dents seule +0,03 % |
| Repasser sur du propre rapporte 0 m² | 0 cm² sur 3 × 1 000 passages repassés |
| 0 m² dans une zone interdite | passage dedans refusé (`ForbiddenZone`, état inchangé), passage à travers rogné à 0,04 % près, texel du centre à 0 |
| Même hash g++, clang, MSVC | `0614e9f316d6e76c` (`EMPREINTE masque=…`, référence dans `empreintes_reference.json` pour la CI du lot E0-11) avec g++ C++17, clang C++17 et C++20, et clang ou g++ en fast-math ; **MSVC à vérifier par le fil POC** |
| < 0,5 ms de CPU par trame, 8 joueurs à l'aspirateur | 0,10 ms en moyenne, 0,15 à 0,21 ms au 99ᵉ centile (pointes à 3 à 4 ms quand une tuile neuve est créée ou qu'un balayage de résidence a lieu, voir limites) |
| ≤ 64 tuiles (40 Mo) pour 4 joueurs dispersés | 35 tuiles brutes au plus, 19,7 Mo, sur 15 min d'aspirateur en ligne droite comme en allers-retours |

Autres tests : refus (`Duplicate`, `Malformed`, `UnknownTool`, `TooWide`, `TooFast`, `ReserveFull`, `NotLoaded`) sans changement d'état ; rejeu hôte → client à l'identique (même empreinte de masque) ; instantanés de tuile (1 % du brut) et refus d'un instantané corrompu ; sauvegarde relue octet pour octet ; poussière exacte au gramme ; événements ; cumul de cellule et deltas.

## Ce que le lot attend des autres

- **E0-3 (outils)** : découper le geste en passages courts (une trame, ou au plus ~10 cm) : l'empreinte est un rectangle, et un long passage dans un virage laisse des coins non nettoyés côté extérieur (visible sur l'aperçu, où les passages font 35 cm). Remplir `StrokeLimits` avec l'outil effectif et la place restante de la réserve.
- **E0-2 (rendu, fil POC)** : lire `TilesNear`, puis `TileRevision` et `CopyTexels` (couverture 0..255, `CleanMask = V / 255`) ; projeter le sol sur la tuile par projection centrale, voir [INTEGRATION.md](INTEGRATION.md).
- **E0-10 (coop)** : transporter les `ReplicatedStroke` dans l'ordre de l'hôte ; sur un client, créer l'autorité avec `bAuthority = false` et lui donner les tuiles de l'hôte par `ExportTile` / `ImportTile` quand il en charge une (un client ne voit pas les passages lointains) ; relayer les cumuls de cellule (`TakeCellDeltas` sur l'hôte, `SetCellCleaned` sur le client) ; contrôler la portée (`OutOfReach`), que E0-1 ne fait pas.
- **E0-7 (visière)** : afficher des m² (`CellView::CleanedCm2`, `TeamCleanedCm2`, `PlayerCleanedCm2`), pas l'octet de cellule, qui ne bouge pas en ère 0 (~5 900 m² par pas).
- **E0-8 (patrimoine)** : fournir les `ForbiddenZone` (cercle, ou polygone avec son rayon englobant) ; la colle les passe par `SetForbiddenZones`.
- **E0-12 (intégration)** : appeler `UpdateResidency` avec les positions de tous les joueurs (lune-fixes) sur l'hôte, et du joueur local sur un client ; brancher `SetEventSink` sur le bus ; `CellEntryTracker` pour `cellule_entree`.

## Limites connues

- Pointes ponctuelles de 2 à 4 ms : création d'une tuile qu'on touche pour la première fois (allocation de 576 Ko) et balayage de résidence quand un joueur a parcouru 8 m (~5 000 points testés). Si elles gênent, le balayage peut s'étaler sur plusieurs trames.
- Joints entre deux tuiles : chaque tuile arrondit sa cellule dans son propre repère ; au joint, une bande de moins de 0,2 mm peut être comptée deux fois ou pas du tout. Effet sur l'aire : négligeable (mesuré dans les tests à travers des centaines de joints).
- Les axes `East` / `North` d'une tuile suivent la cube-sphère (s, t), pas l'est et le nord géographiques (presque confondus à Apollo 11, très différents près des pôles).
- **Propre fantôme (corrigé le 15 décembre 2026, constat du lot E0-19).** Une tuile neuve était matérialisée depuis l'octet de sa cellule de propreté. Or l'octet passe à 1 dès ~5 900 m² nettoyés dans la cellule (possible en fin d'ère 0) : chaque tuile chargée ensuite dans la cellule sortait avec ~1/256 de sous-échantillons propres au hasard (~18 000 texels non nuls par tuile), visibles par le rendu proche, et ces sous-échantillons « déjà propres » ne rapportaient plus d'aire (2 m² perdus sur 9 030 dans le scénario de fin d'ère 0 de la carte). Désormais une tuile se charge sale sauf si elle a été fondue : elle reprend alors **sa propre** part de propre, pas celle de la cellule. Test : `TestNoGhostClean` (tuiles neuves sales avec l'octet de cellule à 1 ou à 127, hôte et client ; tuile fondue rematérialisée à sa part, ±10 %, sauvegarde octet pour octet). Empreinte de référence `masque` inchangée ; la sauvegarde ne gagne une section (tuiles fondues) que s'il y en a, et une sauvegarde d'avant se relit telle quelle.
- **Proposition.** Le nettoyage agrégé hors bulle (flux des machines, ère 1+, GDD §3.4.3) n'existe pas encore : quand il arrivera, son aire non localisée devra être matérialisée dans les tuiles neuves, sans repartir de l'octet de la cellule entière (qui compte aussi les tuiles dessinées).

## Couche entamée (fil « Rendre le nettoyage satisfaisant », 6 décembre 2026)

Décision d'Adrien : la couche fait 1 cm ; la brosse à dents en enlève 1/4 par passage (1/4 de la poussière à chaque fois) ; d'abord « les m² ne comptent qu'une fois la couche entière enlevée », puis (6 décembre au soir, « faut pas que 1/4 ne rapporte 0 m² ») **chaque quart rapporte 1/4 de l'aire** : `CleanResult::CleanedCm2`, cumuls du joueur et de l'équipe et cellules comptent les quarts (reste en quarts de cm² reporté d'un passage à l'autre, comme la poussière ; codé en négatif dans l'empreinte et la sauvegarde seulement s'il n'est pas nul), le bit du masque ne passe à propre qu'au 4e ; les autres outils l'enlèvent d'un coup. `CleanlinessConfig::QuartersPerPass[outil]` (4 par défaut = couche entière). Les quarts déjà enlevés vivent dans une table creuse par tuile (`TileContent::Partial`), entrent dans le hash, l'instantané (version de tuile 2, seulement s'il y a une couche entamée), la sauvegarde et la mise au repos. Sans couche entamée, octets et empreintes inchangés (`masque=0614e9f316d6e76c`). Test : `test_passages.cpp` (`EMPREINTE passages=a4b07b0dfb2246a4`). `CopyRemovalTexels` donne au rendu la part touchée et la profondeur moyenne de chaque texel. Détails : `tools/cleanfeel/README.md`.

## Débit plutôt que vitesse (6 décembre 2026, PR #15)

`TooFast` juge maintenant `largeur × longueur / durée <= MaxWidthMm × MaxHeadSpeedMmPerS` (tolérance 25 %), toujours avec `largeur <= MaxWidthMm`. À pleine largeur, rien ne change ; un trait plus fin peut aller plus vite. C'est ce qui permet à la tête collée au curseur (E0-3, `HeadMode::FollowAim`) de suivre un geste rapide en s'amincissant, au débit du GDD. Demande d'Adrien : « on devrait pouvoir cliquer et bouger la caméra dans tous les sens pour nettoyer plus rapidement mais pas précisément ».

## Journal des tuiles (6 décembre 2026, PR #15)

Chaque tuile chargée garde les 16 dernières modifications (révision, rectangle de texels écrits). `CleanlinessAuthority::TileChangedSince(Tile, Révision, X0, Y0, X1, Y1)` rend le rectangle changé depuis une révision, ou `false` si le journal ne remonte plus assez loin (il faut alors tout relire). La fenêtre du creusé (`Pan::CleanFeel::FeelWindow`) s'en sert pour ne refaire que ce qui a changé à chaque trame. Remis à zéro au chargement et à l'import d'une tuile. Hors empreinte : `masque` inchangée (0614e9f316d6e76c).
