# Sons de l'ère 0 (lot E0-9) : sources et licences

Tous les fichiers de ce dossier sont **générés par script** (`python -I tools/audio/regenerer.py`) ; aucun n'a été téléchargé. `manifest.json` liste chaque fichier avec son canal, sa licence, sa sonie, sa crête et son empreinte SHA-256 ; un son absent du manifeste n'entre pas dans le jeu (`tools/audio/check_audio.py` le refuse).

| Dossier | Contenu | Licence |
|---|---|---|
| `sfx/` | 29 sons : pas, atterrissages, outils, caisse du dépôt, respiration, ventilation, bips du casque, bips Quindar | `projet` : création originale, synthèse par `tools/audio/make_sfx.py`, sans échantillon externe |
| `voix/` | une voix par ligne de P.É.N.É.L.O.P.E. | `voix_pico` : générée avec SVOX Pico, voir ci-dessous |
| `voix/prononciation.json` | réécritures avant synthèse | projet |
| `voix/lignes_gdd.json` | exemples de lignes du GDD §1.4, repli tant que E0-6 n'a rien livré | projet |

## Moteur de la voix : SVOX Pico (vérifié le 5 décembre 2026)

- **Ce que c'est** : le moteur de synthèse vocale d'Android (SVOX AG, publié par l'Android Open Source Project en 2009), voix française fr-FR. Source : <https://android.googlesource.com/platform/external/svox/>. Installé ici par le paquet Ubuntu 24.04 `libttspico-utils` 1.0+git20130326-14.1build1 (archive Ubuntu, 4,6 Mo téléchargés).
- **Licence** : Apache License 2.0 (<https://www.apache.org/licenses/LICENSE-2.0>), qui autorise l'usage commercial. Fichier de copyright Debian/Ubuntu (`/usr/share/doc/libttspico0t64/copyright`) : `Files: *` sous Apache-2.0 (SVOX AG 2008-2009, The Android Open Source Project 2009).
- **Nuance** : pour les données de langue (`pico/lang/*`), le même fichier note qu'elles « se disent Apache-2.0 mais le code source n'est pas inclus », et les déclare redistribuables ; c'est pour cela que Debian classe le paquet dans non-free. Cela touche la liberté de modifier les voix, pas le droit d'utiliser le moteur commercialement.
- **Ce qui part dans le jeu** : seulement les fichiers `.wav` produits. La licence Apache couvre le logiciel, pas ce qu'il produit ; le moteur n'est ni livré avec le jeu ni lié à lui.
- **Mention conseillée au générique** (Proposition, pas une obligation de la licence) : « Voix de P.É.N.É.L.O.P.E. : synthèse SVOX Pico, Apache License 2.0 ».

## Moteurs écartés

- **Coqui XTTS** : licence CPML, usage non commercial seulement.
- **Kokoro-82M** : poids Apache 2.0, voix française `ff_siwis` (base SIWIS, CC BY 4.0, d'après la fiche du modèle). Compatible avec l'usage commercial, plus naturelle, mais Hugging Face n'est pas joignable depuis le cloud du projet ; à réessayer depuis le PC si la voix Pico déplaît.
- **eSpeak NG** : GPL-3.0 (sans effet sur les fichiers produits), mais voix trop robotique.

## Bips Quindar

Hommage aux communications Apollo (GDD §6) : sinus purs de 250 ms, 2 525 Hz à l'ouverture et 2 475 Hz à la fermeture (Wikipédia, « Quindar tones »). Synthétisés, aucune archive NASA utilisée.
