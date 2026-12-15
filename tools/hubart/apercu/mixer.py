"""Pansélinos, lot E0-21 : bande son de l'aperçu du décollage.

Rejoue les commandes son écrites par hubart_dump (scene.json, clé « son » :
calculées par Pan::HubArt::HubAudio, donc le vrai retard sismique et les vrais
gains) avec les .wav du jeu (art/audio/), ajoute le fond du casque, la caisse du
dépôt au vidage et les deux répliques radio de P.É.N.É.L.O.P.E. (bips Quindar
autour de la voix, comme E0-6/E0-9). Aucun son aérien : tout passe par le sol,
le casque ou la radio (GDD §6).

    python3 -I tools/hubart/apercu/mixer.py <scene.json> <racine du dépôt> <sortie.wav>
"""

from __future__ import annotations

import json
import os
import sys
import wave

import numpy as np

SR = 24000
OP_PLAY, OP_SET_GAIN, OP_STOP = 0, 1, 2

# Répliques de l'aperçu : (instant en s, clé de la ligne). Proposition, mêmes
# instants que les sous-titres de apercu.js.
RADIO = [(7.4, "pen_fusee_decolle"), (31.4, "pen_fusee_livree")]
RADIO_NUIT = [(7.4, "pen_fusee_decolle_nuit"), (31.4, "pen_fusee_livree")]


def read_wav(path: str) -> np.ndarray:
    with wave.open(path, "rb") as w:
        assert w.getsampwidth() == 2, path
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float64) / 32768.0
        if w.getnchannels() > 1:
            x = x.reshape(-1, w.getnchannels()).mean(axis=1)
    if rate != SR:  # les voix Pico sont à 16 kHz : interpolation simple, suffisante ici
        x = np.interp(np.arange(int(len(x) * SR / rate)) * rate / SR, np.arange(len(x)), x)
    return x


def sfx(root: str, key: str) -> np.ndarray:
    return read_wav(os.path.join(root, "art", "audio", "sfx", key + ".wav"))


def add(buf: np.ndarray, x: np.ndarray, t: float, gain: float, env: np.ndarray | None = None) -> None:
    i = int(round(t * SR))
    if i >= len(buf):
        return
    x = x[: len(buf) - i] * gain
    if env is not None:
        x = x * env[: len(x)]
    buf[i: i + len(x)] += x


def loop_to(x: np.ndarray, n: int) -> np.ndarray:
    reps = n // len(x) + 1
    return np.tile(x, reps)[:n]


def main() -> int:
    scene_path, root, out = sys.argv[1], sys.argv[2], sys.argv[3]
    scene = json.load(open(scene_path, encoding="utf-8"))
    duration = len(scene["images"]) / scene["fps"]
    n = int(duration * SR)
    buf = np.zeros(n)

    # Fond du casque : ventilation et respiration, bas (elles sont déjà réglées
    # à leur sonie de catégorie, -42 et -38 LUFS).
    buf += loop_to(sfx(root, "casque_ventilation"), n)
    buf += 0.8 * loop_to(sfx(root, "casque_respiration"), n)

    # La réserve se vide dans la trémie (son de dépôt d'E0-9).
    add(buf, sfx(root, "depot_caisse"), 0.6, 0.9)

    # Commandes de HubAudio : un fondu linéaire suffit pour l'aperçu.
    playing: dict[int, tuple[float, np.ndarray, float]] = {}
    for c in sorted(scene["son"], key=lambda c: c["t"]):
        if c["op"] == OP_PLAY:
            x = sfx(root, c["cle"])
            if c["poignee"]:
                playing[c["poignee"]] = (c["t"], x, c["gain"])
            else:
                add(buf, x, c["t"], c["gain"])
        elif c["op"] in (OP_SET_GAIN, OP_STOP) and c["poignee"] in playing:
            t0, x, g = playing.pop(c["poignee"])
            cut = int(round((c["t"] - t0) * SR))
            fade = max(1, int(c["fondu_ms"] * SR / 1000))
            env = np.ones(len(x))
            if cut < len(x):
                end = min(len(x), cut + fade)
                env[cut:end] = np.linspace(1.0, 0.0, end - cut)
                env[end:] = 0.0
            add(buf, x, t0, g, env)
            if c["op"] == OP_SET_GAIN and c["gain"] > 0:
                playing[c["poignee"]] = (t0, x * env + x * (1 - env) * c["gain"], 1.0)
    for t0, x, g in playing.values():
        add(buf, x, t0, g)

    # Radio : bip Quindar d'ouverture, voix, bip de fermeture.
    q_in, q_out = sfx(root, "radio_quindar_debut"), sfx(root, "radio_quindar_fin")
    for t, key in (RADIO_NUIT if scene.get("nuit") else RADIO):
        v = read_wav(os.path.join(root, "art", "audio", "voix", key + ".wav"))
        add(buf, q_in, t, 1.0)
        add(buf, v, t + 0.3, 1.0)
        add(buf, q_out, t + 0.3 + len(v) / SR + 0.05, 1.0)

    peak = np.max(np.abs(buf))
    if peak > 0.98:
        buf *= 0.98 / peak
    pcm = (np.clip(buf, -1, 1) * 32767).astype("<i2")
    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    print(f"{out} : {duration:.1f} s, crête {20 * np.log10(max(peak, 1e-9)):.1f} dBFS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
