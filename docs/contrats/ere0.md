# Contrats d'interface de l'ère 0 (lot E0-0), version 1

*Statut : proposés le 5 décembre 2026, à relire et accepter par le fil POC avant la vague 1. Une fois acceptés, ils sont figés : tout changement passe par le lot E0-0 et incrémente `Pan::Contracts::kVersion`.*

Ces contrats sont les types que les lots de la slice de l'ère 0 s'échangent, pour que les 8 lots de la vague 1 avancent sans s'attendre. Ils partent du GDD v0.10 (fichier « Pansélinos _ Game Design Document v0.9.md ») et du découpage « Vertical slice ère 0 : découpage en lots parallèles ». Ce que le GDD ne dit pas est marqué **Proposition**.

## Où sont les fichiers

| Fichier | Contenu |
|---|---|
| `Public/Contracts/PanContracts.h` | En-tête unique qui inclut tous les autres |
| `Public/Contracts/PanContractsCore.h` | Version, unités, repère, identifiants, hachage (contrat 1, avec la cube-sphère du lot B) |
| `Public/Contracts/PanTools.h` | Outils, spécification, modificateurs (contrat 4) |
| `Public/Contracts/PanCleaning.h` | Passage d'outil, résultat, autorité de propreté, tuiles du masque (contrats 2 et 3) |
| `Public/Contracts/PanEconomy.h` | Monnaies, transactions, portefeuille, Matrice (contrat 5) |
| `Public/Contracts/PanGameEvents.h` | Types d'événements, table des noms, bus (contrat 6) |
| `Public/Contracts/PanHeritage.h` | Sites, objets, zones interdites, géométrie partagée (contrat 7) |
| `Public/Contracts/PanViews.h` | Vues pour l'interface (**Proposition**, 8ᵉ en-tête) |
| `Private/Contracts/PanContractsGeometry.cpp` | Géométrie partagée en mode flottant strict |
| `tools/contracts/` | Test CMake (`test_contracts`) et vérificateur des données d'équilibrage |
| `docs/contrats/schemas/balance_ere0.schema.json` | Schéma de `Data/Balance/ere0.json` |
| `docs/contrats/exemples/balance_ere0.exemple.json` | Exemple aux valeurs factices |

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public/` et `.../Private/`. On inclut `"Contracts/PanContracts.h"`. Espace de noms : `Pan::Contracts`.

## Les règles qui tiennent les contrats

1. **C++17 pur.** Aucun en-tête Unreal, aucun type Unreal. Chaque en-tête compile seul (le test le vérifie).
2. **Commandes validées par l'hôte.** Tout ce qui modifie l'état partagé (passage d'outil, vente, achat, scan) est une commande portant un `CommandId` (joueur, séquence), que l'hôte valide (GDD §4.1). La coop (E0-10) n'a qu'à transporter ces commandes et leurs résultats.
3. **Entiers pour tout ce qui se compte.** Aires en cm², poussière en grammes, largeurs en mm, vitesses en mm/s, montants en unités entières, multiplicateurs en millièmes (`Permil`, 1000 = ×1). Même résultat sur chaque PC, sans piège de flottant, et les fichiers JSON restent lisibles.
4. **Flottants seulement pour les positions,** en double, et toute géométrie partagée passe par les fonctions de `PanHeritage.h` (implémentées dans `Private/Contracts/` en flottant strict). Ne pas les réécrire en ligne : un calcul en ligne prend le mode `/fp:fast` du fichier appelant sous Unreal.
5. **Identifiants par clé.** Les fichiers de `Data/` nomment nœuds, objectifs, lignes, sites et zones par des clés lisibles (`"balayette"`, `"base_tranquillite"`) ; le code les manipule par `KeyToId(clé)` (FNV-1a 32 bits). Un chargeur qui trouve deux clés de même identifiant échoue. Les énumérations (`ToolId`, `GameEventType`, etc.) ont des valeurs stables : on en ajoute, on n'en renumérote jamais.
6. **Textes par clé.** Les vues portent des clés de table de chaînes, jamais des phrases (prêt pour l'anglais).

## Contrat 1 : repère et cellules

**Précision de la Proposition du découpage.** Les cœurs travaillent dans le **repère lune-fixe** en mètres : origine au centre de la Lune, X vers lat 0 / lon 0, Y vers lon 90° E, Z vers le pôle Nord. C'est le repère de `PanGround::DetMath::LatLonToUnit` (lot B) et le repère « ECEF » de la georeference Cesium lunaire du POC. Le repère commun d'Unreal (origine fixe, GDD §2.4) n'en est qu'une transformation fixe : la colle Unreal convertit avec `ACesiumGeoreference::TransformUnrealPositionToEarthCenteredEarthFixed` et son inverse (Unreal est en cm et gaucher, Cesium s'en charge). Raisons : les cœurs ne dépendent pas de l'emplacement de la georeference ni du repli éventuel sur une origine par zone (test R8), et le GDD §4.1 veut des échanges en coordonnées sphériques double précision.

- `Vec3d` : position lune-fixe (m). `LocalXY` : coordonnées dans un plan tangent (m).
- `CellId` : identifiant 64 bits de `PanGround::CubeSphere` (lot B). `kCleanlinessCellLevel = 11` (GDD §2.4 : ~25 millions de cellules de ~1,5 km²).
- `PlayerId` : stable pour toute la partie, attribué par l'hôte créateur et sauvegardé (pas l'identifiant de `PlayerState`). `kNoPlayer = 0` désigne l'hôte lui-même.
- `CommandId` : (joueur, séquence à partir de 1), une séquence par canal (passages d'un côté, transactions de l'autre).
- `GameTimeMs` : ms depuis le début de la partie, horloge de l'hôte.
- Hachage : `HashBytes`, `HashU64` (FNV-1a 64 bits, petit-boutiste) pour les tests « même hash partout » ; `KeyToId` pour les clés.
- Géométrie partagée : `LocalFrameAt`, `ToLocalXY`, `DistanceM`, `FromLatLonHeight`, `ToLatLonHeight`, `CellIdAt`.

**Constat pour E0-1 et E0-7.** Un octet de propreté pour ~1,5 km² vaut ~5 900 m² par pas. Pendant toute la slice (10³ m² en 1 h, GDD §3.5), l'octet de la cellule ne bouge pas. `CellView` porte donc aussi le cumul exact `CleanedCm2`, et la visière devrait afficher des m² plutôt qu'un pourcentage de cellule en ère 0 (**Proposition**).

## Contrats 2 et 3 : passage d'outil et résultat de nettoyage

`CleanStroke` : un passage de la tête d'outil, segment `From → To` au sol parcouru en `DurationMs`, avec la normale vue par le client (`Up`), la largeur effective (`WidthMm`), l'outil, l'instant de fin et son `CommandId`. Le geste est découpé en passages par E0-3 (**Proposition** du découpage : va-et-vient de la tête tant que l'action est tenue).

`StrokeLimits` : ce que l'hôte autorise pour ce joueur à cet instant : place restante dans la réserve, largeur et vitesse de tête de l'outil équipé (après modificateurs).

`ICleanAuthority::ApplyStroke(passage, limites)` renvoie un `CleanResult` :

- `Refusal` : `None` si accepté, sinon la raison (`Duplicate`, `Malformed`, `UnknownTool`, `TooWide`, `TooFast`, `ReserveFull`, `ForbiddenZone`, `OutOfReach`, `NotLoaded`). Un passage refusé ne change rien.
- `Flags` : rogné par une zone interdite, plafonné par la réserve, ou déjà propre.
- `CleanedCm2` : aire nouvellement nettoyée (repasser sur du propre rapporte 0). `DustG` : poussière ramassée, jamais plus que `MaxDustG`.
- `TouchedCells` : jusqu'à 4 cellules de propreté touchées.

`ApplyStroke` est une fonction déterministe de (état du masque, passage, limites). L'hôte diffuse chaque passage accepté sous forme de `ReplicatedStroke` (ordre de l'hôte, passage, limites) ; chaque client le rejoue dans cet ordre sur sa copie du masque et obtient les mêmes octets. C'est ce qui permet à E0-10 de ne pas envoyer de texels.

`IMaskTiles` : les tuiles du masque fin chargées sur cette machine (**Proposition** E0-1 : 32 × 32 m à 4 cm par texel ; la taille réelle se lit toujours dans `MaskTileFrame`). Texel : 0 = sale, 255 = propre. Le rendu (E0-2) lit `TileRevision` puis `CopyTexels` ; la coop (E0-10) utilise `ExportTile` / `ImportTile` pour un joueur qui arrive.

## Contrat 4 : outils et modificateurs

- `ToolId` : `Toothbrush` (brosse à dents, fournie), `HandBroom` (balayette), `PushBroom` (balai-brosse industriel), `BackpackVacuum` (aspirateur dorsal). `ToolKey()` donne la clé de données.
- `ToolSpec` : largeur (mm), vitesse de tête (mm/s), capacité de réserve (g). Débit = largeur × vitesse.
- `ToolModifiers` : multiplicateurs en millièmes par caractéristique, composés achat après achat (GDD §3.5 règle 4).
- `ApplyModifiers(base, modificateurs)` : spécification effective, en entiers.
- `kGddEra0Tools` : les valeurs du GDD §3.4.1 (2 cm × 10 cm/s, 25 cm × 20 cm/s, 60 cm × 0,5 m/s, 1 m × 0,8 m/s), **pour les tests et le simulateur seulement**. En jeu, les valeurs viennent de `Data/Balance/ere0.json`.
- `MachineId::RideOnScrubber` : l'autolaveuse, dont le déblocage termine la slice.

## Contrat 5 : transactions, portefeuille et Matrice

- `Currency` : Crédits Albédo, Points de Certification, Dossiers Patrimoine (GDD §3.5 règle 3). `CurrencyAmounts` : un montant par monnaie.
- `TxRequest` : commande (`CommandId`, nature, cible, quantité, instant). Natures : `Sale` (cible `ProductId`, quantité en g), `Purchase` (cible `MatrixNodeId`), `Scan` (cible `HeritageObjectId`), `Certification` (émise par l'hôte, quantité en cm²).
- `TxRecord` : la commande, son `TxStatus`, son rang au journal (`LedgerIndex`, 0 si refusée) et la variation du portefeuille d'équipe.
- **Idempotence** (GDD §4.4) : une commande déjà traitée renvoie l'enregistrement d'origine sans rien changer ; une commande refusée ne change rien et n'entre pas au journal.
- `WalletView`, `MatrixNodeView` (clé, état, coût, prérequis, effets), `MatrixEffect` (débloquer un outil, multiplier une caractéristique, débloquer une machine).
- `IEconomyAuthority` : tenue par la Vérité (hôte créateur, GDD §4.1). `StateHash()` : rejouer le même journal donne la même empreinte.
- Produit vendable en ère 0 : la poussière brute seulement (**Proposition** du découpage). Achats immédiats, sans capsule (réponse par défaut validée).

## Contrat 6 : événements de jeu

`GameEvent` : type, joueur (`kNoPlayer` pour l'équipe), instant, `Value` (entier), `Ref` (identifiant), position facultative. `GameEventBus` : bus synchrone sur le fil de jeu ; en jeu, un sous-système Unreal (E0-12) le possède, les cœurs ne voient que `IGameEventSink`.

Le nom texte de chaque type est stable : il sert dans `Data/Narrative/` (E0-6) et dans les journaux de session (E0-11). « Hôte » : émis par la machine qui fait autorité, puis diffusé ; « local » : émis sur la machine du joueur pour un ressenti immédiat (son, visière).

| Valeur | Nom | Émis par | Où | Value | Ref |
|---|---|---|---|---|---|
| 1 | `session_debut` | E0-12 | hôte | - | graine de la partie |
| 2 | `joueur_arrive` | E0-10 | hôte | nombre de joueurs | - |
| 3 | `joueur_part` | E0-10 | hôte | nombre de joueurs | - |
| 10 | `premier_m2` | E0-1 | hôte | cm² cumulés de l'équipe | - |
| 11 | `palier_surface` | E0-1 | hôte | cm² cumulés de l'équipe | palier en m² |
| 12 | `reserve_pleine` | E0-3 | local | g dans la réserve | ToolId |
| 13 | `outil_equipe` | E0-3 | local | - | ToolId |
| 14 | `outil_debut` | E0-3 | local | - | ToolId |
| 15 | `outil_fin` | E0-3 | local | - | ToolId |
| 16 | `passage_refuse` | E0-1 | hôte | CleanRefusal | ToolId |
| 30 | `depot_vide` | E0-3 | hôte | g déposés | - |
| 31 | `vente` | E0-4 | hôte | Crédits reçus | ProductId |
| 32 | `achat` | E0-4 | hôte | Crédits dépensés | MatrixNodeId |
| 33 | `achat_refuse` | E0-4 | hôte | TxStatus | MatrixNodeId |
| 34 | `outil_debloque` | E0-4 | hôte | - | ToolId |
| 35 | `machine_debloquee` | E0-4 | hôte | - | MachineId (1 = autolaveuse : fin de slice) |
| 50 | `cellule_entree` | E0-1 | local | propreté 0..255 | CellId |
| 51 | `site_proche` | E0-8 | local | - | SiteId |
| 52 | `site_quitte` | E0-8 | local | - | SiteId |
| 53 | `scan` | E0-8 | hôte | Dossiers reçus | HeritageObjectId |
| 70 | `objectif_debut` | E0-6 | hôte | - | ObjectiveId |
| 71 | `objectif_fin` | E0-6 | hôte | - | ObjectiveId |
| 72 | `penelope` | E0-6 | local | durée en ms | LineId |
| 73 | `bip_radio` | E0-6 | local | - | 1 = ouverture, 2 = fermeture |

La table fait foi dans le code : `kGameEventInfos` de `PanGameEvents.h`.

## Contrat 7 : patrimoine et zones interdites

- `ForbiddenZone` : cercle (centre, rayon) ou polygone d'au plus 32 sommets donnés dans le plan tangent au centre, avec l'identifiant du site. `ZoneContains` ramène le point sur la sphère du centre : la hauteur du joueur ou de l'outil ne change rien.
- `HeritageSite` : clé, centre, rayon calme de 50 m (GDD §6 : aucun gag dans ce rayon). `HeritageObject` : objet scannable, avec `bEstimatedPosition` (GDD §2.3).
- `IHeritageQuery` : tenue par E0-8 ; E0-1 reçoit les zones par `ICleanAuthority::SetForbiddenZones`.

## Vues pour l'interface (Proposition)

`ObjectiveView` (objectif courant, progression, marqueur), `PenelopeLineView` (ligne en cours, drapeau d'humour), `PlayerToolView` (outil équipé, réserve, cm² du joueur), `INarrativeView`. Avec `WalletView`, `MatrixNodeView` et `CellView`, elles permettent à E0-7 de commencer sur des vues factices.

## Données d'équilibrage partagées

`PanselinosPOC/Data/Balance/ere0.json` est écrit par E0-5 seul et lu par E0-3, E0-4 et E0-5. Sa forme est fixée par `schemas/balance_ere0.schema.json` (**Proposition**) : densité de poussière (g/m²), les 4 outils (largeur, vitesse, réserve, disponible au départ), produits et prix (Crédits par kg), cm² par Point de Certification, Dossiers par scan, et la Matrice (clé, coût dans les trois monnaies, prérequis, effets). Vérification :

```
python -I tools/contracts/check_balance.py PanselinosPOC/Data/Balance/ere0.json
```

Elle contrôle le schéma, les clés d'outils (identiques à `ToolKey`), les collisions de `KeyToId`, les prérequis (existants, sans cycle) et la présence du nœud qui débloque l'autolaveuse. Les autres dossiers de données (`Data/Narrative/`, `Data/Heritage/`) n'ont qu'un lecteur, leur lot : leur forme est libre, pourvu que leurs clés suivent la règle 5.

## Propriété des dossiers (pour `tools/ci/proprietaires.json`, lot E0-11)

Le lot E0-0 possède : `PanselinosPOC/Source/PanselinosPOC/Public/Contracts/`, `PanselinosPOC/Source/PanselinosPOC/Private/Contracts/`, `tools/contracts/`, `docs/contrats/`. Une branche d'un autre lot qui modifie l'un d'eux doit échouer en CI. `Private/Contracts/` et `tools/contracts/` complètent la carte des lots, qui ne nommait que `Public/Contracts/` et `docs/contrats/` (règle du découpage : un nom de dossier désigne la paire Public/Private, et chaque lot a son `tools/<lot>/`).

## Écarts avec l'esquisse du découpage

| Esquisse | Contrat v1 | Pourquoi |
|---|---|---|
| Position dans le repère commun du POC | Repère lune-fixe | Indépendant de la georeference et du repli R8 ; GDD §4.1 |
| `CleanedM2`, `DustKg` en double | `CleanedCm2`, `DustG` en entiers | Déterminisme, « compté au cm² » (E0-1) |
| `TimeMs` en uint32 | `GameTimeMs` en int64, plus `DurationMs` | Pas de bouclage à 49 jours ; l'hôte contrôle la vitesse |
| `Apply(passage)` | `ApplyStroke(passage, limites)` | Réserve et outil effectif contrôlés par l'hôte |
| `Transaction` unique | `TxRequest` puis `TxRecord` | Sépare la commande de son issue ; idempotence explicite |
| `GameEvent::Value` en double | `Value` int64 et `Ref` uint64 | Entiers ; `Ref` contient un `CellId` |
| 7 contrats | 7 contrats + `PanViews.h` | E0-7 peut commencer sur des vues factices |

## Tester

```
cmake -S tools/contracts -B build/contracts -DCMAKE_BUILD_TYPE=Release
cmake --build build/contracts
ctest --test-dir build/contracts --output-on-failure
```

Le test compile chaque en-tête seul, instancie chaque type, implémente chaque interface par un faux minimal, vérifie les fonctions entières et la géométrie, et compare l'empreinte de la géométrie à la référence `cee10ebd9036a0cb` (g++ 13 et clang 18 ; clang aussi en `-DPAN_FAST_FP=ON`). Sous Windows, `tools/contracts/check_msvc.ps1` fait la même chose avec MSVC en `/fp:precise` puis `/fp:fast`.

## Journal des versions

- **v1** (5 décembre 2026) : première version, proposée par le lot E0-0.
- **v1.1** (15 décembre 2026, **Proposition** du lot E0-16, fusée et silo du hub) : ajouts seulement, rien n'est renuméroté.
  - Événements `fusee_pleine` (36), `fusee_decolle` (37), `fusee_livree` (38), `silo_engorge` (39), émis par l'hôte (E0-16).
  - `MachineId` : `RocketShuttle` (2), `RocketCargo` (3), `RocketHeavy` (4), et `MachineKey()` (clés `fusee_navette_cargo`, `fusee_cargo`, `fusee_gros_porteur` dans `schemas/balance_ere0.schema.json`). Seule l'autolaveuse termine la slice.
  - Canaux de commande des machines de l'hôte : `kFirstMachineChannel` (0xFF000000), `MachineChannel(n)`, `IsMachineChannel()`. Le pas de tir n° n vend chaque fusée sous `CommandId{ MachineChannel(n), numéro du vol }`.
  - `kVersion` reste à 1 dans cette proposition : le passer à 2 change `contracts_version` de `Data/Balance/ere0.json` (E0-5, que la PR 22 modifie aussi), la poignée de main de la coop, les sauvegardes et plusieurs empreintes. **À trancher à l'intégration** par le fil POC (passé à 2 en v2, ci-dessous).
- **v1.2** (15 décembre 2026, **Proposition** du lot E0-22, contrats et trésorerie du hub, à la demande du lot E0-18) : ajouts seulement, rien n'est renuméroté.
  - Contrat 5 : `TxKind::Build` (5), achat **répétable** d'un bâtiment du hub. `Target = BuildId = KeyToId(clé)`, `Quantity = 1`. Clés dans `kEra0BuildKeys` : `depot_avance`, `vestiaire` (les mêmes que `Pan::Hq::BuildKindKey`). Le coût est celui de `Data/Balance/hub_ere0.json` (`<clé>.cout`, lot E0-17), lu par l'économie (`LoadBuildCostsFromJson`) ; la Vérité débite ce coût, pas celui qu'annonce le client. Refus : `UnknownTarget` (bâtiment inconnu), `InvalidQuantity` (Quantity ≠ 1), `InsufficientFunds`. Aucun événement d'économie : le QG émet `balise_posee` ou `casier_attribue`.
  - Contrat 6 : les 11 événements du QG, valeur = 89 + `Pan::Hq::HqEventType`, tous de portée hôte, émis par E0-18 : `qg_etape` (90), `capsule_en_attente` (91), `capsule_descend` (92), `capsule_posee` (93), `livraison` (94), `emplacement_a_nettoyer` (95), `module_construit` (96), `balise_posee` (97), `depot_avance_ouvert` (98), `casier_attribue` (99), `agence_complete` (100). Sens de `Value` et `Ref` dans `kGameEventInfos`.
  - Identifiant `BuildId` dans le socle.
  - `kVersion` : voir v2 ci-dessous.
- **v2** (15 décembre 2026, lot E0-22) : `kVersion = 2`, pour que chaque lot sache qu'il a été écrit contre les ajouts v1.1 (fusée), v1.2 (hub) et `PanPlayer.h` (améliorations du joueur, PR 33). Rien n'est renuméroté. Conséquences : `contracts_version` = 2 dans tous les fichiers de `Data/` (Balance, hub, Launch, Hq, Heritage) et dans le schéma ; un client de version 1 est refusé à la poignée de main de la coop (`ProtocolMismatch`) ; une sauvegarde d'économie v1 est refusée ; empreintes de référence nouvelles : économie `20ee6d3d10b15038`, coop `d691a20bba5e7cc0`, launch `9c45fc14d1e3b94b` (les autres ne changent pas).
