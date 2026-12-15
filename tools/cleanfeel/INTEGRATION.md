# Intégration du creusé dans le POC

Pour le fil POC. Rien n'est compilé dans Unreal depuis le cloud.

## 1. Masque (E0-1) : la brosse en quarts

Dans `APanCleaningNet::BeginPlay`, avant de créer l'autorité :

```cpp
for (int T = 0; T < Pan::Contracts::kNumEra0Tools; ++T) Cfg.QuartersPerPass[T + 1] = uint8(Balance.QuartersPerPass[T]); // ToolBalance lu de ere0.json : brosse = 1
```

Tant que ce n'est pas fait, tout reste comme avant (couche entière en un passage). **Toutes les machines** doivent avoir la même valeur (elle entre dans l'état partagé). Revérifier les empreintes d'E0-1 sous MSVC (`tools/cleanliness/check_msvc.ps1`) : `masque=0614e9f316d6e76c` (inchangée) et la nouvelle `passages=a4b07b0dfb2246a4`.

## 2. Tête d'outil (E0-3) : 4 passages par rang (décidé par Adrien : garder le débit du GDD)

**Remplacé le 15 décembre 2026** : la brosse enlève de nouveau la couche entière en un passage (`layer_quarters_per_pass: 4`, `PassesPerRow` = 1) et tous les outils ont 3,5 m/s de tête. Rien à changer dans la colle : elle lit déjà ces valeurs dans `ere0.json`.

Fait dans cette PR : `Data/Balance/ere0.json` donne `"layer_quarters_per_pass": 1` à la brosse ; `head_speed_mm_s` reste 100 (le débit du GDD, largeur × vitesse, partout : visière, simulateur, Matrice). `PlayerTools` règle `PassesPerRow` = 4 et la tête va 4 fois plus vite (40 cm/s) ; `ToolHost::LimitsFor` relève d'autant le plafond de vitesse envoyé au masque. Le schéma (`docs/contrats/schemas/balance_ere0.schema.json`) et `PanEconomyCatalog` (E0-4) acceptent le nouveau champ. L'empreinte de la coop (E0-10) change : `coop=4d33618d39e72762` (g++, clang C++20, clang fast-math), à revérifier sous MSVC (`tools/coop/check_msvc.ps1`).

## 2 bis. La tête suit le curseur, aussi en marchant (demande d'Adrien après l'essai)

À faire dans la colle d'E0-3 (classe du POC qui appelle `PlayerTools::Tick`) :

```cpp
Tools.Mode = Pan::CleaningTools::HeadMode::FollowAim;   // une fois, à la création
// à chaque trame, le tracé du curseur au sol (le même que pour viser) :
In.bHasAim = bCursorHitGround;
In.Aim = ToVec(Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(CursorHit.ImpactPoint));
In.bHasGroundUp = true;
In.GroundUp = ToVec(Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(CursorHit.ImpactNormal));
```

Sans `bHasAim`, la tête vise `Feet + Facing × 80 cm`. Plus de rangs automatiques : immobile, la tête ne nettoie rien ; on frotte en bougeant la souris, ou en marchant. La tête est collée au curseur : un geste plus rapide que l'outil donne un trait plus fin (même débit), rien n'est refusé. À plus de 3,5 m des pieds (`FollowReachMm`), ou sur un saut du curseur de plus de 1,5 m en une trame, la tête se lève. Plus d'« ancrage ». Les empreintes d'E0-3 et de la coop ne changent pas (le mode par défaut reste `Pattern`).

## 2 ter. Sol nettoyé blanc-gris au loin (fichier du fil POC)

Le creusé recolore déjà le sol nettoyé en blanc-gris dans sa fenêtre de 64 m. Au-delà, `Regolith.ush` l'assombrit encore. Pour l'éclaircir aussi au loin :

- `Shaders/Regolith/Regolith.ush`, ligne `* (1.0 - saturate(P.CleanDarken) * Clean);` -> `* (1.0 - clamp(P.CleanDarken, -1.0, 1.0) * Clean);`
- `tools/regolith_integrate.py` : `scalar("Regolith_CleanDarken", -0.8)` (albédo × 1,8 au loin, proche du fond blanc-gris de près). Puis relancer `regolith_integrate.py`.

## 2 quater. Profondeur : 3 cm par défaut (choix d'Adrien), réglable

Rien à faire de plus : `UPanCleanFeelSubsystem` envoie `pan.Nettoyage.ProfondeurCm` à `MPC_Lune.CleanFeelDepthCm` dès qu'elle change. Défaut 3 cm (`pan.Nettoyage.ProfondeurCm` et `CleanFeelDepthCm` de `cleanfeel_integrate.py`). Pour comparer : `-ProfondeurNettoyage=1` au lancement, ou `pan.Nettoyage.ProfondeurCm 1` dans la console. Inutile d'ajouter un réglage dans le POC.

## 2 quinquies. Instantané et outil en 3D (après « pas instantané, pas fluide, un objet 3D au lieu du cercle »)

Trois choses côté POC, le reste est dans le sous-système :

1. **Une fois**, après la création des outils du joueur local : `Sub->SetLocalTools(&Outils);` (`Pan::CleaningTools::PlayerTools`, celui dont le composant d'outil appelle `Tick`). À chaque trame, le sous-système en lit le passage en cours (`PlayerTools::PendingStroke`, jamais envoyé) et le creuse tout de suite, sans attendre la fin du morceau de 100 ms ; il lit aussi la tête pour placer l'outil en 3D. `SetLocalTools(nullptr)` avant de détruire les outils.
2. **Cacher le cercle de portée** du POC (`APanPlayerController`) : l'outil en 3D le remplace (brosse, balayette, balai, aspirateur ; formes en Proposition). Il survole le curseur sans clic et se pose quand on frotte. Console : `pan.Nettoyage.Outil3D 0` pour le cacher et comparer.
3. **Vérifier que `OnLocalStroke` est bien appelé** (tableau ci-dessous) pour chaque passage du joueur local, sur l'hôte comme sur un client : sans lui, le creusé attend l'aller-retour de l'hôte (c'est le délai de 80 à 200 ms mesuré au POC). `PanProvisionalCleaning` ne doit plus creuser de son côté.

La fenêtre du creusé est désormais refaite **à chaque trame** mais seulement par morceaux (tuiles changées depuis la trame précédente, journal par tuile dans le masque et les sillons) : 0,03 ms par trame d'habitude, ~2,7 ms au pire au premier remplissage, et seul le rectangle changé part au GPU (avant : tout refait à 20 Hz, 6 à 7 ms par remplissage mesurés au POC). Il n'y a plus de cadence à régler.

Mesuré hors moteur (`test_cleanfeel`, `TestLatency`, curseur → creux visible dans la fenêtre, trames de 16 ms) :

| Geste | Avant | Après |
|---|---|---|
| Brosse frottée à 30 cm/s | 14 ms en moyenne, 128 au pire | 0 ms (même trame) |
| Brosse balayée à 1,5 m/s (caméra) | 69 ms en moyenne, 144 au pire | 0 ms |
| Balayette à 15 cm/s | 0 ms | 0 ms |

Plus une trame GPU dans le moteur. Ordre : les sous-systèmes « tickables » passent après les acteurs, donc la tête a déjà avancé quand le sous-système la lit ; si le composant d'outil tique ailleurs (après le monde), le creusé prend une trame de retard, rien de plus.

## 3. Les trois appels du sous-système

`UPanCleanFeelSubsystem` (créé tout seul sur chaque machine qui affiche) :

| Où (POC) | Appel |
|---|---|
| Après création de l'autorité (`APanCleaningNet::BeginPlay`) | `Sub->SetMask(State.Get()); Sub->SetQuartersPerPass(ToolId::Toothbrush, 1); Sub->SetLocalPlayer(MonId);` |
| Après création des outils du joueur local | `Sub->SetLocalTools(&Outils);` (et `nullptr` avant de les détruire) |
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

Lancer avec `-RenderOffscreen` (préférence d'Adrien), vérifier que l'outil en 3D survole le curseur et que le cercle a disparu, viser le sol avec le curseur et frotter à la brosse au même endroit (puis en marchant) : la bande doit descendre d'un cran à chaque aller ou retour, et chaque passage ajouter un quart de son aire aux m² ; balayer la caméra vite, clic tenu (traits plus fins, aucun refus, le creux reste collé sous l'outil) ; regarder la paroi au soleil rasant (ombre de ~15 cm à 11°) ; vérifier les grains et le coût GPU (`stat gpu`, le nœud de relief sort tout de suite hors du nettoyé).
