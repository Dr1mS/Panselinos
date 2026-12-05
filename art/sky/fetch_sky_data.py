"""Télécharge les deux jeux de données du ciel (domaine public, accord de l'utilisateur du 2026-12-05).

Usage (Python 3.8+, bibliothèque standard seulement, accès Internet nécessaire) :
  python art/sky/fetch_sky_data.py
puis :
  python art/sky/make_star_catalog.py

Fichiers écrits dans art/sky/source/ (à versionner) :
  bsc5_catalog.gz            Yale Bright Star Catalogue, 5e éd. révisée (CDS V/50, ~0,6 Mo)
  earth_blue_marble_2048.jpg NASA Blue Marble « Land Surface, Ocean Color, Sea Ice and Clouds »
                             (Visible Earth n° 57735, 2048×1024, ~1 Mo). Crédit : NASA Goddard
                             Space Flight Center, image de Reto Stöckli.
  manifest.json              URL, taille et SHA-256 de chaque fichier téléchargé.

Si un site refuse (pare-feu, URL déplacée), le script dit quel fichier poser à la main et où.
"""

import hashlib
import json
import os
import sys

import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "source")

FILES = [
    {
        "name": "bsc5_catalog.gz",
        "urls": [
            "https://cdsarc.cds.unistra.fr/ftp/V/50/catalog.gz",
            "https://cdsarc.u-strasbg.fr/ftp/V/50/catalog.gz",
            # Miroir du même fichier (format identique, vérifié le 2026-12-05 : CDS répondait 404).
            "http://tdc-www.harvard.edu/catalogs/ybsc5.gz",
        ],
        "magic": b"\x1f\x8b",
        "min_bytes": 200_000,
        "page": "https://cdsarc.cds.unistra.fr/viz-bin/cat/V/50",
        "credit": "Hoffleit & Warren, Bright Star Catalogue 5th Revised Ed., Yale 1991 (CDS V/50)",
    },
    {
        "name": "earth_blue_marble_2048.jpg",
        "urls": [
            "https://eoimages.gsfc.nasa.gov/images/imagerecords/57000/57735/land_ocean_ice_cloud_2048.jpg",
            "https://visibleearth.nasa.gov/images/57735/the-blue-marble-land-surface-ocean-color-sea-ice-and-clouds/57735l",
            # Repli (eoimages.gsfc.nasa.gov injoignable depuis le PC le 2026-12-05) : même image NASA
            # sur Wikimedia Commons, vignette 1920×960 (étirée en 2048×1024 à l'import).
            "https://upload.wikimedia.org/wikipedia/commons/thumb/6/6b/Land_ocean_ice_cloud_hires.jpg/1920px-Land_ocean_ice_cloud_hires.jpg",
        ],
        "magic": b"\xff\xd8",
        "min_bytes": 200_000,
        "page": "https://visibleearth.nasa.gov/images/57735/the-blue-marble-land-surface-ocean-color-sea-ice-and-clouds",
        "credit": "NASA Goddard Space Flight Center, Image by Reto Stockli (Blue Marble, Visible Earth 57735)",
    },
]


def download(url):
    req = urllib.request.Request(url, headers={"User-Agent": "panselinos-sky-fetch/1.0"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def main():
    os.makedirs(OUT, exist_ok=True)
    manifest_path = os.path.join(OUT, "manifest.json")
    manifest = {}
    if os.path.exists(manifest_path):
        with open(manifest_path, encoding="utf-8") as f:
            manifest = json.load(f)
    failures = 0
    for spec in FILES:
        dest = os.path.join(OUT, spec["name"])
        data = None
        used = None
        if os.path.exists(dest):
            with open(dest, "rb") as f:
                data = f.read()
            used = manifest.get(spec["name"], {}).get("url", "fichier déjà présent")
            print("%s : déjà présent (%d octets)" % (spec["name"], len(data)))
        else:
            for url in spec["urls"]:
                try:
                    candidate = download(url)
                except Exception as e:  # noqa: BLE001 - on essaie l'URL suivante
                    print("  %s : échec (%s)" % (url, e))
                    continue
                if not candidate.startswith(spec["magic"]) or len(candidate) < spec["min_bytes"]:
                    print("  %s : contenu inattendu (%d octets), ignoré" % (url, len(candidate)))
                    continue
                data, used = candidate, url
                with open(dest, "wb") as f:
                    f.write(data)
                print("%s : téléchargé depuis %s (%d octets)" % (spec["name"], url, len(data)))
                break
        if data is None:
            failures += 1
            print("ÉCHEC %s : le télécharger à la main depuis %s et le poser sous %s" % (spec["name"], spec["page"], dest))
            continue
        manifest[spec["name"]] = {
            "url": used,
            "bytes": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
            "credit": spec["credit"],
            "license": "domaine public (U.S. Government Works / NASA)",
        }
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False)
    if failures:
        sys.exit(1)
    print("OK. Étape suivante : python art/sky/make_star_catalog.py")


if __name__ == "__main__":
    main()
