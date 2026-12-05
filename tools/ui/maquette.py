#!/usr/bin/env python3
"""Maquettes de la visière (lot E0-7).

Rend les trames écrites par `visiere_scenario --trames f.json` en PNG, avec la
même disposition, les mêmes tailles et la même palette que le widget Slate
(Private/UI/SPanVisor.cpp). Ce n'est pas le rendu du jeu : la police est Inter
(proche de Roboto, celle de Slate) et le fond une capture du POC.

    python3 tools/ui/maquette.py trames.json --fond capture.png --sortie dossier/

Une image par trame et par définition (1080p et 1440p). L'échelle suit celle de
Slate par défaut : proportionnelle à la hauteur de la fenêtre (1 en 1080p).
"""
import argparse
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

# Palette de SPanVisor.h (PanVisorPalette), en 0-255.
def rgba(r, g, b, a=1.0):
    return (round(r * 255), round(g * 255), round(b * 255), round(a * 255))

TEXT = rgba(0.93, 0.93, 0.90)
DIM = rgba(0.66, 0.68, 0.70)
ACCENT = rgba(0.47, 0.76, 1.0)
GOOD = rgba(0.52, 0.90, 0.58)
WARNING = rgba(1.0, 0.70, 0.26)
HERITAGE = rgba(0.93, 0.82, 0.60)
PANEL = rgba(0.01, 0.012, 0.018, 0.58)
STRONG = rgba(0.01, 0.012, 0.018, 0.86)
TONES = {"normal": TEXT, "dim": DIM, "bon": GOOD, "alerte": WARNING, "patrimoine": HERITAGE, "accent": ACCENT}

# Tailles de police de SPanVisor.cpp (points Slate, 96 ppp : 1 pt = 4/3 px).
SMALL, BODY, TITLE, BIG = 12, 14, 18, 26

FONTS = {
    False: ["/usr/share/fonts/opentype/inter/Inter-Regular.otf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"],
    True: ["/usr/share/fonts/opentype/inter/Inter-Bold.otf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"],
}


class Canvas:
    def __init__(self, base, scale):
        self.img = base.convert("RGBA")
        self.scale = scale
        self.cache = {}

    def font(self, size, bold):
        key = (size, bold)
        if key not in self.cache:
            px = max(8, round(size * 4 / 3 * self.scale))
            for path in FONTS[bold]:
                if os.path.exists(path):
                    self.cache[key] = ImageFont.truetype(path, px)
                    break
            else:
                self.cache[key] = ImageFont.load_default()
        return self.cache[key]

    def s(self, v):
        return round(v * self.scale)

    def wrap(self, text, size, bold, width):
        if not text:
            return []
        f = self.font(size, bold)
        if width is None:
            return [text]
        lines, cur = [], ""
        for word in text.split(" "):
            cand = word if not cur else cur + " " + word
            if f.getlength(cand) <= self.s(width) or not cur:
                cur = cand
            else:
                lines.append(cur)
                cur = word
        lines.append(cur)
        return lines

    def measure(self, items):
        """items : liste de (texte, taille, gras, couleur, largeur de retour, alignement) ou ('barre', ...)."""
        w = h = 0
        for it in items:
            if it[0] == "barre":
                h += self.s(it[2]) + self.s(4)
                w = max(w, self.s(it[1]))
                continue
            text, size, bold, _color, wrap, _align = it
            f = self.font(size, bold)
            for line in self.wrap(text, size, bold, wrap):
                w = max(w, round(f.getlength(line)))
                h += round(f.size * 1.25)
        return w, h

    def draw_items(self, x, y, width, items):
        d = ImageDraw.Draw(self.img)
        for it in items:
            if it[0] == "barre":
                _, bw, bh, frac, color = it
                bw = width
                d.rectangle([x, y + self.s(2), x + bw, y + self.s(2) + self.s(bh)], fill=rgba(0.30, 0.32, 0.35, 0.9))
                d.rectangle([x, y + self.s(2), x + round(bw * max(0.0, min(1.0, frac))), y + self.s(2) + self.s(bh)], fill=color)
                y += self.s(bh) + self.s(4)
                continue
            text, size, bold, color, wrap, align = it
            f = self.font(size, bold)
            for line in self.wrap(text, size, bold, wrap):
                lw = f.getlength(line)
                lx = x + (width - lw if align == "droite" else (width - lw) / 2 if align == "centre" else 0)
                d.text((lx + self.s(1), y + self.s(1)), line, font=f, fill=(0, 0, 0, 200))
                d.text((lx, y), line, font=f, fill=color)
                y += round(f.size * 1.25)
        return y

    def panel(self, anchor, margin, items, pad=(14, 10), fill=PANEL, min_w=0, fixed_w=None):
        items = [it for it in items if it[0] == "barre" or it[0]]
        if not items:
            return None
        w, h = self.measure(items)
        if fixed_w:
            w = self.s(fixed_w) - 2 * self.s(pad[0])
        w = max(w, self.s(min_w) - 2 * self.s(pad[0]))
        W, H = self.img.size
        pw, ph = w + 2 * self.s(pad[0]), h + 2 * self.s(pad[1])
        mx, my = self.s(margin[0]), self.s(margin[1])
        hx, vy = anchor
        x = mx if hx == "g" else (W - pw - mx if hx == "d" else (W - pw) // 2)
        y = my if vy == "h" else (H - ph - my if vy == "b" else (H - ph) // 2)
        return self.box(x, y, pw, ph, items, pad, fill)

    def box(self, x, y, pw, ph, items, pad, fill):
        layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).rectangle([x, y, x + pw, y + ph], fill=fill)
        self.img = Image.alpha_composite(self.img, layer)
        self.draw_items(x + self.s(pad[0]), y + self.s(pad[1]), pw - 2 * self.s(pad[0]), items)
        return (x, y, pw, ph)


def render(frame, base, scale):
    c = Canvas(base, scale)
    o, e, t, p = frame["objectif"], frame["equipe"], frame["outil"], frame["portefeuille"]

    if o["visible"]:
        items = [(o["etiquette"], SMALL, True, ACCENT, None, "g"), (o["titre"], TITLE, True, TEXT, 390, "g")]
        if o["barre"] >= 0:
            items.append(("barre", 390, 6, o["barre"] / 1000.0, ACCENT))
        items += [(o["progression"], BODY, False, TEXT, None, "g"), (o["repere"], BODY, False, TONES.get(o["ton_repere"], DIM), 390, "g")]
        c.panel(("g", "h"), (28, 24), items, fixed_w=420)
    if e["visible"]:
        c.panel(("d", "h"), (28, 24), [
            (e["etiquette"], SMALL, True, ACCENT, None, "droite"),
            (e["debit"], BIG, True, TEXT, None, "droite"),
            (e["vous"], BODY, False, DIM, None, "droite"),
            (e["total"], BODY, False, TEXT, None, "droite"),
            (e.get("cellule", ""), SMALL, False, DIM, None, "droite"),
        ], min_w=300)
    if t["visible"]:
        tone = TONES.get(t["ton"], TEXT)
        items = [(t["nom"], TITLE, True, TEXT, None, "g"),
                 (t["etiquette"] + "  " + t["reserve"], BODY, True, tone, None, "g"),
                 ("barre", 330, 10, t["barre"] / 1000.0, tone),
                 (t["consigne"], BODY, False, tone, 330, "g")]
        c.panel(("g", "b"), (28, 24), items, fixed_w=360)
    if p["visible"]:
        c.panel(("d", "b"), (28, 24), [
            (p["credits"], BIG, True, ACCENT, None, "droite"),
            (p["autres"], BODY, False, DIM, None, "droite"),
            (p["prochain"], BODY, False, TONES.get(p["ton"], TEXT), 440, "droite"),
        ], min_w=300)

    # Haut centre : bandeaux.
    y_top = 24
    if frame["bandeau_patrimoine"]:
        r = c.panel(("c", "h"), (0, y_top), [(frame["bandeau_patrimoine"], TITLE, False, HERITAGE, 720, "centre")], pad=(18, 8), fill=STRONG)
        y_top += r[3] / scale + 8
    if frame["bandeau_fin"]:
        c.panel(("c", "h"), (0, y_top), [(frame["bandeau_fin"], BIG, True, GOOD, 820, "centre")], pad=(22, 12), fill=STRONG)

    # Bas centre : sous-titre puis une seule aide de touche.
    st = frame["sous_titre"]
    bottom = 32
    if frame["aide"]:
        c.panel(("c", "b"), (0, bottom), [(frame["aide"], BODY, True, TEXT, None, "centre")], pad=(0, 0), fill=(0, 0, 0, 0))
        bottom += BODY * 4 / 3 * 1.25 + 10
    if st["visible"]:
        c.panel(("c", "b"), (0, bottom), [(st["qui"], SMALL, True, ACCENT, None, "g"), (st["texte"], TITLE, False, TEXT, 868, "g")], pad=(16, 8), fill=STRONG)

    # Droite : messages puis codex, centrés verticalement.
    msgs = frame["messages"][:3]
    cx = frame["codex"]
    blocks = []
    for m in msgs:
        blocks.append(([(m["texte"], BODY, False, TONES.get(m["ton"], TEXT), 360, "g")], (12, 6), PANEL, None))
    if cx["visible"]:
        blocks.append(([(cx["etiquette"], SMALL, True, HERITAGE, None, "g"), (cx["titre"], TITLE, True, TEXT, 350, "g"), (cx["texte"], BODY, False, DIM, 350, "g")], (14, 10), STRONG, 380))
    if blocks:
        sizes = []
        for items, pad, _fill, fw in blocks:
            w, h = c.measure(items)
            if fw:
                w = c.s(fw) - 2 * c.s(pad[0])
            sizes.append((w + 2 * c.s(pad[0]), h + 2 * c.s(pad[1])))
        total = sum(h for _, h in sizes) + c.s(6) * (len(sizes) - 1)
        W, H = c.img.size
        y = (H - total) // 2
        for (items, pad, fill, _fw), (pw, ph) in zip(blocks, sizes):
            c.box(W - pw - c.s(28), y, pw, ph, items, pad, fill)
            y += ph + c.s(6)

    m = frame["matrice"]
    if m["ouverte"]:
        render_matrix(c, m)
    return c.img.convert("RGB")


def render_matrix(c, m):
    W, H = c.img.size
    pw = c.s(860)
    rows = m["lignes"]
    row_h = c.s((BODY + SMALL) * 4 / 3 * 1.25 + 10 + 3)
    ph = min(c.s(900), c.s(18 * 2) + c.s(200) + row_h * len(rows) + c.s(70))
    x, y = (W - pw) // 2, (H - ph) // 2
    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rectangle([x, y, x + pw, y + ph], fill=STRONG)
    c.img = Image.alpha_composite(c.img, layer)
    d = ImageDraw.Draw(c.img)
    ix, iw = x + c.s(22), pw - 2 * c.s(22)
    cy = y + c.s(18)
    c.draw_items(ix, cy, iw, [(m["titre"], TITLE, True, ACCENT, None, "g")])
    c.draw_items(ix, cy, iw, [(m["solde"], BODY, True, TEXT, None, "droite")])
    cy += c.s(TITLE * 4 / 3 * 1.25 + 2)
    cy = c.draw_items(ix, cy, iw, [(m["legende"], SMALL, False, DIM, 816, "g")]) + c.s(10)
    cy = c.draw_items(ix, cy, iw, [(m["etiquette_outils"], SMALL, True, DIM, None, "g")]) + c.s(4)
    # Outils : 4 boutons.
    n = max(1, len(m["outils"]))
    bw = (iw - c.s(8) * (n - 1)) // n
    bh = c.s(SMALL * 2 * 4 / 3 * 1.25 + 12)
    for i, t in enumerate(m["outils"]):
        bx = ix + i * (bw + c.s(8))
        enabled = t["debloque"] and not t["equipe"]
        d.rectangle([bx, cy, bx + bw, cy + bh], fill=(225, 225, 225, 255) if enabled else (60, 62, 66, 255))
        name_color = DIM if not t["debloque"] else (ACCENT if t["equipe"] else (0, 0, 0, 255))
        detail = t["debit"] + (" · " + t["action"] if t["action"] else "")
        c.draw_items(bx + c.s(10), cy + c.s(6), bw - c.s(20), [(t["nom"], SMALL, True, name_color, None, "g"), (detail, SMALL, False, DIM, None, "g")])
    cy += bh + c.s(12)
    # Lignes de la Matrice : nom et coût, puis effet et état.
    for r in rows:
        if cy + row_h > y + ph - c.s(70):
            break
        fill = rgba(0.30, 0.52, 0.80, 0.95) if r["choisi"] else rgba(0.20, 0.34, 0.52, 0.90) if r["conseille"] else rgba(0.08, 0.09, 0.11, 0.85)
        d.rectangle([ix, cy, ix + iw, cy + row_h - c.s(3)], fill=fill)
        locked, bought = r["etat_noeud"] == 0, r["etat_noeud"] == 2
        cx, inner = ix + c.s(10), iw - c.s(20)
        ty = cy + c.s(5)
        c.draw_items(cx, ty, inner, [(r["nom"], BODY, True, DIM if locked or bought else TEXT, None, "g")])
        c.draw_items(cx, ty, inner, [(r["cout"], BODY, True, GOOD if r["payable"] and not bought else DIM, None, "droite")])
        ty += round(c.font(BODY, True).size * 1.25)
        c.draw_items(cx, ty, inner, [(r["effet"], SMALL, False, DIM, None, "g")])
        c.draw_items(cx, ty, inner, [(r["etat"], SMALL, True, TONES.get(r["ton"], DIM), None, "droite")])
        cy += row_h
    # Pied : état du choix, bouton Acheter, fermer.
    fy = y + ph - c.s(18) - c.s(TITLE * 4 / 3 * 1.25 + 16)
    f = c.font(TITLE, True)
    bwid = round(f.getlength(m["acheter"])) + 2 * c.s(22)
    close_w = round(c.font(SMALL, False).getlength(m["fermer"]))
    bx = ix + iw - close_w - c.s(12) - bwid
    d.rectangle([bx, fy, bx + bwid, fy + c.s(TITLE * 4 / 3 * 1.25 + 16)], fill=(225, 225, 225, 255) if m["achat_possible"] else (90, 90, 90, 255))
    c.draw_items(bx + c.s(22), fy + c.s(8), bwid, [(m["acheter"], TITLE, True, (0, 0, 0, 255), None, "g")])
    c.draw_items(ix + iw - close_w, fy + c.s(14), close_w, [(m["fermer"], SMALL, False, DIM, None, "g")])
    sel = m.get("etat_choix", "")
    if sel:
        c.draw_items(ix, fy + c.s(10), bx - ix - c.s(12), [(sel, BODY, False, TEXT, 560, "g")])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("trames")
    ap.add_argument("--fond", help="capture du jeu en fond (sinon un dégradé gris)")
    ap.add_argument("--effacer-hud-poc", action="store_true", help="masque le HUD de mesure incrusté dans une capture du POC")
    ap.add_argument("--sortie", default=".")
    ap.add_argument("--hauteurs", default="1080,1440")
    a = ap.parse_args()
    with open(a.trames, encoding="utf-8") as fh:
        frames = json.load(fh)
    os.makedirs(a.sortie, exist_ok=True)
    for h in [int(v) for v in a.hauteurs.split(",")]:
        w = h * 16 // 9
        if a.fond:
            src = Image.open(a.fond).convert("RGB")
            if a.effacer_hud_poc:
                # Captures du POC : le HUD de mesure y est incrusté (haut gauche, bas).
                # Ciel noir en haut, bande de sol recopiée juste au-dessus en bas.
                sw, sh = src.size
                src.paste((0, 0, 0), (0, 0, sw // 3, round(sh * 0.075)))
                band = round(sh * 0.04)
                src.paste(src.crop((0, sh - 3 * band, sw, sh - 2 * band)), (0, sh - 2 * band))
                src.paste(src.crop((0, sh - 3 * band, sw, sh - 2 * band)), (0, sh - band))
            k = max(w / src.width, h / src.height)
            src = src.resize((round(src.width * k), round(src.height * k)), Image.LANCZOS)
            left, top = (src.width - w) // 2, (src.height - h) // 2
            base = src.crop((left, top, left + w, top + h))
        else:
            base = Image.new("RGB", (w, h), (70, 70, 72))
        for fr in frames:
            out = os.path.join(a.sortie, "visiere_%s_%dp.png" % (fr["nom"], h))
            render(fr, base, h / 1080.0).save(out)
            print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
