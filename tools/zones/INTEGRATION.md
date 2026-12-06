# Intégration de la coop à 8 sur 2 hôtes (pour le fil POC)

Prototype hors moteur, **Proposition** (choix validés par Adrien le 6 décembre 2026, voir [README.md](README.md)). À brancher **après** la coop E0-10 à 2 et 4 instances : rien ici n'est utile tant qu'un seul hôte suffit.

**Aucun fichier réservé au POC n'est touché** (ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/`, `Shaders/Regolith/`). Le lot ajoute `Public|Private/Zones/` et `tools/zones/`, et modifie deux cœurs d'autres lots, sans changer leur comportement quand on ne s'en sert pas.

## 1. Ce qui change dans E0-1 (`Cleanliness/`) — à prendre même sans multi-hôte

- **Correction de `UpdateResidency`** : la position de chaque point n'était jamais retenue au moment d'un balayage mais à chaque appel. Un joueur qui avance de moins de 8 m par trame (tout le monde, à pied) ne voyait donc jamais ses tuiles neuves chargées : ses passages finissaient en `NotLoaded` dès qu'il sortait des tuiles chargées à son arrivée. Le défaut est sur `main` et sur la branche de la PR 15 (`claude/project-thread-xdbzqp`) ; la correction tient dans `UpdateResidency` (quelques lignes, `PanCleanliness.cpp`). Empreinte `0614e9f316d6e76c` inchangée.
- `CleanlinessConfig::Ownership` (`ITileOwnership*`, `nullptr` par défaut = tout est à nous), `RedrawOnCopy`, `ForgetStrokeOrder`. Sans `Ownership`, rien ne change.

## 2. Ce qui change dans E0-10 (`Coop/`)

- Messages `StrokeQ` (joueur → hôte) et `ReplStrokeQ` (hôte → joueurs) au format compact, `Redirect` (hôte → joueur). Réglages `HostConfig::bCompactStrokes` et `ClientConfig::bCompactStrokes`, **faux par défaut** (empreinte coop `cf8a01f78096f78e` inchangée). Les deux côtés lisent toujours les deux formats : on peut l'activer dès la coop à 4 (à 42 passages/s par joueur, 8 joueurs groupés reçoivent 3,65 Kio/s chacun au lieu de 29,9).
- `HostCores::Zone` (`IZoneHooks*`, `nullptr` = hôte unique et Vérité, comme avant).
- `IClientListener::OnRedirect` (vide par défaut). `PlayerRecord` est monté avant `IZoneHooks` (même contenu).

## 3. Vérifier sur le PC, une fois

1. Compilation du module sans nouvel avertissement (le cœur passe `-Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror`, g++ et clang, C++17 et C++20, et fast-math).
2. `powershell -ExecutionPolicy Bypass -File tools/zones/check_msvc.ps1` : `EMPREINTE zones=7e1a1e70934cc1b0` puis `OK`, en `/fp:precise` et en `/fp:fast`. Le scénario par défaut dure ~75 s.
3. Refaire `tools/cleanliness/check_msvc.ps1` et `tools/coop/check_msvc.ps1` : empreintes inchangées.

## 4. Brancher deux hôtes

### Liens

| Lien | Transport proposé |
|---|---|
| joueur ↔ son hôte | inchangé : `ServerCoop`/`ClientCoop` fiables et ordonnés sur `APanPlayerController` |
| hôte de zone ↔ Vérité | chez l'hôte créateur : **appel direct** (boucle locale, même processus) ; chez l'autre : une connexion fiable ordonnée |
| hôte ↔ hôte | une connexion fiable ordonnée dans chaque sens |

Les liens entre hôtes ne passent pas par la réplication d'Unreal (un listen server n'est pas client d'un autre). **Proposition** : un `FSocket` TCP (ou une connexion `UNetConnection` dédiée) par paire d'hôtes, paquets préfixés de leur taille. Tout ce que le cœur demande : fiable, ordonné, et `Receive` appelé avec chaque paquet entier.

### Sur chaque hôte de zone

```cpp
Pan::Zones::ZoneHostConfig ZCfg; ZCfg.Self = MonId;        // 1 = créateur, 2 = l'autre
Pan::Zones::ZoneHost Zone(ZCfg);
Pan::Cleanliness::CleanlinessConfig MCfg; MCfg.bAuthority = true; MCfg.Ownership = &Zone;
Pan::Cleanliness::CleanlinessAuthority Mask(MCfg);
Pan::Economy::EconomyAuthority Mirror(Catalog, Options{ .bIsAuthority = false });  // miroir, même sur l'hôte créateur
HostCores Cores{ &Mask, &Tools, &Mirror, Depots, &Bus, /*Zone*/ &Zone };
HostSession Session(Cores, HCfg /* bCompactStrokes = true */);
Zone.Attach({ &Mask, &Mirror, &Session });
Zone.AddPeer(AutreHote);
```

À chaque trame, dans cet ordre :
1. paquets reçus : joueurs (`Session.Receive`), Vérité (`Zone.ReceiveTruth`), autres hôtes (`Zone.ReceivePeer`) ;
2. positions des joueurs (`Session.SetPlayerPosition`) ;
3. `Zone.AppendResidencyFocus(Focus)` puis `Mask.UpdateResidency(Focus)` (Focus = joueurs d'ici, dont celui de l'hôte) ;
4. `Session.Tick(Now)` puis `Zone.Tick(Now)` ;
5. paquets à envoyer : `Session.TakePacket` par joueur (et `ShouldClose` / `CloseConnection` après un `Bye`), `Zone.TakeTruthPacket`, `Zone.TakePeerPacket(AutreHote)`.

`Session.AddLocalPlayer` renvoie `kNoPlayer` tant que la Vérité n'a pas répondu : le rappeler à chaque trame jusqu'à un identifiant.

### Chez l'hôte créateur, en plus

```cpp
Pan::Economy::EconomyAuthority Economy(Catalog, Options{ .bIsAuthority = true });   // l'économie de la partie
Pan::Zones::ZoneMap Map; Map.SetDefaultHost(1);
Map.SetSplit(Pan::Zones::ZoneMap::SplitThrough(PointDeLaFrontiere, /*bAlongI*/ true, 1, 2));
Pan::Zones::TruthService Truth(Economy, Map);
Truth.AddHost(1); Truth.AddHost(2);
Truth.SetEventSink(&Bus);   // paliers d'équipe
```

À chaque trame : `Truth.Receive(Hote, ...)` pour chaque paquet reçu, `Truth.Tick(Now)`, puis `Truth.TakePacket(Hote, ...)`. Le lien avec l'hôte 1 est un simple passage de tableau dans les deux sens. **La sauvegarde** (GDD §4.1) est celle de la Vérité : économie, `ZoneMap::Save`, registre des joueurs ; les tuiles restent sauvées par l'hôte qui les possède.

Le choix de la frontière (où couper, et quand l'autre hôte prend ses cellules) est une **question ouverte pour Adrien** ; le prototype coupe une face du cube-sphère en deux à un indice de cellule fixé.

### Sur chaque joueur distant

Remplacer la `ClientSession` E0-10 par un `Pan::Zones::ZoneClient` sur les mêmes cœurs (`ClientConfig::bCompactStrokes = true`) :
- `ZC.Start(Clé, HoteInitial, Now)` ; `TakePacket(To, Paquet)` dit à quel hôte envoyer ; ouvrir la connexion vers un hôte nouveau quand `To` le demande (**changement de serveur sans recharger la carte** : le sol, le masque et le miroir restent) ;
- garder la connexion à l'ancien hôte ouverte tant qu'il envoie, puis appeler `ZC.OnConnectionClosed(Ancien)` **après** avoir livré tout ce qu'il a envoyé ; ce qui arrive du nouvel hôte avant attend dans `ZoneClient` ;
- les passages passent par `ZC.SendStroke` (ils attendent pendant une bascule), les commandes par `ZC.AllocateTxSeq` / `ZC.SendTx` (`AllocateTxSeq` rend 0 pendant une bascule : réessayer à la trame suivante, l'interface peut griser l'achat ~0,3 s).

La bascule demande deux connexions vivantes côté client pendant ~0,3 s. Avec la réplication d'Unreal, c'est le point le plus délicat : un client UE n'a qu'un `NetDriver` de jeu. **Proposition** : la seconde connexion passe par un `NetDriver` de « balise » (`AOnlineBeaconClient`), le temps de l'accueil, puis la connexion de jeu est basculée ; à essayer d'abord à 2 instances sur le PC.

## 5. Ce que la colle doit savoir

- Aucun hôte de zone n'est la Vérité (même le créateur, qui lui parle par la boucle locale) : une commande du joueur de l'hôte rend `TxStatus::NotAuthority`, qui veut dire « pas encore jugée » ; l'issue arrive par le registre (ou `TxResult`). Une vente au dépôt y reçoit un numéro de registre provisoire 0, le vrai arrive avec le registre.
- Les copies de tuiles de l'autre hôte ne sont servies aux joueurs qu'à jour (`ForeignTileReady`) : un joueur au bord de la frontière peut attendre ~100 ms de plus sa tuile voisine.
- Le joueur de l'hôte voit le masque de l'hôte : le prototype demande les copies de l'autre hôte dans 160 m autour de lui.

## 6. Scénarios à refaire sur le PC

1. 2 hôtes × 2 instances, frontière à ~200 m du point de départ : nettoyer à cheval, comparer le sol des 4 (le contrôle de copie corrige ce qui diffère et le compte).
2. Traverser 20 fois à pied : aucune coupure visible, aucun passage refusé, réserve conservée.
3. Acheter des deux côtés en même temps : un seul achat chacun, soldes égaux partout.
4. Puis 8 instances sur 2 PC, avec `-RenderOffscreen` pour les instances automatiques.
