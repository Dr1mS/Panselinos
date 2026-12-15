# Intégration du lot E0-6 (pour le fil POC)

*Ce que le fil POC doit faire pour brancher P.É.N.É.L.O.P.E. dans la carte de la slice. Le lot n'a touché à aucun fichier réservé : tout ce qui suit est une demande, avec le correctif proposé.*

## 1. Compilation

- Aucun changement de `PanselinosPOC.Build.cs` : le cœur n'utilise que la bibliothèque standard, la colle n'utilise que `Core`, `Engine` et `CesiumRuntime`, déjà présents.
- Nouveaux fichiers compilés avec le module : `Private/Narrative/PanNarrativeJson.cpp`, `PanNarrativeData.cpp`, `PanNarrativeDirector.cpp` (C++17 pur, testés dans le cloud) et `PanNarrativeComponent.cpp` (colle, **jamais compilée** avant l'intégration).
- Points à surveiller dans la colle, faute d'avoir pu la compiler :
  - `FStringTableRegistry::Get().Internal_LocTableFromFile(Id, Namespace, Fichier, FPaths::ProjectDir())` : c'est ce que fait la macro `LOCTABLE_FROMFILE_GAME`, avec la racine du projet au lieu de `Content/`. Si la signature diffère en 5.7, utiliser la macro avec le chemin `../Data/Narrative/textes_fr.csv`.
  - `FText::FromStringTable(FName, FString)` ; `AGameStateBase::GetServerWorldTimeSeconds()` ; `ACesiumGeoreference::GetDefaultGeoreferenceForActor` et les deux transformations ECEF (déjà utilisées par le POC).
  - Le cœur se compile sans exceptions ni RTTI (testé), avec les avertissements d'ombrage en erreur (testé avec `-Wshadow`).

## 2. Branchement (E0-12)

Le composant `UPanNarrativeComponent` se pose sur le **PlayerController local** (un par machine). Proposition de colle dans `APanPlayerController` (fichier réservé, à faire par le fil POC) :

```cpp
// PanPlayerController.h
UPROPERTY(VisibleAnywhere) TObjectPtr<UPanNarrativeComponent> Narrative;

// constructeur
Narrative = CreateDefaultSubobject<UPanNarrativeComponent>(TEXT("Narrative"));

// quand le bus de la partie et l'identifiant du joueur sont connus (BeginPlay du contrôleur local)
if (IsLocalController())
{
    Narrative->InitNarrative(PlayerId /* PlayerId stable du contrat 1 */, HasAuthority(), &Bus);
    Bus.Subscribe(Narrative->GetEventSink());
    Narrative->SetAnchor(TEXT("chantier"), ZoneDeDepart);
    Narrative->SetAnchor(TEXT("depot"), Depot->GetActorLocation());   // avec le hub : la trémie du QG d'attache
    std::vector<Pan::Contracts::HeritageSite> Sites;
    Heritage->GetSites(Sites);                       // E0-8
    Narrative->GetDirector()->SetSites(Sites);
}
```

Puis, à chaque image, donner la surface de l'équipe (vue de E0-1) : `Narrative->GetDirector()->SetTeamCleanedCm2(Cm2)`. La position du joueur et l'horloge de l'hôte sont lues par le composant lui-même.

Sans `InitNarrative`, le composant se branche seul sur un bus local au BeginPlay (joueur 1) : on peut l'essayer seul, en Blueprint ou par la console, avec `DebugPublishEvent("session_debut", 0, 0, 0)`, puis `premier_m2`, `depot_vide`, etc.

### Hub (lot E0-23)

- L'ancre `depot` est la **trémie** du QG d'attache du joueur (le dépôt d'E0-3 en mode silo) : c'est là que mène le contrat 2.
- Le contrat 3 garde le marqueur `matrice` : la visière d'E0-20 le transforme en repère du mur d'équipement dès qu'un mur existe.
- **Drapeau de nuit** : la ligne `pen_fusee_decolle_nuit` (`"si": "nuit_pas_de_tir"`) remplace les deux lignes de décollage de jour (`"sauf"`). La colle pose le drapeau sur chaque machine, à chaque changement :

```cpp
// Soleil sous l'horizon au pas de tir (HubArt, lot E0-21)
Narrative->GetDirector()->SetFlag("nuit_pas_de_tir", !Pan::HubArt::IsSunlit(PasDeTir, DirectionDuSoleil));
```

  Sans colle, le drapeau reste baissé : les lignes de jour passent, la ligne de nuit jamais.
- Les événements de la fusée (`fusee_pleine`, `fusee_decolle`, `fusee_livree`, `silo_engorge`, lot E0-16) et du QG (`capsule_posee`, `emplacement_a_nettoyer`, `qg_etape`, `depot_avance_ouvert`, `agence_complete`, lot E0-18, au contrat 6 par E0-22) doivent passer sur le bus comme les autres événements de portée Host.

## 3. Réseau (E0-10)

- Sur l'hôte : `InitNarrative(..., bAuthority = true, ...)`. Il publie `objectif_debut` / `objectif_fin`.
- Sur un client : `bAuthority = false`. Il faut lui transporter ces deux événements, et les événements de portée Host (`premier_m2`, `vente`, `achat`, `outil_debloque`, `scan`, etc.), **dans l'ordre de l'hôte** : l'événement d'abord, puis les objectifs que l'hôte a émis en le traitant.
- Un joueur qui arrive en cours de partie reçoit `Director->SaveChain()` de l'hôte et appelle `LoadChain`. L'hôte sauvegarde aussi `SaveChain()` avec la partie.
- `penelope` et `bip_radio` sont locaux : ils ne partent pas sur le réseau.

## 4. Interface et son

- E0-7 lit `GetObjective` / `GetSubtitle` (Blueprint) ou `GetView()` et `GetDirector()->GetCurrentObjectiveDef()` (C++) : unité (cm² à afficher en m²) et type de marqueur (point du monde ou écran de la Matrice).
- E0-9 écoute `bip_radio` et `penelope` sur le bus. Sa table `Data/Audio/voix_penelope.json` est lue au branchement si elle existe.

## 5. Empaquetage (point ouvert, commun à plusieurs lots)

`PanselinosPOC/Data/` est à la racine du projet, hors de `Content/` : il est lu tel quel en éditeur et en « Standalone », mais n'est pas copié dans un build empaqueté. Proposition pour le jour où l'on empaquette : dans `Config/DefaultGame.ini`, section `[/Script/UnrealEd.ProjectPackagingSettings]`, ajouter `+DirectoriesToAlwaysStageAsNonUFS=(Path="../Data")` (chemin relatif à `Content/`), ou déplacer `Data/` sous `Content/Data/` pour tous les lots en même temps. À vérifier sur le PC.

## 6. Vérification après intégration

1. Le journal de sortie ne contient aucune erreur « Pénélope : ».
2. Au lancement de la carte : le sous-titre d'accueil s'affiche, le bip d'ouverture est émis, l'objectif « Nettoyez un premier mètre carré » est courant.
3. En marchant vers le site d'Apollo 11 : ligne d'Apollo 11 vers 300 m, puis la ligne factuelle en entrant dans les 50 m ; aucun sous-titre humoristique dans les 50 m.
