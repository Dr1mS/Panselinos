# Intégration du lot E0-4 (pour le fil POC)

**Aucun fichier réservé n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/`, `Shaders/Regolith/`, ni les contrats. Le lot n'ajoute que des dossiers neufs : `Public/Economy/`, `Private/Economy/`, `tools/economy/`.

**Ce qui entre dans le module.** Les quatre `.cpp` de `Private/Economy/` seront compilés dans le module PanselinosPOC dès la fusion (UBT prend tous les `.cpp` du module). Ils n'incluent que la bibliothèque standard et `Contracts/PanContracts.h`. Pas de nouvelle dépendance de module, pas d'exception ni de RTTI (compilés et testés en `-fno-exceptions -fno-rtti`), pas de flottant. Testés en C++17 et en C++20.

**Pas de colle Unreal dans ce lot.** La découpe le classe « cloud » : la colle (qui possède l'`EconomyAuthority`, la charge, la sauvegarde et la réplique) revient à E0-10 et E0-12. Pour mémoire, le chargement côté Unreal tient en quelques lignes :

```cpp
FString Text;
FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Balance/ere0.json")));
Pan::Economy::EconomyCatalog Catalog;
std::vector<std::string> Errors;
if (!Pan::Economy::LoadCatalogFromJson(std::string(TCHAR_TO_UTF8(*Text)), Catalog, Errors)) { /* journaliser Errors */ }
```

`Data/Balance/` doit être embarqué dans le build packagé (par exemple `DirectoriesToAlwaysStageAsNonUFS` dans `DefaultGame.ini`, fichier réservé : à faire par le fil POC avec E0-5).

**À vérifier sur le PC, une fois.**

1. Compilation du module sans nouvel avertissement.
2. `powershell -ExecutionPolicy Bypass -File tools/economy/check_msvc.ps1` : doit afficher `empreinte économie 20ee6d3d10b15038` et `OK`.
