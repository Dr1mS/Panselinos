"""Pansélinos, lot E0-9 : importe les sons de l'ère 0 dans le projet Unreal.

Lancement (éditeur fermé), par le fil POC en vague 3 :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script="C:/Dev/Panselinos/tools/audio/audio_integrate.py" -unattended

Lit art/audio/manifest.json (écrit par tools/audio/regenerer.py) : seuls les
fichiers du manifeste, donc avec une licence, sont importés.
  sfx/<nom>.wav  -> /Game/Audio/Ere0/<nom>
  voix/<cle>.wav -> /Game/Audio/Ere0/Voix/<cle>
Les sons marqués « boucle » sont importés en boucle. Les niveaux sont déjà
normalisés dans les fichiers (sonie par catégorie) : aucun volume n'est réglé ici.
Un asset de /Game/Audio/Ere0 qui n'est plus au manifeste est supprimé.
"""

import json
import os

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ART = os.path.join(ROOT, "art", "audio")
DEST = "/Game/Audio/Ere0"

eal = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[audio_integrate] " + msg)


def destination(rel):
    folder, name = rel.split("/", 1)
    base = os.path.splitext(name)[0]
    return (DEST + "/Voix" if folder == "voix" else DEST), base


def main():
    with open(os.path.join(ART, "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    tasks = []
    wanted = set()
    loops = set()
    for e in manifest["fichiers"]:
        dest, name = destination(e["fichier"])
        wanted.add(dest + "/" + name)
        if e.get("boucle"):
            loops.add(dest + "/" + name)
        task = unreal.AssetImportTask()
        task.filename = os.path.join(ART, e["fichier"])
        task.destination_path = dest
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    imported = 0
    for path in sorted(wanted):
        sound = eal.load_asset(path)
        if sound is None:
            unreal.log_error("[audio_integrate] import raté : " + path)
            continue
        sound.set_editor_property("looping", path in loops)
        eal.save_loaded_asset(sound)
        imported += 1

    removed = 0
    for path in eal.list_assets(DEST, recursive=True, include_folder=False):
        package = path.split(".")[0]
        if package not in wanted:
            eal.delete_asset(package)
            removed += 1
    log(f"{imported} sons importés dans {DEST} ({len(loops)} boucles), {removed} retirés, "
        f"{manifest['total_octets'] / 1e6:.2f} Mo de sources")


main()
