# Visière (lot E0-7)

Objectif du lot (découpage de la slice de l'ère 0) : objectif, compteurs, réserve
et achats lisibles en 5 s sur une visière diégétique légère (GDD §6).

**Hub (lot E0-20)** : boussole, achat au mur du QG, marque, livraison, écrans du
mur et de l'Indice sont décrits dans [`HUB.md`](HUB.md). Le lot E0-20 reprend
`UI/` et `tools/ui/` ; sans entrées du hub, la visière se comporte comme ci-dessous.

Tout ce qui n'est pas écrit dans le GDD est marqué **Proposition** : ce sont des
choix réversibles pris seul pendant l'absence d'Adrien, à valider au point groupé.

## Ce qu'il y a dans le dépôt

| Fichier | Rôle |
|---|---|
| `Public/UI/PanVisorText.h`, `Private/UI/PanVisorText.cpp` | Textes en clés : table de la visière, nombres à la française, substitution `{0}`. Aucun texte en dur. |
| `Public/UI/PanVisorModel.h`, `Private/UI/PanVisorModel.cpp` | Cœur C++ pur (aucun en-tête Unreal) : lit les vues des autres lots, écoute le bus d'événements, produit une trame (`VisorFrame`) et des commandes (`TxRequest`). |
| `Public/UI/PanVisorNarrative.h` | Lecture de l'objectif courant du directeur de P.É.N.É.L.O.P.E. (E0-6). |
| `Private/UI/PanVisorTexts.inl` | Table de chaînes intégrée, **générée** depuis `tools/ui/textes_fr.csv`. |
| `Private/UI/SPanVisor.h/.cpp` | Widget Slate de la visière (C++, aucun `.uasset`). **Non compilé dans le cloud.** |
| `Public/UI/PanVisorHUD.h`, `Private/UI/PanVisorHUD.cpp` | `APanVisorHUD`, dérivé du HUD du POC : rassemble les vues, rend la trame, renvoie les clics. **Non compilé dans le cloud.** |
| `tools/ui/textes_fr.csv` | Table de chaînes de la visière (format des tables de chaînes Unreal, `Key,SourceString`). |
| `tools/ui/make_ui_texts.py` | CSV → `PanVisorTexts.inl` ; `--check` vérifie qu'il est à jour (test CTest). |
| `tools/ui/test_visor.cpp` | Tests du cœur avec la vraie économie (E0-4), le vrai équilibrage (E0-5), le vrai catalogue patrimonial (E0-8). |
| `tools/ui/visiere_scenario.cpp` | Partie simulée à 4 joueurs de la brosse à l'autolaveuse, achats faits par la visière. `--trames f.json` écrit des trames pour les maquettes. |
| `tools/ui/maquette.py` | Rend ces trames en PNG 1080p et 1440p (maquettes, pas le rendu du jeu). |

Après une modification de `textes_fr.csv` : `python3 tools/ui/make_ui_texts.py`.

## Tests

```
cmake -S tools -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -R visiere --output-on-failure
```

- `visiere` : 477 vérifications (textes, formats, débit glissant, prochain achat,
  Matrice, patrimoine, messages, cellules, toutes les clés résolues). Mise à jour
  du cœur Matrice ouverte : ~0,03 ms en Release (budget du test 0,25 ms, moitié
  des 0,5 ms de l'interface).
- `visiere_scenario` : 4 robots (rendement 80 %, aller-retour au dépôt de 90 s,
  départs décalés) jouent la slice ; le joueur 1 achète par la visière. Chaque
  seconde : aucune clé manquante, objectif visible, 3 messages au plus, un
  repère. Résultat : 12 achats, **2 actions au plus par achat** (critère : 3),
  autolaveuse à 2 h 50 (robots moins efficaces que les bots de E0-5, qui donnent
  ~2 h 02 ; ce scénario vérifie l'interface, pas l'équilibrage).
- `visiere_textes_a_jour` : la table intégrée correspond au CSV.

Les trois passent en g++ C++17, clang C++20 et clang fast-math.

## Ce que montre la visière

Maquettes : `/mnt/project-files/visiere/` (rendues par `maquette.py` depuis les trames du scénario).

- **Haut gauche, que faire maintenant** : l'objectif de P.É.N.É.L.O.P.E. (E0-6),
  sa progression (barre seulement si l'objectif a plusieurs étapes) et son repère
  (« 230 m au nord-est »), ou l'invitation à ouvrir la Matrice. Le repère est aussi
  dessiné dans le monde (losange et distance, flèche au bord de l'écran s'il est
  hors champ).
- **Haut droite, l'équipe d'abord** : débit de l'équipe en m²/s en grand, puis le
  sien (document de gameplay : compteur d'équipe avant le personnel), surface
  cumulée, cellule.
- **Bas gauche** : outil, réserve et sa consigne (vider au dépôt quand elle est pleine).
- **Bas droite** : Crédits Albédo, autres monnaies si non nulles, prochain achat et
  ce qui manque.
- **Bas centre** : sous-titre de P.É.N.É.L.O.P.E., puis **une seule** aide de touche.
- **Droite** : 3 messages courts au plus, fiche de codex après un scan.
- **Haut centre** : bandeau patrimonial, bandeau de fin d'ère.
- **Centre, touche de la visière (Tab)** : écran de la Matrice, avec le prochain
  achat en surbrillance et déjà sélectionné, ce qui manque pour chaque nœud, et le
  choix d'outil (aucun outil n'a sa propre touche, décision E0-3).

## Décisions (Proposition sauf mention contraire)

1. **Surfaces en m², jamais en % de cellule** (consigne du découpage : l'octet de
   propreté d'une cellule de ~1,5 km² ne bouge pas de toute la slice). La cellule
   s'affiche « 48,2 m² nettoyés sur 1,52 km² ». La cellule voisine la plus sale
   n'apparaît que si elle diffère de 5 points de propreté (50 ‰) : jamais en ère 0,
   utile dès l'ère 2.
2. **Nombres** : entiers jusqu'à l'affichage ; aires tronquées (on n'affiche
   jamais plus que ce qui est fait), débits arrondis, 3/2/1/0 décimales selon la
   grandeur ; km² au-delà d'un million de m² ; espace insécable comme séparateur
   des milliers (à partir de 4 chiffres, « 1 240 CA ») et virgule décimale.
3. **Débits** : fenêtre glissante de 10 s, équipe et joueur.
4. **Prochain achat** : si l'objectif courant fait acheter un outil ou une machine,
   le nœud qui le débloque (ou son premier prérequis disponible) ; sinon le nœud
   disponible le plus proche d'être payé, puis le moins cher. Le même nœud est mis
   en avant en bas à droite et dans la Matrice.
5. **Achat en 2 actions** : Tab (la Matrice s'ouvre sur le prochain achat déjà
   sélectionné), puis « Acheter ». Un autre nœud : 3 actions (Tab, clic sur la
   ligne, Acheter). Le bouton reste grisé tant que l'achat n'est pas payable ; un
   achat en attente bloque le bouton 4 s au plus, jusqu'à la réponse de l'hôte.
6. **Peu de touches** (leçon MoonScape) : la visière n'ajoute aucune touche au
   schéma d'E0-3 (Tab = visière, E = interagir, clic gauche = nettoyer). Une seule
   aide de touche à la fois, par priorité : Matrice ouverte (« Tab : fermer »),
   dépôt à portée avec une réserve non vide, rien encore nettoyé, achat payable.
7. **Messages** : 3 à l'écran au plus, 4 s chacun ; les ventes rapprochées
   (2,5 s) sont fusionnées en un seul message.
8. **Patrimoine** : reprend l'information du HUD provisoire du POC (« outils coupés
   à moins de 75 m du module ») avec le rayon et le nom du site tirés des données
   d'E0-8. Bandeau sobre couleur sable (« musée en plein air ») : dans la zone, au
   refus d'un passage pour zone patrimoniale (2,5 s), et à moins de 25 m du bord
   (« Zone patrimoniale à 18 m · Base Tranquillité (Apollo 11) : les outils s'y coupent »).
9. **Codex** : fiche de l'objet scanné affichée 15 s (textes d'E0-8).
10. **Fin de la slice** : bandeau 20 s quand l'autolaveuse est débloquée.
11. **Table de chaînes intégrée au module** : `tools/ui/textes_fr.csv` est la
    source, exportée dans `PanVisorTexts.inl`, parce que `Data/UI/` n'appartient
    pas au lot. Les textes des autres lots viennent de leurs tables : celle de
    P.É.N.É.L.O.P.E. (`PanNarrative`, enregistrée par E0-6) et `Data/Heritage/textes_fr.json`.
    Une clé absente s'affiche `[clé]` et fait échouer les tests.
12. **HUD de mesure** du POC conservé derrière **F4** (touche libre du POC).
13. **Visière interrogée au Tick** (Tab, et Y à la manette) tant qu'E0-12 n'a pas
    lié `IA_Pan_Visiere` ; `bPollKeys = false` ensuite.
14. **Mise à jour à 10 Hz** : la trame et les FText sont recalculés 10 fois par
    seconde, pas à chaque image ; Slate ne fait que relire des champs.
15. **Lisibilité 1080p / 1440p** : tailles de police fixées pour 1080p (12, 14,
    18, 26) ; l'échelle DPI de l'interface d'Unreal les agrandit en 1440p. Panneaux
    sombres translucides, texte clair avec ombre, sur le sol gris comme sur le ciel noir.
16. **Matrice ouverte** : mode « jeu et interface » (on peut encore marcher, la
    souris clique dans la Matrice). Le clic gauche hors de la Matrice nettoie
    toujours : à trancher par le fil POC (voir INTEGRATION.md).

## Ce qui ne dépend pas de ce lot

- Fonctionne dès aujourd'hui sur le POC (compteurs provisoires du contrôleur et
  d'`APanCleaningNet`), et s'enrichit à mesure qu'E0-12 branche l'économie, la
  propreté et le bus. Voir `INTEGRATION.md`.
- Mesures en jeu (`stat slate` sous 0,5 ms, captures 1080p et 1440p) et test
  « un nouveau testeur dit quoi faire en moins de 5 s » : à faire au playtest (E0-11).
