#!/usr/bin/env python3
"""Textures de régolithe tuilables et déterministes pour Pansélinos (lot A, étape 1).

Pur Python (bibliothèque standard + zlib), sans numpy ni Pillow. Même graine et
même taille donnent les mêmes pixels à système, Python et bibliothèque C égaux
(PRNG splitmix64 maison ; pow, cos, exp viennent de la libm, qui peut différer d'un
dernier bit entre systèmes). Les empreintes SHA-256 des pixels bruts sont écrites
dans manifest.json pour le vérifier.

Deux jeux de textures, chacun tuilable sur sa période :
  grain  : période 0,5 m  (grain fin, mottes, cailloux de 2 à 25 mm, cratères de 3 mm à 8 cm)
  relief : période 8 m    (ondulations, cratères de 3 cm à 2,5 m)

Les cratères suivent la distribution d'équilibre des mers (Minton et al. 2019) :
nombre cumulé N(>D) = k x 1,54 x D^-2 par m² (k = fraction de la saturation
géométrique, défaut 0,05), soit environ 100 fois plus de cratères de plus de 1 m
que de plus de 10 m. Les cratères frais (rares) sont profonds, à rebord, et
éclaircissent leurs éjectas ; les anciens (la majorité) sont des cuvettes adoucies.

Sorties par jeu (dans --out, défaut art/regolith/) :
  regolith_<jeu>_albedo.png  gris 8 bits, albédo ABSOLU encodé sRGB (moyenne ~0,13 linéaire)
  regolith_<jeu>_height.png  gris 16 bits, linéaire, [height_min_m, height_max_m] du manifeste
  regolith_<jeu>_normal.png  RVB 8 bits, linéaire, convention DirectX (vert = Y-), comme UE
  regolith_<jeu>_mask.png    gris 8 bits, linéaire : fraîcheur des cratères (0 vieux/absent, 1 frais)
  regolith_<jeu>_pack.png    RVB 8 bits, linéaire : R = albédo relatif (0,5 + 1,5 R = albédo / moyenne),
                             G = masque, B = hauteur 8 bits. C'est ce que lit Regolith.ush.
  regolith_<jeu>_preview.png aperçu (soleil rasant à 5° venant de l'est, ombres portées, 2x2 tuiles)
  manifest.json              paramètres, plages, empreintes

Usage :
  python tools/regolith/make_textures.py                 # 2048², quelques minutes
  python tools/regolith/make_textures.py --size 256      # essai rapide
"""

import argparse
import hashlib
import json
import math
import os
import struct
import sys
import time
import zlib

MASK64 = (1 << 64) - 1
GOLDEN = 0x9E3779B97F4A7C15
INV_2_53 = 1.0 / 9007199254740992.0

# Saturation géométrique des cratères (Gault 1970) : N_sat(>D) = 1,54 D^-2 par m².
GEOMETRIC_SATURATION = 1.54

SCRIPT_VERSION = "1.2"

# Canal R du pack : albédo relatif = PACK_ALBEDO_BIAS + PACK_ALBEDO_SCALE x R (plage 0,5 à 2,0).
PACK_ALBEDO_BIAS = 0.5
PACK_ALBEDO_SCALE = 1.5


# ---------------------------------------------------------------------------
# Hasard déterministe
# ---------------------------------------------------------------------------

def _mix64(z):
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return z ^ (z >> 31)


def hash_u01(*keys):
    """Hache une suite d'entiers en un flottant uniforme dans [0, 1)."""
    h = 0x243F6A8885A308D3
    for k in keys:
        h = _mix64((h + GOLDEN + (k & MASK64)) & MASK64)
    return (h >> 11) * INV_2_53


class Rng:
    """splitmix64 : suite reproductible, indépendante de la version de Python."""

    def __init__(self, seed):
        self.state = seed & MASK64

    def u01(self):
        self.state = (self.state + GOLDEN) & MASK64
        return (_mix64(self.state) >> 11) * INV_2_53

    def uniform(self, a, b):
        return a + (b - a) * self.u01()


# ---------------------------------------------------------------------------
# Champs (liste de lignes de flottants)
# ---------------------------------------------------------------------------

def new_field(n, value=0.0):
    return [[value] * n for _ in range(n)]


def add_value_noise(field, n, cells, amplitude, seed, octave_key):
    """Ajoute un octave de bruit de valeur périodique (réseau cells x cells, raccord quintique)."""
    if cells < 1 or cells > n:
        return
    lat = [[hash_u01(seed, octave_key, ix, iy) * 2.0 - 1.0 for ix in range(cells)] for iy in range(cells)]
    scale = cells / n
    c0, c1, sw = [], [], []
    for x in range(n):
        t = (x + 0.5) * scale - 0.5
        i = math.floor(t)
        f = t - i
        c0.append(i % cells)
        c1.append((i + 1) % cells)
        sw.append(f * f * f * (f * (f * 6.0 - 15.0) + 10.0))
    for y in range(n):
        r0 = lat[c0[y]]
        r1 = lat[c1[y]]
        sy = sw[y]
        row_lat = [a + (b - a) * sy for a, b in zip(r0, r1)]
        vals = [row_lat[a] + (row_lat[b] - row_lat[a]) * s for a, b, s in zip(c0, c1, sw)]
        field[y] = [o + amplitude * v for o, v in zip(field[y], vals)]


def add_fbm(field, n, base_cells, octaves, amplitude, persistence, seed, key):
    """Bruit fractal : fréquences base_cells x 2^o, amplitude x persistence^o."""
    amp = amplitude
    cells = base_cells
    for o in range(octaves):
        if cells > n // 2:
            break
        add_value_noise(field, n, cells, amp, seed, key * 64 + o)
        cells *= 2
        amp *= persistence


def field_stats(field):
    lo = min(min(r) for r in field)
    hi = max(max(r) for r in field)
    total = sum(sum(r) for r in field)
    count = len(field) * len(field[0])
    return lo, hi, total / count


# ---------------------------------------------------------------------------
# Cratères et cailloux (distance torique : la texture reste tuilable)
# ---------------------------------------------------------------------------

def sample_power_law_diameter(rng, d_min, d_max):
    """Diamètre tiré dans N(>D) ∝ D^-2 tronquée à [d_min, d_max]."""
    a = d_min ** -2.0
    b = d_max ** -2.0
    return (a - rng.u01() * (a - b)) ** -0.5


def crater_count(area_m2, d_min, d_max, k):
    return int(round(k * GEOMETRIC_SATURATION * area_m2 * (d_min ** -2.0 - d_max ** -2.0)))


def crater_profile(r, freshness, old_depth=0.03, flat_floor=0.0):
    """Hauteur normalisée par le diamètre D, r = distance / rayon.

    Frais : cuvette parabolique profonde (p/D = 0,20) à rebord (h/D = 0,04),
    éjectas en r^-3. Ancien : cuvette douce (p/D = old_depth, 0,015 à 0,06), sans rebord.
    flat_floor : rayon relatif du fond plat (0 = cuvette, ~0,4 = fond comblé).
    """
    f = freshness
    if flat_floor > 0.0:
        # Fond comblé : r ramené à 0 sur le fond, la paroi garde sa pente.
        r = max(0.0, (r - flat_floor) / (1.0 - flat_floor)) if r < 1.0 else r
    depth = old_depth + (0.20 - old_depth) * f
    rim = 0.04 * f
    if r < 1.0:
        fresh = (depth + rim) * (r * r - 1.0) + rim
    else:
        fresh = rim / (r * r * r)
    # Profil ancien : cuvette en cosinus, bord adouci jusqu'à r = 1,3.
    if r < 1.3:
        old = -depth * 0.5 * (1.0 + math.cos(math.pi * r / 1.3))
    else:
        old = 0.0
    # Plus le cratère est vieux, plus son profil est arrondi.
    w = f * f
    return old + (fresh - old) * w


def stamp_craters(height, mask, n, period_m, d_min, d_max, k, rng, stats, fresh_d_max=None):
    """Pose les cratères (sur 3 rayons pour les éjectas), additivement, avec repliement torique.

    fresh_d_max : au-delà de ce diamètre, le cratère est forcément usé. Un grand cratère frais
    serait reconnaissable et se répéterait à chaque période de la texture.
    """
    px = period_m / n
    count = crater_count(period_m * period_m, d_min, d_max, k)
    craters = []
    for _ in range(count):
        d = sample_power_law_diameter(rng, d_min, d_max)
        cx = rng.u01() * n
        cy = rng.u01() * n
        # Fraîcheur très asymétrique : à l'équilibre, la plupart des cratères sont usés.
        fresh = rng.u01() ** 4
        if fresh_d_max is not None and d > fresh_d_max:
            fresh = min(fresh, 0.1)
        # Forme : ellipticité (rapport d'axes 1 à ~1,45, le plus souvent proche de 1), contour
        # irrégulier (harmoniques 2 à 6, cratères plus ou moins polygonaux), profondeur et fond
        # variables. Un cratère parfaitement rond se repère et fait « répété ».
        shape = {
            "e": 1.0 + 0.45 * rng.u01() ** 2,
            "phi": rng.uniform(0.0, math.pi),
            "harm": [(kk, rng.uniform(-1.0, 1.0) * 0.10 / kk ** 0.6, rng.uniform(0.0, 2.0 * math.pi))
                     for kk in range(2, 7)],
            "old_depth": rng.uniform(0.015, 0.045),
            "flat": rng.uniform(0.25, 0.5) if rng.u01() < 0.25 else 0.0,
        }
        if d > 0.15 * period_m:
            # Les plus grands de la tuile restent discrets : larges, peu profonds, sans fond plat
            # (sinon ils dominent la tuile et trahissent sa répétition).
            shape["old_depth"] = min(shape["old_depth"], 0.02)
            shape["flat"] = 0.0
        craters.append((d, cx, cy, fresh, shape))
    # Les grands (en moyenne plus vieux) d'abord ; l'ordre ne change pas la hauteur (somme).
    craters.sort(key=lambda c: -c[0])
    for d, cx, cy, fresh, shape in craters:
        radius_px = 0.5 * d / px
        se = math.sqrt(shape["e"])
        cphi, sphi = math.cos(shape["phi"]), math.sin(shape["phi"])
        harm = shape["harm"]
        old_depth = shape["old_depth"]
        flat = shape["flat"]
        distort = 1.0 + sum(abs(a) for _, a, _ in harm)
        reach = radius_px * (3.0 if fresh > 0.05 else 1.3) * se * distort
        y0 = int(math.floor(cy - reach))
        y1 = int(math.ceil(cy + reach))
        x0 = int(math.floor(cx - reach))
        x1 = int(math.ceil(cx + reach))
        inv_r = 1.0 / radius_px
        mask_reach = 1.6
        for yy in range(y0, y1 + 1):
            dy = (yy + 0.5 - cy) * inv_r
            if abs(dy) * radius_px > reach:
                continue
            hrow = height[yy % n]
            mrow = mask[yy % n]
            for xx in range(x0, x1 + 1):
                dx = (xx + 0.5 - cx) * inv_r
                # Repère de l'ellipse (aire conservée), puis rayon déformé selon l'angle.
                ex = (dx * cphi + dy * sphi) / se
                ey = (-dx * sphi + dy * cphi) * se
                r0 = math.sqrt(ex * ex + ey * ey)
                if r0 * radius_px > reach:
                    continue
                th = math.atan2(ey, ex)
                r = r0 / (1.0 + sum(a * math.cos(kk * th + p) for kk, a, p in harm))
                xi = xx % n
                hrow[xi] += d * crater_profile(r, fresh, old_depth, flat)
                if r < mask_reach and fresh > 0.05:
                    m = fresh * (1.0 - smoothstep(0.7, mask_reach, r))
                    if m > mrow[xi]:
                        mrow[xi] = m
    stats["craters"] = count
    stats["crater_d_min_m"] = d_min
    stats["crater_d_max_m"] = d_max
    stats["crater_k_saturation"] = k


def stamp_pebbles(height, albedo_mul, n, period_m, d_min, d_max, coverage, rng, stats):
    """Cailloux à moitié enterrés : calottes, N(>d) ∝ d^-2, couverture donnée."""
    px = period_m / n
    # Couverture = ∫ (π/4) d² dN = (π/2) c ln(dmax/dmin) avec N(>d) = c d^-2 par m².
    c = coverage / (0.5 * math.pi * math.log(d_max / d_min))
    count = int(round(c * period_m * period_m * (d_min ** -2.0 - d_max ** -2.0)))
    for _ in range(count):
        d = sample_power_law_diameter(rng, d_min, d_max)
        cx = rng.u01() * n
        cy = rng.u01() * n
        emerge = rng.uniform(0.25, 0.55) * d
        tone = rng.uniform(0.7, 1.45)
        radius_px = 0.5 * d / px
        inv_r = 1.0 / radius_px
        y0 = int(math.floor(cy - radius_px))
        y1 = int(math.ceil(cy + radius_px))
        x0 = int(math.floor(cx - radius_px))
        x1 = int(math.ceil(cx + radius_px))
        for yy in range(y0, y1 + 1):
            dy = (yy + 0.5 - cy) * inv_r
            hrow = height[yy % n]
            arow = albedo_mul[yy % n]
            for xx in range(x0, x1 + 1):
                dx = (xx + 0.5 - cx) * inv_r
                q = 1.0 - dx * dx - dy * dy
                if q <= 0.0:
                    continue
                xi = xx % n
                bump = emerge * math.sqrt(q)
                hrow[xi] += bump
                arow[xi] = tone
    stats["pebbles"] = count
    stats["pebble_d_min_m"] = d_min
    stats["pebble_d_max_m"] = d_max


def smoothstep(e0, e1, x):
    t = (x - e0) / (e1 - e0)
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    return t * t * (3.0 - 2.0 * t)


# ---------------------------------------------------------------------------
# Jeux de textures
# ---------------------------------------------------------------------------

SETS = {
    # période, cratères (Dmin, Dmax), bruit (cellules de base, octaves, amplitude m, persistance)
    "grain": {
        "period_m": 0.5,
        "crater_d": (0.002, 0.12),
        "fresh_d_max": 0.04,
        "fbm": (8, 9, 0.0012, 0.62),
        "pebbles": (0.002, 0.025, 0.03),
        "albedo_fbm": (4, 9, 0.10, 0.80),
        "speckle": 0.10,
    },
    "relief": {
        "period_m": 8.0,
        "crater_d": (0.02, 3.0),
        "fresh_d_max": 0.8,
        "fbm": (2, 9, 0.020, 0.55),
        "pebbles": None,
        "albedo_fbm": (2, 8, 0.07, 0.75),
        "speckle": 0.04,
    },
}


def build_set(name, n, seed, k, albedo_mean):
    cfg = SETS[name]
    period = cfg["period_m"]
    px = period / n
    set_seed = (seed * 1000003 + sum(name.encode())) & MASK64
    rng = Rng(set_seed)
    stats = {"period_m": period, "size_px": n, "pixel_m": px}

    t0 = time.time()
    height = new_field(n)
    base_cells, octaves, amp, pers = cfg["fbm"]
    add_fbm(height, n, base_cells, octaves, amp, pers, set_seed, 1)

    mask = new_field(n)
    d_min, d_max = cfg["crater_d"]
    d_min = max(d_min, 3.0 * px)
    stamp_craters(height, mask, n, period, d_min, d_max, k, rng, stats, cfg["fresh_d_max"])
    stats["crater_fresh_d_max_m"] = cfg["fresh_d_max"]

    pebble_tone = new_field(n, 1.0)
    if cfg["pebbles"]:
        p_min, p_max, coverage = cfg["pebbles"]
        p_min = max(p_min, 3.0 * px)
        stamp_pebbles(height, pebble_tone, n, period, p_min, p_max, coverage, rng, stats)

    # Albédo relatif : variations lentes + moucheture + éjectas frais plus clairs + cailloux.
    rel = new_field(n)
    ab_cells, ab_oct, ab_amp, ab_pers = cfg["albedo_fbm"]
    add_fbm(rel, n, ab_cells, ab_oct, ab_amp, ab_pers, set_seed, 2)
    speckle = cfg["speckle"]
    if speckle > 0.0:
        add_value_noise(rel, n, n // 2, speckle, set_seed, 3 * 64)
    for y in range(n):
        rel[y] = [(1.0 + a) * (1.0 + 0.30 * m) * t for a, m, t in zip(rel[y], mask[y], pebble_tone[y])]
    # Normalise la moyenne à 1.
    _, _, mean_rel = field_stats(rel)
    for y in range(n):
        rel[y] = [v / mean_rel for v in rel[y]]

    # Hauteur centrée sur 0.
    h_lo, h_hi, h_mean = field_stats(height)
    for y in range(n):
        height[y] = [v - h_mean for v in height[y]]
    h_lo -= h_mean
    h_hi -= h_mean

    stats["height_min_m"] = h_lo
    stats["height_max_m"] = h_hi
    stats["albedo_mean_linear"] = albedo_mean
    rlo, rhi, _ = field_stats(rel)
    stats["albedo_relative_min"] = rlo
    stats["albedo_relative_max"] = rhi
    stats["build_seconds"] = round(time.time() - t0, 1)
    return height, rel, mask, stats


# ---------------------------------------------------------------------------
# Encodage
# ---------------------------------------------------------------------------

def to_srgb(c):
    if c <= 0.0031308:
        return 12.92 * c
    return 1.055 * (c ** (1.0 / 2.4)) - 0.055


def q8(v):
    i = int(v * 255.0 + 0.5)
    return 0 if i < 0 else (255 if i > 255 else i)


def q16(v):
    i = int(v * 65535.0 + 0.5)
    return 0 if i < 0 else (65535 if i > 65535 else i)


def normals_dx(height, n, px, strength=1.0):
    """Normales en espace tangent, convention DirectX (UE) : vert = -dh/d(ligne).

    Lignes de l'image = +v. Une pente qui monte vers le bas de l'image donne une
    normale penchée vers le haut de l'image, donc une composante v négative :
    vert < 0,5.
    """
    rows = []
    inv = strength / (2.0 * px)
    for y in range(n):
        row = height[y]
        up = height[(y - 1) % n]
        down = height[(y + 1) % n]
        left = row[-1:] + row[:-1]
        right = row[1:] + row[:1]
        out = bytearray(3 * n)
        for x, (l, r, u, d) in enumerate(zip(left, right, up, down)):
            nx = -(r - l) * inv
            ny = -(d - u) * inv
            il = 1.0 / math.sqrt(nx * nx + ny * ny + 1.0)
            out[3 * x] = q8(nx * il * 0.5 + 0.5)
            out[3 * x + 1] = q8(ny * il * 0.5 + 0.5)
            out[3 * x + 2] = q8(il * 0.5 + 0.5)
        rows.append(bytes(out))
    return rows


def write_png(path, width, height, rows, color_type, bit_depth, srgb=False):
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, bit_depth, color_type, 0, 0, 0)
    body = chunk(b"IHDR", ihdr)
    if srgb:
        body += chunk(b"sRGB", b"\x00")
    body += chunk(b"IDAT", zlib.compress(raw, 9))
    body += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + body)
    return hashlib.sha256(b"".join(rows)).hexdigest()


def preview(height, rel, n, px, albedo_mean, sun_elev_deg=5.0, max_size=512):
    """Rendu simple : soleil venant de +x (est), élévation donnée, ombres portées
    (balayage d'horizon torique), photométrie lunaire-Lambert vue du dessus. 2x2 tuiles."""
    step = max(1, n // (max_size // 2))
    m = n // step
    tan_e = math.tan(math.radians(sun_elev_deg))
    sun = (math.cos(math.radians(sun_elev_deg)), 0.0, math.sin(math.radians(sun_elev_deg)))
    img = []
    for yi in range(m):
        y = yi * step
        row = height[y]
        # Horizon vers +x, en parcourant la ligne deux fois (repliement).
        shadow = [False] * n
        horizon = -1e30
        for k in range(2 * n - 1, -1, -1):
            x = k % n
            horizon -= px * tan_e
            h = row[x]
            if k < n:
                shadow[x] = horizon > h
            if h > horizon:
                horizon = h
        up = height[(y - 1) % n]
        down = height[(y + 1) % n]
        vals = []
        for xi in range(m):
            x = xi * step
            nx = -(row[(x + 1) % n] - row[(x - 1) % n]) / (2 * px)
            ny = -(down[x] - up[x]) / (2 * px)
            il = 1.0 / math.sqrt(nx * nx + ny * ny + 1.0)
            mu0 = max(0.0, (nx * sun[0] + ny * sun[1] + sun[2]) * il)
            mu = il
            lit = 0.0 if shadow[x] else 2.0 * mu0 / (mu0 + mu + 1e-6)
            radiance = albedo_mean * rel[y][x] * (0.02 + lit)
            vals.append(q8(to_srgb(min(1.0, radiance * 2.2))))
        img.append(bytes(vals + vals))
    img = img + img
    return img, 2 * m


def write_set(out_dir, name, height, rel, mask, stats, albedo_mean):
    n = stats["size_px"]
    px = stats["pixel_m"]
    h_lo = stats["height_min_m"]
    h_hi = stats["height_max_m"]
    span = (h_hi - h_lo) or 1.0
    files = {}

    def path(kind):
        return os.path.join(out_dir, "regolith_%s_%s.png" % (name, kind))

    albedo_rows = [bytes(q8(to_srgb(albedo_mean * v)) for v in r) for r in rel]
    files["albedo"] = write_png(path("albedo"), n, n, albedo_rows, 0, 8, srgb=True)

    height_rows = [b"".join(struct.pack(">H", q16((v - h_lo) / span)) for v in r) for r in height]
    files["height"] = write_png(path("height"), n, n, height_rows, 0, 16)

    files["normal"] = write_png(path("normal"), n, n, normals_dx(height, n, px), 2, 8)

    mask_rows = [bytes(q8(v) for v in r) for r in mask]
    files["mask"] = write_png(path("mask"), n, n, mask_rows, 0, 8)

    pack_rows = []
    for hr, ar, mr in zip(height, rel, mask):
        out = bytearray(3 * n)
        for x, (h, a, m) in enumerate(zip(hr, ar, mr)):
            out[3 * x] = q8((a - PACK_ALBEDO_BIAS) / PACK_ALBEDO_SCALE)
            out[3 * x + 1] = q8(m)
            out[3 * x + 2] = q8((h - h_lo) / span)
        pack_rows.append(bytes(out))
    files["pack"] = write_png(path("pack"), n, n, pack_rows, 2, 8)

    prev_rows, pm = preview(height, rel, n, px, albedo_mean)
    write_png(path("preview"), pm, pm, prev_rows, 0, 8, srgb=True)
    return files


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--size", type=int, default=2048, help="côté en pixels (puissance de 2), défaut 2048")
    ap.add_argument("--seed", type=int, default=1969, help="graine commune, défaut 1969")
    ap.add_argument("--k", type=float, default=0.05,
                    help="densité de cratères en fraction de la saturation géométrique, défaut 0,05")
    ap.add_argument("--albedo-mean", type=float, default=0.13, help="albédo linéaire moyen, défaut 0,13")
    ap.add_argument("--sets", default="grain,relief", help="jeux à produire, défaut grain,relief")
    default_out = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "art", "regolith"))
    ap.add_argument("--out", default=default_out, help="dossier de sortie, défaut art/regolith/")
    args = ap.parse_args(argv)

    n = args.size
    if n < 16 or n & (n - 1):
        ap.error("--size doit être une puissance de 2 >= 16")
    os.makedirs(args.out, exist_ok=True)
    manifest = {
        "generator": "tools/regolith/make_textures.py",
        "version": SCRIPT_VERSION,
        "seed": args.seed,
        "size_px": n,
        "crater_law": "N(>D) = k * 1.54 * D^-2 par m2 (equilibre, Minton et al. 2019)",
        "k_saturation": args.k,
        "normal_convention": "DirectX (vert = Y-), espace tangent, u = colonnes, v = lignes vers le bas",
        "pack_layout": "R = (albedo relatif - 0.5) / 1.5 (lineaire), G = masque fraicheur, B = hauteur 8 bits",
        "albedo_png": "albedo absolu encode sRGB (importer avec sRGB coche)",
        "sets": {},
    }
    for name in [s.strip() for s in args.sets.split(",") if s.strip()]:
        if name not in SETS:
            ap.error("jeu inconnu : " + name)
        print("[%s] génération %d² ..." % (name, n), flush=True)
        height, rel, mask, stats = build_set(name, n, args.seed, args.k, args.albedo_mean)
        print("[%s] %s cratères, %s cailloux, %.1f s ; écriture ..." % (
            name, stats.get("craters"), stats.get("pebbles", 0), stats["build_seconds"]), flush=True)
        stats["sha256_pixels"] = write_set(args.out, name, height, rel, mask, stats, args.albedo_mean)
        manifest["sets"][name] = stats
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False, sort_keys=True)
        f.write("\n")
    print("Terminé :", args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
