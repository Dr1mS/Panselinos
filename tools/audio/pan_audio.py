"""Pansélinos, lot E0-9 : outils audio partagés (hors moteur).

Lecture et écriture WAV 16 bits mono, filtres biquad (formules RBJ), sonie
ITU-R BS.1770-4 (pondération K, blocs de 400 ms, portes absolue et relative),
normalisation, fondus, boucles sans couture, empreintes.

Dépendances : numpy et scipy (voir requirements.txt). Aucun accès réseau.
"""

from __future__ import annotations

import hashlib
import math
import wave

import numpy as np
from scipy import signal

# ---------------------------------------------------------------------------
# Fichiers WAV
# ---------------------------------------------------------------------------


def write_wav(path: str, samples: np.ndarray, sr: int) -> None:
    """Écrit un WAV PCM 16 bits mono. Les échantillons sont des flottants dans [-1, 1]."""
    x = np.clip(np.asarray(samples, dtype=np.float64), -1.0, 1.0)
    pcm = np.round(x * 32767.0).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(int(sr))
        w.writeframes(pcm.tobytes())


def read_wav(path: str) -> tuple[np.ndarray, int]:
    """Lit un WAV PCM 16 bits (mono, ou le premier canal) en flottants."""
    with wave.open(path, "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        ch = w.getnchannels()
        if w.getsampwidth() != 2:
            raise ValueError(f"{path} : seul le PCM 16 bits est pris en charge")
        data = np.frombuffer(w.readframes(n), dtype="<i2").astype(np.float64) / 32767.0
    if ch > 1:
        data = data.reshape(-1, ch)[:, 0]
    return data, sr


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_text(text: str) -> str:
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def key_to_id(key: str) -> int:
    """KeyToId des contrats (FNV-1a 32 bits sur les octets UTF-8), voir PanContractsCore.h."""
    h = 2166136261
    for b in key.encode("utf-8"):
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def seed_for(key: str, salt: int = 0) -> int:
    """Graine déterministe pour un son : la même clé donne toujours le même bruit."""
    return (key_to_id(key) * 1000003 + salt) & 0xFFFFFFFF


# ---------------------------------------------------------------------------
# Filtres (biquads RBJ, cascade en sections du second ordre)
# ---------------------------------------------------------------------------


def _biquad(kind: str, f0: float, sr: int, q: float = 0.7071, gain_db: float = 0.0) -> np.ndarray:
    a_lin = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * f0 / sr
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2.0 * q)
    if kind == "lowpass":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "highpass":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "bandpass":
        b = [alpha, 0.0, -alpha]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "peak":
        b = [1 + alpha * a_lin, -2 * cw, 1 - alpha * a_lin]
        a = [1 + alpha / a_lin, -2 * cw, 1 - alpha / a_lin]
    elif kind == "highshelf":
        sq = 2.0 * math.sqrt(a_lin) * alpha
        b = [a_lin * ((a_lin + 1) + (a_lin - 1) * cw + sq),
             -2 * a_lin * ((a_lin - 1) + (a_lin + 1) * cw),
             a_lin * ((a_lin + 1) + (a_lin - 1) * cw - sq)]
        a = [(a_lin + 1) - (a_lin - 1) * cw + sq,
             2 * ((a_lin - 1) - (a_lin + 1) * cw),
             (a_lin + 1) - (a_lin - 1) * cw - sq]
    else:
        raise ValueError(kind)
    b = np.array(b) / a[0]
    a = np.array(a) / a[0]
    return np.concatenate([b, a])[None, :]


def lowpass(x: np.ndarray, f0: float, sr: int, order: int = 2) -> np.ndarray:
    sos = np.vstack([_biquad("lowpass", f0, sr) for _ in range(max(1, order // 2))])
    return signal.sosfilt(sos, x)


def highpass(x: np.ndarray, f0: float, sr: int, order: int = 2) -> np.ndarray:
    sos = np.vstack([_biquad("highpass", f0, sr) for _ in range(max(1, order // 2))])
    return signal.sosfilt(sos, x)


def bandpass(x: np.ndarray, lo: float, hi: float, sr: int, order: int = 2) -> np.ndarray:
    return lowpass(highpass(x, lo, sr, order), hi, sr, order)


def peak_eq(x: np.ndarray, f0: float, gain_db: float, q: float, sr: int) -> np.ndarray:
    return signal.sosfilt(_biquad("peak", f0, sr, q, gain_db), x)


# ---------------------------------------------------------------------------
# Sonie ITU-R BS.1770-4
# ---------------------------------------------------------------------------

LUFS_SILENCE = -120.0


def _k_weighting(sr: int) -> np.ndarray:
    # Étage 1 : plateau haut (~+4 dB au-dessus de 1,7 kHz) ; étage 2 : passe-haut
    # vers 38 Hz. Coefficients recalculés pour toute fréquence d'échantillonnage
    # par la transformation bilinéaire de libebur128 ; à 48 kHz ils redonnent
    # ceux de la norme (test_audio.py le vérifie).
    f0, g, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / sr)
    vh = 10.0 ** (g / 20.0)
    vb = vh ** 0.4996667741545416
    a0 = 1.0 + k / q + k * k
    shelf = [(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
             1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0]
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / sr)
    a0 = 1.0 + k / q + k * k
    hp = [1.0, -2.0, 1.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0]
    return np.array([shelf, hp])


def loudness_lufs(x: np.ndarray, sr: int) -> float:
    """Sonie intégrée (LUFS). Un son de moins de 400 ms est mesuré d'un seul bloc,
    sans porte : c'est la règle retenue pour les bips et les pas (Proposition)."""
    x = np.asarray(x, dtype=np.float64)
    if x.size == 0:
        return LUFS_SILENCE
    y = signal.sosfilt(_k_weighting(sr), x)
    block = int(round(0.4 * sr))
    if y.size < block:
        ms = float(np.mean(y * y))
        return -0.691 + 10.0 * math.log10(ms) if ms > 0 else LUFS_SILENCE
    hop = int(round(0.1 * sr))
    starts = range(0, y.size - block + 1, hop)
    z = np.array([np.mean(y[s:s + block] ** 2) for s in starts])
    with np.errstate(divide="ignore"):
        lk = -0.691 + 10.0 * np.log10(z)
    keep = z[lk > -70.0]
    if keep.size == 0:
        return LUFS_SILENCE
    rel = -0.691 + 10.0 * math.log10(float(np.mean(keep))) - 10.0
    keep2 = z[(lk > -70.0) & (lk > rel)]
    if keep2.size == 0:
        return LUFS_SILENCE
    return -0.691 + 10.0 * math.log10(float(np.mean(keep2)))


def peak_dbfs(x: np.ndarray) -> float:
    p = float(np.max(np.abs(x))) if x.size else 0.0
    return 20.0 * math.log10(p) if p > 0 else LUFS_SILENCE


def normalize_lufs(x: np.ndarray, sr: int, target_lufs: float, ceiling_dbfs: float = -1.0) -> np.ndarray:
    """Ramène x à la sonie cible. Échoue si la crête dépasse alors le plafond :
    une recette trop crête doit être corrigée, pas écrêtée en silence."""
    cur = loudness_lufs(x, sr)
    if cur <= LUFS_SILENCE + 1:
        raise ValueError("son silencieux : impossible de le normaliser")
    y = x * (10.0 ** ((target_lufs - cur) / 20.0))
    if peak_dbfs(y) > ceiling_dbfs:
        raise ValueError(f"crête {peak_dbfs(y):.1f} dBFS au-dessus de {ceiling_dbfs} dBFS après normalisation à {target_lufs} LUFS")
    return y


# ---------------------------------------------------------------------------
# Enveloppes et boucles
# ---------------------------------------------------------------------------


def fade(x: np.ndarray, sr: int, in_ms: float = 0.0, out_ms: float = 0.0) -> np.ndarray:
    y = np.array(x, dtype=np.float64)
    ni = min(y.size, int(sr * in_ms / 1000.0))
    no = min(y.size, int(sr * out_ms / 1000.0))
    if ni > 0:
        y[:ni] *= np.sin(0.5 * math.pi * np.arange(ni) / ni) ** 2
    if no > 0:
        y[y.size - no:] *= np.cos(0.5 * math.pi * np.arange(no) / no) ** 2
    return y


def make_seamless(x: np.ndarray, sr: int, loop_len: int, xfade_ms: float = 80.0) -> np.ndarray:
    """x doit contenir loop_len + n échantillons (n = fondu enchaîné). Le surplus
    final est fondu dans le début : la boucle de loop_len échantillons se recolle
    sans clic. Les composantes périodiques d'un nombre entier de cycles sur
    loop_len restent identiques."""
    n = int(sr * xfade_ms / 1000.0)
    if x.size < loop_len + n:
        raise ValueError("signal trop court pour la boucle")
    y = np.array(x[:loop_len], dtype=np.float64)
    t = np.arange(n) / n
    gin = np.sin(0.5 * math.pi * t)
    gout = np.cos(0.5 * math.pi * t)
    y[:n] = x[:n] * gin + x[loop_len:loop_len + n] * gout
    return y


def loop_seam_jump(x: np.ndarray) -> float:
    """Saut entre le dernier et le premier échantillon, rapporté à la crête (test des boucles)."""
    p = float(np.max(np.abs(x))) or 1.0
    return abs(float(x[-1]) - float(x[0])) / p


def onset_ms(x: np.ndarray, sr: int, threshold_db: float = -40.0) -> float:
    """Instant (ms) où le son dépasse pour la première fois threshold_db sous sa crête."""
    p = float(np.max(np.abs(x)))
    if p <= 0:
        return float("inf")
    idx = np.nonzero(np.abs(x) >= p * 10.0 ** (threshold_db / 20.0))[0]
    return 1000.0 * idx[0] / sr if idx.size else float("inf")


def trim_silence(x: np.ndarray, sr: int, threshold_dbfs: float = -50.0, keep_ms: float = 20.0) -> np.ndarray:
    thr = 10.0 ** (threshold_dbfs / 20.0)
    idx = np.nonzero(np.abs(x) > thr)[0]
    if idx.size == 0:
        return x[:0]
    k = int(sr * keep_ms / 1000.0)
    return x[max(0, idx[0] - k): min(x.size, idx[-1] + 1 + k)]
