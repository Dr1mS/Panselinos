"""Génère Private/Heritage/PanHeritageData.inl depuis PanselinosPOC/Data/Heritage/apollo11.json (lot E0-8).

Usage (Python 3.8+, bibliothèque standard seulement) :
  python -I tools/heritage/make_heritage_data.py           # vérifie puis écrit le .inl
  python -I tools/heritage/make_heritage_data.py --check   # échoue si le .inl n'est pas à jour

Vérifications (le script échoue au premier problème, avec un message en français) :
- clés en minuscules [a-z0-9_], uniques, sans collision de KeyToId (FNV-1a 32 bits, règle 5 des contrats) ;
- chaque objet cite au moins une source connue ; « estimated » vrai dès que uncertainty_m > 3 m ;
- chaque position est d'une seule forme (lat_lon, offset, patins_lm) ; un offset désigne un objet
  défini avant lui ; le centre du site est un objet du site ;
- l'aire traitée déclarée est bien pi × r² de la zone circulaire, en cm², arrondie ;
- chaque clé de nom et de codex a son texte dans textes_fr.json.

Le .inl ne contient que des données ; la géométrie (offsets vers positions lune-fixes) est faite
en C++ avec les fonctions strictes des contrats, pour être identique sur chaque PC.
"""

import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
DATA = os.path.join(ROOT, "PanselinosPOC", "Data", "Heritage", "apollo11.json")
TEXTS = os.path.join(ROOT, "PanselinosPOC", "Data", "Heritage", "textes_fr.json")
OUT = os.path.join(ROOT, "PanselinosPOC", "Source", "PanselinosPOC", "Private", "Heritage", "PanHeritageData.inl")

# Repère photogrammétrique de l'ALSJ (patins du LM) : origine au patin nord, X vers l'ouest,
# Y vers le sud. Le centre du LM est à 4,7 m au sud du patin nord (diagonale de 9,4 m entre patins).
FOOTPAD_TO_CENTER_M = 4.7
ESTIMATED_ABOVE_M = 3.0
KEY_RE = re.compile(r"^[a-z0-9_]+$")
SHAPES = {"box": "Box", "cylinder": "Cylinder", "sphere": "Sphere"}


class DataError(Exception):
    pass


def key_to_id(key):
    """KeyToId des contrats : FNV-1a 32 bits, 0 remplacé par 1."""
    h = 0x811C9DC5
    for byte in key.encode("utf-8"):
        h ^= byte
        h = (h * 0x01000193) & 0xFFFFFFFF
    return 1 if h == 0 else h


def need(cond, msg):
    if not cond:
        raise DataError(msg)


def cstr(s):
    if s is None:
        return "nullptr"
    out = s.replace("\\", "\\\\").replace('"', '\\"')
    return '"' + out + '"'


def num(x):
    # repr() d'un float Python : aller-retour exact en double ; le C++ relit la même valeur.
    v = float(x)
    need(math.isfinite(v), "nombre non fini : %r" % (x,))
    r = repr(v)
    if "e" not in r and "." not in r and "inf" not in r:
        r += ".0"
    return r


def load(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def check_key(key, where, seen_ids):
    need(isinstance(key, str) and KEY_RE.match(key), "%s : clé invalide %r" % (where, key))
    kid = key_to_id(key)
    other = seen_ids.get(kid)
    need(other is None, "%s : KeyToId(%r) = KeyToId(%r)" % (where, key, other))
    seen_ids[kid] = key
    return kid


def build(data, texts):
    need(data.get("format_version") == 1, "format_version attendu : 1")
    need(data.get("contracts_version") == 2, "contracts_version attendu : 2 (contrats E0-0 v2)")
    text_keys = set(texts.get("textes", {}).keys())

    sources = data["sources"]
    source_ids = []
    for s in sources:
        need(isinstance(s.get("id"), str) and KEY_RE.match(s["id"]), "source sans id valide : %r" % (s,))
        need(s["id"] not in source_ids, "source en double : %s" % s["id"])
        need(s.get("citation") and s.get("url") and s.get("consulted"), "source %s incomplète" % s["id"])
        source_ids.append(s["id"])

    seen_ids = {}
    sites = data["sites"]
    site_keys = []
    zones = []
    for site in sites:
        check_key(site["key"], "site", seen_ids)
        site_keys.append(site["key"])
        for k in ("name_key", "codex_key"):
            need(site[k] in text_keys, "site %s : texte manquant pour %s" % (site["key"], site[k]))
        need(site["quiet_radius_m"] > 0 and site["scan_range_m"] > 0, "site %s : rayons positifs" % site["key"])
        need(len(site["zones"]) >= 1, "site %s : au moins une zone" % site["key"])
        for z in site["zones"]:
            check_key(z["key"], "zone", seen_ids)
            need(z["shape"] == "circle", "zone %s : seule la forme « circle » est gérée en v1" % z["key"])
            need(z["radius_m"] > 0, "zone %s : rayon positif" % z["key"])
            for sid in z["sources"]:
                need(sid in source_ids, "zone %s : source inconnue %s" % (z["key"], sid))
            zones.append((site["key"], z))
        circle_areas = [math.pi * z["radius_m"] ** 2 * 1e4 for z in site["zones"] if z["shape"] == "circle"]
        need(len(circle_areas) == 1, "site %s : une seule zone circulaire attendue pour l'aire traitée" % site["key"])
        expected = int(round(circle_areas[0]))
        need(site["treated_area_cm2"] == expected,
             "site %s : treated_area_cm2 = %d, attendu %d" % (site["key"], site["treated_area_cm2"], expected))

    objects = data["objects"]
    defined = []
    for o in objects:
        key = o["key"]
        check_key(key, "objet", seen_ids)
        need(o["site"] in site_keys, "objet %s : site inconnu %s" % (key, o["site"]))
        need(len(o["sources"]) >= 1, "objet %s : aucune source" % key)
        for sid in o["sources"]:
            need(sid in source_ids, "objet %s : source inconnue %s" % (key, sid))
        unc = float(o["uncertainty_m"])
        need(unc > 0, "objet %s : incertitude positive" % key)
        if unc > ESTIMATED_ABOVE_M:
            need(o["estimated"] is True, "objet %s : incertitude %.1f m > %.0f m, « estimated » doit être vrai" % (key, unc, ESTIMATED_ABOVE_M))
        need(o["footprint_radius_m"] > 0, "objet %s : rayon d'emprise positif" % key)
        for k in ("patrimoine.%s.nom" % key, "codex.%s" % key):
            need(k in text_keys, "objet %s : texte manquant pour %s" % (key, k))
        pos = o["position"]
        need(len(pos) == 1, "objet %s : une seule forme de position" % key)
        form = next(iter(pos))
        need(form in ("lat_lon", "offset", "patins_lm"), "objet %s : forme de position inconnue %s" % (key, form))
        if form == "offset":
            need(pos["offset"]["from"] in defined, "objet %s : « from » doit désigner un objet défini avant" % key)
        if form == "patins_lm":
            lm = [x for x in objects if x["key"] == "etage_descente"]
            need(lm and lm[0]["key"] in defined, "objet %s : patins_lm demande etage_descente défini avant" % key)
        for p in o["placeholder"]:
            need(p["shape"] in SHAPES, "objet %s : forme de remplacement inconnue %s" % (key, p["shape"]))
            need(len(p["size_m"]) == 3 and len(p["offset_m"]) == 3, "objet %s : size_m et offset_m à 3 valeurs" % key)
        defined.append(key)

    for site in sites:
        center = [x for x in objects if x["key"] == site["center_object"]]
        need(center and center[0]["site"] == site["key"], "site %s : center_object doit être un objet du site" % site["key"])

    return sources, sites, zones, objects


def position_fields(o):
    pos = o["position"]
    if "lat_lon" in pos:
        p = pos["lat_lon"]
        return "PositionForm::LatLon", p["lat_deg"], p["lon_deg"], p["height_m"], None, 0.0, 0.0
    if "offset" in pos:
        p = pos["offset"]
        return "PositionForm::Offset", 0.0, 0.0, 0.0, p["from"], p["east_m"], p["north_m"]
    p = pos["patins_lm"]
    # X vers l'ouest, Y vers le sud depuis le patin nord ; centre du LM en (0, 4,7).
    east = -float(p["x_west_m"])
    north = -(float(p["y_south_m"]) - FOOTPAD_TO_CENTER_M)
    return "PositionForm::Offset", 0.0, 0.0, 0.0, "etage_descente", east, north


def render(sources, sites, zones, objects):
    L = []
    w = L.append
    w("// Pansélinos - lot E0-8 : données patrimoniales de la Base Tranquillité.")
    w("// FICHIER GÉNÉRÉ par tools/heritage/make_heritage_data.py depuis")
    w("// PanselinosPOC/Data/Heritage/apollo11.json : ne pas modifier à la main.")
    w("// Inclus seulement par Private/Heritage/PanHeritageCatalog.cpp.")
    w("")
    w("namespace Pan::Heritage::Data")
    w("{")
    w("\tinline constexpr SourceRecord kSources[] = {")
    for s in sources:
        w("\t\t{ %s, %s, %s }," % (cstr(s["id"]), cstr(s["citation"]), cstr(s["url"])))
    w("\t};")
    w("")
    w("\tinline constexpr SiteRecord kSites[] = {")
    for s in sites:
        w("\t\t{ %s, %s, %s, %s, %s, %s, %dLL }," % (
            cstr(s["key"]), cstr(s["name_key"]), cstr(s["codex_key"]), cstr(s["center_object"]),
            num(s["quiet_radius_m"]), num(s["scan_range_m"]), s["treated_area_cm2"]))
    w("\t};")
    w("")
    w("\tinline constexpr ZoneRecord kZones[] = {")
    for site_key, z in zones:
        w("\t\t{ %s, %s, %s, %s }," % (cstr(z["key"]), cstr(site_key), cstr(",".join(z["sources"])), num(z["radius_m"])))
    w("\t};")
    w("")
    w("\tinline constexpr PrimitiveRecord kPrimitives[] = {")
    prim_ranges = []
    index = 0
    for o in objects:
        start = index
        for p in o["placeholder"]:
            w("\t\t{ PlaceholderShape::%s, { %s, %s, %s }, { %s, %s, %s }, %s, %s }, // %s" % (
                SHAPES[p["shape"]], num(p["size_m"][0]), num(p["size_m"][1]), num(p["size_m"][2]),
                num(p["offset_m"][0]), num(p["offset_m"][1]), num(p["offset_m"][2]),
                num(p.get("yaw_deg", 0.0)), "true" if p.get("lying") else "false", o["key"]))
            index += 1
        prim_ranges.append((start, index - start))
    if index == 0:
        w("\t\t{},")
    w("\t};")
    w("")
    w("\tinline constexpr ObjectRecord kObjects[] = {")
    for o, (first, count) in zip(objects, prim_ranges):
        form, lat, lon, h, frm, east, north = position_fields(o)
        w("\t\t{ %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %d, %d }," % (
            cstr(o["key"]), cstr(o["site"]), form, num(lat), num(lon), num(h), cstr(frm), num(east), num(north),
            num(o["uncertainty_m"]), "true" if o["estimated"] else "false", num(o["footprint_radius_m"]),
            "true" if o["scannable"] else "false", cstr(o.get("model")), cstr(",".join(o["sources"])), first, count))
    w("\t};")
    w("}")
    w("")
    return "\n".join(L)


def main(argv):
    check = "--check" in argv
    try:
        sources, sites, zones, objects = build(load(DATA), load(TEXTS))
    except (DataError, KeyError, TypeError, ValueError) as e:
        print("ÉCHEC données patrimoniales : %s" % e)
        return 1
    text = render(sources, sites, zones, objects)
    if check:
        try:
            with open(OUT, "r", encoding="utf-8") as f:
                current = f.read()
        except OSError:
            current = None
        if current != text:
            print("ÉCHEC : %s n'est pas à jour ; lancer python -I tools/heritage/make_heritage_data.py" % os.path.relpath(OUT, ROOT))
            return 1
        print("OK : données patrimoniales valides, .inl à jour (%d objets, %d sources)" % (len(objects), len(sources)))
        return 0
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("écrit %s (%d objets, %d sources)" % (os.path.relpath(OUT, ROOT), len(objects), len(sources)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
