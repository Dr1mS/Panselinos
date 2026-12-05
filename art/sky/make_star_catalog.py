"""Convertit le Yale Bright Star Catalogue (BSC5) en PanStarCatalog.inl pour le module C++.

Usage (Python 3.8+, bibliothèque standard seulement) :
  python art/sky/make_star_catalog.py                       # lit art/sky/source/bsc5_catalog.gz
  python art/sky/make_star_catalog.py --input chemin/catalog.gz --limit-mag 6.5
  python art/sky/make_star_catalog.py --placeholder         # liste provisoire de 21 étoiles

Source : Hoffleit & Warren, The Bright Star Catalogue, 5th Revised Ed. (Yale, 1991), catalogue
CDS V/50 (fichier « catalog.gz »), aussi distribué par la NASA (HEASARC, table bsc5p) sous
licence « U.S. Government Works » (domaine public). Positions J2000, magnitude V, indice B-V.

Sortie : PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanStarCatalog.inl (~9 100 étoiles).
Le format à colonnes fixes est vérifié sur des étoiles connues (Sirius, Véga, Canopus) : si une
colonne est mal lue, le script s'arrête au lieu d'écrire un ciel faux.
"""

import argparse
import gzip
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_INPUT = os.path.join(ROOT, "art", "sky", "source", "bsc5_catalog.gz")
DEFAULT_OUTPUT = os.path.join(ROOT, "PanselinosPOC", "Source", "PanselinosPOC", "Private", "Sky", "PanStarCatalog.inl")

# Liste provisoire (avant conversion du BSC5) : les 21 étoiles les plus brillantes, J2000,
# valeurs arrondies. (nom, RA h m s, Dec signe d m s, V, B-V)
PLACEHOLDER = [
    ("Sirius", (6, 45, 8.9), (-1, 16, 42, 58), -1.46, 0.00),
    ("Canopus", (6, 23, 57.1), (-1, 52, 41, 44), -0.72, 0.15),
    ("Rigil Kentaurus", (14, 39, 36.5), (-1, 60, 50, 2), -0.27, 0.71),
    ("Arcturus", (14, 15, 39.7), (1, 19, 10, 57), -0.04, 1.23),
    ("Vega", (18, 36, 56.3), (1, 38, 47, 1), 0.03, 0.00),
    ("Capella", (5, 16, 41.4), (1, 45, 59, 53), 0.08, 0.80),
    ("Rigel", (5, 14, 32.3), (-1, 8, 12, 6), 0.12, -0.03),
    ("Procyon", (7, 39, 18.1), (1, 5, 13, 30), 0.38, 0.42),
    ("Achernar", (1, 37, 42.8), (-1, 57, 14, 12), 0.46, -0.16),
    ("Betelgeuse", (5, 55, 10.3), (1, 7, 24, 25), 0.50, 1.85),
    ("Hadar", (14, 3, 49.4), (-1, 60, 22, 23), 0.61, -0.23),
    ("Altair", (19, 50, 47.0), (1, 8, 52, 6), 0.77, 0.22),
    ("Acrux", (12, 26, 35.9), (-1, 63, 5, 57), 0.77, -0.24),
    ("Aldebaran", (4, 35, 55.2), (1, 16, 30, 33), 0.85, 1.54),
    ("Antares", (16, 29, 24.4), (-1, 26, 25, 55), 0.96, 1.83),
    ("Spica", (13, 25, 11.6), (-1, 11, 9, 41), 0.97, -0.23),
    ("Pollux", (7, 45, 18.9), (1, 28, 1, 34), 1.14, 1.00),
    ("Fomalhaut", (22, 57, 39.0), (-1, 29, 37, 20), 1.16, 0.09),
    ("Deneb", (20, 41, 25.9), (1, 45, 16, 49), 1.25, 0.09),
    ("Mimosa", (12, 47, 43.3), (-1, 59, 41, 19), 1.25, -0.23),
    ("Regulus", (10, 8, 22.3), (1, 11, 58, 2), 1.35, -0.11),
]

# Contrôles du format BSC5 : HR -> (RA deg, Dec deg, V), tolérances 0,05° et 0,02 mag.
KNOWN = {
    2491: (101.287, -16.716, -1.46),   # Sirius
    7001: (279.234, 38.784, 0.03),     # Véga
    2326: (95.988, -52.696, -0.72),    # Canopus
}


def parse_bsc5_line(line):
    """Renvoie (hr, ra_deg, dec_deg, vmag, bv) ou None (entrées sans position : novas, amas)."""
    if len(line) < 107:
        return None
    try:
        hr = int(line[0:4])
        ra_h, ra_m, ra_s = line[75:77], line[77:79], line[79:83]
        de_sign, de_d, de_m, de_s = line[83], line[84:86], line[86:88], line[88:90]
        vmag = line[102:107]
        bv = line[109:114] if len(line) >= 114 else ""
        if not ra_h.strip() or not de_d.strip() or not vmag.strip():
            return None
        ra = (int(ra_h) + int(ra_m) / 60.0 + float(ra_s) / 3600.0) * 15.0
        dec = int(de_d) + int(de_m) / 60.0 + int(de_s) / 3600.0
        if de_sign == "-":
            dec = -dec
        elif de_sign != "+":
            raise ValueError("signe de déclinaison inattendu : %r" % de_sign)
        bv_value = float(bv) if bv.strip() else None
        return hr, ra, dec, float(vmag), bv_value
    except ValueError as e:
        raise ValueError("ligne BSC5 illisible (%s) : %r" % (e, line[:40]))


def read_bsc5(path):
    opener = gzip.open if path.endswith(".gz") else open
    stars = []
    with opener(path, "rt", encoding="ascii", errors="replace") as f:
        for line in f:
            rec = parse_bsc5_line(line.rstrip("\n"))
            if rec:
                stars.append(rec)
    by_hr = {s[0]: s for s in stars}
    for hr, (ra, dec, v) in KNOWN.items():
        s = by_hr.get(hr)
        if s is None or abs(s[1] - ra) > 0.05 or abs(s[2] - dec) > 0.05 or abs(s[3] - v) > 0.02:
            raise SystemExit("Contrôle du format BSC5 raté sur HR %d : lu %r, attendu %r" % (hr, s, (ra, dec, v)))
    return stars


def placeholder_stars():
    out = []
    for i, (_, (h, m, s), (sign, d, dm, ds), v, bv) in enumerate(PLACEHOLDER):
        ra = (h + m / 60.0 + s / 3600.0) * 15.0
        dec = sign * (d + dm / 60.0 + ds / 3600.0)
        out.append((i + 1, ra, dec, v, bv))
    return out


# --- Couleur : B-V -> température (Ballesteros 2012) -> spectre de Planck -> XYZ -> sRGB linéaire ---

def _g(x, mu, s1, s2):
    t = (x - mu) / (s1 if x < mu else s2)
    return math.exp(-0.5 * t * t)


def _cmf(lam):
    # Ajustement analytique des fonctions colorimétriques CIE 1931 (Wyman, Sloan, Shirley 2013).
    x = 1.056 * _g(lam, 599.8, 37.9, 31.0) + 0.362 * _g(lam, 442.0, 16.0, 26.7) - 0.065 * _g(lam, 501.1, 20.4, 26.2)
    y = 0.821 * _g(lam, 568.8, 46.9, 40.5) + 0.286 * _g(lam, 530.9, 16.3, 31.1)
    z = 1.217 * _g(lam, 437.0, 11.8, 36.0) + 0.681 * _g(lam, 459.0, 26.0, 13.8)
    return x, y, z


def bv_to_temperature(bv):
    return 4600.0 * (1.0 / (0.92 * bv + 1.7) + 1.0 / (0.92 * bv + 0.62))


def temperature_to_linear_rgb(t):
    h, c, k = 6.62607015e-34, 2.99792458e8, 1.380649e-23
    X = Y = Z = 0.0
    for lam in range(380, 781, 5):
        l = lam * 1e-9
        b = 1.0 / (l ** 5 * (math.exp(min(700.0, h * c / (l * k * t))) - 1.0))
        x, y, z = _cmf(lam)
        X += b * x
        Y += b * y
        Z += b * z
    r = 3.2406 * X - 1.5372 * Y - 0.4986 * Z
    g = -0.9689 * X + 1.8758 * Y + 0.0415 * Z
    bl = 0.0557 * X - 0.2040 * Y + 1.0570 * Z
    r, g, bl = max(r, 0.0), max(g, 0.0), max(bl, 0.0)
    m = max(r, g, bl)
    return (r / m, g / m, bl / m) if m > 0 else (1.0, 1.0, 1.0)


def star_color(bv):
    if bv is None:
        bv = 0.6
    bv = min(max(bv, -0.4), 2.0)
    return temperature_to_linear_rgb(bv_to_temperature(bv))


def write_inl(stars, path, placeholder, source):
    stars = sorted(stars, key=lambda s: s[3])
    lines = [
        "// GÉNÉRÉ par art/sky/make_star_catalog.py : ne pas modifier à la main.",
        "// Source : %s" % source,
        "// %d étoiles, triées par magnitude. X, Y, Z : direction équatoriale J2000 ; V ; R, G, B linéaires." % len(stars),
        "static const bool PanStarCatalogIsPlaceholder = %s;" % ("true" if placeholder else "false"),
        # Texte ASCII : la chaîne est compilée par MSVC.
        "static const char* const PanStarCatalogSourceText = \"%s\";" % source.encode("ascii", "replace").decode().replace("\"", "'"),
        "static const FStarRecord PanStarCatalogData[] = {",
    ]
    for hr, ra, dec, v, bv in stars:
        a, d = math.radians(ra), math.radians(dec)
        x, y, z = math.cos(d) * math.cos(a), math.cos(d) * math.sin(a), math.sin(d)
        r, g, b = star_color(bv)
        lines.append("\t{%.7ff, %.7ff, %.7ff, %.2ff, %d, %d, %d}," % (x, y, z, v, round(r * 255), round(g * 255), round(b * 255)))
    lines.append("};")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    return len(stars)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--input", default=DEFAULT_INPUT)
    ap.add_argument("--output", default=DEFAULT_OUTPUT)
    ap.add_argument("--limit-mag", type=float, default=6.5)
    ap.add_argument("--placeholder", action="store_true", help="écrit la liste provisoire de 21 étoiles")
    args = ap.parse_args()

    if args.placeholder:
        n = write_inl(placeholder_stars(), args.output, True,
                      "liste provisoire de 21 etoiles (valeurs arrondies), a remplacer par le BSC5")
    else:
        if not os.path.exists(args.input):
            sys.exit("Catalogue introuvable : %s (lancer d'abord art/sky/fetch_sky_data.py)" % args.input)
        stars = [s for s in read_bsc5(args.input) if s[3] <= args.limit_mag]
        n = write_inl(stars, args.output, False,
                      "Yale Bright Star Catalogue 5th rev. ed. (CDS V/50), V <= %.1f" % args.limit_mag)
    print("%d étoiles écrites dans %s" % (n, args.output))


if __name__ == "__main__":
    main()
