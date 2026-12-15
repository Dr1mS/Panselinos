"""Pansélinos, lot E0-9 : sons de l'ère 0 synthétisés par script.

Silence lunaire (GDD §6) : aucun son aérien. Chaque son appartient à un canal :
- « contact » : ce qui passe par le corps et la combinaison (pas, outils,
  caisse du dépôt), filtré en basses fréquences ;
- « casque » : l'intérieur du casque (respiration, ventilation, bips) ;
- « radio » : bips Quindar et voix de P.É.N.É.L.O.P.E. (voix : make_voice.py).

Tous les sons sont faits maison par synthèse (aucun échantillon externe) : la
licence est celle du projet. Chaque recette est déterministe (graine tirée de
la clé du son) ; les niveaux sont normalisés à la sonie cible de leur
catégorie (ITU-R BS.1770-4), à ±1 dB (critère du lot).

    python -I tools/audio/make_sfx.py            # écrit art/audio/sfx/*.wav
"""

from __future__ import annotations

import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pan_audio as pa  # noqa: E402

# 24 kHz suffit : les contacts sont coupés à 1,2 kHz, le haut-parleur du casque à
# 5 kHz, les bips Quindar sont à 2,5 kHz. Moitié moins de place qu'à 48 kHz.
SR = 24000
RECIPE_VERSION = 1

# Sonie cible par catégorie, en LUFS (Proposition, à régler sur le PC en vague 3).
# Référence : la voix radio de P.É.N.É.L.O.P.E. à -20 LUFS ; le reste se place
# autour d'elle pour qu'elle reste intelligible par-dessus le casque.
CATEGORY_LUFS = {
    "voix": -20.0,
    "quindar": -26.0,
    "bip": -26.0,
    "pas": -27.0,
    "atterrissage": -24.0,
    "outil": -28.0,
    "depot": -25.0,
    "respiration": -38.0,
    "ventilation": -42.0,
    # Hub de l'ère 0 (lot E0-21, Proposition) : la fusée se sent fort par les
    # pieds, la capsule un peu moins, le convoyeur reste un bruit de fond.
    "fusee": -22.0,
    "capsule": -24.0,
    "convoyeur": -32.0,
}

# Fréquence de coupure des contacts : le son passe par le corps et la
# combinaison, pas par l'air (GDD §6 : « filtrés en basses fréquences »).
CONTACT_LOWPASS_HZ = 1200.0

# Bips Quindar des communications Apollo (hommage, GDD §6) : sinus pur de 250 ms,
# 2 525 Hz à l'ouverture, 2 475 Hz à la fermeture (Wikipédia, « Quindar tones »).
QUINDAR_OPEN_HZ = 2525.0
QUINDAR_CLOSE_HZ = 2475.0
QUINDAR_MS = 250.0

# Va-et-vient de la tête d'outil (Proposition, cohérente avec le geste de E0-3) :
# fréquence du frottement entendu, en allers ou retours par seconde.
TOOL_STROKE_HZ = {
    "brosse_a_dents": 4.0,
    "balayette": 2.5,
    "balai_brosse": 1.25,
}


def _t(n: int) -> np.ndarray:
    return np.arange(n) / SR


def _noise(rng: np.random.Generator, n: int) -> np.ndarray:
    return rng.standard_normal(n)


def _env_exp(n: int, attack_ms: float, tau_ms: float) -> np.ndarray:
    t = _t(n) * 1000.0
    a = np.clip(t / max(attack_ms, 1e-3), 0.0, 1.0)
    return a * np.exp(-np.maximum(t - attack_ms, 0.0) / tau_ms)


def _sweep(n: int, f_start: float, f_end: float, tau_ms: float) -> np.ndarray:
    t = _t(n)
    f = f_end + (f_start - f_end) * np.exp(-t * 1000.0 / tau_ms)
    phase = 2.0 * math.pi * np.cumsum(f) / SR
    return np.sin(phase)


def _tone(n: int, f: float) -> np.ndarray:
    return np.sin(2.0 * math.pi * f * _t(n))


def _helmet_speaker(x: np.ndarray) -> np.ndarray:
    """Petit haut-parleur du casque : bande 300 Hz - 5 kHz."""
    return pa.bandpass(x, 300.0, 5000.0, SR)


# ---------------------------------------------------------------------------
# Recettes. Chacune reçoit un générateur aléatoire et renvoie le signal brut ;
# la normalisation se fait ensuite, selon la catégorie.
# ---------------------------------------------------------------------------


def rec_pas_regolithe(rng: np.random.Generator) -> np.ndarray:
    n = int(0.36 * SR)
    f0 = rng.uniform(70.0, 95.0)
    thump = _sweep(n, f0, f0 * 0.6, 50.0) * _env_exp(n, 2.0, rng.uniform(45.0, 70.0))
    crunch = pa.bandpass(_noise(rng, n), 150.0, 900.0, SR) * _env_exp(n, 3.0, rng.uniform(30.0, 50.0))
    grains = np.zeros(n)
    for _ in range(int(rng.integers(6, 12))):
        i = int(rng.uniform(0.0, 0.09) * SR)
        g = int(0.004 * SR)
        grains[i:i + g] += rng.uniform(0.2, 0.6) * _noise(rng, g) * np.hanning(g)
    x = thump + 0.45 * crunch + 0.25 * pa.bandpass(grains, 200.0, 1100.0, SR)
    return pa.fade(pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4), SR, 0.0, 60.0)


def rec_pas_metal(rng: np.random.Generator) -> np.ndarray:
    n = int(0.45 * SR)
    thump = _sweep(n, rng.uniform(85.0, 105.0), 60.0, 40.0) * _env_exp(n, 1.5, 45.0)
    modes = sum(a * _tone(n, f * rng.uniform(0.97, 1.03)) * _env_exp(n, 1.0, tau)
                for f, a, tau in ((182.0, 0.5, 140.0), (413.0, 0.35, 110.0), (731.0, 0.2, 80.0)))
    x = thump + modes + 0.2 * pa.bandpass(_noise(rng, n), 200.0, 1000.0, SR) * _env_exp(n, 1.0, 15.0)
    return pa.fade(pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4), SR, 0.0, 80.0)


def rec_atterrissage_regolithe(rng: np.random.Generator) -> np.ndarray:
    n = int(0.7 * SR)
    thump = _sweep(n, rng.uniform(60.0, 75.0), 38.0, 90.0) * _env_exp(n, 3.0, 110.0)
    crunch = pa.bandpass(_noise(rng, n), 120.0, 700.0, SR) * _env_exp(n, 5.0, 90.0)
    x = thump + 0.5 * crunch
    return pa.fade(pa.lowpass(x, 900.0, SR, 4), SR, 0.0, 120.0)


def _scrub_loop(rng: np.random.Generator, stroke_hz: float, lo: float, hi: float, loop_s: float) -> np.ndarray:
    # Boucle d'un nombre entier d'allers-retours : la modulation se recolle seule.
    loop_len = int(round(loop_s * SR))
    xf = int(0.08 * SR)
    n = loop_len + xf
    t = _t(n)
    # Frottement : maximal au milieu de chaque passage, creux au demi-tour.
    mod = np.abs(np.sin(math.pi * stroke_hz * t)) ** 0.6
    bristle = pa.bandpass(_noise(rng, n), lo, hi, SR, 4)
    body = pa.lowpass(_noise(rng, n), 180.0, SR, 2)  # le geste transmis par le bras
    x = bristle * (0.35 + 0.65 * mod) + 0.6 * body * mod
    x = pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4)
    return pa.make_seamless(x, SR, loop_len)


def rec_outil_brosse_a_dents(rng: np.random.Generator) -> np.ndarray:
    return _scrub_loop(rng, TOOL_STROKE_HZ["brosse_a_dents"], 500.0, 1600.0, 2.0)


def rec_outil_balayette(rng: np.random.Generator) -> np.ndarray:
    return _scrub_loop(rng, TOOL_STROKE_HZ["balayette"], 300.0, 1200.0, 2.4)


def rec_outil_balai_brosse(rng: np.random.Generator) -> np.ndarray:
    return _scrub_loop(rng, TOOL_STROKE_HZ["balai_brosse"], 150.0, 900.0, 3.2)


def rec_outil_aspirateur_dorsal(rng: np.random.Generator) -> np.ndarray:
    # Moteur porté sur le dos : on l'entend par le contact du sac, pas par l'air.
    loop_s = 2.0
    loop_len = int(round(loop_s * SR))
    xf = int(0.08 * SR)
    n = loop_len + xf
    f = 95.0  # 190 cycles en 2 s : continu au raccord
    motor = sum(a * _tone(n, f * k) for k, a in ((1, 1.0), (2, 0.5), (3, 0.3), (5, 0.15)))
    wobble = 1.0 + 0.05 * np.sin(2.0 * math.pi * 1.5 * _t(n))  # 3 cycles en 2 s
    air = pa.lowpass(_noise(rng, n), 600.0, SR, 4)
    x = 0.6 * motor * wobble + 0.8 * air
    x = pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4)
    return pa.make_seamless(x, SR, loop_len)


def rec_depot_caisse(rng: np.random.Generator) -> np.ndarray:
    # La réserve se vide dans la trémie métallique du dépôt : on le sent par la
    # main posée sur la caisse et par les pieds sur sa plateforme.
    n = int(2.2 * SR)
    t = _t(n)
    env = np.clip(t / 0.15, 0.0, 1.0) * np.clip((2.2 - t) / 0.8, 0.0, 1.0)
    rumble = pa.lowpass(_noise(rng, n), 260.0, SR, 4) * env
    patter = np.zeros(n)
    for _ in range(260):
        i = int(rng.uniform(0.05, 1.7) * SR)
        g = int(0.003 * SR)
        patter[i:i + g] += rng.uniform(0.1, 0.5) * np.hanning(g)
    patter = pa.bandpass(patter, 250.0, 1000.0, SR)
    clank = sum(a * _tone(n, fq) * _env_exp(n, 1.0, tau)
                for fq, a, tau in ((233.0, 0.6, 180.0), (517.0, 0.35, 120.0), (871.0, 0.2, 90.0)))
    x = 1.2 * rumble + 0.6 * patter + clank
    return pa.fade(pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4), SR, 0.0, 200.0)


def rec_casque_respiration(rng: np.random.Generator) -> np.ndarray:
    # Deux cycles de 3,6 s : inspiration 1,3 s, expiration 1,7 s, pause.
    cycle = 3.6
    loop_len = int(round(2 * cycle * SR))
    n = loop_len
    x = np.zeros(n)
    for c in range(2):
        base = int(c * cycle * SR)
        for start, dur, lo, hi, amp in ((0.0, 1.3, 600.0, 2600.0, 0.8), (1.45, 1.7, 300.0, 1600.0, 1.0)):
            m = int(dur * SR)
            i = base + int(start * SR)
            env = np.sin(math.pi * np.arange(m) / m) ** 1.5
            x[i:i + m] += amp * env * pa.bandpass(_noise(rng, m), lo, hi, SR)
    # Le début et la fin sont dans la pause : la boucle est silencieuse au raccord.
    return x


def rec_casque_ventilation(rng: np.random.Generator) -> np.ndarray:
    loop_len = int(round(4.0 * SR))
    xf = int(0.1 * SR)
    n = loop_len + xf
    fan = sum(a * _tone(n, f) for f, a in ((140.0, 0.6), (280.0, 0.25), (420.0, 0.1)))
    air = pa.lowpass(pa.highpass(_noise(rng, n), 120.0, SR), 2000.0, SR, 2)
    return pa.make_seamless(0.5 * fan + air, SR, loop_len, 100.0)


def _beep_seq(notes: list[tuple[float, float, float]], square: bool = False) -> np.ndarray:
    """notes : (fréquence Hz, durée ms, silence après en ms)."""
    parts = []
    for f, dur, gap in notes:
        m = int(SR * dur / 1000.0)
        tone = _tone(m, f)
        if square:
            tone = np.tanh(3.0 * tone)
        parts.append(pa.fade(tone, SR, 3.0, min(25.0, dur / 3.0)))
        parts.append(np.zeros(int(SR * gap / 1000.0)))
    return _helmet_speaker(np.concatenate(parts))


def rec_bip_outil_equipe(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(1200.0, 45.0, 0.0)])


def rec_bip_reserve_pleine(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(880.0, 120.0, 40.0), (660.0, 160.0, 0.0)])


def rec_bip_achat(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(660.0, 80.0, 15.0), (880.0, 80.0, 15.0), (1320.0, 140.0, 0.0)])


def rec_bip_vente(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(1320.0, 60.0, 50.0), (1320.0, 90.0, 0.0)])


def rec_bip_refus(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(220.0, 220.0, 0.0)], square=True)


def rec_bip_objectif(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(523.25, 110.0, 10.0), (659.25, 110.0, 10.0), (783.99, 220.0, 0.0)])


def rec_bip_jalon(rng: np.random.Generator) -> np.ndarray:
    return _beep_seq([(523.25, 100.0, 10.0), (659.25, 100.0, 10.0), (783.99, 100.0, 10.0), (1046.5, 380.0, 0.0)])


def rec_bip_scan(rng: np.random.Generator) -> np.ndarray:
    n = int(0.4 * SR)
    t = _t(n)
    f = 600.0 + 1200.0 * t / 0.4
    sweep = pa.fade(np.sin(2.0 * math.pi * np.cumsum(f) / SR), SR, 3.0, 30.0)
    return np.concatenate([_helmet_speaker(sweep), _beep_seq([(1800.0, 70.0, 0.0)])])


def _quindar(f: float) -> np.ndarray:
    n = int(SR * QUINDAR_MS / 1000.0)
    return pa.fade(_tone(n, f), SR, 2.0, 2.0)


def rec_radio_quindar_debut(rng: np.random.Generator) -> np.ndarray:
    return _quindar(QUINDAR_OPEN_HZ)


def rec_radio_quindar_fin(rng: np.random.Generator) -> np.ndarray:
    return _quindar(QUINDAR_CLOSE_HZ)


# ---------------------------------------------------------------------------
# Hub de l'ère 0 (lot E0-21, Proposition). Mêmes règles : la fusée, la capsule
# et le convoyeur ne s'entendent que par le sol (canal contact, coupé en basses
# fréquences) ; les bips passent par le haut-parleur du casque.
# ---------------------------------------------------------------------------


def rec_fusee_grondement(rng: np.random.Generator) -> np.ndarray:
    # Onde transmise par le régolithe : attaque sourde, battements lents, puis
    # la fusée quitte le sol et le grondement retombe (Pan::HubArt::HubAudio
    # retarde le départ de distance / 100 m/s et le coupe en fondu).
    n = int(5.0 * SR)
    t = _t(n)
    env = np.clip(t / 0.35, 0.0, 1.0) ** 1.5 * np.exp(-np.maximum(t - 1.2, 0.0) / 1.4)
    rumble = pa.lowpass(_noise(rng, n), 90.0, SR, 4)
    beat = 0.75 + 0.25 * np.sin(2.0 * math.pi * 7.0 * t + rng.uniform(0.0, 6.28))
    hum = sum(a * _tone(n, f) for f, a in ((31.0, 0.5), (47.0, 0.3), (62.0, 0.15)))
    grit = pa.bandpass(_noise(rng, n), 150.0, 600.0, SR) * np.exp(-t / 0.8)
    x = (2.0 * rumble + 0.6 * hum) * beat * env + 0.25 * grit * np.clip(t / 0.05, 0.0, 1.0)
    return pa.fade(pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4), SR, 5.0, 600.0)


def rec_fusee_grenaille(rng: np.random.Generator) -> np.ndarray:
    # Grains éjectés qui retombent sur la combinaison et autour : crépitement
    # dense puis clairsemé, ressenti par la coque, pas entendu dans l'air.
    n = int(4.0 * SR)
    t = _t(n)
    patter = np.zeros(n)
    for _ in range(900):
        u = rng.uniform(0.0, 1.0) ** 1.8
        i = int(u * 3.7 * SR)
        g = int(rng.uniform(0.002, 0.006) * SR)
        patter[i:i + g] += rng.uniform(0.1, 0.6) * np.hanning(g)
    patter = pa.bandpass(patter, 200.0, 1100.0, SR)
    bed = pa.lowpass(_noise(rng, n), 300.0, SR, 2) * np.exp(-t / 1.0)
    x = patter + 0.3 * bed
    return pa.fade(pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4), SR, 2.0, 400.0)


def rec_bip_compte_a_rebours(rng: np.random.Generator) -> np.ndarray:
    # 3 s : un bip par seconde, puis quatre bips rapides la dernière seconde
    # (comme les feux du pas de tir : 1 Hz puis 4 Hz).
    return _beep_seq([(988.0, 90.0, 910.0), (988.0, 90.0, 910.0),
                      (1318.5, 70.0, 180.0), (1318.5, 70.0, 180.0), (1318.5, 70.0, 180.0), (1760.0, 160.0, 0.0)])


def rec_bip_livraison(rng: np.random.Generator) -> np.ndarray:
    # Accusé de réception de la Terre : arpège montant, plus long que bip_vente.
    return _beep_seq([(783.99, 90.0, 20.0), (987.77, 90.0, 20.0), (1174.66, 90.0, 20.0), (1567.98, 320.0, 0.0)])


def rec_bip_silo_plein(rng: np.random.Generator) -> np.ndarray:
    # Silo engorgé : deux notes descendantes répétées, sans agressivité.
    return _beep_seq([(740.0, 140.0, 60.0), (554.37, 200.0, 160.0), (740.0, 140.0, 60.0), (554.37, 200.0, 0.0)])


def rec_capsule_contact(rng: np.random.Generator) -> np.ndarray:
    # Capsule de la station qui se pose : choc lourd, puis la structure se tasse.
    n = int(1.6 * SR)
    thump = _sweep(n, rng.uniform(55.0, 65.0), 28.0, 120.0) * _env_exp(n, 4.0, 180.0)
    crunch = pa.bandpass(_noise(rng, n), 100.0, 600.0, SR) * _env_exp(n, 6.0, 140.0)
    settle = sum(a * _tone(n, f) * _env_exp(n, 30.0, tau)
                 for f, a, tau in ((97.0, 0.35, 380.0), (211.0, 0.25, 300.0), (389.0, 0.15, 220.0)))
    x = 1.4 * thump + 0.5 * crunch + settle
    return pa.fade(pa.lowpass(x, 900.0, SR, 4), SR, 0.0, 250.0)


def rec_convoyeur(rng: np.random.Generator) -> np.ndarray:
    # Tapis du convoyeur, senti par les pieds près de ses pieds : rouleaux et
    # petit claquement régulier des jonctions (boucle de 3 s).
    loop_len = int(round(3.0 * SR))
    xf = int(0.1 * SR)
    n = loop_len + xf
    t = _t(n)
    roll = pa.lowpass(_noise(rng, n), 220.0, SR, 4) * (0.85 + 0.15 * np.sin(2.0 * math.pi * 2.0 * t))
    motor = 0.4 * _tone(n, 100.0) + 0.15 * _tone(n, 200.0)
    clack = np.zeros(n)
    for k in range(int(3.1 / 0.5)):
        i = int(k * 0.5 * SR)
        g = int(0.02 * SR)
        clack[i:i + g] += pa.bandpass(_noise(rng, g), 300.0, 900.0, SR) * np.hanning(g)
    x = roll + motor + 0.5 * clack
    return pa.make_seamless(pa.lowpass(x, CONTACT_LOWPASS_HZ, SR, 4), SR, loop_len)


# ---------------------------------------------------------------------------
# Banque : doit correspondre à kSoundCues de Public/Audio/PanSoundCues.h
# (check_audio.py le vérifie). (clé, canal, catégorie, variantes, boucle)
# ---------------------------------------------------------------------------

CUES = [
    ("pas_regolithe", "contact", "pas", 6, False),
    ("pas_metal", "contact", "pas", 4, False),
    ("atterrissage_regolithe", "contact", "atterrissage", 2, False),
    ("outil_brosse_a_dents", "contact", "outil", 1, True),
    ("outil_balayette", "contact", "outil", 1, True),
    ("outil_balai_brosse", "contact", "outil", 1, True),
    ("outil_aspirateur_dorsal", "contact", "outil", 1, True),
    ("depot_caisse", "contact", "depot", 1, False),
    ("casque_respiration", "casque", "respiration", 1, True),
    ("casque_ventilation", "casque", "ventilation", 1, True),
    ("bip_outil_equipe", "casque", "bip", 1, False),
    ("bip_reserve_pleine", "casque", "bip", 1, False),
    ("bip_achat", "casque", "bip", 1, False),
    ("bip_vente", "casque", "bip", 1, False),
    ("bip_refus", "casque", "bip", 1, False),
    ("bip_objectif", "casque", "bip", 1, False),
    ("bip_jalon", "casque", "bip", 1, False),
    ("bip_scan", "casque", "bip", 1, False),
    ("radio_quindar_debut", "radio", "quindar", 1, False),
    ("radio_quindar_fin", "radio", "quindar", 1, False),
    # Hub de l'ère 0 (lot E0-21, Proposition).
    ("fusee_grondement", "contact", "fusee", 1, False),
    ("fusee_grenaille", "contact", "fusee", 1, False),
    ("bip_compte_a_rebours", "casque", "bip", 1, False),
    ("bip_livraison", "casque", "bip", 1, False),
    ("capsule_contact", "contact", "capsule", 1, False),
    ("bip_silo_plein", "casque", "bip", 1, False),
    ("convoyeur", "contact", "convoyeur", 1, True),
]

SFX_LICENCE = "projet"  # voir LICENCES dans make_manifest.py


def file_name(key: str, variant: int, variants: int) -> str:
    return f"{key}_{variant:02d}.wav" if variants > 1 else f"{key}.wav"


def render_cue(key: str, category: str, variant: int) -> np.ndarray:
    recipe = globals()["rec_" + key]
    rng = np.random.default_rng(pa.seed_for(key, variant))
    x = recipe(rng)
    return pa.normalize_lufs(x, SR, CATEGORY_LUFS[category])


def build(root: str) -> list[dict]:
    """Écrit tous les sons dans art/audio/sfx/ et renvoie leurs entrées de manifeste."""
    out_dir = os.path.join(root, "art", "audio", "sfx")
    os.makedirs(out_dir, exist_ok=True)
    entries = []
    expected = set()
    for key, channel, category, variants, loop in CUES:
        for v in range(1, variants + 1):
            name = file_name(key, v, variants)
            expected.add(name)
            path = os.path.join(out_dir, name)
            x = render_cue(key, category, v)
            pa.write_wav(path, x, SR)
            entries.append({
                "fichier": "sfx/" + name,
                "cle": key,
                "variante": v,
                "canal": channel,
                "categorie": category,
                "boucle": loop,
                "origine": f"synthèse par script : tools/audio/make_sfx.py, recette rec_{key} v{RECIPE_VERSION}, graine KeyToId(clé)",
                "licence": SFX_LICENCE,
            })
    for name in os.listdir(out_dir):
        if name.endswith(".wav") and name not in expected:
            os.remove(os.path.join(out_dir, name))  # son retiré de la banque
    return entries


if __name__ == "__main__":
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    for e in build(repo):
        print(e["fichier"])
