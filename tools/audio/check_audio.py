"""Pansélinos, lot E0-9 : vérifie les sons livrés de l'ère 0.

    python -I tools/audio/check_audio.py

Critères du lot (découpage de la slice de l'ère 0, fiche E0-9) :
- 0 son aérien : chaque fichier est sur un canal contact, casque ou radio, et
  les contacts n'ont presque rien au-dessus de 2 kHz (filtrés en basses fréquences) ;
- chaque fichier a sa licence dans le manifeste, et toute licence autorise l'usage commercial ;
- niveaux normalisés à ±1 dB de la cible de leur catégorie (sonie BS.1770-4) ;
- moins de 50 ms entre l'appui et le son : les sons d'action démarrent sans blanc (< 5 ms) ;
- chaque ligne de E0-6 a sa voix à jour ;
- moins de 30 Mo de sons pour l'ère 0 (Proposition) ;
- la banque C++ (PanSoundCues.h) et la banque Python (make_sfx.CUES) sont identiques.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_sfx  # noqa: E402
import make_voice  # noqa: E402
import pan_audio as pa  # noqa: E402

BUDGET_BYTES = 30 * 1000 * 1000
LEVEL_TOLERANCE_DB = 1.0
ONSET_MAX_MS = 5.0
CONTACT_HF_MAX_RATIO = 0.01   # part de l'énergie au-dessus de 2 kHz
LOOP_SEAM_MAX = 0.05
CHANNELS = {"contact", "casque", "radio"}
CPP_CHANNEL = {"Contact": "contact", "Helmet": "casque", "Radio": "radio"}


def hf_ratio(x: np.ndarray, sr: int, cutoff: float = 2000.0) -> float:
    spec = np.abs(np.fft.rfft(x)) ** 2
    freqs = np.fft.rfftfreq(x.size, 1.0 / sr)
    total = float(np.sum(spec)) or 1.0
    return float(np.sum(spec[freqs > cutoff])) / total


def parse_cpp_cues(root: str) -> list[tuple[str, str, int, bool]]:
    path = os.path.join(root, "PanselinosPOC", "Source", "PanselinosPOC", "Public", "Audio", "PanSoundCues.h")
    with open(path, encoding="utf-8") as f:
        text = f.read()
    pat = re.compile(r'\{\s*CueId::\w+,\s*"(\w+)",\s*SoundChannel::(\w+),\s*(\d+),\s*(true|false)\s*\}')
    return [(k, CPP_CHANNEL[c], int(n), b == "true") for k, c, n, b in pat.findall(text)]


def check(root: str) -> list[str]:
    errors: list[str] = []
    art = os.path.join(root, "art", "audio")
    with open(os.path.join(art, "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    licences = manifest["licences"]
    for name, lic in licences.items():
        if lic.get("usage_commercial") is not True:
            errors.append(f"licence {name} : usage commercial non établi")

    listed = set()
    total = 0
    for e in manifest["fichiers"]:
        rel = e["fichier"]
        listed.add(rel)
        path = os.path.join(art, rel)
        where = f"{rel} :"
        if not os.path.exists(path):
            errors.append(f"{where} absent")
            continue
        if pa.sha256_file(path) != e["sha256"]:
            errors.append(f"{where} empreinte différente du manifeste (relancer regenerer.py)")
        if e.get("licence") not in licences:
            errors.append(f"{where} licence inconnue {e.get('licence')!r}")
        if e.get("canal") not in CHANNELS:
            errors.append(f"{where} canal {e.get('canal')!r} : seuls contact, casque et radio existent (silence lunaire)")
        target = make_sfx.CATEGORY_LUFS.get(e.get("categorie"))
        if target is None or e.get("cible_lufs") != target:
            errors.append(f"{where} catégorie ou cible de sonie incohérente")
            continue
        total += os.path.getsize(path)
        x, sr = pa.read_wav(path)
        lufs = pa.loudness_lufs(x, sr)
        if abs(lufs - target) > LEVEL_TOLERANCE_DB:
            errors.append(f"{where} {lufs:.2f} LUFS, cible {target} ± {LEVEL_TOLERANCE_DB}")
        if pa.peak_dbfs(x) > -1.0:
            errors.append(f"{where} crête au-dessus de -1 dBFS")
        if e["categorie"] in ("outil", "pas", "atterrissage", "bip", "quindar", "depot") and pa.onset_ms(x, sr) > ONSET_MAX_MS:
            errors.append(f"{where} commence par {pa.onset_ms(x, sr):.1f} ms de blanc (latence)")
        if e["canal"] == "contact" and hf_ratio(x, sr) > CONTACT_HF_MAX_RATIO:
            errors.append(f"{where} contact trop riche en aigus ({hf_ratio(x, sr):.3f} au-dessus de 2 kHz)")
        if e.get("boucle") and pa.loop_seam_jump(x) > LOOP_SEAM_MAX:
            errors.append(f"{where} boucle avec un saut au raccord")

    for sub in ("sfx", "voix"):
        d = os.path.join(art, sub)
        for name in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if name.endswith(".wav") and f"{sub}/{name}" not in listed:
                errors.append(f"{sub}/{name} : fichier son sans entrée au manifeste (donc sans licence)")
    if total != manifest.get("total_octets"):
        errors.append("total_octets du manifeste périmé")
    if total > BUDGET_BYTES:
        errors.append(f"{total / 1e6:.1f} Mo de sons : au-dessus du budget de {BUDGET_BYTES / 1e6:.0f} Mo")

    # Banque C++ = banque Python, et chaque son de la banque a ses fichiers.
    cpp = [c for c in parse_cpp_cues(root) if c[0] != "voix"]
    py = [(k, ch, n, loop) for k, ch, _cat, n, loop in make_sfx.CUES]
    if cpp != py:
        errors.append(f"banque C++ (PanSoundCues.h) différente de make_sfx.CUES :\n  C++ {cpp}\n  Py  {py}")
    for key, _ch, _cat, n, _loop in make_sfx.CUES:
        for v in range(1, n + 1):
            if "sfx/" + make_sfx.file_name(key, v, n) not in listed:
                errors.append(f"{key} variante {v} : pas de fichier au manifeste")

    # Voix : une par ligne de E0-6, à jour ; et présentes au manifeste.
    errors += make_voice.verify(root)
    with open(make_voice.data_path(root), encoding="utf-8") as f:
        voice = json.load(f)
    for key, v in voice["lignes"].items():
        if v["fichier"] not in listed:
            errors.append(f"voix {key} absente du manifeste")
    return errors


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--racine", default=make_voice.repo_root())
    args = ap.parse_args()
    errors = check(args.racine)
    for e in errors:
        print("ERREUR", e)
    if errors:
        print(f"{len(errors)} erreur(s)")
        return 1
    with open(os.path.join(args.racine, "art", "audio", "manifest.json"), encoding="utf-8") as f:
        m = json.load(f)
    print(f"sons de l'ère 0 : OK ({len(m['fichiers'])} fichiers, {m['total_octets'] / 1e6:.2f} Mo)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
