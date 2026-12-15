# Lot E0-16 : intégration (fil POC, vague 3) et suites

Le cœur est en C++17 pur, testé hors moteur dans le cloud. Rien n'a été compilé sous Unreal ni sous MSVC : à faire sur le PC, essais automatiques avec `-RenderOffscreen`.

## 1. Compiler

- Les fichiers `Public/Launch/` et `Private/Launch/` sont dans le module `PanselinosPOC` : aucun changement de `Build.cs`.
- `PanLaunchBalance.cpp` inclut `../Economy/PanJsonLite.h` (lecteur JSON du lot E0-4, même module, lecture seule).
- MSVC : `cmake -S tools/launch -B build/launch -G "Visual Studio 17 2022"` puis `ctest -C Release` ; l'empreinte attendue est `launch=9c45fc14d1e3b94b` (`tools/launch/empreintes_reference.json`), en `/fp:precise` et en `-DPAN_FAST_FP=ON`.

## 2. Décisions à prendre à l'intégration

1. **`Pan::Contracts::kVersion`** : **fait le 15 décembre 2026 (lot E0-22, contrats v2)**. Pour mémoire : les contrats v1.1 sont des ajouts ; la règle dit d'incrémenter. Passer à 2 demande de changer `contracts_version` dans `Data/Balance/ere0.json` (E0-5, PR 22) et dans `Data/Launch/ere0.json`, et met à jour la poignée de main de la coop, les sauvegardes d'économie et des empreintes. Proposition : le faire au moment où la PR 22 et ce lot sont intégrés ensemble.
2. **Branches et carte des lots** : ce lot touche, en commits séparés, des fichiers d'E0-0 (contrats), E0-3 (dépôt), E0-4 (économie) et E0-11 (carte). `check_proprietaires.py` les signalera sur la branche du lot ; c'est la « petite évolution des contrats E0-0 et du dépôt E0-3 » prévue par le plan. Le fil POC peut tout intégrer.

## 3. Colle Unreal (hôte)

1. Lire `PanselinosPOC/Data/Launch/ere0.json` au même endroit que `Data/Balance/ere0.json` (`ParseLaunchBalance`), une seule fois.
2. Le dépôt du QG passe en mode silo : `DepotConfig::bSellOnUnload = false` dans `APanDepotActor` (ou une propriété de l'acteur). Le reste de `HostUnload` ne change pas ; `UnloadResult::SoldG` et `ExpectedCredits` valent 0.
3. Un acteur `APanLaunchPadActor` (à créer), posé à côté de la trémie, tient un `Pan::Launch::LaunchPad` sur l'hôte :
   - `PadConfig::Pad = KeyToId("pas_de_tir_<lieu>")`, `Channel` unique dans la partie (0 pour le QG, puis 1, 2… pour les dépôts avancés d'E0-18), `Position` en lune-fixe ;
   - `Tick(maintenant, *DepotCore, *Economy, Bus)` **à chaque image** sur l'hôte, après les vidages de l'image : le moment « pleine » est celui de l'image où la dernière poussière est arrivée ;
   - `View()` répliquée aux clients (structure répliquée : phase, fusée, charge, jauge, début et fin de phase, silo, engorgement, vols en cours). Les clients interpolent la jauge et la trajectoire entre deux mises à jour ;
   - sauvegarde : `Save()` / `Restore()` avec la sauvegarde de l'économie. Ordre conseillé : sauver le pas de tir **après** l'économie ; une vente rejouée est idempotente.
4. Les 4 nouveaux événements sont de portée « hôte » : la coop (E0-10) les diffuse déjà comme les autres (`EventScope::Host`).

## 4. Ce que les autres lots en font

| Lot | À faire |
|---|---|
| E0-17 équilibrage | **Fait (15 déc.)** : charges 250 g / 10 / 25 / 40 kg, nœuds à 150 / 2 000 / 8 000 CA dans `Data/Balance/ere0.json`, joueur seul payé vers 4 min 30 au simulateur, empreinte `launch` 372fadc4fdf2a09f, puis 9c45fc14d1e3b94b avec l'arbre d'améliorations enrichi. À refaire après tout changement de la Matrice. |
| E0-18 QG évolutif | Un pas de tir par dépôt avancé, `Channel` distinct ; second pas de tir du QG = second `LaunchPad` sur le même silo. |
| E0-20 visière | Livraison en route (`InFlight`, `ArrivalMs`), jauge de la fusée, silo engorgé ; repère de la fusée en vol sur la boussole. Le toast « vente » existant part à l'arrivée (`vente` est émis par la Vérité à la livraison). |
| E0-21 art et son | Fusée par type (`PadView::Rocket`), jauge sur la coque, trémie qui coule pendant `Loading`, compte à rebours, décollage et traînée vers la Terre (point fixe du ciel), éclat sur la Terre à `fusee_livree`, sons de décollage et de livraison. |
| E0-6 P.É.N.É.L.O.P.E. | Répliques sur `fusee_decolle` (la première), `fusee_livree`, `silo_engorge` (« la logistique ne suit plus ») ; l'objectif « premier vidage » (`depot_vide`) ne change pas. |
| E0-4 économie | Rien de plus : une vente sous un canal machine est une vente ordinaire ; `vente` porte `Player = MachineChannel(n)` (événement d'équipe). |
