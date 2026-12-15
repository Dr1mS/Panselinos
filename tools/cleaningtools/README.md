# Lot E0-3 : outils, réserve et dépôt

**Ce que fait le lot.** Les 4 outils de l'ère 0 (brosse à dents, balayette, balai-brosse industriel, aspirateur dorsal, GDD §3.4.1) se pilotent avec les mêmes touches ; le geste est découpé en passages (`CleanStroke`) envoyés à l'autorité de propreté (E0-1) ; la poussière ramassée remplit la réserve du joueur ; le dépôt vide la réserve, conditionne la poussière et la vend à la Vérité (E0-4) en Crédits Albédo (GDD §3.2). Le pylône lumineux du dépôt reste visible au-delà de l'horizon (document de gameplay v0.2).

**Branche.** `claude/project-thread-2fdd6o` (branche imposée au fil cloud du lot E0-3, à la place de `lot/e0-3-outils`), partie de `claude/project-thread-krksq5` (contrats E0-0, PR #1), vers `main` par PR. Le fil POC intègre.

## Fichiers

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public/` et `.../Private/`.

| Fichier | Contenu | Unreal ? |
|---|---|---|
| `Public/CleaningTools/PanToolBalance.h` | Lecture de `Data/Balance/ere0.json` (outils, densité, prix) | non |
| `Public/CleaningTools/PanToolCatalog.h` | Spécification effective = base × multiplicateurs de la Matrice ; outils débloqués | non |
| `Public/CleaningTools/PanToolHead.h` | Tête d'outil : va-et-vient, découpage en passages, plafond de vitesse | non |
| `Public/CleaningTools/PanReserve.h` | Réserve d'un joueur, événement « pleine » une fois par remplissage | non |
| `Public/CleaningTools/PanPlayerTools.h` | `PlayerTools` (machine du joueur) et `ToolHost` (hôte) | non |
| `Public/CleaningTools/PanInputScheme.h` | Schéma de commandes de l'ère 0, testé (8 touches) | non |
| `Public/Depot/PanDepot.h` | Dépôt : vidage, conditionnement en lots, vente, idempotence | non |
| `Public/Depot/PanPylon.h` | Horizon, hauteur visible, largeur du faisceau | non |
| `Private/CleaningTools/PanToolJson.*` | Lecteur JSON minimal, entiers exacts | non |
| `CleaningTools/PanCleaningToolComponent.h` et `.cpp` | Composant d'outil sur le personnage | **oui** |
| `Depot/PanDepotActor.h` et `.cpp` | Acteur dépôt et son pylône | **oui** |
| `tools/cleaningtools/` | Test CMake, script MSVC, script d'assets, ce README, INTEGRATION.md | - |

Le cœur n'inclut aucun en-tête Unreal. La colle Unreal (4 fichiers) n'est compilée que sur le PC, à l'intégration ; elle a seulement passé une vérification de syntaxe sur des en-têtes factices dans le cloud.

## Comment tester

```
cmake -S tools/cleaningtools -B build/cleaningtools -DCMAKE_BUILD_TYPE=Release
cmake --build build/cleaningtools
ctest --test-dir build/cleaningtools --output-on-failure
```

Sous Windows : `powershell -ExecutionPolicy Bypass -File tools/cleaningtools/check_msvc.ps1` (MSVC en `/fp:precise` puis `/fp:fast /arch:AVX2`).

Résultat attendu (164 vérifications, g++ 13 et clang 18, en C++17 et en C++20 (`-DPAN_CXX_STANDARD=20`, la norme d'Unreal 5), Release et Debug, clang aussi en `-DPAN_FAST_FP=ON`, g++ avec ASan et UBSan) :

```
  brosse_a_dents     débit 0.0020 m²/s (GDD 0.0020), 100.00 % du GDD, 600 passages, 1 ré-ancrages
  balayette          débit 0.0500 m²/s (GDD 0.0500), 100.00 % du GDD, 600 passages, 1 ré-ancrages
  balai_brosse       débit 0.3000 m²/s (GDD 0.3000), 100.00 % du GDD, 600 passages, 1 ré-ancrages
  aspirateur_dorsal  débit 0.8000 m²/s (GDD 0.8000), 100.00 % du GDD, 600 passages, 1 ré-ancrages
  balayette, pas à 70 % de l'idéal : 91.7 % du GDD, 2 ré-ancrages
  balayette, pas à 130 % de l'idéal : 100.0 % du GDD, 3 ré-ancrages
empreinte outils 2c9bcd048cfa9ea2
164 vérifications, 0 échecs
OK
```

Le débit est mesuré par un faux masque à 5 mm (faux E0-1), pas déduit des passages : c'est l'aire fraîche réellement couverte.

## Critères du découpage

| Critère | Où c'est vérifié | Résultat |
|---|---|---|
| Sur 60 s de geste simulé, chaque outil atteint le débit du GDD à ±5 % | `TestThroughput` | 100,00 % pour les 4 outils, aussi en mode précision et en trames de 33 ms ; 91,7 % si le joueur avance trop lentement |
| Changer d'outil n'ajoute aucune touche ; l'ère 0 tient en 8 touches | `TestToolsAndInputs`, `static_assert` de `PanInputScheme.h` | 8 touches ; un outil acheté s'équipe tout seul, l'ancien se reprend dans la visière |
| Réserve pleine : l'outil cesse de ramasser, l'événement part une seule fois | `TestReserveFull` | 0 passage réserve pleine ; 3 remplissages, 3 événements |
| Une interaction au dépôt vide toute la réserve et crédite exactement prix × quantité | `TestDepot`, `TestReserveFull` | réserve à 0 ; chaque vente = prix × quantité exact, même avec une économie qui arrondit vers le bas |
| Un appui produit un effet au sol en moins de 0,2 s (document de gameplay) | `TestThroughput` | premier passage à 100 ms (hors réseau et rendu) |
| Même résultat partout | `DeterminismHash` | même empreinte sous g++, clang et clang `-ffast-math` ; MSVC à vérifier sur le PC |

## Choix faits par le lot (tous **Proposition**, réversibles)

Le GDD fixe les outils, leurs débits, la boucle micro et courte et les trois monnaies. Ce qui suit n'y est pas.

1. **Le débit vient d'un va-et-vient de la tête, pas de la marche** (repris du découpage). Motif de tondeuse : rangs perpendiculaires au regard, en aller-retour, décalés d'une largeur d'outil, fixés au sol. Demi-tour instantané en bout de rang, donc débit tenu = largeur × vitesse exactement. Le motif repart du point visé quand le rang suivant sort de la portée, quand le joueur tourne de plus de 30° ou vise ailleurs : un joueur immobile finit par repasser sur du propre (le test le montre), il faut avancer.
2. **Réglages de la tête** (`DefaultHeadParams`) : longueur de rang 30 cm, 1 m, 1,8 m et 2,4 m ; portée de 0,3 à 0,9 m pour la brosse (à genoux), jusqu'à 3 m pour l'aspirateur ; passages de 100 ms au plus. Ce sont des réglages de ressenti, pas d'équilibrage : ils ne changent pas le débit, et ne sont donc pas dans `Data/Balance/`.
3. **Mode précision** (action secondaire) : rangs 3 à 4 fois plus courts, même débit, pour travailler au bord d'une zone interdite.
4. **Une seule réserve par joueur**, de la capacité de l'outil en main. Passer à un outil plus petit garde le contenu (la réserve peut être pleine d'emblée).
5. **Un outil acheté s'équipe tout seul** ; la visière (E0-7) permet de reprendre un ancien outil (`Equip`). Aucune touche de changement d'outil.
6. **8 touches en ère 0** : Z Q S D, Espace, clic gauche, E, Tab. L'action secondaire (clic droit) n'est liée qu'à partir de l'ère 1, sinon on compte 9 touches (voir « Questions »).
7. **Conditionnement en lots au dépôt** (GDD §3.2 : « dépôt → conditionnement → vente ») : la poussière part par lots dont le prix tombe juste (1000 / pgcd(prix, 1000) g : 100 g à 10 Crédits/kg). Le reste attend au dépôt et part avec le dépôt suivant. Chaque vente rapporte donc exactement prix × quantité, quel que soit l'arrondi de E0-4, et rien n'est perdu.
8. **« Vider au dépôt » voyage sur le canal « transactions »** du joueur, et la vente porte le même `CommandId`. Un dépôt sous un lot ne produit pas de vente : E0-4 voit alors un trou dans la séquence.
9. **Dépôt** : portée d'interaction 4 m ; socle de 3 × 3 × 1,2 m ; faisceau ambré de 100 m de haut, visible jusqu'à ~20 km, dont la largeur suit la distance pour garder 3 pixels à l'écran. Le faisceau est un tube ouvert construit par le lot (sans couvercle, correctif du 6 décembre 2026, voir INTEGRATION.md), et le dépôt se repose seul sur le sol chargé.
10. **Lecteur JSON maison** (200 lignes, entiers exacts) plutôt que `FJsonObject`, pour que le cœur se charge et se teste hors moteur, et que le simulateur E0-5 l'utilise tel quel.

## Ce que le lot attend des autres

- **E0-1** (propreté) : accepter les passages produits ici (vitesse ≤ vitesse de l'outil, largeur = largeur effective) ; **reporter le reste de poussière d'un passage à l'autre**. Un passage de brosse dure 100 ms et couvre 2 cm², soit 0,01 g à 50 g/m² : avec `DustG` entier par passage et un arrondi vers le bas sans report, la brosse ne remplirait jamais la réserve. Le faux E0-1 du test garde le reste par joueur.
- **E0-4** (économie) : `IsToolUnlocked`, `GetToolModifiers` (lus par `ToolCatalog::Sync`), et des ventes `TxKind::Sale` dont la quantité est toujours un multiple du lot ; accepter des trous dans la séquence du canal « transactions ».
- **E0-5** (simulateur) : peut réutiliser `PlayerTools`/`ToolHost`/`Depot` tels quels, ou `ToolSpec::ThroughputMm2PerS` pour un modèle rapide ; `FromGddReference()` donne les valeurs du GDD.
- **E0-10** (coop) : transporter `CleanStroke` vers l'hôte et `CleanResult` vers le joueur ; transporter la commande de dépôt (`CommandId` + dépôt) et renvoyer la réserve de l'hôte au joueur (`ReceiveReserveFromHost`) ; tenir le **compteur du canal « transactions »** partagé avec les achats de E0-4 (`NextTxSeq`).
- **E0-7** (visière) : `PlayerTools::View()` (`PlayerToolView`) et `Equip` pour le choix d'outil.
- **E0-12 / fil POC** : voir [INTEGRATION.md](INTEGRATION.md).

## Questions remontées au coordinateur

1. **8 ou 9 touches** : avec les 4 commandes du document de gameplay, le déplacement et le saut, le clavier-souris compte 9 touches. Par défaut ici : l'action secondaire n'arrive qu'en ère 1 (8 touches en ère 0). Autre option : compter 9 et lier le mode précision dès l'ère 0 (une ligne de `PanInputScheme.h` et de `DefaultInput.ini`).
2. **Poussière fractionnaire** (ci-dessus, E0-1) : report du reste par E0-1, ou passage de `DustG` en milligrammes dans une v2 des contrats.
3. **Compteur du canal « transactions »** partagé entre dépôt (E0-3) et achats (E0-4) : le contrat dit « une séquence par canal » sans dire qui la tient côté joueur.

## Passages répétés (fil « Rendre le nettoyage satisfaisant », 6 décembre 2026)

`ToolHeadParams::PassesPerRow` : la tête refait le même rang dans l'autre sens tant qu'il reste des passages et que le joueur vise au même endroit (sinon comportement d'origine). `ToolBalance` lit `layer_quarters_per_pass` (1..4, facultatif) et en déduit `PassesPerRow` = 4 / quarts. Décidé par Adrien : garder le débit du GDD. La tête va `PassesPerRow` fois plus vite que `HeadSpeedMmPerS` et `ToolHost::LimitsFor` relève d'autant le plafond ; `head_speed_mm_s` reste la vitesse du GDD (débit = largeur × vitesse). Détails : `tools/cleanfeel/README.md`.

## Tête qui suit le curseur (`HeadMode::FollowAim`, 6 décembre 2026)

Demande d'Adrien après l'essai du creusé : la zone nettoyée doit être sous le curseur, pas en rangs automatiques, et marcher en marchant. `ToolHeadParams::Mode = HeadMode::FollowAim` (réglé par `PlayerTools::Mode`) : la tête est collée à `ToolHeadInput::Aim` (second retour : « quand je clique ça ancre », il veut balayer la caméra librement, plus vite mais moins précisément). Au-delà de `HeadSpeedMmPerS × PassesPerRow`, le trait s'amincit (largeur × vitesse constante, `MinWidthMm` 2 mm, puis passage raccourci) ; E0-1 juge le débit (largeur × vitesse) et plus la vitesse seule. Passages de `MaxStrokeMs` au plus, coupés quand le geste tourne de plus de `BendDeg` (12°) ; rien à l'arrêt ; levée au-delà de `FollowReachMm` (3,5 m des pieds) ou sur un saut de plus de `JumpLiftMm` (1,5 m). Le défaut reste `Pattern` : empreintes inchangées. Tests : `tools/cleanfeel/test_cleanfeel.cpp` (`TestFollow`), détails dans `tools/cleanfeel/README.md`.

**15 décembre 2026 : pleine largeur à toute vitesse** (`ToolHeadParams::Fast = FollowFast::FullWidth`, défaut ; décision d'Adrien). Le trait ne s'amincit plus : la tête traîne derrière le curseur à `HeadSpeedMmPerS × PassesPerRow`, toujours à pleine largeur, et elle est tirée sans frotter au-delà de `LeashMm` (1 m). Chaque passage recule en plus de (largeur / 2) × |sin θ| au départ pour couvrir le coin extérieur des virages. `ToolHost::LimitsFor` et le contrôle de l'hôte ne changent pas. `FollowFast::Thin` garde le comportement du 6 décembre. Tests : `TestFollowFullWidth`.

Pour le rendu (6 décembre au soir, « pas instantané ») : `ToolHead::PendingStroke` / `PlayerTools::PendingStroke` donnent le passage en cours, pas encore envoyé (`Id.Seq = 0`), que le creusé dessine à chaque trame ; `IsWorking()` dit si la tête frotte ; sans clic, `HeadPosition()` survole le curseur (outil en 3D). Rien de cela ne change les passages envoyés : empreintes inchangées.
