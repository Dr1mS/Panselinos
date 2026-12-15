# Lot E0-21 : art et son du hub

Ce que le joueur voit et sent autour du QG de l'ère 0 : la fusée qui se remplit
puis décolle, la nappe d'éjectas qui file au ras du sol, la traînée, le petit
éclat sur la Terre à la livraison, la trémie et le convoyeur, la capsule de la
station qui se pose. Plan validé du hub : https://claude.ai/artifact/Wq9ynB3QRbu3MuLasFQqTB
(section « Découpage en lots »). Critère d'Adrien : **le monde doit devenir
vivant par notre passage**, et le décollage doit être très visuel.

Tout ce qui n'est pas écrit dans le GDD v0.10 est une **Proposition** : formes
et tailles des fusées, réglages des effets, sons, répliques, auréole.

Comme les autres lots : un cœur C++17 pur (sans Unreal), testé ici, et une colle
Unreal à faire sur le PC (vague 3, voir [INTEGRATION.md](INTEGRATION.md)). Le
module ne dépend pas de la PR 24 (fusée, pas encore sur main) : il prend ses
propres entrées, que la colle remplit avec les événements `fusee_*` et la vue du
pas de tir d'E0-16.

## Fichiers

| Où | Quoi |
|---|---|
| `PanselinosPOC/Data/HubArt/hub_art.json` | Réglages (entiers, une `_note` par section) : 4 fusées, pas de tir, vol, panache, souffle, trémie, Terre, capsule, son. |
| `Public|Private/HubArt/PanHubArtSettings.*` | Lecture du JSON (champ inconnu, doublon ou hors bornes = erreur), curseurs de réalisme. |
| `Public|Private/HubArt/PanHubArtFx.*` | Les effets, en fonctions pures du temps : `RocketShow` (vol et traînée), `BlastSpray` et `BlastHalo` (souffle), `EvaluatePad` (érecteur, jauge, feux, dégazage), `HopperPour` et `ConveyorPackets`, `CapsuleAt` et `CapsuleBlast`, `EarthFlashAt`. |
| `Public|Private/HubArt/PanHubAudio.*` | `HubAudio` : quand et à quel gain jouer les sons du hub, selon la distance et si l'auditeur a les pieds au sol. |
| `Public|Private/HubArt/PanHubArtScene.*` | `HubArtScene` : tient les effets en cours et rend une image (`HubArtFrame`) à n'importe quel instant ; même entrée, même image chez tous les joueurs. |
| `art/hub/meshes/*.glb`, `art/hub/textures/` | 15 maillages glTF (4 fusées, pas de tir, érecteur, trémie, convoyeur, silo, capsule de la station, capsule de module, hall, garage, tunnel) et 3 textures. Écrits par `make_meshes.py`, sommes dans `art/hub/manifest.json`. |
| ~~`PanselinosPOC/Data/Narrative/hub_ere0.json`~~ | 14 répliques de P.É.N.É.L.O.P.E., fusionnées dans `ere0.json` par le lot E0-23. |
| `art/audio/sfx/` (E0-9) | 7 sons : `fusee_grondement`, `fusee_grenaille`, `capsule_contact`, `convoyeur` (contact), `bip_compte_a_rebours`, `bip_livraison`, `bip_silo_plein` (casque). Recettes dans `tools/audio/make_sfx.py`. |
| `tools/hubart/` | Tests, `hubart_dump` (scénario de démonstration), `make_meshes.py`, aperçu three.js (`apercu/`). |

## Ce qui est réel, ce qui est un écart

Réel (pilier 5 du GDD, §6 : aucun son aérien) :

- **Vide** : les éjectas sont balistiques, en nappe rasante (1 à 7°), sans
  volute ni nuage qui stagne. Ils retombent en paraboles sous 1,62 m/s².
  Vitesses de 30 à 250 m/s, réparties en log (beaucoup de lents, quelques très
  rapides), d'après les mesures du souffle d'Apollo 12 sur Surveyor 3
  (Immer et al., Icarus 2011) et les travaux de Metzger (NASA NTRS).
- **Lumière** : le panache n'est visible que là où le Soleil l'éclaire. De nuit,
  la fusée « s'allume » en sortant de l'ombre de la Lune, à l'altitude
  R(1/cos δ − 1) (`SunlitAltitude`, R = 1 737,4 km : environ 6,6 km pour un
  Soleil à −5°).
- **Auréole** : le souffle laisse un halo plus clair autour du pas de tir, qui
  grandit à chaque décollage. C'est ce que LRO photographie autour des sites
  d'atterrissage (« blast zones », LROC, par exemple Chang'e 3).
- **Son** : la fusée ne s'entend pas dans l'air. Le grondement arrive par les
  pieds, **après** la flamme : l'onde traverse le régolithe à environ 100 m/s
  (sismique active d'Apollo 14, 16 et 17). En l'air (saut), on ne sent plus
  rien (fondu de 80 ms). La grenaille qui retombe se sent à travers la coque.
- **Fusées** : pas d'ailerons (pas d'air), isolant en feuille dorée (MLI),
  poussière sur le bas des coques (couleur de sommet `COLOR_0`).

Écarts assumés (Proposition) :

- **Traînée persistante** : en vrai, les gaz se dispersent en 1 à 2 s. Par
  défaut elle reste 12 s pour qu'on suive la fusée des yeux. Curseur
  `RealismSliders::Trail` (0 = réel 1,5 s, 1 = 12 s), à brancher sur les
  curseurs du créateur.
- **Éclat sur la Terre** à la livraison (le plan le demande) : invisible en
  vrai à 384 000 km. Petit, bref, avec un anneau.
- **Poussière plus visible** : curseur `DustVisibility` (jusqu'à ×3 grains, ×2
  taille), désactivé par défaut.
- Un sprite de souffle figure un **paquet de fines** qui s'étale et pâlit en
  s'éloignant, pas un grain unique (sinon la nappe serait invisible à 50 m).

## Le décollage, seconde par seconde (Gros-porteur, réglages par défaut)

1. **Chargement** (E0-16 : préparation 9 s, chargement ≥ 3 s) : l'érecteur se
   dresse, la jauge ambrée monte avec le remplissage.
2. **Compte à rebours** (3 s) : feux à 1 Hz puis 4 Hz la dernière seconde,
   bips dans le casque jusqu'à 150 m, dégazage qui s'évapore aussitôt.
3. **Allumage** (0,4 s), maintien sur la dalle (0,6 s), montée verticale
   jusqu'à 3 s, bascule vers la Terre jusqu'à 9 s, extinction à 40 s. La fusée
   vise la Terre (en montant d'au moins 20° pour ne pas raser le sol), ou le
   sud si la Terre est sous l'horizon.
4. **Souffle** tant que la tuyère est à moins de 12 diamètres du sol : nappe
   d'éjectas, plus légère si le sol autour est déjà propre (35 % sur sol nettoyé,
   jamais zéro : il reste des fines).
5. **De loin**, la fusée devient un point lumineux ; la traînée s'étale et
   pâlit.
6. **Livraison** (fusee_livree, 90 s après le départ en jeu) : éclat sur la
   Terre, bip de livraison pour toute l'équipe, réplique radio.

## Points ouverts (à trancher par Adrien)

1. **L'auréole compte-t-elle comme surface nettoyée ?** Défaut : non, purement
   visuelle (sinon les fusées nettoient à la place des joueurs et faussent
   l'équilibrage d'E0-17).
2. **Traînée** : persistante par défaut (12 s) ou réelle (1,5 s) ?
3. **Éclat sur la Terre** : garder cet écart au réel (défaut : oui, petit) ?
4. Les chiffres des fusées (taille, accélération) ne dépendent pas des charges ;
   E0-17 peut recaler les charges sans toucher à ce lot.

## Tests

    cmake -S tools/hubart -B build/hubart && cmake --build build/hubart && ctest --test-dir build/hubart

`test_hubart` : 192 vérifications (réglages, lumière, vol des 4 fusées,
traînée, souffle et auréole, pas de tir, trémie et convoyeur, éclat, capsule,
son, déterminisme de la scène). Vérifié avec g++ et clang++, en C++17 et C++20,
avec les avertissements stricts des autres lots (`-Werror`, `-Wconversion`,
`-Wsign-conversion`, `-Wold-style-cast`, `-Wshadow`).

    python3 -I tools/hubart/make_meshes.py              # réécrit art/hub/
    python3 -I tools/hubart/make_meshes.py --verifier   # compare à art/hub/manifest.json

## Aperçu (pas une capture d'Unreal)

`hubart_dump` joue un décollage complet avec le vrai cœur (vol raccourci à 24 s
pour l'aperçu) et écrit `scene.json` + `sprites.bin` ; `apercu/` les rend avec
three.js 0.170 et les maillages de `art/hub/`, `apercu/mixer.py` fait la bande
son avec les vrais .wav et les commandes de `HubAudio`.

    build/hubart/hubart_dump PanselinosPOC/Data/HubArt/hub_art.json <dossier>/data 30 [nuit]
    # dans <dossier> : index.html, apercu.js, tourner.cjs, lien art -> art/ du dépôt, npm i three@0.170.0
    python3 -m http.server 8124   # puis : node tourner.cjs <images> 0 1079 1 1280 720
    python3 -I tools/hubart/apercu/mixer.py <dossier>/data/scene.json . son.wav

Empreinte de déterminisme (positions au millimètre, identique en g++, clang,
C++17/20 et en `-ffast-math`) : `hub_art/scene = 5b78f80e4342795d`
(`tools/hubart/empreintes_reference.json`). MSVC à vérifier sur le PC.
