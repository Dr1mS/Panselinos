# Ciel lunaire (lot C) : Terre, étoiles, Soleil

Livraison du fil « Créer le ciel lunaire » (2026-12-05), à intégrer par le fil POC. Ce lot
a été écrit dans le cloud : **il n'a jamais été compilé dans Unreal** ni testé dans l'éditeur.
Les calculs (C++ pur) et les scripts de données sont testés hors moteur. Le code HLSL n'a pas
été compilé (pas de dxc dans le cloud).

## Ce que dit le GDD (v0.10 du 5 décembre 2026, fichier toujours nommé « v0.9 »), et ce qui est proposé

| Sujet | GDD v0.9 | Ce lot |
|---|---|---|
| Ciel | « ciel noir » (§2.6, §6) | Aucun ciel atmosphérique, rien que des objets à 40 000 km |
| Terre | « fixe dans le ciel d'un lieu donné : repère de navigation ; absente sur la face cachée » (§2.6, §2.1) | Position réelle (repère ME, sans libration), masquée sous l'horizon. **Vue d'Apollo 11 : 66,4° de hauteur, azimut 268° (ouest), 1,91° de diamètre** |
| Étoiles | « visibles seulement dans l'ombre profonde et la nuit » (§6) | Magnitude limite de l'œil selon la lumière ambiante : **proposition** (modèle ci-dessous) |
| Temps | Compression ×60 par défaut (§2.6) | La Terre tourne sur elle-même à ×60 (un tour en 24 min) ; date de départ : alunissage d'Apollo 11 |
| Clair de Terre | « ombres adoucies par le sol et le clair de Terre » (§2.6) | `GetEarthshineLux()` : valeur physique (15,3 lux réels à Terre pleine), pour une lumière d'appoint de nuit |
| Albédo de la Terre | 0,434 (§1, NSSDC) | Utilisé pour le clair de Terre |
| Réglages de DA (§6, décision du 2026-12-05) | « Autres écarts au réel = curseurs fixés par le créateur de la partie, identiques pour tous, 0 = réel » ; la liste (dont Terre plus grande, étoiles plus visibles) y est marquée Proposition | `EarthSizeBoost` et `StarVisibilityBoost`, de 0 à 1 |

Non couverts par le GDD, donc **propositions** : le modèle de visibilité des étoiles et ses
constantes, la taille max de la Terre (×4) et le gain max des étoiles (+4 magnitudes), le
liseré d'atmosphère de la Terre, la réflectance de la Blue Marble (`EarthAlbedoScale`), la
date de départ.

## Fichiers

| Chemin (relatif à la racine du dépôt) | Rôle |
|---|---|
| `PanselinosPOC/Source/PanselinosPOC/Public/Sky/PanSky.h` | Acteur `APanSky` |
| `PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanSky.cpp` | Composants, placement, visibilité, paramètres des matériaux |
| `PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanSkyMath.h/.cpp` | Calculs en C++ pur : temps sidéral, Soleil, repères, Terre, phase, clair de Terre, magnitude limite |
| `PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanStarCatalog.h/.cpp` | Accès au catalogue compilé |
| `PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanStarCatalog.inl` | **Généré.** Livré en version provisoire (21 étoiles) ; à régénérer depuis le BSC5 |
| `art/sky/fetch_sky_data.py` | Télécharge les deux jeux de données dans `art/sky/source/` (+ `manifest.json` avec SHA-256) |
| `art/sky/make_star_catalog.py` | BSC5 → `PanStarCatalog.inl` (couleur B-V → corps noir → sRGB linéaire), contrôle du format sur Sirius, Véga, Canopus |
| `tools/sky_integrate.py` | Éditeur : importe la texture de la Terre, crée `M_PanStars`, `M_PanEarth`, `M_PanSun` sous `/Game/Sky` |
| `tools/sky/stars.hlsl`, `tools/sky/earth.hlsl` | Code des nœuds Custom |
| `tools/sky/test_skymath.cpp` | 27 tests hors moteur |

Aucun fichier existant n'est modifié, sauf l'appel dans `APanGameMode` (étape 5). Le
`Build.cs` a déjà `CesiumRuntime` et `ProceduralMeshComponent`.

## Données (accord de l'utilisateur le 2026-12-05 : « Oui, les deux »)

| Fichier | Source | Licence | Taille |
|---|---|---|---|
| `art/sky/source/bsc5_catalog.gz` | Yale Bright Star Catalogue, 5e éd. révisée (Hoffleit & Warren 1991), CDS V/50 ; aussi à la NASA (HEASARC `bsc5p`) | Domaine public (catalog.data.gov : U.S. Government Works) | ~0,6 Mo ; 9 110 entrées, ~9 096 avec position |
| `art/sky/source/earth_blue_marble_2048.jpg` | NASA Visible Earth n° 57735, « The Blue Marble: Land Surface, Ocean Color, Sea Ice and Clouds », 2048×1024 | NASA, domaine public. Crédit : NASA Goddard Space Flight Center, image de Reto Stöckli | ~1 Mo |
| `PanStarCatalog.inl` (généré) | depuis le BSC5, V ≤ 6,5 | idem | ~0,45 Mo de source |

Le cloud et le dossier du PC vu par les fils n'ont pas accès à ces sites : le téléchargement
doit tourner sur le PC lui-même (Remote Control du fil POC, ou l'utilisateur). Si une URL a
bougé, le script dit quoi poser à la main et où.

## Intégration (fil POC)

1. Copier les fichiers du tableau aux mêmes chemins dans le dépôt.
2. Sur le PC, à la racine du dépôt :
   ```
   python art/sky/fetch_sky_data.py
   python art/sky/make_star_catalog.py
   ```
   Le second écrit `PanStarCatalog.inl` (~9 100 étoiles) et s'arrête si le format du
   catalogue est mal lu. Versionner `art/sky/source/` et le `.inl`.
3. Compiler. Points à surveiller (écrits sans le moteur) : les drapeaux de
   `UPrimitiveComponent` posés dans `MakeSkyPrimitive` (certains peuvent être passés en privé
   avec setter en 5.8), la signature `CreateMeshSection_LinearColor` (UV0 à UV3).
4. Éditeur fermé :
   ```
   UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
       -run=pythonscript -script="C:/Dev/Panselinos/tools/sky_integrate.py" -unattended
   ```
5. Dans `APanGameMode::StartPlay`, après `SetupLighting()` :
   ```cpp
   #include "Sky/PanSky.h"
   // ...
   if (APanSky* Sky = GetWorld()->SpawnActor<APanSky>())
   {
       Sky->SunIlluminanceLux = SunIntensityLux;
       ADirectionalLight* Sun = nullptr;
       for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
       {
           if (Cast<UDirectionalLightComponent>(It->GetLightComponent())->CastShadows) { Sun = *It; break; }
       }
       Sky->Init(FPanMoon::Find(GetWorld()), Sun ? -Sun->GetActorForwardVector() : FVector::UpVector);
   }
   ```
   Si le soleil bouge un jour (cycle jour/nuit), appeler `Sky->SetSunDirection(ToSun)` à chaque
   changement : les étoiles tournent avec lui.
6. Captures de contrôle, face aux photos Apollo :
   - Jour, au soleil, regard vers l'ouest à ~65° de hauteur : la Terre, éclairée à ~60 % côté
     est (Soleil à l'est), aucune étoile.
   - Même chose avec `-PanSunElevation=-10` (nuit) : ciel étoilé, Terre en croissant.
   - Vol vers la face cachée (longitude > 95° E) : la Terre passe sous l'horizon.
   - Dans une ombre de cratère en plein jour, regard vers le zénith : quelques étoiles brillantes.

Le journal indique au démarrage `Ciel prêt : N étoiles (...)` ; `[PROVISOIRE]` signale que
l'étape 2 n'a pas été faite.

## Comment c'est construit

- **Placement** : un acteur qui suit la caméra (`TG_PostUpdateWork`). Les étoiles sont sur une
  sphère de 40 000 km, la Terre et le Soleil à 36 000 km. Le relief de la Lune, plus proche,
  les masque par le simple test de profondeur. Filet de sécurité pour les tuiles non chargées :
  Terre et Soleil sont cachés si leur direction traverse la sphère de rayon 1 737,4 − 9,2 km.
- **Repères** : tout est calculé dans le repère lunaire ME (celui de la georeference Cesium),
  puis converti par `TransformEarthCenteredEarthFixedDirectionToUnreal`. Le passage est un
  miroir (droitier → gaucher) : il est détecté au démarrage, et le maillage des étoiles et la
  texture de la Terre en tiennent compte (`LocalYSign`). Vérifié hors moteur avec un passage
  en miroir simulé.
- **Orientation du ciel** : le pôle lunaire est pris égal au pôle de l'écliptique (écart réel
  1,54°) et la libration est ignorée (Terre fixe, GDD). L'angle de rotation de la Lune est
  déduit de la direction du Soleil donnée par le jeu et de la longitude écliptique du Soleil à
  la date : les étoiles restent cohérentes avec le Soleil quand il bouge.
- **Étoiles** : un carré par étoile (~9 100 × 4 sommets, `UProceduralMeshComponent`), dimensionné
  en pixels et reconstruit seulement si le champ ou la résolution change. Matériau additif non
  éclairé, tache gaussienne de ~2 px, divisé par l'exposition courante (nœud EyeAdaptation) :
  leur éclat ne dépend que de la magnitude limite.
- **Terre** : sphère du moteur orientée selon le repère terrestre (temps sidéral, axe incliné de
  23,44°), texture équirectangulaire, luminance lambertienne dans les mêmes unités que le sol
  (`SunIlluminanceLux`) : elle est exposée comme le sol, sans réglage. Vue d'Apollo 11 à la date
  de l'alunissage, le point de la Terre sous la Lune est vers 49° O, 6° S (Atlantique, Brésil).
- **Soleil** : disque de 0,53° à la luminance réelle relative (éclairement / angle solide, soit
  ~1,5 × 10⁵ dans les unités du POC). Si le bloom déborde, baisser `SunDiscLuminanceScale`.

### Visibilité des étoiles (proposition)

Luminance de fond L (cd/m², valeurs réelles) = sol éclairé dans le champ + 2 % de lumière
diffuse + éblouissement du Soleil si la caméra est au soleil (Stiles-Holladay, 10 E/θ²) +
éblouissement de la Terre + fond noir (2 × 10⁻⁴). Magnitude limite = 1,5 − 1,25 log10(L),
plafonnée à 6,5, adaptation de l'œil en ~4 s vers le noir et ~0,4 s vers le clair. La caméra est
« au soleil » sauf si un tracé de 30 km vers le Soleil touche le relief (toutes les 0,1 s).

| Situation (Apollo 11, Soleil à 12°) | Magnitude limite | Résultat |
|---|---|---|
| Au soleil, regard vers le zénith | −1,3 | aucune étoile |
| Au soleil, regard à l'horizon | −2,0 | aucune |
| Dans l'ombre, regard vers le zénith | −0,1 | Sirius, Canopus, α du Centaure (s'ils sont levés) |
| Dans l'ombre, sol éclairé dans le champ | −1,9 | aucune |
| Nuit, face visible, Terre pleine | 2,7 | ~120 étoiles sur tout le ciel |
| Nuit, face cachée | 6,1 | ciel plein (~5 000 sur tout le ciel) |

`StarVisibilityBoost` = 1 ajoute 4 magnitudes à tous ces cas.

## Points ouverts, à trancher ou à vérifier

1. **Le soleil du POC n'est pas physique à Apollo 11** : l'azimut 110° de `APanGameMode` est
   impossible là-bas. Le Soleil reste à moins de 1,54° de l'équateur lunaire, donc à Apollo 11
   (0,67° N) il se lève à l'est à ±1,6° près (azimut 88 à 92°). Le ciel reste cohérent, mais pour
   coller aux photos Apollo il faudrait un azimut de ~90°.
2. **La nuit** : le clair de Terre réel vaut ~1/8 000 du Soleil. Avec l'exposition fixe actuelle,
   la nuit sera noire à l'écran. Il faudra une exposition de nuit (≈ +13 diaphragmes), ou une
   lumière d'appoint, décision de DA à prendre au moment du cycle jour/nuit.
3. **Le réseau** : les deux curseurs doivent venir des réglages de la partie (hôte) quand ils
   existeront, pas de chaque joueur (décision du 2026-12-05).
4. **Libration** (±7° sur un mois) : ignorée, conformément au GDD. Facile à ajouter si on veut
   le réel.
5. **Station Albédo en orbite** (GDD §3.8, orbite basse ~100 km, un passage toutes les ~2 h) : pas dans ce lot ; elle pourra se placer
   comme la Terre (direction calculée, objet loin), mais en orbite basse elle demandera une vraie
   position et non un placement à distance fixe.

## Tests hors moteur

```
g++ -std=c++17 -O2 -Wall -Wextra -I PanselinosPOC/Source/PanselinosPOC/Private/Sky \
    tools/sky/test_skymath.cpp PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanSkyMath.cpp -o test_skymath
./test_skymath
```

27 tests : temps sidéral et longitude du Soleil contre les exemples de Meeus (12.a, 12.b, 25.a),
position et taille de la Terre vue d'Apollo 11, Terre masquée sur la face cachée et au ras de
l'horizon au limbe, cohérence Soleil/catalogue, rotations propres, clair de Terre, phases,
magnitudes limites, adaptation. Résultat au 2026-12-05 : tous passent (g++ et clang).
