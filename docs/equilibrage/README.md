# Lot E0-5 : simulateur de progression de l'ère 0

**Ce que fait le lot.** Il prouve, avant tout playtest, que les deux premières heures de la slice tiennent les jalons du GDD, et il écrit les chiffres d'équilibrage de l'ère 0 dans `PanselinosPOC/Data/Balance/ere0.json` (seul lot à écrire ce dossier ; E0-3 et E0-4 le lisent). C'est la première tranche du simulateur hors moteur prévu par le GDD (§7.2, gate P2) : des bots à 1, 2, 4 et 8 joueurs, avec plusieurs profils, jouent de la brosse à dents jusqu'à l'achat de l'autolaveuse, qui termine la slice.

**Branche.** `lot/e0-5-equilibrage`, partie de `claude/project-thread-krksq5` (contrats E0-0 v1, PR #1), vers `main` par PR. Le fil POC intègre.

**Résultat** (détail et preuves dans le rapport généré [ere0.md](ere0.md)), avec la vente par fusée du hub : à 4 joueurs appliqués, premier m² vers 1 min 47 s, premiers Crédits vers 4 min 24 s, parking de 10³ m² vers 14 min 30 s, autolaveuse achetée vers **1 h 00** (57 min 43 s à 1 h 02), jamais plus de 23 min sans déblocage ; un joueur seul est payé vers 4 min 33 s. Les 13 critères sont tenus sur 20 parties par scénario. Avant le hub (vente au dépôt, 15 décembre 2026, PR 22) : 1 min 47 s, 12 min et 1 h 00 ; avant la PR 22 : 4 min 40 s, 54 min et 2 h 02.

## Équipement du joueur : arbre d'améliorations enrichi (15 décembre 2026)

Demandé par Adrien : beaucoup plus d'améliorations (« un peu de tout »), sans obligation de tout acheter en ère 0 ; les joueurs choisissent selon leur besoin, le reste sert en ère 1. Décidé le 15 décembre (GDD §3.4.4) : vitesse à pied par les bottes seulement, ×1,45 au plus et hors nettoyage ; saut ≤ 4,4 m ; équipement partagé par l'équipe sauf les couleurs de combinaison. Prix et effets précis : **Proposition**.

| Famille | Nœuds (prix en CA, prérequis) | Effet |
|---|---|---|
| Outils | frange de balayette 700 ; tuyau de vidage 1 200 (balai-brosse) | balayette ×1,4 de largeur ; vider au dépôt à 12 m au lieu de 4 |
| Bottes | semelles crantées 400 ; bottes à ressort 3 000 ; servo-genoux 10 000 | marche et course ×1,15, ×1,15, ×1,095 (×1,447 au total), hors nettoyage |
| Saut | ressorts de mollet 250 ; amortisseurs 1 200 ; longue détente 5 000 | saut ×1,25 puis ×1,25 (2,8 → 4,4 m) ; à la réception, l'élan est gardé 0,35 s |
| Visière | guide de bande 500 ; balises d'équipe 300 ; détecteur d'oublis 2 500 ; détecteur d'épaves 2 000 | aides à l'écran (fonctions débloquées) |
| Combinaison | couleurs d'équipe 500 ; lampe frontale 800 | personnalisation (par joueur) ; lampe sur le casque |
| Pour l'ère 1 | sacoche ventrale 18 000 ; cartographe 20 000 ; gants de précision 30 000 | réserves ×1,5 ; carte enrichie ; largeur ×1,1 des 4 outils |

Contrats : deux effets de plus dans la Matrice, `player_modifier` (vitesse, saut, portée du dépôt, plafonds dans `Contracts/PanPlayer.h`, vérifiés par `check_balance.py` et le catalogue E0-4) et `unlock_feature`. Simulateur : la portée du dépôt et la vitesse des bottes raccourcissent les allers-retours ; le guide de bande et le détecteur d'oublis sont supposés rendre le nettoyage 8 % et 3 % plus efficace (hypothèse, `efficacite_fonctions_permil` dans `profils.json`). Les profils appliqué et flâneur n'achètent un nœud facultatif que s'il coûte au plus 12 % de l'autolaveuse ; le profil « collectionneur » achète tout.

Résultat (200 parties) : 4 appliqués 1 h 02 (1 h 00 à 1 h 04), optimiseurs 45 min 23 s, flâneurs 1 h 29, mixte 59 min 43 s ; 4 collectionneurs (tout acheté) 1 h 08 (1 h 07 à 1 h 12). Les 13 critères restent verts.

Limite : en coop, l'économie n'existe que chez l'hôte ; un client garde la vitesse et le saut de base tant que le miroir de l'économie n'est pas branché côté Unreal (intégration coop).

## Hub de l'ère 0 : fusées, dépôt avancé, vestiaire (lot E0-17, 15 décembre 2026)

Décidé par Adrien le 15 décembre 2026 (plan du hub, https://claude.ai/artifact/Wq9ynB3QRbu3MuLasFQqTB) : on vend en remplissant une fusée qui part vers la Terre quand elle est pleine, et l'équipe est payée quand la Terre reçoit la livraison. Le lot E0-16 (PR 24) a codé le pas de tir ; E0-17 recale ses chiffres sur l'ère 0 en 1 h et vérifie le tout au simulateur. Tout ce qui suit est une **Proposition**, sauf la règle des 2 minutes (plan validé), le vol de 90 s (réponse par défaut n° 3 du plan) et la cible d'1 h (décision du 15 décembre).

**Le simulateur joue le vrai hub.** `progsim` compile le pas de tir du lot E0-16 (`Launch/PanLaunchPad`) et le dépôt du lot E0-3 en mode silo, et lit `Data/Launch/ere0.json`. Vider sa réserve ne paie plus : la poussière attend au silo, part par fusée pleine (cycle de 15 s au plus court), et les Crédits tombent 90 s après le décollage. `progsim --sans-fusee` rejoue l'ancienne vente au dépôt, pour comparer.

**Ce que la fusée coûtait à l'ère 0, prix inchangés : 16 minutes.** Avec les prix de la PR 22, l'autolaveuse passait de 1 h 00 à 1 h 16 pour 4 appliqués. Mesures (même équilibrage, médianes sur 20 graines) :

- payer les 3 fusées dans la Matrice : environ 6 min ;
- le délai de paiement (remplissage, compte à rebours, vol) et les vidages en vagues : environ 10 min. Un vol de 30 s au lieu de 90 s ne regagne qu'1 min : le délai vient surtout de ce que l'argent arrive quand le joueur est reparti, et qu'il n'achète qu'en revenant au mur d'équipement.

**Ce que E0-17 change pour revenir à 1 h :**

1. **Charges des fusées** recalculées par `tools/launch/dimensionner.py` (règle du plan : environ 2 min de travail d'un joueur seul avec l'outil du moment, le Colis plafonné à une réserve de brosse) : **Colis 250 g, Navette-cargo 10 kg, Cargo 25 kg, Gros-porteur 40 kg**.
2. **Nœuds des fusées dans la Matrice** : Navette-cargo **150 CA** (après la balayette), Cargo **2 000 CA** (après le balai-brosse et la Navette-cargo), Gros-porteur **8 000 CA** (après l'aspirateur et le Cargo). Dans la partie de référence (4 appliqués, graine 1), la balayette s'achète à 5 min 56 s, la Navette-cargo à 7 min 42 s, le Cargo à 17 min 36 s et le Gros-porteur à 35 min 31 s ; à 4 joueurs, le Cargo suffit presque jusqu'à la fin (le Gros-porteur sert surtout à 8 joueurs).
3. **Tous les autres prix de la Matrice × 0,75**, arrondis : balayette 110 CA, bac 300, balai-brosse 6 800, sac 2 600, tête large 3 800, aspirateur 26 000, suceurs 9 000 puis 13 500 (palier ×1,5), autolaveuse **130 000 CA** + 1 000 PC (120 000 avant la révision des réserves ci-dessous). Les 4 améliorations de réserve sont à moitié prix (voir plus bas) : bac 150, sac 1 300, cyclone 3 000, filtres Apollo 2 250 + 1 DP. C'est le levier le plus simple qui garde l'ordre des achats et les paliers de la règle 4.
4. **La fusée dressée est la plus grosse que le silo remplit déjà, sinon le Colis** (changement du pas de tir d'E0-16). Avant, c'était toujours la plus grosse débloquée : un joueur seul qui achetait la Navette-cargo attendait 10 kg avant d'être payé. Acheter une fusée ne ralentit donc jamais les paiements. « Silo engorgé » se mesure à la plus grosse fusée débloquée (2 pleines en attente).
5. **Les bots écoutent P.É.N.É.L.O.P.E.** : silo engorgé, ils achètent la fusée suivante dès qu'ils le peuvent ; et un bot dont l'achat voulu vient d'être payé rentre au QG s'il a rempli au moins la moitié de sa réserve (sinon ils n'achetaient qu'en revenant réserve pleine, jusqu'à 5 min plus tard). L'optimiseur compte le débit maximal du pas de tir dans son calcul de gain.

**Résultat** : 4 appliqués 1 h 00 (57 min 43 s à 1 h 02), optimiseurs 47 min, équipe mixte 59 min, flâneurs 1 h 25, économes 1 h 04 ; un joueur seul est payé vers 4 min 33 s (seuil : 6 min, plan : « environ 5 minutes »). À 4 appliqués, le silo est engorgé environ 13 min en tout sur l'heure (médiane), surtout juste avant l'achat d'une nouvelle fusée : c'est le signal voulu pour l'acheter.

**Améliorations de réserve : un pur gain de place, à moitié prix (décidé par Adrien le 15 décembre ; chiffres : Proposition E0-17).** Constat de départ : avec la fusée, une réserve plus grande ne faisait plus gagner de temps (sans l'une d'elles, autolaveuse à ±1 min près au même moment), car la marche au dépôt ne pèse que 12 à 18 % du temps. Prix divisés par 2 : bac 150, sac 1 300, cyclone 3 000, filtres Apollo 2 250 + 1 DP. Un second effet « allure outil rangé » a été essayé puis retiré : Adrien a décidé que la vitesse à pied ne viendrait que des bottes (fil « Enrichir l'arbre d'améliorations de l'ère 0 »). Les améliorations se remboursent de nouveau : appliqués 1 h 00 contre économes 1 h 04, devant à 20 graines sur 20. L'autolaveuse passe de 120 000 à 130 000 CA pour garder l'heure.

**Dépôt avancé et vestiaire** (`Data/Balance/hub_ere0.json`, repris dans `Data/Hq/qg_ere0.json` que lit le QG d'E0-18 ; `tools/progsim/verifier_hub.py` vérifie que les deux concordent) :

- **dépôt avancé 2 000 CA** (500 avant) : il apporte un second pas de tir, donc autant de débit d'expédition qu'une fusée Cargo, au même prix ; il n'est utile qu'à 200 m ou plus du QG, ce que le simulateur ne joue pas (front en disque autour du QG) ;
- **vestiaire 1 500 CA** (2 000 × 0,75) : il ne sert qu'au-delà de 16 joueurs par QG.

**Nettoyage des emplacements de modules du QG** (part propre exigée : 75 %), par un joueur seul et appliqué avec l'outil qui arrive dans la capsule : hall 62 s (balayette), salle du globe 58 s (balai-brosse), atelier 35 s (aspirateur ; rayon porté de 4 à 6 m, il se faisait en 15 s), garage 47 s (aspirateur), vestiaire 62 s (balayette), disque d'un dépôt avancé 40 s (balai-brosse). À 4 joueurs, quatre fois moins. Bornes vérifiées par `verifier_hub.py` : 20 à 90 s.

## Révision du 15 décembre 2026 : ère 0 raccourcie vers 1 h

Adrien trouvait l'ère 0 trop longue (2 h 02 à 4 joueurs). Il a décidé deux changements le 15 décembre 2026 :

1. **La brosse à dents enlève toute la couche en un passage** (`layer_quarters_per_pass` : 4). Retour sur la décision du 6 décembre (4 passages d'un quart).
2. **Les outils nettoient toute leur largeur à toute vitesse, même en marchant à 3,5 m/s** (option B du fil « Corriger la largeur du grand balai », PR #21). Le trait ne s'amincit plus : la tête traîne derrière le curseur à `head_speed_mm_s`, toujours en pleine largeur. Le débit en jeu est donc largeur × min(vitesse du geste, `head_speed_mm_s`).

**Durée cible décidée par Adrien le 15 décembre 2026 : ~1 h pour une équipe normale de 4 (profil « appliqué »)**, même si les joueurs les plus rapides finissent plus tôt.

Ce que la révision change (tout est **Proposition**, sauf les deux décisions ci-dessus) :

- **Vitesse de tête : 3 500 mm/s pour les 4 outils** (la marche, `MoonCharacter::WalkSpeed`). C'est le plafond de la pleine largeur : en marchant, on nettoie sans trou ; en courant (9 m/s), on laisse des trous. Les largeurs restent celles du GDD §3.4.1. Débits nominaux à la marche : 0,07, 0,875, 2,1 et 3,5 m²/s (le GDD disait 0,002, 0,05, 0,3 et 0,8).
- **Le simulateur fait marcher les bots en nettoyant** : débit = largeur × min(vitesse de tête, allure du bot) × efficacité. Allures (`nettoyage_max_mm_s` dans `profils.json`) : 3,5 m/s pour l'appliqué, 3 m/s pour le flâneur, 9 m/s pour l'optimiseur (il courrait si l'outil le permettait ; à 3,5 m/s de tête, il nettoie comme les autres).
- **Les trois améliorations de vitesse sont retirées** (`balayette_poils_1`, `balayette_poils_2`, `aspirateur_turbine`) : au-delà de la marche, elles ne servaient qu'à courir en nettoyant, ce qui faisait exploser le débit et privait l'autolaveuse de son intérêt. Leurs textes restent dans la visière (E0-7), inutilisés.
- **Les suceurs de l'aspirateur passent de ×1,5 à ×1,25** (2 paliers : 1,56 m de large au lieu de 2,25 m), pour finir l'ère 0 vers 22 m²/s nominaux et ~12 m²/s tenus (GDD §3.4.2 : ~10 m²/s).
- **Réserves ×7,5 à ×13** (300 g, 6 kg, 20 kg, 40 kg) : à ce débit, l'ancienne réserve de la brosse (40 g) se remplissait en 8 s. Une réserve se remplit toujours en 1 à 3 min ; la marche au dépôt reste sous 20 % du temps (15 % mesuré). La densité reste 100 g/m² pour ne pas toucher aux cœurs E0-1, E0-3 et E0-4.
- **Coûts revus** pour que les achats s'étalent sur l'heure : balayette 150 CA, bac 400, balai-brosse 9 000, sac 3 500, tête large 5 000, aspirateur 35 000, cyclone 8 000, filtres Apollo 6 000 + 1 DP, suceurs 12 000 puis 18 000 (palier ×1,5), autolaveuse 160 000 CA + 1 000 PC. Les Points de Certification (le stade, 10⁴ m²) ne bornent plus personne : l'équipe a nettoyé ~27 000 m² en achetant l'autolaveuse.
- **Seuils des critères revus** (`PsSim.cpp`, `RunStudy`) : premier m² entre 1 et 5 min, parking entre 8 et 20 min, autolaveuse des appliqués entre 55 et 65 min, autres équipes de 4 entre 40 et 180 min.

**Écarts avec le GDD à trancher par Adrien** :

- **Gate VS (§8.2) : « premier véhicule en 1 à 3 h ».** Avec 1 h pour une équipe appliquée, les optimiseurs achètent l'autolaveuse vers 46 min. Adrien a choisi le 15 décembre de viser 1 h pour l'équipe normale : le seuil des autres équipes est abaissé à 40 min, et le §8.2 du GDD est à mettre à jour.
- **Jalons du §3.5** : le premier m² tombe vers 1 min 45 au lieu de 5 min (la brosse à 3,5 m/s nettoie 35 fois plus vite qu'au GDD), le parking vers 12 min au lieu de 1 h, le stade vers 38 min au lieu de 3 h. Le tableau du §3.5 est à recalculer avec le simulateur quand l'ère 1 sera chiffrée.
- **Tableau du §3.4.1** : la colonne « vitesse » devient la vitesse de tête jusqu'à laquelle l'outil nettoie en pleine largeur ; elle vaut au moins la marche pour les outils à main.

**Impact sur l'ère 1** (découpage du 6 décembre, Proposition non validée) : voir la section du même nom plus bas.

## Fichiers

| Fichier | Rôle |
|---|---|
| `PanselinosPOC/Data/Balance/ere0.json` | Les chiffres de l'ère 0 (schéma des contrats E0-0) |
| `tools/progsim/src/` | Le simulateur, en C++17 pur, entiers seulement |
| `tools/progsim/src/PsEconomyStub.*` | Bouchon de l'économie (`IEconomyAuthority`, contrat 5), aux règles du cœur de E0-4 |
| `tools/progsim/profils.json` | Les bots, le monde simulé et les scénarios (**Proposition**) |
| `tools/progsim/tests/test_progsim.cpp` | Tests unitaires |
| `tools/progsim/verifier_regles.py` | Règles du GDD vérifiables sur les données seules |
| `PanselinosPOC/Data/Balance/hub_ere0.json` | Hub (E0-17) : coûts du dépôt avancé et du vestiaire, temps de nettoyage visé des emplacements du QG |
| `tools/progsim/verifier_hub.py` | Hub (E0-17) : coûts repris par le QG, temps de nettoyage des emplacements, nœuds des fusées |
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

**Reproductible.** Le simulateur ne calcule qu'en entiers, à pas fixe de 100 ms, avec un générateur à graine (SplitMix64). L'étude complète (9 scénarios × 20 graines) donne la même empreinte en g++ 13 et clang 18, Release et Debug, C++17 et C++20 (`-DPAN_CXX_STANDARD=20`, la norme d'Unreal 5) : `098f2a4b1941aed8` pour les données du hub (lot E0-17, 15 décembre 2026, g++ 13 en C++17 et clang 18 en C++20 vérifiés ; avant : `ead5ccc980d0c2c4` sans fusée, puis `0503717a6bf45cc0`). Vérifié le 5 décembre 2026 avec le cœur de E0-4 (branche `lot/e0-4-economie`) copié dans le dépôt : même empreinte qu'avec le bouchon, et le chargeur de E0-4 (`economie_catalogue`) accepte `ere0.json`. Une partie d'une heure à 4 joueurs prend environ 4 ms ; l'étude entière, environ 2 s.

## Le modèle (Proposition)

Rien de ce modèle n'est dans le GDD ; il est volontairement simple, et la télémétrie de playtest (E0-11) dira où il se trompe.

- Un bot nettoie à la largeur de son outil × la plus petite de deux vitesses : la vitesse de tête (multiplicateurs de la Matrice compris) et son allure en nettoyant (`nettoyage_max_mm_s`), le tout multiplié par son **efficacité** : recouvrement des passages, demi-tours, cailloux.
- La poussière remplit sa réserve. Réserve pleine, l'outil cesse de ramasser (comme le veut E0-3) et le bot marche au dépôt, vend tout, achète selon sa politique, prend le meilleur outil débloqué et retourne au front.
- Le front est le bord d'un disque nettoyé centré sur le dépôt : la marche s'allonge à mesure que l'équipe nettoie (25 m au départ, ~120 m à 27 000 m²).
- L'hôte certifie la surface toutes les 10 s (Points de Certification). Un joueur va scanner Apollo 11, à 300 m du dépôt, et rapporte le premier Dossier Patrimoine.
- Achats immédiats, sans capsule ; seule la poussière brute se vend (réponses par défaut validées).

Profils de bots (`profils.json`) : **appliqué** (suit les objectifs, 70 % d'efficacité, achète le moins cher dès qu'il peut), **flâneur** (60 %, 2 min de pause toutes les 15 min, marche plus lente, scanne tôt), **optimiseur** (85 %, court au dépôt, n'achète que ce qui se rembourse avant l'autolaveuse et épargne pour le meilleur gain par Crédit). Deux profils de contrôle : **économe** (n'achète que les prérequis de l'autolaveuse) et **attentiste** (ne fait rien).

## Choix d'équilibrage (réversibles, faits seul, l'utilisateur étant absent)

Les largeurs de base sont celles du GDD (§3.4.1) ; les vitesses de tête valent la marche depuis le 15 décembre 2026 (voir plus haut). Tout le reste est une **Proposition** du lot.

1. **Poussière 100 g/m², vendue 100 CA/kg, soit 10 CA par m² nettoyé.** Un chiffre rond que le joueur peut convertir de tête (« 1 m² = 10 Crédits »).
2. **Réserves : 300 g, 6 kg, 20 kg, 40 kg** (3, 60, 200 et 400 m² nettoyés ; révision du 15 décembre, avant : 40 g, 500 g, 3 kg, 8 kg). Choisies pour qu'une réserve se remplisse en 1 à 3 min à la marche : un aller-retour au dépôt rythme la boucle courte (GDD §3.2) sans dépasser 20 % du temps passé à marcher (seuil du document de gameplay ; mesuré : 12 à 18 %, 23 % pour l'équipe économe qui n'achète aucune réserve). Les masses sont lourdes sur Terre (40 kg) mais pèsent six fois moins sur la Lune.
3. **La Matrice compte 11 nœuds** : 3 outils, 6 améliorations facultatives, 1 nœud de patrimoine, l'autolaveuse. Les améliorations multiplient la largeur (×1,5 pour le balai, ×1,25 deux fois pour l'aspirateur) ou la réserve (×2, ×1,5 pour les filtres Apollo) ; les deux suceurs forment des paliers dont le coût croît de ×1,5 (GDD §3.5, règle 4). Lecture retenue de cette règle : « gains ×2 à ×10 par technologie » vaut pour les changements d'outil (×12,5 de la brosse à la balayette, ×2,4, puis ×1,67 pour l'aspirateur, qui gagne surtout par sa réserve ; tous à la marche) ; les paliers d'une même technologie gagnent moins. L'aspirateur sous ×2 est un effet direct de la pleine largeur à la marche : seules les largeurs du GDD séparent encore les outils.
4. **L'autolaveuse coûte 160 000 CA et 1 000 Points de Certification**, soit 10⁴ m² nettoyés : la surface du stade. Les Crédits fixent l'heure d'achat (~1 h). Les Points garantissent qu'une équipe ne passe pas à l'ère 1 sans avoir nettoyé un stade ; depuis la révision du 15 décembre, toutes les équipes simulées l'ont déjà fait quand elles ont les Crédits.
5. **Le patrimoine n'est jamais obligatoire.** Le nœud `filtres_apollo` (réserve de l'aspirateur ×1,5, payé avec le Dossier d'Apollo 11) récompense le scan sans bloquer une équipe qui l'ignore. La clé de l'objet scanné par le bouchon (`apollo11_etage_descente`) est provisoire : la vraie vient de `Data/Heritage/` (E0-8).
6. **« Déblocage significatif »** (règle 1) : chaque achat de la Matrice compte (au moins ×1,25 sur un outil). Le plus long creux est la dernière marche vers l'autolaveuse (~20 min, de 39 min à 59 min) ; E0-6 peut la meubler par des objectifs du siège.

## Question 10 m²/s du GDD

Depuis le 15 décembre 2026, 4 aspirateurs sans amélioration font déjà 14 m²/s nominaux à la marche (3,2 m²/s au GDD). Avec les deux suceurs (×1,25), l'équipe finit l'ère 0 à **21,9 m²/s nominaux** et environ **12 m²/s tenus** sur les 10 dernières minutes (efficacité des joueurs, marche au dépôt) : la cible de ~10 m²/s du GDD §3.4.2 est atteinte en débit tenu.

## Écart avec les jalons du §3.5 (à trancher par Adrien)

Le GDD (§3.5) place le premier m² à 5 min, le parking (10³ m²) à 1 h au passage de l'ère 0 à l'ère 1, et le stade (10⁴ m²) à 3 h en ère 1. Depuis le 15 décembre 2026, à 4 joueurs appliqués : **premier m² vers 1 min 45, parking vers 12 min, stade vers 38 min, autolaveuse vers 1 h avec ~27 000 m² nettoyés.** Le tableau était déjà incohérent avec ses propres débits (4 autolaveuses à 3 m²/s nettoient 10⁴ m² en moins d'un quart d'heure).

Ce lot ne change rien au GDD. Il propose de recalculer les jalons du tableau §3.5 avec le simulateur quand l'ère 1 sera chiffrée.

## Impact sur l'ère 1 (Proposition)

Le découpage de l'ère 1 (6 décembre, non validé) part d'une autolaveuse achetée vers 2 h et d'un rythme calé sur cette heure (recharge 2:20, solaire 2:45, rover de transport 3:15, routes 3:30, jetpack 3:45, rover-balayeur 4:15, 2e dépôt 5:00, navette 5:15, nuit annoncée 5:30, moissonneuse 5:45).

1. **Horaires** : l'ère 1 commence une heure plus tôt. Si sa durée ne change pas, tout le rythme recule d'une heure (moissonneuse vers 4 h 45). Le simulateur de l'ère 1 (E1-7) doit partir d'une autolaveuse achetée vers 1 h avec ~27 000 m² nettoyés.
2. **Règle 4 (gains ×2 à ×10 par technologie) : l'autolaveuse du GDD ne la tient plus.** À 1,5 m × 2 m/s, elle fait 3 m²/s, alors qu'un joueur appliqué fait déjà 5,5 m²/s nominaux avec son aspirateur amélioré (1,56 m × 3,5 m/s). Elle serait un recul (×0,55). Le découpage signalait déjà le problème (3 contre ~2,7 m²/s) ; la marche pleine largeur l'aggrave. Proposition : appliquer la même logique aux machines (pleine largeur à leur vitesse de conduite) et relever les vitesses de tête du §3.4.1, par exemple **autolaveuse 1,5 m × 7,5 m/s = 11,25 m²/s** (×2 par joueur), **rover-balayeur 3 m × 8 m/s = 24 m²/s** (×2,1). Quatre rovers-balayeurs feraient ~96 m²/s, soit les ~10² m²/s visés par le GDD §3.4.2 pour l'ère 1. À chiffrer par E1-7.
3. **Stade** : le constat du découpage (stade atteint en ère 0) se renforce ; la cible proposée de 2 à 5 × 10⁵ m² en fin d'ère 1 tient toujours.

## Ce que le lot attend des autres

- **E0-3 (outils, réserve, dépôt)** : lire largeurs, vitesses et réserves dans `ere0.json`, rien en dur. Réserve pleine : l'outil cesse de ramasser (le simulateur le suppose).
- **E0-4 (économie)** : rien de plus. Le bouchon suit ses règles (reste des ventes reporté, certification par l'hôte) et le test `progsim_bouchon_egale_e04` signalera tout écart dès la fusion des deux PR. Son chargeur fait des remarques non bloquantes sur les facteurs ×1,5 (« hors de ×2 à ×10 ») : c'est la lecture de la règle 4 expliquée au choix 3 ci-dessus.
- **E0-6 (objectifs)** : la frise des achats de la partie de référence (rapport, section « Partie de référence ») donne l'heure probable de chaque objectif.
- **E0-8 (patrimoine)** : une clé d'objet pour le premier scan d'Apollo 11 ; le simulateur suppose 1 Dossier par scan et un site à ~300 m du dépôt.
- **E0-11 (CI, télémétrie)** : ajouter `tools/progsim/` au CMake racine et à la CI, et le dossier du lot à `tools/ci/proprietaires.json` (`tools/progsim/`, `PanselinosPOC/Data/Balance/`, `docs/equilibrage/`). Mesurer en playtest les mêmes jalons (premier m², parking, heure de chaque achat, autolaveuse, part du temps à marcher) pour recaler `profils.json` puis `ere0.json`.
- **Fil POC** : rien à intégrer dans Unreal ; aucun fichier réservé n'est touché.

Aucun changement de contrat n'est demandé.

## Limites connues

- La révision du 15 décembre suppose que les joueurs nettoient en marchant, sans laisser de bande sale entre deux passages (l'efficacité de 60 à 85 % couvre recouvrements et demi-tours). Le playtest dira si 3,5 m/s se tient en visant le sol ; sinon, baisser `nettoyage_max_mm_s` des profils ou l'efficacité, et relancer.

- Le front en disque autour du dépôt est l'hypothèse la plus favorable : des joueurs qui nettoient loin du dépôt marchent plus.
- Les efficacités des profils sont des estimations ; ce sont les premiers chiffres à recaler avec la télémétrie.
- Une seule équipe sur un seul dépôt ; pas de nuit, de pente ni de zone interdite (la slice se joue de jour, autour du dépôt).
- La simulation s'arrête à l'achat de l'autolaveuse : l'ère 1 n'est pas chiffrée.
