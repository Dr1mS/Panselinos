# Intégration du lot E0-10 (pour le fil POC)

**Aucun fichier existant n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/`, `Shaders/Regolith/`, ni les contrats, ni les cœurs des autres lots. Le lot n'ajoute que des dossiers neufs : `Public/Coop/`, `Private/Coop/`, `tools/coop/`. La colle Unreal reste à écrire par le fil POC, d'après ce document.

## Ce qui entre dans le module

Les quatre `.cpp` de `Private/Coop/` sont pris par UBT dès la fusion (`bUseUnity = false` déjà en place). Ils ne dépendent que des contrats et des cœurs E0-1 (`Cleanliness/`), E0-3 (`CleaningTools/`, `Depot/`), E0-4 (`Economy/`), et lisent `../GroundPatch/PanFloatModel.h`. Aucune dépendance de module nouvelle, aucune classe Unreal, ni exceptions ni RTTI.

## À vérifier sur le PC, une fois

1. Compilation du module sans nouvel avertissement (le cœur passe `-Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror` sous g++ et clang, en C++17 et C++20).
2. `powershell -ExecutionPolicy Bypass -File tools/coop/check_msvc.ps1` : les deux configurations doivent afficher `EMPREINTE coop=4040d95d7013a320`, `EMPREINTE coop_carte=ffd412b8c1a32cab` puis `OK`.

## Brancher la coop

### Transport : deux RPC fiables sur `APanPlayerController`

```cpp
UFUNCTION(Server, Reliable) void ServerCoop(const TArray<uint8>& Packet);
UFUNCTION(Client, Reliable) void ClientCoop(const TArray<uint8>& Packet);
```

Les deux sur le même acteur : Unreal livre les RPC fiables d'un acteur dans l'ordre, et le protocole s'appuie sur cet ordre. **Tout** ce qui concerne le nettoyage, les tuiles, l'économie et les événements d'hôte passe par là. Ne rien envoyer en `NetMulticast` à côté (la version provisoire diffusait les passages ainsi, sans ordre garanti avec l'instantané).

### Sur l'hôte (listen server)

Un objet qui vit toute la partie (par exemple `APanCleaningNet` sur l'hôte, ou le mode de jeu de la slice, E0-12) possède :

```cpp
Pan::Cleanliness::CleanlinessAuthority Mask(Cfg /* bAuthority = true */);
Pan::CleaningTools::ToolHost Tools(Balance);
Pan::Economy::EconomyAuthority Economy(Catalog);           // la Vérité
TArray<Pan::Depot::Depot*> Depots;                          // ceux des APanDepotActor
Pan::Contracts::GameEventBus Bus;                           // le bus de la partie (E0-12)

Pan::Coop::HostCores Cores{ &Mask, &Tools, &Economy, { /* const_cast<Pan::Depot::Depot*>(Acteur->GetCore()) pour chaque APanDepotActor */ }, &Bus };
Pan::Coop::HostSession Host(Cores);
Bus.Subscribe(&Host.EventRelay());
Tools.SyncEconomy(&Economy);
Mask.SetForbiddenZones(ZonesDeE0_8);
```

- Les dépôts : `APanDepotActor::GetCore()` est constant, mais l'objet ne l'est pas : le `const_cast` est sûr (un accesseur non constant pourra être demandé à E0-3).
- `PostLogin(PC)` : `PC->CoopConn = Host.OpenConnection()`.
- `Logout(PC)` : `Host.CloseConnection(PC->CoopConn, Now)`.
- `ServerCoop_Implementation(Packet)` : `Host.Receive(CoopConn, Packet.GetData(), Packet.Num(), Now)` ; si `Host.ShouldClose(CoopConn)`, fermer la connexion.
- Chaque trame :
  1. pour chaque pion : `Host.SetPlayerPosition(Host.PlayerOf(Conn), PiedsLuneFixes, Now)` (pieds = position du pion − demi-hauteur × verticale, convertie par `TransformUnrealPositionToEarthCenteredEarthFixed`, cm → m) ; idem pour le joueur de l'hôte ;
  2. `Mask.UpdateResidency(PiedsDeTousLesJoueurs)` ;
  3. `Host.Tick(Now)` ;
  4. pour chaque contrôleur distant : `while (Host.TakePacket(Conn, Buf)) PC->ClientCoop(TArray<uint8>(Buf.data(), Buf.size()));`.
- `Now` : horloge de partie de l'hôte en ms (`GameTimeMs`), la même que `GameClockMs` des composants.

**Le joueur de l'hôte.** `LocalId = Host.AddLocalPlayer(CléStable, Now)`. Son `UPanCleaningToolComponent` ne doit **pas** utiliser `SetLocalAuthority` en coop : ses passages ne seraient pas diffusés. À la place :

```cpp
const uint32 Offset = Host.NextStrokeSeq(LocalId) - 1;
Comp->StrokeRouter = [&, Offset](const CleanStroke& S) {
    CleanStroke W = S; W.Id.Player = LocalId; W.Id.Seq += Offset;
    CleanResult R = Host.SubmitLocalStroke(W, Now);
    R.Stroke.Seq -= Offset;
    Comp->ReceiveStrokeResult(R);
    Comp->ReceiveReserveFromHost(Tools.ReserveOf(LocalId).AmountG());
};
uint32 NextTx = Host.NextTxSeq(LocalId);
Comp->NextTxSeq = [&]() { return NextTx++; };
Comp->UnloadRouter = [&](const CommandId& Id, APanDepotActor* D) {
    UnloadMsg U{ CommandId{ LocalId, Id.Seq }, D->GetCore()->Config().Depot, Now };
    const UnloadResultMsg R = Host.SubmitLocalUnload(U, Now);
    Comp->ReceiveReserveFromHost(R.ReserveG);
};
Comp->SetEconomy(&Economy);
```

Achats de la visière (E0-7) sur l'hôte : `Host.SubmitLocalTx(Requête, Now)` avec `Id = { LocalId, NextTx++ }`.

**Les comptages de cellule.** `HostSession` est le **seul** à appeler `Mask.TakeCellDeltas` (une variation lue n'est plus rendue). Qui veut les cumuls (visière, télémétrie) lit `Host.CellTotals()` ou `Mask.GetCellView`.

**Sauvegarde.** `Host.SaveState` à côté de `Mask.SaveState` et `Economy.Save` ; `Host.LoadState` au chargement, avant toute connexion. Sans elle, un joueur qui revient recommencerait ses passages à une séquence déjà vue et E0-1 les refuserait en doublon.

### Sur chaque joueur distant

Dans le contrôleur local (`IsLocalController()` et `GetNetMode() == NM_Client`) :

```cpp
Pan::Cleanliness::CleanlinessAuthority Mask(Cfg /* bAuthority = false */);
Pan::Economy::EconomyAuthority Mirror(Catalog, { /* bIsAuthority = */ false });
Mask.SetForbiddenZones(ZonesDeE0_8);                         // mêmes zones que l'hôte
Pan::Coop::ClientCores Cores{ &Mask, &Mirror, &Bus };
Pan::Coop::ClientSession Session(Cores, &Ecouteur);
Session.Start(CléStable);   // par exemple FCrc ou CityHash de l'identifiant Steam / EOS
```

- `ClientCoop_Implementation(Packet)` : `Session.Receive(Packet.GetData(), Packet.Num(), Now)`.
- Chaque trame : `Mask.UpdateResidency({ PiedsLuneFixes })`, `Session.Tick(Now)`, puis `while (Session.TakePacket(Buf)) ServerCoop(...)`.
- Composant d'outil (une fois `OnWelcome` reçu, `PanPlayerId` = l'identifiant donné) :
  - `StrokeRouter = [&](const CleanStroke& S) { Session.SendStroke(S); }` (ClientSession décale les séquences ; ne pas les décaler soi-même) ;
  - `NextTxSeq = [&]() { return Session.AllocateTxSeq(); }` ;
  - `UnloadRouter = [&](const CommandId& Id, APanDepotActor* D) { Session.SendUnload(UnloadMsg{ Id, D->GetCore()->Config().Depot, Now }); }` ;
  - `SetEconomy(&Mirror)`.
- `Ecouteur` (`IClientListener`) :
  - `OnStrokeResult(R, Reserve)` → `Comp->ReceiveStrokeResult(R)` puis `Comp->ReceiveReserveFromHost(Reserve)` ;
  - `OnReserve(G)` → `Comp->ReceiveReserveFromHost(G)` ;
  - `OnLedgerRecord(Rec)` → `Comp->RefreshEconomy()` (achats : outils débloqués, modificateurs) ;
  - `OnReady()` → le joueur peut jouer ; `Comp->RefreshEconomy()`.
- Les événements d'hôte (`premier_m2`, `vente`, `joueur_arrive`...) arrivent sur `Bus` : le son (E0-9), la visière (E0-7) et P.É.N.É.L.O.P.E. (E0-6) s'y abonnent comme en solo.
- Rendu du masque (E0-2) : inchangé, il lit `Mask` (`TilesNear`, `TileRevision`, `CopyTexels`). Le total d'équipe à afficher est `Session.TeamCleanedCm2()` (celui de `Mask` ne compte que ce que ce joueur a rejoué).

### Ce que la version provisoire peut perdre

Dans `APanCleaningNet` et `APanPlayerController` (commit de `main` au 5 décembre) : `MulticastStroke`, `HostSendSnapshot` / `ClientReceiveTile` / `ClientSnapshotDone` et leur RLE, `ServerCleanStroke`, `ServerEmptyReserve`, `ClientCleanResult`, `ServerRequestCleanSnapshot`, `ClientCleanTile`, `ClientCleanSnapshotDone`. Le rendu des deux fenêtres reste tel quel. `GetStateHash` peut garder son rôle pour le banc (`Mask.MaskHash()` ou l'empreinte par tuile).

## Carte de l'équipe (message 80, branché le 15 décembre 2026)

Déjà fait dans `APanCleaningNet` (voir `CARTE.md`) : `HostCores::ExportMapCoverage` donne l'état complet de `UPanMapSubsystem` à chaque joueur qui arrive ; `UPanMapSubsystem::CoverageSender` appelle `HostSession::BroadcastMapCoverage` toutes les 1,5 s ; chez le joueur, `OnMapCoverage` appelle `UPanMapSubsystem::ReceiveCoverage`. À compiler et essayer sur le PC (2 instances, `-RenderOffscreen` pour les essais automatiques) : la bande nettoyée par l'un apparaît sur la carte de l'autre en moins de 2 s, même loin de lui.

## Scénarios à refaire sur le PC (phase A du document réseau)

- 2 puis 4 instances sur le PC, `-PanNet`, avec `Net PktLag=75 PktLoss=1` puis `PktLag=150` : les mesures du README (délai d'affichage, confirmation, Kio/s reçus) doivent tenir sur le vrai canal.
- Un joueur arrive pendant que les autres nettoient : les traces apparaissent chez lui (capture vue hôte et vue client).
- Un joueur se téléporte (R6) loin, nettoie, revient ; un autre y va : les traces sont là.
- Les tests R1 à R9 ne régressent pas.

## Demande au lot E0-11 (CI)

`tools/ci/proprietaires.json` réserve à E0-10 le module `NetGameplay` et `tools/netgameplay/`. Le périmètre convenu avec le fil POC est `Coop` et `tools/coop/`. Proposition : dans l'entrée `E0-10`, remplacer `"modules": ["NetGameplay"]` par `["Coop"]`, `"dossiers"` par `["tools/coop/"]`, et ajouter `"branches": ["claude/project-thread-gu3nd2"]`. La branche passe déjà la CI sans ce changement : ses fichiers n'appartiennent qu'à un seul propriétaire (le fil POC, faute d'entrée).
