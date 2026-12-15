# Intégration du lot E0-19 (carte et globe)

Pour le fil d'intégration (E0-12, intégration PC du hub en vague 3). La colle Unreal
n'a pas été compilée dans le cloud : à compiler et essayer sur le PC.

## Ce qui entre dans le module

Tout est dans `Public/Map/` et `Private/Map/` du module `PanselinosPOC`, sans
`.uasset` et sans toucher aux classes du POC :

- `UPanMapSubsystem` (sous-système de monde, créé tout seul en jeu et en PIE) ;
- `UPanMapComponent`, ajouté au contrôleur du joueur local par le sous-système ;
- `SPanMap` (Slate, ordre 20 dans le viewport : au-dessus de la visière, ordre 10,
  sous le menu de test, ordre 50) ;
- `APanHqGlobeActor`, à poser dans le QG (E0-18).

Dépendances du module déjà présentes : Slate, SlateCore, CesiumRuntime (géoréférence).

## Étapes sur le PC

1. Compiler. `check_msvc.ps1` d'abord : il doit afficher
   `EMPREINTE carte=97a5984462b1eea3`, `EMPREINTE fin_ere0=e861fb24c9832077` et `OK`,
   en `/fp:precise` comme en `/fp:fast`.
2. Lancer la carte de la slice, appuyer sur **M** (ou **,**) : la carte de poche
   s'ouvre à 3 km, on peut continuer à marcher ; molette pour zoomer. Les deux
   touches sont voulues par Adrien : en AZERTY, « , » est là où QWERTY a M.
3. Nettoyer quelques mètres : la zone doit passer en blanc sur la carte en moins
   d'une seconde (relecture à 3 Hz, image refaite à 2 Hz au plus).
4. Essais automatiques : toujours avec `-RenderOffscreen` (préférence d'Adrien).
   Le cœur se teste hors moteur (`ctest -R carte`) ; en jeu, une capture de la carte
   ouverte suffit.

## Points à trancher par l'intégration

- **Échap** ferme la partie dans le POC : la carte ne l'écoute donc pas. M ou « , »
  la referment. Quand le menu pause existera, lui faire fermer la carte d'abord.
- **Clic gauche** : la carte de poche ne prend pas la souris (la marche et le
  nettoyage continuent, c'est voulu). Pendant la consultation du globe, glisser au
  clic gauche le fait tourner : le contrôleur doit alors couper le nettoyage, comme
  il le fait déjà pour la Matrice (`bMatrixOpen`) :
  `UPanMapComponent::IsGlobeOpen()`.
- **E** ouvre le globe à portée (3 m) ; le contrôleur appelle aussi l'interaction
  du dépôt, sans effet si aucun dépôt n'est à portée. Si E0-18 a son interaction du
  QG, couper `APanHqGlobeActor::bPollKeys` et appeler `OpenGlobe` depuis elle.
- **Manette** : croix vers le bas (libre hors de la Matrice ouverte, qui l'utilise
  pour se déplacer). La molette n'est captée que carte ouverte.
- Les touches sont interrogées au Tick (`bPollKeys`), comme la visière, tant que les
  actions d'entrée ne sont pas liées. Demande pour `DefaultInput.ini` :
  `IA_Pan_Carte` = M, Virgule, Croix bas ; `IA_Pan_CarteZoom` = molette.

## Coop (E0-10)

La carte d'un joueur se nourrit de l'hôte : sans transport, chaque joueur relit son
propre masque autour de lui (repli : il ne voit que ce qu'il a eu sous les pieds).
Demande : un type de message de plus (proposé : `MsgType 80`, « couverture de la
carte »), fiable, de l'hôte vers tous les joueurs :

```cpp
// Hôte : deltas toutes les 1,5 s (quelques centaines d'octets en jeu).
Map->CoverageSender = [Host](const TArray<uint8>& Payload) { Host->BroadcastReliable(80, Payload); };
// Joueur qui arrive : état complet (18 Kio en fin d'ère 0), dans la foulée des tuiles du masque.
TArray<uint8> Full; Map->ExportCoverage(Full); Host->SendReliable(NewPlayer, 80, Full);
// Joueur : tout paquet 80.
Map->ReceiveCoverage(Payload);
```

Le format est versionné et vérifié (`MapCoverage::Import` refuse un paquet tronqué
ou incohérent sans rien modifier).

## Branchements des autres lots

| Lot | Quoi | Comment |
|---|---|---|
| E0-18 (QG) | QG, dépôts avancés, capsules en approche | `UPanMapSubsystem::AddMarkerProvider` avec `MarkerKind::Hq`, `Depot`, `Capsule` ; poser `APanHqGlobeActor` sur la table du hall. |
| E0-16 (fusée) | fusées en vol vers la Terre | `MarkerKind::Rocket`, au-dessus du pas de tir, `ProgressPermil` = avancement du vol. |
| E0-6 (récit) | objectif courant | `MarkerKind::Objective` (la carte le garde au bord de la vue). |
| E0-3 (outils) | surface nettoyée par le joueur | `UPanMapComponent::SelfCleanedCm2` (ligne « Dont vous »). |
| E0-8 (patrimoine) | sites balisés (surface traitée) | `UPanMapComponent::HeritageTreatedCm2` : entre dans le % de la Lune, pas dans les m². Noms des sites : table de chaînes (aujourd'hui « Apollo 11 » en dur). |
| E0-20 (visière du hub) | textes, boussole | Reprendre `MapTexts` dans la table de la visière ; la carte reste nord en haut, la boussole donne le cap. |
| E0-21 (art) | matériau du globe | Matériau holographique avec un paramètre texture `Coverage` (R = propreté, équirectangulaire, longitude 0 au centre) et un scalaire `Opacity`. |

## Relief global (à faire sur le PC)

Seul le MNT NAC d'Apollo 11 (`data/dem/apollo11/nac_apollo11`) est lu ; au-delà de
~3,5 km la carte montre un disque gris ombré. Pour le relief de toute la Lune :
convertir un MNT LOLA global (par exemple `LDEM_16`, 16 px par degré, ~2 km) au
format du MNT NAC (`<base>.json` + `<base>.f32`, même lecteur `FPanDem`), le poser
dans `PanselinosPOC/Data/Map/lola_global.*` (ou changer `GlobalReliefBase`). Le
téléchargement n'a pas pu se faire depuis le cloud (hôtes de l'USGS refusés).
`FPanDem` ne fait pas le tour en longitude : vérifier la couture à ±180°.

## Coût mesuré (hors moteur, Release, scénario de fin d'ère 0)

- Relecture du masque : 3,3 ms en moyenne par appel, 20 ms au pire quand des
  centaines de m² ont changé d'un coup (scénario) ; en jeu, l'équipe nettoie
  ~4 m² par tiers de seconde.
- Image 720 px : propreté 0,6 à 2 ms (thread du jeu), relief 5 à 8 ms (tâche de
  fond dans la colle) ; texture du globe 1024 × 512 : 0,9 ms.
À mesurer en jeu, à 4 joueurs.
