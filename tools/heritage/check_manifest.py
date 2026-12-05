"""Vérifie le manifeste des modèles 3D du lot E0-8 (art/heritage/manifest.json).

Usage : python -I tools/heritage/check_manifest.py

- chaque modèle cité par PanselinosPOC/Data/Heritage/apollo11.json est au manifeste ;
- chaque modèle du manifeste a son crédit, sa licence, la date de vérification de la licence,
  un commit figé et un SHA-256 (GDD §7.3 : licence notée avant tout import) ;
- chaque objet sans modèle est listé dans « not_found » (rien n'est oublié).
"""

import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
MANIFEST = os.path.join(ROOT, "art", "heritage", "manifest.json")
DATA = os.path.join(ROOT, "PanselinosPOC", "Data", "Heritage", "apollo11.json")


def main():
    with open(MANIFEST, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    with open(DATA, "r", encoding="utf-8") as f:
        data = json.load(f)
    errors = []
    models = manifest.get("models", {})
    for key, m in models.items():
        for field in ("credit", "license", "license_checked", "source_repo", "commit", "path", "sha256", "bytes", "used_for"):
            if not m.get(field):
                errors.append("modèle %s : champ « %s » manquant" % (key, field))
        if m.get("sha256") and not re.fullmatch(r"[0-9a-f]{64}", m["sha256"]):
            errors.append("modèle %s : SHA-256 invalide" % key)
        if m.get("commit") and not re.fullmatch(r"[0-9a-f]{40}", m["commit"]):
            errors.append("modèle %s : commit non figé" % key)
    without = set(manifest.get("not_found", {}).get("objects", []))
    for o in data["objects"]:
        model = o.get("model")
        if model:
            if model not in models:
                errors.append("objet %s : modèle %s absent du manifeste" % (o["key"], model))
            elif o["key"] not in models[model]["used_for"]:
                errors.append("objet %s : absent de used_for du modèle %s" % (o["key"], model))
        elif o["placeholder"] and o["key"] not in without:
            errors.append("objet %s : ni modèle ni entrée dans not_found" % o["key"])
    if errors:
        for e in errors:
            print("ÉCHEC manifeste : " + e)
        return 1
    print("OK : manifeste des modèles (%d modèle(s), %d objet(s) sans modèle NASA)" % (len(models), len(without)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
