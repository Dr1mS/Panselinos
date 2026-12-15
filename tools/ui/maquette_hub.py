#!/usr/bin/env python3
"""Maquettes de la visière du hub (lot E0-20).

Rend les trames écrites par `test_visor_hub --trames f.json` en PNG :

  - visière en jeu (une image par trame : « consulter », « capsule »,
    « decollage »), avec la même disposition que SPanVisor.cpp et la boussole
    dessinée comme APanVisorHUD::DrawCompass ;
  - écran du mur d'équipement et écran de l'Indice, tels qu'un écran du QG
    les afficherait (contenu seulement : le support 3D vient d'E0-21).

Ce n'est pas le rendu du jeu : police Inter (proche de Roboto, celle de Slate),
fonds tirés des maquettes three.js du hub (/mnt/project-files/hub/maquette_src,
interface HTML masquée).

    python3 tools/ui/maquette_hub.py trames.json --fond-decollage launch.png \\
        --fond ext.png --sortie dossier/ [--hauteur 1440]
"""
import argparse
import json
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from maquette import (ACCENT, BIG, BODY, DIM, GOOD, HERITAGE, PANEL, SMALL, STRONG, TEXT, TITLE, WARNING,  # noqa: E402
                      Canvas, rgba)

AMBER = rgba(1.0, 0.74, 0.33)
TONES = {"normal": TEXT, "dim": DIM, "bon": GOOD, "alerte": WARNING, "patrimoine": HERITAGE, "accent": ACCENT, "ambre": AMBER}
TEAMMATES = [rgba(0.98, 0.45, 0.45), rgba(0.55, 0.92, 0.62), rgba(0.80, 0.60, 1.0), rgba(0.40, 0.90, 0.92),
             rgba(1.0, 0.60, 0.85), rgba(0.85, 0.95, 0.45), rgba(0.62, 0.75, 1.0), rgba(0.95, 0.95, 0.95)]
KIND_TEAMMATE = 4
COMPASS_BAND = 76      # kCompassBandHeight (SPanVisor.cpp)
COMPASS_WIDTH = 0.44   # CompassWidthRatio (PanVisorHUD.h)


def tone(name):
    return TONES.get(name, TEXT)


# ---------------------------------------------------------------------------
# Visière
# ---------------------------------------------------------------------------

def draw_compass(c, b):
    if not b.get("visible"):
        return
    W, _H = c.img.size
    s = c.scale
    width = W * COMPASS_WIDTH
    left = (W - width) / 2
    top = 24 * s
    line_y = top + 22 * s
    xof = lambda x: left + (x + 1) * 0.5 * width  # noqa: E731

    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rectangle([left, top, left + width, top + 30 * s], fill=rgba(0.01, 0.012, 0.018, 0.45))
    c.img = Image.alpha_composite(c.img, layer)
    d = ImageDraw.Draw(c.img)
    d.line([left, line_y, left + width, line_y], fill=DIM, width=1)
    fm = c.font(BODY, True)
    for t in b["graduations"]:
        x = xof(t["x"])
        h = (9 if t["cardinal"] else 5) * s
        d.line([x, line_y - h, x, line_y], fill=DIM, width=max(1, round(s)))
        if t["texte"]:
            tw = fm.getlength(t["texte"])
            d.text((x - tw / 2, top + 1), t["texte"], font=fm, fill=TEXT)
    d.line([xof(0), line_y - 12 * s, xof(0), line_y + 4 * s], fill=TEXT, width=max(2, round(2 * s)))

    fs = c.font(SMALL, False)
    for m in b["reperes"]:
        x = xof(m["x"])
        r = (8 if m["gros"] else 5) * s * (1.25 if m["clignote"] else 1.0)
        col = TEAMMATES[max(0, min(7, m["couleur"]))] if m["type"] == KIND_TEAMMATE else tone(m["ton"])
        y = line_y + 2 * s + r
        if m["bord"]:
            k = -1 if m["x"] < 0 else 1
            d.line([x - k * r, y - r, x, y, x - k * r, y + r], fill=col, width=max(2, round(2 * s)))
        elif m["type"] == KIND_TEAMMATE:
            d.ellipse([x - r * 0.8, y - r * 0.8, x + r * 0.8, y + r * 0.8], fill=col)
        else:
            d.polygon([(x, y - r), (x + r, y), (x, y + r), (x - r, y)], fill=col)
        if m["etiquette"] and m["texte"]:
            tw = fs.getlength(m["texte"])
            th = fs.size * 1.25
            ly = y + r + 2 * s + m["ligne"] * (th + 2 * s)
            lx = min(max(x - tw / 2, left), left + width - tw)
            d.text((lx + 1, ly + 1), m["texte"], font=fs, fill=(0, 0, 0, 200))
            d.text((lx, ly), m["texte"], font=fs, fill=col)


def render_visor(frame, base, scale):
    c = Canvas(base, scale)
    o, e, t, p, lv = frame["objectif"], frame["equipe"], frame["outil"], frame["portefeuille"], frame["livraison"]

    if o["visible"]:
        items = [("OBJECTIF", SMALL, True, ACCENT, None, "g"), (o["titre"], TITLE, True, TEXT, 390, "g")]
        if o["barre"]:
            items.append(("barre", 390, 6, o["permil"] / 1000.0, ACCENT))
        items += [(o["progression"], BODY, False, TEXT, None, "g"), (o["repere"], BODY, False, tone(o["ton_repere"]), 390, "g")]
        c.panel(("g", "h"), (28, 24), items, fixed_w=420)
    c.panel(("d", "h"), (28, 24), [
        (e["titre"], SMALL, True, ACCENT, None, "droite"),
        (e["debit"], BIG, True, TEXT, None, "droite"),
        (e["vous"], BODY, False, DIM, None, "droite"),
        (e["total"], BODY, False, TEXT, None, "droite"),
        (e["lune"], SMALL, False, DIM, None, "droite"),
    ], min_w=300)
    if t["nom"]:
        tn = tone(t["ton"])
        c.panel(("g", "b"), (28, 24), [(t["nom"], TITLE, True, TEXT, None, "g"),
                                       (t["titre"] + "  " + t["reserve"], BODY, True, tn, None, "g"),
                                       ("barre", 330, 10, t["permil"] / 1000.0, tn),
                                       (t["aide"], BODY, False, tn, 330, "g")], fixed_w=360)

    # Bas droite : Crédits, puis la livraison au-dessus (SVerticalBox de SPanVisor::Construct).
    wallet = None
    if p["credits"]:
        wallet = c.panel(("d", "b"), (28, 24), [
            (p["credits"], BIG, True, ACCENT, None, "droite"),
            (p["autres"], BODY, False, DIM, None, "droite"),
            (p["achat"], BODY, False, tone(p["ton_achat"]), 440, "droite"),
        ], min_w=300)
    if lv["visible"]:
        items = [(lv["titre"], SMALL, True, AMBER, None, "droite"), (lv["fusee"], BODY, True, TEXT, 440, "droite"),
                 (lv["arrivee"], BODY, False, DIM, None, "droite"), (lv["autres"], SMALL, False, DIM, None, "droite"),
                 (lv["pas_de_tir"], BODY, False, AMBER, None, "droite")]
        if lv["jauge"]:
            items.append(("barre", 300, 8, lv["permil"] / 1000.0, AMBER))
        items.append((lv["silo"], BODY, False, WARNING, 440, "droite"))
        bottom = 24 + (wallet[3] / scale + 8 if wallet else 0)
        c.panel(("d", "b"), (28, bottom), items, min_w=300)

    if not frame["matrice"]["ouverte"]:  # comme APanVisorHUD::DrawCompass : cachée sous la Matrice
        draw_compass(c, frame["boussole"])

    # Bas centre : sous-titre puis une seule aide de touche.
    st = frame["sous_titre"]
    bottom = 32
    if frame["aide"]:
        c.panel(("c", "b"), (0, bottom), [(frame["aide"], BODY, True, TEXT, None, "centre")], pad=(0, 0), fill=(0, 0, 0, 0))
        bottom += BODY * 4 / 3 * 1.25 + 10
    if st["visible"]:
        c.panel(("c", "b"), (0, bottom), [(st["qui"], SMALL, True, ACCENT, None, "g"), (st["texte"], TITLE, False, TEXT, 868, "g")],
                pad=(16, 8), fill=STRONG)

    # Droite : messages.
    W, H = c.img.size
    y = H // 2 - c.s(40)
    for m in frame["messages"][:3]:
        items = [(m["texte"], BODY, False, tone(m["ton"]), 360, "g")]
        w, h = c.measure(items)
        pw, ph = w + 2 * c.s(12), h + 2 * c.s(6)
        c.box(W - pw - c.s(28), y, pw, ph, items, (12, 6), PANEL)
        y += ph + c.s(6)

    if frame["matrice"]["ouverte"]:
        render_matrix(c, frame["matrice"])
    return c.img.convert("RGB")


def render_matrix(c, m):
    W, H = c.img.size
    rows = m["lignes"]
    pw = c.s(860)
    row_h = c.s((BODY + SMALL) * 4 / 3 * 1.25 + 10 + 3)
    ph = min(c.s(900), c.s(36) + c.s(110) + row_h * len(rows) + c.s(70))
    x, y = (W - pw) // 2, (H - ph) // 2
    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rectangle([x, y, x + pw, y + ph], fill=STRONG)
    c.img = Image.alpha_composite(c.img, layer)
    d = ImageDraw.Draw(c.img)
    ix, iw = x + c.s(22), pw - 2 * c.s(22)
    cy = y + c.s(18)
    c.draw_items(ix, cy, iw, [(m["titre"], TITLE, True, ACCENT, None, "g")])
    c.draw_items(ix, cy, iw, [(m["solde"], BODY, True, TEXT, None, "droite")])
    cy += c.s(TITLE * 4 / 3 * 1.25 + 12)
    if m["mur"]:
        cy = c.draw_items(ix, cy, iw, [(m["mur"], BODY, True, AMBER, 816, "g")]) + c.s(10)
    for r in rows:
        if cy + row_h > y + ph - c.s(70):
            break
        fill = rgba(0.30, 0.52, 0.80, 0.95) if r["choisi"] else rgba(0.20, 0.34, 0.52, 0.90) if r["conseille"] else rgba(0.08, 0.09, 0.11, 0.85)
        d.rectangle([ix, cy, ix + iw, cy + row_h - c.s(3)], fill=fill)
        cx, inner, ty = ix + c.s(10), iw - c.s(20), cy + c.s(5)
        name_col = AMBER if r["marque"] and not r["acquis"] else (DIM if r["acquis"] else TEXT)
        c.draw_items(cx, ty, inner, [(("◆ " if r["marque"] else "") + r["nom"], BODY, True, name_col, None, "g")])
        c.draw_items(cx, ty, inner, [(r["cout"], BODY, True, DIM if r["acquis"] else TEXT, None, "droite")])
        ty += round(c.font(BODY, True).size * 1.25)
        c.draw_items(cx, ty, inner, [(r["effet"], SMALL, False, DIM, None, "g")])
        c.draw_items(cx, ty, inner, [(r["etat"], SMALL, True, tone(r["ton"]), None, "droite")])
        cy += row_h
    # Pied : Marquer, Acheter (caché en consultation), fermer.
    bh = c.s(TITLE * 4 / 3 * 1.25 + 16)
    fy = y + ph - c.s(18) - bh
    close_w = round(c.font(SMALL, False).getlength(m["fermer"]))
    bx = ix + iw - close_w - c.s(12)
    if not m["consulter"]:
        f = c.font(TITLE, True)
        bw = round(f.getlength(m["acheter"])) + 2 * c.s(22)
        bx -= bw
        d.rectangle([bx, fy, bx + bw, fy + bh], fill=(225, 225, 225, 255) if m["peut_acheter"] else (90, 90, 90, 255))
        c.draw_items(bx + c.s(22), fy + c.s(8), bw, [(m["acheter"], TITLE, True, (0, 0, 0, 255), None, "g")])
    if m["marquer"]:
        f = c.font(BODY, True)
        mw = round(f.getlength(m["marquer"])) + 2 * c.s(16)
        bx -= mw + c.s(12)
        d.rectangle([bx, fy, bx + mw, fy + bh], fill=(225, 225, 225, 255))
        c.draw_items(bx + c.s(16), fy + c.s(11), mw, [(m["marquer"], BODY, True, (0, 0, 0, 255), None, "g")])
    c.draw_items(ix + iw - close_w, fy + c.s(14), close_w, [(m["fermer"], SMALL, False, DIM, None, "g")])


# ---------------------------------------------------------------------------
# Écrans du QG (contenu, 16:9)
# ---------------------------------------------------------------------------

SILHOUETTES = {  # (largeur, hauteur) relatives de la silhouette : manche + tête
    "brosse_a_dents": (0.10, 0.55), "balayette": (0.35, 0.45), "balai_brosse": (0.45, 0.85),
    "aspirateur_dorsal": (0.45, 0.60), "autolaveuse": (0.9, 0.55),
}


def draw_item_shape(d, key, x, y, w, h, filled, s):
    """Silhouette schématique d'un outil, d'une machine ou d'une fusée (Proposition, en attendant l'art d'E0-21)."""
    col = (235, 235, 230, 255) if filled else (60, 62, 66, 255)
    acc = AMBER if filled else (80, 82, 86, 255)
    cx = x + w / 2
    if key.startswith("fusee"):
        rw = w * 0.22
        d.rectangle([cx - rw / 2, y + h * 0.2, cx + rw / 2, y + h * 0.9], fill=col)
        d.polygon([(cx - rw / 2, y + h * 0.2), (cx + rw / 2, y + h * 0.2), (cx, y + h * 0.02)], fill=col)
        d.rectangle([cx - rw / 2, y + h * 0.55, cx + rw / 2, y + h * 0.6], fill=acc)
        return
    if key == "autolaveuse":
        d.rounded_rectangle([x + w * 0.1, y + h * 0.35, x + w * 0.9, y + h * 0.8], radius=8 * s, fill=col)
        d.rectangle([x + w * 0.2, y + h * 0.78, x + w * 0.8, y + h * 0.86], fill=acc)
        for k in (0.25, 0.75):
            d.ellipse([x + w * k - 14 * s, y + h * 0.8, x + w * k + 14 * s, y + h * 0.8 + 28 * s], fill=(30, 30, 32, 255) if filled else (50, 52, 56, 255))
        return
    if key == "aspirateur_dorsal":
        d.rounded_rectangle([cx - w * 0.18, y + h * 0.15, cx + w * 0.18, y + h * 0.55], radius=10 * s, fill=col)
        d.line([cx + w * 0.1, y + h * 0.5, cx + w * 0.3, y + h * 0.92], fill=col, width=round(6 * s))
        d.rectangle([cx + w * 0.22, y + h * 0.88, cx + w * 0.4, y + h * 0.94], fill=acc)
        return
    hw, hh = SILHOUETTES.get(key, (0.3, 0.6))
    d.rectangle([cx - 4 * s, y + h * (0.9 - hh), cx + 4 * s, y + h * 0.8], fill=col)
    d.rectangle([cx - w * hw / 2, y + h * 0.8, cx + w * hw / 2, y + h * 0.9], fill=acc)


def render_wall(wall, H):
    W = H * 16 // 9
    s = H / 1080
    img = Image.new("RGBA", (W, H), (18, 20, 24, 255))
    c = Canvas(img, s)
    d = ImageDraw.Draw(c.img)
    d.rectangle([0, 0, W, c.s(10)], fill=AMBER)
    c.draw_items(c.s(60), c.s(40), W, [(wall["titre"], 40, True, TEXT, None, "g")])
    c.draw_items(c.s(60), c.s(108), W, [(wall["sous_titre"], BODY + 2, False, DIM, None, "g")])
    c.draw_items(c.s(60), c.s(48), W - c.s(120), [(wall["solde"], TITLE + 4, True, ACCENT, None, "droite")])
    groups = [[it for it in wall["crochets"] if it["groupe"] == g] for g in range(3)]
    cols = [len(g) for g in groups]
    total = sum(cols) + 0.6 * (sum(1 for n in cols if n) - 1)
    slot = (W - c.s(120)) / max(1, total)
    x = c.s(60)
    top = c.s(170)
    for gi, items in enumerate(groups):
        if not items:
            continue
        gw = slot * len(items)
        c.draw_items(x, top, gw, [(wall["groupes"][gi], SMALL + 2, True, AMBER, None, "g")])
        d = ImageDraw.Draw(c.img)
        d.line([x, top + c.s(26), x + gw - c.s(20), top + c.s(26)], fill=(70, 72, 78, 255), width=max(1, round(s)))
        for k, it in enumerate(items):
            ix = x + k * slot
            iw = slot - c.s(20)
            shape_y, shape_h = top + c.s(50), c.s(380)
            if it["conseille"]:
                d.rectangle([ix - c.s(6), shape_y - c.s(6), ix + iw + c.s(6), shape_y + shape_h + c.s(6)], outline=AMBER, width=max(2, round(3 * s)))
            draw_item_shape(d, it["cle"], ix, shape_y, iw, shape_h, not it["silhouette"], s)
            ty = shape_y + shape_h + c.s(18)
            ty = c.draw_items(ix, ty, iw, [(it["nom"], TITLE, True, TEXT if not it["silhouette"] else DIM, iw / s, "centre")])
            if it["prix"]:
                ty = c.draw_items(ix, ty + c.s(4), iw, [(it["prix"], TITLE, True, AMBER, iw / s, "centre")])
            ty = c.draw_items(ix, ty + c.s(4), iw, [(("✓ " if it["etat"] and not it["silhouette"] else "") + it["etat"], BODY, False, tone(it["ton"]), iw / s, "centre")])
            for u in it["ameliorations"]:
                ty += c.s(10)
                col = AMBER if u["conseille"] else TEXT
                ty = c.draw_items(ix, ty, iw, [("+ " + u["nom"], SMALL + 1, True, col, iw / s, "centre"),
                                               (u["cout"] + " · " + u["etat"], SMALL + 1, False, tone(u["ton"]), iw / s, "centre")])
        x += gw + 0.6 * slot
    c.draw_items(c.s(60), H - c.s(70), W - c.s(120), [(wall["pied"], TITLE, True, TEXT, None, "centre")])
    return c.img.convert("RGB")


def render_index(ix, H):
    W = H * 16 // 9
    s = H / 1080
    img = Image.new("RGBA", (W, H), (10, 12, 16, 255))
    c = Canvas(img, s)
    d = ImageDraw.Draw(c.img)
    d.rectangle([0, 0, W, c.s(10)], fill=ACCENT)
    L, R = c.s(70), W - c.s(70)
    y = c.draw_items(L, c.s(44), R - L, [(ix["titre"], TITLE + 2, True, ACCENT, None, "g")])
    y = c.draw_items(L, y + c.s(6), R - L, [(ix["aire"], 66, True, TEXT, None, "g")])
    y = c.draw_items(L, y, R - L, [(ix["lune"], TITLE + 2, False, TEXT, None, "g"), (ix["reste"], BODY + 2, False, DIM, None, "g"),
                                    (ix["debit"], BODY + 2, False, DIM, None, "g")])
    # Colonne gauche : contrat, contrats, investissement, fusées.
    col_w = (R - L) * 0.56
    y += c.s(30)
    items = [(ix["contrat_titre"], SMALL + 1, True, ACCENT, None, "g"), (ix["contrat"], TITLE + 4, True, TEXT, col_w / s, "g")]
    if ix["permil"] > 0:
        items.append(("barre", col_w / s, 8, ix["permil"] / 1000.0, ACCENT))
    items += [(ix["progression"], BODY + 2, False, TEXT, None, "g")]
    y2 = c.draw_items(L, y, col_w, items)
    c.draw_items(L, y2 + c.s(18), col_w, [(ix["contrats"], BODY + 2, False, TEXT, None, "g"), (ix["investissement"], BODY + 2, False, TEXT, col_w / s, "g"),
                                         (ix["fusees"], BODY + 2, False, AMBER, None, "g"), (ix["en_vol"], BODY + 2, False, DIM, None, "g")])
    # Colonne droite : collaborateur·rice du mois, cadre photo.
    px = L + col_w + c.s(50)
    pw = R - px
    d = ImageDraw.Draw(c.img)
    d.rectangle([px, y, R, y + c.s(420)], fill=(24, 27, 33, 255), outline=AMBER, width=max(2, round(3 * s)))
    c.draw_items(px, y + c.s(20), pw, [(ix["collaborateur_titre"], SMALL + 2, True, AMBER, None, "centre")])
    cx, cy, r = px + pw / 2, y + c.s(150), c.s(70)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(220, 220, 215, 255))
    d.ellipse([cx - r * 0.55, cy - r * 0.45, cx + r * 0.55, cy + r * 0.2], fill=(40, 44, 52, 255))
    c.draw_items(px, cy + r + c.s(16), pw, [(ix["collaborateur"], 30, True, TEXT, None, "centre"), (ix["detail"], BODY + 2, False, DIM, None, "centre"),
                                           (ix["rh"], SMALL + 1, False, DIM, (pw / s) - 40, "centre")])
    c.draw_items(L, H - c.s(110), R - L, [(ix["slogan"], TITLE + 2, True, TEXT, None, "centre"), (ix["asterisque"], SMALL, False, DIM, None, "centre")])
    return c.img.convert("RGB")


def load_base(path, w, h):
    if not path:
        return Image.new("RGB", (w, h), (70, 70, 72))
    src = Image.open(path).convert("RGB")
    k = max(w / src.width, h / src.height)
    src = src.resize((round(src.width * k), round(src.height * k)), Image.LANCZOS)
    left, top = (src.width - w) // 2, (src.height - h) // 2
    return src.crop((left, top, left + w, top + h))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("trames")
    ap.add_argument("--fond", help="fond des trames de la visière (sinon gris)")
    ap.add_argument("--fond-decollage", help="fond de la trame « decollage » (vue du pas de tir)")
    ap.add_argument("--sortie", default=".")
    ap.add_argument("--hauteur", type=int, default=1440)
    a = ap.parse_args()
    with open(a.trames, encoding="utf-8") as fh:
        data = json.load(fh)
    os.makedirs(a.sortie, exist_ok=True)
    h = a.hauteur
    w = h * 16 // 9
    for fr in data["trames"]:
        base = load_base(a.fond_decollage if fr["nom"] == "decollage" and a.fond_decollage else a.fond, w, h)
        out = os.path.join(a.sortie, "visiere_hub_%s_%dp.png" % (fr["nom"], h))
        render_visor(fr, base, h / 1080.0).save(out)
        print(out)
    if data.get("mur"):
        out = os.path.join(a.sortie, "ecran_mur_equipement.png")
        render_wall(data["mur"], 1080).save(out)
        print(out)
    if data.get("indice"):
        out = os.path.join(a.sortie, "ecran_indice.png")
        render_index(data["indice"], 1080).save(out)
        print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
