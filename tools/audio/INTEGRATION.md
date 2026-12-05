# Intégration du lot E0-9 (pour le fil POC, vague 3)

**Aucun fichier réservé n'est modifié.** Le lot n'ajoute que ses dossiers : `Public/Audio/`, `Private/Audio/`, `art/audio/`, `tools/audio/`, `PanselinosPOC/Data/Audio/`. Aucune dépendance de module nouvelle (`Engine` et `Json` sont déjà dans `PanselinosPOC.Build.cs`). Le code Unreal (`PanSoundComponent.h/.cpp`) n'a pas été compilé dans le cloud : à vérifier à la première compilation.

## 1. Importer les sons (éditeur fermé)

```
UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
    -run=pythonscript -script="C:/Dev/Panselinos/tools/audio/audio_integrate.py" -unattended
```

Crée `/Game/Audio/Ere0/` (effets) et `/Game/Audio/Ere0/Voix/` (voix), boucles réglées. Les `.wav` sont dans LFS : `git lfs pull` avant. À relancer chaque fois que `art/audio/manifest.json` change (nouvelles lignes de E0-6).

## 2. Demandes sur les fichiers réservés

**a. Personnage** (`MoonCharacter`, ou le personnage de la carte `VS_Ere0`) : ajouter le composant.

```cpp
// MoonCharacter.h
class UPanSoundComponent;
UPROPERTY(VisibleAnywhere, Category = "Son")
TObjectPtr<UPanSoundComponent> Sound;

// MoonCharacter.cpp
#include "Audio/PanSoundComponent.h"
Sound = CreateDefaultSubobject<UPanSoundComponent>(TEXT("Son"));
```

Le composant ne joue rien sur le personnage d'un autre joueur (`IsLocallyControlled`) ni sur un serveur dédié.

**b. Bus d'événements** (sous-système de E0-12) : abonner le composant du pion local, et le désabonner à la fin.

```cpp
Bus.Subscribe(&Character->Sound->GetEventSink());
// ...
Bus.Unsubscribe(&Character->Sound->GetEventSink());
```

Les événements `local` (outil, réserve...) doivent être publiés sur la machine du joueur dans la trame de l'appui, sinon les 50 ms du critère ne tiennent pas.

**c. Données embarquées** (`Config/DefaultGame.ini`, si ce n'est pas déjà fait pour tout `Data/`) : la table des voix est lue à l'exécution.

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsNonUFS=(Path="../Data")
```

Sans elle, P.É.N.É.L.O.P.E. reste muette dans un build packagé (bips seulement), et le journal le dit (`LogPanSound`).

**d. Coop (E0-10)** : appeler `Sound->SetLocalPlayerId(id)` quand l'identifiant stable du joueur est connu. En partie seule, ne rien faire.

## 3. Vérifier sur le PC

1. Compilation sans nouvel avertissement.
2. En jeu, `DebugEvent` (Blueprint ou console) : `outil_debut` avec Ref 1 à 4 (un outil), puis `outil_fin` ; `bip_radio` Ref 1 puis `penelope` avec la Ref d'une ligne de `Data/Audio/voix_penelope.json` (son `id`) ; `DebugPlayCue("bip_achat")`.
3. Marcher : un pas par foulée de ~1,1 m, un atterrissage après un saut ; rien en l'air.
4. Latence de l'outil : enregistrer l'écran et le son (ou `au.Debug.Sounds 1`) et compter les trames entre l'appui et le son ; critère < 50 ms.
5. Niveaux : régler à l'oreille les cibles de `CATEGORY_LUFS` (tools/audio/make_sfx.py) puis régénérer ; ne pas régler les volumes dans l'éditeur, sinon le critère ±1 dB ne se vérifie plus hors moteur.
