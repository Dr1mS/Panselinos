# Intégration du lot E0-22 (pour le fil POC, avec la vague 3 du hub)

Aucun fichier réservé n'est touché (ni `.uproject`, ni `Build.cs`, ni `Config/`, ni `Content/`). Les cœurs sont du C++17 pur ; le nouveau `.cpp` (`Private/Economy/PanHqTreasury.cpp`) entre dans le module tel quel.

## Étapes sur le PC

1. **MSVC** : relancer `tools/economy/check_msvc.ps1`, `tools/hq/check_msvc.ps1` et `tools/coop/check_msvc.ps1` ; les empreintes ne changent pas.
2. **Charger les coûts des bâtiments** là où l'économie lit `Data/Balance/ere0.json` (hôte et clients, même catalogue partout) :
   ```cpp
   Pan::Economy::LoadCatalogFromJson(TexteEre0, Catalogue, Erreurs);
   Pan::Economy::LoadBuildCostsFromJson(TexteHub /* Data/Balance/hub_ere0.json */, Catalogue, Erreurs);
   ```
   Sans le second appel, tout achat de bâtiment est refusé (`UnknownTarget`).
3. **Hôte (`UPanEra0Subsystem`)** :
   - créer le QG avec un relais au bus : `Pan::Hq::HqEventRelay Relais(&Bus); Pan::Hq::HqAuthority Hq(DonneesQg, &Relais);` (remplace le relais provisoire de `tools/hq/INTEGRATION.md` §3) ;
   - donner le QG à la coop : `HostCores::Hq = &Hq; HostCores::HqProbe = &Sonde;` (`Pan::Hq::MaskFootprintProbe` sur le masque de l'hôte) ;
   - mur d'équipement (E0-20) du joueur de l'hôte : `HostSession::SubmitLocalBuild(BuildMsg)`, `Id = { joueur, HostSession::NextTxSeq(joueur) }`, `Kind = 1` (balise, `Where` = pieds du joueur) ou `2` (vestiaire, `Hq` = QG du mur) ;
   - `HqAuthority::Tick` reste à la colle, à chaque image (inchangé).
4. **Client** :
   - `ClientCores::Hq` = une `HqAuthority` locale (mêmes données, sans relais) : les instantanés de l'hôte y sont appliqués ; rendu, carte (E0-19) et boussole (E0-20) lisent ses vues ;
   - mur d'équipement : `ClientSession::SendBuild(BuildMsg)` avec `Id.Seq = AllocateTxSeq()` ; l'issue arrive par `IClientListener::OnBuildResult` (statut `BuildStatusWire`, et `Tx` = `TxStatus` si la Vérité a refusé) ;
   - textes de refus (E0-20 / E0-23) : `NotClean` (sol pas assez propre sous la balise, `MeasuredPermil`), `TooClose` (`NearestM`), `Locked` (pas avant l'état Base), `OutOfReach`, `Refused` + `InsufficientFunds`, `NoSlot` (plus de place pour un vestiaire).
5. **Journal** : à la fin d'une partie, écrire `HqTreasury::CostMismatches()` s'il n'est pas nul (coûts de `Data/Hq/` et `Data/Balance/` différents).
6. **Essai en jeu** (toujours avec `-RenderOffscreen`) : 2 instances ; le client plante une balise à 400 m du QG sur du propre → débit visible chez les deux, capsule chez les deux ; même balise renvoyée → aucun second débit.

## Ce que les autres lots en font

| Lot | À faire |
|---|---|
| E0-18 QG | Rien : `IHqTreasury` est servie. La ligne E0-0 et E0-4 de ses demandes est faite. |
| E0-20 visière | Boutons du mur → `BuildMsg` ; message selon `BuildResultMsg`. |
| E0-23 / E0-6 récit | Les 11 noms d'événements du QG sont au contrat 6 : `Data/Narrative/ere0.json` peut s'y abonner. |
| E0-17 équilibrage | Garder `hub_ere0.json` et `Data/Hq/qg_ere0.json` d'accord (`verifier_hub.py`) ; à terme, le QG pourra lire ses coûts dans le catalogue de l'économie. |
| E0-10 coop / PR 20 | 9, 81 et 82 restent libres pour la PR 20. |
