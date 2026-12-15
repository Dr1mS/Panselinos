# Intégration du lot E0-21 (pour le fil POC, vague 3 du hub)

Le cœur ne connaît pas Unreal. La colle (un `UPanHubArtComponent` sur le QG, par
exemple) écoute les événements, appelle `HubArtScene` et `HubAudio`, puis
dessine `HubArtFrame` à chaque image. Rien n'est répliqué : chaque machine
calcule la même image à partir des mêmes événements (graines = n° de vol,
n° de capsule). Essais automatiques toujours avec `-RenderOffscreen`.

## Étapes sur le PC

1. **Code** : ajouter `Public|Private/HubArt/` au module (aucune dépendance
   hors `Contracts/` et `Audio/PanSoundCues.h`). Vérifier MSVC comme les autres
   lots (`/W4 /WX`).
2. **Maillages** : importer `art/hub/meshes/*.glb` (Interchange glTF, échelle
   1 m = 100 cm, Z en haut après import). Un matériau maître par famille
   (`M_Albedo_CoqueBlanche`, `M_Albedo_Ambre`, `M_Albedo_FeuilleDoree` avec
   `T_FeuilleDoree_N.png`, `M_Albedo_MetalSombre`, `M_Albedo_Tuyere`,
   `M_Albedo_Jauge`, `M_Albedo_Feux`, `M_Albedo_Fritte`, `M_Albedo_Verre`,
   `M_Albedo_Logo` avec `T_Logo_Albedo.png` en masque, `M_Albedo_Radiateur`).
   La couleur de sommet porte la poussière sur le bas des coques : la
   multiplier à l'albédo.
   - `M_Albedo_Jauge` : paramètre `Remplissage` (0..1) ; émissif là où
     `UV.v < Remplissage` (UV v de 0 en bas à 1 en haut de la jauge).
   - `M_Albedo_Tuyere` : émissif orangé × `RocketState::NozzleGlow`.
   - `M_Albedo_Feux` : émissif × `PadVisual::Lights`.
   - `SM_Erecteur` : pivot à sa base, rotation de `PadVisual::ErectorDeg`
     (0 couché, 90 dressé contre la fusée).
3. **Placement** : aux emplacements d'E0-18 (`Data/Hq/qg_ere0.json`) :
   `tremie`, `pas_de_tir`, modules. Convoyeur en tronçons de 2 m
   (`SM_Convoyeur_Troncon`) sur des pieds tous les 4 m (`SM_Convoyeur_Pied`).
4. **Sprites** (`HubArtFrame::Sprites`) : un système Niagara alimenté par
   tableau (position, rayon, alpha, vitesse), ou des instances. Par genre :
   - `Grain` : gris clair si `bSunlit`, très sombre sinon ; opaque, sans
     émissif ; orienter selon `Vel` (petites traînées de mouvement) ;
   - `Trail` : additif, seulement si `bSunlit` (sinon invisible : vide) ;
   - `Vent` : additif léger ; `Packet` : petits paquets gris sur le tapis.
5. **Panache et flamme** : un cône additif (`RocketState::PlumeLengthM`,
   `PlumeHalfAngleDeg`, `PlumeAlpha`), le cœur (`CoreLengthM`, `CoreRadiusM`),
   une lumière ponctuelle × `Throttle`. De loin : un point lumineux d'intensité
   `RocketState::PointBrightness`.
6. **Auréole** (`HubArtFrame::Halos`) : décal `T_Aureole_Souffle.png` au centre
   du pas de tir, rayon `RadiusM`, force `Strength` ; elle éclaircit
   l'albédo du sol (pas le masque de propreté : voir point ouvert 1 du README).
7. **Éclat sur la Terre** (`HubArtFrame::Flashes`) : sprite additif sur le
   disque de la Terre du ciel (lot C, `PanSky`) aux coordonnées `X`, `Y` (en
   rayons de la Terre), plus un anneau.

## Branchement des événements

| Événement | Appel |
|---|---|
| `fusee_pleine` (E0-16, PR 24) | rien à faire : la vue du pas de tir passe en compte à rebours. |
| entrée en compte à rebours (`PadView::Phase`) | `HubAudio::OnCountdown(Now, Pad)` |
| chaque image, pas de tir (`PadView`) | `EvaluatePad(PadInput{Phase, début et fin de phase, LoadedG / PayloadG}, ...)` |
| `fusee_decolle` (`MachineId` = fusée, n° de vol) | `HubArtScene::OnLaunch(LaunchInput{Rocket, Flight, Pad, Now, ArrivalMs, direction de la Terre, élévation du Soleil, saleté})` puis `HubAudio::OnLaunch(Now, Pad, look, saleté)` |
| `fusee_livree` | rien de plus pour l'image (l'éclat est déjà prévu à `ArrivalS`) ; `HubAudio::OnDelivered(Now)` |
| `silo_engorge` | `HubAudio::OnSiloBacklog(Now)` |
| vidage d'une réserve dans la trémie (dépôt E0-3) | `HubArtScene::OnUnload(PourInput{...})` ; le son reste `depot_caisse` d'E0-9 |
| convoyeur en marche | `HubAudio::SetConveyor(true, Trémie)` |
| `capsule_descend` (E0-18 : `Value` = heure d'atterrissage, `Ref` = n°) | `HubArtScene::OnCapsule(CapsuleInput{aire, Now, Value, altitude d'E0-18, Ref})` |
| `capsule_posee` | `HubAudio::OnCapsuleLanded(Now, aire)` |
| arrivée dans une partie en cours | `HubArtScene::SetLaunchCount(Pad, nombre de décollages, plus grosse fusée)` (à sauvegarder avec la partie) |

- **Saleté** : moyenne du masque E0-1 sur l'anneau entre la dalle et
  `RocketLook::BlastRadiusM` (0 = propre, 1 = vierge).
- **Son** : `HubAudio::Tick(Now, ListenerState{position, pieds au sol}, Out)`
  à chaque image ; les commandes ont des poignées à partir de
  `kHubHandleBase` (0x48000000), à transmettre telles quelles à
  `UPanSoundComponent` (SetGain et StopLoop les suivent).
- **Répliques** : fusionnées dans `Data/Narrative/ere0.json` par le lot E0-23
  et voisées. Le décollage de nuit lit le drapeau `nuit_pas_de_tir` du
  directeur du récit : la colle appelle
  `Narrative->GetDirector()->SetFlag("nuit_pas_de_tir", !HubArt::IsSunlit(pas de tir))`
  à chaque changement (voir `tools/narrative/INTEGRATION.md`). L'auréole et le
  grondement attendent 3 et 1 décollages reçus (`apres`), sans colle.

## Demandes aux autres lots

- **E0-16** (PR 24) : garder `PadView::Phase`, les heures de début et fin de
  phase, `Flight::Number` et `Flight::ArrivalMs` dans la vue (ce lot les lit).
- **E0-18** : les clés d'emplacement `tremie` et `pas_de_tir` ; l'altitude de
  départ des capsules (3 000 m) est lue dans `qg_ere0.json`.
- **E0-17** : rien ; les visuels ne dépendent pas des charges ni des prix.
- **E0-6** : relire et fusionner les 14 répliques (statut `proposition`).
