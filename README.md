# Pansélinos

Jeu coopératif de nettoyage de la Lune à l'échelle 1:1, sous Unreal Engine 5.

- `Pansélinos _ Game Design Document v0.9.md` : le GDD.
- `PanselinosPOC/` : projet UE 5.8 du POC « Lune 1:1 » (terrain Cesium, gravité radiale, coop 2 joueurs).
- `tools/` : scripts d'installation et de mesure.

## Prérequis du POC

- Unreal Engine 5.8 (dernier patch 5.8.x), installé sur C:.
- Visual Studio 2022 avec la toolchain MSVC 14.44.35207 (forcée dans les `*.Target.cs`).
- Plugin Cesium for Unreal v2.32.0 dans `PanselinosPOC/Plugins/CesiumForUnreal/` (non versionné) :
  `powershell -File tools/install-cesium.ps1`.
- Un compte Cesium ion gratuit avec l'asset « Cesium Moon Terrain » ajouté depuis l'Asset Depot.
