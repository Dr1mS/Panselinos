# Coop à 8 joueurs sur 2 hôtes (prototype hors moteur)

Prototype C++17 pur de l'extension du protocole E0-10 (`Coop/`) à **8 joueurs répartis sur 2 hôtes de zone**, but de la slice du GDD v0.10 §4. Tout ce qui n'est pas écrit dans le GDD est une **Proposition** du lot ; les quatre choix d'architecture ont été validés par Adrien le 6 décembre 2026 (document : https://claude.ai/artifact/PcDsSjGLhhgvvQgdTSga6s).

Ce dossier mesure ; il ne branche rien dans Unreal. La colle est décrite dans [INTEGRATION.md](INTEGRATION.md), pour le fil POC.

## Ce que dit le GDD (§4) et ce que le lot en fait

| GDD v0.10 §4 | Ce lot |
|---|---|
| La **Vérité** chez l'hôte créateur : sauvegarde, économie, Matrice, carte de propreté globale | `TruthService` (Zones/PanTruth) : économie E0-4 seule autorité, registre des joueurs, carte des zones, cumuls de toutes les cellules, paliers d'équipe. Elle tourne à côté de l'hôte de zone créateur, qui lui parle par une boucle locale comme l'autre hôte par le réseau (**Proposition**) |
| **Hôtes de zone** = listen servers qui possèdent des cellules du cube-sphère, deltas à la Vérité toutes les 1 à 5 s | `ZoneHost` (Zones/PanZoneHost) ajouté à une `HostSession` E0-10 ; cellules de propreté niveau 11 attribuées par `ZoneMap` (bail numéroté) ; variations envoyées chaque seconde |
| Client « en lecture aux voisins » | **Écart validé (choix 1)** : un joueur n'est connecté qu'à un hôte ; ce que font les joueurs de l'autre hôte lui arrive relayé |
| Bande d'hystérésis de 500 m, baux numérotés, transactions idempotentes journalisées | **Choix 3** : bascule quand tous les points à 50, 100… 250 m dans 8 directions sont à l'autre hôte ; ticket par la Vérité (réserve, séquences) ; commandes idempotentes par `CommandId` (E0-4) |
| Déplacement client-autoritaire | Inchangé (positions du client, contrôle de portée E0-10) |
| Gate N1 : 1 000 traversées, coupure < 100 ms, 0 duplication, reprise après plantage | Mesuré ci-dessous ; la coupure et la reprise après plantage ne sont **pas** tenues (voir Limites) |

### Les quatre choix (Proposition, validés)

1. **Un seul hôte par joueur.** Les passages des joueurs de l'autre hôte, les copies de ses tuiles et les positions passent par le lien entre hôtes.
2. **Une tuile, un propriétaire.** Zone = ensemble de cellules de propreté niveau 11 (~21 m) ; chaque tuile du masque (niveau 17, 768 × 4 cm = 30,72 m, débord de ~5 m sur les cellules voisines) appartient à l'hôte de sa cellule. Chaque hôte applique tous les passages qu'il voit mais **ne compte que ses tuiles** (`ITileOwnership`, ajouté à E0-1). Les tuiles de l'autre hôte sont des copies, obtenues par abonnement auprès du propriétaire.
3. **Bascule à 250 m au-delà de la frontière** (bande de 500 m), ticket par la Vérité, le client garde son masque et son miroir (pas d'écran de chargement).
4. **Passages compacts** (`StrokeCodec`) : positions au 1/8192 m, normale au 1/65536, codage en delta par rapport au passage précédent. **7,3 octets** par passage au lieu de 95.

### Chemin d'un passage

Un passage a **un seul chemin**, parce qu'E0-1 refuse en `Duplicate` toute séquence déjà dépassée : l'hôte du joueur le juge (dans l'ordre), l'applique, puis le relaie :
- au propriétaire des tuiles qu'il peut toucher (6 échantillons le long du trait, plus les tuiles voisines quand le trait passe à moins de 2 m d'un bord ; à tous les hôtes si les échantillons tombent dans plusieurs cellules) ;
- aux hôtes abonnés à ces tuiles (ils ont des joueurs qui les voient).

Le propriétaire compte l'aire et la poussière de sa part et renvoie `PeerStrokeResult` ; la poussière revient au joueur par son hôte (`CreditDust`), ou par la Vérité s'il est parti entre-temps (`LateDust` → `PlayerDust`).

Une copie qui arrive **après** des passages déjà vus ici est complétée par le journal de passages (`RedrawOnCopy`, ajouté à E0-1). Les abonnés contrôlent leurs copies par empreinte (`PeerTileCheck`), en sautant celles où un passage d'ici est encore en route.

### Économie

La Vérité juge toutes les commandes (achats, certifications). Chaque hôte a un **miroir** E0-4 nourri par le registre (`Ledger`), comme un client E0-10. Les ventes au dépôt d'un hôte qui n'est pas la Vérité passent par un mandataire (`DepotEconomy`) qui transmet la vente ; la réponse au joueur attend le registre.

## Fichiers

| Où | Quoi |
|---|---|
| `Public|Private/Zones/PanZoneMap` | Carte des zones : hôte par défaut, coupure d'une face du cube-sphère (`FaceSplit`), attributions par cellule avec bail, sauvegarde `PZM1`, empreinte |
| `Public|Private/Zones/PanZoneProtocol` | Messages Vérité ↔ hôtes (128–167) et hôte ↔ hôte (140–147), codage |
| `Private/Zones/PanZoneGeometry` | Géométrie en flottant strict : échantillons d'un trait, tuiles autour d'un point, distances |
| `Public|Private/Zones/PanTruth` | La Vérité |
| `Public|Private/Zones/PanZoneHost` | L'hôte de zone (crochets `IZoneHooks` de `HostSession`, propriété des tuiles pour E0-1) |
| `Public|Private/Zones/PanZoneClient` | Côté joueur : une `ClientSession` à la fois, bascule sans perte |
| `Coop/` (E0-10, modifié) | `StrokeQ`/`ReplStrokeQ` compacts, `Redirect`, crochets `IZoneHooks`, `ForeignTileReady`, commandes en attente comptées par `CommandId` |
| `Cleanliness/` (E0-1, modifié) | `ITileOwnership`, `RedrawOnCopy`, `ForgetStrokeOrder`, **correction de `UpdateResidency`** (voir plus bas) |
| `tools/zones/` | `test_zones` (carte, messages, codec, redessin), `sim_zones` (scénarios S1–S5), `zones_world.h` (monde simulé : Vérité, 2 hôtes, 8 clients, liens à latence, masque de référence), `check_msvc.ps1` |

Sans `ZoneHost` (pointeurs `Zone` et `Ownership` à `nullptr`) E0-1 et E0-10 se comportent exactement comme avant : empreintes masque `0614e9f316d6e76c` et coop `cf8a01f78096f78e` inchangées.

## Résultats mesurés (conteneur Linux, 6 décembre 2026)

Liens simulés : 75 ms par trajet client ↔ hôte (+0 à 20 ms de gigue, 1 % de pertes rattrapées par renvoi), 40 ms entre hôtes et vers la Vérité (+0 à 10 ms, 0,5 % de pertes). Brosse libre à **42 passages/s par joueur**, 2 mm de large (le pire cas de la PR 15). Les 8 joueurs nettoient en continu.

| Scénario | Résultat |
|---|---|
| **S1** 8 joueurs groupés sur un hôte | Reçu par joueur : **29,9 Kio/s** au format E0-10, **3,65 Kio/s** en compact. Envoyé : 3,49 → 0,42 Kio/s |
| **S2** 4 + 4 loin de la frontière | 0 tuile différente, aire exacte, miroirs égaux, 0 passage relayé ; lien entre hôtes 0,81 Kio/s (positions) ; Vérité ↔ hôte 2 : 0,03 Kio/s |
| **S3** 8 joueurs à cheval sur la frontière | 259 tuiles, **0 différence** avec le masque de référence chez le propriétaire, copies 249/249 identiques, tuiles des clients 1371/1371 ; aire référence = hôtes = Vérité ; **3,72 Kio/s** reçus par joueur (max 3,75) ; lien entre hôtes 2,56 / 2,51 Kio/s ; confirmation p50 192 ms, p99 384 ms ; 0 refus |
| **S4** traversées à 20 m/s (200) | 150 bascules, 0 dans la bande ; bascule (Redirect → prêt) p50 **320 ms**, max 416 ms ; 293 872 passages, tous acceptés (1 968 mis en attente pendant les bascules), **0 perdu, 0 en double** ; 879 tuiles, 0 différence ; aire exacte |
| **S4 long** 1 000 traversées | 750 bascules, 1 469 872 passages tous acceptés, 0 perdu, 0 en double, 0 tuile différente (détail plus bas) |
| **S5** 1 000 achats (750 envoyés deux fois, des deux hôtes) | **0 double achat**, 1 500 réponses, miroirs égaux à la Vérité |

Empreinte du scénario S3 : **`zones=7e1a1e70934cc1b0`**, identique en g++ 13 C++17, clang 18 C++20 et clang 18 fast-math. La CI la compare à `tools/zones/empreintes_reference.json`. En CI, S4 fait 24 traversées (~75 s) ; `sim_zones --traversees N` pour plus.

### Essai long

`sim_zones --traversees 1000` (4 375 s de jeu à 20 m/s, ~45 min de calcul) :
- 750 bascules de joueurs distants, 0 dans la bande ; bascule p50 **320 ms**, p99 480 ms, max 608 ms ;
- **1 469 872 passages** envoyés (10 039 mis en attente pendant une bascule), **tous acceptés** : 0 refusé, 0 hors de portée, 0 doublon, 0 sans réponse ;
- confirmation de ses passages p50 192 ms, p99 384 ms, max 864 ms ;
- 879 tuiles touchées, **0 différente** chez leur propriétaire ; copies d'hôte 735/735 et tuiles des joueurs 1926/1926 à jour ; aire identique (référence = somme des hôtes = Vérité, 2,4772 m²) ;
- empreinte S3 inchangée, S1–S3 et S5 identiques à l'essai court.

Les joueurs repassent sur le même trajet : l'essai éprouve la bascule et l'ordre des passages, pas la croissance du nombre de tuiles.

## Correction dans E0-1 (à reporter partout)

`UpdateResidency` gardait les positions de la trame comme « dernier balayage » à **chaque** appel : un joueur qui bouge de moins de 8 m par trame ne déclenchait jamais de nouveau balayage, donc ses tuiles neuves n'étaient jamais chargées ni créées (passages en `NotLoaded`). La position n'est maintenant retenue qu'au moment d'un balayage. Le défaut est aussi sur `main` et sur la branche de la PR 15 ; il ne change aucune empreinte (les scénarios existants ne marchaient pas assez loin pour le voir).

## Limites et pistes (non faites)

- **Coupure < 100 ms (gate N1) non tenue** : la bascule dure ~320 ms (un aller-retour client ↔ hôte, plus la Vérité). Le joueur ne s'arrête pas pour autant : ses passages attendent et partent dans l'ordre. Piste : accueil accordé d'avance quand le joueur entre dans la bande, et Hello envoyé avec les passages en attente.
- **Reprise après plantage d'un hôte** : non faite (bail repris par la Vérité, joueurs renvoyés vers l'hôte restant, tuiles relues depuis la sauvegarde).
- **Plus de 2 hôtes** : la carte et les messages le permettent, mais le relais d'un passage suppose qu'un hôte voisin suffit ; non essayé.
- **Changement de carte en cours de partie** (bail transféré) : messages prévus, non essayés.
- Le relais par l'hôte double la latence vue des joueurs de l'autre hôte (~2 × 40 ms de plus) : sans effet visible à 192 ms de médiane.

## Tester

```sh
cmake -S tools/zones -B build/zones -DCMAKE_BUILD_TYPE=Release
cmake --build build/zones -j
build/zones/test_zones && build/zones/sim_zones
# Windows, MSVC (fil POC) :
powershell -ExecutionPolicy Bypass -File tools/zones/check_msvc.ps1
```

`PAN_ZONES_DEBUG=1` affiche le détail des tuiles différentes s'il y en a.
