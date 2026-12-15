# Intégration du lot E0-18 (pour le fil POC, vague 3 du hub)

**Aucun fichier réservé n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni les contrats. Le lot n'ajoute que des dossiers neufs : `Public|Private/Hq/`, `PanselinosPOC/Data/Hq/`, `tools/hq/`, plus sa ligne dans `tools/ci/proprietaires.json`. Il lit sans les modifier `Contracts/`, `GroundPatch/PanDetMath.h` et `../GroundPatch/PanFloatModel.h`.

Le cœur est du C++17 pur, sans Unreal ; pas de colle dans ce lot. Tous les `.cpp` de `Private/Hq/` entrent dans le module tels quels.

## Étapes sur le PC

1. **Empreinte MSVC** : `powershell -ExecutionPolicy Bypass -File tools/hq/check_msvc.ps1`. Les deux configurations doivent afficher `EMPREINTE etat=d5a3c6b300039807`, `EMPREINTE evenements=6e15e176fb7f5b38` et `OK`.
2. **Données** : livrer `Data/Hq/qg_ere0.json` comme les autres dossiers de `Data/` (même règle d'empaquetage que `Data/Balance/`).
3. **Brancher dans `UPanEra0Subsystem`** (hôte et solo) :
   - charger `qg_ere0.json` avec `Pan::Hq::LoadHqData`, créer un `Pan::Hq::HqAuthority` avec un relais d'événements (`Pan::Hq::HqEventRelay`, lot E0-22) ;
   - au début de partie : `AddHq(Data.HqKeyText, position du dépôt d'E0-3, KeyToId("depot_tranquillite"), maintenant)`. L'origine du QG est le dépôt : la trémie y est, le reste du plan s'oriente sur le nord local ;
   - événement `achat` (E0-4, Ref = nœud) : `OnMatrixPurchase(Ref, Player, TimeMs)` ;
   - événement `joueur_arrive` (E0-10) : `OnPlayerJoined(joueur, maintenant)` ;
   - à chaque image : `Tick(maintenant, Probe)`, avec `Pan::Hq::MaskFootprintProbe Probe(tuiles du masque d'E0-1)` (les tuiles que tient `APanCleaningNet` sur l'hôte).
4. **Outils livrés à l'atterrissage** : là où E0-3 décide qu'un outil est disponible, ajouter `&& Hq.IsNodeDelivered(KeyToId(ToolKey(outil)))` (et pour l'autolaveuse, `KeyToId("autolaveuse")`). Sans ce branchement, l'outil sert dès l'achat et la capsule n'est qu'un spectacle.
5. **Réplication (E0-10)** : fait par la coop depuis le lot E0-22 (`HostCores::Hq`, `ClientCores::Hq`, message `HqSnapshot`). Pour mémoire : envoyer `WriteSnapshot` aux clients à leur arrivée et chaque fois que `StateHash()` change (1 à 2 Ko ; rare : quelques fois par minute au plus). Le client fait `ApplySnapshot` sur sa propre `HqAuthority` (mêmes données) et lit les mêmes vues. Les positions sont calculées en mode flottant strict : le même plan sur chaque PC.
6. **Sauvegarde** : `WriteSnapshot` dans la sauvegarde de partie, `ApplySnapshot` au chargement. Le journal des commandes (rejeu) n'y est pas : après un chargement, les clients repartent de nouvelles séquences.
7. **Rendu provisoire** (en attendant E0-21), par un acteur de l'hôte et des clients qui lit `Sites()`, `Capsules()`, `ForwardDepots()` :
   - module `Built` : un volume du rayon de l'emplacement, orienté selon `HeadingDeg` ; `Reserved` : contour fantôme au sol (et la part propre `LastCleanPermil` à l'écran) ;
   - capsule `Descending` : à `LandAt + Up × CapsuleAltitudeM(cap, maintenant)`, avec une traînée ; `Landed` : coque sur l'aire ;
   - lumières allumées la nuit si `HasNightLights(site)` ; casiers aux noms des joueurs si `HasVisibleLockers(site)`.
8. **Essai en jeu** : toujours avec `-RenderOffscreen` (aucune fenêtre ne s'ouvre). Vérifier : achat de la balayette → capsule visible → contour du hall → nettoyage → hall posé et état Préfabriqué.

## Demandes aux autres lots

| Lot | Demande |
|---|---|
| E0-0 (contrats) | **Fait (15 déc., lot E0-22, contrats v1.2)** : `TxKind::Build`, `kEra0BuildKeys`, événements 90 à 100 ; relais `HqEventRelay`. Demande d'origine : contrat 5 : une nature `TxKind::Build = 5` (Target = `KeyToId(BuildKindKey)`, Quantity = 1, **répétable**, coût lu dans `Data/Balance/`), pour débiter balises et vestiaires. Contrat 6 : les 11 événements du QG, sous les noms de `HqEventName` (`qg_etape`, `capsule_en_attente`, `capsule_descend`, `capsule_posee`, `livraison`, `emplacement_a_nettoyer`, `module_construit`, `balise_posee`, `depot_avance_ouvert`, `casier_attribue`, `agence_complete`), à partir de 90 par exemple. Le test vérifie qu'aucun de ces noms n'est déjà pris. |
| E0-4 (économie) | **Fait (15 déc., lot E0-22)** : `Pan::Economy::HqTreasury` (`Economy/PanHqTreasury.h`), coûts lus dans `Data/Balance/hub_ere0.json` ; coop : `HostCores::Hq` (voir `tools/hub/INTEGRATION.md`). Demande d'origine : une `IHqTreasury` branchée sur `TxKind::Build`, idempotente sur le `CommandId`. En attendant, une trésorerie de test (menu F7) suffit pour essayer balises et vestiaires. |
| E0-16 (fusée et silo) | La trémie et le pas de tir du QG sont aux emplacements `tremie` (origine) et `pas_de_tir` (15 m au nord). Chaque dépôt avancé ouvert (`GetSalePoints`) a sa trémie et son petit pas de tir à `Where`, sous l'identifiant `ForwardDepotId(rang)`. |
| E0-17 (équilibrage) | **Fait (15 déc.)** : coûts dans `Data/Balance/hub_ere0.json` (dépôt avancé 2 000 CA, vestiaire 1 500 CA), emplacements en 35 à 62 s, atelier à 6 m. |
| E0-19 (carte et globe) | Points de vente et capsules en vol : `GetSalePoints`, `Capsules()`. |
| E0-20 (visière du hub) | Boussole : `GetSalePoints` (QG et dépôts) et capsules en approche. Mur d'équipement : boutons « Poser une balise ici » (position des pieds du joueur, aucune nouvelle touche) et « Vestiaire ». Message « Votre agence est complète. » sur `agence_complete`. |
| E0-21 (art et son) | Coques de capsule qui deviennent les modules (hall, salle du globe, atelier, garage, vestiaire), contour fantôme, traînée de descente, lumières, hologramme du PDG au garage ; sons de descente et de contact. |
| E0-6 (P.É.N.É.L.O.P.E.) | Répliques proposées dans `README.md`. |
