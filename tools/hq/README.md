# Lot E0-18 : QG évolutif

**Ce que fait le lot.** Le QG pousse là où l'équipe a atterri et grandit à chaque achat : les capsules de la station Albédo apportent les outils, leurs coques vides deviennent les modules du QG, et rien ne se pose ailleurs que sur du sol que les joueurs ont nettoyé. Les joueurs plantent aussi des balises de dépôt avancé sur le front, et chacun a son casier dans son QG d'attache.

**Sources.** Plan « Hub de l'ère 0 : le QG du Groupe Albédo » (Claude Doc, validé par Adrien le 15 décembre 2026, section « Découpage en lots » : *4 états du QG, capsules de la station et aire, coques devenues modules, balise de dépôt avancé sur sol propre, QG d'attache et casiers*) ; GDD v0.10 §1.4 (Indice affiché au QG), §3.4.4 (pas de téléporteur), §3.6 (aucun plafond arbitraire), §3.8 (en ère 0, les achats de la Matrice descendent en capsule). Tout ce que ni le plan ni le GDD ne fixent est une **Proposition**, réglable dans `PanselinosPOC/Data/Hq/qg_ere0.json`.

**Le critère d'Adrien : rendre ce monde vivant par notre passage.** Ce que le lot laisse sur la Lune vient entièrement des joueurs :

| Ce qui reste | Qui l'a fait | Où on le voit |
|---|---|---|
| Un QG qui passe de la capsule de l'équipe au QG complet | les achats de l'équipe | de loin, puis de près (4 états) |
| Des modules faits des coques des capsules | les achats, et le nettoyage de leur emplacement | plaque au nom de l'acheteur sur chaque module |
| Des capsules qui descendent du ciel | chaque outil acheté | 3 km de chute visible au-dessus du QG |
| Des dépôts avancés sur le front | un joueur qui plante une balise sur du propre | pylônes ambrés de loin, « fondé par » sur la balise |
| Des casiers à nos noms | chaque joueur qui rejoint l'équipe | dans le QG, dès l'état Base |
| Les lumières du QG la nuit | l'équipe, dès l'état Base | de loin, la nuit lunaire |

## Fichiers

| Fichier | Rôle |
|---|---|
| `Public/Hq/PanHq.h`, `Private/Hq/PanHq.cpp` | L'autorité du QG (hôte) : états, capsules, modules, dépôts avancés, casiers, instantané répliqué |
| `Public/Hq/PanHqData.h`, `Private/Hq/PanHqData.cpp` | Lecture et vérification des données (rayon de 40 m, chevauchements, références) |
| `Public/Hq/PanHqProbe.h`, `Private/Hq/PanHqProbe.cpp` | Part propre d'une empreinte, mesurée sur le masque fin d'E0-1 |
| `Private/Hq/PanHqJson.*` | Lecteur JSON du lot (copie de celui d'E0-3, entiers exacts) |
| `PanselinosPOC/Data/Hq/qg_ere0.json` | Plan du QG, modules, aires, capsules, réglages |
| `tools/hq/test_hq.cpp` | Test autonome : 136 vérifications et deux empreintes |
| `tools/hq/INTEGRATION.md` | Étapes sur le PC, demandes aux autres lots |

Pas de colle Unreal dans ce lot : elle se fait sur le PC (vague 3 du plan), voir `INTEGRATION.md`.

## Les règles

**Quatre états** (plan du hub). L'état du QG est celui du module construit le plus avancé :

| État | Module qui le donne | Capsule de |
|---|---|---|
| 1. Atterrissage | capsule de l'équipe, trémie, pylône, pas de tir (posés au départ) | — |
| 2. Préfabriqué | hall (mur d'équipement, écran de l'Indice) | balayette |
| 3. Base | salle du globe (globe, casiers visibles, aires 2 et 3, lumières la nuit) | balai-brosse |
| 3. Base | atelier (Proposition : la coque de l'aspirateur) | aspirateur dorsal |
| 4. QG | garage (hologramme du PDG, ouverture sur l'ère 1) | autolaveuse |

Le test vérifie que chaque nœud de `Data/Balance/ere0.json` qui débloque un outil ou une machine a sa capsule.

**Capsules** (GDD §3.8 ; détails **Proposition**). L'achat d'un outil ou d'une machine fait partir une capsule de la station : 20 s de descente depuis 3 km, décélération constante, vitesse nulle au contact. Elle se pose sur la première aire libre du QG d'attache de l'acheteur. Les améliorations (poils, bac, sac…) n'ont pas de capsule : elles restent immédiates. L'outil n'est utilisable qu'au contact (`outil_a_l_atterrissage`, réglable : à `false`, il l'est dès l'achat et la capsule n'est qu'un spectacle). Si toutes les aires sont prises, la capsule attend à la station et part dès qu'une aire se libère.

**On ne bâtit que sur du propre** (plan du hub). Dès l'achat, l'emplacement du futur module apparaît en contour fantôme. Au contact, la coque attend sur l'aire jusqu'à ce que l'emplacement soit propre à 75 % (**Proposition**) ; P.É.N.É.L.O.P.E. le demande une fois (`emplacement_a_nettoyer`). L'hôte mesure toutes les secondes sur le masque fin d'E0-1 (un point est propre à partir du texel 192 ; un point sans tuile chargée compte comme sale). La coque devient alors le module, et l'aire se libère.

**Dépôts avancés** (plan : défaut retenu, dès le milieu de l'ère 0, pour vendre seulement ; chiffres **Proposition**). Un joueur plante une balise si l'équipe a atteint l'état Base, à 200 m au moins de tout QG et de tout dépôt, sur un disque de 5 m propre à 75 %, et si l'équipe paie 500 CA. Une capsule y descend avec pylône, trémie et petit pas de tir ; le dépôt ouvre au contact. Aucun plafond sur le nombre de dépôts (GDD §3.6) : seul le coût les limite. La commande voyage sur le canal « transactions » : rejouée, elle renvoie le même résultat sans second débit.

**QG d'attache et casiers** (annotation d'Adrien du 15 décembre). 16 casiers par QG, 16 de plus par vestiaire (2 000 CA, **Proposition** ; 3 emplacements de vestiaire au QG de l'ère 0). Un joueur qui arrive garde son casier, sinon prend le plus petit numéro libre du premier QG qui a de la place, sinon attend (« Votre agence est complète. ») et prend le premier casier qui se libère ou s'ajoute. Changer d'agence libère l'ancien casier ; une agence pleine propose la plus proche qui a de la place.

**Plan du QG** (repère local, origine au dépôt du QG, nord en haut, **Proposition** ; tout tient dans 40 m) :

```
                 pas de tir (0, +15)        aire 2 (+15, +16)
  vestiaire 3                                     aire 3 (+23, +9)
  (-26, +5)    capsule équipe (-8, +6)    aire 1 (+8, +7)
                         trémie (0, 0)  pylône (+3, 0)
  vestiaire 1  hall (-15, -5)                       garage (+24, -4)
  (-27, -6)
  vestiaire 2  salle du globe (-15, -17)  atelier (+12, -12)
  (-27, -17)
```

## Points ouverts

1. **Rythme.** Recalé par E0-17 (15 déc.) : chaque emplacement se nettoie en 35 à 62 s avec l'outil qui le débloque, à 70 % d'efficacité (atelier porté à 6 m de rayon). Vérifié par `tools/progsim/verifier_hub.py`.
2. **Coûts.** Repris par E0-17 dans `Data/Balance/hub_ere0.json` : dépôt avancé 2 000 CA, vestiaire 1 500 CA (**Proposition**) ; `verifier_hub.py` vérifie que `Data/Hq/qg_ere0.json` les recopie.
3. **Contrats.** Les achats de bâtiments sont répétables : il faut une nature de transaction « construction » au contrat 5, et les 11 événements du QG au contrat 6 (noms dans `PanHq.h`). Demandes détaillées dans `INTEGRATION.md`.
4. **Plusieurs QG.** Le cœur sait déjà en tenir plusieurs (choix d'agence, capsule au QG de l'acheteur). Promouvoir un dépôt en second QG est une affaire d'ère 1.

## Répliques proposées pour P.É.N.É.L.O.P.E. (E0-6)

- `emplacement_a_nettoyer` : « Votre nouveau hall est arrivé. Le Groupe Albédo ne bâtit pas sur de la poussière : veuillez nettoyer l'emplacement indiqué. »
- `qg_etape` (Base) : « Félicitations : votre préfabriqué est désormais une Base. La direction y voit un engagement à long terme de votre part. »
- `depot_avance_ouvert` : « Nouveau point de collecte ouvert. Il porte votre nom, et donc votre responsabilité. »
- `agence_complete` : « Votre agence est complète. Une affectation vous attend à l'agence la plus proche. »
- `capsule_descend` : « Livraison en approche. Merci de ne pas vous tenir sous votre outil. »

## Tests

```
cmake -S tools/hq -B build/hq -DCMAKE_BUILD_TYPE=Release
cmake --build build/hq
ctest --test-dir build/hq --output-on-failure
```

Mesuré le 15 décembre 2026 dans le cloud : 136 vérifications, 0 échec, sous g++ 13 et clang 18, en C++17 et C++20, et en `-ffast-math` (clang : référence vérifiée ; g++ : références non vérifiées, les pragmas n'y ont pas d'effet, mais les valeurs sont les mêmes). Empreintes : `EMPREINTE etat=d5a3c6b300039807`, `EMPREINTE evenements=6e15e176fb7f5b38` (`tools/hq/empreintes_reference.json`). MSVC : `tools/hq/check_msvc.ps1`, à lancer sur le PC.
