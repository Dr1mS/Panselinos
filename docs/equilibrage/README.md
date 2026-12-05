# Lot E0-5 : simulateur de progression de l'ère 0

**Ce que fait le lot.** Il prouve, avant tout playtest, que les deux premières heures de la slice tiennent les jalons du GDD, et il écrit les chiffres d'équilibrage de l'ère 0 dans `PanselinosPOC/Data/Balance/ere0.json` (seul lot à écrire ce dossier ; E0-3 et E0-4 le lisent). C'est la première tranche du simulateur hors moteur prévu par le GDD (§7.2, gate P2) : des bots à 1, 2, 4 et 8 joueurs, avec plusieurs profils, jouent de la brosse à dents jusqu'à l'achat de l'autolaveuse, qui termine la slice.

**Branche.** `lot/e0-5-equilibrage`, partie de `claude/project-thread-krksq5` (contrats E0-0 v1, PR #1), vers `main` par PR. Le fil POC intègre.

**Résultat** (détail et preuves dans le rapport généré [ere0.md](ere0.md)) : à 4 joueurs appliqués, premier m² vers 4 min 40 s, parking de 10³ m² vers 54 min, autolaveuse achetée vers 2 h 02, jamais plus de 21 min sans déblocage. Les 12 critères du lot sont tenus sur 20 parties par scénario.

## Fichiers

| Fichier | Rôle |
|---|---|
| `PanselinosPOC/Data/Balance/ere0.json` | Les chiffres de l'ère 0 (schéma des contrats E0-0) |
| `tools/progsim/src/` | Le simulateur, en C++17 pur, entiers seulement |
| `tools/progsim/src/PsEconomyStub.*` | Bouchon de l'économie (`IEconomyAuthority`, contrat 5), aux règles du cœur de E0-4 |
| `tools/progsim/profils.json` | Les bots, le monde simulé et les scénarios (**Proposition**) |
| `tools/progsim/tests/test_progsim.cpp` | Tests unitaires |
| `tools/progsim/verifier_regles.py` | Règles du GDD vérifiables sur les données seules |
| `tools/progsim/regenerer_rapport.py` | Régénère le rapport en une commande |
| `docs/equilibrage/ere0.md`, `ere0_reference.csv` | Rapport généré, courbe minute par minute de la partie de référence |

## Tester et régénérer

```
cmake -S tools/progsim -B build/progsim -DCMAKE_BUILD_TYPE=Release
cmake --build build/progsim
ctest --test-dir build/progsim --output-on-failure
```

Cinq tests, sept quand le cœur de E0-4 (PR #2) est dans le dépôt : `progsim_unitaires` (lecteur JSON, bouchon d'économie, débits du GDD, même graine même partie, 2 h simulées en moins d'une seconde), `progsim_criteres` (les critères du lot), `progsim_rapport_a_jour` (le rapport du dépôt correspond aux données), `equilibrage_schema` (`tools/contracts/check_balance.py`) et `equilibrage_regles` (`verifier_regles.py`). Avec E0-4 : `progsim_bouchon_egale_e04` (le bouchon et `Pan::Economy::EconomyAuthority` jouent exactement les mêmes parties) et `progsim_criteres_e04` (les critères tenus avec la vraie économie).

Après tout changement de `ere0.json` ou de `profils.json` :

```
python3 -I tools/progsim/regenerer_rapport.py
```

Autres usages : `build/progsim/progsim --partie appliques_4 3` (déroulé d'une partie, graine 3), `--equilibrage <autre.json>` pour essayer d'autres chiffres sans toucher au fichier du jeu, `build/progsim/progsim_e04 --economie e04` pour jouer avec le cœur de E0-4.

**Reproductible.** Le simulateur ne calcule qu'en entiers, à pas fixe de 100 ms, avec un générateur à graine (SplitMix64). L'étude complète (9 scénarios × 20 graines) donne la même empreinte en g++ 13 et clang 18, Release et Debug, C++17 et C++20 (`-DPAN_CXX_STANDARD=20`, la norme d'Unreal 5) : `0503717a6bf45cc0` pour les données livrées. Vérifié le 5 décembre 2026 avec le cœur de E0-4 (branche `lot/e0-4-economie`) copié dans le dépôt : même empreinte qu'avec le bouchon, et le chargeur de E0-4 (`economie_catalogue`) accepte `ere0.json`. Une partie de 2 h à 4 joueurs prend environ 15 ms ; l'étude entière, environ 2 s.

## Le modèle (Proposition)

Rien de ce modèle n'est dans le GDD ; il est volontairement simple, et la télémétrie de playtest (E0-11) dira où il se trompe.

- Un bot nettoie à largeur × vitesse de tête de son outil (multiplicateurs de la Matrice compris), multipliées par son **efficacité** : recouvrement des passages, demi-tours, cailloux.
- La poussière remplit sa réserve. Réserve pleine, l'outil cesse de ramasser (comme le veut E0-3) et le bot marche au dépôt, vend tout, achète selon sa politique, prend le meilleur outil débloqué et retourne au front.
- Le front est le bord d'un disque nettoyé centré sur le dépôt : la marche s'allonge à mesure que l'équipe nettoie (25 m au départ, ~90 m à 13 000 m²).
- L'hôte certifie la surface toutes les 10 s (Points de Certification). Un joueur va scanner Apollo 11, à 300 m du dépôt, et rapporte le premier Dossier Patrimoine.
- Achats immédiats, sans capsule ; seule la poussière brute se vend (réponses par défaut validées).

Profils de bots (`profils.json`) : **appliqué** (suit les objectifs, 70 % d'efficacité, achète le moins cher dès qu'il peut), **flâneur** (60 %, 2 min de pause toutes les 15 min, marche plus lente, scanne tôt), **optimiseur** (85 %, court au dépôt, n'achète que ce qui se rembourse avant l'autolaveuse et épargne pour le meilleur gain par Crédit). Deux profils de contrôle : **économe** (n'achète que les prérequis de l'autolaveuse) et **attentiste** (ne fait rien).

## Choix d'équilibrage (réversibles, faits seul, l'utilisateur étant absent)

Les largeurs et vitesses de base sont celles du GDD (§3.4.1). Tout le reste est une **Proposition** du lot.

1. **Poussière 100 g/m², vendue 100 CA/kg, soit 10 CA par m² nettoyé.** Un chiffre rond que le joueur peut convertir de tête (« 1 m² = 10 Crédits »). La densité est basse pour que la réserve d'un aspirateur reste portable (8 kg pour 80 m²).
2. **Réserves : 40 g, 500 g, 3 kg, 8 kg** (0,4, 5, 30 et 80 m² nettoyés). Choisies pour qu'une réserve se remplisse en 2 à 5 min avec chaque outil : un aller-retour au dépôt rythme la boucle courte (GDD §3.2) sans dépasser 20 % du temps passé à marcher (seuil du document de gameplay ; mesuré : 14 à 18 %). La brosse se remplit vers 5 min : le premier dépôt suit de peu le premier m².
3. **La Matrice compte 14 nœuds** : 3 outils, 9 améliorations facultatives, 1 nœud de patrimoine, l'autolaveuse. Les améliorations multiplient par ×1,5 (largeur, vitesse) ou ×2 (réserve) ; deux améliorations de même nature forment des paliers dont le coût croît de ×1,5 (GDD §3.5, règle 4). Lecture retenue de cette règle : « gains ×2 à ×10 par technologie » vaut pour les changements d'outil (×6, ×2,7, puis ×3,75 pour l'autolaveuse ; le ×25 de la brosse à la balayette vient du tableau du GDD) ; les paliers d'une même technologie gagnent moins.
4. **L'autolaveuse coûte 60 000 CA et 1 000 Points de Certification**, soit 10⁴ m² nettoyés : la surface du stade. Les Crédits fixent l'heure d'achat (~2 h) ; les Points garantissent qu'une équipe ne passe pas à l'ère 1 sans avoir nettoyé un stade, quelle que soit sa façon de jouer (ce sont eux qui bornent l'équipe économe).
5. **Le patrimoine n'est jamais obligatoire.** Le nœud `filtres_apollo` (réserve de l'aspirateur ×1,5, payé avec le Dossier d'Apollo 11) récompense le scan sans bloquer une équipe qui l'ignore. La clé de l'objet scanné par le bouchon (`apollo11_etage_descente`) est provisoire : la vraie vient de `Data/Heritage/` (E0-8).
6. **« Déblocage significatif »** (règle 1) : chaque achat de la Matrice compte, car aucun ne vaut moins de ×1,5 sur un outil. Le plus long creux est la fin de la phase balayette (~20 min) et la dernière marche vers l'autolaveuse (~19 min) ; E0-6 peut les meubler par des objectifs du siège.

## Question 10 m²/s du GDD contre 3,2 m²/s

Réponse par défaut appliquée : la Matrice comble l'écart. Les améliorations de l'aspirateur (suceur ×1,5 deux fois, turbine ×1,5) portent 4 aspirateurs à **10,8 m²/s nominaux** au moment de l'achat de l'autolaveuse. Le débit réellement tenu sur les 10 dernières minutes est d'environ **5 m²/s** : efficacité des joueurs et marche au dépôt. Si le GDD entend 10 m²/s tenus et non nominaux, il faudrait encore ×2 sur l'aspirateur.

Constat du simulateur : l'optimiseur n'achète pas la turbine (16 000 CA pour ×1,5) ; elle ne se rembourse pas avant l'autolaveuse. Les équipes appliquées l'achètent quand même, et elle reste utile en ère 1 si l'aspirateur y garde un rôle.

## Écart avec le jalon du stade (à trancher par Adrien)

Le GDD (§3.5) place le parking (10³ m²) à 1 h au passage de l'ère 0 à l'ère 1, et le stade (10⁴ m²) à 3 h en ère 1. Avec une ère 0 de 2 h qui finit à ~10 m²/s, l'équipe a nettoyé ~13 000 m² en achetant l'autolaveuse : **le stade tombe vers 1 h 50, en ère 0, une heure plus tôt que le tableau.** Le tableau du GDD est d'ailleurs incohérent avec ses propres débits : 4 autolaveuses à 3 m²/s nettoient 10⁴ m² en moins d'un quart d'heure, donc le stade ne peut pas arriver une heure après le début de l'ère 1.

Ce lot ne change rien au GDD. Il propose de recalculer les jalons du tableau §3.5 au-delà du parking avec le simulateur, quand l'ère 1 sera chiffrée. Le critère de la slice (autolaveuse entre 1 et 3 h, cible 2 h) est tenu.

## Ce que le lot attend des autres

- **E0-3 (outils, réserve, dépôt)** : lire largeurs, vitesses et réserves dans `ere0.json`, rien en dur. Réserve pleine : l'outil cesse de ramasser (le simulateur le suppose).
- **E0-4 (économie)** : rien de plus. Le bouchon suit ses règles (reste des ventes reporté, certification par l'hôte) et le test `progsim_bouchon_egale_e04` signalera tout écart dès la fusion des deux PR. Son chargeur fait des remarques non bloquantes sur les facteurs ×1,5 (« hors de ×2 à ×10 ») : c'est la lecture de la règle 4 expliquée au choix 3 ci-dessus.
- **E0-6 (objectifs)** : la frise des achats de la partie de référence (rapport, section « Partie de référence ») donne l'heure probable de chaque objectif.
- **E0-8 (patrimoine)** : une clé d'objet pour le premier scan d'Apollo 11 ; le simulateur suppose 1 Dossier par scan et un site à ~300 m du dépôt.
- **E0-11 (CI, télémétrie)** : ajouter `tools/progsim/` au CMake racine et à la CI, et le dossier du lot à `tools/ci/proprietaires.json` (`tools/progsim/`, `PanselinosPOC/Data/Balance/`, `docs/equilibrage/`). Mesurer en playtest les mêmes jalons (premier m², parking, heure de chaque achat, autolaveuse, part du temps à marcher) pour recaler `profils.json` puis `ere0.json`.
- **Fil POC** : rien à intégrer dans Unreal ; aucun fichier réservé n'est touché.

Aucun changement de contrat n'est demandé.

## Limites connues

- Le front en disque autour du dépôt est l'hypothèse la plus favorable : des joueurs qui nettoient loin du dépôt marchent plus.
- Les efficacités des profils sont des estimations ; ce sont les premiers chiffres à recaler avec la télémétrie.
- Une seule équipe sur un seul dépôt ; pas de nuit, de pente ni de zone interdite (la slice se joue de jour, autour du dépôt).
- La simulation s'arrête à l'achat de l'autolaveuse : l'ère 1 n'est pas chiffrée.
