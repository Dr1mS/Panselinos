#!/usr/bin/env python3
"""Aperçu hors éditeur de l'anti-tuilage de Regolith.ush (vue de dessus, soleil rasant).

Réplique en Python les couches macro (64 m) et méso (512 m) du shader, avec le même
hachage (PCG) et le même bruit périodique, sur la texture relief générée. Rend deux
images côte à côte : à gauche AntiTiling = 0 (une lecture, motif répété), à droite
AntiTiling = 1. Sert à vérifier la logique, pas le rendu final (pas de mip, pas de
photométrie complète, pas d'imagerie Cesium).

Usage : python tools/regolith/preview_antitiling.py [--size-m 1024] [--px 512] [--out fichier.png]
"""

import argparse
import math
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_textures as mt  # noqa: E402

ART = os.path.normpath(os.path.join(HERE, "..", "..", "art", "regolith"))
M32 = 0xFFFFFFFF


def read_png_gray16(path):
    with open(path, "rb") as f:
        data = f.read()
    pos = 8
    idat = b""
    w = h = 0
    while pos < len(data):
        n = struct.unpack(">I", data[pos:pos + 4])[0]
        tag = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + n]
        if tag == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            assert depth == 16 and ctype == 0, "attendu : gris 16 bits"
        elif tag == b"IDAT":
            idat += body
        pos += 12 + n
    raw = zlib.decompress(idat)
    stride = 2 * w + 1
    rows = []
    for y in range(h):
        line = raw[y * stride:(y + 1) * stride]
        assert line[0] == 0, "filtre PNG non géré (le générateur écrit le filtre 0)"
        rows.append([v / 65535.0 for v in struct.unpack(">%dH" % w, line[1:])])
    return rows


def downsample(field, m):
    n = len(field)
    k = n // m
    out = []
    for y in range(m):
        row = []
        for x in range(m):
            s = 0.0
            for yy in range(y * k, y * k + k):
                r = field[yy]
                s += sum(r[x * k:x * k + k])
            row.append(s / (k * k))
        out.append(row)
    return out


# --- Réplique de RegolithHash / RegolithPeriodicNoise -------------------------

def rhash(cx, cy):
    qx = int(max(cx, 0.0)) & M32
    qy = int(max(cy, 0.0)) & M32
    h = ((qx * 1597334677) & M32) ^ ((qy * 3812015801) & M32)
    h = (h * 747796405 + 2891336453) & M32
    h = (((h >> ((h >> 28) + 4)) ^ h) * 277803737) & M32
    h = (h >> 22) ^ h
    return (h >> 8) * (1.0 / 16777216.0)


def pnoise(x, y, cells):
    px, py = x * cells, y * cells
    i0x, i0y = math.floor(px), math.floor(py)
    fx, fy = px - i0x, py - i0y
    i0x %= cells
    i0y %= cells
    i1x = (i0x + 1) % cells
    i1y = (i0y + 1) % cells
    sx = fx * fx * fx * (fx * (fx * 6 - 15) + 10)
    sy = fy * fy * fy * (fy * (fy * 6 - 15) + 10)
    a, b = rhash(i0x, i0y), rhash(i1x, i0y)
    c, d = rhash(i0x, i1y), rhash(i1x, i1y)
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy


def smoothstep(e0, e1, x):
    t = min(1.0, max(0.0, (x - e0) / (e1 - e0)))
    return t * t * (3 - 2 * t)


def bilinear(field, u, v):
    m = len(field)
    x = (u % 1.0) * m - 0.5
    y = (v % 1.0) * m - 0.5
    x0, y0 = math.floor(x), math.floor(y)
    fx, fy = x - x0, y - y0
    x0 %= m
    y0 %= m
    x1, y1 = (x0 + 1) % m, (y0 + 1) % m
    a = field[y0][x0] + (field[y0][x1] - field[y0][x0]) * fx
    b = field[y1][x0] + (field[y1][x1] - field[y1][x0]) * fx
    return a + (b - a) * fy


def variant_fetch(field, u, v, kk):
    """Réplique de RegolithMakeVariant / RegolithFetchVariant : symétrie, échelle, décalage.
    Renvoie la hauteur normalisée divisée par l'échelle (cratères auto-similaires)."""
    if kk is None:
        return bilinear(field, u, v)
    sym = min(int(rhash(kk, 101.0) * 8.0), 7)
    su = -1.0 if sym & 2 else 1.0
    sv = -1.0 if sym & 4 else 1.0
    tu, tv = (su * v, sv * u) if sym & 1 else (su * u, sv * v)
    pick = rhash(kk, 211.0)
    s = 0.7071 if pick < 0.3333 else (1.0 if pick < 0.6667 else 1.4142)
    return bilinear(field, tu * s + rhash(kk, 17.0), tv * s + rhash(kk, 59.0)) / s


def layer_slope(field, x, y, period, swap, off, cells, anti, height_scale, step):
    """Pente (dH/dx, dH/dy) d'une couche au point (x, y) en mètres, comme le shader : pente de
    chaque variante, puis mélange des pentes (pas des hauteurs) dans la bande de transition."""
    def uv(px_, py_):
        a, b = px_ / period, py_ / period
        if swap:
            a, b = b, a
        return a + off[0], b + off[1]

    def slope_of(kk):
        h = lambda px_, py_: variant_fetch(field, *uv(px_, py_), kk) * height_scale
        return ((h(x + step, y) - h(x - step, y)) / (2 * step),
                (h(x, y + step) - h(x, y - step)) / (2 * step),
                variant_fetch(field, *uv(x, y), kk))

    if not anti:
        sx, sy, _ = slope_of(None)
        return sx, sy
    tu, tv = x / 16384.0, y / 16384.0
    if swap:
        tu, tv = tv, tu
    k = pnoise(tu, tv, cells) * 8.0
    ki = math.floor(k)
    t = smoothstep(0.35, 0.65, k - ki)
    if t <= 0.0:
        return slope_of(ki)[:2]
    if t >= 1.0:
        return slope_of(ki + 1.0)[:2]
    ax, ay, ha = slope_of(ki)
    bx, by, hb = slope_of(ki + 1.0)
    tb = min(1.0, max(0.0, t + (hb - ha) * 2.0 * t * (1.0 - t)))
    return ax + (bx - ax) * tb, ay + (by - ay) * tb


def render(fields, size_m, px, anti, span_m):
    """Pentes macro (64 m) + méso (512 m) additionnées, ombrage soleil à 15° venant de l'est."""
    step = size_m / px
    macro, meso = fields
    sun = (math.cos(math.radians(15)), 0.0, math.sin(math.radians(15)))
    out = []
    for j in range(px):
        y = j * step
        vals = []
        for i in range(px):
            x = i * step
            # Macro : axes permutés et décalés comme dans le shader ; méso : décalé.
            mx, my = layer_slope(macro, x, y, 64.0, True, (0.37, 0.61), 64.0, anti, span_m * 8.0, step)
            sx, sy = layer_slope(meso, x, y, 512.0, False, (0.13, 0.79), 8.0, anti, span_m * 64.0, step)
            dx, dy = mx + sx, my + sy
            il = 1.0 / math.sqrt(dx * dx + dy * dy + 1.0)
            mu0 = max(0.0, (-dx * sun[0] - dy * sun[1] + sun[2]) * il)
            vals.append(mt.q8(mt.to_srgb(min(1.0, 0.12 * 2.0 * mu0 / (mu0 + il) * 3.0 + 0.01))))
        out.append(vals)
    return out


def pow2_at_most(n):
    p = 16
    while p * 2 <= n:
        p *= 2
    return p


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--size-m", type=float, default=1024.0)
    ap.add_argument("--px", type=int, default=384)
    ap.add_argument("--out", default=os.path.join(ART, "antitiling_preview.png"))
    args = ap.parse_args()
    with open(os.path.join(ART, "manifest.json"), encoding="utf-8") as f:
        import json
        rel = json.load(f)["sets"]["relief"]
    span_m = rel["height_max_m"] - rel["height_min_m"]
    height = read_png_gray16(os.path.join(ART, "regolith_relief_height.png"))
    # Mips adaptés à l'échelle : texel ~ pixel de l'aperçu.
    step = args.size_m / args.px
    # Tailles en puissances de 2 : le sous-échantillonnage reste tuilable.
    macro = downsample(height, pow2_at_most(min(len(height), int(64.0 / step) * 2)))
    meso = downsample(height, pow2_at_most(min(len(height), int(512.0 / step) * 2)))
    left = render((macro, meso), args.size_m, args.px, False, span_m)
    right = render((macro, meso), args.size_m, args.px, True, span_m)
    rows = [bytes(a + [0] * 6 + b) for a, b in zip(left, right)]
    mt.write_png(args.out, 2 * args.px + 6, args.px, rows, 0, 8, srgb=True)
    print("Aperçu :", args.out)


if __name__ == "__main__":
    main()
