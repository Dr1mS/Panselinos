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

- **Contrats v1.1 (E0-0)** : 4 événements (`fusee_pleine`, `fusee_decolle`, `fusee_livree`, `silo_engorge`), 3 machines de fusée et `MachineKey()`, canaux de commande des machines de l'hôte (`MachineChannel`). `kVersion` reste à 1, à trancher à l'intégration (voir `docs/contrats/ere0.md`).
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

- **Cycle minimal 15 s**, comme la préparation de 15 s du plan : le débit maximal d'un pas de tir est donc charge / 15 s (1,7 / 33 / 270 / 670 g/s). Le découpage 9 + 3 + 3 est une **Proposition** : la jauge doit monter à vue (3 s au moins) et le décollage s'annoncer (3 s).
- **Une fusée ne part que pleine.** Le reste attend au silo ; rien n'est perdu, rien n'est arrondi (la Vérité garde les fractions de Crédit d'une vente à l'autre).
- **Fusée en service** : la plus grosse débloquée par la Matrice, choisie quand le pas de tir commence à la dresser. Un achat pendant un remplissage vaut pour la fusée suivante (**Proposition**).
- **Silo engorgé** : quand il contient 2 fusées pleines ou plus, `silo_engorge` part une fois (P.É.N.É.L.O.P.E. invite à acheter la fusée suivante) ; réarmé quand le silo redescend sous une fusée (**Proposition**).
- **Vente idempotente** : la fusée n° k du pas de tir n° c est vendue sous `CommandId{ MachineChannel(c), k }`. Une livraison rejouée après une reprise de sauvegarde renvoie la vente d'origine. Si la Vérité refuse (cas anormal), la charge revient au silo. Sur une machine qui ne tient pas l'économie, la fusée reste en vol et la vente est retentée.
- **Plusieurs pas de tir** peuvent puiser au même silo (« un second pas de tir double le débit », plan) : chacun a son canal.

## Chiffres proposés et PR 22

Règle du plan : une fusée se remplit en environ 2 minutes de travail d'un joueur seul avec l'outil du moment. Le Colis ne dépasse pas une réserve de brosse, pour que le joueur seul soit payé au premier retour au dépôt (réponse n° 4 du plan). Arrondi à la série 1 - 2 - 2,5 - 4 - 5.

**La PR 22 (ère 0 en 1 h) n'est pas fusionnée au 15 décembre** : `Data/Launch/ere0.json` suit donc l'équilibrage de `main`, comme le tableau du plan.

| Fusée | `main` (dans ce lot) | Avec la PR 22 (calculé, pas appliqué) |
|---|---|---|
| Colis | 25 g (brosse 0,2 g/s, réserve 40 g) | 250 g (brosse 7 g/s, plafonné à la réserve de 300 g) |
| Navette-cargo | 500 g (balayette 5 g/s) | 10 kg (balayette 87,5 g/s) |
| Cargo | 4 kg (balai 30 g/s) | 25 kg (balai 210 g/s) |
| Gros-porteur | 10 kg (aspirateur 80 g/s) | 40 kg (aspirateur 350 g/s) |

Quand la PR 22 sera fusionnée, le test `fusee_charges_2_minutes` échouera exprès : E0-17 relance

```
python -I tools/launch/dimensionner.py --ecrire PanselinosPOC/Data/Launch/ere0.json
```

puis vérifie au simulateur le cas du joueur seul et met à jour l'empreinte `launch`. Les coûts des 3 nœuds de fusée dans la Matrice sont aussi à E0-17 (le test en utilise d'exemple : 10, 20, 30 CA).

## Mesures (test hors moteur, `main`)

- Joueur seul à la brosse : premiers Crédits à **295 s** (plan : « environ 5 minutes »).
- 4 joueurs à la balayette avec la Navette-cargo : une fusée toutes les **24,6 s** en moyenne (plan : « toutes les 30 s environ »).
- 4 balayettes avec le seul Colis : le pas de tir tourne à son maximum, le silo s'engorge et `silo_engorge` part une fois ; après l'achat de la Navette-cargo, le silo est rattrapé.
- Masse conservée (réserves + silo + à bord + en vol + livré = ramassé), y compris après un saut d'horloge d'une heure.
- Même empreinte `1868953b47a89553` sous g++ 13 et clang 18, en C++17 et C++20, et clang en fast-math. MSVC : à vérifier sur le PC.

## Tester

```
cmake -S tools/launch -B build/launch -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/launch
ctest --test-dir build/launch --output-on-failure
```

Ou avec tous les lots : `cmake -S tools -B build` (le dossier est ajouté tout seul).

## Ce qui reste aux autres lots

Voir `INTEGRATION.md` : colle Unreal et réplication (intégration, vague 3), visière (E0-20), art et son (E0-21), répliques de P.É.N.É.L.O.P.E. (E0-6), équilibrage (E0-17).
