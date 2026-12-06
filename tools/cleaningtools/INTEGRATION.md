# Intégration du lot E0-3 (pour le fil POC)

**Aucun fichier réservé n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/`, `Shaders/Regolith/`, ni les contrats. Le lot n'ajoute que des dossiers neufs : `Public|Private/CleaningTools/`, `Public|Private/Depot/`, `tools/cleaningtools/`. Il lit sans les modifier `GroundPatch/PanDetMath.h`, `../GroundPatch/PanFloatModel.h`, `Contracts/` et `PanMoon.h`.

## Ce qui entre dans le module

Tous les `.cpp` des nouveaux dossiers sont pris par UBT (`bUseUnity = false` déjà en place). Aucune dépendance de module nouvelle : `CesiumRuntime`, `Engine` et `Json` sont déjà listés ; le cœur n'utilise même pas `Json` (lecteur maison).

Deux classes Unreal :

- `UPanCleaningToolComponent` (composant, `BlueprintSpawnableComponent`) à poser sur `AMoonCharacter` ;
- `APanDepotActor` (acteur) à poser dans la carte de la slice.

## Étapes sur le PC

1. **Compiler** le module. La colle n'a été vérifiée dans le cloud que sur des en-têtes factices : les erreurs éventuelles reviennent au lot E0-3, qui corrige dans sa branche.
2. **Empreinte MSVC** : `powershell -ExecutionPolicy Bypass -File tools/cleaningtools/check_msvc.ps1`. Les deux configurations doivent afficher `empreinte outils 2c9bcd048cfa9ea2` et `OK`.
3. **Assets** (éditeur fermé) :
   ```
   UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
       -run=pythonscript -script="C:/Dev/Panselinos/tools/cleaningtools/cleaningtools_integrate.py" -unattended
   ```
   Crée `/Game/CleaningTools/M_PanDepotBeam` (faisceau du pylône). Sans lui, le faisceau prend le matériau par défaut.
4. **Brancher** (E0-12, mode de jeu de la slice), sur l'hôte et en solo :
   - créer un `Pan::CleaningTools::ToolHost` (avec `UPanCleaningToolComponent::LoadToolBalance()`), l'autorité de propreté de E0-1 et l'économie de E0-4 ;
   - sur chaque `UPanCleaningToolComponent` : `PanPlayerId`, `SetEventSink(bus)`, `SetEconomy(économie)`, `SetLocalAuthority(&ToolHost, &autorité)` ;
   - sur chaque `APanDepotActor` : `SetEconomy(économie)` ;
   - après chaque événement `achat` : `ToolHost::SyncEconomy` et `UPanCleaningToolComponent::RefreshEconomy`.
   En coop (E0-10) : `StrokeRouter`, `UnloadRouter`, `NextTxSeq`, `GameClockMs`, puis `ReceiveStrokeResult` et `ReceiveReserveFromHost` à la réception.
5. **Poser le dépôt** dans la carte de la slice. Proposition : à ~150 m de l'étage de descente d'Apollo 11, hors du rayon calme de 50 m (GDD §6) et hors des zones interdites de E0-8, posé au sol (le pylône s'aligne seul sur la verticale locale).

## Demande pour `Config/DefaultInput.ini` (fichier réservé)

Schéma de commandes proposé par le document de gameplay, figé dans `Public/CleaningTools/PanInputScheme.h`. Les actions d'entrée (Enhanced Input) sont à créer par le fil POC ; le composant expose les fonctions à appeler.

| Action | Clavier-souris (AZERTY) | Manette | Appelle | Ère |
|---|---|---|---|---|
| `IA_Pan_Deplacer` | Z Q S D | stick gauche | (déplacement existant) | 0 |
| `IA_Pan_Regarder` | souris | stick droit | (regard existant) | 0 |
| `IA_Pan_Sauter` | Espace | A | (saut existant) | 0 |
| `IA_Pan_ActionPrincipale` | clic gauche | gâchette droite | `StartPrimary` (appui), `StopPrimary` (relâché) | 0 |
| `IA_Pan_ActionSecondaire` | clic droit | gâchette gauche | `SetPrecision(true/false)` | 1 (voir README, question 1) |
| `IA_Pan_Interagir` | E | X | `Interact` | 0 |
| `IA_Pan_Visiere` | Tab | Y | visière (E0-7) ; choix d'outil par `EquipTool` | 0 |

Si une de ces touches est déjà prise par la balade du POC (vol, rover), le fil POC choisit ; seul compte que l'ère 0 tienne en 8 touches et qu'aucun outil n'ait de touche à lui.

## Correctif du 6 décembre 2026 : faisceau en ellipse

Constat du fil POC (`docs/captures/2026-12-06_soleil/pylone_depot_ellipse.png`) : au lieu d'une colonne, une ellipse jaune aplatie au-dessus de l'horizon. C'est un disque horizontal vu presque de profil (rapport ~6:1, donc vu à ~10° sous son plan) : un **couvercle** du cylindre `/Engine/BasicShapes/Cylinder`, rendu émissif par le matériau additif, alors que les flancs, eux, ne s'affichaient pas. Cause probable, non vérifiée faute d'éditeur dans le cloud : le fondu de `M_PanDepotBeam` lit la coordonnée V, et l'UV des flancs du cylindre du moteur ne va pas de 0 à 1 le long de la hauteur comme le lot le supposait. La capture `11_soleil` est prise depuis l'étage de descente, à ~150 m du dépôt, face au Soleil : le socle, à contre-jour, se confond avec le ciel noir.

Correctif (branche du lot E0-3) :

1. Le faisceau est un **tube ouvert** construit par le lot (`Pan::Depot::MakeBeamTube`, 12 côtés, `UProceduralMeshComponent`, module déjà listé dans `Build.cs`) : aucun couvercle, V = 1 au pied et 0 au sommet. Le matériau `M_PanDepotBeam` déjà créé sur le PC reste bon : **pas besoin de relancer le script d'assets**.
2. Le dépôt **se repose sur le sol statique** sous lui (tracé `ECC_WorldStatic` toutes les 2 s, en ignorant joueurs et objets) et recale la position du cœur (`Depot::SetPosition`, stock intact). La hauteur posée par `tools/slice/make_vs_ere0.py` (593,6 m) n'a plus à être exacte.
3. `APanDepotActor::GetMutableCore()` pour la session d'hôte (E0-10), à la place du `const_cast`.
4. Les correctifs du fil POC (largeur au point le plus proche de l'axe, regard de la caméra, directions Cesium normalisées) sont gardés tels quels.

## Captures attendues à l'intégration

Le lot ne voit rien dans le cloud. À l'intégration, avec le premier geste (E0-2) : le sillon de chaque outil au sol, soleil à 8° ; le pylône vu du dépôt, à 1 km et à 3 km.

Pour le pylône, proposition d'ajout au banc de captures (`UPanCaptureSubsystem::BuildViewpoints`, classe du POC, donc à poser par le fil POC), sous une option `-PanCaptureDepot`, avant le bloc `-PanCaptureSky`. Le dépôt est à 150 m à l'est de l'étage de descente (`make_vs_ere0.py`) ; les caméras sont au **nord** du dépôt, regard vers le sud, pour que le Soleil levé à l'est éclaire le socle de côté au lieu de le mettre à contre-jour :

```cpp
	// -PanCaptureDepot (lot E0-3) : pylône du dépôt vu de près, à 1 km et à 3 km, depuis le nord.
	if (FParse::Param(FCommandLine::Get(), TEXT("PanCaptureDepot")))
	{
		const double DepotLat = Apollo11Lat;      // 0,67416
		const double DepotLon = 23.478087;        // 150 m à l'est de l'étage de descente
		Add(TEXT("20_depot_15m"), 0.674655, DepotLon, 1.8, true, DepotLat, DepotLon, 8.0, false, 90.f);
		Add(TEXT("21_depot_1km"), 0.707138, DepotLon, 1.8, true, DepotLat, DepotLon, 50.0, false, 60.f);
		Add(TEXT("22_depot_3km"), 0.773094, DepotLon, 1.8, true, DepotLat, DepotLon, 60.0, false, 60.f);
		return;
	}
```

Attendu : à 15 m, le socle éclairé de côté et une colonne ambrée qui monte hors du cadre, plus vive au pied ; à 1 km, une colonne fine (~3 px) de toute sa hauteur au-dessus du sol ; à 3 km, le pied caché par l'horizon (2,4 km pour un œil à 1,7 m), le reste de la colonne visible. Captures à ranger dans `docs/captures/<date>_depot/`.
