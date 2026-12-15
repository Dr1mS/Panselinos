"""Pansélinos, lot E0-9 : régénère tous les sons de l'ère 0 et leur manifeste.

    python -I tools/audio/regenerer.py            # sons, voix (lignes changées), manifeste
    python -I tools/audio/regenerer.py --tout     # refait aussi toutes les voix
    python -I tools/audio/check_audio.py          # vérifie le résultat

Écrit art/audio/sfx/*.wav, art/audio/voix/*.wav, art/audio/manifest.json et
PanselinosPOC/Data/Audio/voix_penelope.json.
"""

from __future__ import annotations

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_sfx  # noqa: E402
import make_voice  # noqa: E402
import pan_audio as pa  # noqa: E402

VERIFIED_ON = "2026-12-05"

LICENCES = {
    "projet": {
        "nom": "Création originale du projet Pansélinos",
        "usage_commercial": True,
        "detail": "Sons synthétisés par les scripts de tools/audio/, sans aucun échantillon externe. Propriété du projet.",
    },
    "voix_piper": {
        "nom": "Voix générée hors ligne avec Piper, voix fr-FR SIWIS (medium)",
        "usage_commercial": True,
        "moteur": "piper-tts 1.9.1 (PyPI), modèle fr-siwis-medium de la publication v0.0.2 de rhasspy/piper sur GitHub",
        "licence_moteur": "GPL-3.0-or-later pour piper-tts : outil de fabrication hors jeu, ni livré ni lié au jeu (comme Sculta). Le modèle de voix est entraîné sur la base SIWIS French Speech Synthesis (Université d'Édimbourg), sous CC BY 4.0 d'après la fiche du modèle (MODEL_CARD).",
        "sortie": "Les fichiers produits sont des créations du projet ; la CC BY 4.0 de la base SIWIS demande de la créditer.",
        "attribution": "Mention à mettre au générique : « Voix de P.É.N.É.L.O.P.E. : synthèse Piper, voix entraînée sur la base SIWIS French Speech Synthesis (University of Edinburgh), CC BY 4.0 ».",
        "sources": [
            "https://github.com/rhasspy/piper/releases/tag/v0.0.2",
            "https://datashare.is.ed.ac.uk/handle/10283/2353",
            "https://creativecommons.org/licenses/by/4.0/",
        ],
        "verifie_le": "2026-12-15",
    },
    "voix_pico": {
        "nom": "Voix générée hors ligne avec SVOX Pico (Apache-2.0)",
        "usage_commercial": True,
        "moteur": "SVOX Pico, voix fr-FR (AOSP platform/external/svox), paquet Ubuntu libttspico-utils",
        "licence_moteur": "Apache-2.0 pour le code (SVOX AG 2008-2009, The Android Open Source Project 2009). Les données de langue (pico/lang/) sont publiées dans AOSP sous Apache-2.0, mais sans leurs sources de fabrication : Debian les range pour cela dans non-free, en les déclarant librement redistribuables.",
        "sortie": "Les fichiers produits sont des créations du projet : la licence Apache-2.0 couvre le logiciel, pas ce qu'il produit. Le moteur n'est ni livré ni lié au jeu.",
        "attribution": "Mention conseillée au générique (Proposition) : « Voix de P.É.N.É.L.O.P.E. : synthèse SVOX Pico, Apache License 2.0 ».",
        "sources": [
            "https://android.googlesource.com/platform/external/svox/",
            "/usr/share/doc/libttspico0t64/copyright (paquet Ubuntu 24.04 libttspico0t64 1.0+git20130326-14.1build1)",
            "https://www.apache.org/licenses/LICENSE-2.0",
        ],
        "verifie_le": VERIFIED_ON,
    },
}


def describe(root: str, rel: str) -> dict:
    path = os.path.join(root, "art", "audio", rel)
    x, sr = pa.read_wav(path)
    return {
        "octets": os.path.getsize(path),
        "sha256": pa.sha256_file(path),
        "frequence_hz": sr,
        "duree_ms": int(round(1000.0 * x.size / sr)),
        "lufs": round(pa.loudness_lufs(x, sr), 2),
        "crete_dbfs": round(pa.peak_dbfs(x), 2),
    }


def write_manifest(root: str, sfx_entries: list[dict], voice: dict) -> dict:
    files = []
    for e in sfx_entries:
        e = dict(e)
        e["cible_lufs"] = make_sfx.CATEGORY_LUFS[e["categorie"]]
        e.update(describe(root, e["fichier"]))
        files.append(e)
    for key, v in voice["lignes"].items():
        e = {
            "fichier": v["fichier"],
            "cle": "voix_" + key,
            "ligne": key,
            "variante": 1,
            "canal": "radio",
            "categorie": "voix",
            "boucle": False,
            "origine": f"tools/audio/make_voice.py : {make_voice.ENGINE} ({voice['version_moteur']}), filtre radio v{make_voice.FILTER_VERSION}, ligne de {voice['source_lignes']}",
            "licence": "voix_piper" if make_voice.ENGINE_KIND == "piper" else "voix_pico",
            "cible_lufs": make_sfx.CATEGORY_LUFS["voix"],
        }
        e.update(describe(root, e["fichier"]))
        files.append(e)
    files.sort(key=lambda e: e["fichier"])
    manifest = {
        "_note": "Écrit par tools/audio/regenerer.py (lot E0-9), ne pas éditer. Un fichier son n'entre dans le jeu que s'il est ici, avec sa licence.",
        "version": 1,
        "canaux": {
            "contact": "transmis par le corps et la combinaison (pas, outils, caisse du dépôt), filtré en basses fréquences",
            "casque": "intérieur du casque (respiration, ventilation, bips)",
            "radio": "bips Quindar et voix de P.É.N.É.L.O.P.E.",
        },
        "licences": LICENCES,
        "total_octets": sum(e["octets"] for e in files),
        "fichiers": files,
    }
    with open(os.path.join(root, "art", "audio", "manifest.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
        f.write("\n")
    return manifest


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--racine", default=make_voice.repo_root())
    ap.add_argument("--tout", action="store_true", help="régénérer aussi toutes les voix")
    ap.add_argument("--narratif", help="fichier ou dossier de lignes de E0-6 (par défaut PanselinosPOC/Data/Narrative/)")
    args = ap.parse_args()
    sfx = make_sfx.build(args.racine)
    voice = make_voice.build(args.racine, args.tout, narrative=args.narratif)
    m = write_manifest(args.racine, sfx, voice)
    print(f"{len(m['fichiers'])} fichiers, {m['total_octets'] / 1e6:.2f} Mo")
    return 0


if __name__ == "__main__":
    sys.exit(main())
