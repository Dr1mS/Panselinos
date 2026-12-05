# Intégration du lot E0-0 (pour le fil POC)

**Aucun fichier réservé n'est touché.** Ni `.uproject`, ni `Build.cs`, ni `Target.cs`, ni `Config/`, ni `Content/`, ni les classes du POC, ni `GroundPatch/`, `Sky/` ou `Shaders/Regolith/`. Le lot n'ajoute que des dossiers neufs : `Public/Contracts/`, `Private/Contracts/`, `tools/contracts/`, `docs/contrats/`. Pas de conflit attendu avec la coop à 2 ni le premier geste.

**Ce qui entre dans le module.** `Private/Contracts/PanContractsGeometry.cpp` sera compilé dans le module PanselinosPOC dès la fusion (UBT prend tous les .cpp du module ; `bUseUnity = false` déjà en place). Il ne dépend que de `GroundPatch/PanCubeSphere.h`, `GroundPatch/PanDetMath.h` et de `../GroundPatch/PanFloatModel.h` (lot B, en lecture seule). Aucune dépendance de module nouvelle.

**À vérifier sur le PC, une fois.**

1. Compilation du module sans nouvel avertissement (UE met l'ombrage de variables en erreur ; les en-têtes passent `-Wshadow -Wconversion -Werror` sous g++ et clang).
2. Empreinte MSVC : `powershell -ExecutionPolicy Bypass -File tools/contracts/check_msvc.ps1`. Les deux configurations (`/fp:precise`, `/fp:fast /arch:AVX2`) doivent afficher `empreinte géométrie cee10ebd9036a0cb` et `OK`.

**Puis.** Accepter les contrats (commentaire sur la PR ou message au lot E0-0) : ils deviennent la v1 figée de la vague 1.
