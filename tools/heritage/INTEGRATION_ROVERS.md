# Intégration des sites de rovers (pour le fil POC)

**Rien à faire pour la slice de l'ère 0.** Les sites de rovers sont dans `PanselinosPOC/Data/Heritage/rovers.json` mais ne sont **pas compilés** : `PanHeritageData.inl` est identique, octet pour octet, et les empreintes du lot E0-8 (`catalogue b956f21959e667bd`, `densité e7eb4c7bc7984166`) ne bougent pas. Aucun fichier réservé au POC n'est touché, aucun fichier C++ non plus.

**Fichiers ajoutés ou modifiés**, tous dans les dossiers du lot E0-8 (`tools/ci/proprietaires.json`) :

| Fichier | Changement |
|---|---|
| `PanselinosPOC/Data/Heritage/rovers.json` | nouveau : 13 sites, 26 objets, 8 traces |
| `PanselinosPOC/Data/Heritage/textes_rovers_fr.json` | nouveau : 104 textes |
| `tools/heritage/make_heritage_data.py` | option `--valider-tout` ; sans elle, comportement inchangé |
| `tools/heritage/CMakeLists.txt` | test `donnees_rovers` |
| `tools/heritage/ROVERS.md`, `INTEGRATION_ROVERS.md` | fiches et cette notice |
| `tools/heritage/propositions/penelope_rovers.json` | répliques proposées à E0-6 |

## Vérifier sur le PC (2 minutes)

```
python -I tools/heritage/make_heritage_data.py --check
python -I tools/heritage/make_heritage_data.py --valider-tout
ctest --test-dir build/heritage -R "donnees_" --output-on-failure
```

Attendu : `OK : données patrimoniales valides, .inl à jour (9 objets, 11 sources)` puis `rovers.json : 13 sites, 26 objets, 8 traces`.

## Le jour où l'on compile ces sites (ère 1 ou alpha, à décider)

Le catalogue C++ sait déjà gérer plusieurs sites, zones et objets (boucles partout, zones centrées sur le centre de leur site). Il manque :

1. **Générateur** : compiler `SUPPLEMENTS` en plus d'`apollo11.json` (concaténer sources, sites, zones, objets ; une source présente dans deux fichiers n'est écrite qu'une fois, `--valider-tout` garantit qu'elle a la même URL). Charger aussi `textes_rovers_fr.json` dans la table de chaînes.
2. **Tests** : `test_heritage.cpp` vérifie `Sites().size() == 1` et `Zones().size() == 1` ; il faudra les passer en « au moins » et recalculer l'empreinte du catalogue (MSVC compris, `check_msvc.ps1`).
3. **Colle Unreal** : `APanHeritageSiteActor` pose les formes de **tous** les objets du catalogue. Avec des sites à des milliers de km, il faut un acteur par site (ou un filtre par distance), sinon on crée des formes inutiles très loin de l'origine.
4. **Visière (E0-7)** : le bandeau dit « outils coupés à moins de {0} du module » ; pour un rover ou un atterrisseur robotique, lire `patrimoine.<site>.centre` (« de l'atterrisseur », « du rover ») au lieu de « du module ». Bandeaux courts proposés : `visiere.<site>`.
5. **P.É.N.É.L.O.P.E. (E0-6)** : recopier ce qu'il retient de `tools/heritage/propositions/penelope_rovers.json` dans `Data/Narrative/`.
6. **Sol (lot B)** : les sites robotiques sont loin des cratères procéduraux de la slice ; la protection par disques (proposition E0-8, choix B) s'applique telle quelle, la protection par densité vide ~365 m autour de chaque objet.

## Traces de roues : contrat à ajouter (Proposition)

Le GDD rend les traces non nettoyables ; le contrat v1 ne connaît que des **cercles**. Proposition pour les contrats v2 (E1-0) : une forme de zone `Corridor` = polyligne lat/lon + demi-largeur (`voie_m / 2 + 0,5 m`), testée segment par segment. Tant qu'une trace n'est pas numérisée (`"numerisee": false`, le cas de toutes aujourd'hui), le jeu ne protège que les cercles et **ne trace pas** de ligne droite entre les ancres.

## Recalages à faire depuis le PC

Le cloud ne télécharge ni les cartes de l'ALSJ ni les images LROC en pleine résolution. Le navigateur du PC peut ouvrir :

- **Yutu-2** (priorité, ±400 m aujourd'hui) : site vedette LROC « Chang'e 4 Landing Site: Zoomable Traverse » (https://www.lroc.asu.edu/featured_sites/view_site/65).
- **Pragyan** : image NAC M1447750764LR (https://lroc.im-ldi.com/images/1314) et images OHRC de l'ISRO.
- **LEV-1, LEV-2, Jinchan** : probablement invisibles depuis l'orbite (quelques dizaines de cm) ; garder « position estimée ».
- **Traces** : mosaïque Lunokhod 2 (https://www.planetary.org/space-images/lunokhod-2-traverse-overview), cartes de traverse Apollo de l'ALSJ.

Après chaque recalage : modifier `rovers.json` (position, `uncertainty_m`, `estimated`, source), puis `--valider-tout`.
