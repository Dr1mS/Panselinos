# Intégration du lot E0-11 (pour le fil POC)

**Aucun fichier réservé n'est touché.** Le lot n'ajoute que ses dossiers : `.github/workflows/`, `tools/CMakeLists.txt`, `tools/ci/`, `tools/playtest/`, `docs/playtest/`, `Public/Telemetry/`, `Private/Telemetry/`.

## Demandes au fil POC

1. **Modules Slate et SlateCore** dans `PanselinosPOC.Build.cs` : la télémétrie compte les touches par un préprocesseur d'entrée Slate (`IInputProcessor`), qui ne demande aucune modification des classes du POC. Correctif proposé :

   ```csharp
   PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
   ```

   Sans lui, `Private/Telemetry/PanTelemetrySubsystem.cpp` ne se lie pas. Si le fil POC préfère ne pas l'ajouter maintenant, il peut fusionner le lot sans ce fichier et son en-tête : le cœur (`PanTelemetry.h/.cpp`) n'a besoin de rien.

2. **`.gitignore`** : ajouter `/build/` (dossiers de build CMake des tests hors moteur, que `tools/contracts/check_msvc.ps1` crée aussi) et `__pycache__/`.

3. **Empreinte du patch de sol.** Le README du lot B cite `HASH apollo11_seed42=a3bfe66b8ad94e25`, l'empreinte de la v1. Depuis la v2 (commit 55c8137), g++ 13, clang 18 et clang fast-math donnent tous `e6a889166cc1d29a`, que la CI prend pour référence. À revérifier sous MSVC : `tools\ci\pc\build_pc.ps1 -Etapes msvc` (compare aussi les contrats E0-0 et tout lot qui publie une empreinte).

4. **Script PC, première exécution.** `powershell -ExecutionPolicy Bypass -File tools\ci\pc\build_pc.ps1` : tests MSVC (`/fp:precise` puis `/fp:fast /arch:AVX2`), build packagé chronométré (gate J0 : moins de 60 min), tests d'automatisation filtrés sur « Pan ». Tout va dans `C:\Dev\PanselinosCI\<date>\`, hors du dépôt, car le build contient l'asset du jeton Cesium et les journaux peuvent contenir des URL avec le jeton ; le script cherche les secrets dans ces journaux. Il n'a pas pu être testé dans le cloud : me renvoyer la sortie en cas d'erreur.

5. **Test du régolithe instable.** `tools/regolith/test_regolith.py` compare deux `manifest.json`, qui contiennent la durée de génération (`build_seconds`) : la première CI a échoué une fois sur trois pour 0,1 s d'écart. La CI passe par `tools/ci/run_regolithe.py`, qui fige cette durée. Correctif durable proposé : retirer `build_seconds` des manifestes avant de les comparer dans `test_determinism()`.

6. **Branche par défaut protégée (facultatif).** Une fois la CI verte une première fois, exiger les trois jobs avant de fusionner dans `main` (Settings > Branches). Cela ne s'impose pas aux poussées directes du fil POC si la règle les autorise.

## Pour E0-12 (mode de jeu de la slice)

```cpp
#include "Telemetry/PanTelemetrySubsystem.h"

// Au lancement de la partie, quand le PlayerId local est connu :
UPanTelemetrySubsystem* Telemetry = GetGameInstance()->GetSubsystem<UPanTelemetrySubsystem>();
Telemetry->StartSession(CleSession, TEXT("VS_Ere0"), JoueurLocal, bEstHote, NombreDeJoueurs);
if (Pan::Contracts::IGameEventSink* Sink = Telemetry->GetEventSink())
{
	BusEre0.Subscribe(Sink);  // le bus du contrat 6
}
// À la fin de la partie (sinon Deinitialize s'en charge) :
BusEre0.Unsubscribe(Telemetry->GetEventSink());
Telemetry->EndSession();
```

`CleSession` doit être la même sur toutes les machines (par exemple la graine de `session_debut` et l'heure de l'hôte) : le rapport rassemble les journaux d'une partie par cette clé. Le puits reste valide jusqu'à la fin de l'instance de jeu ; il faut le désabonner du bus avant que le bus ne disparaisse si le bus vit plus longtemps. En PIE à plusieurs clients dans un même processus, le préprocesseur Slate voit les touches de toutes les fenêtres : les comptes de touches ne valent qu'en jeu packagé ou en processus séparés.

## À vérifier sur le PC, une fois

1. Compilation du module sans nouvel avertissement (le cœur passe `-Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror` sous g++ et clang).
2. Une partie lancée avec la télémétrie écrit `PanselinosPOC/Saved/Telemetry/session_*.jsonl`, et `python -I tools/playtest/rapport_session.py <journal>` le relit.
