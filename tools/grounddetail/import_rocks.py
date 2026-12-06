"""Import des maillages de cailloux et de blocs dans Unreal (lot « sol proche », chantier 1).

À lancer dans l'éditeur (Outils > Exécuter un script Python, ou -ExecutePythonScript),
après avoir généré les OBJ :
  build/grounddetail/export_rocks <dossier>        (Windows : Release\\export_rocks.exe)

Crée /Game/GroundDetail/Rocks/SM_Caillou_00..11 (sans Nanite : 320 triangles, des
milliers d'instances) et SM_Bloc_00..11 (Nanite activé : 5 120 triangles). Les OBJ sont
en mètres, z vers le haut. Unreal lit l'OBJ en centimètres : un caillou importé fait
donc 1 cm de diamètre ; la colle applique l'échelle 100 × diamètre par instance (voir
INTEGRATION.md), ce qui évite de dépendre des options d'import d'Interchange.

NON TESTÉ dans l'éditeur depuis le cloud : à vérifier par le fil POC (voir INTEGRATION.md).

Usage dans l'éditeur :
  import importlib, sys; sys.argv = ["", "C:/chemin/vers/obj"]; exec(open(".../import_rocks.py").read())
"""
import glob
import os
import sys

import unreal

DEST = "/Game/GroundDetail/Rocks"


def import_obj(path):
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = DEST
    task.destination_name = os.path.splitext(os.path.basename(path))[0]
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return task.destination_name


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(unreal.Paths.project_dir(), "..", "build", "grounddetail", "rocks")
    files = sorted(glob.glob(os.path.join(src, "SM_*.obj")))
    if not files:
        unreal.log_error("aucun SM_*.obj dans %s : lancer export_rocks d'abord" % src)
        return
    for f in files:
        name = import_obj(f)
        mesh = unreal.EditorAssetLibrary.load_asset("%s/%s" % (DEST, name))
        if mesh is None:
            unreal.log_error("import raté : %s" % f)
            continue
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", name.startswith("SM_Bloc"))
        mesh.set_editor_property("nanite_settings", nanite)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        unreal.log("importé %s (Nanite %s)" % (name, "oui" if name.startswith("SM_Bloc") else "non"))
    unreal.log("Échelle : maillages de 1 cm de diamètre ; échelle d'instance = 100 x diamètre en m.")


main()
