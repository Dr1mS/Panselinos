# Carte et globe (lot E0-19)

Objectif du lot (plan du hub, section « Découpage en lots », validé par Adrien le
2026-12-15) : les zones propres tirées du masque d'E0-1, la surface en m² et en
pourcentage de la Lune, la carte de poche sur M et « , », et le globe du QG.

Décisions d'Adrien appliquées telles quelles :

- la carte s'ouvre avec **M ou « , »**, partout ;
- les zones propres apparaissent **en blanc** ;
- le pourcentage de la Lune s'affiche **avec tous ses zéros**, à côté des m²
  (« 9 030 m² » et « 0,000 000 023 806 % » à la fin de l'ère 0 du scénario).

Le plan ajoute : carte ouverte sans arrêter la marche ; QG, dépôts, coéquipiers,
patrimoine, capsules et fusées en vol ; zoom de 3 km autour de soi jusqu'à la Lune
entière ; même carte que le globe du QG, en version de poche ; globe qui part de la
Lune entière et zoome jusqu'à la carte locale ; jamais de % de cellule.

Tout le reste est marqué **Proposition** dans le code et ci-dessous. Moon Sweepers
a servi d'inspiration pour le besoin (voir son avancée sur un globe), pas pour la
forme : ni hexagones, ni bandes de chantier, ni sa mise en page. La carte reprend la
palette de la visière (E0-7) et des maquettes du hub (ambre, blanc, gris lunaire).

## Ce qu'il y a dans le dépôt

| Fichier | Rôle |
|---|---|
| `Public/Map/PanMapCoverage.h`, `Private/Map/PanMapCoverage.cpp` | Couverture de la carte : une vignette de 32 × 32 pixels de 0,96 m par tuile du masque, tirée du masque d'E0-1 sans le modifier ; deltas et état complet pour les joueurs. |
| `Private/Map/PanMapGeometry.cpp` | Repère des vignettes (celui des tuiles d'E0-1), en flottant strict. |
| `Public/Map/PanMapText.h`, `Private/Map/PanMapText.cpp` | Aire de la Lune en entier exact, pourcentage avec tous ses zéros (division longue, troncature), m², km, distances. |
| `Public/Map/PanMapView.h`, `Private/Map/PanMapView.cpp` | Projection orthographique centrée (une seule pour la carte et le globe), propreté, relief ombré, repères (bords, fusion), échelle, graticule. |
| `Public/Map/PanMapModel.h`, `Private/Map/PanMapModel.cpp` | Carte de poche (`PocketMap`) et globe du QG (`HqGlobe`) : zoom animé, fondu, lignes de chiffres, aides de touche. |
| `Public/Map/PanMapSubsystem.h`, `Private/Map/PanMapSubsystem.cpp` | Colle Unreal côté monde : couverture tenue à jour, deltas, texture du globe, repères. **Non compilé dans le cloud.** |
| `Public/Map/PanMapComponent.h`, `Private/Map/PanMapComponent.cpp` | Colle côté joueur local : touches, image, relief en tâche de fond. **Non compilé dans le cloud.** |
| `Private/Map/SPanMap.h/.cpp` | Widget Slate (image, repères, chiffres, échelle). **Non compilé dans le cloud.** |
| `Public/Map/PanHqGlobeActor.h`, `Private/Map/PanHqGlobeActor.cpp` | Globe holographique du QG. **Non compilé dans le cloud.** |
| `tools/map/test_map.cpp` | Tests du cœur avec le vrai masque d'E0-1 (102 vérifications). |
| `tools/map/carte_scenario.cpp` | Fin d'ère 0 simulée autour d'Apollo 11 (QG, carrés de travail, allées, dépôt avancé) ; écrit les trames des maquettes. |
| `tools/map/maquette.py` | Met ces trames en image (maquettes, pas le rendu du jeu). |
| `tools/map/check_msvc.ps1` | Mêmes tests sous MSVC, en `/fp:precise` puis `/fp:fast`. |

## Tests

```
cmake -S tools -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -R carte --output-on-failure
```

- `carte` : textes (10 000 m² = « 0,000 000 026 362 % », la Lune entière = 100 %),
  couverture (relecture partielle = relecture entière, estimation à 10 %, delta et
  état complet rejoués à l'identique chez un joueur, paquets invalides refusés,
  repli en cellules sans perte d'aire), projection, propreté (un trait de brosse de
  2 cm reste visible), relief, repères, carte de poche, globe.
  `EMPREINTE carte=8cea951d8cbee9f1`.
- `carte_scenario` : fin d'ère 0 (9 030 m², 128 vignettes, 182 Kio, état complet de
  13 075 octets pour un joueur qui arrive), de la vue à 3 km à la Lune entière.
  `EMPREINTE fin_ere0=4435145e44fe1840`.

Empreintes changées le 15 décembre 2026 par la carte partagée en coop (format 2 :
16 niveaux par pixel, pixels changés seulement, fusion au maximum ; voir
`tools/coop/CARTE.md`). `fin_ere0` remesurée le même jour après la correction
du propre fantôme d'E0-1 (9 030 m² au lieu de 9 028).

Mêmes empreintes avec g++ 13 (C++17), clang 18 (C++20) et clang 18 en fast-math
(2026-12-15). MSVC : `check_msvc.ps1` sur le PC.

Maquettes (relief NAC réel d'Apollo 11, hors dépôt car le LFS est bloqué depuis le
cloud) : `/mnt/project-files/carte/` du projet. Pour les refaire :

```
build/map/carte_scenario /tmp/carte <mnt>/nac_apollo11
python3 -I tools/map/maquette.py /tmp/carte /tmp/carte_png
```

## Choix (Propositions)

- **Couverture à 0,96 m.** Le masque d'E0-1 a des texels de 4 cm (590 Kio par
  tuile de 30,72 m) et un octet de propreté par cellule de ~1,5 km², qui ne bouge
  pas de toute l'ère 0. La carte garde donc sa propre image, 1 pixel de 0,96 m par
  bloc de 24 × 24 texels : ~1,4 Kio par tuile touchée, 22 Mo pour 16 384 tuiles
  (de quoi tenir l'ère 1). Au-delà, les tuiles les plus anciennes se replient dans
  leur cellule, sans perdre d'aire.
- **Un pixel traversé reste visible.** La valeur d'un pixel est arrondie au plus
  proche mais jamais à 0 : un trait de brosse de 2 cm apparaît sur la carte à 3 km.
  L'affichage relève les faibles couvertures (0,35 + 0,65 √f) pour que le travail
  se voie (critère d'Adrien : « rendre ce monde vivant par notre passage »).
- **Seuils contre le grisé.** Voir « Constat » : un texel ne compte qu'à partir de
  3 sous-échantillons sur 8, et un pixel qu'à partir de 4 texels pleins.
- **L'hôte lit, les joueurs reçoivent.** L'hôte relit le masque autour de chaque
  joueur 3 fois par seconde (rectangle changé seulement, 4 tuiles entières au plus
  par appel ≈ 5 ms) et envoie les pixels changés toutes les 1,5 s (message 80 de la
  coop, 0,26 Kio/s par joueur à 8). Un joueur qui arrive reçoit tout (13 Kio en fin
  d'ère 0) ; ce qu'il reçoit se fusionne au maximum, et il relit aussi son propre
  masque en simple aperçu, remplacé à chaque relecture et oublié hors du rayon
  (`tools/coop/CARTE.md`).
- **16 niveaux par pixel.** Une carte n'a pas besoin de 256 nuances : 0 à 15
  (rangés ×17), le moindre trait restant au moins à 1.
- **Une projection pour tout.** Orthographique, centrée sur le joueur (poche) ou
  sur le point visé (globe) : à 3 km c'est une carte à plat, à 3 700 km c'est la
  Lune vue de face. Nord en haut ; la boussole d'E0-20 donne le cap.
- **Zoom** : 11 paliers de 3 km à 3 700 km (×2 environ), la carte se rouvre
  toujours à 3 km, là où l'on travaille.
- **Repères** : vous, QG, dépôts, coéquipiers, objectif restent au bord quand ils
  sortent de la vue (flèche) ; les repères qui se recouvrent se fondent dans le
  plus prioritaire (« QG +7 » vu de loin).
- **Pourcentage** : 12 décimales, tronqué (jamais arrondi vers le haut),
  espaces insécables par groupes de 3. Les sites patrimoniaux balisés entrent dans
  le % (GDD §2.3, « surface traitée »), pas dans les m² nettoyés.
- **Globe du QG** : rotation lente au repos (un tour en 2 min), E à portée pour le
  consulter, glisser pour tourner, molette pour zoomer, F pour revenir sur le QG.
  Sous 300 km de large, la sphère laisse place à la carte à plat.
- **Halo des vues larges** : au-delà de 20 km de large, le nettoyage ne fait que
  quelques pixels ; un halo blanc le rend visible.

## Constat pour E0-1 (non corrigé ici)

`CleanlinessAuthority::Materialize()` remplit une tuile nouvellement chargée avec
des sous-échantillons tirés au hasard d'après l'octet de sa cellule. En fin d'ère
0, l'octet vaut ~1 : environ 1 sous-échantillon sur 256 passe « propre » au hasard
dans chaque tuile neuve. Sans seuil, la carte grisait une large bande le long des
allées (chaque tuile chargée en passant semblait un peu nettoyée). La carte s'en
protège (seuils ci-dessus, vérifié par `carte_scenario`), mais d'autres lecteurs
du masque (rendu proche, CleanFeel) peuvent voir ce mouchetis : à regarder par le
propriétaire d'E0-1.

## Ce qui manque encore

- Relief global : seul le MNT NAC d'Apollo 11 est branché ; au-delà de ~3,5 km la
  carte est un disque gris. Un relief LOLA global (même format `.json` + `.f32`)
  est à produire sur le PC (voir `INTEGRATION.md`).
- Repères du QG et des dépôts avancés
  (E0-18), des fusées (E0-16), des capsules ; textes dans la table de la visière
  (E0-20) ; matériau holographique du globe (E0-21).
