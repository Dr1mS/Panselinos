# Intégration du creusé dans le POC

Pour le fil POC. Rien n'est compilé dans Unreal depuis le cloud.

## 1. Masque (E0-1) : la brosse en quarts

Dans `APanCleaningNet::BeginPlay`, avant de créer l'autorité :

```cpp
Cfg.QuartersPerPass[int(Pan::Contracts::ToolId::Toothbrush)] = uint8(Balance.QuartersPerPass[0]); // 1 en ère 0
```

Tant que ce n'est pas fait, tout reste comme avant (couche entière en un passage). **Toutes les machines** doivent avoir la même valeur (elle entre dans l'état partagé). Revérifier les empreintes d'E0-1 sous MSVC (`tools/cleanliness/check_msvc.ps1`) : `masque=0614e9f316d6e76c` (inchangée) et la nouvelle `passages=fd38d6f79ce3d171`.

## 2. Tête d'outil (E0-3) : 4 passages par rang

`PlayerTools` règle déjà `Params.PassesPerRow = Balance().PassesPerRow(Tool)` (4 pour la brosse si `layer_quarters_per_pass` vaut 1). À décider avec Adrien et le lot E0-5 (voir la PR) :

- **recommandé** : `Data/Balance/ere0.json`, brosse `"head_speed_mm_s": 400, "layer_quarters_per_pass": 1` -> même débit que le GDD (0,002 m²/s) ;
- sinon `head_speed_mm_s` reste à 100 et la brosse est 4 fois plus lente.

`Data/Balance/` appartient à E0-5, et `PanEconomyCatalog::CheckFields` (E0-4) refuse les champs inconnus : y ajouter `layer_quarters_per_pass` ; le vérificateur de `tools/progsim` attend 100 mm/s pour la brosse.

## 3. Les trois appels du sous-système

`UPanCleanFeelSubsystem` (créé tout seul sur chaque machine qui affiche) :

| Où (POC) | Appel |
|---|---|
| Après création de l'autorité (`APanCleaningNet::BeginPlay`) | `Sub->SetMask(State.Get()); Sub->SetQuartersPerPass(ToolId::Toothbrush, 1); Sub->SetLocalPlayer(MonId);` |
| Juste avant d'envoyer un passage du joueur local (client coop E0-10 ; sur l'hôte, avant `HostSession::SubmitLocalStroke`) | `Sub->OnLocalStroke(Stroke);` |
| `IClientListener::OnStrokeReplayed(Repl, Local)` (passage rejoué, le sien ou celui d'un autre) ; sur l'hôte, après chaque passage appliqué | `Sub->OnStrokeConfirmed(Repl.Stroke, Local);` |
| `IClientListener::OnStrokeResult(Result, …)` avec `!Result.IsAccepted()` | `Sub->OnStrokeRejected(Result.Stroke);` |
| Chaque trame, depuis le composant d'outil | `Sub->SetPlayerState(Outil, bActionTenue, ReserveG, CapaciteG, TotalNettoyeCm2);` |

Le son (E0-9) lit `GetContactFeel()` : `Grit` et `Smooth` = volumes des deux couches de frottement, `ReserveTicks` tics à jouer, `bSquareMeter` bip, `Rumble` vibration.

## 4. Matériau

Dans `tools/regolith_integrate.py` (fichier du POC) :

```python
sys.path.insert(0, os.path.join(ROOT, "tools", "cleanfeel"))
import cleanfeel_integrate as cf
# make_mpc() :
mpc.set_editor_property("vector_parameters", [...existants...] + cf.MPC_VECTORS)
mpc.set_editor_property("scalar_parameters", [...existants...] + cf.mpc_scalars(scalar))
# fin de make_material(), après la connexion inside -> custom.CleanMask :
cf.wire(mat, mpc, node, connect, collection, window_uv, custom, inside)
```

`wire` crée `/Game/CleanFeel/T_CleanFeel` et `M_Grain`, remplace l'entrée `CleanMask` du nœud Regolith par le masque à bord irrégulier (la fenêtre lointaine d'E0-2 reste en secours), et insère le nœud de relief entre le nœud Regolith et les sorties couleur et normale. Il suppose `MPC_Lune.SunDirection` **vers** le soleil (comme le nœud Regolith) et la normale en repère monde (`tangent_space_normal = False`).

Réglages : `MPC_Lune.CleanFeelDepthCm` (1), `CleanFeelRelief` (0 coupe le relief, pour comparer), `CleanFeelPixelAngle` (~ FOV / largeur d'écran). Les autres valeurs sont dans `CleanFeelDefaultParams()` de `CleanFeel.ush`.

## 5. Essai

Lancer avec `-RenderOffscreen` (préférence d'Adrien), frotter à la brosse au même endroit : la bande doit descendre d'un cran à chaque aller ou retour, les m² n'arriver qu'au 4e ; regarder la paroi au soleil rasant (ombre de ~5 cm à 11°) ; vérifier les grains et le coût GPU (`stat gpu`, le nœud de relief sort tout de suite hors du nettoyé).
