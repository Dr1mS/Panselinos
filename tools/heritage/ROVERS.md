# Sites des rovers lunaires (Proposition du 2026-12-06)

**Ce que fait cet ajout.** Il prépare, au même format que la Base Tranquillité (lot E0-8), les sites patrimoniaux des rovers posés sur la Lune et de leurs atterrisseurs : 13 sites, 26 objets, 8 traces de roues. Les données sont **validées mais pas compilées** dans le jeu : la slice de l'ère 0 ne contient que la Base Tranquillité, et le fil POC décide quand les compiler (voir [INTEGRATION_ROVERS.md](INTEGRATION_ROVERS.md)).

| Fichier | Contenu |
|---|---|
| `PanselinosPOC/Data/Heritage/rovers.json` | sources, sites, balisages, objets, formes de remplacement, statut de chaque engin, traces |
| `PanselinosPOC/Data/Heritage/textes_rovers_fr.json` | noms, entrées de codex, bandeau de visière proposé, complément « de l'atterrisseur » / « du rover » |
| `tools/heritage/propositions/penelope_rovers.json` | 20 répliques proposées au lot E0-6 (P.É.N.É.L.O.P.E.) |
| `tools/heritage/make_heritage_data.py --valider-tout` | valide `apollo11.json` et `rovers.json` ensemble (test CMake `donnees_rovers`) |

## Ce que dit le GDD, et ce qui est proposé

Le GDD v0.10 (§2.3) liste déjà comme sites patrimoniaux : Apollo 15 (premier LRV, *Fallen Astronaut*), Apollo 16 et 17 (LRV), **Lunokhod 1 et 2** (jalon « robots autonomes »), **Chang'e 3 et 4** avec les rovers Yutu (jalon « face cachée »), Chang'e 5 et 6 (étages de descente, mi-partie) et **Chandrayaan-3** avec Vikram et Pragyan (jalon « pôle Sud »). Sa règle : on balise, on scanne, on nettoie autour ; positions tirées des cartes NASA/LROC, sinon « position estimée ».

**Proposition** (absent du GDD) : le site de **SLIM** avec LEV-1 et LEV-2, le mini-rover **Jinchan** de Chang'e 6, les rayons de balisage hors Apollo 17, les textes, et le format des traces.

## Statut des engins (vérifié sur le web le 2026-12-06)

| Engin | Pays | Posé | Statut | Parcouru |
|---|---|---|---|---|
| Lunokhod 1 (Luna 17) | URSS | 17 nov. 1970 | inactif depuis le 14 sept. 1971 ; **réflecteur laser toujours utilisé** depuis 2010 | 10,54 km |
| Lunokhod 2 (Luna 21) | URSS | 15 janv. 1973 | perdu le 11 mai 1973 (surchauffe) ; réflecteur toujours utilisé | 39 km |
| LRV-1 (Apollo 15) | États-Unis | 30 juil. 1971 | garé, inerte | 27,76 km |
| LRV-2 (Apollo 16) | États-Unis | 21 avr. 1972 | garé, inerte | 26,55 km |
| LRV-3 (Apollo 17) | États-Unis | 11 déc. 1972 | garé, inerte | 35,89 km |
| Yutu (Chang'e 3) | Chine | 14 déc. 2013 | immobile depuis janv. 2014, muet depuis mars 2015 ; **l'atterrisseur émet encore** (31 déc. 2025) | 114,8 m |
| Yutu-2 (Chang'e 4) | Chine | 3 janv. 2019 | **probablement immobile** depuis 2025, petits mouvements vus en sept. 2025, aucune fin annoncée | ≥ 1 613 m (sept. 2024) |
| Pragyan (Chandrayaan-3) | Inde | 23 août 2023 | en sommeil depuis le 3 sept. 2023, jamais réveillé | 101,4 m |
| LEV-1, LEV-2 « SORA-Q » (SLIM) | Japon | 19 janv. 2024 | en veille depuis janv. 2024 ; SLIM clos en août 2024 | 7 sauts / quelques m |
| Jinchan (Chang'e 6) | Chine | 1er juin 2024 | courte mission terminée | quelques m |

**Non retenus**, faute d'être arrivés intacts : Pragyan de Chandrayaan-2 (2019), Rashid et SORA-Q de Hakuto-R M1 (2023), Tenacious de Hakuto-R M2 (2025) ; MAPP, AstroAnt et Yaoki d'IM-2 (2025) n'ont pas été déployés, l'atterrisseur s'étant couché. Leurs débris relèvent des « sondes écrasées » du GDD, pas de ce lot.

**À surveiller** : **Chang'e 7** (rover et sauteur, pôle Sud) devait décoller le 24 août 2026 et se poser en fin d'année ; je n'ai trouvé aucune confirmation d'atterrissage au 6 décembre. Griffin-1 (rover FLIP) est annoncé au plus tôt en novembre 2026 et IM-3 (rovers CADRE) a glissé à 2027.

## Règles de balisage (Proposition, sauf Apollo 17)

- **Apollo 17 : 225 m** autour de l'étage de descente, la limite recommandée par la NASA (2011, A3-2B). Seul cas où la NASA fixe un périmètre de site, avec Apollo 11 (75 m).
- **Apollo 15 et 16** : la NASA ne donne que des distances par objet (3 m autour du LM, 1 m autour du LRV). Règle du lot : au moins 75 m, et chaque objet mesuré à 20 m au moins du bord, d'où **155 m** (Apollo 15) et **135 m** (Apollo 16).
- **Atterrisseurs robotiques** : **75 m**, comme la Base Tranquillité.
- **Rover isolé loin de son atterrisseur** (Lunokhod 1 à 2,3 km, Lunokhod 2 à 15 km, Yutu-2 à plus de 385 m) : un site à part, de **30 m**.
- Rayon calme = balisage + 50 m (GDD §6) ; portée de scan = balisage + 75 m ; surface traitée = aire du balisage, au premier scan. Mêmes règles qu'à la Base Tranquillité.
- **Traces de roues** : le GDD les déclare non nettoyables ; la NASA ne les protège pas hors des zones d'exclusion (A3-3). Aucune n'est encore numérisée : le fichier donne la longueur, la voie, les ancres sûres (départ, dernier arrêt) et où trouver le tracé. Le jeu ne doit **pas** tirer de ligne droite entre les ancres.

## Fiches par site

Positions en mètres vers l'est (E) et le nord (N) depuis le centre du site, avec l'incertitude à 1 sigma. **« estimée »** : incertitude au-dessus de 3 m ou position décrite en mots (règle du format). Les objets mesurés par LROC à plus de 3 m sont donc « estimés » au sens du format, même s'ils viennent d'une mesure.

### Hadley (Apollo 15) : `hadley_apollo15`, balisage 155 m

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| Étage de descente de Falcon | 0 | 0 | 1,0 m | LROC 2016 : 26,13239 N 3,63330 E |
| Station ALSEP | -92,3 | 50,6 | 0,5 m | LROC 2016 |
| **LRV-1** | 128,8 | -19,7 | 0,5 m | LROC 2016 : 26,13174 N 3,63803 E |
| Mémorial *Fallen Astronaut* | 128,8 | -13,6 | 4 m, estimée | « about 20 feet north of Rover 1 » (D. Scott, ALSJ) |

LRV : 3,0 m de long, empattement 2,3 m, 1,1 m de haut, roues de 81 cm, 210 kg ; voie ~1,83 m [H]. Traces : 27,76 km en trois sorties, jusqu'à 5 km du LM, à numériser. Bandeau : « Site historique · Apollo 15 (1971) · outils coupés dans le balisage ».

### Descartes (Apollo 16) : `descartes_apollo16`, balisage 135 m

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| Étage de descente d'Orion | 0 | 0 | 3,0 m | LROC 2016 : -8,9734 15,5011 |
| Station ALSEP | -74,9 | -75,8 | 3,0 m | LROC 2016 |
| **LRV-2** | 77,9 | 15,2 | 3,7 m | LROC 2016 : -8,9729 15,5037 |

Traces : 26,55 km. Non placé : la photo de famille de Charles Duke citée par le GDD (position introuvable dans les sources lues ; à chercher dans l'ALSJ).

### Taurus-Littrow (Apollo 17) : `taurus_littrow_apollo17`, balisage 225 m (NASA)

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| Étage de descente de Challenger | 0 | 0 | 3,5 m | LROC 2016 : 20,1911 N 30,7723 E |
| Station ALSEP | -193,5 | 36,4 | 3,5 m | LROC 2016 |
| **LRV-3** | 130,9 | -45,5 | 3,2 m | LROC 2016 : 20,1896 N 30,7769 E |
| Émetteur SEP | 128,1 | 27,3 | 3,7 m | LROC 2016 |

Traces : 35,89 km, nettes sur les images LROC de 2011. Le drapeau debout cité par le GDD n'est pas placé (pas de coordonnée trouvée).

### Luna 17 : `luna17`, 75 m, et Lunokhod 1 : `lunokhod1`, 30 m

| Objet | Position | ± | Source |
|---|---|---:|---|
| Étage d'atterrissage de Luna 17 (rampes déployées) | 38,23764 N 35,00163 O | 0,5 m | LROC 2016 (robots) |
| **Lunokhod 1** | 38,3150 N 35,0081 O, à 2,35 km au nord | 3,8 m | LROC 2016 (robots) |

Lunokhod : 8 roues, ~1,7 × 1,6 × 1,35 m (caisse), 756 kg ; voie ~1,6 m [H]. Traces : 10,54 km, tracé du MIIGAiK et des images LROC NAC, à numériser.

### Luna 21 : `luna21`, 75 m, et Lunokhod 2 : `lunokhod2`, 30 m

| Objet | Position | ± | Source |
|---|---|---:|---|
| Étage d'atterrissage de Luna 21 | 25,9994 N 30,4076 E | 13,4 m | LROC 2016 (robots) |
| **Lunokhod 2** | 25,8323 N 30,9222 E, à 14,9 km en ligne droite | 7,5 m | LROC 2016 (robots) |

Traces : 39 km (42,1 km d'après LRO), mosaïque LROC NAC complète à 1,3 m/pixel. Atterrisseur et rover appartiennent depuis 1993 à un collectionneur privé. L'atterrisseur porte un bas-relief et un emblème : **les formes de remplacement n'en portent aucun**.

### Chang'e 3 : `change3`, 75 m

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| Atterrisseur (encore actif) | 0 | 0 | 9,1 m | LROC 2016 : 44,1214 N 19,5117 O |
| **Yutu** | -10,9 | -18,2 | 12,9 m | LROC 2016 : 44,1208 N 19,5122 O |

Yutu : 1,5 × 1,0 m, mât à ~1,5 m, 140 kg. Traces : boucle de 114,8 m.

### Chang'e 4 : `change4`, 75 m, et Yutu-2 : `yutu2`, 30 m

| Objet | Position | ± | Source |
|---|---|---:|---|
| Atterrisseur | 45,4562 S 177,5885 E | 6,5 m | LROC 2020 (±13 m à 95 %) |
| **Yutu-2** | ~385 m au nord-ouest, **à recaler** | 400 m, estimée | LROC 2020, Space.com |

Liu et al. (2019) donnent 45,4446 S 177,5991 E dans le repère des cartes de Chang'e 2, soit ~420 m d'écart : on garde LROC, cohérent avec le reste du jeu ; seule l'altitude (-5 935 m) est reprise, à titre indicatif. **Yutu-2 est la position la plus faible du lot** : la dernière mesure trouvée date d'octobre 2020 (385 m de l'atterrisseur, vers le nord-ouest), et le rover a roulé ~1,1 km de plus. Recalage : site vedette LROC « Chang'e 4 Landing Site: Zoomable Traverse ».

### Point Shiv Shakti (Chandrayaan-3) : `shiv_shakti`, 75 m

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| Vikram | 0 | 0 | 10 m [H] | LROC : 69,3741 S 32,32 E, 532 m |
| **Pragyan** | 0 | 15 | 15 m, estimée | garé au nord (Stooke 2025) ; distance non publiée |

Pragyan : 0,92 × 0,75 × 0,40 m, 26 kg, 6 roues. Traces : 101,4 m (sud jusqu'au cratère South, retour, cratère West, garage au nord), à numériser depuis la carte de l'ISRO et Stooke 2025. Position finale visible sur les images OHRC et LRO : à recaler.

### SLIM, cratère Shioli : `slim_shioli`, 75 m (Proposition)

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| SLIM (posé sur le nez) | 0 | 0 | 10 m [H] | LROC : 13,3160 S 25,2510 E, -912 m |
| LEV-1 (sauteur) | -8 | 6 | 15 m, estimée | position non publiée |
| LEV-2 « SORA-Q » (250 g) | 4 | -3 | 10 m, estimée | position non publiée |

### Chang'e 6 : `change6`, 75 m

| Objet | E | N | ± | Source |
|---|---:|---:|---:|---|
| Atterrisseur | 0 | 0 | 30 m | LROC : 41,6385 S 153,9852 O, -5 256 m |
| Jinchan (~5 kg) | 5 | -3 | 10 m, estimée | position non publiée |

## Formes de remplacement et modèles

Chaque objet a des formes simples (boîtes, cylindres, sphères) aux dimensions publiées ou approchées. **Aucun modèle 3D n'est proposé** et le manifeste `art/heritage/manifest.json` n'est pas modifié. Pour un modèle futur : pas de logo, de drapeau ni d'insigne d'agence sur les engins, en dehors de ce que le GDD prévoit pour les drapeaux Apollo.

## Ce qui reste à faire

1. **Recaler Yutu-2** (priorité), Pragyan, LEV-1, LEV-2 et Jinchan sur les images LROC ou OHRC, depuis le PC (le navigateur du PC ouvre les pages LROC ; le cloud ne télécharge ni les cartes ni les PDF de l'ALSJ).
2. **Numériser les traces** (format `points` prévu dans `rovers.json`) : Lunokhod 2 et les trois LRV d'abord, ce sont les plus visibles.
3. Placer les autres objets cités par le GDD : rétroréflecteur d'Apollo 15, drapeau d'Apollo 17, photo de Charles Duke, puis le site de Chang'e 5.
4. Revoir le statut de Chang'e 7, Griffin-1 et IM-3 quand ils se seront posés.
