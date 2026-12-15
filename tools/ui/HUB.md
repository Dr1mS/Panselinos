# Visière du hub (lot E0-20)

Objectif du lot (plan du hub validé le 15 déc., section « Découpage en lots ») :
boussole et repères, mur d'équipement (achat au QG, silhouettes), Tab pour
consulter et marquer, écran de l'Indice. Le lot reprend `UI/` d'E0-7 (voir
`README.md`, dont toutes les décisions restent valables sauf mention ci-dessous).

Décidé par Adrien (plan du hub) : achat au mur du QG, Tab consulte partout ; la
fusée part pleine, payée quand la Terre la reçoit ; % de la Lune avec tous ses
zéros ; pas d'interface copiée sur Moon Sweepers (pas de bandes de chantier, pas
d'hexagones ; ambre + blanc + feuille dorée). Tout le reste est **Proposition**.

## Ce qu'il y a dans le dépôt

| Fichier | Rôle |
|---|---|
| `Public/UI/PanVisorHub.h`, `Private/UI/PanVisorHub.cpp` | Cœur C++ pur : types de la boussole (repères, graduations), du bloc de livraison, réglages du hub, noms des fusées, durées, part de la Lune. |
| `Public/UI/PanVisorModel.h`, `Private/UI/PanVisorModel.cpp` | Le modèle d'E0-7 étendu : boussole, achat au mur, marque, livraison, messages de fusée. Sans entrées du hub (pas de cap, pas de mur), il se comporte exactement comme E0-7. |
| `Public/UI/PanHubScreens.h`, `Private/UI/PanHubScreens.cpp` | Écrans du QG : mur d'équipement (`BuildEquipmentWall`) et écran de l'Indice (`IndexBoard`). |
| `Public/UI/PanHubVisorSources.h` | Adaptateurs du QG (E0-18) : repères de la boussole, emplacement du mur, QG d'attache. |
| `Public/UI/PanHubVisorLaunch.h` | Adaptateur du pas de tir (E0-16, PR 24) : `LaunchFromPad`. Ne compile que si `Launch/PanLaunchPad.h` existe (`__has_include`). |
| `Private/UI/SPanVisor.*`, `Public/UI/PanVisorHUD.h`, `Private/UI/PanVisorHUD.cpp` | Colle Unreal étendue (boussole sur le Canvas, livraison, part de la Lune, bouton « Marquer », touche E au mur). **Non compilée dans le cloud.** |
| `tools/ui/test_hub.cpp` | Tests du hub avec le vrai QG (E0-18), la vraie économie (E0-4), le vrai équilibrage (E0-5), les vrais textes (E0-6, E0-8). `--trames f.json` écrit les trames des maquettes. |
| `tools/ui/visiere_scenario.cpp --hub` | La partie simulée d'E0-7, mais on n'achète qu'au mur du QG. |
| `tools/ui/maquette_hub.py` | Rend les trames du hub en PNG (visière, mur, Indice). |

## Tests

```
cmake -S tools -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAN_LOTS=ui
cmake --build build
ctest --test-dir build -R visiere --output-on-failure
```

- `visiere_hub` : 154 vérifications (162 quand la fusée E0-16 est présente :
  l'adaptateur `LaunchFromPad` est alors vérifié contre le vrai `LaunchPad`).
  Formats, boussole (cap, champ, bords, étiquettes sur 2 lignes), objectif sur la
  boussole, patrimoine sur la boussole, achat au mur avec le vrai QG (consulter et
  marquer à 230 m, puis E + Acheter au mur : **2 actions**), capsule avec compte à
  rebours, le mur qui passe dans le hall, écran du mur, livraison, Indice,
  collaborateur·rice du mois, outils de l'ère 0 inchangés.
- `visiere_scenario_hub` : la partie à 4 robots d'E0-7 où le joueur 1 n'achète
  qu'au mur (le QG est au dépôt). 6 achats, **2 actions au plus par achat**,
  autolaveuse à 1 h 14 min 25 s (1 h 12 min 35 s quand on achète partout :
  l'aller au mur coûte ~2 min sur l'ère).
- `visiere`, `visiere_scenario`, `visiere_textes_a_jour` : ceux d'E0-7, inchangés.

Tous passent en g++ C++17, clang C++20 et clang fast-math, avec et sans la PR 24.

## Ce que montre la visière du hub

- **Boussole** en haut au centre (remplace « 230 m au nord-est » d'E0-7 quand le
  cap est connu) : graduations tous les 15°, lettres tous les 45° (N, NE, E…),
  trait du regard au centre. Repères :
  - QG et dépôts avancés en ambre avec la distance (« QG · 14 m ») ; le QG reste
    collé au bord quand il est derrière soi ;
  - l'objectif du moment (losange bleu, gros) ; quand l'objectif est un achat, c'est
    le QG qui grossit (on achète au mur) ;
  - coéquipiers (couleur de leur casier, nom ; distance au-delà de 150 m) ;
  - capsule en approche avec son compte à rebours (« Capsule · 2:40 ») ;
  - sites patrimoniaux à moins de 3 km (sable) ; station Albédo (direction seule).
  - Réserve pleine : le point de vente le plus proche grossit et pulse, et la
    consigne devient « videz-la dans la trémie du QG ».
- **Équipe** : sous les m², « soit 0,000 000 022 144 % de la Lune » (tous les zéros).
- **Livraison en route** (bas droite, au-dessus des Crédits) : fusée, charge,
  Crédits attendus à l'arrivée, compte à rebours, autres fusées en vol ; près du
  pas de tir (60 m), la fusée en service et sa jauge de chargement ; silo engorgé
  en alerte. Messages : « Fusée partie vers la Terre », « Livraison reçue sur
  Terre : +1 000 CA » (vente du canal du pas de tir), la vente au dépôt garde le
  message d'E0-7.
- **Matrice** : loin du mur, Tab la consulte ; « Acheter » laisse place à
  « Marquer », avec « Achat au mur d'équipement du QG · 230 m ». Au mur, la touche
  d'interaction (E) l'ouvre prête à acheter : E puis Acheter = 2 actions.
- **Marque** : le nœud marqué devient le prochain achat affiché partout (« Achat
  marqué : … ») ; elle s'efface à l'achat.

## Décisions (Proposition sauf mention contraire)

1. Champ de la boussole 180° (la maquette montre N à SE sur les trois quarts de la
   largeur) ; boussole à 44 % de la largeur de l'écran.
2. Étiquettes sur 2 lignes au plus, les plus importantes d'abord (objectif, QG,
   capsule, dépôt, coéquipiers, patrimoine, station) ; une étiquette qui ne trouve
   pas de place est masquée, le repère reste.
3. Portée du mur : 6 m. Avant le hall, le mur est à la **capsule de l'équipe**
   (emplacement `capsule_equipe` d'E0-18) ; dès que le hall est posé, il y
   déménage. Sans QG du tout, pas de mur : on achète partout comme en E0-7.
4. **On n'achète qu'au mur** dès qu'un mur existe (décidé : achat au QG) ; Tab
   consulte et marque partout (décidé).
5. Marque **personnelle, non répliquée** : elle guide la visière de celui qui l'a
   posée ; le mur la met en avant pour lui seul.
6. Ambre pour les lieux à soi (QG, dépôts, pas de tir, livraison), bleu Albédo pour
   l'objectif, couleurs des casiers pour les coéquipiers.
7. Mur d'équipement : outils, machines, fusées, chacun en **silhouette** tant qu'il
   n'est pas à l'équipe, avec son prix ; les améliorations n'apparaissent sous un
   outil qu'une fois l'outil acheté ; la brosse à dents et la première fusée
   sont « Fournies au départ ».
8. Écran de l'Indice : m² de l'équipe, % de la Lune, reste à blanchir, débit,
   contrat en cours, contrats remplis, prochain investissement, fusées livrées,
   **collaborateur·rice du mois** (« mois » de 10 min de jeu, sur les m² du mois ;
   un joueur qui arrive ne compte qu'à partir de son arrivée), slogan du GDD §1.4
   et son astérisque. Les 4 phrases RH (`rh.mois_1..4`) sont à relire par Adrien.
9. Écrans du QG (mur, Indice) : cœur et maquettes livrés ; leur pose dans le QG
   (UMG `UWidgetComponent`, nouvelle dépendance de module) attend l'art d'E0-21 et
   l'intégration PC (vague 3).

## Maquettes

`/mnt/project-files/visiere_hub/` : visière au décollage (fond : vue du pas de
tir des maquettes du hub), Matrice consultée loin du mur avec une marque, Matrice
au mur après l'atterrissage de la capsule, écran du mur, écran de l'Indice.

```
build/ui/test_visor_hub --trames /tmp/trames_hub.json
python3 tools/ui/maquette_hub.py /tmp/trames_hub.json --fond ext.png --fond-decollage launch.png --sortie dossier/
```

Les fonds sont rendus par les sources three.js du hub
(`/mnt/project-files/hub/maquette_src`, `shoot.cjs`) avec l'interface HTML masquée
(`#ui{display:none}`).
