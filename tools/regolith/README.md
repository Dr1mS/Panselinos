# Régolithe lunaire : textures et shader (lot A)

Étape 1 de l'étude « rendre le sol lunaire beau à hauteur de joueur » : matériau de régolithe
sur le terrain Cesium (grain, micro-cratères en relief simulé, teinte mers / hautes terres,
effet d'opposition) et réglages de lumière.

Ce lot livre les **sources** : textures générées, fonction HLSL, code du nœud Custom et tests.
Le fil POC fait l'import dans l'éditeur, crée `MPC_Lune` et le pousse en C++, branche le
matériau sur le tileset et fait les captures avant/après. Ce lot n'a jamais ouvert l'éditeur :
le shader n'a été compilé que hors d'Unreal (voir « Vérifications »).

Tout ce qui ne vient pas du GDD v0.9 (valeurs par défaut, distances de fondu, teintes,
expositions) est une **proposition** à régler sur captures, face aux photos Apollo.

## Fichiers

| Chemin | Rôle |
|---|---|
| `tools/regolith/make_textures.py` | Générateur pur Python (stdlib + zlib), déterministe |
| `art/regolith/` | Textures produites (2048², tuilables) et `manifest.json` (plages, empreintes) |
| `PanselinosPOC/Shaders/Regolith/Regolith.ush` | Fonction `RegolithEvaluate` et photométrie |
| `tools/regolith/custom_node_code.hlsl` | Code à coller dans le nœud Custom |
| `tools/regolith/check_shader.py` | Compile le `.ush` avec dxc (SM 6.6) et fxc (SM 5.0), nœud Custom simulé |
| `tools/regolith/test_regolith.py` | Tous les tests (déterminisme, tuilage, normales, loi des cratères, photométrie, shader) |
| `tools/regolith/preview_antitiling.py` | Aperçu de dessus des couches macro et méso, sans puis avec anti-tuilage (réplique Python du shader) |

## 1. Générer les textures

```
python tools/regolith/make_textures.py            # 2048², environ 1 min
python tools/regolith/make_textures.py --size 256 # essai rapide
```

Options : `--seed` (défaut 1969), `--k` (densité de cratères en fraction de la saturation
géométrique, défaut 0,05), `--albedo-mean` (défaut 0,13), `--out`.

Deux jeux tuilables :

| Jeu | Période | Contenu |
|---|---|---|
| `grain` | 0,5 m (0,24 mm/px) | mottes et grain fin, cailloux de 2 à 25 mm (3 % de couverture), cratères de 2 mm à 12 cm |
| `relief` | 8 m (3,9 mm/px) | ondulations, ~12 000 cratères de 2 cm à 3 m |

Cratères : distribution d'équilibre des mers, N(>D) = k × 1,54 × D⁻² par m² (Minton et al. 2019),
soit ~100 fois plus de cratères de plus de 1 m que de plus de 10 m. La plupart sont vieux
(cuvettes adoucies, profondeur/diamètre 0,03) ; les frais (profondeur/diamètre 0,20, rebord,
éjectas en r⁻³) sont rares et éclaircissent leurs éjectas (masque de fraîcheur).

Formes (v3, après le retour « cratères ronds trop parfaits ») : chaque cratère est
légèrement elliptique (rapport d'axes 1 à 1,45, le plus souvent proche de 1, orientation
aléatoire), a un contour irrégulier (harmoniques 2 à 6 du rayon : cratères plus ou moins
polygonaux), une profondeur d'usure tirée entre 0,015 et 0,045 du diamètre, et un sur quatre
a un fond plat (comblé). Les plus grands de chaque tuile (> 15 % de la période) restent
larges et peu profonds, et les cratères frais sont limités à 4 cm (grain) et 0,8 m (relief) :
un grand cratère marqué dominerait la tuile et trahirait sa répétition.

Par jeu, dans `art/regolith/` :

| Fichier | Format | Contenu |
|---|---|---|
| `regolith_<jeu>_pack.png` | RVB 8 bits **linéaire** | **lu par le shader.** R = (albédo relatif − 0,5) / 1,5 ; G = fraîcheur des cratères ; B = hauteur 8 bits |
| `regolith_<jeu>_normal.png` | RVB 8 bits linéaire | **lu par le shader.** Normale tangente, **convention DirectX** (vert = Y−, comme UE) |
| `regolith_<jeu>_albedo.png` | gris 8 bits **sRGB** | albédo absolu (moyenne 0,13 linéaire ≈ 0,40 en sRGB), pour inspection |
| `regolith_<jeu>_height.png` | gris 16 bits linéaire | hauteur, plage en mètres dans `manifest.json` (pour le patch local ou un parallax) |
| `regolith_<jeu>_mask.png` | gris 8 bits linéaire | fraîcheur des cratères seule |
| `regolith_<jeu>_preview.png` | gris sRGB | aperçu 2×2 tuiles, soleil rasant à 5° venant de la droite, ombres portées |

Déterminisme : PRNG splitmix64 maison, pas de `random` ni de numpy. Même graine et même
taille donnent les mêmes pixels à système, Python et bibliothèque C égaux (empreintes
mesurées sous Windows 11, Python 3.10.11) : `manifest.json` contient le SHA-256 des pixels
bruts de chaque image (`sha256_pixels`). Sur un autre système, `pow`, `cos` et `exp` de la
libm peuvent différer d'un dernier bit et changer quelques pixels quantifiés. Sans enjeu
pour la coop : les textures sont versionnées, tous les joueurs reçoivent les mêmes fichiers.

Les grands cratères frais relèvent du patch local (étape 2).

## 2. Import dans l'éditeur (fil POC)

Seuls `pack` et `normal` des deux jeux sont nécessaires au matériau (4 textures).

| Texture | Compression | sRGB | Autres |
|---|---|---|---|
| `regolith_*_normal` | Normalmap (BC5) | décoché | Flip Green Channel **décoché** (déjà DirectX) ; groupe LOD WorldNormalMap |
| `regolith_*_pack` | **BC7** | **décoché** | pas « Masks » : BC1 ne garde que 5 bits sur R, l'albédo relatif ferait des paliers de 5 % ; groupe LOD World |
| `regolith_*_albedo` (si importé) | Default | **coché** | |
| `regolith_*_height` (si importé) | Grayscale ou HDR | décoché | garder 16 bits |

Adressage : Wrap (défaut). Mips : par défaut.

Piège le plus probable : importer un `pack` en sRGB. L'albédo relatif serait faux d'un
facteur ~2 sans que rien ne casse. Témoin : avec `ColorAccent = 0` et `MareFactor = 1`,
la moyenne de BaseColor au sol, soleil au zénith et vue de dessus, doit valoir ~0,10 × 1,6
(Lommel-Seeliger et opposition) ≈ 0,16.

## 3. Contrat `MPC_Lune` (créé et alimenté par le POC)

| Paramètre | Type | Valeur | Défaut |
|---|---|---|---|
| `SunDirection` | Vector | xyz = vecteur unitaire de la **surface vers le soleil**, repère monde UE, soit **`-ForwardVector` de la DirectionalLight** ; w inutilisé | (0, 0, 0) : le shader retombe alors sur le Lambert d'UE |
| `SunIlluminance` | Scalar | intensité de la DirectionalLight en lux | 10 (valeur actuelle du POC) |
| `Regolith_ColorAccent` | Scalar | curseur du créateur, 0 = réel | 0 |
| `Regolith_CleanDarken` | Scalar | ancien réglage, sol nettoyé plus sombre | 0 depuis le 6 décembre 2026 |
| `Regolith_CleanAlbedo` | Scalar | albédo uniforme du fond nettoyé, « blanc-gris », la texture du sol sale disparaît (retour d'Adrien du 6 décembre 2026) | 0,30 ; 0 = ancien rendu |
| `Regolith_ShadowFill` | Scalar | curseur du créateur, ombres débouchées | 0,02 (écart « ombres légèrement débouchées » adopté) |

À mettre à jour quand le soleil bouge (chaque tick suffit, coût négligeable). Une erreur de signe
sur `SunDirection` inverse l'effet d'opposition : le sol s'éclaircit face au soleil au lieu
de dos au soleil. Les curseurs du créateur sont dans le MPC, pas dans les instances de
matériau, pour que toutes les tuiles Cesium et tous les joueurs voient la même valeur.

## 4. Graphe du matériau

Matériau opaque, Default Lit, **« Tangent Space Normal » décoché** (la normale sortie est
en repère monde). Le POC (`tools/regolith_integrate.py`) assigne `M_Regolith` au tileset et
lit l'imagerie Cesium par les paramètres glTF `baseColorTexture` × `baseColorFactor`.

**Coordonnées (précision LWC).** Ne pas passer la position monde au nœud Custom. Dans le graphe :
`Absolute World Position` → `Multiply` par la constante → `Frac` → entrée du Custom.
Dans le traducteur d'UE 5.8, un Multiply LWC × float reste LWC et Frac sur un LWC devient
`WSFracDemote` : la phase reste exacte même aux antipodes (3 474 km de l'origine) et rien
ne glisse si l'origine bouge. Vérifié dans la source du moteur, pas encore à l'écran : à
contrôler par la marche de 10 min caméra au ras du sol (aucun tremblement de texture).

Nœud Custom : Output Type `CMOT Float 3`, Include File Paths `/Project/Regolith/Regolith.ush`,
Code = contenu de `tools/regolith/custom_node_code.hlsl`. UE n'associe `/Project` au
dossier `PanselinosPOC/Shaders/` que si ce dossier existe **au lancement de l'éditeur** :
redémarrer l'éditeur après la fusion.

Additional Outputs : `RegNormal` (Float3), `RegRoughness` (Float1), `RegSpecular` (Float1),
`RegEmissive` (Float3).

Entrées (les noms doivent être exacts, l'ordre est libre) :

| Entrée | Type | Source dans le graphe | Défaut / plage |
|---|---|---|---|
| `UvwGrain` | float3 | Frac(Absolute World Position × 0,02) | période 50 cm |
| `UvwRelief` | float3 | Frac(Absolute World Position × 0,00125) | période 8 m |
| `UvwMacro` | float3 | Frac(Absolute World Position × 0,00015625) | période 64 m (texture relief reprise) |
| `UvwMeso` | float3 | Frac(Absolute World Position × 0,000019531250) | **v2.** période 512 m (texture relief reprise) |
| `UvwTile` | float3 | Frac(Absolute World Position × 6,103515625e-7) | **v2.** domaine de 16,384 km de l'anti-tuilage et des variations basse fréquence |
| `GeoNormal` | float3 | VertexNormalWS | |
| `CameraVec` | float3 | CameraVector | |
| `SunDir` | float3 | MPC_Lune.SunDirection (RGB) | |
| `PixelDist` | float | PixelDepth × 0,01 | mètres |
| `CesiumColor` | float3 | imagerie Cesium (baseColorTexture × baseColorFactor) | **v2 : en multiplication** (luminance / `CesiumReference`), plus en remplacement |
| `GrainNormal` | Texture Object | regolith_grain_normal | |
| `GrainPack` | Texture Object | regolith_grain_pack | |
| `ReliefNormal` | Texture Object | regolith_relief_normal | |
| `ReliefPack` | Texture Object | regolith_relief_pack | |
| `MareFactor` | float | Scalar Parameter | 1 = mer (Apollo 11), 0 = hautes terres |
| `ColorAccent` | float | MPC_Lune.Regolith_ColorAccent | 0 = réel ; 1 = teintes ×5 et contraste mers/hautes terres ×2 |
| `CesiumColorWeight` | float | Scalar Parameter, **v2 : constante 1** (remplacer la rampe 300 m → 1,5 km) | 0 = imagerie ignorée, 1 = variations de l'imagerie appliquées partout |
| `CesiumReference` | float | Scalar Parameter | **v2.** 0,1 ; luminance linéaire moyenne de l'imagerie autour du site. À régler : avec `CesiumColorWeight` 0 puis 1, la luminosité moyenne au point Apollo 11 ne doit pas changer |
| `CleanMask` | float | constante 0 (masque de propreté à venir) | 0 = sale, 1 = nettoyé |
| `CleanDarken` | float | MPC_Lune.Regolith_CleanDarken | 0 |
| `CleanAlbedo` | float | MPC_Lune.Regolith_CleanAlbedo | 0,30 (dernière entrée du nœud) |
| `ShadowFill` | float | MPC_Lune.Regolith_ShadowFill | 0,02 ; 0 = réel |
| `SunIlluminance` | float | MPC_Lune.SunIlluminance | lux |
| `NormalStrength` | float | Scalar Parameter | 1 = pentes réelles |
| `OppositionAmplitude` | float | Scalar Parameter | 0,6 (B0 de Hapke) |
| `LunarLambertWeight` | float | Scalar Parameter | 1 = lune réelle, 0 = Lambert d'UE (pour comparer) |
| `AntiTiling` | float | Scalar Parameter | **v2.** 1 = anti-tuilage ; 0 = une lecture par couche (pour mesurer le coût en `stat gpu`) |
| `LowFreqAlbedo` | float | Scalar Parameter | **v2.** 0,08 ; amplitude des taches d'albédo de 16 m à 1 km, 0 = aucune |
| `MesoStrength` | float | Scalar Parameter | **v2.** 1 ; relief de la couche méso (pentes réelles des cratères ×1) |
| `DistanceScale` | float | Scalar Parameter | **v2.** 1 ; multiplie toutes les distances de fondu (2 = les couches tiennent deux fois plus loin) |

Sorties : sortie principale → Base Color ; `RegNormal` → Normal ; `RegRoughness` → Roughness ;
`RegSpecular` → Specular ; `RegEmissive` → Emissive Color ; Metallic = 0.

Échantillonneurs : 4 textures du régolithe + l'imagerie Cesium = 5 sur 16 ; les couches
macro et méso relisent les textures du relief sans échantillonneur supplémentaire.

Les autres réglages (albédos mers 0,10 / hautes terres 0,17, teintes, distances de fondu,
largeur d'opposition, éclaircissement des éjectas frais) ont leurs valeurs par défaut dans
`RegolithDefaultParams()` et peuvent être ajoutés comme entrées de la même façon
(`P.<Nom> = <Entrée>;` dans le code du nœud).

## 5. Ce que fait le shader

- **Quatre couches de détail** mélangées selon la distance : grain (0,5 m) jusqu'à ~12 m,
  relief (8 m) jusqu'à ~250 m, macro (relief repris à 64 m, axes permutés) de ~5 m à ~4 km,
  méso (relief repris à 512 m : cratères de ~2 à 160 m) de ~150 m à ~9 km. Les pentes des
  couches s'additionnent (comme leurs hauteurs) ; les cratères étant auto-similaires, les
  couches reprises à plus grande échelle gardent des pentes justes.
- **Anti-tuilage** (v2, v3) des couches relief, macro et méso, d'après la technique « texture
  repetition » d'Íñigo Quílez : un bruit lent, périodique sur 16,384 km, choisit parmi
  8 variantes de la texture par zones (v3 : décalage aléatoire, une des 8 symétries du carré
  et une échelle parmi 5/8, 6/8, 1, 10/8, 12/8, donc des cratères d'orientation et de taille
  différentes d'une zone à l'autre ; les pentes, ramenées dans le repère du monde, restent
  justes). v3.1 : l'échelle s'applique à une coordonnée continue sur la couche parente
  (8 périodes, 32 pour la méso) ; comme elle est multiple de 1/8, les sauts aux coutures de
  Frac restent entiers et la texture se raccorde. La v3 appliquait 0,71 ou 1,41 à une
  coordonnée déjà repliée : joints droits à chaque période (test `test_variant_seams`) (~32 m pour le relief, ~256 m pour le macro,
  ~2 km pour le méso). Deux lectures seulement dans les bandes de transition (~30 % de la
  surface), guidées par la hauteur pour suivre les bords des cratères ; une seule ailleurs.
  Le grain n'en a pas (caché par le relief). Aperçu : `art/regolith/antitiling_preview.png`
  (1 km de côté, à gauche sans, à droite avec).
- **Variations d'albédo basse fréquence** (v2) : trois octaves de bruit (16 m, 128 m, 1 km),
  ±8 % par défaut, pour casser l'uniformité entre 300 m et plusieurs km.
- **Projection biplanaire** sur les axes du monde (les deux plus proches de la normale) :
  fonctionne aux antipodes et au pôle, où la verticale n'est plus Z. Dérivées calculées
  hors des branches, coutures de `Frac` retirées : pas de ligne de mip. Au loin, quand un
  pixel couvre plus d'un quart de période, les dérivées viennent du domaine de 16 km
  (`UvwTile`) : sans cela, le mip choisi serait trop fin (moiré, motifs) au-delà de ~80 m
  pour le relief (v2).
- **Albédo** : régional (mers / hautes terres) × imagerie Cesium relative (v2, multiplication) ×
  variations basse fréquence × détail relatif × éjectas frais (+25 %) × sol nettoyé (−35 %).
  Curseur `ColorAccent` : 0 = réel (il renforce aussi le contraste de l'imagerie Cesium).
- **Photométrie**, appliquée en multipliant Base Color (donc soumise aux ombres) :
  lunaire-Lambert de McEwen (Lommel-Seeliger à faible phase, pas d'assombrissement au bord,
  vers Lambert aux grandes phases) et surcroît d'opposition de Hapke
  B(g) = 1 + B0 / (1 + tan(g/2) / h), B0 = 0,6, h = 0,02 : +44 % de 4° à 0° de phase,
  sol éclairci autour de l'ombre du joueur. Le facteur est borné à 3 au terminateur.
  Le sol nettoyé perd 80 % de l'opposition (la structure poreuse est tassée) : c'est la
  vraie raison pour laquelle les empreintes d'Apollo paraissent sombres.
- **Ombres débouchées** : émissif = albédo × `ShadowFill` × `SunIlluminance` / π, soit
  2 % de l'éclairement d'un sol face au soleil ; invisible au soleil, lisible dans l'ombre.

## 6. Lumière : réglages proposés au POC

| Réglage | Proposition |
|---|---|
| Soleil | une DirectionalLight, Source Angle 0,53° (diamètre apparent réel), Atmosphere Sun Light décoché |
| Intensité | réelle : 131 000 lux (soleil hors atmosphère) ; ou garder 10 lux et ajuster l'exposition |
| Exposition | **manuelle**, pas d'adaptation automatique (elle délaverait le sol) : EV100 ≈ 13 à 131 000 lux, ≈ −0,5 à 10 lux ; point de départ à régler sur captures |
| Ciel | pas de SkyAtmosphere ; SkyLight éteinte ou très faible (le débouchage passe par `ShadowFill`) |
| Ombres | Virtual Shadow Maps ; ombres de contact courtes pour les petits objets |
| GI | Lumen Lite (UE 5.8) pour la lumière renvoyée par le sol, à confirmer en perf |

Captures demandées par l'étude, au point du POC (0,674°N, 23,473°E, caméra à 1,80 m) :
soleil à 5°, à 30°, et dans le dos (opposition), avant et après ; `stat gpu` avant/après.
Réussite proposée par l'étude : surcoût ≤ 1 ms GPU ; aucun tremblement en marchant 10 min ;
l'éclaircissement soleil dans le dos visible sur capture.

## 7. Vérifications

```
python tools/regolith/test_regolith.py
```

Vérifie : déterminisme (deux générations identiques), tuilage (la couture n'est pas plus
marquée qu'une jointure ordinaire), convention DirectX (bord haut d'une bosse : vert < 0,5),
loi des cratères (pente log-log −2), photométrie (opposition 4°→0° ≈ +44 %, aucun
assombrissement au bord à phase nulle, opposition réduite sur sol nettoyé, facteur borné),
et compile le shader via `check_shader.py` (dxc SM 6.6 HLSL 2021 et fxc SM 5.0 du Windows SDK),
avec un nœud Custom simulé comme le génère le traducteur d'UE 5.8 et le `.ush` inclus deux fois.

## 8. Limites et risques connus

- **Jamais testé dans l'éditeur.** La compilation hors UE n'attrape pas tout (nouveau
  traducteur de matériaux, échantillonneurs partagés, limite de 16 samplers).
- Le facteur photométrique dépend de la vue : il entre aussi dans le cache de surface de
  Lumen, capturé sous d'autres angles. Effet attendu faible (le sol renvoie peu), à surveiller.
- Normales en BC5 : la reconstruction de z suppose un vecteur unitaire, c'est le cas ici.
- Répétition de la couche grain (0,5 m) visible de très près ; la couche relief la casse en
  partie. Si elle gêne : activer l'anti-tuilage sur le grain (`Grain.Cells` dans le `.ush`).
- Coût de l'anti-tuilage non mesuré (pas de GPU de test dans ce lot) : jusqu'à 2 lectures de
  plus par couche dans les bandes de transition, et le bruit (4 hachages par évaluation, 6
  évaluations par pixel). Mesurer avec `AntiTiling` à 0 puis 1 ; budget demandé ≤ +0,5 ms.
  Si c'est trop : `Cells` à 0 sur le relief (déjà masqué de près par le grain).
- Les mélanges de deux décalages adoucissent un peu le relief dans les bandes de transition.
- `CesiumReference` est une constante : si l'imagerie change beaucoup de luminosité moyenne
  d'une région à l'autre, l'albédo absolu suivra (c'est voulu pour les mers et hautes terres).
- La projection est fixe sur les axes du monde UE : si un jour l'origine du géoréférentiel
  change en jeu (rebasing), les textures resteront justes (coordonnées absolues), mais
  leur orientation suivra le repère, pas la Lune.
- Valeurs photométriques : McEwen (1991) et Hapke ; albédos et teintes à caler sur les photos
  de l'Apollo Lunar Surface Journal.
