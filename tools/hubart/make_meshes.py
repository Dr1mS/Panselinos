"""Pansélinos, lot E0-21 : maillages et textures du hub de l'ère 0, générés par script.

Style validé par Adrien dans les maquettes du hub (15 décembre 2026) : coques
spatiales crédibles, blanc, ambre et feuille dorée, sol nettoyé blanc-gris et
lisse ; ni bandes de chantier ni hexagones (pour ne pas copier Moon Sweepers).
GDD v0.10 §6 : machines industrielles crédibles, logos Albédo, usure due à la
poussière. Réalisme (pilier 5) : aucune aile ni aileron (pas d'air), feuille
d'isolation multicouche dorée froissée, tuyères en métal sombre, bas des
coques grisé par la poussière.

Sortie : art/hub/meshes/*.glb (glTF 2.0 binaire, que Unreal 5 importe tel quel)
et art/hub/textures/*.png. Unités : mètres. Repère du script : X est, Y nord,
Z haut ; converti en Y haut à l'écriture, comme le veut glTF (Unreal le remet
en Z haut à l'import). Chaque maillage a un primitif par matériau ; les noms
de matériaux sont ceux des matériaux maîtres décrits dans
tools/hubart/INTEGRATION.md (M_Albedo_*).

Couleur de sommet (COLOR_0) : teinte multiplicative de poussière, blanche en
haut, gris régolithe au ras du sol (usure). Canal UV 0 : déroulé simple ; la
bande de jauge des fusées va de v = 0 (bas) à v = 1 (haut), pour que le
matériau la remplisse avec un paramètre « Remplissage » (PadView d'E0-16).

Déterministe : relancer le script redonne les mêmes octets.

    python -I tools/hubart/make_meshes.py            # écrit art/hub/
    python -I tools/hubart/make_meshes.py --verifier # vérifie que art/hub/ est à jour
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import struct
import sys
import zlib

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "art", "hub")
VERSION = 1

# ---------------------------------------------------------------------------
# Matériaux (PBR métal-rugosité). Proposition, accordée aux maquettes.
# ---------------------------------------------------------------------------

MATERIALS = {
    "M_Albedo_CoqueBlanche": {"base": (0.80, 0.80, 0.78, 1), "metal": 0.0, "rough": 0.55},
    "M_Albedo_Ambre": {"base": (1.00, 0.55, 0.12, 1), "metal": 0.0, "rough": 0.45},
    "M_Albedo_FeuilleDoree": {"base": (0.85, 0.62, 0.24, 1), "metal": 1.0, "rough": 0.32, "normal": "T_FeuilleDoree_N.png"},
    "M_Albedo_MetalSombre": {"base": (0.20, 0.21, 0.23, 1), "metal": 0.85, "rough": 0.45},
    "M_Albedo_Tuyere": {"base": (0.10, 0.10, 0.11, 1), "metal": 0.9, "rough": 0.35},
    "M_Albedo_Jauge": {"base": (0.05, 0.05, 0.05, 1), "metal": 0.0, "rough": 0.2, "emissive": (1.0, 0.6, 0.15)},
    "M_Albedo_Feux": {"base": (0.3, 0.2, 0.1, 1), "metal": 0.0, "rough": 0.3, "emissive": (1.0, 0.55, 0.12)},
    "M_Albedo_Fritte": {"base": (0.28, 0.27, 0.26, 1), "metal": 0.0, "rough": 0.9},
    "M_Albedo_Verre": {"base": (0.05, 0.08, 0.12, 1), "metal": 0.2, "rough": 0.08},
    "M_Albedo_Logo": {"base": (1, 1, 1, 1), "metal": 0.0, "rough": 0.55, "texture": "T_Logo_Albedo.png", "alpha": "MASK"},
    "M_Albedo_Radiateur": {"base": (0.88, 0.88, 0.86, 1), "metal": 0.1, "rough": 0.25},
}

DUST = np.array([0.56, 0.55, 0.53])  # gris régolithe (teinte au ras du sol)


# ---------------------------------------------------------------------------
# Construction : un maillage = des triangles par matériau.
# ---------------------------------------------------------------------------


class Mesh:
    def __init__(self, name: str, dust_height: float = 1.2, dust_amount: float = 0.55):
        self.name = name
        self.parts: dict[str, list] = {}
        self.dust_height = dust_height
        self.dust_amount = dust_amount

    def add(self, mat: str, pos, nrm, uv, idx):
        assert mat in MATERIALS, mat
        self.parts.setdefault(mat, []).append((np.asarray(pos, float), np.asarray(nrm, float), np.asarray(uv, float), np.asarray(idx, np.uint32)))

    # --- primitives ---

    def lathe(self, mat: str, profile, segs: int = 48, center=(0, 0, 0), smooth=True, v_range=None, a0=0.0, a1=2 * math.pi, cap=False):
        """Surface de révolution autour de Z. profile : [(r, z), ...] de bas en haut."""
        prof = np.asarray(profile, float)
        n = len(prof)
        cx, cy, cz = center
        # normales du profil (perpendiculaires au segment, moyennées aux sommets)
        seg = np.diff(prof, axis=0)
        sn = np.stack([seg[:, 1], -seg[:, 0]], axis=1)
        sn /= np.maximum(np.linalg.norm(sn, axis=1, keepdims=True), 1e-12)
        pn = np.zeros_like(prof)
        pn[:-1] += sn
        pn[1:] += sn
        pn /= np.maximum(np.linalg.norm(pn, axis=1, keepdims=True), 1e-12)
        zmin, zmax = (v_range if v_range else (prof[:, 1].min(), prof[:, 1].max()))
        full = abs((a1 - a0) - 2 * math.pi) < 1e-9
        cols = segs + 1
        pos, nrm, uv = [], [], []
        for j in range(cols):
            a = a0 + (a1 - a0) * j / segs
            c, s = math.cos(a), math.sin(a)
            for i in range(n):
                r, z = prof[i]
                pos.append((cx + r * c, cy + r * s, cz + z))
                nrm.append((pn[i, 0] * c, pn[i, 0] * s, pn[i, 1]))
                uv.append((j / segs, (z - zmin) / max(zmax - zmin, 1e-9)))
        idx = []
        for j in range(segs):
            for i in range(n - 1):
                a = j * n + i
                b = (j + 1) * n + i
                idx += [a, b, b + 1, a, b + 1, a + 1]
        if not smooth:
            pass
        self.add(mat, pos, nrm, uv, idx)
        if cap and full:
            r, z = prof[-1]
            if r > 1e-6:
                self.disc(mat, r, cz + z, center=(cx, cy), up=True, segs=segs)

    def disc(self, mat: str, r: float, z: float, center=(0, 0), up=True, segs: int = 48, r_in: float = 0.0):
        cx, cy = center
        pos, nrm, uv, idx = [], [], [], []
        nz = 1.0 if up else -1.0
        for j in range(segs + 1):
            a = 2 * math.pi * j / segs
            c, s = math.cos(a), math.sin(a)
            pos += [(cx + r * c, cy + r * s, z), (cx + r_in * c, cy + r_in * s, z)]
            nrm += [(0, 0, nz)] * 2
            uv += [(0.5 + 0.5 * c, 0.5 + 0.5 * s), (0.5 + 0.5 * c * r_in / r, 0.5 + 0.5 * s * r_in / r)]
        for j in range(segs):
            a, b = 2 * j, 2 * j + 2
            if up:
                idx += [a, b, b + 1, a, b + 1, a + 1]
            else:
                idx += [a, b + 1, b, a, a + 1, b + 1]
        self.add(mat, pos, nrm, uv, idx)

    def box(self, mat: str, center, size, rot_z: float = 0.0):
        cx, cy, cz = center
        sx, sy, sz = (size[0] / 2, size[1] / 2, size[2] / 2)
        c, s = math.cos(rot_z), math.sin(rot_z)

        def tr(x, y, z):
            return (cx + x * c - y * s, cy + x * s + y * c, cz + z)

        def rn(x, y, z):
            return (x * c - y * s, x * s + y * c, z)

        faces = [
            ((1, 0, 0), [(sx, -sy, -sz), (sx, sy, -sz), (sx, sy, sz), (sx, -sy, sz)]),
            ((-1, 0, 0), [(-sx, sy, -sz), (-sx, -sy, -sz), (-sx, -sy, sz), (-sx, sy, sz)]),
            ((0, 1, 0), [(sx, sy, -sz), (-sx, sy, -sz), (-sx, sy, sz), (sx, sy, sz)]),
            ((0, -1, 0), [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, -sy, sz), (-sx, -sy, sz)]),
            ((0, 0, 1), [(-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]),
            ((0, 0, -1), [(-sx, sy, -sz), (sx, sy, -sz), (sx, -sy, -sz), (-sx, -sy, -sz)]),
        ]
        pos, nrm, uv, idx = [], [], [], []
        for n, quad in faces:
            b = len(pos)
            for k, p in enumerate(quad):
                pos.append(tr(*p))
                nrm.append(rn(*n))
                uv.append([(0, 0), (1, 0), (1, 1), (0, 1)][k])
            idx += [b, b + 1, b + 2, b, b + 2, b + 3]
        self.add(mat, pos, nrm, uv, idx)

    def strut(self, mat: str, p0, p1, r: float, segs: int = 8):
        """Cylindre de p0 à p1 (tubes, jambes, treillis)."""
        p0 = np.asarray(p0, float)
        p1 = np.asarray(p1, float)
        d = p1 - p0
        L = np.linalg.norm(d)
        if L < 1e-9:
            return
        w = d / L
        a = np.array([1.0, 0, 0]) if abs(w[0]) < 0.9 else np.array([0, 1.0, 0])
        u = np.cross(w, a)
        u /= np.linalg.norm(u)
        v = np.cross(w, u)
        pos, nrm, uv, idx = [], [], [], []
        for j in range(segs + 1):
            t = 2 * math.pi * j / segs
            n = u * math.cos(t) + v * math.sin(t)
            for k, p in enumerate((p0, p1)):
                pos.append(p + n * r)
                nrm.append(n)
                uv.append((j / segs, k))
        for j in range(segs):
            a0, b0 = 2 * j, 2 * j + 2
            idx += [a0, b0, b0 + 1, a0, b0 + 1, a0 + 1]
        self.add(mat, pos, nrm, uv, idx)

    def panel(self, mat: str, center, axis_u, axis_v, su: float, sv: float, two_sided=True):
        """Plaque fine (logo, radiateur)."""
        c = np.asarray(center, float)
        u = np.asarray(axis_u, float) * su / 2
        v = np.asarray(axis_v, float) * sv / 2
        n = np.cross(axis_u, axis_v)
        n = n / np.linalg.norm(n)
        pos = [c - u - v, c + u - v, c + u + v, c - u + v]
        uv = [(0, 1), (1, 1), (1, 0), (0, 0)]
        self.add(mat, pos, [n] * 4, uv, [0, 1, 2, 0, 2, 3])
        if two_sided:
            self.add(mat, pos, [-n] * 4, uv, [0, 2, 1, 0, 3, 2])

    # --- sortie ---

    def bounds(self):
        allp = np.concatenate([p for parts in self.parts.values() for (p, _n, _u, _i) in parts])
        return allp.min(axis=0), allp.max(axis=0)

    def triangles(self) -> int:
        return sum(len(i) // 3 for parts in self.parts.values() for (_p, _n, _u, i) in parts)


def dust_tint(pos: np.ndarray, height: float, amount: float) -> np.ndarray:
    """Poussière collée au bas des coques : blanc en haut, gris régolithe au ras du sol."""
    z = pos[:, 2]
    t = np.clip(1.0 - z / max(height, 1e-6), 0.0, 1.0) ** 1.6 * amount
    col = (1.0 - t)[:, None] * np.ones(3) + t[:, None] * DUST
    return np.concatenate([col, np.ones((len(pos), 1))], axis=1)


# ---------------------------------------------------------------------------
# glTF binaire
# ---------------------------------------------------------------------------


def _pad4(b: bytes, fill: bytes = b"\x00") -> bytes:
    return b + fill * ((4 - len(b) % 4) % 4)


def write_glb(mesh: Mesh, path: str, textures_rel: str = "../textures/") -> dict:
    buf = bytearray()
    views, accessors, prims = [], [], []
    mat_names = sorted(mesh.parts)
    images, gl_textures, gl_materials = [], [], []
    tex_index: dict[str, int] = {}

    def view(data: bytes, target: int | None) -> int:
        nonlocal buf
        off = len(buf)
        buf += _pad4(data)
        v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
        if target:
            v["target"] = target
        views.append(v)
        return len(views) - 1

    def tex(name: str) -> int:
        if name not in tex_index:
            images.append({"uri": textures_rel + name})
            gl_textures.append({"source": len(images) - 1, "sampler": 0})
            tex_index[name] = len(gl_textures) - 1
        return tex_index[name]

    for mi, mat in enumerate(mat_names):
        d = MATERIALS[mat]
        m = {"name": mat, "pbrMetallicRoughness": {"baseColorFactor": list(d["base"]), "metallicFactor": d["metal"], "roughnessFactor": d["rough"]}}
        if "emissive" in d:
            m["emissiveFactor"] = list(d["emissive"])
        if "normal" in d:
            m["normalTexture"] = {"index": tex(d["normal"])}
        if "texture" in d:
            m["pbrMetallicRoughness"]["baseColorTexture"] = {"index": tex(d["texture"])}
        if d.get("alpha"):
            m["alphaMode"] = d["alpha"]
            m["alphaCutoff"] = 0.5
        gl_materials.append(m)

        P = np.concatenate([p for (p, _n, _u, _i) in mesh.parts[mat]])
        N = np.concatenate([n for (_p, n, _u, _i) in mesh.parts[mat]])
        U = np.concatenate([u for (_p, _n, u, _i) in mesh.parts[mat]])
        I, base = [], 0
        for (p, _n, _u, i) in mesh.parts[mat]:
            I.append(i + base)
            base += len(p)
        I = np.concatenate(I).astype(np.uint32)
        C = dust_tint(P, mesh.dust_height, mesh.dust_amount if mat not in ("M_Albedo_Jauge", "M_Albedo_Feux", "M_Albedo_Logo") else 0.0)
        N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        # Z haut -> Y haut : (x, y, z) -> (x, z, -y)
        Pg = np.stack([P[:, 0], P[:, 2], -P[:, 1]], axis=1).astype(np.float32)
        Ng = np.stack([N[:, 0], N[:, 2], -N[:, 1]], axis=1).astype(np.float32)
        a_pos = len(accessors)
        accessors.append({"bufferView": view(Pg.tobytes(), 34962), "componentType": 5126, "count": len(Pg), "type": "VEC3",
                          "min": [float(x) for x in Pg.min(axis=0)], "max": [float(x) for x in Pg.max(axis=0)]})
        accessors.append({"bufferView": view(Ng.tobytes(), 34962), "componentType": 5126, "count": len(Ng), "type": "VEC3"})
        accessors.append({"bufferView": view(U.astype(np.float32).tobytes(), 34962), "componentType": 5126, "count": len(U), "type": "VEC2"})
        accessors.append({"bufferView": view(C.astype(np.float32).tobytes(), 34962), "componentType": 5126, "count": len(C), "type": "VEC4"})
        accessors.append({"bufferView": view(I.tobytes(), 34963), "componentType": 5125, "count": len(I), "type": "SCALAR"})
        prims.append({"attributes": {"POSITION": a_pos, "NORMAL": a_pos + 1, "TEXCOORD_0": a_pos + 2, "COLOR_0": a_pos + 3},
                      "indices": a_pos + 4, "material": mi})

    gltf = {
        "asset": {"version": "2.0", "generator": f"Pansélinos tools/hubart/make_meshes.py v{VERSION} (lot E0-21)",
                  "copyright": "Projet Pansélinos, création originale générée par script"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": mesh.name}],
        "meshes": [{"name": mesh.name, "primitives": prims}],
        "materials": gl_materials,
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{"byteLength": len(buf)}],
    }
    if images:
        gltf["images"] = images
        gltf["textures"] = gl_textures
        gltf["samplers"] = [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]
    js = _pad4(json.dumps(gltf, ensure_ascii=False, separators=(",", ":")).encode("utf-8"), b" ")
    bb = _pad4(bytes(buf))
    out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bb))
    out += struct.pack("<II", len(js), 0x4E4F534A) + js
    out += struct.pack("<II", len(bb), 0x004E4942) + bb
    with open(path, "wb") as f:
        f.write(out)
    lo, hi = mesh.bounds()
    return {"fichier": os.path.relpath(path, ROOT).replace(os.sep, "/"), "triangles": mesh.triangles(),
            "materiaux": mat_names, "taille_m": [round(float(x), 3) for x in (hi - lo)], "octets": len(out)}


# ---------------------------------------------------------------------------
# Textures
# ---------------------------------------------------------------------------


def write_png(path: str, img: np.ndarray):
    """img : HxW (gris), HxWx3 ou HxWx4, valeurs 0..255. PNG sans dépendance."""
    a = np.ascontiguousarray(np.clip(img, 0, 255).astype(np.uint8))
    h, w = a.shape[:2]
    ch = 1 if a.ndim == 2 else a.shape[2]
    ctype = {1: 0, 3: 2, 4: 6}[ch]
    raw = b"".join(b"\x00" + a[y].tobytes() for y in range(h))

    def chunk(t: bytes, d: bytes) -> bytes:
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, ctype, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def _blur(x: np.ndarray, r: int) -> np.ndarray:
    k = np.ones(2 * r + 1) / (2 * r + 1)
    x = np.apply_along_axis(lambda m: np.convolve(np.concatenate([m[-r:], m, m[:r]]), k, "valid"), 0, x)
    x = np.apply_along_axis(lambda m: np.convolve(np.concatenate([m[-r:], m, m[:r]]), k, "valid"), 1, x)
    return x


def tex_gold_foil(size: int = 512) -> np.ndarray:
    """Normale de la feuille d'isolation multicouche froissée (raccord sans couture)."""
    rng = np.random.default_rng(1101)
    h = np.zeros((size, size))
    for r, amp in ((24, 1.0), (10, 0.5), (4, 0.25)):
        n = rng.standard_normal((size, size))
        h += amp * _blur(n, r)
    # facettes : plis en lignes cassées (valeur absolue d'un bruit)
    h = np.abs(h - np.median(h))
    gy, gx = np.gradient(h)
    k = 6.0 / (np.std(gx) + 1e-9) * 0.15
    nx, ny, nz = -gx * k, -gy * k, np.ones_like(h)
    L = np.sqrt(nx * nx + ny * ny + nz * nz)
    img = np.stack([(nx / L * 0.5 + 0.5), (ny / L * 0.5 + 0.5), (nz / L * 0.5 + 0.5)], axis=2) * 255.0
    return img


def tex_halo(size: int = 1024) -> np.ndarray:
    """Auréole de souffle (masque) : rayons fins et bord effrangé, centre vide sous la dalle."""
    rng = np.random.default_rng(2207)
    y, x = np.mgrid[0:size, 0:size]
    u = (x + 0.5) / size * 2 - 1
    v = (y + 0.5) / size * 2 - 1
    r = np.sqrt(u * u + v * v)
    a = np.arctan2(v, u)
    rays = np.zeros_like(r)
    for _ in range(140):
        a0 = rng.uniform(-math.pi, math.pi)
        w = rng.uniform(0.004, 0.03)
        length = rng.uniform(0.55, 1.0)
        d = np.angle(np.exp(1j * (a - a0)))
        rays += np.exp(-(d / w) ** 2) * np.clip((length - r) / 0.25, 0, 1) * rng.uniform(0.2, 0.6)
    edge = 0.72 + 0.06 * np.sin(a * 7 + 1.3) + 0.04 * np.sin(a * 19 + 0.4)
    base = np.clip((edge - r) / 0.25, 0, 1) ** 1.3
    m = np.clip(0.75 * base + 0.5 * rays, 0, 1) * np.clip(r / 0.12, 0, 1)
    return m * 255.0


def tex_logo(w: int = 1024, h: int = 256) -> np.ndarray:
    """Logo du Groupe Albédo (création du projet) : disque mi-sombre mi-clair et nom."""
    from PIL import Image, ImageDraw, ImageFont

    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    cx, cy, R = h // 2, h // 2, int(h * 0.38)
    d.ellipse((cx - R, cy - R, cx + R, cy + R), fill=(40, 42, 46, 255))
    d.pieslice((cx - R, cy - R, cx + R, cy + R), -90, 90, fill=(238, 238, 232, 255))
    d.ellipse((cx - R, cy - R, cx + R, cy + R), outline=(255, 150, 40, 255), width=max(4, h // 40))
    font = None
    for f in ("/usr/share/fonts/opentype/inter/Inter-Bold.otf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"):
        if os.path.exists(f):
            font = ImageFont.truetype(f, int(h * 0.42))
            break
    font = font or ImageFont.load_default()
    d.text((h + 10, int(h * 0.22)), "ALBÉDO", fill=(40, 42, 46, 255), font=font)
    bar_y = int(h * 0.80)
    d.rectangle((h + 12, bar_y, w - 30, bar_y + max(6, h // 28)), fill=(255, 150, 40, 255))
    return np.asarray(img).astype(float)


# ---------------------------------------------------------------------------
# Les maillages du hub
# ---------------------------------------------------------------------------


ROCKETS = {
    # clé : (hauteur m, diamètre m, nom d'asset, réservoirs latéraux, radiateurs) ; = Data/HubArt/hub_art.json
    "fusee_colis": (4.5, 1.1, "SM_Fusee_Colis", 0, False),
    "fusee_navette_cargo": (7.5, 1.6, "SM_Fusee_NavetteCargo", 0, True),
    "fusee_cargo": (11.5, 2.3, "SM_Fusee_Cargo", 2, True),
    "fusee_gros_porteur": (15.5, 3.1, "SM_Fusee_GrosPorteur", 4, True),
}


def rocket(key: str) -> Mesh:
    H, D, name, pods, radiators = ROCKETS[key]
    R = D / 2
    m = Mesh(name, dust_height=0.25 * H, dust_amount=0.45)
    # Proportions : jupe moteur 12 %, réservoir 52 %, charge 22 %, coiffe 14 %.
    z_skirt, z_tank, z_pay = 0.12 * H, 0.64 * H, 0.86 * H
    # tuyère (sortie en z = 0) et jupe
    m.lathe("M_Albedo_Tuyere", [(0.62 * R, 0.0), (0.45 * R, 0.07 * H), (0.22 * R, 0.10 * H), (0.30 * R, 0.12 * H)], segs=40)
    m.lathe("M_Albedo_MetalSombre", [(0.95 * R, 0.04 * H), (R, z_skirt)], segs=48)
    # réservoir blanc, bandes ambrées en haut et en bas
    m.lathe("M_Albedo_CoqueBlanche", [(R, z_skirt), (R, z_tank)], segs=48)
    m.lathe("M_Albedo_Ambre", [(R * 1.006, z_skirt + 0.02 * H), (R * 1.006, z_skirt + 0.045 * H)], segs=48)
    m.lathe("M_Albedo_Ambre", [(R * 1.006, z_tank - 0.03 * H), (R * 1.006, z_tank - 0.005 * H)], segs=48)
    # bande de jauge (UV v 0 -> 1 de bas en haut), côté nord, légèrement en saillie
    a_g = 0.16
    m.lathe("M_Albedo_Jauge", [(R * 1.012, z_skirt + 0.06 * H), (R * 1.012, z_tank - 0.05 * H)], segs=6,
            a0=math.pi / 2 - a_g, a1=math.pi / 2 + a_g)
    # charge utile : feuille dorée (isolation multicouche)
    m.lathe("M_Albedo_FeuilleDoree", [(R, z_tank), (R * 1.01, z_tank + 0.01 * H), (R * 1.01, z_pay - 0.01 * H), (R, z_pay)], segs=48)
    # coiffe blanche ogivale, pointe ambrée
    nose = [(R * math.cos(0.5 * math.pi * t) ** 0.8, z_pay + (H - z_pay) * t) for t in np.linspace(0, 0.92, 10)]
    m.lathe("M_Albedo_CoqueBlanche", nose, segs=48)
    tip = [(nose[-1][0], nose[-1][1]), (0.0, H)]
    m.lathe("M_Albedo_Ambre", tip, segs=48)
    # 4 pieds (pas d'ailerons : pas d'air)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        c, s = math.cos(a), math.sin(a)
        top = (c * R * 0.95, s * R * 0.95, 0.10 * H)
        foot = (c * R * 1.7, s * R * 1.7, 0.0)
        m.strut("M_Albedo_MetalSombre", top, foot, 0.035 * D + 0.02)
        m.lathe("M_Albedo_MetalSombre", [(0.16 * D, 0.0), (0.12 * D, 0.03 * D)], segs=12, center=foot)
        # blocs de petits moteurs d'orientation
        m.box("M_Albedo_MetalSombre", (c * R * 1.02, s * R * 1.02, z_tank + 0.04 * H), (0.12 * D, 0.12 * D, 0.06 * H), rot_z=a)
    # réservoirs latéraux (Cargo, Gros-porteur), en feuille dorée cerclée de blanc
    for k in range(pods):
        a = (k + 0.5) * 2 * math.pi / pods + (0.0 if pods == 4 else math.pi / 2)
        c, s = math.cos(a), math.sin(a)
        pr = 0.28 * R
        cx, cy = c * (R + pr * 0.9), s * (R + pr * 0.9)
        m.lathe("M_Albedo_FeuilleDoree", [(pr, z_skirt + 0.02 * H), (pr, 0.50 * H)], segs=24, center=(cx, cy, 0))
        m.lathe("M_Albedo_CoqueBlanche", [(pr * 1.01, 0.50 * H), (pr * 0.6, 0.54 * H), (0.0, 0.555 * H)], segs=24, center=(cx, cy, 0))
        m.lathe("M_Albedo_CoqueBlanche", [(0.0, z_skirt - 0.01 * H), (pr * 1.01, z_skirt + 0.02 * H)], segs=24, center=(cx, cy, 0))
    # radiateurs repliés contre la charge (plaques claires)
    if radiators:
        for a in (0.0, math.pi):
            n = (math.cos(a), math.sin(a), 0.0)
            t = (-math.sin(a), math.cos(a), 0.0)
            m.panel("M_Albedo_Radiateur", (n[0] * (R * 1.02), n[1] * (R * 1.02), (z_tank + z_pay) / 2), t, (0, 0, 1), 0.7 * R, 0.18 * H)
    # logo, côté sud
    m.panel("M_Albedo_Logo", (0.0, -R * 1.015, 0.40 * H), (1, 0, 0), (0, 0, 1), 1.2 * R, 0.30 * R)
    return m


def launch_pad() -> Mesh:
    """Pas de tir : dalle de régolithe fritté, feux ambrés, déflecteur, tour de service."""
    m = Mesh("SM_PasDeTir", dust_height=0.4, dust_amount=0.35)
    R = 6.0
    m.lathe("M_Albedo_Fritte", [(R + 0.4, 0.0), (R, 0.18), (0.0, 0.18)], segs=64)
    m.lathe("M_Albedo_MetalSombre", [(1.0, 0.18), (0.35, 0.55), (0.0, 0.62)], segs=32)  # déflecteur conique
    m.lathe("M_Albedo_Ambre", [(R - 0.25, 0.181), (R - 0.45, 0.181)], segs=64)  # liseré (anneau plat)
    for k in range(12):
        a = 2 * math.pi * k / 12
        m.box("M_Albedo_Feux", (math.cos(a) * (R - 0.8), math.sin(a) * (R - 0.8), 0.22), (0.35, 0.18, 0.08), rot_z=a)
    # tour de service (treillis sombre, bandes ambrées), côté est
    tx, ty, th, tw = R + 1.6, 0.0, 18.0, 1.4
    for (ox, oy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        m.strut("M_Albedo_MetalSombre", (tx + ox * tw / 2, ty + oy * tw / 2, 0.0), (tx + ox * tw / 2, ty + oy * tw / 2, th), 0.07)
    for z in np.arange(1.5, th, 1.5):
        mat = "M_Albedo_Ambre" if int(round(z / 1.5)) % 4 == 0 else "M_Albedo_MetalSombre"
        for (a0, a1) in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            m.strut(mat, (tx + a0[0] * tw / 2, ty + a0[1] * tw / 2, z), (tx + a1[0] * tw / 2, ty + a1[1] * tw / 2, z), 0.05)
        # croisillons
        m.strut("M_Albedo_MetalSombre", (tx - tw / 2, ty - tw / 2, z - 1.5), (tx + tw / 2, ty - tw / 2, z), 0.03)
        m.strut("M_Albedo_MetalSombre", (tx - tw / 2, ty + tw / 2, z - 1.5), (tx + tw / 2, ty + tw / 2, z), 0.03)
    # bras de remplissage vers la fusée, et sa ligne
    m.strut("M_Albedo_MetalSombre", (tx - tw / 2, 0.0, 8.0), (1.2, 0.0, 8.0), 0.09)
    m.strut("M_Albedo_Ambre", (tx - tw / 2, 0.15, 7.7), (1.2, 0.15, 7.7), 0.05)
    m.box("M_Albedo_Feux", (tx, ty, th + 0.2), (0.4, 0.4, 0.4))  # feu de sommet
    m.panel("M_Albedo_Logo", (tx, ty - tw / 2 - 0.02, th - 3.0), (1, 0, 0), (0, 0, 1), 1.3, 0.33)
    return m


def erector(height: float = 15.5) -> Mesh:
    """Érecteur : bras en treillis, pivot à l'origine (bord sud de la dalle), couché vers le sud.
    La colle le fait tourner de 0 (couché) à 90° (dressé) autour de l'axe est-ouest."""
    m = Mesh("SM_Erecteur", dust_height=0.5, dust_amount=0.4)
    w = 1.0
    for ox in (-w / 2, w / 2):
        m.strut("M_Albedo_MetalSombre", (ox, 0.0, 0.3), (ox, -height, 0.3), 0.08)
        m.strut("M_Albedo_MetalSombre", (ox, 0.0, 0.9), (ox, -height, 0.9), 0.06)
    for y in np.arange(0.0, -height, -1.25):
        m.strut("M_Albedo_MetalSombre", (-w / 2, y, 0.3), (w / 2, y, 0.3), 0.04)
        m.strut("M_Albedo_MetalSombre", (-w / 2, y, 0.3), (-w / 2, y - 1.25, 0.9), 0.03)
        m.strut("M_Albedo_MetalSombre", (w / 2, y, 0.3), (w / 2, y - 1.25, 0.9), 0.03)
    for y in (-0.25 * height, -0.6 * height, -0.9 * height):
        m.box("M_Albedo_Ambre", (0.0, y, 1.0), (w + 0.4, 0.25, 0.22))  # colliers
    m.box("M_Albedo_MetalSombre", (0.0, 0.0, 0.3), (w + 0.6, 0.6, 0.6))  # charnière
    m.strut("M_Albedo_MetalSombre", (0.0, -0.4, 0.0), (0.0, -0.3 * height, 0.3), 0.12)  # vérin
    return m


def hopper() -> Mesh:
    """Trémie : entonnoir sur pieds, liseré ambré, grille, plateforme en caillebotis."""
    m = Mesh("SM_Tremie", dust_height=1.0, dust_amount=0.5)
    top, mouth = 2.2, 1.5
    m.lathe("M_Albedo_CoqueBlanche", [(0.22, 1.1), (0.25, 1.25), (1.5, top)], segs=48)
    m.lathe("M_Albedo_CoqueBlanche", [(1.45, top), (0.22, 1.27)], segs=48)  # intérieur
    m.lathe("M_Albedo_Ambre", [(1.5, top), (1.58, top + 0.06), (1.58, top + 0.14), (1.5, top + 0.14)], segs=48)
    for k in range(-5, 6):
        x = k * 0.26
        half = math.sqrt(max(1.4 ** 2 - x * x, 0.0))
        m.strut("M_Albedo_MetalSombre", (x, -half, top + 0.1), (x, half, top + 0.1), 0.015, segs=5)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        m.strut("M_Albedo_MetalSombre", (math.cos(a) * 1.1, math.sin(a) * 1.1, 1.85), (math.cos(a) * 1.35, math.sin(a) * 1.35, 0.0), 0.06)
    m.lathe("M_Albedo_MetalSombre", [(0.3, 0.6), (0.3, 1.1)], segs=24)  # goulotte vers le convoyeur
    # plateforme où le joueur se tient (son « convoyeur » et pas métalliques d'E0-9)
    m.box("M_Albedo_MetalSombre", (2.1, 0.0, 0.9), (1.4, 2.2, 0.08))
    for (x, y) in ((1.45, -1.05), (2.75, -1.05), (2.75, 1.05), (1.45, 1.05)):
        m.strut("M_Albedo_MetalSombre", (x, y, 0.0), (x, y, 0.9), 0.04)
    for k in range(4):
        m.box("M_Albedo_MetalSombre", (3.0 + 0.25 * k, 0.0, 0.9 - 0.22 * (k + 1)), (0.25, 0.9, 0.05))  # marches
    m.strut("M_Albedo_Ambre", (2.8, -1.1, 0.95), (2.8, -1.1, 1.9), 0.03)
    m.strut("M_Albedo_Ambre", (2.8, 1.1, 0.95), (2.8, 1.1, 1.9), 0.03)
    m.strut("M_Albedo_Ambre", (2.8, -1.1, 1.9), (2.8, 1.1, 1.9), 0.03)
    m.panel("M_Albedo_Logo", (0.0, -1.0, 1.75), (1, 0, 0), (0, 0.45, 0.89), 1.0, 0.25, two_sided=False)
    _ = mouth
    return m


def conveyor_segment(length: float = 2.0) -> Mesh:
    """Tronçon de convoyeur de 2 m le long de +Y (la colle les aligne sur le tracé)."""
    m = Mesh("SM_Convoyeur_Troncon", dust_height=0.0, dust_amount=0.0)
    w = 0.7
    m.box("M_Albedo_MetalSombre", (0.0, length / 2, 0.0), (w, length, 0.06))  # tapis
    for side in (-1, 1):
        m.box("M_Albedo_CoqueBlanche", (side * (w / 2 + 0.06), length / 2, 0.08), (0.1, length, 0.3))
    m.box("M_Albedo_Ambre", (w / 2 + 0.115, length / 2, 0.16), (0.012, length, 0.05))
    for y in np.arange(0.25, length, 0.5):
        m.strut("M_Albedo_MetalSombre", (-w / 2, y, -0.06), (w / 2, y, -0.06), 0.04, segs=8)
    return m


def conveyor_support(height: float = 4.0) -> Mesh:
    m = Mesh("SM_Convoyeur_Pied", dust_height=0.8, dust_amount=0.5)
    for side in (-1, 1):
        m.strut("M_Albedo_MetalSombre", (side * 0.45, 0.0, 0.0), (side * 0.3, 0.0, height), 0.05)
    m.strut("M_Albedo_MetalSombre", (-0.3, 0.0, height), (0.3, 0.0, height), 0.05)
    m.strut("M_Albedo_MetalSombre", (-0.45, 0.0, 0.0), (0.3, 0.0, height), 0.03)
    m.box("M_Albedo_MetalSombre", (0.0, 0.0, 0.05), (1.2, 0.4, 0.1))
    return m


def silo() -> Mesh:
    """Silo tampon (la poussière attend la fusée suivante) : cylindre, fond conique, sur pieds."""
    m = Mesh("SM_Silo", dust_height=1.5, dust_amount=0.5)
    R, z0, z1 = 1.8, 2.4, 9.0
    m.lathe("M_Albedo_CoqueBlanche", [(0.25, 1.6), (R, z0), (R, z1), (1.2, z1 + 0.8), (0.4, z1 + 1.1)], segs=48)
    m.lathe("M_Albedo_Ambre", [(R * 1.008, z1 - 1.6), (R * 1.008, z1 - 1.2)], segs=48)
    m.lathe("M_Albedo_Jauge", [(R * 1.012, z0 + 0.4), (R * 1.012, z1 - 1.8)], segs=4, a0=-0.12, a1=0.12)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        m.strut("M_Albedo_MetalSombre", (math.cos(a) * R * 0.95, math.sin(a) * R * 0.95, z0 + 0.3), (math.cos(a) * R * 1.05, math.sin(a) * R * 1.05, 0.0), 0.09)
        m.lathe("M_Albedo_MetalSombre", [(0.3, 0.0), (0.22, 0.08)], segs=12, center=(math.cos(a) * R * 1.05, math.sin(a) * R * 1.05, 0))
    for z in np.arange(0.5, z1, 0.4):  # échelle
        m.strut("M_Albedo_MetalSombre", (-0.22, -R - 0.12, z), (0.22, -R - 0.12, z), 0.015, segs=5)
    for x in (-0.22, 0.22):
        m.strut("M_Albedo_MetalSombre", (x, -R - 0.12, 0.3), (x, -R - 0.12, z1 + 0.5), 0.02, segs=6)
    m.panel("M_Albedo_Logo", (0.0, -R * 1.015, z1 - 2.6), (1, 0, 0), (0, 0, 1), 2.4, 0.6, two_sided=False)
    return m


def station_capsule(name: str = "SM_Capsule_Station", door: bool = False) -> Mesh:
    """Capsule de la station Albédo : cône émoussé, bouclier doré dessous, pieds, rétrofusées.
    Avec door=True : la même coque posée et aménagée en module (porte, hublot, sas)."""
    m = Mesh(name, dust_height=0.9, dust_amount=0.5)
    R0, R1, H = 2.2, 0.9, 2.6
    z0 = 0.9
    m.lathe("M_Albedo_FeuilleDoree", [(0.0, z0 - 0.25), (1.2, z0 - 0.18), (R0, z0)], segs=48)  # bouclier
    m.lathe("M_Albedo_CoqueBlanche", [(R0, z0), (R0 * 0.98, z0 + 0.15), (R1, z0 + H), (0.6, z0 + H + 0.25), (0.0, z0 + H + 0.3)], segs=48)
    m.lathe("M_Albedo_Ambre", [(R0 * 0.99 * 0.94 + 0.03, z0 + 0.35), (R0 * 0.99 * 0.86 + 0.03, z0 + 0.6)], segs=48)
    for k in range(4):
        a = k * math.pi / 2
        c, s = math.cos(a), math.sin(a)
        m.strut("M_Albedo_MetalSombre", (c * R0 * 0.8, s * R0 * 0.8, z0 + 0.2), (c * (R0 + 0.7), s * (R0 + 0.7), 0.0), 0.06)
        m.lathe("M_Albedo_MetalSombre", [(0.28, 0.0), (0.2, 0.08)], segs=12, center=(c * (R0 + 0.7), s * (R0 + 0.7), 0))
        a2 = a + math.pi / 4
        m.lathe("M_Albedo_Tuyere", [(0.16, z0 - 0.42), (0.08, z0 - 0.2)], segs=12, center=(math.cos(a2) * 1.0, math.sin(a2) * 1.0, 0))
    if door:
        m.box("M_Albedo_MetalSombre", (0.0, -R0 * 0.93, z0 + 1.0), (0.9, 0.2, 1.8))
        m.box("M_Albedo_Feux", (0.0, -R0 * 0.93 - 0.11, z0 + 2.0), (0.7, 0.03, 0.06))
        m.box("M_Albedo_Verre", (0.9, -R0 * 0.80, z0 + 1.6), (0.5, 0.1, 0.35), rot_z=0.4)
        m.lathe("M_Albedo_CoqueBlanche", [(0.7, 0.0), (0.7, 0.6)], segs=24, center=(0, 0, z0 - 0.6))  # socle
    m.panel("M_Albedo_Logo", (-1.15, -1.55, z0 + 1.0), (0.81, -0.59, 0), (0, 0, 1), 1.2, 0.3, two_sided=False)
    return m


def hall() -> Mesh:
    """Hall : coque cargo couchée (choix des maquettes), extrémité en feuille dorée, sas."""
    m = Mesh("SM_Module_Hall", dust_height=0.8, dust_amount=0.45)
    R, L, zc = 2.3, 11.0, 2.6
    prof = [(0.0, -L / 2 - 0.9), (R * 0.75, -L / 2 - 0.5), (R, -L / 2)] + [(R, L / 2)]
    # lathe autour de Z puis rotation : on construit à la main un cylindre couché le long de X
    body = Mesh("tmp")
    body.lathe("M_Albedo_CoqueBlanche", [(R, -L / 2), (R, L / 2)], segs=48)
    body.lathe("M_Albedo_FeuilleDoree", [(R, L / 2), (R * 0.75, L / 2 + 0.5), (0.0, L / 2 + 0.9)], segs=48)
    body.lathe("M_Albedo_CoqueBlanche", prof[:3], segs=48)
    for zz in (-L / 2 + 1.2, L / 2 - 1.2):
        body.lathe("M_Albedo_Ambre", [(R * 1.01, zz - 0.15), (R * 1.01, zz + 0.15)], segs=48)
    for mat, parts in body.parts.items():
        for (p, n, u, i) in parts:
            # (x, y, z) -> (z, y, x) : axe du cylindre le long de X ; relevé à zc
            p2 = np.stack([p[:, 2], p[:, 1], p[:, 0] + zc], axis=1)
            n2 = np.stack([n[:, 2], n[:, 1], n[:, 0]], axis=1)
            i2 = i.reshape(-1, 3)[:, ::-1].reshape(-1)  # l'échange d'axes retourne les faces
            m.add(mat, p2, n2, u, i2)
    for x in (-L / 2 + 1.5, 0.0, L / 2 - 1.5):  # berceaux
        m.box("M_Albedo_MetalSombre", (x, 0.0, 0.45), (0.5, 3.4, 0.9))
    m.box("M_Albedo_MetalSombre", (0.0, -R - 0.4, 1.4), (1.2, 1.0, 2.4))  # sas
    m.box("M_Albedo_Feux", (0.0, -R - 0.92, 2.7), (0.9, 0.04, 0.08))
    for x in (-3.0, -1.5, 1.5, 3.0):
        m.box("M_Albedo_Verre", (x, -R * 0.94, zc + 0.9), (0.7, 0.12, 0.3), rot_z=0.0)
    m.panel("M_Albedo_Logo", (2.5, -R * 1.005, zc + 0.1), (1, 0, 0), (0, 0, 1), 3.2, 0.8, two_sided=False)
    return m


def garage() -> Mesh:
    """Garage de l'autolaveuse : caisson clair, toit en demi-cylindre, grande porte sombre."""
    m = Mesh("SM_Module_Garage", dust_height=0.8, dust_amount=0.45)
    W, D, H = 8.0, 10.0, 3.5
    m.box("M_Albedo_CoqueBlanche", (0.0, 0.0, H / 2), (W, D, H))
    roof = Mesh("tmp")
    roof.lathe("M_Albedo_CoqueBlanche", [(W / 2, -D / 2), (W / 2, D / 2)], segs=24, a0=0.0, a1=math.pi)
    for mat, parts in roof.parts.items():
        for (p, n, u, i) in parts:
            p2 = np.stack([p[:, 0], p[:, 2], p[:, 1] * 0.55 + H], axis=1)
            n2 = np.stack([n[:, 0] * 0.55, n[:, 2], n[:, 1]], axis=1)
            m.add(mat, p2, n2, u, i.reshape(-1, 3)[:, ::-1].reshape(-1))
    m.box("M_Albedo_MetalSombre", (0.0, -D / 2 - 0.03, 1.5), (5.0, 0.08, 3.0))
    m.box("M_Albedo_Ambre", (0.0, -D / 2 - 0.05, 3.15), (5.4, 0.06, 0.15))
    m.box("M_Albedo_Feux", (-2.9, -D / 2 - 0.06, 3.15), (0.25, 0.05, 0.12))
    m.box("M_Albedo_Feux", (2.9, -D / 2 - 0.06, 3.15), (0.25, 0.05, 0.12))
    m.panel("M_Albedo_Logo", (W / 2 + 0.02, 0.0, 2.4), (0, 1, 0), (0, 0, 1), 3.2, 0.8, two_sided=False)
    return m


def tunnel(length: float = 4.0) -> Mesh:
    """Tube de liaison entre modules, le long de +X depuis l'origine."""
    m = Mesh("SM_Tunnel", dust_height=0.6, dust_amount=0.45)
    t = Mesh("tmp")
    t.lathe("M_Albedo_CoqueBlanche", [(0.75, 0.0), (0.75, length)], segs=24)
    for zz in (0.2, length - 0.2):
        t.lathe("M_Albedo_Ambre", [(0.78, zz - 0.06), (0.78, zz + 0.06)], segs=24)
    for mat, parts in t.parts.items():
        for (p, n, u, i) in parts:
            p2 = np.stack([p[:, 2], p[:, 1], p[:, 0] + 1.6], axis=1)
            n2 = np.stack([n[:, 2], n[:, 1], n[:, 0]], axis=1)
            m.add(mat, p2, n2, u, i.reshape(-1, 3)[:, ::-1].reshape(-1))
    for x in (0.6, length - 0.6):
        m.box("M_Albedo_MetalSombre", (x, 0.0, 0.42), (0.3, 1.2, 0.85))
    return m


def build_all() -> list[Mesh]:
    meshes = [rocket(k) for k in ROCKETS]
    meshes += [launch_pad(), erector(), hopper(), conveyor_segment(), conveyor_support(), silo(),
               station_capsule(), station_capsule("SM_Module_Capsule", door=True), hall(), garage(), tunnel()]
    return meshes


def build(out_dir: str) -> dict:
    mesh_dir = os.path.join(out_dir, "meshes")
    tex_dir = os.path.join(out_dir, "textures")
    os.makedirs(mesh_dir, exist_ok=True)
    os.makedirs(tex_dir, exist_ok=True)
    entries = []
    for m in build_all():
        entries.append(write_glb(m, os.path.join(mesh_dir, m.name + ".glb")))
    textures = {
        "T_FeuilleDoree_N.png": tex_gold_foil(),
        "T_Aureole_Souffle.png": tex_halo(),
        "T_Logo_Albedo.png": tex_logo(),
    }
    tex_entries = []
    for name, img in textures.items():
        p = os.path.join(tex_dir, name)
        write_png(p, img)
        tex_entries.append({"fichier": os.path.relpath(p, ROOT).replace(os.sep, "/"), "octets": os.path.getsize(p)})
    for e in entries + tex_entries:
        with open(os.path.join(ROOT, e["fichier"]), "rb") as f:
            e["sha256"] = hashlib.sha256(f.read()).hexdigest()
    manifest = {
        "_note": "Écrit par tools/hubart/make_meshes.py (lot E0-21), ne pas éditer. Création originale du projet, générée par script, sans modèle ni texture externe.",
        "version": VERSION,
        "licence": "projet",
        "police_du_logo": "Inter Bold (SIL Open Font License 1.1), rendue dans l'image du logo ; repli DejaVu Sans Bold",
        "maillages": entries,
        "textures": tex_entries,
    }
    with open(os.path.join(out_dir, "manifest.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
        f.write("\n")
    return manifest


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--verifier", action="store_true", help="refait tout dans un dossier temporaire et compare")
    args = ap.parse_args()
    if args.verifier:
        import tempfile

        with open(os.path.join(OUT, "manifest.json"), encoding="utf-8") as f:
            ref = json.load(f)
        with tempfile.TemporaryDirectory() as tmp:
            global ROOT
            saved = ROOT
            ROOT = tmp
            try:
                new = build(os.path.join(tmp, "art", "hub"))
            finally:
                ROOT = saved
        a = {e["fichier"]: e["sha256"] for e in ref["maillages"] + ref["textures"]}
        b = {e["fichier"]: e["sha256"] for e in new["maillages"] + new["textures"]}
        if a != b:
            print("art/hub/ n'est pas à jour : relancer python -I tools/hubart/make_meshes.py")
            return 1
        print(f"art/hub/ à jour ({len(a)} fichiers)")
        return 0
    m = build(OUT)
    for e in m["maillages"]:
        print(f"{e['fichier']}: {e['triangles']} triangles, {e['taille_m']} m, {e['octets'] / 1024:.0f} Kio")
    for e in m["textures"]:
        print(f"{e['fichier']}: {e['octets'] / 1024:.0f} Kio")
    return 0


if __name__ == "__main__":
    sys.exit(main())
