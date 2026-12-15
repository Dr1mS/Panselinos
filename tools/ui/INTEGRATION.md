# Intégration du lot E0-7 (pour le fil POC et E0-12)

**Aucun fichier réservé n'est touché** : ni `.uproject`, ni `Build.cs`, ni
`Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni les contrats.
Le lot n'ajoute que `Public|Private/UI/` et `tools/ui/`. Il lit sans les modifier
les en-têtes de `Contracts/`, `Economy/`, `Narrative/`, `Heritage/`,
`CleaningTools/`, `Depot/`, `Cleaning/` (provisoire du POC), `PanGameMode.h` et
`PanPlayerController.h`.

## Ce qui entre dans le module

- Le cœur (`PanVisorText.cpp`, `PanVisorModel.cpp`) : C++ pur, compilé et testé
  dans le cloud (g++, clang C++20, clang fast-math).
- La colle Unreal (`SPanVisor.cpp`, `PanVisorHUD.cpp`) : **jamais compilée dans
  le cloud**. Les erreurs éventuelles reviennent au lot E0-7, qui corrige dans sa branche.
- Aucune dépendance de module nouvelle : `Slate`, `SlateCore`, `Json`,
  `CesiumRuntime`, `Engine`, `InputCore` sont déjà dans `Build.cs`.
- Aucun asset : le widget est construit en C++, les textes sont intégrés au
  module. Pas de script `ui_integrate.py` nécessaire.

## Étapes sur le PC

1. **Compiler** le module.
2. **Essayer sur la balade actuelle**, sans rien brancher : dans le mode de jeu,
   `HUDClass = APanVisorHUD::StaticClass()` (au lieu d'`APanHUD`). La visière
   s'affiche avec les compteurs provisoires du POC (outil, réserve, m² du joueur et
   de l'équipe, refus de zone patrimoniale). **F4** rend le HUD de mesure du POC.
3. **Brancher** (E0-12, mode de jeu de la slice), sur chaque machine, pour le HUD
   du joueur local :
   - `GetEventSink()` à abonner au bus d'événements de la partie (achats, ventes,
     scans, objectifs, déblocages, arrivées) ;
   - `SetEconomy(économie vue du joueur)` (lecture seule : portefeuille, Matrice) ;
   - en solo et sur l'hôte : `SetEconomyAuthority(autorité)` pour soumettre l'achat ;
     en coop (E0-10) : `PurchaseRouter` (envoie le `TxRequest` à l'hôte, qui le
     soumet ; la réponse revient par le bus) ;
   - `NextTxSeq` : **le même compteur** que `UPanCleaningToolComponent::NextTxSeq`
     (canal « transactions » partagé entre ventes et achats). Sans lui, le HUD
     prend celui du composant d'outils ;
   - `SetCleanliness(autorité de propreté E0-1)` pour la ligne de la cellule ;
   - `TeamCleanedCm2` (E0-1 `TeamCleanedCm2()` ou total répliqué par E0-10),
     `NumPlayers`, `GameClockMs` (horloge de l'hôte) ;
   - `SetLocalPlayerId(id)` si l'identifiant du joueur ne vient pas de
     `UPanCleaningToolComponent::PanPlayerId`.
   Sans branchement, chaque entrée retombe sur le POC : récit lu sur le composant
   `UPanNarrativeComponent` du contrôleur, outils sur le composant du pion, dépôt
   le plus proche dans la carte.
4. **Touches** : le HUD interroge Tab (Y à la manette) et F4 au Tick. Quand
   `IA_Pan_Visiere` existe, la lier à `ToggleMatrix()` et passer `bPollKeys` à
   faux (F4 reste une touche de débogage, à lier à `ToggleMeasures()` si besoin).
5. **Mesurer** en jeu : `stat slate` et `stat unit`, Matrice fermée et ouverte,
   4 joueurs ; critère **moins de 0,5 ms par image** pour l'interface. Le cœur
   coûte ~0,03 ms par mise à jour, 10 fois par seconde.
6. **Captures** en 1080p et 1440p (`r.SetRes 1920x1080w`, `r.SetRes 2560x1440w`) :
   début de partie, Matrice ouverte, réserve pleine, bord de la zone d'Apollo 11.
   Les comparer aux maquettes de `/mnt/project-files/visiere/`. Si le texte est
   trop petit en 1440p, vérifier la courbe d'échelle DPI du projet
   (`Config/DefaultEngine.ini`, fichier réservé) plutôt que les tailles du widget.

## Points à trancher par le fil POC

- **Clic gauche pendant que la Matrice est ouverte** : la Matrice met le jeu en
  mode « jeu et interface ». Un clic hors de la Matrice arrive encore au jeu et
  nettoie. Proposition : ne pas démarrer l'action principale quand
  `APanVisorHUD::GetModel()->IsMatrixOpen()` est vrai (dans la liaison de
  l'action principale, côté POC / E0-12).
- **Rien d'autre ne dessine sur le HUD** : `APanVisorHUD` remplace `APanHUD` comme
  `HUDClass` ; le HUD de mesure reste celui du POC, appelé tel quel sous F4.

## Attentes envers les autres lots

- **E0-6** : la table `PanNarrative` est enregistrée par `UPanNarrativeComponent`
  (le HUD la lit, sans la recharger).
- **E0-8** : `Data/Heritage/textes_fr.json`, objet `textes`, clés
  `patrimoine.<clé>.nom` et `codex.<clé>`.
- **E0-4** : un événement `achat` ou `achat_refuse` par commande d'achat, sinon le
  bouton « Acheter » se débloque seul après 4 s.
- **E0-10** : le total d'équipe répliqué sur chaque client (`TeamCleanedCm2`).

## Hub (lot E0-20)

Même règle : rien de réservé n'est touché, aucune dépendance de module nouvelle
pour la visière. La colle étendue (`SPanVisor.*`, `PanVisorHUD.*`) n'est **pas
compilée dans le cloud** ; les erreurs reviennent à E0-20.

Sans rien brancher, la boussole s'affiche déjà (cap tiré de la caméra et de la
géoréférence, dépôt le plus proche en repère « QG ») ; l'achat reste dans la
Matrice comme en E0-7 tant qu'aucun mur n'est fourni.

Branchements (E0-12 / intégration PC, vague 3), tous facultatifs :

- `CompassMarkers` : `Pan::Visor::AppendHqMarkers(HqAuthority, Out)` (QG, dépôts
  avancés, capsules en approche), puis les coéquipiers (`CompassKind::Teammate`,
  `ColorIndex` = casier 0..7, `Name` = `Literal(nom)`) et la station
  (`CompassKind::Station`, `bNoDistance`).
- `WallPoint` : `Pan::Visor::WallPointOf(Hq, Pan::Visor::HomeHqOf(Hq, Joueur), Out)`.
  Dès qu'il rend vrai, **on n'achète plus qu'au mur** (6 m).
- `LaunchState` : `Pan::Visor::LaunchFromPad(Pad.View(), Balance, PositionDuPas,
  PrixParKg)` (inclure `UI/PanHubVisorLaunch.h`, actif quand la PR 24 est fusionnée).
- Touche du mur : le HUD interroge `WallKey` (E) et `WallGamepadKey` près du mur.
  E est aussi l'interaction du dépôt et du globe : quand `IA_Pan_Interagir` est
  liée, appeler `OpenWall()` si `GetModel()->IsAtWall()`, avant les autres usages.
- Écrans du QG (mur, Indice) : `BuildEquipmentWall` et `IndexBoard` produisent le
  contenu ; le support (mesh d'E0-21 + `UWidgetComponent`, module `UMG` à ajouter
  au `Build.cs`) reste à poser. Voir les maquettes `/mnt/project-files/visiere_hub/`.

Captures à refaire en 1440p : boussole au pas de tir pendant un décollage,
Matrice loin du mur, Matrice au mur ; les comparer aux maquettes.

### Attentes du hub envers les autres lots

- **E0-6 / E0-21** : les répliques `obj_premier_depot` (« Videz une réserve au
  dépôt ») et `obj_balayette` (« Achetez la balayette dans la Matrice ») parlent
  encore du dépôt et de la Matrice ; avec le hub, c'est la trémie et le mur du QG.
- **E0-16** : `SaleCompleted` sur le canal machine (joueur ≥ `0xFF000000`) à la
  livraison sur Terre ; la visière en fait « Livraison reçue sur Terre ».
- **E0-18** : l'emplacement du mur (`hall`, sinon `capsule_equipe`) ; une clé
  d'emplacement `mur` dédiée serait plus simple si le hall change de forme.
