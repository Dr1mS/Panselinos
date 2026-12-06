# Lot E0-8 : Base Tranquillité (site d'Apollo 11)

**Ce que fait le lot.** Il place le site d'Apollo 11 à sa vraie place, le balise et le rend scannable, et coupe les outils dans son périmètre (GDD §2.3 : on balise, on scanne, on nettoie autour). Il fournit :

- les **positions sourcées** des objets du site, chaque position avec sa source et son incertitude, et « position estimée » quand la source manque ;
- la **zone interdite** au nettoyage (pour E0-1) : un cercle de 75 m autour de l'étage de descente, la limite des artefacts recommandée par la NASA en 2011 ;
- la **position du site** et son rayon calme (pour E0-6 : aucun gag à moins de 50 m) ;
- le **scan** côté hôte : contrôle de portée, transaction `Scan` vers l'économie (E0-4), événement `scan`, et l'aire du site certifiée comme surface traitée au premier scan ;
- les événements `site_proche` et `site_quitte` du joueur local ;
- les **densités de cratères et de blocs procéduraux** pour le patch de sol du lot B, nulles sous les objets ;
- une colle Unreal mince (`APanHeritageSiteActor`) : formes de remplacement posées au sol, piquets du périmètre, visée de scan ;
- le **manifeste de licence** du modèle 3D NASA du module lunaire (`art/heritage/manifest.json`).

**Branche.** `claude/project-thread-tlpkcs` (branche imposée au fil cloud du lot E0-8, à la place de `lot/e0-8-apollo11`), partie des contrats E0-0 v1 (`claude/project-thread-krksq5`), vers `main` par PR. Le fil POC intègre (vague 2 pour le code, vague 3 pour les modèles).

## Dossiers du lot

| Dossier | Contenu |
|---|---|
| `PanselinosPOC/Data/Heritage/` | `apollo11.json` (sources, site, zone, objets, formes de remplacement) et `textes_fr.json` (noms et entrées de codex, par clé) |
| `Public/Heritage/`, `Private/Heritage/` | cœurs C++17 purs (`PanHeritageCatalog`, `PanHeritageScan`, `PanHeritageGround`), données compilées `PanHeritageData.inl` (générées), colle `PanHeritageSiteActor` |
| `tools/heritage/` | générateur et vérificateurs, test CMake, script MSVC, téléchargement des modèles, proposition au lot B |
| `art/heritage/` | manifeste des modèles 3D et de leurs licences |

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public/` et `.../Private/`.

## Positions retenues

Repère : Mean Earth (IAU), comme LROC et la georeference Cesium du POC. Écarts en mètres depuis le centre de l'étage de descente, est puis nord.

| Objet | Est | Nord | ± | Source principale |
|---|---:|---:|---:|---|
| Étage de descente | 0 | 0 | 0,3 m | LROC 2016 (Wagner et al. 2017) : 0,67416 N 23,47314 E, -1 926 m |
| Sismomètre passif (PSEP) | 0,3 | -28,5 | 0,4 m | LROC 2016 : 0,67322 N 23,47315 E |
| Rétroréflecteur (LRRR) | -1,5 | -21,8 | 2 m | écart LRRR - LM de Davies et al. 1987 ; contrôlé par l'ALSJ (18 m du patin sud) et l'ILRS |
| Caméra stéréo ALSCC | 0,3 | -20,0 | 2 m | ALSJ : sur un bloc 2 à 3 m au nord-est du LRRR (**position estimée**) |
| Drapeau couché | -7 | 5 | 5 m | devant les hublots, entre la caméra TV et le LM (SP-214, ALSJ) (**position estimée**) |
| Caméra de télévision | -13 | 17 | 6 m | ALSJ : bloc f à 31 m du LM et 10 m à l'ouest de la caméra (**position estimée**) |
| Disque commémoratif | -6,2 | 0 | 2 m | ALSJ : tombé au pied de l'échelle (patin +Z, ouest) (**position estimée**) |
| Sacs et équipements largués | -8,5 | 1,7 | 4 m | GDD §2.3, jetés par l'écoutille devant le porche (**position estimée**) |
| Traces vers Little West | 51,9 | -21,1 | 7 m | station Pan 5 de la photogrammétrie ALSJ, bord du cratère (**position estimée**) |

Les citations complètes (auteurs, URL, date de consultation) sont dans `apollo11.json`, et compilées dans le jeu.

**Critère T1.** L'étage de descente est à 0,00 m de la mesure LROC 2016 et à 5,3 m des coordonnées de Davies 1987 : sous les ±10 m de la gate T1, et sous l'objectif de ±2 m (**Proposition**) à l'échelle de la donnée. Le POC utilise déjà ces coordonnées (`FPanMoon::Apollo11Lat/Lon`).

**Ce qui reste estimé, et pourquoi.** Les cartes de traverse (USGS 1969 de Batson et Larson, USGS/DMA 1978, carte photogrammétrique de l'ALSJ en 2012) sont des images ou des PDF vectoriels que le cloud n'a pas pu télécharger : seules les positions écrites en toutes lettres ont été reprises. Pour recaler drapeau, caméra TV, disque et sacs à ±1 m, il suffit de lire leurs étiquettes dans le PDF vectoriel de l'ALSJ (`a11photomapVP120124.pdf`, ou `Apollo_11_photo_map.pdf` sur Wikimedia Commons) : voir INTEGRATION.md, étape 4. Le collecteur de vent solaire n'est pas placé : sa feuille est revenue sur Terre et il n'est pas établi ici que son mât soit resté.

**Repère des patins de l'ALSJ.** Origine au patin nord, X vers l'ouest, Y vers le sud ; le générateur le convertit avec un centre à 4,7 m du patin nord (diagonale de 9,4 m) et suppose ce repère aligné nord-sud **[H]** (±5° de cap, soit ±5 m à 60 m). Le transcript USGS confirme la convention d'horloge du LM (12 h = +Z à l'ouest, 9 h = sud, 7 h 30 = sud-est pour Pan 4).

## Choix réversibles faits par le lot (Proposition)

- **Périmètre = 75 m** autour de l'étage de descente (recommandation NASA 2011), en un seul cercle. Tous les objets et toutes les traces connues sont dedans (le plus loin à 59 m, emprise comprise).
- **Rayon calme = 125 m** : les 50 m du GDD §6 comptés depuis le bord du périmètre.
- **Scan depuis l'extérieur** : portée de 150 m, contrôlée par l'hôte ; tout objet se scanne depuis n'importe quel point du bord (le pire cas est à 132 m). La colle choisit l'objet le plus proche de l'axe de visée dans un cône de 5°.
- **Surface traitée** : au premier scan accepté sur le site, l'hôte certifie l'aire du périmètre (17 671 m², soit 176 714 587 cm²) par une transaction `Certification`, une seule fois.
- **Sacs d'Apollo 11 = patrimoine** (réponse par défaut validée) : scannables, jamais ramassables.
- **On peut marcher dans le périmètre** : le lot ne bloque pas le déplacement (fichiers du fil POC) ; les outils s'y coupent seulement. À trancher plus tard si l'on veut une barrière douce.
- Textes de codex sobres (`textes_fr.json`), faits tirés des sources.

## Cratères et blocs procéduraux sous les objets

Le patch du lot B sème cratères et blocs par cellule d'environ 167 m, avec une densité par lieu évaluée au centre de la cellule. `ApplyHeritageDensity` met cette densité à 0 pour toute cellule dont un cratère (rempart déformé compris) ou un bloc (éjectas compris) pourrait toucher l'emprise d'un objet, puis la ramène à 1 sur 150 m. Les rayons se calculent à partir des réglages du patch : 365 m pour les cratères et 185 m pour les blocs avec les réglages v2. Résultat sur 12 graines : 297 intrusions sans protection, 0 avec.

**Contrepartie visible :** plus aucun petit cratère procédural à moins de ~365 m du LM, là où les joueurs commencent. Le lot propose donc au lot B une exclusion par disque, plus fine (`propositions/groundpatch_exclusions.patch`, une trentaine de lignes, hash inchangé quand la liste est vide). Mesure sur les mêmes 12 graines : 0 intrusion, et 28 356 cratères gardés à moins de 150 m du LM, contre 28 593 sans protection et 0 avec la densité. Voir INTEGRATION.md.

## Tester

```
cmake -S tools/heritage -B build/heritage -DCMAKE_BUILD_TYPE=Release
cmake --build build/heritage
ctest --test-dir build/heritage --output-on-failure
```

Trois tests : `patrimoine` (catalogue, positions et contrôles croisés des sources, périmètre sur une grille de 20 cm, scan, proximité, densités sur de vrais patchs du lot B), `donnees_patrimoine` (le JSON est valide et le `.inl` compilé est à jour) et `manifeste_modeles` (chaque modèle a sa licence notée). Empreintes de référence, identiques en g++ 13, clang 18 et clang en `-DPAN_FAST_FP=ON` : `empreinte densité e7eb4c7bc7984166`, `empreinte catalogue b956f21959e667bd`. Sous Windows : `tools/heritage/check_msvc.ps1`.

Après une modification de `apollo11.json` : `python -I tools/heritage/make_heritage_data.py`, puis les tests.

## Ce que le lot attend des autres

- **E0-1** : `ICleanAuthority::SetForbiddenZones` avec `HeritageCatalog::GetForbiddenZones` ; 0 cm² nettoyé dedans.
- **E0-4** : accepter `TxKind::Scan` (cible = `HeritageObjectId`, refus `AlreadyScanned`) et `TxKind::Certification` émise par l'hôte ; `heritage.dossiers_per_scan` vient de `Data/Balance/ere0.json` (E0-5).
- **E0-6** : position du site par `GetSites`, rayon calme par `QuietSiteAt`, événements `site_proche`, `site_quitte` et `scan`. Les clés `patrimoine.*` et `codex.*` sont dans `textes_fr.json`.
- **E0-7** : afficher l'entrée de codex (`CodexKey`) à l'événement `scan`.
- **E0-10** : transporter `ScanRequest` du client à l'hôte et l'issue en retour.
- **E0-11** : ajouter `tools/heritage/` au CMake racine et les dossiers du lot à `tools/ci/proprietaires.json`.
- **Fil POC** : voir [INTEGRATION.md](INTEGRATION.md).

## Sites des rovers lunaires (Proposition du 2026-12-06)

`PanselinosPOC/Data/Heritage/rovers.json` prépare 13 autres sites (Lunokhod 1 et 2, LRV d'Apollo 15, 16 et 17, Yutu, Yutu-2, Pragyan, LEV-1 et LEV-2, Jinchan, et leurs atterrisseurs), au même format. Ils sont validés par `make_heritage_data.py --valider-tout` (test `donnees_rovers`) mais **pas compilés** : le `.inl` et les empreintes ci-dessus ne changent pas. Fiches : [ROVERS.md](ROVERS.md). Notice pour le fil POC : [INTEGRATION_ROVERS.md](INTEGRATION_ROVERS.md).
