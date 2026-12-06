# Lot E0-13 (menu de test) : notice pour le fil POC

Ce lot n'a touché **aucun fichier réservé au POC** (.uproject, Build.cs, Target.cs, Config, Maps,
GroundPatch/, Sky/, Shaders/Regolith/, classes existantes). Tout est dans des dossiers neufs :

- `Public/DevMenu/`, `Private/DevMenu/` du module PanselinosPOC ;
- `tools/devmenu/` (tests CMake, README des choix, ce fichier) ;
- `tools/ci/proprietaires.json` : entrée E0-13 ajoutée, et `tools/ci/tests/test_ci.py` attend 13 lots au
  lieu de 12 (une ligne). Ces deux fichiers appartiennent à E0-11 : à relire.

La colle Unreal **n'a pas été compilée** (pas d'Unreal dans le cloud). Le cœur pur passe sous g++ C++17,
clang C++20 et clang fast-math.

## 1. Compiler

1. `powershell -ExecutionPolicy Bypass -File tools/devmenu/check_msvc.ps1` : deux fois « OK » et les
   empreintes `devmenu_hote=dc8674f180e4568f`, `devmenu_reglages=b2e8aca50cdb4882`, et `devmenu_coop`
   `7f690d6dc16f329b` sur integ/cleanfeel (règles coop de la PR 15 ; `50638bdc2c96fbab` sur main).
2. Régénérer le projet et compiler l'éditeur. Modules déjà utilisés par le POC : Engine, Slate, SlateCore,
   InputCore. Rien à ajouter dans Build.cs normalement ; si l'éditeur de liens réclame `ApplicationCore`
   ou `Projects`, c'est le seul ajout prévu.
3. Rien à brancher dans le mode de jeu : `UPanDevMenuSubsystem` (sous-système de monde) se crée seul hors
   Shipping, écoute `GameModePostLoginEvent` et donne un `APanDevMenuRelay` à chaque contrôleur.
   Dans une partie déjà commencée (PIE), il rattrape les contrôleurs présents.

## 2. Ce que la colle suppose du POC (à vérifier à la compilation)

- `UPanEra0Subsystem::GetEconomy()` (hôte : autorité ; client : miroir) et l'accès aux `ToolHost` / réserves.
- `APanCleaningNet::GetMutableCleanliness()` pour « sol à neuf » : ajouté par le POC sur integ/cleanfeel
  (commit d08e2aa), **absent de main**. La PR 16 ne compile donc qu'avec integ/cleanfeel, ou après sa fusion.
- Correctifs MSVC du POC repris dans la PR (commit 13e1688) : constructeurs `FVTableHelper` de
  `UPanDevMenuSubsystem` et `APanDevMenuRelay`, couleur `ErrorColor` dans SPanDevMenu.
- `APanPlayerController::TeleportOnFoot(lat, lon)` et `SwitchTo(EPanMode)`.
- `AMoonCharacter` (WalkSpeed, SprintSpeed) et `AMoonFlyer` (MinSpeedMs, MaxSpeedMs, SpeedPerAltitude) :
  le menu multiplie les valeurs d'origine, qu'il garde.
- `APanWorldSetup::SunElevationDeg / SunAzimuthDeg` : le menu les écrit et tourne la lumière directionnelle
  qui porte les ombres, plus `APanSky::SetSunDirection`. **Demande (facultative)** : un
  `APanWorldSetup::SetSun(élévation, azimut)` pour ne pas recopier le calcul de `SetupLighting`.
- `APanVisorHUD` : `bShowMeasures` (ligne « HUD de mesure ») et `GetModel()->IsMatrixOpen()` (mode d'entrée
  rendu à la fermeture du menu).

## 3. Demandes au POC

1. Fait : `GetMutableCleanliness()`.
2. `HostSession::MarkTilesDirty(tuiles)` dans la coop (E0-10), pour que « sol à neuf » se recale tout de
   suite chez les clients. Sans ça, un client garde l'ancienne image d'une tuile jusqu'au prochain passage.
3. Les cibles des réglages listées en section 4. Toute autre variable booléenne `pan.*` devient une
   bascule de la section Rendu sans autre code (affichage du masque, par exemple).
4. Touches : le menu prend **F7**. Les DebugExecBindings d'Unreal prennent F1 à F5 (modes de vue) ; si vous
   préférez une autre touche, `APanDevMenuRelay::MenuKey`.

## 4. Réglages (section en tête du menu)

Les cibles sont trouvées par leur nom : rien à brancher, et une cible absente rend sa ligne « en attente »
(grisée) sans casser la compilation. Fichier de l'utilisateur : `Saved/Panselinos/Reglages.txt` (jamais
Config/). **Jouer.bat n'a besoin d'aucune option** : les réglages sont relus seuls. En `-RenderOffscreen`
(essais automatiques), le fichier est ignoré ; `-PanReglages` le force, `-PanNoReglages` le coupe.

Déjà là sur main : exposition, exposition de nuit, ombres débouchées (`APanWorldSetup`), Terre et étoiles
(`APanSky`), couleurs accentuées et sol vu de loin (`MPC_Lune.Regolith_ColorAccent`, `Regolith_CleanDarken`),
finesse Cesium. Avec la PR 15 : profondeur du creusé (`pan.Nettoyage.ProfondeurCm`) et relief
(`CleanFeelRelief`).

**Demandes** (chacune allume une ligne « en attente ») :

| Ligne | Cible attendue | Qui |
|---|---|---|
| Sensibilité de la souris | `UPROPERTY() double MouseScale` sur `APanPlayerController` (aujourd'hui simple membre) | POC |
| Clarté du fond nettoyé | paramètre `CleanFeelFloorAlbedo` de MPC_Lune (défaut 0,22), lu par CleanFeel.ush au lieu de la constante `FloorAlbedo` | creusé (PR 15) |
| Texture sale gardée | `CleanFeelFloorTexture` (défaut 0,15), au lieu de `FloorTexture` | creusé |
| Teinte du fond | `CleanFeelFloorTint` (−1 bleuté à +1 beige, défaut 0), nouveau | creusé |
| Largeur minimale du trait | variable `pan.Brosse.LargeurMinMm` (défaut 2) lue par la tête d'outil (`MinWidthMm`) | creusé / E0-3 |
| Angle qui coupe le trait | variable `pan.Brosse.AngleCoupureDeg` (défaut 12) (`BendDeg`) | creusé / E0-3 |
| Poussière plus visible | variable `pan.Poussiere.Visibilite` (0 = réel, à 1 au plus visible) | creusé (poussière) |

Les deux réglages de brosse et les écarts au réel sont « de la partie » : l'hôte les tient et les renvoie à
tous (RPC `ServerSetTuning`, `ServerRequestTuning`, `ClientTuning` du relais). La tête d'outil de chaque
joueur doit donc lire la variable sur sa machine ; l'hôte, lui, juge toujours le débit (E0-1).

## 5. Essai (toujours avec -RenderOffscreen)

1. Lancer `-game -RenderOffscreen` sur la carte de la balade avec un automate ou en PIE : ouvrir F7, lire
   le journal `LogPanDevMenu` (chaque commande de l'hôte y est écrite avec son résultat).
2. Essais conseillés : +100 000 CA puis « tout acheter » (le journal doit dire Ok, la visière les nœuds
   achetés) ; aperçu de l'autolaveuse et un passage (bande de 1,5 m) ; Soleil « nuit » ; « sol à neuf 10 m ».
3. Réglages : lancer avec `-PanReglages`, changer l'exposition et la profondeur, relancer : les valeurs
   sont relues (message à l'écran, journal `LogPanDevMenu`) ; Entrée sur une ligne la remet par défaut.
4. Coop : « Lancer un 2e joueur (caché) » ouvre l'instance en `-RenderOffscreen -nosound`, journal
   `Pan_Joueur2.log`. Depuis le client, +10 000 CA doit apparaître chez les deux joueurs.
