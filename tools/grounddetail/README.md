# Lot « sol proche » : détails du sol à hauteur de joueur (0 à 60 m)

PROPOSITION validée dans son principe par Adrien le 6 décembre 2026 (« j'aime tout »), d'après le document
[Détails du sol à hauteur de joueur](https://claude.ai/artifact/MMPGZ5LutZnbzdPpQTMMbo). Le GDD v0.10 demande un sol
crédible face aux photos d'Apollo (§2.4, §2.5, §6) sans fixer ces détails : tout ce qui suit (densités, tailles,
profondeurs, seuils) est une proposition, réglable.

Trois chantiers, dans l'ordre retenu :

| Chantier | Cœur C++ (sans Unreal) | Shader | Réseau |
|---|---|---|---|
| 1. Les pierres : cailloux semés 1,5 à 30 cm, blocs fracturés à la place des sphères aplaties | `GroundDetail/PanPebbles.h`, `PanRockMesh.h` | `Shaders/GroundDetail/Pebble.ush` | aucun (graine + cellule) |
| 2. Le pas : empreintes persistantes, effacées par le nettoyage, traces d'Apollo 11 ; poussière soulevée | `GroundDetail/PanFootprints.h` | `Shaders/GroundDetail/Footprint.ush` | 20 octets par pas, canal de l'hôte (E0-10) |
| 3. Le micro-relief qui porte ombre : carte d'horizon de la texture grain | `GroundDetail/PanMicroShadow.h` | `Shaders/GroundDetail/MicroShadow.ush` | aucun |

Décision du 6 décembre (bande balayée) : **le fond nettoyé reste le « blanc-gris » uniforme** décidé pour le nettoyage
(CleanFeel). Les graviers de moins de 3 cm y disparaissent, les empreintes aussi ; seuls les cailloux plus gros restent.

## Tests

```
cmake -S tools/grounddetail -B build/grounddetail -DCMAKE_BUILD_TYPE=Release
cmake --build build/grounddetail
ctest --test-dir build/grounddetail --output-on-failure
```

Mesures du 6 décembre 2026 (g++ 13 et clang 18, cloud) :

- **Cailloux** : 21 598 cailloux visibles autour d'un joueur (6 677 de 1,5-3 cm jusqu'à 8 m, 7 383 de 3-6 cm jusqu'à
  20 m, 5 268 de 6-12 cm jusqu'à 40 m, 2 270 de 12-30 cm jusqu'à 60 m), dans 1 % de la loi visée ; 6,6 ms de calcul
  pour tout le disque, à refaire par cellule quand le joueur bouge (rien à chaque trame). Deux demandes voisines
  donnent des cailloux identiques sur leur zone commune ; un disque d'exclusion (patrimoine) reste vide.
- **Maillages** : 12 cailloux (320 triangles) et 12 blocs fracturés (5 120 triangles, pour Nanite), fermés, normales
  vers l'extérieur, diamètre horizontal 1 m, pivot au point le plus bas.
- **Empreintes** : deux joueurs marchent (dont un bond : deux empreintes plus profondes à la réception) ; l'hôte
  diffuse pas et passages dans un seul ordre ; le client rejoue le journal : masque et empreintes identiques à
  l'octet. Une bande nettoyée efface les empreintes qu'elle couvre à 90 % ; un pas posé sur le propre laisse une
  trace faible qu'un passage efface ; la trace patrimoniale ne s'efface jamais. Export par tuile, sauvegarde,
  plafond de 3 000 empreintes par tuile (au-delà, les plus anciennes se fondent dans une carte « sol piétiné »).
  Un joueur qui arrive à mi-partie reçoit masque puis empreintes de chaque tuile, rejoue la suite : mêmes empreintes
  que l'hôte, tuile par tuile.
- **Poussière** : 240 grains par pas, tous partis à ~30°, retombés en 1,03 s au plus, 21 cm de haut : pas de nuage
  qui flotte (rapport d'Apollo 11, p. 37).
- **Ombre du micro-relief** : comparée à un vrai lancer de rayon sur une texture de test, la carte d'horizon donne la
  même réponse (ombre ou lumière) pour 92 à 94 % des pixels, Soleil de 3° à 25°. Les écarts sont au bord des ombres
  (8 directions interpolées) ; la pénombre du shader les adoucit. Cuisson : ~5 s pour 1 024², ~20 s pour 2 048².

Empreintes de déterminisme (identiques sous g++ 13 C++17, clang 18 C++17 et C++20, clang 18 en fast-math avec
contraction FMA permise hors pragmas, comme MSVC `/fp:fast` ; `empreintes_reference.json`) : `patch_test` (entrée,
lot B) 3cd1e02d28bd3603, `cailloux` b4ed42f4392a2dde, `rochers` 2e43035e7faabbf7, `empreintes`
1ba496246b5f2bd0, `pietinement` 7a95d41faf29fa8b, `horizon` 5dceada4b5092326. g++ en fast-math ignore les pragmas
de flottant strict et change le patch de test, donc `cailloux` : ce n'est pas une configuration d'Unreal (MSVC sous
Windows, clang sous Linux). MSVC : `check_msvc.ps1` sur le PC (avant le correctif du 6 décembre au soir, MSVC donnait `cailloux`
9d5dbbd720c23e65, voir INTEGRATION.md).

## Outils du PC

- `export_rocks <dossier>` écrit les 24 maillages en OBJ (non versionnés, régénérés à l'identique) ;
  `import_rocks.py` les importe dans l'éditeur (`/Game/GroundDetail/Rocks/`, Nanite pour les blocs). Non testé
  depuis le cloud.
- `bake_horizon.py --exe <bake_horizon>` lit `art/regolith/regolith_grain_height.png` et `manifest.json`
  (sortie de `tools/regolith/make_textures.py`) et écrit `regolith_grain_horizon0.png` et `horizon1.png`
  (RGBA 8 bits linéaires). Portée par défaut 8 cm. Essayé dans le cloud sur une texture grain de 512².
- `check_shaders.py` compile les trois `.ush` avec dxc (Windows SDK). **Les shaders n'ont pas été compilés dans
  le cloud** (pas de dxc) : à lancer sur le PC.

## Choix et limites

- Les cailloux sont visuels seulement : pas de collision, pas d'octet réseau. Les blocs du lot B (≥ 30 cm, avec
  collision) restent ceux du patch ; seul leur maillage change (`RockVariantForSeed`, `RockPlacementForSeed`).
- Plus de cailloux près des cratères frais du patch (x4 au plus contre le rempart) : PROPOSITION.
- Assets photogrammétriques de l'auteur (GDD §2.5.3) : un asset peut remplacer une variante (même pivot, même
  diamètre unité) sans rien changer au code.
- Empreintes : rangées par tuile du masque de propreté (30,72 m), 12 octets chacune, position à 0,5 mm près, cap à
  1,4°, profondeur au 1/8 de mm. Elles ne changent jamais le masque ni l'économie.
- Une empreinte est effacée quand le passage a nettoyé 90 % des 36 points de sa semelle (texel ≥ 224, soit 7 des 8
  sous-échantillons du masque). Le rendu masque déjà la partie nettoyée d'une empreinte entamée.
- L'ombre du micro-relief ne couvre que la couche grain (0 à ~12 m, détail de 2 mm à 8 cm). Plus loin, le relief
  du patch et les ombres d'Unreal prennent le relais.
