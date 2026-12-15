# Lot E0-22 : contrats et trésorerie du hub

*15 décembre 2026. Fait à la demande des lots E0-18 (QG évolutif) et E0-17 (équilibrage) : les achats « construire » du hub (dépôt avancé, vestiaire) et les 11 événements du QG n'étaient pas dans les contrats, donc ces deux achats ne se payaient pas. Sources : GDD v0.11 §3.9 (QG d'atterrissage, dépôts avancés posés par les joueurs, casiers, vestiaires), `tools/hq/INTEGRATION.md` (« Demandes aux autres lots »), `Data/Balance/hub_ere0.json` (coûts, E0-17). Tout ce que le GDD ne fixe pas est marqué **Proposition**.*

## Ce que fait le lot

| Où | Quoi |
|---|---|
| Contrats E0-0 (v1.2) | `TxKind::Build = 5` : achat **répétable** d'un bâtiment, `Target = BuildId = KeyToId(clé)`, `Quantity = 1`. Clés dans `kEra0BuildKeys` (`depot_avance`, `vestiaire`, celles de `Pan::Hq::BuildKindKey`). Identifiant `BuildId`. |
| Contrats E0-0 (v1.2) | Les 11 événements du QG au contrat 6, valeur = 89 + `HqEventType` (90 à 100), portée hôte, émetteur E0-18, noms de `HqEventName`. |
| Économie E0-4 | `LoadBuildCostsFromJson(hub_ere0.json)` ajoute les coûts au catalogue ; `Submit` accepte `TxKind::Build` (coût du catalogue, refus `UnknownTarget`, `InvalidQuantity`, `InsufficientFunds`). |
| Économie E0-4 | `Pan::Economy::HqTreasury` (`Economy/PanHqTreasury.h`) : la `IHqTreasury` du QG, branchée sur la Vérité, idempotente sur le `CommandId`. |
| QG E0-18 | `HqEventToGameEvent` et `HqEventRelay` : relais des événements du QG au bus de jeu. |
| Coop E0-10 | Message `Build` (10) et réponse `BuildResult` (83) ; instantané du QG `HqSnapshot` (84) avant « prêt » puis à tous quand le QG change ; `HostCores::Hq`, `HostCores::HqProbe`, `ClientCores::Hq`, `SubmitLocalBuild`, `SendBuild`. |
| CI E0-11 | Lot E0-22 déclaré dans `tools/ci/proprietaires.json` (dossier `tools/hub/`). |

## Choix (Proposition)

1. **Le coût débité est celui de la Vérité.** La commande `TxKind::Build` ne porte pas de montant : l'économie lit le coût dans `Data/Balance/hub_ere0.json`. Le QG lit encore le sien dans `Data/Hq/qg_ere0.json` pour ses propres contrôles ; si les deux diffèrent, la Vérité fait foi et `HqTreasury::CostMismatches()` compte l'écart (à journaliser par la colle). `tools/progsim/verifier_hub.py` refuse déjà cet écart en CI, et `test_hub` le vérifie aussi.
2. **Un bâtiment n'émet aucun événement d'économie.** Le QG émet `balise_posee` ou, à la construction, `module_construit` et `casier_attribue`. Un `achat` ou `achat_refuse` serait lu comme un nœud de la Matrice par le QG et la visière.
3. **Bâtiment gratuit refusé au chargement** : un achat répétable gratuit se répéterait sans fin.
4. **Empreinte du catalogue** : les bâtiments n'y entrent que s'il y en a. Un catalogue sans `hub_ere0.json` garde l'empreinte d'avant (sauvegardes, empreintes de référence de progsim, launch, coop, devmenu inchangées). Une sauvegarde d'avant le hub se charge comme un rééquilibrage (soldes gardés).
5. **Événements du QG numérotés 89 + type** : la colle relaie un `HqEvent` sans table, et rien n'est renuméroté.
6. **Coop** :
   - la balise se plante aux pieds du joueur (mur d'équipement d'E0-20) : l'hôte refuse (`OutOfReach`) une balise à plus de `HostConfig::ReachM` (4 m) de la dernière position connue du joueur. Le vestiaire n'a pas de contrôle de position ;
   - l'issue va au joueur après le registre et l'instantané du QG : quand il la lit, son portefeuille et sa copie du QG sont déjà à jour ;
   - l'hôte compare l'empreinte du QG toutes les 250 ms (`HqSnapshotPeriodMs`) et n'envoie l'instantané (1 à 2 Ko) que s'il a changé : quelques fois par minute en jeu ;
   - numéros : `Build = 10`, `BuildResult = 83`, `HqSnapshot = 84`. 9, 81 et 82 sont laissés à la PR 20 (coop à 8), qui prend déjà 9 et doit renuméroter 78 et 79 ;
   - `kProtocolVersion` reste à 1 : un vieux client ignore les types inconnus (le canal saute un message par sa longueur). Le passage des contrats à `kVersion = 2` (proposé à part) refuse de toute façon les clients d'avant.
7. **Reprise** : le journal du QG n'est pas sauvegardé, celui de l'économie l'est. Une commande de balise rejouée après une reprise ne redébite jamais ; le QG, s'il a perdu sa trace, revalide sur le terrain. Si l'instantané du QG sauvegardé contient déjà le dépôt, la balise est refusée en `TooClose` : pas de second dépôt.

## Tester

```
cmake -S tools/hub -B build/hub -DCMAKE_BUILD_TYPE=Release
cmake --build build/hub
ctest --test-dir build/hub --output-on-failure
```

`test_hub` (107 vérifications) : catalogue et fichiers refusés, `TxKind::Build` (répétable, rejoué, miroir, rejeu du registre, sauvegarde), trésorerie sous le vrai QG et vraies données, relais des événements, protocole, et une partie coop (hôte + 2 joueurs + joueur de l'hôte) : balise, rejeu, hors de portée, vestiaires jusqu'au refus, arrivée tardive, hôte sans QG. Aucune empreinte de référence ne change (contrats, QG, coop, launch, progsim, devmenu).

Voir `INTEGRATION.md` pour la colle Unreal.
