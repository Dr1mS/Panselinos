# Vague 3 du hub : intégration dans Unreal (branche integ/hub)

Fil POC du 15/12/2026. Lots intégrés : balai pleine largeur (tools/cleanfeel), QG évolutif
(E0-18, tools/hq), fusée et silo (E0-16, tools/launch), carte et globe (E0-19/E0-20, tools/map),
visière du hub (tools/ui/HUB.md), art, son et décollage (E0-21, tools/hubart). Tout ce qui
n'est ni dans le GDD v0.9 ni dans ces lots est marqué **Proposition**.

## Ce qui tourne

- `APanHubActor` (Public|Private/Hub) est posé par `UPanEra0Subsystem` sur toute carte qui a un
  dépôt (`-PanSansHub` le retire). Il attend le géoréférencement et le cœur du dépôt, puis :
  - lit `Data/Hq/qg_ere0.json`, `Data/Launch/ere0.json` et `Data/HubArt/hub_art.json` ;
  - sur l'hôte : crée le QG (`HqAuthority`) sur le dépôt et le pas de tir (`LaunchPad`) à
    l'emplacement `pas_de_tir` ;
  - pose l'art : trémie sur le dépôt (son socle est caché, le faisceau reste), tapis vers la
    dalle, silo, dalle et tour, érecteur, fusée, capsule de l'équipe ;
  - anime l'érecteur, la jauge et les feux, les paquets du tapis, les fusées en vol (panache,
    flamme, lumière, point lumineux de loin), les éjectas, l'auréole de souffle, les capsules
    (descente, rétrofusées, coque posée) et les modules (construits, ou réservés en fantôme ambré) ;
  - branche la boussole et le mur de la visière, la carte (QG, dépôt, capsules, fusées en vol)
    et le son du hub (`UPanSoundComponent::ExecuteExternal`).
- Achat d'un outil au mur, puis capsule qui descend (20 s), puis l'outil est livré à
  l'atterrissage : `UPanEra0Subsystem::GetToolEconomy()` ne débloque un outil que si son nœud est
  livré par le QG.
- Le dépôt est en mode silo (`bSellOnUnload = false`) : c'est la fusée qui vend, à l'arrivée sur
  Terre. `-PanDepotVente` remet la vente au dépôt (banc P, anciens réglages).

## Corrections faites en passant

- `SPanMap.cpp` : la carte plantait à l'ouverture (`Poly.Add(Poly[0])`, assertion de TArray).
- `UPanEra0Subsystem` : l'économie n'émettait sur aucun bus. Achats, ventes et déblocages
  arrivent maintenant au QG, au son, au récit et à la télémétrie (P.É.N.É.L.O.P.E. annonce
  désormais les ventes, par exemple).
- Carte : les sites du patrimoine affichent leur nom (`Data/Heritage/textes_fr.json`), plus leur clé.
- Compilation UBT de main : include de `PanFloatModel.h`, constructeurs `FVTableHelper` de la
  carte et du sous-système de carte ; tests hors moteur sous MSVC (M_PI, `_CRT_SECURE_NO_WARNINGS`,
  Python en UTF-8).

## Propositions de l'intégration (à valider)

1. **Silo tampon** à 5 m à l'ouest et 2 m au sud de la trémie, hors des emplacements d'E0-18.
2. **Tapis** de la trémie à la dalle, plein nord, à 1 m du sol (tronçons de 2 m, pieds tous les 4 m).
3. **Érecteur couché au nord** de la dalle, loin de la trémie et du tapis qui arrivent par le sud.
4. **Modules sans maillage dédié** (salle du globe, atelier, vestiaire) : coque `SM_Module_Capsule`.
5. **Panache** très pâle (vide : il s'évase et s'éteint vite) ; fondu le long du cône
   (`FonduAxe` de `M_Hub_Additive`).
6. **Hub sur l'hôte seulement** pour l'instant : un client voit la fusée dressée sans état.

## Banc automatique (scénario H)

```
UnrealEditor.exe PanselinosPOC.uproject /Game/Maps/VS_Ere0 -game -RenderOffscreen -windowed
  -ResX=1600 -ResY=900 -ExecCmds="r.SetRes 1600x900w" -PanNet -PanNetScenario=H -PanNetRole=A
  -PanNetDuration=600
```

Il verse des Crédits de test, ouvre le mur, achète la balayette, suit la capsule, remplit le silo
pour deux fusées, filme le décollage, ouvre la carte et la Matrice, puis attend la livraison sur
Terre. Les captures `hub_*.png` vont dans `Saved/Measurements` ; celles du 15/12 sont dans
`docs/captures/2026-12-15_hub/`. Une caméra de banc donne la vue d'ensemble et suit la capsule
et la fusée. Le scénario se termine sur
« scénario du hub terminé sans plantage ».

## Sons

Les 7 sons du hub et les 14 voix des répliques du hub (E0-9) sont importés dans
`/Game/Audio/Ere0` par `tools/audio/audio_integrate.py` (hors écran, `-RenderOffscreen`).

## Reste à faire

- Réplication et sauvegarde du QG et du pas de tir pour la coop (aujourd'hui hôte seulement).
- Événements du QG (`capsule_*`, `qg_etape`…) au contrat 6 (ils ne sont que journalisés), puis
  fusion des répliques de `Data/Narrative/hub_ere0.json` (E0-6).
- Globe de la salle du globe (`APanHqGlobeActor`) à poser quand le module est construit.
- Éclat de la livraison sur le disque de la Terre (`HubArtFrame::Flashes`, ciel du lot C).
- Carte de poche (lot carte) : une bande grise sur son bord est (couverture des tuiles de relief ?),
  la molette ne change pas l'échelle de 500 m au banc, et l'étiquette du patrimoine se pose sur le
  repère du joueur. À regarder en jeu.
- `kVersion` des contrats laissé à 1 (passé à 2 ensuite par le lot E0-22, le 15 décembre 2026).
