# Lot E0-10 : coop du gameplay (partie cloud : le protocole)

**Ce que fait le lot.** À 4 sur un listen server, chacun voit le sol nettoyé par les autres et partage le portefeuille et la Matrice de l'équipe. Cette partie, écrite dans le cloud, est le **protocole** entre l'hôte et ses joueurs, en C++17 pur, testé hors moteur avec les vrais cœurs des lots E0-1 (propreté), E0-3 (outils, réserve, dépôt) et E0-4 (économie). La colle Unreal (`APanCleaningNet`, `APanPlayerController`) reste au fil POC : voir `INTEGRATION.md`.

Base : GDD v0.10 (§4.1 l'hôte fait autorité sur la propreté, la Vérité sur l'économie ; déplacement décidé par le client ; origine commune ; §4.4 transactions idempotentes journalisées), découpage « Vertical slice ère 0 » (fiche E0-10), contrats E0-0 v1 (`docs/contrats/ere0.md`). Ce que le GDD ne dit pas est marqué **Proposition**.

**Branche.** `claude/project-thread-gu3nd2`, partie de `main`, vers `main` par PR (sans fusion).

## Fichiers

| Fichier | Rôle |
|---|---|
| `Public/Coop/PanCoopProtocol.h`, `Private/Coop/PanCoopProtocol.cpp` | Messages, encodage, canal (paquets, fragments) |
| `Public/Coop/PanCoopHost.h`, `Private/Coop/PanCoopHost.cpp` | `HostSession` : arrivée, commandes, diffusion, tuiles, registre, cumuls, sauvegarde |
| `Public/Coop/PanCoopClient.h`, `Private/Coop/PanCoopClient.cpp` | `ClientSession` : présentation, envoi des commandes, copies locales tenues à jour |
| `Private/Coop/PanCoopGeometry.h/.cpp` | Portée et intérêt, en flottant strict |
| `tools/coop/test_coop.cpp` | Format, canal, paquets au hasard, arrivée, refus, portée, retour d'un joueur, sauvegarde, réparation d'une tuile |
| `tools/coop/sim_coop.cpp`, `coop_world.h`, `coop_scenario.*` | Parties simulées (réseau avec latence, gigue et pertes) et 1 000 achats à 4 ; empreinte |
| `tools/coop/sim_carte_coop.cpp`, `CARTE.md` | Carte partagée : message `MapCoverage` (80), 1 hôte à 8 joueurs et 2 hôtes à 4 + 4, débit et délais (voir `CARTE.md`) |
| `tools/coop/check_msvc.ps1` | Les mêmes tests sous MSVC, en `/fp:precise` puis `/fp:fast` |

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public|Private/`. Le lot ne modifie aucun fichier existant : ni contrats, ni cœurs des autres lots, ni fichiers réservés au POC.

## Le protocole

**Un seul canal ordonné par joueur, dans chaque sens (Proposition).** La colle porte des paquets d'octets : un RPC Server fiable (joueur → hôte) et un RPC Client fiable (hôte → joueur), tous deux sur le contrôleur du joueur, donc reçus dans l'ordre d'envoi. Tout ce que l'hôte envoie à un joueur passe par ce canal : passages, tuiles, registre, cumuls, événements. Conséquence : le joueur applique tout dans l'ordre où l'hôte l'a produit, et une tuile exportée par l'hôte contient exactement les passages qui la précèdent dans le canal. Pas de file d'attente ni de numéro d'ordre à recoller (ce que faisait la version provisoire avec un `NetMulticast` à côté des RPC Client, sans ordre garanti entre les deux).

**Paquets.** `'P' 'C' version`, puis des messages `[type][longueur][contenu]`. Entiers variables (LEB128, zigzag), doubles par leurs 64 bits exacts : un passage rejoué chez le joueur a les mêmes octets que chez l'hôte. Paquets de 16 Kio au plus ; un message plus gros (tuile, instantané de l'économie) part en fragments recollés à l'arrivée. Un type inconnu se saute grâce à sa longueur.

| Sens | Message | Contenu |
|---|---|---|
| joueur → hôte | `Hello` | versions du protocole et des contrats, clé stable du joueur |
| | `Stroke` | `CleanStroke` (canal « passages ») |
| | `Tx` | `TxRequest` : achat, scan (canal « transactions ») |
| | `Unload` | vider la réserve au dépôt (canal « transactions », comme E0-3) |
| | `TileRequest`, `TileRelease` | tuiles que la résidence du joueur vient de charger ou de décharger |
| | `EconomyResync` | le miroir de l'économie a décroché |
| | `Bye` | départ propre |
| hôte → joueur | `Welcome` | identifiant, premières séquences libres des deux canaux, horloge de l'hôte |
| | `Refused` | autre version, partie pleine, clé déjà connectée |
| | `EconomySnapshot` | `EconomyAuthority::Save()` de la Vérité |
| | `CellTable` | cumuls de cellule (complets à l'arrivée, variations ensuite) et cumul de l'équipe |
| | `Reserve`, `Ready` | réserve qui fait foi ; fin de l'instantané d'arrivée |
| | `ReplStroke` | passage accepté (`ReplicatedStroke`) à rejouer |
| | `StrokeResult` | résultat d'un passage du joueur et sa réserve |
| | `LedgerRecord` | enregistrement accepté du registre, dans l'ordre |
| | `TxResult` | issue d'une commande du joueur refusée ou rejouée |
| | `UnloadResult` | issue d'un dépôt et réserve |
| | `TileData` | `ExportTile` de l'hôte, avec le cumul de la cellule de la tuile |
| | `TileCheck` | empreinte d'une tuile (`TileHash`) à cet endroit du canal |
| | `Event` | événement d'hôte (contrat 6) |
| | `MapCoverage` (80) | carte de l'équipe (E0-19) : état complet après `Ready`, puis pixels changés toutes les 1,5 s (`CARTE.md`) |
| | `BuildResult` (83) | issue d'un achat de bâtiment du joueur (lot E0-22, `tools/hub/`) |
| | `HqSnapshot` (84) | instantané du QG évolutif (E0-18) avant `Ready`, puis à tous quand il change (lot E0-22) |
| joueur → hôte | `Build` (10) | achat d'un bâtiment du hub : balise de dépôt avancé, vestiaire (lot E0-22 ; 9 laissé à la PR 20) |

### Arrivée d'un joueur

`Hello` → l'hôte donne un identifiant stable (par clé, sauvegardé), puis, dans l'ordre : `Welcome`, l'instantané de l'économie, la table des cumuls, la réserve, `Ready`, et émet `joueur_arrive`. Juste avant, il envoie aux autres ce qui était en attente (registre, deltas), pour que l'instantané et le flux qui suit se raccordent sans trou ni doublon. Les **tuiles** viennent ensuite **à la demande** : la résidence de E0-1 chez le joueur charge les tuiles autour de lui, `ClientSession::Tick` les demande, l'hôte les exporte (`ExportTile` → `ImportTile`) avec le cumul de leur cellule (`SetCellCleaned`). Les variations de cumul suivent toutes les secondes (`TakeCellDeltas` chez l'hôte, `SetCellCleaned` chez le joueur).

### Tuile à la demande (ce qui manquait)

Le même mécanisme couvre l'arrivée, le joueur qui entre dans une zone nettoyée avant son arrivée ou pendant qu'il était loin, et la tuile dont l'hôte n'a plus que la version au repos : l'hôte fait `LoadTile` (au repos → rechargée telle quelle ; jamais vue → vierge), puis `ExportTile`. Débit borné par joueur (seau à jetons, 128 Kio/s, réserve de 256 Kio, **Proposition**). Une tuile rendue entre-temps est ignorée à l'arrivée.

**Intérêt.** L'hôte sait quelles tuiles chaque joueur tient. Un passage accepté part vers un joueur seulement si l'une de ses tuiles peut être sous lui (test large, sur la sphère de référence comme E0-1). Les autres l'auront par la tuile à la demande.

**Contrôle et réparation.** Toutes les 2 s, l'hôte envoie l'empreinte des tuiles touchées depuis le dernier contrôle (32 au plus par joueur, **Proposition**). Le joueur compare avec la sienne au même endroit du canal ; si elle diffère, il redemande la tuile. Cela répare les cas que le rejeu ne couvre pas (marge d'une tuile voisine que le joueur n'avait pas, zone interdite vue autrement). Le test l'exerce en abîmant exprès un masque.

### Passages

Le joueur envoie les passages de `PlayerTools` (numérotés à partir de 1) ; `ClientSession` les décale de la séquence de départ donnée par l'hôte. Sans ce décalage, un joueur qui revient recommencerait à 1 et E0-1 refuserait tout en `Duplicate`. L'hôte contrôle la portée, puis appelle `ToolHost::ProcessStroke` (outil débloqué, limites, `ApplyStroke`, réserve). Il renvoie le résultat et la réserve au joueur, et diffuse le passage accepté.

**OutOfReach (Proposition).** Chaque extrémité doit être à moins de **4 m** des pieds du joueur, pour au moins une des positions des **1,5 dernières secondes** (horloge de l'hôte), ou la dernière connue. La colle donne ces positions depuis le pion répliqué (déplacement décidé par le client). Explication des 4 m : E0-3 place le centre du rang à 2 m au plus des pieds, avec des rangs de 1 m, plus 1,5 m de marge pour la latence. Refus : `OutOfReach`, et `passage_refuse` émis par l'hôte et envoyé au seul joueur concerné. Les joueurs sont supposés honnêtes (décision du 5 décembre 2026) : ce contrôle protège surtout des passages d'une position périmée (téléportation, retour au site).

### Économie

Commandes idempotentes (E0-4). L'hôte suit le registre : chaque enregistrement accepté part à tous les joueurs dans l'ordre du registre, quelle que soit son origine (achat d'un joueur, vente du dépôt, certification ou scan émis par l'hôte). Chaque miroir le rejoue (`ApplyReplicated`). Une commande refusée, ou renvoyée alors qu'elle était déjà traitée, reçoit son issue d'origine (`TxResult`) et rien d'autre. Un miroir qui décroche redemande un instantané. Après un achat, l'hôte relit l'économie dans `ToolHost` (outils débloqués, modificateurs).

### Événements

`HostSession::EventRelay()` s'abonne au bus de l'hôte et relaie aux joueurs les événements d'hôte du contrat 6 (`premier_m2`, `palier_surface`, `vente`, `achat`, `joueur_arrive`...). `passage_refuse` part au seul joueur concerné. Les événements locaux (son, visière) restent sur leur machine. Le joueur les publie sur son bus local.

## Résultats mesurés (conteneur Linux, 5 décembre 2026)

Partie simulée par `sim_coop` : hôte (qui joue aussi) et 3 joueurs, avec les vrais cœurs E0-1, E0-3, E0-4 et `Data/Balance/ere0.json`. Au programme : nettoyage, deux joueurs qui achètent le même nœud en même temps (chaque commande envoyée deux fois), un dépôt, un joueur qui arrive en cours de partie, et une zone nettoyée à 850 m puis visitée par un autre joueur après que l'hôte l'a mise au repos. Réseau fiable et ordonné, 20 ms de gigue, 1 % de pertes rattrapées par renvoi (avec le blocage en tête de file d'un canal ordonné). Trames de 32 ms.

| Critère (fiche E0-10, document réseau) | Cible | Résultat |
|---|---|---|
| Masque d'un joueur arrivé en cours de partie | identique à l'octet près | 202 tuiles, 0 différente (empreinte par tuile), reçues en 416 ms, 13,3 Kio |
| Zone nettoyée avant l'arrivée du joueur | identique | 202 tuiles, 0 différente, en 224 ms, traces présentes |
| Fin de partie, chaque joueur | identique | masques, économie, cumul d'équipe et cumul de cellule identiques à l'hôte |
| Double achat, 1 000 achats simultanés à 4 (chaque commande distante envoyée deux fois) | 0 | 0 ; les 14 nœuds achetés une fois ; une réponse par envoi ; miroirs identiques |
| Reçu par joueur, 4 joueurs qui nettoient | < 10 Ko/s (H4) | 3,9 Kio/s au plus (envoyé : 0,8 Kio/s) |
| Passage d'un autre joueur affiché, 75 ms par trajet (150 ms aller-retour), 1 % de pertes | < 400 ms | médiane 192 ms, 99 % : 384 ms |
| Son propre passage confirmé par l'hôte, mêmes conditions (R4 : « action confirmée ») | < 400 ms | médiane 192 ms, 99 % : 384 ms |
| Mêmes mesures à 150 ms par trajet (300 ms aller-retour), 1 % de pertes | < 400 ms | médiane 352 ms ; 95 % : 576 ms (autre joueur), 640 ms (confirmation) |
| Empreinte de la partie | la même partout | `d691a20bba5e7cc0` avec g++ 13 (C++17) et clang 18 (C++20), le 15 décembre 2026 (contrats v2, lot E0-22 ; avant : `45045cc4029f9d58`, arbre d'améliorations enrichi ; avant : `a56febb5f1d36634`, prix de la Matrice recalés par E0-17 pour le hub ; avant : `4040d95d7013a320`, ère 0 raccourcie : outils à 3,5 m/s de tête, brosse en un passage, nouvelle Matrice ; avant : `4d33618d39e72762`, brosse en quarts de couche, PR #15 ; encore avant : `cf8a01f78096f78e`) |

**À lire.** Le seuil R4 tient si « 150 ms de latence » veut dire 150 ms aller-retour (réglage `PktLag=75` de chaque côté). À 150 ms par trajet, la médiane tient mais pas la queue. Une perte bloque le canal fiable et ordonné pendant un renvoi (~320 ms), et tout ce qui suit attend. C'est le prix de l'ordre strict. Parade possible, non faite : la prédiction locale ci-dessous.

Ce qui reste à mesurer sur le PC : le vrai canal d'Unreal (RPC fiables, émulation `PktLag`/`PktLoss`), 2 puis 4 instances (phase A du document réseau), et la non-régression des tests R1 à R9.

## Choix réversibles faits par le lot (Proposition)

- Un seul canal ordonné par joueur, au lieu d'un `NetMulticast` à côté des RPC Client.
- Paquets de 16 Kio, fragments au-delà ; tuiles à 128 Kio/s par joueur, réserve de 256 Kio.
- Portée de 4 m sur 1,5 s de positions ; refus `OutOfReach` sans autre sanction.
- Intérêt par tuiles tenues (pas de rayon fixe) ; contrôle d'empreinte toutes les 2 s, 32 tuiles au plus.
- Deltas de cellules chaque seconde (GDD : 1 à 5 s). `HostSession` est **le seul** à appeler `TakeCellDeltas` (une variation lue n'est plus rendue) : la Vérité multi-zones les lira dans `HostSession::CellTotals()`.
- Le joueur de l'hôte a son propre identifiant, jamais `kNoPlayer` : dans l'économie, `kNoPlayer` est le canal de l'hôte (certifications), et un joueur sur ce canal se ferait refuser en doublon.
- Identité stable : une clé 64 bits fournie par la colle (par exemple un hachage de l'identifiant Steam ou EOS) ; `HostSession` l'associe à un `PlayerId` sauvegardé.
- Sauvegarde de la session (`SaveState`) : joueurs, séquences, cumuls. À garder avec celles de E0-1 et E0-4. Si elle manque, la séquence de transactions repart de la plus haute du registre (repli) ; la séquence des passages, non (E0-1 ne l'expose pas).
- Cœur compilé comme un module Unreal : ni exceptions ni RTTI.

## Pistes (non faites)

- **Prédiction locale de ses propres passages** : les appliquer au masque local dès l'envoi (les écritures de E0-1 sont des OU de bits, donc sans risque si l'hôte accepte). Effet : sa trace s'affiche à 0 ms quelle que soit la latence. Deux pièges à traiter : le rejeu de l'hôte serait refusé en `Duplicate` (prédire sous un autre identifiant), et le contrôle d'empreinte verrait des passages en vol (le suspendre tant que des passages prédits ne sont pas confirmés).
- Plusieurs hôtes de zone (GDD §4.1) : `HostSession` sert un hôte. La Vérité séparée et le transfert entre hôtes viendront après la slice.

## Tester

```
cmake -S tools/coop -B build/coop -DCMAKE_BUILD_TYPE=Release
cmake --build build/coop
ctest --test-dir build/coop --output-on-failure
```

Pris aussi par le CMake racine de la CI (`tools/CMakeLists.txt`). Tests CTest : `coop_protocole`, `coop_scenarios` et `coop_carte` ; empreintes `coop_scenarios/coop` et `coop_carte/coop_carte` dans `empreintes_reference.json`. Sous Windows : `powershell -ExecutionPolicy Bypass -File tools/coop/check_msvc.ps1`.
