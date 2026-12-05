# Lot E0-0 : contrats d'interface de l'ère 0

**Ce que fait le lot.** Il fige les types que les lots de la slice de l'ère 0 s'échangent (repère et cellules, passage d'outil, résultat de nettoyage, outils et modificateurs, transactions et Matrice, événements, zones interdites, vues), pour que les 8 lots de la vague 1 avancent en parallèle. Rien de visible en jeu. Le détail est dans [ere0.md](ere0.md).

**Branche.** `claude/project-thread-krksq5` (branche imposée au fil cloud du lot E0-0), vers `main` par PR. Le fil POC intègre.

**Comment tester.**

```
cmake -S tools/contracts -B build/contracts -DCMAKE_BUILD_TYPE=Release
cmake --build build/contracts
ctest --test-dir build/contracts --output-on-failure
```

Deux tests : `contrats` (en-têtes autonomes, types, faux de chaque interface, empreinte de la géométrie) et `schema_equilibrage` (l'exemple de `Data/Balance/` respecte le schéma).

**Ce que le lot attend des autres.**

- Le fil POC : relire et accepter les contrats avant la vague 1, et lancer `tools/contracts/check_msvc.ps1` sur le PC (voir [INTEGRATION.md](INTEGRATION.md)).
- E0-11 : reprendre la liste des dossiers du lot E0-0 dans `tools/ci/proprietaires.json`, et ajouter `tools/contracts/` au CMake racine.
- Tous les lots : inclure `"Contracts/PanContracts.h"`, ne jamais modifier `Public/Contracts/` ni `Private/Contracts/` ; demander un changement au lot E0-0.
