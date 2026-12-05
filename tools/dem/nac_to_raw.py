"""Convertit un MNT LROC NAC (GeoTIFF float32 non compressé + étiquette PDS .LBL) en fichier brut.

Sortie : <nom>.f32 (float32 petit-boutiste, lignes du nord vers le sud) et <nom>.json (projection).
Python pur (struct), sans GDAL.

  python tools/dem/nac_to_raw.py data/dem/apollo11/NAC_DTM_APOLLO11.TIF data/dem/apollo11/nac_apollo11
"""

import json
import math
import re
import struct
import sys


def read_label(path):
    text = open(path, encoding="latin-1").read()

    def num(key):
        m = re.search(r"^\s*" + key + r"\s*=\s*([-+0-9.eE]+)", text, re.M)
        if not m:
            raise ValueError("Clé absente de l'étiquette : " + key)
        return float(m.group(1))

    proj = re.search(r'MAP_PROJECTION_TYPE\s*=\s*"?([A-Z_ ]+)"?', text).group(1).strip()
    if proj != "EQUIRECTANGULAR":
        raise ValueError("Projection non gérée : " + proj)
    return {
        "projection": proj,
        "radius_m": num("A_AXIS_RADIUS") * 1000.0,
        "center_lat_deg": num("CENTER_LATITUDE"),
        "center_lon_deg": num("CENTER_LONGITUDE"),
        "scale_m": num("MAP_SCALE"),
        "line_offset": num("LINE_PROJECTION_OFFSET"),
        "sample_offset": num("SAMPLE_PROJECTION_OFFSET"),
        "min_lat_deg": num("MINIMUM_LATITUDE"),
        "max_lat_deg": num("MAXIMUM_LATITUDE"),
        "west_lon_deg": num("WESTERNMOST_LONGITUDE"),
        "east_lon_deg": num("EASTERNMOST_LONGITUDE"),
    }


def read_tiff(path):
    f = open(path, "rb")
    if f.read(4) != b"II*\x00":
        raise ValueError("TIFF petit-boutiste classique attendu")
    f.seek(struct.unpack("<I", f.read(4))[0])
    count = struct.unpack("<H", f.read(2))[0]
    tags = {}
    for _ in range(count):
        tag, typ, n, val = struct.unpack("<HHII", f.read(12))
        tags[tag] = (typ, n, val)
    width, height = tags[256][2], tags[257][2]
    if tags[258][2] != 32 or tags[259][2] != 1 or tags[339][2] != 3:
        raise ValueError("float32 non compressé attendu")
    nodata = None
    if 42113 in tags:
        _, n, off = tags[42113]
        f.seek(off)
        nodata = float(f.read(n).split(b"\x00")[0].decode())

    def array(tag):
        typ, n, off = tags[tag]
        f.seek(off)
        return struct.unpack("<%dI" % n, f.read(4 * n))

    offsets, counts = array(273), array(279)
    rows = []
    for o, c in zip(offsets, counts):
        f.seek(o)
        rows.append(f.read(c))
    data = b"".join(rows)
    if len(data) != width * height * 4:
        raise ValueError("Taille inattendue")
    return width, height, nodata, data


def main():
    tif, out = sys.argv[1], sys.argv[2]
    meta = read_label(tif.rsplit(".", 1)[0] + ".LBL")
    width, height, nodata, data = read_tiff(tif)
    open(out + ".f32", "wb").write(data)

    # Statistiques et hauteur au site d'Apollo 11 (échantillon le plus proche).
    vals = struct.unpack("<%df" % (width * height), data)
    valid = [v for v in vals[:: max(1, len(vals) // 200000)] if v > -1e30]
    deg = math.pi / 180.0
    x = meta["radius_m"] * (23.47314 - meta["center_lon_deg"]) * deg * math.cos(meta["center_lat_deg"] * deg)
    y = meta["radius_m"] * 0.67416 * deg
    s = int(round(x / meta["scale_m"] + meta["sample_offset"]))
    l = int(round(meta["line_offset"] - y / meta["scale_m"]))
    meta.update({
        "width": width, "height": height, "nodata": nodata, "file": out.replace("\\", "/").split("/")[-1] + ".f32",
        "min_m": min(valid), "max_m": max(valid),
        "apollo11_sample_line": [s, l],
        "apollo11_height_m": vals[l * width + s] if 0 <= s < width and 0 <= l < height else None,
        "height_reference": "mètres au-dessus de la sphère de rayon radius_m",
    })
    json.dump(meta, open(out + ".json", "w", encoding="utf-8"), indent=2, ensure_ascii=False)
    print(json.dumps(meta, indent=2, ensure_ascii=False))


main()
