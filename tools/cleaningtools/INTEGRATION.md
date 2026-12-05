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

## Captures attendues à l'intégration

Le lot ne voit rien dans le cloud. À l'intégration, avec le premier geste (E0-2) : le sillon de chaque outil au sol, soleil à 8° ; le pylône vu du dépôt, à 1 km et à 3 km.
