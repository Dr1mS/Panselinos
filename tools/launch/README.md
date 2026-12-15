# Lot E0-16 : fusée et silo du hub de l'ère 0

On vend en remplissant une fusée qui part vers la Terre quand elle est pleine, et l'équipe est payée quand la Terre reçoit la livraison (décidé par Adrien le 15 décembre 2026). Vider au dépôt ne vend plus : la poussière attend dans un silo que le pas de tir remplit à vue.

Sources : plan du hub (https://claude.ai/artifact/Wq9ynB3QRbu3MuLasFQqTB, sections « La fusée vers la Terre » et « Découpage en lots »), GDD v0.10 §3.2 (boucle courte), §3.5 règle 5 (attendre n'est jamais la meilleure stratégie), §3.6 (expéditions limitées par les lanceurs), §4.1 (l'hôte tient les objets, la Vérité l'économie). Tout ce que ni le plan ni le GDD ne fixent est marqué **Proposition**.

## Ce que fait le lot

| Fichier | Rôle |
|---|---|
| `Public/Launch/PanLaunchPad.h` | Pas de tir : préparation, remplissage depuis le silo, compte à rebours, décollage, vol, livraison payée |
| `Public/Launch/PanLaunchBalance.h` | Réglages des fusées et du pas de tir, lecture de `Data/Launch/ere0.json` |
| `PanselinosPOC/Data/Launch/ere0.json` | Chiffres proposés (Colis, Navette-cargo, Cargo, Gros-porteur ; durées) |
| `tools/launch/dimensionner.py` | Recalcule les charges depuis `Data/Balance/ere0.json` (règle des 2 minutes) |
| `tools/launch/test_launch.cpp` | 82 vérifications hors moteur, empreinte `launch` |

Hors des dossiers du lot, en commits séparés, les « petites évolutions » demandées par le plan :

- **Contrats v1.1 (E0-0)** : 4 événements (`fusee_pleine`, `fusee_decolle`, `fusee_livree`, `silo_engorge`), 3 machines de fusée et `MachineKey()`, canaux de commande des machines de l'hôte (`MachineChannel`). `kVersion` passé à 2 le 15 décembre 2026 par le lot E0-22 (voir `docs/contrats/ere0.md`).
- **Dépôt (E0-3)** : `DepotConfig::bSellOnUnload` (vrai par défaut, rien ne change, empreinte comprise) ; faux = mode silo, avec `TakeStock` et `ReturnStock`.
- **Économie (E0-4)** : la Matrice accepte les nœuds qui débloquent les fusées (`MachineFromKey` lit `MachineKey()`).
- **Carte des lots (E0-11)** : E0-16 déclaré dans `tools/ci/proprietaires.json` (module `Launch`, `Data/Launch/`, `tools/launch/`).

## Le cycle

```
Préparation 9 s ─► Remplissage ≥ 3 s ─► Compte à rebours 3 s ─► décollage ─► vol 90 s ─► vente, Crédits
      ▲            (jauge à vue,         « fusee_pleine »        « fusee_decolle »         « fusee_livree »
      │             puise au silo)                                      │
      └─────────────────────────────────────────────────────────────────┘
```

- **Cycle minimal 15 s**, comme la préparation de 15 s du plan : le débit maximal d'un pas de tir est donc charge / 15 s (17 / 670 / 1 700 / 2 700 g/s). Le découpage 9 + 3 + 3 est une **Proposition** : la jauge doit monter à vue (3 s au moins) et le décollage s'annoncer (3 s).
- **Une fusée ne part que pleine.** Le reste attend au silo ; rien n'est perdu, rien n'est arrondi (la Vérité garde les fractions de Crédit d'une vente à l'autre).
- **Fusée en service** : la plus grosse débloquée dont la charge tient dans le silo, sinon la plus petite débloquée, choisie quand le pas de tir commence à la dresser (voir plus bas). Un achat pendant un remplissage vaut pour la fusée suivante (**Proposition**).
- **Silo engorgé** : quand il contient 2 fusées pleines ou plus, `silo_engorge` part une fois (P.É.N.É.L.O.P.E. invite à acheter la fusée suivante) ; réarmé quand le silo redescend sous une fusée (**Proposition**).
- **Vente idempotente** : la fusée n° k du pas de tir n° c est vendue sous `CommandId{ MachineChannel(c), k }`. Une livraison rejouée après une reprise de sauvegarde renvoie la vente d'origine. Si la Vérité refuse (cas anormal), la charge revient au silo. Sur une machine qui ne tient pas l'économie, la fusée reste en vol et la vente est retentée.
- **Plusieurs pas de tir** peuvent puiser au même silo (« un second pas de tir double le débit », plan) : chacun a son canal.

## Chiffres (recalés par E0-17 sur la PR 22)

Règle du plan : une fusée se remplit en environ 2 minutes de travail d'un joueur seul avec l'outil du moment. Le Colis ne dépasse pas une réserve de brosse, pour que le joueur seul soit payé au premier retour au dépôt (réponse n° 4 du plan). Arrondi à la série 1 - 2 - 2,5 - 4 - 5.

| Fusée | Charge | Outil de référence | Nœud de la Matrice (E0-17, **Proposition**) |
|---|---|---|---|
| Colis | 250 g | brosse 7 g/s, plafonné à la réserve de 300 g | débloqué d'office |
| Navette-cargo | 10 kg | balayette 87,5 g/s | 150 CA, après la balayette |
| Cargo | 25 kg | balai-brosse 210 g/s | 2 000 CA, après le balai-brosse |
| Gros-porteur | 40 kg | aspirateur 350 g/s | 8 000 CA, après l'aspirateur |

Après toute modification de `Data/Balance/ere0.json`, relancer

```
python -I tools/launch/dimensionner.py --ecrire PanselinosPOC/Data/Launch/ere0.json
```

puis le simulateur (`tools/progsim`, cas du joueur seul) et mettre à jour l'empreinte `launch`. Le test lit les coûts des nœuds dans la vraie Matrice.

**Choix de la fusée (Proposition E0-17).** Le pas de tir dresse la plus grosse fusée débloquée dont la charge tient dans le stock du silo, sinon la plus petite débloquée. Sans cette règle, un achat du Gros-porteur à 30 kg de stock bloquait le silo jusqu'à 40 kg ; avec elle, la livraison suit le stock et le joueur seul n'attend jamais une fusée trop grosse. L'engorgement (`silo_engorge`) se mesure contre la plus grosse fusée débloquée, et `Ref` porte son id.

## Mesures (test hors moteur)

- Joueur seul à la brosse : premier vidage à 42 s, premiers Crédits à **138 s** dans le test (réserve pleine au départ) ; au simulateur, partie entière, **4 min 20 à 4 min 53** (plan : « environ 5 minutes »).
- 4 joueurs à la balayette avec la Navette-cargo : une fusée toutes les **29,6 s** en moyenne (plan : « toutes les 30 s environ »).
- 4 balayettes avec le seul Colis : le pas de tir tourne à son maximum, le silo s'engorge et `silo_engorge` part une fois ; après l'achat de la Navette-cargo, le silo est rattrapé.
- Masse conservée (réserves + silo + à bord + en vol + livré = ramassé), y compris après un saut d'horloge d'une heure.
- Même empreinte `9c45fc14d1e3b94b` (contrats v2, lot E0-22 ; avant : `274f7c20b7b3f8ce`, arbre d'améliorations enrichi ; avant : `372fadc4fdf2a09f`) sous g++ 13 et clang 18, en C++17 et C++20, et clang en fast-math. MSVC : à vérifier sur le PC.

## Tester

```
cmake -S tools/launch -B build/launch -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/launch
ctest --test-dir build/launch --output-on-failure
```

Ou avec tous les lots : `cmake -S tools -B build` (le dossier est ajouté tout seul).

## Ce qui reste aux autres lots

Voir `INTEGRATION.md` : colle Unreal et réplication (intégration, vague 3), visière (E0-20), art et son (E0-21), répliques de P.É.N.É.L.O.P.E. (E0-6), équilibrage (E0-17).
