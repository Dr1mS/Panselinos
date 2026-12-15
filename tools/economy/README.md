# Lot E0-4 : économie et Matrice de Productivité

**Ce que fait le lot.** Vendre rapporte des Crédits Albédo ; la Matrice de Productivité, partagée par l'équipe, les dépense ; chaque achat change les outils. Le cœur est en C++17 pur (aucun en-tête Unreal, ni exception, ni RTTI, ni flottant), testé hors moteur. Il implémente `Pan::Contracts::IEconomyAuthority` (contrat 5 des contrats E0-0 v1, voir [docs/contrats/ere0.md](../../docs/contrats/ere0.md)).

Il part du GDD v0.10 : §3.2 (vente en Crédits Albédo, Matrice partagée tenue par le créateur), §3.5 règles 3 et 4 (trois monnaies, coûts et gains composés), §3.6 (économie globale tenue par le PC du créateur), §4.1 (la Vérité tient l'économie et la Matrice), §4.4 (transactions idempotentes journalisées). Ce que le GDD ne dit pas est marqué **Proposition** ci-dessous et dans le code.

**Branche.** `lot/e0-4-economie`, partie de `claude/project-thread-krksq5` (contrats E0-0, PR #1), vers `main` par PR. Le fil POC intègre.

## Fichiers

| Fichier | Contenu |
|---|---|
| `Public/Economy/PanEconomyCatalog.h` | Catalogue : ce que l'économie lit dans `Data/Balance/ere0.json` ; `LoadCatalogFromJson` |
| `Public/Economy/PanEconomyAuthority.h` | `EconomyAuthority` : la Vérité de l'économie (et son miroir client), sauvegarde |
| `Private/Economy/PanEconomyCatalog.cpp` | Chargeur : schéma `balance_ere0.schema.json` + règles de `check_balance.py`, en C++ |
| `Private/Economy/PanEconomyAuthority.cpp` | Ventes, achats, scans, certification, idempotence, vues, événements |
| `Private/Economy/PanEconomySave.cpp` | Sauvegarde binaire et chargement |
| `Private/Economy/PanJsonLite.h/.cpp` | Lecteur JSON minimal, privé au lot (entiers et texte seulement) |
| `tools/economy/test_economy.cpp` | Tests (critères du découpage) et empreinte de référence |
| `tools/economy/economie_catalogue.cpp` | Lit un fichier d'équilibrage comme le jeu le lira |
| `tools/economy/check_msvc.ps1` | Mêmes tests sous MSVC, sur le PC |

`Public/` et `Private/` désignent `PanselinosPOC/Source/PanselinosPOC/Public/` et `.../Private/`. Espace de noms : `Pan::Economy`. On inclut `"Economy/PanEconomyAuthority.h"`.

## Comment tester

```
cmake -S tools/economy -B build/economy -DCMAKE_BUILD_TYPE=Release
cmake --build build/economy
ctest --test-dir build/economy --output-on-failure
```

Tests : `economie` (tout le lot, affiche `empreinte économie 20ee6d3d10b15038` puis `OK` ; `706f480ecdc9f0fc` avant les contrats v2), `catalogue_exemple` (l'exemple des contrats se lit), et `catalogue_ere0` dès que E0-5 a écrit `PanselinosPOC/Data/Balance/ere0.json`. Vérifié le 5 décembre 2026 avec g++ 13 et clang 18, en C++17 et en C++20 (`-DPAN_CXX_STANDARD=20`, la norme d'Unreal 5), en Release et en Debug avec ASan et UBSan : même empreinte partout. Sous Windows : `powershell -ExecutionPolicy Bypass -File tools/economy/check_msvc.ps1` (même empreinte attendue ; le code n'a aucun flottant).

Pour E0-5 : `build/economy/economie_catalogue PanselinosPOC/Data/Balance/ere0.json` dit si le jeu acceptera le fichier, et liste les remarques (facteurs hors de ×2 à ×10, outil jamais disponible, nœud gratuit…).

## Critères du découpage

| Critère | Où c'est vérifié |
|---|---|
| 10 000 achats depuis 8 joueurs, doublons et désordre : 0 double dépense | `TestStress8Players` : 13 283 commandes distinctes dont 10 000 achats, 17 400 livraisons (30 % de renvois, ordre mélangé) ; chaque nœud acheté au plus une fois, dépense = somme des coûts des nœuds achetés, solde jamais négatif, un renvoi rend toujours la même issue |
| Rejouer le même journal donne le même solde à l'octet près | `ReplayLedger` dans `TestStress8Players` et `TestMirrorAndReplay` (même `StateHash`) ; miroir client par `ApplyReplicated` (même empreinte que l'hôte) |
| Un achat refusé ne change rien | `TestPurchases` (empreinte et registre inchangés) |
| Sauvegarde puis chargement à l'identique | `TestSaveLoad` : même empreinte, même sauvegarde à l'octet près, idempotence conservée ; fichier abîmé ou tronqué refusé sans rien changer |
| Aucune valeur d'équilibrage en dur | Prix, Points de Certification, Dossiers par scan, outils de départ, coûts, prérequis et effets viennent tous du catalogue ; les tests utilisent leur propre catalogue factice |

## Comment ça marche

**Le catalogue.** `LoadCatalogFromJson(texte, catalogue, erreurs)` lit `Data/Balance/ere0.json` (écrit par E0-5 seul). Il refuse ce que le schéma ou `check_balance.py` refuseraient : JSON mal formé, champ manquant ou inconnu (sauf les commentaires « _ »), nombre non entier ou hors bornes, `contracts_version` différente, outil inconnu ou en double, clé invalide ou en double, collision de `KeyToId`, prérequis inconnu, cycle, aucun nœud qui débloque l'autolaveuse. Il calcule une empreinte du catalogue (les commentaires n'y entrent pas).

**Les commandes.** Tout passe par `Submit(TxRequest)` sur la Vérité (hôte créateur) :

| Nature | Cible, quantité | Effet | Refus possibles |
|---|---|---|---|
| `Sale` | `ProductId`, grammes > 0 | Crédits = plancher((reste + g × prix au kg) / 1 000) | `UnknownTarget`, `InvalidQuantity` |
| `Purchase` | `MatrixNodeId`, 1 | Coût débité dans les trois monnaies ; effets appliqués | `UnknownTarget`, `AlreadyOwned`, `Locked`, `InsufficientFunds`, `InvalidQuantity` |
| `Scan` | `HeritageObjectId`, 1 | + `dossiers_per_scan` Dossiers Patrimoine | `UnknownTarget`, `AlreadyScanned`, `InvalidQuantity` |
| `Certification` | 0, cm² > 0 ; hôte seul | Points = plancher((reste + cm²) / `cm2_per_point`) | `NotAuthority` (venant d'un joueur), `UnknownTarget`, `InvalidQuantity` |

Une commande déjà vue (même `CommandId`) rend l'issue d'origine sans rien changer, qu'elle ait été acceptée ou refusée. Une commande refusée ne change rien et n'entre pas au registre. Sur un miroir client, `Submit` rend `NotAuthority`.

**Les vues.** `GetWallet`, `GetMatrix` (état de chaque nœud : verrouillé, disponible, acheté), `GetToolModifiers`, `IsToolUnlocked`, `IsMachineUnlocked` (autolaveuse : fin de la slice), et en plus `MissingFor(nœud)` (ce qui manque pour l'acheter, pour l'écran de la Matrice de E0-7) et `GetEffectiveToolSpec(outil)` (spécification du catalogue × modificateurs, pour E0-3 et E0-5).

**Les événements** (bus de E0-0, `SetEventSink`), émis par l'hôte à la première issue d'une commande, jamais pour un doublon : `vente` (Crédits reçus, `ProductId`), `achat` (Crédits dépensés, nœud), `achat_refuse` (`TxStatus`, nœud), `outil_debloque` (`ToolId`), `machine_debloquee` (`MachineId`). Le miroir client n'émet rien : E0-10 diffuse ceux de l'hôte. Le `scan` reste émis par E0-8, comme le prévoit la table des contrats.

**Le miroir client.** Chaque client garde une `EconomyAuthority` avec `bIsAuthority = false` et lui passe, dans l'ordre, chaque enregistrement accepté de l'hôte par `ApplyReplicated`. Le miroir recalcule l'issue avec son catalogue et refuse un enregistrement hors d'ordre ou dont la variation diffère (catalogue différent) : c'est le signal pour demander un instantané à l'hôte. L'instantané est la sauvegarde (`Save` côté hôte, `Load` côté client).

**La sauvegarde.** `Save()` rend un bloc binaire petit-boutiste, indépendant de la machine (format décrit en tête de `PanEconomySave.cpp`) : soldes, reports, nœuds achetés, objets scannés, registre complet, issues récentes par joueur, empreintes du catalogue et de l'état, somme de contrôle. `Load()` refuse un fichier abîmé, tronqué, d'une autre version, ou dont l'empreinte ne correspond pas, sans rien changer. Si `Data/Balance/` a changé depuis (rééquilibrage après playtest), le chargement garde les soldes et relit les effets des nœuds achetés dans le nouveau catalogue, et le signale (`bCatalogChanged`).

## Décisions prises par le lot (Proposition, réversibles)

1. **Rien ne se perd à la vente.** Le schéma laissait le choix à E0-4 : le reste d'une vente (en milli-Crédits) est reporté sur la vente suivante du même produit, à l'échelle de l'équipe. Sur toute une partie, Crédits reçus = plancher(grammes vendus × prix / 1 000), exactement. Même règle pour les Points de Certification (reste en cm²).
2. **Points de Certification émis par l'hôte.** Seul l'hôte (canal `kNoPlayer`, séquence tenue par l'économie et sauvegardée) soumet `Certification`, par `CertifyCleanedArea(cm², instant)`. Un joueur qui en soumet une reçoit `NotAuthority`. Sans section `certification` dans le fichier, aucun point n'est émis.
3. **Une commande refusée garde son issue.** Pour réessayer un achat refusé (fonds insuffisants), le client envoie une nouvelle séquence. Sinon un renvoi réseau tardif pourrait acheter deux fois.
4. **Fenêtre d'idempotence de 65 536 séquences par joueur** (`kDefaultDedupWindow`). Au-delà, une commande oubliée est refusée en `StaleSequence`, jamais rejouée. La séquence 0 est refusée en `StaleSequence` (elle n'existe pas).
5. **Modificateurs composés dans l'ordre du catalogue,** pas dans l'ordre d'achat : la troncature au millième de `ComposePermil` ne dépend ainsi ni de l'ordre des achats ni d'un chargement (2 000 ‰ puis 3 333 ‰ donnent 6 666 ‰ dans les deux ordres).
6. **Scan sans E0-8.** Tant que E0-8 n'a pas donné la liste des objets (`SetHeritageObjects`), tout identifiant non nul est scannable une fois ; ensuite, seuls les objets de la liste.
7. **Lecteur JSON maison,** privé au lot, plutôt que `FJsonObject` d'Unreal : le chargeur reste testable hors moteur et donne le même résultat partout. Il refuse les nombres à virgule ou en notation exponentielle là où un entier est attendu.
8. **Remarques non bloquantes** sur le catalogue (tirées du GDD §3.5 règle 4 et §3.4.1) : facteur hors de ×2 à ×10, outil jamais disponible, aucun outil au départ, nœud gratuit, pas de certification, scan sans Dossier. Elles ne refusent pas le fichier ; c'est à E0-5 de trancher.

## Ce que le lot attend des autres

- **E0-5 (simulateur, `Data/Balance/`).** Écrire `Data/Balance/ere0.json` au format des contrats ; le test `catalogue_ere0` se branche tout seul dès qu'il existe. Le simulateur peut utiliser `EconomyAuthority` directement à la place d'un bouchon (lier `tools/economy` ou ses quatre `.cpp`). Remarque : la règle 4 du GDD (« coûts ×1,15 à ×1,5 par palier ») suppose des paliers répétables ; le schéma v1 n'en a pas, donc chaque palier est un nœud distinct avec son prérequis.
- **E0-3 (dépôt).** Une vente au dépôt est une commande `Sale` sur le canal « transactions » du joueur qui dépose (son `CommandId`), cible `ProductId::RawDust`, quantité = grammes de la réserve, que l'hôte soumet après avoir vérifié la réserve. Ainsi un renvoi ne vend pas deux fois. Les modificateurs d'outils se lisent par `GetToolModifiers` ou `GetEffectiveToolSpec`.
- **E0-1 / colle de l'hôte.** Cumuler les `CleanedCm2` acceptés et appeler `CertifyCleanedArea` par lots (**Proposition** : toutes les 10 s, ou à chaque palier de surface), pas à chaque passage : chaque appel accepté prend une ligne au registre et dans la sauvegarde.
- **E0-8 (Base Tranquillité).** Donner la liste des objets scannables (`SetHeritageObjects`, depuis `IHeritageQuery::GetObjects`) et soumettre une commande `Scan` par objet ; émettre l'événement `scan` avec la variation rendue.
- **E0-7 (visière).** Lire `GetWallet`, `GetMatrix`, `MissingFor` ; envoyer des commandes `Purchase`, jamais appeler l'économie en direct.
- **E0-10 (coop).** Transporter les `TxRequest` vers l'hôte, les `TxRecord` acceptés vers chaque miroir dans l'ordre du registre, et la sauvegarde comme instantané pour un joueur qui arrive ou un miroir désynchronisé.
- **E0-11 (CI).** Ajouter `tools/economy/` au CMake racine. Dossiers du lot pour `tools/ci/proprietaires.json` : `PanselinosPOC/Source/PanselinosPOC/Public/Economy/`, `PanselinosPOC/Source/PanselinosPOC/Private/Economy/`, `tools/economy/`.
- **Le fil POC.** Voir [INTEGRATION.md](INTEGRATION.md).

## Journal

- **5 décembre 2026** : première version, contre les contrats E0-0 v1. Empreinte de référence `706f480ecdc9f0fc` (g++ 13, clang 18). Une modification voulue de la sémantique change cette empreinte : la mettre à jour dans `test_economy.cpp` et ici.
- **15 décembre 2026** (lot E0-22) : contrats v2 (`kVersion = 2`, hachée dans l'empreinte du catalogue) et `TxKind::Build`. Nouvelle empreinte `20ee6d3d10b15038` (g++ 13, clang 18 en C++20 et en fast-math).
