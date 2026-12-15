"""Maquettes de la carte et du globe (lot E0-19), depuis les sorties de carte_scenario.

    carte_scenario <dossier> [<mnt NAC sans extension>]
    python3 -I tools/map/maquette.py <dossier> <dossier de sortie>

Met en forme ce que le cœur produit (relief, propreté, repères, chiffres) comme la
colle Unreal devrait l'afficher : zones propres en blanc sur le relief gris,
panneau de chiffres dans le style de la visière (tools/ui/maquette.py), repères
ambre pour le QG et les dépôts. Style de Pansélinos : rien n'est repris de
l'interface de Moon Sweepers (pas d'hologramme orange, pas de bandes de chantier).
Les couleurs et la disposition sont des Propositions.
"""

import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont


def rgba(r, g, b, a=1.0):
    return (round(r * 255), round(g * 255), round(b * 255), round(a * 255))


# Couleurs de la visière (tools/ui/maquette.py), ambre du pylône (E0-3).
TEXT = rgba(0.93, 0.93, 0.90)
DIM = rgba(0.66, 0.68, 0.70)
ACCENT = rgba(0.47, 0.76, 1.0)
AMBER = rgba(1.0, 0.70, 0.26)
HERITAGE = rgba(0.93, 0.82, 0.60)
PANEL = rgba(0.01, 0.012, 0.018, 0.72)
CLEAN = (246, 246, 242)
TEAM = {0: TEXT, 1: rgba(0.45, 0.85, 0.95), 2: rgba(0.60, 0.92, 0.55), 3: rgba(0.95, 0.55, 0.80)}

FONT_DIRS = ["/usr/share/fonts/truetype/dejavu", "C:/Windows/Fonts"]


def font(size, bold=False):
    names = ["DejaVuSans-Bold.ttf", "arialbd.ttf"] if bold else ["DejaVuSans.ttf", "arial.ttf"]
    for d in FONT_DIRS:
        for n in names:
            p = os.path.join(d, n)
            if os.path.exists(p):
                return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def load_pgm(path):
    return Image.open(path).convert("L")


def compose_map(relief, clean, glow):
    """Relief gris légèrement froid, zones propres en blanc par-dessus."""
    w, h = relief.size
    base = Image.merge("RGB", (relief, relief, relief.point(lambda v: min(255, v + 6) if v else 0)))
    white = Image.new("RGB", (w, h), CLEAN)
    alpha = clean.point(lambda v: min(255, round(v * 0.95)))
    out = Image.composite(white, base, alpha)
    if glow:
        # Lune entière : le site ne fait que quelques pixels, un halo le rend trouvable (Proposition).
        halo = clean.point(lambda v: 255 if v else 0).filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(5))
        halo = halo.point(lambda v: min(150, v * 2))
        out = Image.composite(white, out, halo)
        out = Image.composite(white, out, alpha.filter(ImageFilter.MaxFilter(3)))
    mask = relief.point(lambda v: 255 if v else 0)
    bg = Image.new("RGB", (w, h), (8, 9, 12))
    return Image.composite(out, bg, mask)


def arrow(d, x, y, angle, size, fill, outline=(0, 0, 0, 220)):
    pts = [(0, -size), (size * 0.62, size * 0.72), (0, size * 0.36), (-size * 0.62, size * 0.72)]
    c, s = math.cos(angle), math.sin(angle)
    poly = [(x + px * c - py * s, y + px * s + py * c) for px, py in pts]
    d.polygon(poly, fill=fill, outline=outline)
    d.line(poly + [poly[0]], fill=outline, width=2)


def edge_pointer(d, x, y, angle, fill):
    size = 11
    pts = [(0, -size), (size * 0.8, size * 0.6), (-size * 0.8, size * 0.6)]
    c, s = math.cos(angle), math.sin(angle)
    poly = [(x + px * c - py * s, y + px * s + py * c) for px, py in pts]
    d.polygon(poly, fill=fill, outline=(0, 0, 0, 220))


def label(d, x, y, text, fill, f, anchor="lm"):
    d.text((x + 1, y + 1), text, font=f, fill=(0, 0, 0, 230), anchor=anchor)
    d.text((x, y), text, font=f, fill=fill, anchor=anchor)


def draw_markers(img, frame, ox, oy, scale):
    d = ImageDraw.Draw(img, "RGBA")
    f = font(round(15 * scale))
    fb = font(round(15 * scale), True)
    for m in reversed(frame["markers"]):
        x, y = ox + m["x"] * scale, oy + m["y"] * scale
        k = m["kind"]
        name = m["label"]
        if m["group"] > 1:
            name = (name + " " if name else "") + "+" + str(m["group"] - 1)
        if m["edge"]:
            col = AMBER if k in ("hq", "depot") else TEAM.get(m["color"], TEXT) if k == "teammate" else TEXT
            edge_pointer(d, x, y, m["angle"], col)
            dist = m["distance_m"]
            txt = (m["label"] or "") + ("  " if m["label"] else "") + (f"{dist / 1000:.1f} km".replace(".", ",") if dist >= 1000 else f"{dist:.0f} m")
            ax = x - math.sin(m["angle"]) * 22 * scale
            ay = y + math.cos(m["angle"]) * 22 * scale
            label(d, ax, ay, txt, col, f, "mm")
            continue
        r = 7 * scale
        if k == "self":
            arrow(d, x, y, m["angle"], 13 * scale, TEXT)
            if m["group"] > 1:
                label(d, x + 16 * scale, y, "Vous +" + str(m["group"] - 1), TEXT, fb)
        elif k == "teammate":
            arrow(d, x, y, m["angle"], 10 * scale, TEAM.get(m["color"], TEXT))
            label(d, x + 12 * scale, y - 10 * scale, name, TEAM.get(m["color"], TEXT), f)
        elif k == "hq":
            d.rectangle([x - r, y - r, x + r, y + r], fill=AMBER, outline=(0, 0, 0, 230), width=2)
            label(d, x + r + 5, y, name, AMBER, fb)
        elif k == "depot":
            d.polygon([(x, y - r * 1.3), (x + r, y + r), (x - r, y + r)], fill=AMBER, outline=(0, 0, 0, 230))
            label(d, x + r + 5, y, name, AMBER, f)
        elif k == "heritage":
            d.ellipse([x - r, y - r, x + r, y + r], outline=HERITAGE, width=max(2, round(2.5 * scale)))
            d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=HERITAGE)
            label(d, x + r + 5, y, name, HERITAGE, f)
        elif k == "rocket":
            d.polygon([(x, y - r * 1.5), (x + r * 0.6, y + r), (x - r * 0.6, y + r)], fill=TEXT, outline=(0, 0, 0, 230))
            pct = f" {m['progress'] // 10} %" if m["progress"] >= 0 else ""
            label(d, x + r + 5, y, name + " en vol" + pct, TEXT, f)
        elif k == "capsule":
            d.polygon([(x - r * 0.7, y - r), (x + r * 0.7, y - r), (x, y + r * 0.8)], fill=ACCENT, outline=(0, 0, 0, 230))
            label(d, x + r + 5, y, name, ACCENT, f)


def draw_graticule(img, frame, ox, oy, scale):
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for line in frame["graticule"]:
        pts = [(ox + line[i] * scale, oy + line[i + 1] * scale) for i in range(0, len(line), 2)]
        d.line(pts, fill=(255, 255, 255, 40), width=1)
    img.alpha_composite(layer)


def panel(img, frame, x, y, w, title_size=30):
    d = ImageDraw.Draw(img, "RGBA")
    ft = font(title_size, True)
    fl = font(17)
    fv = font(26, True)
    rows = len(frame["lines"])
    h = 70 + rows * 66 + 10
    d.rounded_rectangle([x, y, x + w, y + h], radius=10, fill=PANEL)
    d.text((x + 22, y + 18), frame["title"], font=ft, fill=TEXT)
    cy = y + 70
    for lab, val in frame["lines"]:
        d.text((x + 22, cy), lab, font=fl, fill=DIM)
        d.text((x + 22, cy + 22), val, font=fv, fill=TEXT)
        cy += 66
    return y + h


def legend(img, x, y, w):
    d = ImageDraw.Draw(img, "RGBA")
    f = font(16)
    items = [("Sol nettoyé", "clean"), ("QG et dépôts", "amber"), ("Coéquipiers", "team"), ("Patrimoine", "heritage"),
             ("Fusée en vol, capsule", "rocket")]
    h = 22 + len(items) * 30
    d.rounded_rectangle([x, y, x + w, y + h], radius=10, fill=PANEL)
    cy = y + 16
    for text, kind in items:
        cx = x + 30
        if kind == "clean":
            d.rectangle([cx - 8, cy + 2, cx + 8, cy + 16], fill=CLEAN)
        elif kind == "amber":
            d.rectangle([cx - 7, cy + 3, cx + 7, cy + 15], fill=AMBER)
        elif kind == "team":
            for i, c in enumerate((TEAM[1], TEAM[2], TEAM[3])):
                arrow(d, cx - 10 + i * 10, cy + 9, 0.0, 7, c)
        elif kind == "heritage":
            d.ellipse([cx - 7, cy + 2, cx + 7, cy + 16], outline=HERITAGE, width=2)
        else:
            d.polygon([(cx - 5, cy + 16), (cx, cy + 1), (cx + 5, cy + 16)], fill=TEXT)
            d.polygon([(cx + 8, cy + 3), (cx + 18, cy + 3), (cx + 13, cy + 14)], fill=ACCENT)
        d.text((x + 58, cy), text, font=f, fill=TEXT)
        cy += 30
    return y + h


def scale_bar(img, frame, x, y, scale):
    d = ImageDraw.Draw(img, "RGBA")
    px = frame["scale"]["px"] * scale
    d.line([(x, y), (x + px, y)], fill=TEXT, width=3)
    d.line([(x, y - 6), (x, y + 6)], fill=TEXT, width=2)
    d.line([(x + px, y - 6), (x + px, y + 6)], fill=TEXT, width=2)
    label(d, x + px / 2, y - 16, frame["scale"]["label"], TEXT, font(15), "mm")


def zoom_gauge(img, frame, x, y, h):
    d = ImageDraw.Draw(img, "RGBA")
    n = frame["zoom_steps"]
    for i in range(n):
        yy = y + h * i / (n - 1)
        on = i == frame["zoom_step"]
        d.line([(x - (9 if on else 5), yy), (x + (9 if on else 5), yy)], fill=TEXT if on else DIM, width=3 if on else 1)
    label(d, x, y - 16, "3 km", DIM, font(13), "mm")
    label(d, x, y + h + 16, "Lune", DIM, font(13), "mm")


def render(src, name, out_path, glow=False, globe=False):
    frame = json.load(open(os.path.join(src, name + ".json"), encoding="utf-8"))
    relief = load_pgm(os.path.join(src, name + "_relief.pgm"))
    clean = load_pgm(os.path.join(src, name + "_propre.pgm"))
    W, H = 1600, 900
    # Vue de jeu floutée derrière la carte : la marche continue (photo du sol si présente).
    img = Image.new("RGBA", (W, H), (18, 19, 22, 255))
    shot = os.path.join(src, "fond_jeu.png")
    if os.path.exists(shot):
        bg = Image.open(shot).convert("RGBA").resize((W, H)).filter(ImageFilter.GaussianBlur(6))
        img.alpha_composite(bg)
        img.alpha_composite(Image.new("RGBA", (W, H), (0, 0, 0, 120)))
    size = 760
    ox, oy = 90, (H - size) // 2
    scale = size / frame["width_px"]
    m = compose_map(relief, clean, glow).resize((size, size), Image.LANCZOS).convert("RGBA")
    if not frame["whole_moon"]:
        # Carte de poche : disque net, bord fondu (la carte n'est pas un écran plein).
        mask = Image.new("L", (size, size), 0)
        ImageDraw.Draw(mask).ellipse([4, 4, size - 4, size - 4], fill=255)
        mask = mask.filter(ImageFilter.GaussianBlur(3))
        img.paste(m, (ox, oy), mask)
        ImageDraw.Draw(img, "RGBA").ellipse([ox + 2, oy + 2, ox + size - 2, oy + size - 2], outline=(255, 255, 255, 70), width=2)
    else:
        img.paste(m, (ox, oy))
    draw_graticule(img, frame, ox, oy, scale)
    draw_markers(img, frame, ox, oy, scale)
    d = ImageDraw.Draw(img, "RGBA")
    # Nord en haut.
    label(d, ox + size / 2, oy - 18, "N", TEXT, font(18, True), "mm")
    if not globe:
        zoom_gauge(img, frame, ox + size + 40, oy + 160, size - 320)
    if frame["width_m"] > 3500:
        label(d, ox + size / 2, oy + size + 22, "Relief global LOLA à brancher sur le PC (maquette : disque gris)", DIM, font(14), "mm")
    px = ox + size + 90
    bottom = panel(img, frame, px, oy, W - px - 60)
    bottom = legend(img, px, bottom + 20, W - px - 60)
    scale_bar(img, frame, px + 30, bottom + 50, scale)
    label(d, W / 2, H - 28, frame["hint"], DIM, font(17), "mm")
    img.convert("RGB").save(out_path, optimize=True)


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    render(src, "carte_3km", os.path.join(out, "carte_3km.png"))
    render(src, "carte_25km", os.path.join(out, "carte_25km.png"), glow=True)
    render(src, "carte_200km", os.path.join(out, "carte_200km.png"), glow=True)
    render(src, "carte_lune", os.path.join(out, "carte_lune.png"), glow=True)
    render(src, "globe_qg", os.path.join(out, "globe_qg.png"), glow=True, globe=True)
    eq = load_pgm(os.path.join(src, "globe_equirect_propre.pgm"))
    eq.point(lambda v: 255 if v else 0).filter(ImageFilter.MaxFilter(5)).save(os.path.join(out, "globe_texture_equirect.png"))
    print("maquettes écrites dans", out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
