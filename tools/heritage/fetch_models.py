"""Télécharge les modèles 3D NASA du lot E0-8 et vérifie leur empreinte (étape PC, vague 3).

Usage (Python 3.8+, bibliothèque standard seulement, accès Internet nécessaire) :
  python tools/heritage/fetch_models.py

Lit art/heritage/manifest.json, télécharge chaque modèle au commit figé depuis GitHub, vérifie
taille et SHA-256, et l'écrit dans data/heritage/ (dossier ignoré par git, comme le relief NASA).
Rien n'est importé dans Unreal ici : l'import (et la retouche décrite dans « notes ») est fait
au PC par le fil POC.
"""

import hashlib
import json
import os
import sys
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
MANIFEST = os.path.join(ROOT, "art", "heritage", "manifest.json")
OUT = os.path.join(ROOT, "data", "heritage")


def raw_url(repo, commit, path):
    owner_repo = repo.rstrip("/").split("github.com/")[1]
    return "https://raw.githubusercontent.com/%s/%s/%s" % (owner_repo, commit, urllib.parse.quote(path))


def main():
    with open(MANIFEST, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    os.makedirs(OUT, exist_ok=True)
    failures = 0
    for key, m in manifest["models"].items():
        url = raw_url(m["source_repo"], m["commit"], m["path"])
        dest = os.path.join(OUT, key + os.path.splitext(m["path"])[1])
        try:
            with urllib.request.urlopen(url, timeout=120) as r:
                blob = r.read()
        except Exception as e:  # réseau, pare-feu, URL déplacée
            print("ÉCHEC %s : %s\n  poser le fichier à la main : %s -> %s" % (key, e, url, dest))
            failures += 1
            continue
        digest = hashlib.sha256(blob).hexdigest()
        if len(blob) != m["bytes"] or digest != m["sha256"]:
            print("ÉCHEC %s : empreinte inattendue (%d octets, %s)" % (key, len(blob), digest))
            failures += 1
            continue
        with open(dest, "wb") as f:
            f.write(blob)
        print("OK %s -> %s (%d octets). Licence : %s" % (key, os.path.relpath(dest, ROOT), len(blob), m["license"][:120] + "…"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
