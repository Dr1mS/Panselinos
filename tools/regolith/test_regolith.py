#!/usr/bin/env python3
"""Vérifications du lot A (régolithe), sans Unreal.

  1. Déterminisme : deux générations identiques (empreintes SHA-256 des pixels).
  2. Tuilage : la couture gauche/droite et haut/bas n'est pas plus marquée que l'intérieur.
  3. Convention de normale DirectX : bord haut d'une bosse -> vert < 0,5.
  4. Loi des cratères : N(>D) suit D^-2 (pente log-log proche de -2).
  5. Dérivées des couches au loin (pas de repli de mip au-delà d'une demi-période par pixel).
  6. Photométrie (réplique Python de Regolith.ush) : opposition ~+40 % entre 4° et 0°,
     pas d'assombrissement au bord à phase nulle.
  7. Compilation du shader (check_shader.py), si un compilateur HLSL est présent.

Usage : python tools/regolith/test_regolith.py
"""

import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_textures as mt  # noqa: E402

FAILURES = []


def check(cond, label, detail=""):
    print("[%s] %s %s" % ("OK" if cond else "ÉCHEC", label, detail))
    if not cond:
        FAILURES.append(label)


def test_determinism():
    hashes = []
    for _ in range(2):
        with tempfile.TemporaryDirectory() as d:
            mt.main(["--size", "64", "--out", d])
            with open(os.path.join(d, "manifest.json"), encoding="utf-8") as f:
                hashes.append(f.read())
    check(hashes[0] == hashes[1], "déterminisme (2 runs 64², manifestes identiques)")


def seam_rank(field, axis):
    """Rang (0..1) de la couture (indice 0, qui se replie sur n-1) parmi toutes les jointures."""
    n = len(field)
    if axis == 0:
        joints = [sum(abs(field[y][x] - field[y][x - 1]) for y in range(n)) for x in range(n)]
    else:
        joints = [sum(abs(field[y][x] - field[y - 1][x]) for x in range(n)) for y in range(n)]
    return sorted(joints).index(joints[0]) / n


def test_tiling():
    for name in ("grain", "relief"):
        height, rel, mask, _ = mt.build_set(name, 128, 1969, 0.05, 0.13)
        ranks = [seam_rank(f, axis) for f in (height, rel) for axis in (0, 1)]
        # La couture doit être une jointure ordinaire : pas dans les 3 % les plus marquées.
        ok = max(ranks) < 0.97
        check(ok, "tuilage %s" % name, "(rang de la couture parmi les jointures : %s)" % ", ".join("%.2f" % r for r in ranks))


def test_normal_convention():
    n = 32
    px = 0.01
    height = mt.new_field(n)
    for y in range(n):
        for x in range(n):
            r2 = ((x - 16) ** 2 + (y - 16) ** 2) / 36.0
            height[y][x] = 0.05 * math.exp(-r2)
    rows = mt.normals_dx(height, n, px)
    top_green = rows[10][3 * 16 + 1]      # au-dessus de la bosse (ligne plus petite)
    bottom_green = rows[22][3 * 16 + 1]
    left_red = rows[16][3 * 10]
    right_red = rows[16][3 * 22]
    check(top_green < 128 < bottom_green, "normale DirectX : vert < 0,5 au bord haut d'une bosse",
          "(haut %d, bas %d)" % (top_green, bottom_green))
    check(left_red < 128 < right_red, "normale : rouge < 0,5 au bord gauche d'une bosse",
          "(gauche %d, droite %d)" % (left_red, right_red))


def test_crater_law():
    rng = mt.Rng(42)
    ds = [mt.sample_power_law_diameter(rng, 0.03, 2.5) for _ in range(200000)]
    d1, d2 = 0.06, 0.6
    n1 = sum(1 for d in ds if d > d1)
    n2 = sum(1 for d in ds if d > d2)
    slope = math.log(n2 / n1) / math.log(d2 / d1)
    check(abs(slope + 2.0) < 0.1, "loi des cratères N(>D) ∝ D^-2", "(pente %.3f)" % slope)
    count = mt.crater_count(64.0, 0.03, 2.5, 0.05)
    check(count > 1000, "densité de cratères (tuile 8 m)", "(%d cratères de 3 cm à 2,5 m)" % count)


# --- Réplique Python de RegolithPhotometricFactor (Regolith.ush) ---------------

def mcewen_l(g):
    return min(1.0, max(0.0, 1.0 - 0.019 * g + 2.42e-4 * g * g - 1.46e-6 * g * g * g))


def photometric(n, v, l, clean=0.0, b0=0.6, h=0.02, lw=1.0, max_boost=3.0, loss=0.8):
    dot = lambda a, b: sum(x * y for x, y in zip(a, b))
    mu0 = max(0.0, min(1.0, dot(n, l)))
    mu = max(0.0, min(1.0, dot(n, v)))
    cg = max(-1.0, min(1.0, dot(v, l)))
    g = math.degrees(math.acos(cg))
    ls = 2.0 / max(mu0 + mu, 2.0 / max_boost)
    w = lw * mcewen_l(g)
    photo = (1.0 - w) + w * ls
    tan_half = math.sqrt(max(0.0, (1.0 - cg) / max(1.0 + cg, 1e-4)))
    bb = b0 * (1.0 - loss * clean)
    return photo * (1.0 + bb / (1.0 + tan_half / h))


def unit(az_deg, el_deg):
    a, e = math.radians(az_deg), math.radians(el_deg)
    return (math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e))


def test_photometry():
    n = (0.0, 0.0, 1.0)
    sun = unit(0.0, 30.0)
    # Radiance relative = facteur x mu0 (le Lambert d'UE apporte mu0).
    def radiance(view, s=sun, clean=0.0):
        return photometric(n, view, s, clean) * max(0.0, sun[2] if s is sun else s[2])
    r0 = radiance(sun)
    r4 = radiance(unit(0.0, 34.0))
    ratio = r0 / r4
    check(1.30 < ratio < 1.55, "opposition : phase 0° / 4°", "(rapport %.3f, cible ~1,4)" % ratio)
    r_clean = radiance(sun, clean=1.0) / radiance(unit(0.0, 34.0), clean=1.0)
    check(r_clean < ratio, "sol nettoyé : opposition réduite", "(rapport %.3f)" % r_clean)
    # Phase nulle : radiance indépendante de l'incidence (disque de pleine lune uniforme).
    vals = []
    for el in (80.0, 50.0, 20.0):
        s = unit(0.0, el)
        vals.append(photometric(n, s, s) * s[2])
    spread = (max(vals) - min(vals)) / max(vals)
    check(spread < 0.02, "pas d'assombrissement au bord à phase nulle", "(écart %.3f)" % spread)
    # Soleil rasant, vue de côté : facteur borné.
    f = photometric(n, unit(90.0, 10.0), unit(0.0, 1.0))
    check(f <= 3.0 * 1.86, "facteur borné au terminateur", "(%.2f)" % f)


def unwrap(d):
    return d - round(d)


def layer_deriv(uvw_a, uvw_b, tile_a, tile_b, period):
    """Réplique de RegolithLayerDerivs sur une composante : dérivée entre deux pixels voisins."""
    far = unwrap(tile_b - tile_a) * (16384.0 / period)
    return far if abs(far) >= 0.25 else unwrap(uvw_b - uvw_a)


def test_far_derivatives():
    frac = lambda x: x - math.floor(x)
    period = 8.0
    for true_cycles in (0.01, 0.2, 1.3, 40.0):
        x0 = 123456.789  # m, loin de l'origine
        x1 = x0 + true_cycles * period
        old = unwrap(frac(x1 / period) - frac(x0 / period))
        new = layer_deriv(frac(x0 / period), frac(x1 / period), frac(x0 / 16384.0), frac(x1 / 16384.0), period)
        ok = abs(new - true_cycles) < 0.01 * max(true_cycles, 1.0)
        check(ok, "dérivée de couche à %.2f période/pixel" % true_cycles,
              "(ancienne %.3f, nouvelle %.3f)" % (old, new))


def variant_matrix(sym):
    """Réplique de RegolithMakeVariant (matrice seule) : float2x2 HLSL, lignes."""
    su = -1.0 if sym & 2 else 1.0
    sv = -1.0 if sym & 4 else 1.0
    return ((0.0, su), (sv, 0.0)) if sym & 1 else ((su, 0.0), (0.0, sv))


def test_variant_slopes():
    """La pente lue à travers une variante (symétrie + échelle) est bien -gradient de la hauteur
    vue dans le monde, H(u) = h(M u s + o) / s (cratères auto-similaires)."""
    two_pi = 2.0 * math.pi
    h = lambda x, y: math.sin(two_pi * x) * math.cos(2.0 * two_pi * y) + 0.3 * math.sin(two_pi * (x + 2 * y))
    def grad_h(x, y):
        e = 1e-6
        return ((h(x + e, y) - h(x - e, y)) / (2 * e), (h(x, y + e) - h(x, y - e)) / (2 * e))
    worst = 0.0
    for sym in range(8):
        m = variant_matrix(sym)
        for s in SCALES:
            u = (0.123, 0.456)
            t = (m[0][0] * u[0] + m[0][1] * u[1], m[1][0] * u[0] + m[1][1] * u[1])
            tt = (t[0] * s + 0.3, t[1] * s + 0.7)
            gx, gy = grad_h(*tt)
            tex_slope = (-gx, -gy)
            # Shader : Slope = mul(transpose(M), TexSlope)
            shader = (m[0][0] * tex_slope[0] + m[1][0] * tex_slope[1], m[0][1] * tex_slope[0] + m[1][1] * tex_slope[1])
            world = lambda a, b: h((m[0][0] * a + m[0][1] * b) * s + 0.3, (m[1][0] * a + m[1][1] * b) * s + 0.7) / s
            e = 1e-6
            ref = (-(world(u[0] + e, u[1]) - world(u[0] - e, u[1])) / (2 * e),
                   -(world(u[0], u[1] + e) - world(u[0], u[1] - e)) / (2 * e))
            worst = max(worst, abs(shader[0] - ref[0]), abs(shader[1] - ref[1]))
    check(worst < 1e-4, "pentes à travers les 8 symétries et 5 échelles", "(écart max %.1e)" % worst)


SCALES = (0.625, 0.75, 1.0, 1.25, 1.5)


def test_variant_seams():
    """v3.1 : aux coutures de Frac (période de la couche et période parente), la coordonnée de
    texture d'une variante ne doit sauter que d'un entier (texture répétée : pas de joint)."""
    frac = lambda v: v - math.floor(v)
    worst = 0.0
    for period, ratio in ((8.0, 8.0), (64.0, 8.0), (512.0, 32.0)):
        parent = period * ratio
        # Coutures : une de la couche seule, une de la parente, loin de l'origine.
        for seam in (parent * 37 + period * 3, parent * 38):
            for sym in range(8):
                m = variant_matrix(sym)
                for s in SCALES:
                    def tex(x, y):
                        uc = frac(x / parent) * ratio + 0.37
                        vc = frac(y / parent) * ratio + 0.61
                        return (s * (m[0][0] * uc + m[0][1] * vc) + 0.3, s * (m[1][0] * uc + m[1][1] * vc) + 0.7)
                    e = period * 1e-6
                    for a, b in (((seam - e, 5.0), (seam + e, 5.0)), ((5.0, seam - e), (5.0, seam + e))):
                        ta, tb = tex(*a), tex(*b)
                        for k in range(2):
                            d = tb[k] - ta[k]
                            worst = max(worst, abs(d - round(d)))
    check(worst < 1e-3, "pas de joint aux coutures pour les 8 symétries x 5 échelles", "(écart %.1e)" % worst)


def test_shader():
    p = subprocess.run([sys.executable, os.path.join(HERE, "check_shader.py")], capture_output=True,
                       text=True, encoding="utf-8", errors="replace")
    print(p.stdout.strip())
    if p.returncode == 2:
        print("[--] compilation du shader : aucun compilateur, test sauté")
        return
    check(p.returncode == 0, "compilation de Regolith.ush (nœud Custom simulé)")


def main():
    test_determinism()
    test_tiling()
    test_normal_convention()
    test_crater_law()
    test_photometry()
    test_far_derivatives()
    test_variant_slopes()
    test_variant_seams()
    test_shader()
    print()
    if FAILURES:
        print("ÉCHECS :", ", ".join(FAILURES))
        return 1
    print("Tout est OK.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
