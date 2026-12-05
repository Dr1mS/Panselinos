# GroundPatch : géométrie fine du sol autour du joueur (lot B)

C++17 pur, sans aucun `#include` Unreal. Génère de façon déterministe un patch de sol de 512 × 512 m au pas de 0,5 m (1 025 × 1 025 sommets) autour d'un point de la Lune. Le relief combine la hauteur brute fournie par l'appelant, un bruit fractal contraint, de petits cratères de 1 à 60 m et des blocs. Le résultat est le même octet pour octet sur toutes les machines de la partie.

Base : GDD v0.9 (§2.4 cube-sphère, §2.5 détail procédural, §7.2 modules), relu sur le PC le 2026-12-05 après un premier jet, et l'étude « rendre le sol lunaire beau à hauteur de joueur » (approche C, patch local). Tout ce que le GDD ne dit pas est marqué *Proposition*.

## Ce que dit le GDD et ce que fait le code

| GDD v0.9 | Code |
|---|---|
| §2.5.1 « 59 m → 5 m : bruit fractal contraint (le relief réel fixe la basse fréquence) et adoucissement des cratères selon l'âge » | Bruit 3D de 48 à 6 m, moyenne nulle ; relief moyen des cratères retiré ; profils de cratères adoucis selon un état de dégradation |
| §2.5.2 « Petits cratères (1–60 m) : loi de puissance, modulée par l'âge géologique (mers = moins de cratères), semis déterministe identique sur tous les PC » | Loi cumulée D⁻² de 1 à 60 m ; modulation locale par `craterDensityAt` ; semis par cellule de cube-sphère, hash identique partout |
| §2.5.3 « Blocs : PCG + Nanite, plus denses autour des cratères frais » | Blocs de fond + champs de blocs autour des cratères frais ; positions et graines fournies, l'instanciation reste au POC |
| §2.4 « cube-sphère hiérarchique : niveau 11, 6 × 4¹¹ ≈ 25 millions de cellules de ~1,5 km² » | Même numérotation des niveaux (4^L cellules par face) ; niveau 11 = 1,5 km² en moyenne. Projection, ordre des faces et format d'identifiant non fixés par le GDD : *Proposition* |
| §7.2 module `PanCore` : « coordonnées sphériques double précision, cube-sphère » | `PanCubeSphere` et `PanDetMath` ont vocation à rejoindre `PanCore` quand le module existera ; le patch irait dans `PanTerrain` (« procédural ») |
| §2.2 « tout ce que le joueur voit à pied doit être généré » ; préambule : « nettoyer » ne modifie pas la géométrie | Le patch est statique : il ne se déforme pas en jeu |

## Résultats mesurés (banc, conteneur Linux à 4 cœurs, échantillonneur synthétique)

| Mesure | Cible | Résultat |
|---|---|---|
| Temps par patch, 1 thread | ≤ 200 ms | 70 à 110 ms selon la charge de la machine |
| Temps par patch, 4 threads (`ParallelFor`) | | 41 à 51 ms |
| Hash stable entre exécutions et entre 1 et 4 threads | identique | identique (10 patchs sur 10) |
| Hash entre compilateurs et options | identique | identique : gcc -O0/-O2/-O3 -march=native (AVX2+FMA), clang -O3 -march=native, clang -ffast-math -ffp-contract=off |
| Deux patchs décalés de 128 m E / 64 m N (même ancre), zone commune hors fondu | hash identique | identique (639 × 767 sommets), mêmes 4 108 cratères et 54 blocs |
| Bord du patch = hauteur brute | exact | exact (bit à bit) sur tout le pourtour |
| Deux patchs de part et d'autre d'une frontière d'ancre | | écart de surface RMS 6,7 mm, max 13 cm (rempart de cratère) |
| Loi des cratères | N(>D) = 0,0336 D⁻² par m² | N(>1 m) = 8 827 pour 8 806 attendus ; N(>1)/N(>10) = 112 (loi : ~100) |
| Densité modulée (moitié moins à l'ouest) | rapport 0,5 | 0,50, hash identique en 1 et 4 threads |
| Pôles, arête et coin de cube, antiméridien | valide | valides, mêmes hashs en 1 et 4 threads |

Hash de référence (à retrouver sur le PC) : `HASH apollo11_seed42=a3bfe66b8ad94e25`.

Les deux variantes « témoin » du script montrent ce qui casse le déterminisme : une contraction FMA imposée par la ligne de commande (`-ffp-contract=fast`, que clang applique même contre les pragmas). **MSVC n'a pas pu être testé dans le cloud** : voir « Vérification sur le PC ».

Aperçus (ombrage du relief, sans ombres portées) dans `apercus/` : patch entier sous un soleil à 8° venant de l'est, zoom 128 m, soleil à 30°, et la hauteur brute seule pour comparaison.

## Fichiers

```
PanselinosPOC/Source/PanselinosPOC/
  Public/GroundPatch/
    PanGroundPatch.h    API : requête, résultat, réglages, BuildGroundPatch, HashLatticeRegion
    PanDetMath.h        sin/cos/atan2/exp/log... déterministes, PanMix64, PanRng
    PanCubeSphere.h     cube-sphère équi-angulaire et identifiants de cellule (Proposition)
  Private/GroundPatch/
    PanFloatModel.h     pragmas de modèle flottant strict (PAN_FP_STRICT_BEGIN/END)
    PanDetMath.cpp
    PanCubeSphere.cpp
    PanGroundPatch.cpp
tools/groundpatch/
  CMakeLists.txt        banc autonome (option GP_FAST_FP pour compiler comme Unreal)
  bench_main.cpp        tests : temps, hash, raccord, bord, loi des cratères, points difficiles
  SyntheticSampler.h    MNT synthétique façon SLDEM (59 m, bicubique), exemple d'échantillonneur
  check_determinism.sh  compile 7 variantes gcc/clang et compare les hashs
  check_determinism_msvc.ps1  même chose sous MSVC (/fp:precise puis /fp:fast + AVX2), non testé
```

## API

```cpp
#include "GroundPatch/PanGroundPatch.h"

PanGround::PanPatchRequest Req;          // interface imposée par le lot B
Req.latDeg = 0.674; Req.lonDeg = 23.473; // Apollo 11
Req.seed = PartySeed;                    // graine de la partie, identique pour tous
// Req.sizeM = 512, Req.stepM = 0.5 par défaut

PanGround::PanHeightSampler Sampler = [&Dem](double LatDeg, double LonDeg) { return Dem.HeightAt(LatDeg, LonDeg); };
PanGround::PanPatchResult R = PanGround::BuildGroundPatch(Req, Sampler, Params, UEParallelFor);
// R.n, R.heightsM, R.normals, R.craters, R.rocks, R.hash  (champs imposés)
// R.frame, R.valid, R.error, R.stats                     (extensions)
```

`heightsM[j * n + i]` : `i` vers l'est, `j` vers le nord. Sommet (i, j) en coordonnées lune-fixes (mètres) :

```
frame.origin + ((i - n/2) * stepM) * frame.east + ((j - n/2) * stepM) * frame.north + heightsM[j*n+i] * frame.up
```

`Crater.pos` et `Rock.pos` sont dans ce même repère, relatifs à `frame.origin`. `Rock.pos.z` est le sol du patch à cet endroit (point de pose) ; `Rock.seed` sert à choisir l'asset, la rotation et l'échelle.

## Intégration dans PanselinosPOC

1. **Copier** `Public/GroundPatch/` et `Private/GroundPatch/` dans `PanselinosPOC/Source/PanselinosPOC/`. Aucune dépendance de module à ajouter. Les noms internes sont préfixés et rangés dans des espaces de noms distincts, donc compatibles avec les unity builds.

2. **Modèle flottant.** Unreal compile par défaut en `/fp:fast` sous MSVC ([forum Epic](https://forums.unrealengine.com/t/how-to-change-floating-point-model/409626)). Chaque `.cpp` du patch s'entoure de `#pragma float_control(precise, on, push)` et `#pragma fp_contract(off)`, ce qui doit suffire sous MSVC. À vérifier une fois avec `check_determinism_msvc.ps1` (voir plus bas). Pour les chaînes clang (Linux, consoles), le pragma ne peut pas bloquer `-ffp-contract=fast` : garder le mode `FPSemanticsMode.Precise` du module, qui est la valeur par défaut des chaînes clang d'après [ce fil Epic](https://forums.unrealengine.com/t/sse-intrinsic-may-mulfunction-using-clang-19-with-ffast-math-or-recommendation-to-add-fno-finite-math-only/2568978) (nom exact de la propriété à vérifier dans UE 5.8).

3. **Échantillonneur de hauteur.** Il fait partie du calcul déterministe. Règles :
   - lire le fichier d'élévation brut (NAC 2 m sur les sites Apollo, SLDEM2015 ailleurs), **jamais les tuiles Cesium chargées**, dont le niveau de détail dépend de chaque machine ;
   - hauteur en mètres au-dessus de la sphère de 1 737 400 m (convention SLDEM/LOLA) ;
   - interpolation **bicubique** (voir `SyntheticSampler.h`) : en bilinéaire, les facettes de 59 m se voient en lumière rasante ;
   - fonction pure, sûre en multi-thread, sans `sin`/`atan2`/`pow` du CRT (utiliser `PanDetMath`), compilée entre `PAN_FP_STRICT_BEGIN` et `PAN_FP_STRICT_END`.

4. **Appel hors du thread de jeu**, par exemple avec `UE::Tasks::Launch`, et le `ParallelFor` d'Unreal branché ainsi :

   ```cpp
   PanGround::PanParallelFor UEParallelFor = [](int Num, const std::function<void(int)>& Task)
   {
       ParallelFor(Num, [&Task](int32 Index) { Task(Index); });
   };
   ```

   Le résultat ne dépend pas du découpage en tâches (testé).

5. **Placement.** `frame.origin/east/north/up` sont en mètres dans le repère centré Lune (X vers lat 0 / lon 0, Z vers le nord), le même que l'« ECEF » de la georeference du POC. Comme `FPanMoon::EastAt` : `Geo->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(origin))` pour l'origine, `Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(east))` (et north, up) pour les axes ; la conversion gère le passage au repère gaucher et aux centimètres. Le POC place Apollo 11 à 0,67416° N, 23,47314° E (`FPanMoon`).

6. **Maillage et collisions** *(Proposition, à mesurer dans le prototype)* : maillage de rendu à partir de `heightsM` et `normals` (2 M triangles au pas plein, à décimer au-delà de ~100 m) ; collisions par champ de hauteur, puisque la grille est régulière ; blocs ≥ 30 cm en instances avec collisions.

7. **Reconstruction** quand le joueur s'est éloigné de 128 m du centre (seuil de l'étude). Tant que le centre reste dans la même ancre, l'ancien et le nouveau patch ont exactement les mêmes sommets sur leur zone commune : pas de saut. Au passage d'une ancre (~5 km), le réseau change et la surface bouge de quelques millimètres (13 cm au pire sur un rempart).

8. **Coop.** Toutes les machines doivent avoir la même graine, les mêmes `PanGroundParams` (réglages du créateur de la partie, comme décidé le 2026-12-05), les mêmes fonctions `craterDensityAt` / `rockDensityAt` et le même fichier d'élévation.

9. **Âge géologique.** `craterDensityAt(lat, lon)` et `rockDensityAt(lat, lon)` renvoient un multiplicateur de densité, lu au centre de chaque cellule de semis (~167 m). Ils servent aux deux usages prévus : l'âge des unités géologiques (GDD §2.5.2) et le réglage « plus de cratères frais et de blocs autour des points d'intérêt » décidé le 2026-12-05. Même contrainte que l'échantillonneur : fonction pure, déterministe, sûre en multi-thread. *Nuance physique* : d'après Minton et al. 2019, les cratères de moins de ~100 m sont à l'équilibre sur les mers ; à ces tailles, la différence mers / hautes terres devrait donc être faible. Le multiplicateur permet de suivre le GDD, mais une valeur proche de 1 serait plus fidèle au réel.

## Vérification sur le PC

```powershell
# depuis le dossier qui contient tools/ et PanselinosPOC/
.\tools\groundpatch\check_determinism_msvc.ps1
```

Le script compile le banc en `/fp:precise`, puis en `/fp:fast /arch:AVX2` comme Unreal, lance chaque version deux fois et compare les hashs. Il doit afficher `HASH apollo11_seed42=a3bfe66b8ad94e25`, le même hash que sous Linux. S'il diffère, ne pas intégrer : me renvoyer la sortie.

Sous Linux : `tools/groundpatch/check_determinism.sh`, ou `cmake -S tools/groundpatch -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build && build/groundpatch_bench --out .`

## Choix techniques et propositions

Ce qui vient de la commande et de l'étude : patch 512 m au pas de 0,5 m, cratères de 1 à 60 m en loi cumulée en puissance −2 (Minton et al. 2019), profils adoucis selon l'âge, blocs plus denses autour des cratères frais, graine liée à la cellule de la cube-sphère, fondu de 32 m vers la hauteur brute, déterminisme strict, hauteur lue dans le fichier brut et non dans Cesium.

Ce qui est **proposé ici**, à valider :

| Sujet | Proposition | Pourquoi |
|---|---|---|
| Plan de référence des hauteurs | `heightsM` relatives au plan tangent du **centre de l'ancre** (cellule cube-sphère ~5,3 km, niveau 9), pas du centre du patch | Écart à l'interface imposée. Avec un plan par patch, deux patchs voisins n'ont aucun sommet en commun et ne peuvent pas avoir la même surface. L'écart d'orientation avec la verticale du joueur reste < 0,15° et `frame` donne tout pour placer le maillage. |
| Cube-sphère | 6 faces ±X ±Y ±Z, projection équi-angulaire, id 64 bits (face, niveau, i, j) ; ancres au niveau 9, semis des cratères et blocs au niveau 14 (~167 m) | Le GDD fixe les niveaux (4^L cellules par face, niveau 11 ≈ 1,5 km²), ce que le code respecte, mais pas la projection ni l'identifiant. L'équi-angulaire garde des cellules de tailles proches. Seuls `PanCubeSphere.h/.cpp` changent si `PanCore` en décide autrement. |
| « 1–60 m » | Diamètres de 1 à 60 m | Le GDD ne précise pas ; c'est la lecture la plus courante. Si ce sont des rayons, changer `craterMin/MaxDiameterM`. |
| Densité des cratères | N(>D) = 0,0336 D⁻² par m², soit ~8 800 cratères par patch | Ajustement de Minton et al. 2019 sur Apollo 15 : N(>r) = 0,0084 r⁻², ~2 % de la saturation géométrique ([arXiv 1902.07746](https://arxiv.org/pdf/1902.07746)). Mesuré pour r = 10–50 m, extrapolé jusqu'à 1 m. `craterDensityScale` porte le réglage du créateur de partie. |
| Âge et profil des cratères | Dégradation uniforme de 0 à 1 ; d/D de 0,20 (frais) à 0,01 ; rempart 0,036 D (Pike) qui s'efface ; profil frais parabolique avec éjectas en r⁻³, profil usé en cloche | Minton donne d/D ≈ 0,2 pour un cratère frais et 0,05 comme seuil où un cratère n'est plus comptable. Formes à étalonner sur le MNT NAC Apollo 11. |
| Compensation de moyenne | On retire la moyenne attendue du relief des cratères (−0,10 m), modulée comme la densité | Sans elle, le sol du patch serait en moyenne 10 cm sous la donnée réelle, ce qui déplacerait la basse fréquence (GDD §2.5.1) et ferait une marche dans le fondu. |
| Bruit fractal | 4 octaves de 48 à 6 m (amplitude 1,2 m, gain 0,55), bruit de valeur 3D en coordonnées lune-fixes | GDD : « 59 m → 5 m ». En 3D, le bruit est continu d'une ancre à l'autre. Amplitude à étalonner sur NAC. |
| Blocs de fond | N(>D) = 3,7·10⁻⁵ D⁻²·¹¹ par m², de 0,3 à 4 m (~200 par patch) | Ordre de grandeur des comptages Surveyor, **source non vérifiée**. |
| Champs de blocs | Cratères ≥ 30 m et dégradation ≤ 0,15 ; 12 × (D/10)² blocs, taille max 0,25 D^(2/3), de 0,9 à 3 rayons, densité en r⁻³ | Un cratère frais n'arrache des blocs que s'il traverse le régolithe (4 à 5 m sur les mers). Seuils à régler. |
| Hauteur brute | Lue tous les 2 m le long de la colonne verticale exacte, puis bicubique jusqu'à 0,5 m | 135 000 lectures au lieu d'un million ; la correction de colonne garde l'erreur sous le millimètre malgré la courbure. |

## Limites connues

- **Trou entre 60 m et ~300 m.** SLDEM à 59 m/pixel ne résout pas les cratères de moins de quelques centaines de mètres, et le GDD arrête les petits cratères à 60 m. Mesuré avec des cratères jusqu'à 200 m (`--crater-max 200`) : le coût reste correct (77 à 104 ms), mais un grand cratère coupé par le bord du patch se voit dans le fondu et n'existe pas dans Cesium. *Proposition* : générer les cratères de 60 à 300 m dans le pipeline de tuiles (GDAL, §7.3), avec la même loi et la même graine, pour que Cesium et l'échantillonneur brut les voient tous les deux, et garder 60 m comme plafond du patch.
- MSVC non testé (pas de Windows dans le cloud) : lancer `check_determinism_msvc.ps1` avant d'intégrer.
- Dans la bande de fondu (32 m), cratères et bruit sont atténués : un bloc qui s'y trouve est posé sur le sol atténué de ce patch, et sa hauteur diffère de celle qu'il a dans un patch voisin. Sans effet pour le joueur au centre.
- Pas de LOD ni de création de maillage Unreal : c'est le travail du fil POC.
- Valeurs physiques (bruit, profils, blocs) non étalonnées : prévoir une comparaison au MNT NAC Apollo 11 (2 m) et aux photos de `references-apollo/`.
