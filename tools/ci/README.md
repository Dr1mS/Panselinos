# Lot E0-11 : banc, CI et télémétrie

**Ce que fait le lot.** Chaque branche est testée à chaque poussée, et chaque session de jeu laisse les mesures dont la gate de la slice de l'ère 0 a besoin. Base : GDD v0.10 (§3.5 jalons et règles anti-essoufflement, §8.2 gates J0 et VS), découpage « Vertical slice ère 0 » (fiche E0-11, gate de la slice, réponse par défaut sur GitHub Actions : tests C++ purs seulement, moins de 10 min par poussée), contrats E0-0 v1. Ce que le GDD ne dit pas est marqué **Proposition**.

**Branche.** `lot/e0-11-ci`, partie de `claude/project-thread-krksq5` (contrats E0-0), vers `main` par PR.

## Ce que contient le lot

| Fichier | Rôle |
|---|---|
| `.github/workflows/ci.yml` | Workflow GitHub Actions, à chaque poussée sur toute branche |
| `tools/CMakeLists.txt` | CMake racine : ajoute tout seul chaque `tools/<lot>/` qui a un `CMakeLists.txt` |
| `tools/ci/CMakeLists.txt` | Tests des lots déjà livrés sans `add_test` (patch de sol, ciel, régolithe), de `Data/Balance/ere0.json`, et des scripts de la CI |
| `tools/ci/proprietaires.json` | Carte des lots : dossiers de chaque lot, branches de chaque lot |
| `tools/ci/check_proprietaires.py` | Une branche de lot n'écrit que dans ses dossiers |
| `tools/ci/check_secrets.py` | Aucun secret, à commencer par le jeton Cesium ion, ni dans l'arbre ni dans l'historique de la branche |
| `tools/ci/check_empreintes.py` | Les empreintes de déterminisme sont les mêmes avec g++, clang et clang en fast-math, et valent les références |
| `tools/ci/empreintes_reference.json` | Références des lots déjà livrés (contrats, patch de sol) |
| `tools/ci/run_bench.py` | Lance le banc du patch de sol ; un test de temps hors cible n'y est pas bloquant |
| `tools/ci/run_regolithe.py` | Lance le test du régolithe en figeant la durée écrite dans son manifeste (sinon instable) |
| `tools/ci/annoter_echecs.py` | Affiche la fin de la sortie de chaque test en échec dans la page du job GitHub |
| `tools/ci/pc/build_pc.ps1` | Sur le PC : tests MSVC et empreintes, build packagé chronométré (gate J0), tests d'automatisation Unreal |
| `Public/Telemetry/PanTelemetry.h`, `Private/Telemetry/PanTelemetry.cpp` | Cœur C++17 pur : journal de session (JSON Lines) |
| `Public/Telemetry/PanTelemetrySubsystem.h`, `Private/Telemetry/PanTelemetrySubsystem.cpp` | Colle Unreal mince : fichier, touches, vitesse, images par seconde |
| `tools/playtest/` | Test du cœur, rapport de session, gate sur plusieurs sessions |
| `docs/playtest/` | Protocole de playtest, questionnaire (« voulez-vous continuer ? »), format du journal |

## Ce que fait la CI à chaque poussée

1. **Propriété et secrets** (environ 15 s). La branche `lot/e0-<N>-<nom>` appartient au lot E0-N ; tout fichier ajouté, modifié ou supprimé hors de ses dossiers fait échouer. Les commits déjà sur `main` ou `integ/*` ne comptent pas, ni ceux hérités de la branche d'un autre lot s'ils ne touchent que ses dossiers. Le scan de secrets lit chaque ligne ajoutée par les commits de la branche, puis tous les fichiers suivis ; il refuse aussi l'asset `Content/CesiumSettings/CesiumIonServers/`. Une valeur trouvée n'est jamais affichée en entier.
2. **Tests C++** avec g++ 13 en C++17, clang 18 en C++20 (option `PAN_CXX20` : Unreal 5 compile en C++20, et un cœur C++17 peut y casser), et clang 18 en `-ffast-math` (option `PAN_FAST_FP`, qui imite Unreal sous MSVC). Tous les tests CTest de tous les lots. Estimé à 2 ou 3 min par configuration (installation comprise), en parallèle.
3. **Déterminisme.** Les empreintes des trois configurations doivent être identiques et égales aux références.

Pas de build Unreal, aucun secret utilisé, aucun fichier LFS téléchargé (les quotas LFS de GitHub restent intacts).

## Ce que la CI attend des lots

- **Tests.** Un `tools/<lot>/CMakeLists.txt` avec `enable_testing()` et des `add_test`. Rien à ajouter ailleurs : le CMake racine le trouve. Noms de cibles préfixés par le lot (`cleanliness_core`, `test_cleanliness`), car toutes les cibles partagent un espace de noms. Un test Python se lance avec `-I -B` (pas de `__pycache__` dans le dépôt).
- **Mode flottant.** Respecter `PAN_FAST_FP` : `-ffast-math -ffp-contract=off` quand il est `ON`, comme `tools/contracts/`.
- **Empreintes.** Un test qui vérifie un déterminisme écrit `EMPREINTE <nom>=<hex>` sur sa sortie. Pour la fixer, le lot ajoute `tools/<lot>/empreintes_reference.json` : `{"<nom du test CTest>/<nom>": "<hex>"}`.
- **Branche.** `lot/e0-<N>-<nom>`. Une branche imposée par un fil cloud se déclare dans `proprietaires.json` (demande au lot E0-11). Une branche rattachée à aucun lot passe seulement si tous ses fichiers ont le même propriétaire.
- **Besoin d'un fichier d'un autre lot** : demande dans le `INTEGRATION.md` de son dossier, jamais de modification directe.

## Comment tester

```
cmake -S tools -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
python -I -B tools/ci/check_proprietaires.py --branche lot/e0-11-ci
python -I -B tools/ci/check_secrets.py --branche lot/e0-11-ci
```

Pour rejouer le contrôle de déterminisme : `-DCMAKE_CXX_COMPILER=clang++ -DPAN_FAST_FP=ON` dans un autre dossier de build, puis `check_empreintes.py collecte` sur chaque `Testing/Temporary/LastTest.log` et `check_empreintes.py compare`.

## Résultats mesurés (conteneur Linux, 5 décembre 2026)

| Mesure | Cible | Résultat |
|---|---|---|
| Tests CTest de la branche | tous verts | 8 sur 8, avec g++ 13, clang 18 en C++20 et clang 18 fast-math |
| Branche E0-4 + E0-5 + ce lot fusionnés | tous verts | 17 sur 17, aucun conflit de cible ; `Data/Balance/ere0.json` validé |
| Temps des tests | moins de 10 min par poussée | moins de 2 s de tests, compilation comprise moins d'une minute par configuration |
| Empreintes | identiques partout | contrats `cee10ebd9036a0cb`, patch de sol `e6a889166cc1d29a`, dans les trois configurations |
| Faux jeton Cesium dans un commit | échec | échec, y compris s'il est retiré par un commit suivant |
| Branche qui écrit hors de ses dossiers | échec | échec (fichier modifié ou supprimé) ; E0-0, E0-4 et E0-5 passent |
| Journal de 2 h synthétique, relu par le rapport | mesures exactes | premier m², 10³ m², autolaveuse, intervalle, part sans action, touches, images par seconde : exacts |

Le workflow lui-même n'a pas encore tourné : il tournera à la première poussée sur GitHub. Le script PC n'a pas pu être testé (ni Windows ni Unreal dans le cloud).

## Choix réversibles faits par le lot (Proposition)

- Déclencheur : poussée sur toute branche, et lancement à la main. Pas de déclencheur sur les PR, pour ne pas payer deux fois les minutes GitHub : la PR affiche l'état du dernier commit poussé.
- `ubuntu-24.04`, compilateurs nommés (`g++-13`, `clang++-18`) : les références ont été mesurées avec eux.
- Une poussée annule la CI encore en cours sur la même branche.
- Les tests de temps du banc du patch de sol ne bloquent pas en CI (les exécuteurs partagés varient du simple au double ; 133 à 213 ms mesurés ici pour une cible de 200 ms).
- Télémétrie : un déblocage = achat de la Matrice, outil ou machine débloqués, regroupés à 5 s près ; « se déplacer » = 0,3 m/s ou plus ; « action » = outil en marche, ou moins de 3 s après un dépôt, une vente, un achat, un scan ou un changement d'outil. Seuils dans `ActivitySettings`, rappelés dans l'en-tête du journal.
- Les touches comptées sont les touches physiques (et boutons de souris ou de manette) enfoncées au moins une fois, déplacement compris.
- Le parking de 10³ m² se juge entre 45 et 75 min, comme le critère du simulateur E0-5.
- `PanselinosPOC/Data/Audio/` revient à E0-9, que la carte des lots ne nommait pas : c'est la règle « données dans `Data/<lot>/` » appliquée au son, et E0-9 y écrit déjà `voix_penelope.json`.

## Ce que le lot attend des autres

- **Fil POC** : voir [INTEGRATION.md](INTEGRATION.md) (modules Slate, `.gitignore`, script PC, empreinte du patch de sol sous MSVC).
- **E0-12** : ouvrir la session de télémétrie au lancement de la partie de la slice et abonner son puits au bus d'événements.
- **E0-1, E0-3, E0-4** : émettre les événements du contrat 6 dont le rapport a besoin (`premier_m2`, `palier_surface` avec la surface cumulée en `Value`, `outil_debut` et `outil_fin`, `achat`, `outil_debloque`, `machine_debloquee` avec `Ref` = 1 pour l'autolaveuse).
- **Tous les lots** : les règles de la section « Ce que la CI attend des lots ».
