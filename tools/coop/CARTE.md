# Carte partagée en coop (E0-10 × E0-19)

**But.** Chaque coéquipier voit sur sa carte de poche (et sur le globe du QG) tout ce que l'équipe a nettoyé, pas seulement ce qu'il a eu sous les pieds. Avant ce travail, la carte d'un joueur ne relisait que son propre masque, qui ne couvre que 160 m autour de lui.

**Base.** GDD v0.10 : §4.1 « Vérité : sauvegarde, économie globale, Matrice, **carte globale de propreté** » ; « les hôtes envoient à la Vérité des deltas (Δpropreté…) toutes les 1–5 s » ; §2.4 la carte orbitale montre la « marée » propre (§6). Protocole de la coop (lot E0-10, `README.md` de ce dossier) : un seul canal fiable et ordonné par joueur. Carte (lot E0-19, `tools/map/README.md`) : une vignette de 32 × 32 pixels de 0,96 m par tuile du masque touchée. Coop à 8 sur 2 hôtes (PR 20, non fusionnée) : un joueur ne parle qu'à son hôte, la Vérité relaie.

Le GDD ne dit ni le format ni la fréquence : **tout ce qui suit est une Proposition.**

## Le message

| Type | Sens | Contenu | Quand |
|---|---|---|---|
| `MapCoverage = 80` | hôte → joueur | octets de `Pan::Map::MapCoverage` (format 2, versionné, vérifié par `Import`) | état complet juste après `Ready` ; puis pixels changés toutes les 1,5 s, à tous les joueurs arrivés |

Pas d'intérêt par zone : la carte montre toute la Lune, chacun reçoit tout. Le message passe dans le canal ordonné, derrière les passages et les tuiles, sans débit à part (il est petit, voir les mesures).

`MapCoverage = 80` était déjà la proposition d'E0-19. 78 et 79 sont pris par les empreintes de pas (PR 17) : la PR 20 devra renuméroter ses `ReplStrokeQ` et `Redirect`, par exemple 81 et 82.

## Ce qui part : un résumé grossier

- **Jamais les texels du masque** (4 cm, 590 Kio par tuile). Seulement les pixels de carte (0,96 m), 1 024 par tuile touchée.
- **16 niveaux par pixel** (0 = sale, 15 = propre, rangés ×17 dans l'octet que la carte dessine déjà). Avant : 256 valeurs, et un pixel changeait à chaque passage. Le moindre trait de brosse reste visible (jamais 0 dès qu'un vrai trait passe, comme avant).
- **Seulement les pixels changés** depuis le dernier envoi, en plages `[écart][(longueur − 1) × 16 + niveau]`. Une bande nettoyée fait une longue plage au niveau 15 ; un passage de 1,5 s coûte quelques octets par tuile. Avant, toute la vignette repartait (RLE de 1 024 pixels).
- **Débit borné** : 6 Kio par envoi au plus (4 Kio/s au pire par joueur), le reste part à l'envoi suivant.

## Fusion au maximum

Un pixel ne fait que monter : le sol ne se resalit pas en ère 0 (le masque d'E0-1 ne fait que des OU de bits). Toute réception se fusionne donc **pixel par pixel au maximum**, y compris l'état complet (il ne retire plus rien). Conséquences :

- recevoir deux fois la même chose, dans n'importe quel ordre, ou par deux chemins (hôte et Vérité) donne la même carte : plus besoin de savoir qui « possède » une tuile ;
- une tuile rechargée par l'hôte avec un masque « matérialisé » (constat E0-1 dans `tools/map/README.md`) ne fait rien perdre à la carte.

Le maximum ne vaut que pour ce que l'hôte fait foi (la **carte de l'équipe**). Ce qu'un joueur relit de sa propre copie du masque n'est qu'un **aperçu** (voir plus bas).

## Aperçu local d'un joueur (Proposition, correctif du 15 décembre 2026)

Un joueur relit aussi son propre masque autour de lui, pour voir son travail en ~0,5 s sans attendre le delta de l'hôte. Mais sa copie du masque peut être **en avance** sur celle de l'hôte, un court instant : passages refusés par l'hôte (hors de portée après une téléportation), tuile pas encore réparée par le contrôle d'empreinte, etc. Fusionnée au maximum, cette avance restait sur sa carte pour toujours (défaut trouvé à +10 % de largeur d'outil : 1 carte sur 9 gardait 8 pixels de trop sur un chantier quitté).

Correctif : la vignette garde **deux couches**.

- **Équipe** : ce que l'hôte relit ou envoie, fusionné au maximum. Seule couche réexpédiée, exportée (état complet), comptée dans l'aire et dans l'empreinte.
- **Aperçu** (`MaskRead::Preview`, joueur seulement) : la dernière relecture du masque local, **remplacée** à chaque relecture (jamais cumulée), **oubliée** dès que la tuile sort du rayon de relecture.
- La carte affiche le maximum des deux. Quand l'hôte rattrape, l'aperçu n'ajoute plus rien ; s'il a refusé, l'aperçu disparaît à la relecture suivante ou en quittant la zone.

Même occasion, côté hôte : une tuile qui sort de son rayon (dernier joueur téléporté) est **relue une dernière fois** tant qu'elle est chargée, sinon les passages faits depuis la relecture précédente manqueraient à la carte de l'équipe.

Si un jour le sol se resalit (tempête de poussière, ère 2 ou plus), il faudra un numéro de version par tuile à la place du maximum. Rien de tel dans le GDD aujourd'hui.

## 8 joueurs sur 2 hôtes

`MapCoverage` a des **sorties** (`AddOutlet`) : chacune garde ses propres pixels à envoyer, et `ImportAndRelay(Octets, Source)` renvoie ce qui a changé sur toutes les sorties sauf la source.

```
joueurs de A ◄─ sortie 0 ── hôte A ── sortie 1 ─► Vérité (chez A) ◄─ sortie 1 ── hôte B ── sortie 0 ─► joueurs de B
                              ▲                    │ sortie 0 = A, sortie 1 = B   │                ▲
                              └── ImportAndRelay ◄─┘                              └─► ImportAndRelay
```

- **Hôte de zone** : sortie 0 = ses joueurs (message 80), sortie 1 = la Vérité. Il relit son masque (ses relectures partent sur les deux sorties), envoie sa sortie 1 à la Vérité toutes les 1,5 s, et fait `ImportAndRelay(…, 1)` de ce que la Vérité lui renvoie : cela repart vers ses joueurs, pas vers la Vérité.
- **Vérité** : une `MapCoverage` de plus, une sortie par hôte. `ImportAndRelay(…, hôte)` puis, toutes les 0,5 s, la sortie de chaque hôte vers lui. Aucun écho : un hôte ne reçoit jamais ses propres pixels.
- **Bande de recouvrement** : les deux hôtes peuvent lire la même tuile (copie en bande, PR 20) ; le maximum les accorde sans règle de propriété.
- **Messages entre hôtes à ajouter à la PR 20** (plage 128..191 de `Zones/PanZoneProtocol.h`) : `MapUp = 135` (hôte → Vérité) et `MapDown = 168` (Vérité → hôte), mêmes octets que le message 80. Rien n'est ajouté à `Zones/` ici (pas encore sur `main`) ; le cœur et la simulation sont prêts.
- **Joueur qui bascule d'hôte** : il garde sa carte ; l'état complet que le nouvel hôte lui envoie à l'arrivée s'y fusionne sans rien retirer.

## Mesures (simulation `sim_carte_coop`, conteneur Linux, 15 décembre 2026)

Vrais cœurs E0-1, E0-3, E0-4, E0-10 et E0-19, `Data/Balance/ere0.json`. Toute la Matrice achetée : tout le monde nettoie à **l'aspirateur dorsal élargi (1,56 m)** en marchant à 1,2 m/s, en rangs, le pire cas de l'ère 0 pour la carte. Réseau à 75 ms par trajet, 20 ms de gigue, 1 % de pertes (renvois, blocage en tête de file).

| Critère | Cible (Proposition) | Résultat |
|---|---|---|
| Carte de chaque joueur après la partie (1 hôte, 9 joueurs dont un arrivé à la fin) | identique à l'hôte, pixel par pixel | 0 différente (empreintes égales), aucun aperçu en avance ; idem avec des outils à 90 %, 105 %, 110 % et 120 % de largeur |
| Chantier à 850 m, jamais visité par les autres | visible chez chacun | oui, pour les 7 autres joueurs |
| Débit de la carte reçu par joueur, 8 joueurs qui nettoient | < 1 Kio/s | **0,26 Kio/s** (canal entier : 7,5 Kio/s ; la carte en fait 3,5 %) ; plus gros delta 654 octets |
| Nouveau chantier sur la carte des autres | < 3 s | 0,7 s dans la mesure (au pire ~2 s : relecture 0,33 s + envoi 1,5 s + réseau) |
| Son propre chantier sur sa carte | < 1 s | 0,54 s (relecture locale) |
| État complet reçu par un joueur qui arrive | | 4 Kio ici ; 13 Kio en fin d'ère 0 (`carte_scenario`, 18,8 Kio avec l'ancien format) |
| 2 hôtes × 4 joueurs, zones qui se touchent (5 tuiles nettoyées des deux côtés) | toutes les cartes identiques | 0 différente sur 10 (8 joueurs, 2 hôtes, Vérité) |
| Débit hôte B ↔ Vérité | | 0,12 Kio/s montant, 0,13 Kio/s descendant |
| Chantier d'un joueur de B sur la carte des joueurs de A | < 5 s | 2,2 s (médiane), 2,4 s (max) |
| Empreinte | la même partout | `coop_carte=b1da43ca587142a4` avec g++ 13 (C++17), clang 18 (C++20) et clang 18 en fast-math (gants de précision de l'arbre d'améliorations, +10 % de largeur ; avant : `ffd412b8c1a32cab`) |

L'économie des deux hôtes est séparée dans la simulation à 2 hôtes (chacun achète sa Matrice) : c'est la PR 20 qui la partage par la Vérité ; seule la carte est éprouvée ici.

## Ce qui a changé dans la carte (E0-19)

- Format 2 (`kMapVersion = 2`) : niveaux, pixels changés, identifiants de tuile en écarts. Un paquet du format 1 est refusé (aucune sauvegarde n'en existe encore).
- `Import` fusionne au maximum (l'état complet compris) ; `RefreshTile` aussi (un pixel ne redescend pas).
- `UpdateFromMask(…, MaskRead::Preview)` chez un joueur : aperçu local séparé, voir plus haut ; `PreviewTiles`, `PreviewAheadPixels`.
- `TakeDelta(Out, Sortie, MaxOctets)`, `AddOutlet`, `ImportAndRelay`, `PendingDeltaTiles`.
- Empreintes : `carte=8cea951d8cbee9f1`, `fin_ere0=4435145e44fe1840` (niveaux à la place des 256 valeurs).

## Brancher sur le PC

Fait dans ce lot (colle non compilée dans le cloud, à compiler sur le PC) :

- `APanCleaningNet` (hôte) : `HostCores::ExportMapCoverage` = `UPanMapSubsystem::ExportCoverage` ; `UPanMapSubsystem::CoverageSender` = `HostSession::BroadcastMapCoverage`.
- `APanCleaningNet` (joueur) : `IClientListener::OnMapCoverage` → `UPanMapSubsystem::ReceiveCoverage`.
- `UPanMapSubsystem` : relit aussi le masque local chez un joueur, en aperçu (`MaskRead::Preview`) ; `CoverageMaxDeltaBytes` (6 Kio).

Essai à faire (toujours en `-RenderOffscreen`) : 2 instances, le joueur A nettoie loin du joueur B ; B ouvre la carte (M ou « , ») : la bande de A doit y apparaître en moins de 2 s. Puis une 3e instance qui arrive en cours de partie : sa carte montre tout dès l'arrivée.

## Tester

```
cmake -S tools/coop -B build/coop -DCMAKE_BUILD_TYPE=Release
cmake --build build/coop
ctest --test-dir build/coop -R coop_carte --output-on-failure
```

Cœur de la carte seul : `ctest -R carte` (`tools/map/test_map.cpp`, partie « partage en coop » : niveaux, fusion dans tous les ordres, sorties sans écho, débit borné, octets invalides).
