#!/usr/bin/env python3
"""Carte d'horizon de la texture « grain » du régolithe (lot « sol proche », chantier 3).

Lit regolith_<jeu>_height.png (gris 16 bits) et manifest.json produits par
tools/regolith/make_textures.py, appelle bake_horizon (C++, PanMicroShadow) et
écrit deux PNG RGBA 8 bits linéaires à côté des textures :
  regolith_<jeu>_horizon0.png   directions 0 à 3 (R, G, B, A)
  regolith_<jeu>_horizon1.png   directions 4 à 7
Direction d : angle d x 45° compté de +u (colonnes) vers +v (lignes vers le bas),
valeur = sin(élévation de l'horizon) x 255. À importer dans Unreal sans sRGB,
compression « Default » (BC7) ou « VectorDisplacementmap » (RGBA8 sans perte).

Pur Python (bibliothèque standard + zlib).

Usage :
  python tools/grounddetail/bake_horizon.py --exe build/grounddetail/bake_horizon
  python tools/grounddetail/bake_horizon.py --exe ... --dossier art/regolith --jeu grain --portee-cm 8
"""
import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))


def read_png(path):
    """(largeur, hauteur, canaux, profondeur, lignes) d'un PNG non entrelacé."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("%s n'est pas un PNG (pointeur Git LFS ? lancer « git lfs pull »)" % path)
    pos, idat, ihdr = 8, [], None
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat.append(body)
        pos += 12 + length
    w, h, depth, ctype, _, _, interlace = ihdr
    if interlace:
        raise ValueError("PNG entrelacé non pris en charge")
    chans = {0: 1, 2: 3, 4: 2, 6: 4}[ctype]
    bpp = max(1, chans * depth // 8)
    stride = w * chans * depth // 8
    raw = zlib.decompress(b"".join(idat))
    rows, prev, p = [], bytearray(stride), 0
    for _ in range(h):
        ftype = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ftype == 1:
                line[i] = (line[i] + a) & 255
            elif ftype == 2:
                line[i] = (line[i] + b) & 255
            elif ftype == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif ftype == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, chans, depth, rows


def write_png_rgba(path, w, h, pixels):
    rows = b"".join(b"\x00" + pixels[y * w * 4:(y + 1) * w * 4] for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(rows, 9)))
        f.write(chunk(b"IEND", b""))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--exe", required=True, help="chemin de bake_horizon (cible CMake de tools/grounddetail)")
    ap.add_argument("--dossier", default=os.path.join(ROOT, "art", "regolith"), help="dossier des textures et de manifest.json")
    ap.add_argument("--jeu", default="grain", help="jeu de textures (défaut grain)")
    ap.add_argument("--portee-cm", type=float, default=8.0, help="portée de la recherche d'horizon (défaut 8 cm)")
    args = ap.parse_args(argv)

    with open(os.path.join(args.dossier, "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    s = manifest["sets"][args.jeu]
    lo, hi, pixel_m = s["height_min_m"], s["height_max_m"], s["pixel_m"]
    w, h, chans, depth, rows = read_png(os.path.join(args.dossier, "regolith_%s_height.png" % args.jeu))
    if chans != 1 or depth != 16:
        raise SystemExit("hauteur attendue en gris 16 bits")
    span = (hi - lo) / 65535.0
    heights = bytearray()
    for r in rows:
        vals = struct.unpack(">%dH" % w, r)
        heights += struct.pack("<%df" % w, *[lo + v * span for v in vals])
    portee_px = max(1, int(round(args.portee_cm / 100.0 / pixel_m)))
    with tempfile.TemporaryDirectory() as tmp:
        hin = os.path.join(tmp, "h.f32")
        o0, o1 = os.path.join(tmp, "o0.rgba"), os.path.join(tmp, "o1.rgba")
        with open(hin, "wb") as f:
            f.write(heights)
        print("%s : %d x %d px de %.3f mm, portée %d px ..." % (args.jeu, w, h, pixel_m * 1000.0, portee_px), flush=True)
        subprocess.run([args.exe, hin, str(w), str(h), repr(pixel_m), str(portee_px), o0, o1], check=True)
        for k, src in enumerate((o0, o1)):
            with open(src, "rb") as f:
                px = f.read()
            dst = os.path.join(args.dossier, "regolith_%s_horizon%d.png" % (args.jeu, k))
            write_png_rgba(dst, w, h, px)
            print("écrit", dst)
    return 0


if __name__ == "__main__":
    sys.exit(main())
