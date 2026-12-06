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
   empreintes `devmenu_hote=dc8674f180e4568f`, `devmenu_coop=50638bdc2c96fbab`.
2. Régénérer le projet et compiler l'éditeur. Modules déjà utilisés par le POC : Engine, Slate, SlateCore,
   InputCore. Rien à ajouter dans Build.cs normalement ; si l'éditeur de liens réclame `ApplicationCore`
   ou `Projects`, c'est le seul ajout prévu.
3. Rien à brancher dans le mode de jeu : `UPanDevMenuSubsystem` (sous-système de monde) se crée seul hors
   Shipping, écoute `GameModePostLoginEvent` et donne un `APanDevMenuRelay` à chaque contrôleur.
   Dans une partie déjà commencée (PIE), il rattrape les contrôleurs présents.

## 2. Ce que la colle suppose du POC (à vérifier à la compilation)

- `UPanEra0Subsystem::GetEconomy()` (hôte : autorité ; client : miroir) et l'accès aux `ToolHost` / réserves.
- `APanCleaningNet::Get(World)->GetCleanliness()` renvoie un `const ICleanAuthority*`. Le menu le
  convertit en `CleanlinessAuthority*` modifiable (`const_cast`) pour « sol à neuf ». **Demande** : un
  `GetMutableCleanliness()` sur `APanCleaningNet`, comme `APanDepotActor::GetMutableCore()`.
- `APanPlayerController::TeleportOnFoot(lat, lon)` et `SwitchTo(EPanMode)`.
- `AMoonCharacter` (WalkSpeed, SprintSpeed) et `AMoonFlyer` (MinSpeedMs, MaxSpeedMs, SpeedPerAltitude) :
  le menu multiplie les valeurs d'origine, qu'il garde.
- `APanWorldSetup::SunElevationDeg / SunAzimuthDeg` : le menu les écrit et tourne la lumière directionnelle
  qui porte les ombres, plus `APanSky::SetSunDirection`. **Demande (facultative)** : un
  `APanWorldSetup::SetSun(élévation, azimut)` pour ne pas recopier le calcul de `SetupLighting`.
- `APanVisorHUD` : `bShowMeasures` (ligne « HUD de mesure ») et `GetModel()->IsMatrixOpen()` (mode d'entrée
  rendu à la fermeture du menu).

## 3. Demandes au POC

1. `GetMutableCleanliness()` (voir plus haut).
2. `HostSession::MarkTilesDirty(tuiles)` dans la coop (E0-10), pour que « sol à neuf » se recale tout de
   suite chez les clients. Sans ça, un client garde l'ancienne image d'une tuile jusqu'au prochain passage.
3. Déclarer en variables de console `pan.*` les bascules de rendu de vos lots : relief du creusé
   (`pan.Nettoyage.ProfondeurCm` de CleanFeel, PR #15) et affichage du masque. Le menu crée une bascule par
   variable booléenne `pan.*` sans autre code.
4. Touches : le menu prend **F7**. Les DebugExecBindings d'Unreal prennent F1 à F5 (modes de vue) ; si vous
   préférez une autre touche, `APanDevMenuRelay::MenuKey`.

## 4. Essai (toujours avec -RenderOffscreen)

1. Lancer `-game -RenderOffscreen` sur la carte de la balade avec un automate ou en PIE : ouvrir F7, lire
   le journal `LogPanDevMenu` (chaque commande de l'hôte y est écrite avec son résultat).
2. Essais conseillés : +100 000 CA puis « tout acheter » (le journal doit dire Ok, la visière les nœuds
   achetés) ; aperçu de l'autolaveuse et un passage (bande de 1,5 m) ; Soleil « nuit » ; « sol à neuf 10 m ».
3. Coop : « Lancer un 2e joueur (caché) » ouvre l'instance en `-RenderOffscreen -nosound`, journal
   `Pan_Joueur2.log`. Depuis le client, +10 000 CA doit apparaître chez les deux joueurs.
