# Intégration du lot « sol proche » (pour le fil POC)

**Aucun fichier réservé n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`,
ni les classes du POC (`PanGroundPatchActor`, `PanWorldSetup`…), ni `GroundPatch/`, `Cleanliness/`, `Coop/`,
`Shaders/Regolith/`, ni les contrats. Le lot n'ajoute que des dossiers neufs :
`Public/GroundDetail/`, `Private/GroundDetail/`, `PanselinosPOC/Shaders/GroundDetail/`, `tools/grounddetail/`.

**Propriété (E0-11).** Le lot n'est pas encore déclaré dans `tools/ci/proprietaires.json`. Demande au lot E0-11 :
ajouter un lot « Sol proche » avec le module `GroundDetail` et les dossiers `tools/grounddetail/`,
`PanselinosPOC/Shaders/GroundDetail/`. En attendant, ces chemins appartiennent au fil POC, comme toute la branche.

**Ce qui entre dans le module.** Les quatre `.cpp` de `Private/GroundDetail/` sont pris par UBT dès la fusion. Ils
ne dépendent que des contrats, du lot B en lecture seule (`GroundPatch/PanGroundPatch.h`, `PanCubeSphere.h`,
`PanDetMath.h`, `../GroundPatch/PanFloatModel.h`) et de la propreté (E0-1, `CleanlinessAuthority` : fonctions
statiques de repère de tuile). Aucune dépendance de module nouvelle, aucune classe Unreal.

## À vérifier sur le PC, une fois

1. Compilation du module sans nouvel avertissement.
2. `powershell -ExecutionPolicy Bypass -File tools/grounddetail/check_msvc.ps1` : mêmes lignes `EMPREINTE` que
   `empreintes_reference.json`, puis `OK`, en `/fp:precise` et en `/fp:fast`. Avant le correctif du soir
   6 décembre, MSVC donnait `cailloux` 9d5dbbd720c23e65 : les fonctions inline de `PanGroundDetailCommon.h`
   (produits scalaires, normalisation) étaient définies avant le `PAN_FP_STRICT_BEGIN` des `.cpp`, donc
   compilées en `/fp:fast` avec FMA. Elles sont maintenant dans le flottant strict. Reproduit et vérifié avec
   clang en `-ffp-contract=on` (même règle que MSVC : FMA permis hors pragmas), qui est désormais le mode
   fast-math de ce lot en CI. Si `patch_test` diffère, c'est l'entrée (lot B) qui a changé, pas le semis.
3. `python tools/grounddetail/check_shaders.py` : les trois `.ush` compilent avec dxc (non fait dans le cloud).

Essais en jeu : toujours avec `-RenderOffscreen` (aucune fenêtre).

## Chantier 1 : les pierres

### Maillages

```
build\grounddetail\Release\export_rocks.exe build\grounddetail\rocks
```
puis, dans l'éditeur, `tools/grounddetail/import_rocks.py` (argument : ce dossier). Résultat :
`/Game/GroundDetail/Rocks/SM_Caillou_00..11` (sans Nanite) et `SM_Bloc_00..11` (Nanite). Les OBJ sont en mètres et
Unreal les lit en centimètres : un maillage importé fait 1 cm de diamètre, d'où le facteur 100 ci-dessous. Les OBJ
portent des UV (projection selon l'axe dominant de la normale) : plus d'ensure d'Interchange à l'import.

### Blocs du patch (remplacer les sphères aplaties)

Dans `APanGroundPatchActor`, à la place du HISM unique de sphères : 12 HISM (un par `SM_Bloc_xx`), même collision
`BlockAll`. Pour chaque `PanGround::Rock` :

```cpp
#include "GroundDetail/PanRockMesh.h"
const int Var = Pan::GroundDetail::RockVariantForSeed(Rk.seed, 12);
const Pan::GroundDetail::RockPlacement Pl = Pan::GroundDetail::RockPlacementForSeed(Rk.seed);
const double D = 2.0 * Rk.radiusM;                       // diamètre (m)
const double H = D * MeshHeightM[Var] * Pl.ScaleZ;       // MeshHeightM = RockMesh::HeightM de la variante
const FVector P = E * Rk.pos.x + N * Rk.pos.y + U * (Rk.pos.z - Pl.Burial * H);
// Rotation : lacet Pl.YawRad autour de U, puis inclinaisons Pl.TiltXRad / Pl.TiltYRad.
// Échelle : FVector(100 * D, 100 * D, 100 * D * Pl.ScaleZ)   (maillage de 1 cm)
```
`MeshHeightM` : appeler `BuildRockMesh(RockStyle::Fractured, Var, 4).HeightM` une fois au démarrage (déterministe), ou
lire la hauteur du maillage importé. La hash du lot B ne change pas (seul l'affichage change).

### Cailloux semés

Un composant (ou le même acteur) garde 12 HISM `SM_Caillou_xx`, **sans collision**, `NumCustomDataFloats = 2`,
matériau des cailloux avec `Pebble.ush`. Quand le joueur local a bougé de plus de 2 m (ou à chaque nouveau patch) :

```cpp
#include "GroundDetail/PanPebbles.h"
Pan::GroundDetail::PebbleParams Params;            // défauts = proposition
Params.Exclusions = DisquesPatrimoine;             // mêmes disques que le patch (E0-8)
std::vector<Pan::GroundDetail::PebbleInstance> Out;
Pan::GroundDetail::ScatterPebbles(Resultat, GraineDeLaPartie, JoueurX, JoueurY, Params, Out);
```
`JoueurX/Y` : position du joueur dans le repère du patch (comme `Rock::pos`). Chaque instance : position
`E*X + N*Y + U*(Z - Burial * Squash * D * HauteurDuMaillage)` (HauteurDuMaillage = `RockMesh::HeightM` de `SM_Caillou_<Variant>`), lacet `YawRad`, inclinaisons, échelle
`(100*D, 100*D, 100*D*Squash)`, `CustomData[0] = Albedo`, `CustomData[1] = Flags`. Coût mesuré : 6,6 ms pour tout le
disque de 60 m ; pour ne pas le payer d'un coup, ne régénérer que les cellules entrées ou sorties (les instances
d'une cellule ne dépendent que de la graine, de la cellule et de la classe : `PebbleCellsNear` +
`GeneratePebbleCell`). Pas de réseau : chaque machine sème les mêmes.

Matériau des cailloux : `PebbleCleanScale(Flags, CleanMask)` avec le masque de propreté lu **à la position de
l'instance** (même lecture que le sol, E0-2), puis `PebbleCleanWpo` en World Position Offset : les graviers de moins
de 3 cm disparaissent dans le propre. Albédo : `PebbleAlbedo(AlbedoDuSol, CustomData[0], HauteurRelative)`. Les
cailloux gardés dans le propre ne prennent pas le blanc-gris : c'est de la roche, pas de la poussière.

## Chantier 2 : le pas

### Hôte

Un `Pan::GroundDetail::StepTracker` par joueur, un `FootprintStore` par machine. À chaque tick de l'hôte :

```cpp
std::vector<Pan::GroundDetail::StepOut> Steps;
Tracker[Joueur].Update(PiedsLuneFixe, NormaleDuSol, bAuSol, Dt, GraineDeLaPartie, Joueur, Steps);
for (const auto& S : Steps)
{
    Pan::GroundDetail::FootprintEvent Ev;
    if (Store.MakeFootprint(&Authority, S.Where, S.Forward, S.DepthM, S.bLeft, ++HostOrder, Ev))
    {
        Store.Apply(Ev);
        Diffuser(Ev);       // 20 octets : EncodeFootprintEvent
    }
}
```
`PiedsLuneFixe` : position des pieds en m lune-fixes (`TransformUnrealPositionToEarthCenteredEarthFixed`, cm → m).

### Ordre avec les passages (important)

Empreintes et passages d'outil doivent être appliqués **dans le même ordre sur toutes les machines**, sinon un
passage efface une empreinte chez l'hôte et pas chez le client. Ce qui garantit l'ordre, c'est le **canal** : le
message `Footprint` (78) passe sur le même canal fiable ordonné que `ReplStroke`, et l'hôte pousse chaque
message au moment où il l'applique lui-même. Le champ `Order` de l'empreinte n'est qu'une étiquette (il entre dans
`StateHash`, identique partout puisqu'il voyage avec l'empreinte) : le compteur propre `FootprintOrder` de
l'intégration convient, **inutile de passer au `HostOrder` commun** et de changer l'empreinte coop.

Trois règles à tenir dans la colle (vérifiées par `test_grounddetail`, qui rejoue ce journal) :

1. **Hôte** : appliquer puis pousser dans le même ordre. Empreinte : `Store.Apply` puis `BroadcastFootprint`. Passage :
   `ApplyStroke` du masque, `Store.ApplyStroke` (dans `OnStrokeApplied`), diffusion `ReplStroke`, sans autre
   empreinte entre les deux.
2. **Même intérêt que les passages** : `ReplStroke` ne part que vers les joueurs qui tiennent une tuile touchée
   (`C.Held`). Une empreinte doit suivre la même règle : ne l'envoyer qu'aux connexions dont `C.Held` contient
   `Ev.Tile`. Sinon un client garde des empreintes sur une tuile dont il ne reçoit pas les passages, et elles ne
   s'effacent plus chez lui.
3. **Client** : message `Footprint` → `DecodeFootprintEvent` puis `Store.Apply` ; passage rejoué → **après**
   `Authority.ApplyStroke(Passage)`, `Store.ApplyStroke(Authority, Passage)`.

### Arrivée d'un joueur, tuile demandée, réparation, sauvegarde

Les empreintes déjà au sol voyagent avec la tuile du masque. Partout où l'hôte envoie `TileData` (arrivée, tuile
demandée, réparation après `TileCheck`), envoyer **juste après, sur le même canal**, `Store.ExportTile(Tuile)`
(toujours vrai : une tuile sans empreinte donne un instantané vide, qui vide la tuile chez le client). Le client fait
`Authority.ImportTile` puis `Store.ImportTile`. Sur `TileRelease` : `Store.ReleaseTile(Tuile)`. Contrôle tuile par
tuile : `Store.TileHash(Tuile)` (même usage que `TileCheck`). Sauvegarde : `SaveState` / `LoadState`.

Le test rejoue la moitié du journal, envoie masque puis empreintes de 4 tuiles à un joueur qui arrive, rejoue la
suite : empreintes identiques à l'hôte, tuile par tuile.

### Traces d'Apollo 11

Au chargement du site : `HeritageTrailEvents(Polyligne, Graine, StepParams(), Events)` puis `Store.Apply` sur chaque
événement, sur chaque machine (pas de réseau : même polyligne partout). Polylignes : les traces du lot E0-8
(`Data/Heritage/apollo11.json`, positions estimées, à affiner). Ces empreintes ne s'effacent jamais.

### Rendu

Pour chaque tuile proche dont `Store.TileRevision(Tuile)` a changé : un décalque par empreinte, matériau
`M_Empreinte` (`footprint_material.py`, écrit par le fil POC : relief seul, lit le masque et le creusé de CleanFeel).
Position : `FootprintCenterAtRadius(Repère de la tuile, Empreinte, RayonDesPieds)` puis une trace courte vers le sol.
**Ne pas prendre `FootprintCenter` tel quel** : les tuiles du masque sont sur la sphère de référence, ce point est à
~600 m sous le sol au site d'Apollo 11. Cap `FootprintYawRad` dans le plan (East, North) de la tuile, profondeur
`FootprintDepthM`, drapeaux. Repère du décalque (DeferredDecal.usf) : orienté par `MakeFromXZ(-Haut, Avant)`, UV
x vers la pointe, UV y vers la droite du pied : `FootprintDecalPos(UV, Taille)` dans `Footprint.ush`, et le signe de la
composante y de la normale change (fait dans `M_Empreinte`).
`CleanMask` : le masque de propreté à cet endroit. Carte « sol piétiné » (`TrampleMap`, 32 × 32 par tuile) : une
texture R8 par tuile, -15 % d'albédo au maximum (PROPOSITION). Afficher jusqu'à ~25 m.

### Poussière soulevée

À chaque pas affiché (hôte et clients, sans réseau) : `DustKickForStep(Profondeur, Vitesse, CurseurPoussière)` puis
`SampleDustKick(Kick, Graine du pas)` → particules Niagara (position et vitesse initiales, gravité 1,62 m/s², aucune
traînée, durée `LandS`). Repère du pas : x = avant, y = gauche, z = haut. Le curseur « poussière plus visible » du
créateur (GDD §6) passe dans `Visibility`.

## Chantier 3 : l'ombre du micro-relief

1. Sur le PC, après `make_textures.py` : `python tools/grounddetail/bake_horizon.py --exe build\grounddetail\Release\bake_horizon.exe`
   → `art/regolith/regolith_grain_horizon0.png` et `horizon1.png`.
2. Import : sans sRGB, compression BC7 (ou sans perte si on voit des marches), mêmes réglages d'adressage (Wrap)
   que la texture grain.
3. Dans `Regolith.ush` (fichier du POC, à modifier par lui) : inclure `/Project/GroundDetail/MicroShadow.ush`, et dans
   la lecture de la couche **grain** seulement, pour chaque plan biplanaire :
   ```hlsl
   float3 AxisU, AxisV; RegolithPlaneAxes(Axis, Desc.bSwap, AxisU, AxisV);
   const float2 SunUv = MicroShadowSunUv(SunDirection, AxisU, AxisV, float2x2(1, 0, 0, 1)); // M de la variante si anti-tuilage
   const float Lit = MicroShadowLit(Horizon0, Horizon0Sampler, Horizon1, Horizon1Sampler, Uv, UvDdx, UvDdy,
                                    SunUv, dot(SunDirection, NormaleGeometrique), 0.02);
   ```
   puis mélanger `Lit` avec les mêmes poids que la couche grain (1 au-delà de son fondu, ~12 m) et multiplier la
   **part directe** de BaseColor par le résultat (pas l'émissif de débouchage). Le sol nettoyé blanc-gris
   (CleanFeel) garde la même ombre sur son relief creusé.
4. Coût attendu : 2 lectures de texture de plus dans la couche grain. À mesurer (cible : < 0,3 ms à 1440p).

Aperçu dans le cloud (texture grain 512², Soleil à 4° et 12°) : `/mnt/project-files/details_sol/ombre_microrelief.png`.
