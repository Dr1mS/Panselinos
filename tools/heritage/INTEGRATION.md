# Intégration du lot E0-8 (pour le fil POC)

**Aucun fichier réservé n'est modifié.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/` ou `Shaders/Regolith/`. Le lot n'ajoute que ses dossiers : `Public/Heritage/`, `Private/Heritage/`, `PanselinosPOC/Data/Heritage/`, `art/heritage/`, `tools/heritage/`.

**Ce qui entre dans le module.** Quatre `.cpp` de `Private/Heritage/` (UBT les prend tous). Ils lisent sans les modifier `Contracts/` (E0-0), `GroundPatch/PanGroundPatch.h`, `PanCubeSphere.h`, `PanDetMath.h`, `../GroundPatch/PanFloatModel.h` (lot B) et `PanMoon.h` (POC). Aucune dépendance de module nouvelle (`CesiumRuntime` est déjà là). Les trois cœurs sont compilés en flottant strict par `PAN_FP_STRICT_BEGIN`, comme le lot B. Les données sont compilées dans `PanHeritageData.inl` : aucun fichier à embarquer au packaging.

## Étapes sur le PC

1. **Compilation** du module sans nouvel avertissement. La colle `PanHeritageSiteActor` n'a jamais été compilée (pas d'Unreal dans le cloud) : renvoyer les erreurs au lot E0-8, qui corrige dans sa branche.
2. **Empreintes MSVC** : `powershell -ExecutionPolicy Bypass -File tools/heritage/check_msvc.ps1`. Les deux configurations doivent afficher `empreinte densité e7eb4c7bc7984166`, `empreinte catalogue b956f21959e667bd` et `OK`.
3. **Carte de la slice (E0-12)** : poser un `APanHeritageSiteActor` dans `VS_Ere0` (n'importe où : il se place seul d'après la georeference). Dans le mode de jeu de la slice :
   - `SetEventSink(bus)` avec le bus d'événements ;
   - sur l'hôte, `BindHostServices(economie, prochainIdHote)`, puis transmettre les scans des clients à `HostRequestScan` (E0-10) ;
   - passer `GetCatalog().Zones()` à `ICleanAuthority::SetForbiddenZones` (E0-1) ;
   - une touche « scanner » (Proposition : clic droit tenu) qui appelle `FindScanTarget(caméra, direction)` puis envoie la `ScanRequest`.
4. **Recaler les objets estimés (facultatif, ~10 min)** : télécharger le PDF vectoriel de l'ALSJ `https://apollojournals.org/alsj/a11/a11photomapVP120124.pdf` (ou `Apollo_11_photo_map.pdf` sur Wikimedia Commons), lire les positions des étiquettes « Flag », « TV », « SWC » et des patins avec `pdftotext -bbox` ou Inkscape, les convertir en mètres avec l'échelle de la carte, puis remplacer les positions « offset » du drapeau et de la caméra TV dans `apollo11.json` par des positions `patins_lm`, baisser leur incertitude et relancer `python -I tools/heritage/make_heritage_data.py`. Ou renvoyer les valeurs lues au lot E0-8.
5. **Captures** : vue du site depuis 150 m et depuis le bord du périmètre, soleil à 8°, avec les formes de remplacement et les piquets.

## Patch de sol : deux façons de protéger les objets

Le critère du lot est « aucun bloc ni cratère procédural sous un objet ».

**A. Sans toucher au lot B (prêt maintenant).** Dans `APanGroundPatchActor`, après avoir rempli `PanGroundParams` et avant `BuildGroundPatch`, ajouter un appel :

```cpp
#include "Heritage/PanHeritageSiteActor.h"
// ...
APanHeritageSiteActor::ApplyToGroundParams(Params);
```

Résultat mesuré : 0 intrusion sur 12 graines. Mais la densité du lot B est évaluée par cellule de ~167 m, donc il faut la couper sur 365 m autour du LM : **plus aucun petit cratère procédural près du site**, là où les joueurs commencent. Le hash du patch change autour d'Apollo 11 (graine 42 avec le sol synthétique du banc : `18e3b029819c1dd9` devient `f29d2ecf5c92fb6f`).

**B. Recommandé : exclusion par disque dans le lot B.** `tools/heritage/propositions/groundpatch_exclusions.patch` ajoute `PanGroundParams::exclusions` (une trentaine de lignes) : un cratère dont le rempart borné, ou un bloc, touche un disque n'est pas posé, et les tirages aléatoires restent dans le même ordre. Avec une liste vide, le patch donne exactement le même hash qu'avant (vérifié : `18e3b029819c1dd9`). Sur les 12 mêmes graines : 0 intrusion, et 28 356 cratères gardés à moins de 150 m du LM (28 593 sans protection, 0 avec la façon A). Pour l'adopter :

```
git apply tools/heritage/propositions/groundpatch_exclusions.patch
```

puis, dans `APanGroundPatchActor` :

```cpp
for (const Pan::Heritage::ExclusionDisc& D : Pan::Heritage::MakeExclusionDiscs(Pan::Heritage::HeritageCatalog::LoadBuiltIn()))
{
	PanGround::PanExclusionDisc E;
	E.dir[0] = D.Dir[0]; E.dir[1] = D.Dir[1]; E.dir[2] = D.Dir[2];
	E.radiusM = D.RadiusM;
	Params.exclusions.push_back(E);
}
```

Le choix entre A et B appartient au fil POC, propriétaire du lot B. Les deux sont déterministes (même résultat sur chaque PC).

## Modèles 3D (vague 3)

`python tools/heritage/fetch_models.py` télécharge le module lunaire de NASA 3D Resources au commit figé et vérifie son SHA-256 (`data/heritage/`, ignoré par git). Licence et retouches à faire avant import (retirer l'étage de remontée, échelle ×1,47, échelle vers l'ouest, Draco et WebP) : `art/heritage/manifest.json`. Les autres objets n'ont pas de modèle NASA : formes de remplacement en attendant.

**Puis.** Signaler au lot E0-8 les erreurs de compilation éventuelles, le choix A ou B, et les captures.
