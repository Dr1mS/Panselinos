"""Convertit les images PPM de apercu_cleanfeel en PNG : python3 -I tools/cleanfeel/apercu_png.py <dossier>."""
import pathlib
import sys

from PIL import Image

for ppm in sorted(pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".").glob("creuse_*.ppm")):
    Image.open(ppm).save(ppm.with_suffix(".png"))
    print("écrit", ppm.with_suffix(".png"))
