# Intégration du lot E0-1 (pour le fil POC)

**Aucun fichier réservé n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/`, `Shaders/Regolith/`, ni les contrats. Le lot n'ajoute que des dossiers neufs : `Public/Cleanliness/`, `Private/Cleanliness/`, `tools/cleanliness/`.

**Ce qui entre dans le module.** Les trois `.cpp` de `Private/Cleanliness/` sont pris par UBT dès la fusion (`bUseUnity = false` déjà en place). Ils ne dépendent que des contrats (`Contracts/PanContracts.h`, `Private/Contracts/PanContractsGeometry.cpp`) et du lot B en lecture seule (`GroundPatch/PanCubeSphere.h`, `GroundPatch/PanDetMath.h`, `../GroundPatch/PanFloatModel.h`). Aucune dépendance de module nouvelle, aucune classe Unreal.

## À vérifier sur le PC, une fois

1. Compilation du module sans nouvel avertissement (le cœur passe `-Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror` sous g++ et clang).
2. Empreinte MSVC : `powershell -ExecutionPolicy Bypass -File tools/cleanliness/check_msvc.ps1`. Les deux configurations doivent afficher `empreinte propreté 06e18d3855e0051d`, `OK`, puis les mesures du banc et `OK`.

## Remplacer l'implémentation provisoire du premier geste (E0-2)

Le cœur garde exactement les interfaces des contrats : là où la version provisoire crée son `IMaskTiles` / `ICleanAuthority`, créer une `Pan::Cleanliness::CleanlinessAuthority` (elle implémente les deux).

```cpp
#include "Cleanliness/PanCleanliness.h"

Pan::Cleanliness::CleanlinessConfig Cfg;
Cfg.bAuthority = bIsHost;                 // hôte : true ; client : false
Cfg.DustDensityGPerM2 = DensiteDepuisEquilibrage; // dust.surface_density_g_per_m2 de Data/Balance/ere0.json
Authority = MakeUnique<Pan::Cleanliness::CleanlinessAuthority>(Cfg);
Authority->SetEventSink(&BusDesEvenements);  // passage_refuse, premier_m2, palier_surface (hôte)
Authority->SetForbiddenZones(ZonesDeE0_8);
```

Chaque trame (ou chaque seconde) : `Authority->UpdateResidency(Positions)`, avec les positions **lune-fixes** (m) de tous les joueurs sur l'hôte, du joueur local sur un client (conversion : `ACesiumGeoreference::TransformUnrealPositionToEarthCenteredEarthFixed`, cm → m). Le coût est négligeable tant que personne n'a parcouru 8 m ; sinon un balayage de 2 à 4 ms.

Passages : sur l'hôte, `ApplyStroke(Passage, Limites)` ; diffuser les passages acceptés (`ReplicatedStroke`) ; sur chaque client, les rejouer dans l'ordre avec `ApplyStroke` : les tuiles communes ont les mêmes octets (`MaskHash`, `TileHash` pour le vérifier).

### Dans `APanCleaningNet` (version provisoire de main, commit 2d9d320)

1. `State` : `MakeShared<Pan::Cleanliness::CleanlinessAuthority>(Cfg)` au lieu de `Pan::Provisional::FCleaning`, avec `Cfg.bAuthority = HasAuthority()` (à fixer dans `BeginPlay`, le rôle n'est pas connu dans le constructeur) et la densité de poussière d'équilibrage (le provisoire utilisait 100 g/m²).
2. Résidence, nouveau et indispensable : dans `Tick`, `State->UpdateResidency(...)` avec les positions lune-fixes des pions (tous sur l'hôte, le pion local sur un client). Sans cela un client n'a aucune tuile et rejoue tout en `NotLoaded` ; l'hôte, lui, charge seul les tuiles sous chaque passage.
3. Rejeu sur un client : `NotLoaded` est normal pour un passage loin du joueur local (la tuile lui arrivera par `ImportTile`) ; garder l'avertissement « copie désynchronisée » pour les autres refus seulement.
4. Fenêtre de rendu : dimensionner `Buffer` avec `F.TexelsPerSide` (768 ici, 800 dans le provisoire). Les texels sont des couvertures 0..255 ; les marges des tuiles voisines contiennent les mêmes traces, donc les reporter toutes dans la fenêtre ne change rien.
5. `Pan::Provisional::kProvisionalReserveG` (réserve) n'est pas du ressort de E0-1 : il vient de E0-3 et de `Data/Balance/`.

## Rendu du masque (E0-2)

- Tuiles à afficher : `TilesNear(PositionCamera, 160 m, Ids)`. Pour chaque tuile : `GetTileFrame` (repère), puis, si `TileRevision` a changé depuis la dernière copie, `CopyTexels(Id, 0, 0, 768, 768, Buffer)` vers une texture R8 de 768 × 768 (ou seulement la région touchée). Valeur = couverture 0..255 : `CleanMask = V / 255`, branché sur l'entrée `CleanMask` de `M_Regolith` (`Regolith_CleanDarken = 0,35`).
- Point du sol → texel : **projection centrale** sur le plan de la tuile, comme le tracé : `K = (Origin·Up) / (P·Up)`, `Q = K·P − Origin`, `u = Q·East / TexelSizeM`, `v = Q·North / TexelSizeM` (en texels, origine au coin du texel 0). `CleanlinessAuthority::WorldToTexel` fait ce calcul en C++. Une projection orthogonale décale l'image de ~1,6 cm au bord d'une tuile à Apollo 11 (sol à −1 900 m).
- Précision : les coordonnées lune-fixes (~1,7 × 10⁶ m) ne tiennent pas en flottant 32 bits dans un shader (pas de 12 cm). Passer au matériau des positions relatives à la tuile, calculées en double sur le CPU (par exemple l'origine de la tuile dans le repère Unreal de la caméra, puis `East`, `North` et `TexelSizeM`).
- Les marges des tuiles voisines se recouvrent et contiennent les mêmes traces : n'importe quelle tuile qui couvre un pixel donne la bonne valeur. La plus simple : celle de `TileIdAt(point)`.

## Joueur qui arrive (E0-10)

`ExportTile` sur l'hôte pour chaque tuile proche (1 % de 576 Ko en moyenne pour un sol balayé), `ImportTile` sur le client. Les cumuls de cellule voyagent à part : `TakeCellDeltas` sur l'hôte (Vérité), `SetCellCleaned` sur le client.

## Sauvegarde

`SaveState` / `LoadState` (cellules, joueurs, tuiles chargées et au repos). Après un `LoadState`, les tuiles se rechargent au premier `UpdateResidency`.
