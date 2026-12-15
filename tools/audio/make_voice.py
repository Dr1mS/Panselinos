"""Pansélinos, lot E0-9 : voix synthétique de P.É.N.É.L.O.P.E., générée hors ligne.

Une seule commande régénère la voix quand E0-6 change ses lignes :

    python -I tools/audio/make_voice.py              # ne refait que les lignes changées
    python -I tools/audio/make_voice.py --tout       # refait tout
    python -I tools/audio/make_voice.py --verifier   # échoue si une ligne n'a pas sa voix à jour (sans synthèse)

Chaîne : lignes de PanselinosPOC/Data/Narrative/*.json (E0-6 ; repli sur les
exemples du GDD §1.4 tant que le dossier n'existe pas) -> texte parlé
(voix_texte.py) -> synthèse Piper, voix fr-FR SIWIS (lot E0-23 ; voir
art/audio/README.md) -> filtre radio léger -> sonie -20 LUFS -> art/audio/voix/<cle>.wav,
et PanselinosPOC/Data/Audio/voix_penelope.json (durées pour E0-6, fichiers
pour le composant de son).

Le moteur : paquet PyPI piper-tts (outil hors jeu, GPL-3.0, jamais livré) et
la voix fr-siwis-medium, téléchargée une fois par --telecharger-voix depuis la
publication v0.0.2 de rhasspy/piper sur GitHub (somme SHA-256 vérifiée).
--verifier n'a pas besoin du moteur. L'ancien moteur SVOX Pico reste
utilisable (ENGINE_KIND = "pico").
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pan_audio as pa  # noqa: E402
import voix_texte as vt  # noqa: E402
from make_sfx import CATEGORY_LUFS, QUINDAR_MS  # noqa: E402

# Moteur (lot E0-23, décision d'Adrien attendue sur le comparatif A/B/C/D) :
# Piper et la voix SIWIS sont bien plus intelligibles que Pico (2009, 16 kHz).
ENGINE_KIND = "piper"
PIPER_VOICE = "fr-siwis-medium"
PIPER_URL = "https://github.com/rhasspy/piper/releases/download/v0.0.2/voice-fr-siwis-medium.tar.gz"
PIPER_SHA256 = {
    "fr-siwis-medium.onnx": "013fdeb821c0858b96a6a184d29de17dc97236f8911975c7df3346ace9ace06f",
    "fr-siwis-medium.onnx.json": "a1797109c75be079ea47c7ca254a9f0dac95e68f5558b992a9e7af1dac7568ca",
}
ENGINE = "piper fr-siwis-medium" if ENGINE_KIND == "piper" else "svox-pico fr-FR"
FILTER_VERSION = 2   # v1 : bande 300-3 000 Hz saturée ; v2 (E0-23) : radio légère, plus intelligible
GAP_MS = 50          # entre le bip d'ouverture et la voix, et entre la voix et la fin prévue
LEAD_MS = 120        # souffle radio avant la voix (ouverture du canal)
TAIL_MS = 150        # souffle radio après la voix
SPOKEN_SR = 22050 if ENGINE_KIND == "piper" else 16000   # fréquence native du moteur

# Interprétation selon le "ton" de la ligne (E0-6). Pico : niveaux SSML, 100 = normal ;
# Piper : length_scale (1 = débit de la voix, plus grand = plus lent).
# Proposition : l'humour un peu plus enjoué, le ton sobre (sites historiques) plus posé.
if ENGINE_KIND == "piper":
    TONES = {
        "humour": {"length_scale": 1.0},
        "sobre": {"length_scale": 1.08},
        None: {"length_scale": 1.03},
    }
else:
    TONES = {
        "humour": {"pitch": 104, "speed": 98},
        "sobre": {"pitch": 96, "speed": 92},
        None: {"pitch": 100, "speed": 96},
    }


def repo_root() -> str:
    return os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def load_dictionary(root: str) -> dict[str, str]:
    with open(os.path.join(root, "art", "audio", "voix", "prononciation.json"), encoding="utf-8") as f:
        return json.load(f)["entrees"]


def line_sources(root: str, narrative: str | None = None) -> tuple[list[str], str]:
    """Fichiers de lignes : --narratif (fichier ou dossier), sinon Data/Narrative/ de
    l'arbre, sinon les exemples du GDD. --narratif sert à générer depuis la
    branche de E0-6 sans copier ses fichiers dans les dossiers de ce lot."""
    if narrative:
        if os.path.isdir(narrative):
            files = sorted(os.path.join(narrative, n) for n in os.listdir(narrative) if n.endswith(".json"))
        else:
            files = [narrative]
        return files, "PanselinosPOC/Data/Narrative/ (E0-6)"
    files = vt.narrative_files(root)
    if files:
        return files, "PanselinosPOC/Data/Narrative/ (E0-6)"
    return [os.path.join(root, "art", "audio", "voix", "lignes_gdd.json")], GDD_SOURCE


GDD_SOURCE = "exemples du GDD v0.10 §1.4 (repli en attendant E0-6)"


def tone_params(line: dict) -> dict:
    return TONES.get(line.get("ton"), TONES[None])


def fingerprint(spoken: str, params: dict) -> str:
    return pa.sha256_text(json.dumps({"texte_dit": spoken, "ton": params, "moteur": ENGINE,
                                      "filtre": FILTER_VERSION}, sort_keys=True, ensure_ascii=False))


def piper_dir(root: str | None = None) -> str:
    """Dossier local de la voix Piper (hors dépôt : tools/audio/.voix_piper/, ou PAN_PIPER_DIR)."""
    return os.environ.get("PAN_PIPER_DIR") or os.path.join(root or repo_root(), "tools", "audio", ".voix_piper")


def download_piper_voice(root: str | None = None) -> str:
    d = piper_dir(root)
    os.makedirs(d, exist_ok=True)
    if all(os.path.exists(os.path.join(d, n)) and pa.sha256_file(os.path.join(d, n)) == h for n, h in PIPER_SHA256.items()):
        return d
    with tempfile.TemporaryDirectory() as tmp:
        arch = os.path.join(tmp, "voix.tar.gz")
        urllib.request.urlretrieve(PIPER_URL, arch)
        with tarfile.open(arch) as t:
            for name, h in PIPER_SHA256.items():
                member = t.getmember(name)
                data = t.extractfile(member).read()
                if pa.sha256_bytes(data) != h:
                    raise SystemExit(f"{name} : somme SHA-256 inattendue, téléchargement refusé")
                with open(os.path.join(d, name), "wb") as f:
                    f.write(data)
    return d


_PIPER = {}


def piper_voice():
    if "voice" not in _PIPER:
        try:
            from piper import PiperVoice  # noqa: E402  (piper-tts, outil hors jeu)
        except ImportError:
            raise SystemExit("piper-tts introuvable : pip install -r tools/audio/requirements.txt, ou lancer --verifier")
        model = os.path.join(piper_dir(), PIPER_VOICE + ".onnx")
        if not os.path.exists(model):
            raise SystemExit("voix Piper absente : lancer make_voice.py --telecharger-voix")
        _PIPER["voice"] = PiperVoice.load(model)
    return _PIPER["voice"]


def engine_version() -> str:
    if ENGINE_KIND == "piper":
        try:
            import importlib.metadata as md
            return f"piper-tts {md.version('piper-tts')}, voix {PIPER_VOICE} (rhasspy/piper v0.0.2)"
        except Exception:  # noqa: BLE001
            return "inconnue"
    try:
        out = subprocess.run(["dpkg-query", "-W", "-f=${Version}", "libttspico-utils"],
                             capture_output=True, text=True, check=True)
        return "libttspico-utils " + out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "inconnue"


def synthesize(spoken: str, params: dict) -> np.ndarray:
    if ENGINE_KIND == "piper":
        from piper import SynthesisConfig
        import logging
        logging.getLogger("piper_tts.phoneme_ids").setLevel(logging.ERROR)
        voice = piper_voice()
        cfg = SynthesisConfig(length_scale=params["length_scale"])  # bruit par défaut : prosodie naturelle, rendu non bit à bit
        chunks = [c.audio_float_array for c in voice.synthesize(spoken, syn_config=cfg)]
        x = np.concatenate(chunks).astype(np.float64) if chunks else np.zeros(1)
        if voice.config.sample_rate != SPOKEN_SR:
            raise SystemExit(f"Piper a rendu {voice.config.sample_rate} Hz, {SPOKEN_SR} attendus")
        return x
    exe = shutil.which("pico2wave")
    if not exe:
        raise SystemExit("pico2wave introuvable : installer libttspico-utils (apt), ou lancer --verifier")
    ssml = f"<pitch level='{params['pitch']}'><speed level='{params['speed']}'>{spoken}</speed></pitch>"
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "ligne.wav")
        subprocess.run([exe, "-l", "fr-FR", "-w", out, ssml], check=True)
        x, sr = pa.read_wav(out)
    if sr != SPOKEN_SR:
        raise SystemExit(f"pico2wave a rendu {sr} Hz, {SPOKEN_SR} attendus")
    return x


def radio_filter(voice: np.ndarray, sr: int, key: str) -> np.ndarray:
    """Canal radio léger (v2, lot E0-23) : bande 200-4 500 Hz, présence vers 2,5 kHz,
    saturation à peine audible, souffle discret qui s'ouvre avant la voix et se
    ferme après (déterministe par clé). La v1 (300-3 000 Hz, saturation 2,2,
    souffle à -34 dB) rendait la voix difficile à comprendre (retour d'Adrien,
    15 décembre 2026 ; STOI 0,90 contre 0,96)."""
    rng = np.random.default_rng(pa.seed_for(key, 7))
    v = pa.trim_silence(voice, sr)
    v = pa.bandpass(v, 200.0, 4500.0, sr, 3)
    v = pa.peak_eq(v, 2500.0, 2.0, 1.0, sr)
    peak = float(np.max(np.abs(v))) or 1.0
    v = np.tanh(1.2 * v / peak) / np.tanh(1.2)
    lead = np.zeros(int(sr * LEAD_MS / 1000))
    tail = np.zeros(int(sr * TAIL_MS / 1000))
    y = np.concatenate([lead, v, tail])
    hiss = pa.bandpass(rng.standard_normal(y.size), 300.0, 3400.0, sr, 2)
    hiss *= 10.0 ** (-48.0 / 20.0) / (float(np.sqrt(np.mean(hiss ** 2))) or 1.0)
    y = y + pa.fade(hiss, sr, 8.0, 15.0)
    return pa.normalize_lufs(y, sr, CATEGORY_LUFS["voix"])


def sequence_ms(voice_ms: int) -> int:
    """Durée annoncée à E0-6 : du début du bip d'ouverture à l'émission de bip_radio Ref 2."""
    return int(QUINDAR_MS) + GAP_MS + voice_ms + GAP_MS


def data_path(root: str) -> str:
    return os.path.join(root, "PanselinosPOC", "Data", "Audio", "voix_penelope.json")


def load_existing(root: str) -> dict:
    p = data_path(root)
    if os.path.exists(p):
        with open(p, encoding="utf-8") as f:
            return json.load(f)
    return {"lignes": {}}


def plan(root: str, narrative: str | None = None) -> tuple[list[dict], str, dict[str, str]]:
    files, source = line_sources(root, narrative)
    lines = vt.load_lines(files)
    dictionary = load_dictionary(root)
    return lines, source, dictionary


def verify(root: str, narrative: str | None = None) -> list[str]:
    """Erreurs si une ligne manque de voix, a une voix périmée, ou si une voix est orpheline.

    Si la table a été faite depuis les lignes de E0-6 mais que l'arbre ne les
    contient pas (branche de ce lot seule, avant intégration), la vérification
    se limite à la cohérence de la table et des fichiers ; elle redevient
    complète dès que Data/Narrative/ est là."""
    table = load_existing(root)
    data = table.get("lignes", {})
    lines, source, dictionary = plan(root, narrative)
    if source == GDD_SOURCE and table.get("source_lignes", GDD_SOURCE) != GDD_SOURCE:
        errors = []
        for k, e in data.items():
            if not os.path.exists(os.path.join(root, "art", "audio", "voix", k + ".wav")):
                errors.append(f"{k} : fichier voix absent")
            if e.get("id") != pa.key_to_id(k):
                errors.append(f"{k} : id {e.get('id')} != KeyToId")
            if e.get("empreinte_texte") != fingerprint(e.get("texte_dit", ""), tone_params(e)):
                errors.append(f"{k} : empreinte incohérente avec texte_dit")
        return errors
    errors = []
    keys = set()
    for ln in lines:
        k = ln["cle"]
        keys.add(k)
        fp = fingerprint(vt.spoken_text(ln, dictionary), tone_params(ln))
        e = data.get(k)
        wav = os.path.join(root, "art", "audio", "voix", k + ".wav")
        if not e:
            errors.append(f"{k} : pas de voix (lancer tools/audio/make_voice.py)")
        elif e.get("empreinte_texte") != fp:
            errors.append(f"{k} : texte changé depuis la dernière génération")
        elif not os.path.exists(wav):
            errors.append(f"{k} : fichier {wav} absent")
        elif e.get("id") != pa.key_to_id(k):
            errors.append(f"{k} : id {e.get('id')} != KeyToId")
    for k in data:
        if k not in keys:
            errors.append(f"{k} : voix sans ligne (orpheline)")
    return errors


def build(root: str, everything: bool = False, log=print, narrative: str | None = None) -> dict:
    lines, source, dictionary = plan(root, narrative)
    out_dir = os.path.join(root, "art", "audio", "voix")
    os.makedirs(out_dir, exist_ok=True)
    old = load_existing(root).get("lignes", {})
    table = {}
    for ln in lines:
        k = ln["cle"]
        spoken = vt.spoken_text(ln, dictionary)
        params = tone_params(ln)
        fp = fingerprint(spoken, params)
        wav = os.path.join(out_dir, k + ".wav")
        prev = old.get(k)
        if not everything and prev and prev.get("empreinte_texte") == fp and os.path.exists(wav):
            table[k] = prev
            continue
        log(f"voix {k}")
        y = radio_filter(synthesize(spoken, params), SPOKEN_SR, k)
        pa.write_wav(wav, y, SPOKEN_SR)
        voice_ms = int(round(1000.0 * y.size / SPOKEN_SR))
        table[k] = {
            "id": pa.key_to_id(k),
            "duree_ms": sequence_ms(voice_ms),
            "voix_ms": voice_ms,
            "fichier": f"voix/{k}.wav",
            "ton": ln.get("ton"),
            "texte_dit": spoken,
            "empreinte_texte": fp,
        }
    keep = {k + ".wav" for k in table}
    for name in os.listdir(out_dir):
        if name.endswith(".wav") and name not in keep:
            os.remove(os.path.join(out_dir, name))  # ligne retirée par E0-6
            log(f"voix retirée {name}")
    data = {
        "_note": "Écrit par tools/audio/make_voice.py (lot E0-9), ne pas éditer. duree_ms = du début du bip d'ouverture à l'émission de bip_radio Ref 2 (E0-6) ; le bip de fermeture (fermeture_ms) suit.",
        "version": 1,
        "moteur": ENGINE,
        "version_moteur": engine_version(),
        "filtre_radio": FILTER_VERSION,
        "source_lignes": source,
        "ouverture_ms": int(QUINDAR_MS),
        "ecart_ms": GAP_MS,
        "fermeture_ms": int(QUINDAR_MS),
        "frequence_hz": SPOKEN_SR,
        "lignes": dict(sorted(table.items())),
    }
    p = data_path(root)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
        f.write("\n")
    return data


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--racine", default=repo_root())
    ap.add_argument("--tout", action="store_true", help="régénérer toutes les lignes")
    ap.add_argument("--verifier", action="store_true", help="vérifier sans synthèse")
    ap.add_argument("--telecharger-voix", action="store_true", help="télécharger la voix Piper (GitHub, SHA-256 vérifié)")
    ap.add_argument("--narratif", help="fichier ou dossier de lignes de E0-6 (par défaut PanselinosPOC/Data/Narrative/)")
    args = ap.parse_args()
    if args.telecharger_voix:
        print("voix Piper :", download_piper_voice(args.racine))
        return 0
    if args.verifier:
        errors = verify(args.racine, args.narratif)
        for e in errors:
            print("ERREUR", e)
        print("voix à jour" if not errors else f"{len(errors)} erreur(s)")
        return 1 if errors else 0
    data = build(args.racine, args.tout, narrative=args.narratif)
    print(f"{len(data['lignes'])} lignes ({data['source_lignes']})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
