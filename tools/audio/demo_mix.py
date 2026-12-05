"""Pansélinos, lot E0-9 : maquette d'écoute de 40 s (hors jeu, pour juger les sons).

    python -I tools/audio/demo_mix.py sortie.wav

Enchaîne ce qu'entend un joueur pendant une minute de l'ère 0 : casque
(ventilation, respiration), pas sur le régolithe, brosse à dents, bip de
réserve pleine, marche sur la plateforme du dépôt, caisse du dépôt, vente,
achat de la balayette, puis P.É.N.É.L.O.P.E. à la radio (bips Quindar), casque
atténué pendant qu'elle parle. Les gains sont ceux du directeur de son.
Le fichier n'entre pas dans le jeu.
"""

from __future__ import annotations

import json
import os
import sys

import numpy as np
from scipy import signal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_voice  # noqa: E402
import pan_audio as pa  # noqa: E402

SR = 24000
ROOT = make_voice.repo_root()
ART = os.path.join(ROOT, "art", "audio")


def load(rel: str) -> np.ndarray:
    x, sr = pa.read_wav(os.path.join(ART, rel))
    if sr != SR:
        x = signal.resample_poly(x, SR, sr)
    return x


def main() -> int:
    out_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "son_demo.wav")
    dur = 40.0
    mix = np.zeros(int(dur * SR))
    duck = np.ones_like(mix)

    def put(x: np.ndarray, t: float, gain: float = 1.0) -> None:
        i = int(t * SR)
        n = min(x.size, mix.size - i)
        mix[i:i + n] += gain * x[:n]

    def loop(x: np.ndarray, t0: float, t1: float, gain: float, fade_ms: float = 10.0) -> None:
        n = int((t1 - t0) * SR)
        reps = int(np.ceil(n / x.size))
        y = pa.fade(np.tile(x, reps)[:n], SR, fade_ms, 80.0)
        put(y, t0, gain)

    # Casque, toute la durée (la ventilation et la respiration subissent l'atténuation radio).
    helmet = np.zeros_like(mix)
    for rel, gain in (("sfx/casque_ventilation.wav", 1.0), ("sfx/casque_respiration.wav", 0.7)):
        x = load(rel)
        helmet[: mix.size] += gain * np.tile(x, int(np.ceil(mix.size / x.size)))[: mix.size]

    # 0-6 s : marche, 1,1 m/s, un pas par seconde.
    for k in range(6):
        put(load(f"sfx/pas_regolithe_{k % 6 + 1:02d}.wav"), 0.5 + k * 1.0, 0.9)
    # 6-14 s : brosse à dents, réserve pleine à 12 s.
    put(load("sfx/bip_outil_equipe.wav"), 6.2)
    loop(load("sfx/outil_brosse_a_dents.wav"), 6.6, 13.5, 1.0)
    put(load("sfx/bip_reserve_pleine.wav"), 12.0)
    # 14-19 s : marche vers le dépôt, petit saut, plateforme métallique.
    for k in range(3):
        put(load(f"sfx/pas_regolithe_{k + 2:02d}.wav"), 14.0 + k * 0.9, 0.9)
    put(load("sfx/atterrissage_regolithe_01.wav"), 17.3, 0.8)
    put(load("sfx/pas_metal_01.wav"), 18.3, 0.8)
    # 19-23 s : caisse, vente, achat.
    put(load("sfx/depot_caisse.wav"), 19.2)
    put(load("sfx/bip_vente.wav"), 21.6)
    put(load("sfx/bip_achat.wav"), 22.6)
    put(load("sfx/bip_jalon.wav"), 23.3)
    # 24 s : P.É.N.É.L.O.P.E. à la radio.
    with open(make_voice.data_path(ROOT), encoding="utf-8") as f:
        voices = json.load(f)["lignes"]
    key = next((k for k in ("pen_obj_balayette", "gdd_premier_m2") if k in voices), sorted(voices)[0])
    v = voices[key]
    t_open = 24.5
    put(load("sfx/radio_quindar_debut.wav"), t_open)
    put(load(v["fichier"]), t_open + 0.3)
    t_close = t_open + v["duree_ms"] / 1000.0
    put(load("sfx/radio_quindar_fin.wav"), min(t_close, dur - 0.3))
    a, b = int(t_open * SR), int(min(t_close + 0.25, dur) * SR)
    ramp = int(0.15 * SR)
    duck[a:b] = 0.5
    duck[a:a + ramp] = np.linspace(1.0, 0.5, ramp)
    mix += helmet * duck

    peak = float(np.max(np.abs(mix)))
    if peak > 0.89:
        mix *= 0.89 / peak
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    pa.write_wav(out_path, mix, SR)
    print(f"{out_path} : {dur:.0f} s, ligne {key}, {pa.loudness_lufs(mix, SR):.1f} LUFS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
