"""Pansélinos, lot E0-9 : tests des outils audio (sans moteur de synthèse).

    python -I tools/audio/test_audio.py
"""

from __future__ import annotations

import json
import math
import os
import shutil
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_sfx  # noqa: E402
import make_voice  # noqa: E402
import pan_audio as pa  # noqa: E402
import voix_texte as vt  # noqa: E402


class Loudness(unittest.TestCase):
    def test_k_weighting_48k_matches_standard(self):
        # ITU-R BS.1770-4, tableaux 1 et 2.
        k = pa._k_weighting(48000)
        np.testing.assert_allclose(k[0], [1.53512485958697, -2.69169618940638, 1.19839281085285,
                                          1.0, -1.69065929318241, 0.73248077421585], atol=1e-9)
        np.testing.assert_allclose(k[1], [1.0, -2.0, 1.0, 1.0, -1.99004745483398, 0.99007225036621], atol=1e-9)

    def test_full_scale_sine_is_minus_3_lufs(self):
        for sr in (16000, 24000, 48000):
            t = np.arange(3 * sr) / sr
            self.assertAlmostEqual(pa.loudness_lufs(np.sin(2 * math.pi * 1000 * t), sr), -3.01, delta=0.1)

    def test_gating_ignores_silence(self):
        sr = 24000
        t = np.arange(8 * sr) / sr
        tone = 0.1 * np.sin(2 * math.pi * 1000 * t)
        padded = np.concatenate([tone, np.zeros(4 * sr)])
        # Seuls les blocs à cheval sur la fin du son comptent un peu de silence.
        self.assertAlmostEqual(pa.loudness_lufs(padded, sr), pa.loudness_lufs(tone, sr), delta=0.3)

    def test_normalize(self):
        sr = 24000
        x = np.random.default_rng(1).standard_normal(sr) * 0.01
        y = pa.normalize_lufs(x, sr, -26.0)
        self.assertAlmostEqual(pa.loudness_lufs(y, sr), -26.0, places=3)
        with self.assertRaises(ValueError):
            pa.normalize_lufs(np.zeros(100), sr, -20.0)


class Signals(unittest.TestCase):
    def test_seamless_loop(self):
        sr = 24000
        loop_len = sr
        x = np.random.default_rng(2).standard_normal(loop_len + sr // 10)
        y = pa.make_seamless(x, sr, loop_len)
        self.assertEqual(y.size, loop_len)
        # Le raccord y[-1] -> y[0] vaut un pas ordinaire du bruit, pas un saut.
        self.assertAlmostEqual(y[0], x[loop_len], delta=1e-9)

    def test_wav_roundtrip(self):
        d = tempfile.mkdtemp()
        try:
            p = os.path.join(d, "t.wav")
            x = 0.5 * np.sin(np.linspace(0, 100, 1000))
            pa.write_wav(p, x, 24000)
            y, sr = pa.read_wav(p)
            self.assertEqual(sr, 24000)
            np.testing.assert_allclose(x, y, atol=1.0 / 32767)
        finally:
            shutil.rmtree(d)

    def test_key_to_id_matches_contracts(self):
        # Valeurs vérifiées aussi côté C++ (test_audio_core.cpp, KeyToId des contrats).
        self.assertEqual(pa.key_to_id("gdd_accueil"), 193538255)
        self.assertEqual(pa.key_to_id(""), 2166136261)

    def test_quindar(self):
        x = make_sfx.rec_radio_quindar_debut(np.random.default_rng(0))
        self.assertEqual(x.size, int(make_sfx.SR * 0.25))
        spec = np.abs(np.fft.rfft(x))
        f = np.fft.rfftfreq(x.size, 1.0 / make_sfx.SR)[int(np.argmax(spec))]
        self.assertAlmostEqual(f, 2525.0, delta=4.0)

    def test_sfx_are_deterministic(self):
        a = make_sfx.render_cue("pas_regolithe", "pas", 3)
        b = make_sfx.render_cue("pas_regolithe", "pas", 3)
        c = make_sfx.render_cue("pas_regolithe", "pas", 4)
        np.testing.assert_array_equal(a, b)
        self.assertFalse(np.array_equal(a, c))

    def test_radio_filter_band_and_determinism(self):
        sr = make_voice.SPOKEN_SR
        rng = np.random.default_rng(3)
        fake_voice = rng.standard_normal(sr) * np.hanning(sr)
        y1 = make_voice.radio_filter(fake_voice, sr, "pen_test")
        y2 = make_voice.radio_filter(fake_voice, sr, "pen_test")
        np.testing.assert_array_equal(y1, y2)
        self.assertAlmostEqual(pa.loudness_lufs(y1, sr), make_sfx.CATEGORY_LUFS["voix"], places=2)
        spec = np.abs(np.fft.rfft(y1)) ** 2
        f = np.fft.rfftfreq(y1.size, 1.0 / sr)
        self.assertLess(spec[f < 150].sum() / spec.sum(), 0.01)
        # Filtre v2 (lot E0-23) : bande 200-4 500 Hz, ordre 3 ; presque rien au-delà de 7 kHz.
        self.assertLess(spec[f > 7000].sum() / spec.sum(), 0.02)


class Text(unittest.TestCase):
    def test_numbers(self):
        cases = {0: "zéro", 21: "vingt et un", 71: "soixante et onze", 80: "quatre-vingts",
                 81: "quatre-vingt-un", 91: "quatre-vingt-onze", 200: "deux cents", 201: "deux cent un",
                 1000: "mille", 80000: "quatre-vingt mille", 200000: "deux cent mille",
                 1000000: "un million", 2000000000: "deux milliards"}
        for n, w in cases.items():
            self.assertEqual(vt.number_to_words(n), w)
        self.assertEqual(vt.decimal_to_words("0,002"), "zéro virgule zéro zéro deux")

    def test_spoken_text(self):
        d = {"P.É.N.É.L.O.P.E.": "Pénélope"}
        say = lambda t: vt.spoken_text({"texte": t}, d)  # noqa: E731
        self.assertEqual(say("Ici P.É.N.É.L.O.P.E."), "Ici Pénélope")
        self.assertEqual(say("1 m² nettoyé"), "un mètre carré nettoyé")
        self.assertEqual(say("2 m² nettoyés"), "deux mètres carrés nettoyés")
        self.assertEqual(say("0,8 m²/s"), "zéro virgule huit mètre carré par seconde")
        self.assertEqual(say("1 h et 21 min"), "une heure et vingt et une minutes")
        self.assertEqual(say("1 % de la Lune"), "un pour cent de la Lune")
        self.assertEqual(say("37 899 999 999 999"),
                         "trente-sept billions huit cent quatre-vingt-dix-neuf milliards neuf cent quatre-vingt-dix-neuf millions neuf cent quatre-vingt-dix-neuf mille neuf cent quatre-vingt-dix-neuf")
        self.assertEqual(say("collaborateur·rice"), "collaborateur ou collaboratrice")
        self.assertEqual(say("Technicien·ne·s"), "Techniciens et Techniciennes")
        self.assertEqual(say("Ne nettoyez PAS"), "Ne nettoyez pas")
        # texte_dit de E0-6 prime sur le sous-titre.
        self.assertEqual(vt.spoken_text({"texte": "1 m²", "texte_dit": "un mètre carré tout rond"}, d),
                         "un mètre carré tout rond")

    def test_load_lines_e06_format(self):
        d = tempfile.mkdtemp()
        try:
            p = os.path.join(d, "ere0.json")
            with open(p, "w", encoding="utf-8") as f:
                json.dump({
                    "objectifs": [{"cle": "obj_premier_m2", "titre": "Nettoyer 1 m²"}],
                    "lignes": [
                        {"cle": "pen_b", "texte": "B", "ton": "sobre"},
                        {"cle": "pen_a", "texte": "A", "texte_dit": "a"},
                        {"cle": "pen_muette", "texte": "…", "voix": False},
                    ],
                }, f)
            lines = vt.load_lines([p])
            self.assertEqual([ln["cle"] for ln in lines], ["pen_a", "pen_b"])  # objectifs et lignes muettes exclus
            with open(p, "w", encoding="utf-8") as f:
                json.dump([{"cle": "pen_a", "texte": "A"}, {"cle": "pen_a", "texte": "A2"}], f)
            with self.assertRaises(ValueError):
                vt.load_lines([p])
        finally:
            shutil.rmtree(d)

    def test_sequence_duration_contract(self):
        # duree_ms = bip d'ouverture + écart + voix + écart (protocole convenu avec E0-6).
        self.assertEqual(make_voice.sequence_ms(4000), 250 + 50 + 4000 + 50)


if __name__ == "__main__":
    unittest.main(verbosity=1)
