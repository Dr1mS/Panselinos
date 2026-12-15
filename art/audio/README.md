# Sons de l'ère 0 (lot E0-9) : sources et licences

Tous les fichiers de ce dossier sont **générés par script** (`python -I tools/audio/regenerer.py`) ; aucun n'a été téléchargé. `manifest.json` liste chaque fichier avec son canal, sa licence, sa sonie, sa crête et son empreinte SHA-256 ; un son absent du manifeste n'entre pas dans le jeu (`tools/audio/check_audio.py` le refuse).

| Dossier | Contenu | Licence |
|---|---|---|
| `sfx/` | 29 sons : pas, atterrissages, outils, caisse du dépôt, respiration, ventilation, bips du casque, bips Quindar | `projet` : création originale, synthèse par `tools/audio/make_sfx.py`, sans échantillon externe |
| `voix/` | une voix par ligne de P.É.N.É.L.O.P.E. | `voix_piper` : générée avec Piper, voix fr-siwis-medium, voir ci-dessous |
| `voix/prononciation.json` | réécritures avant synthèse | projet |
| `voix/lignes_gdd.json` | exemples de lignes du GDD §1.4, repli tant que E0-6 n'a rien livré | projet |

## Moteur de la voix : Piper, voix fr-siwis-medium (choisi le 15 décembre 2026)

Choisi par Adrien après écoute d'un comparatif (Pico actuel, Pico + radio légère, Piper + radio légère, Piper sans effet) : la voix Pico passée dans l'ancien filtre radio se comprenait mal.

- **Moteur** : Piper (<https://github.com/rhasspy/piper>), paquet PyPI `piper-tts` 1.9.1. Licence **GPL-3.0** : c'est un outil de fabrication, lancé hors du jeu ; il n'est ni livré avec le jeu ni lié à lui. Seuls les `.wav` produits partent dans le jeu.
- **Voix** : `fr_FR-siwis-medium`, téléchargée depuis la publication GitHub `rhasspy/piper` v0.0.2 (`voice-fr-siwis-medium.tar.gz`), contrôlée par SHA-256 dans `tools/audio/make_voice.py`. Hugging Face n'est pas joignable depuis le cloud du projet, d'où cette source.
- **Licence de la voix** : modèle entraîné sur le corpus **SIWIS** (Yamagishi et al.), **CC BY 4.0**, qui autorise l'usage commercial **à condition de créditer**.
- **Crédit à mettre au générique (obligatoire)** : « Voix de P.É.N.É.L.O.P.E. : synthèse Piper, voix fr_FR-siwis-medium entraînée sur le corpus SIWIS (CC BY 4.0) ».
- **Limite connue** : ce modèle ancien n'a pas le tilde des nasales dans sa table de phonèmes (avertissement « Missing phoneme from id map: ̃ ») ; les sons « an », « on », « in » sont un peu aplatis. Si un mot gêne à l'écoute, le corriger dans `voix/prononciation.json`.

## Ancien moteur : SVOX Pico (5 au 15 décembre 2026)

Le script garde Pico en repli (`ENGINE_KIND = "pico"` dans `make_voice.py`, paquet Ubuntu `libttspico-utils`, Apache-2.0 pour le code ; données de langue sans sources, rangées en non-free par Debian). Abandonné pour l'intelligibilité.

## Moteurs écartés

- **Coqui XTTS** : licence CPML, usage non commercial seulement.
- **Kokoro-82M** : poids Apache 2.0, voix française `ff_siwis` (base SIWIS, CC BY 4.0, d'après la fiche du modèle). Compatible avec l'usage commercial et proche de Piper (même base SIWIS), mais Hugging Face n'est pas joignable depuis le cloud du projet.
- **eSpeak NG** : GPL-3.0 (sans effet sur les fichiers produits), mais voix trop robotique.

## Bips Quindar

Hommage aux communications Apollo (GDD §6) : sinus purs de 250 ms, 2 525 Hz à l'ouverture et 2 475 Hz à la fermeture (Wikipédia, « Quindar tones »). Synthétisés, aucune archive NASA utilisée.
