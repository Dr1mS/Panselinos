"""Crée la carte /Game/Maps/Moon_POC : Lune entière via Cesium, origine sur le site d'Apollo 11.

Lancement (sans ouvrir l'éditeur) :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script=C:/Dev/Panselinos/tools/create_moon_map.py -unattended -nullrhi

Le terrain ne s'affiche qu'une fois le projet connecté à Cesium ion (panneau Cesium de l'éditeur)
et l'asset « Cesium Moon » (ex-« Cesium Moon Terrain ») ajouté au compte depuis l'Asset Depot.
"""

import sys

import unreal

# Arguments facultatifs : <chemin de carte> <classe de mode de jeu>
#   ex. -script="create_moon_map.py /Game/Maps/Apollo11_Balade /Script/PanselinosPOC.PanGameMode"
MAP_PATH = sys.argv[1] if len(sys.argv) > 1 else "/Game/Maps/Moon_POC"
GAME_MODE_CLASS = sys.argv[2] if len(sys.argv) > 2 else None
MOON_ELLIPSOID = "/CesiumForUnreal/Ellipsoids/IAU2015_Moon.IAU2015_Moon"
CESIUM_MOON_ION_ASSET_ID = 2684829
FLOATING_GAME_MODE = "/CesiumForUnreal/FloatingGameMode.FloatingGameMode_C"

# Étage de descente d'Apollo 11 (coordonnées LROC, à revérifier au critère T2).
APOLLO11_LAT = 0.67416
APOLLO11_LON = 23.47314
# Le site est environ 1,9 km sous la sphère de référence de 1 737,4 km : l'origine
# Unreal est placée près du sol pour que la précision maximale soit là où l'on marche.
ORIGIN_HEIGHT_M = -1900.0


def log(msg):
    unreal.log("[create_moon_map] " + msg)


def main():
    level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        log("La carte existe déjà, elle est remplacée.")
        unreal.EditorAssetLibrary.delete_asset(MAP_PATH)

    if not level_subsystem.new_level(MAP_PATH):
        raise RuntimeError("Impossible de créer " + MAP_PATH)

    # Georeference : ellipsoïde lunaire IAU2015, origine sur Apollo 11.
    ellipsoid = unreal.load_asset(MOON_ELLIPSOID)
    if ellipsoid is None:
        raise RuntimeError("Ellipsoïde introuvable : " + MOON_ELLIPSOID)

    georef = actors.spawn_actor_from_class(unreal.CesiumGeoreference, unreal.Vector(0, 0, 0))
    georef.set_actor_label("Georeference_Lune")
    # Tag cherché par ACesiumGeoreference::GetDefaultGeoreference : sans lui, Cesium crée une
    # seconde georeference (Terre, WGS84) pour les acteurs qui la demandent, dont notre gravité.
    georef.tags = ["DEFAULT_GEOREFERENCE"]
    # Les setters C++ de Cesium ne sont pas tous exposés à Python : on passe par les
    # propriétés, ce qui déclenche aussi PostEditChangeProperty.
    georef.set_editor_property("ellipsoid", ellipsoid)
    georef.set_editor_property("origin_latitude", APOLLO11_LAT)
    georef.set_editor_property("origin_longitude", APOLLO11_LON)
    georef.set_editor_property("origin_height", ORIGIN_HEIGHT_M)

    # Terrain : Cesium Moon depuis Cesium ion.
    tileset = actors.spawn_actor_from_class(unreal.Cesium3DTileset, unreal.Vector(0, 0, 0))
    tileset.set_actor_label("Lune_CesiumMoon")
    tileset.set_editor_property("tileset_source", unreal.TilesetSource.FROM_CESIUM_ION)
    tileset.set_editor_property("ion_asset_id", CESIUM_MOON_ION_ASSET_ID)
    tileset.set_editor_property("georeference", georef)

    # Soleil : lumière directionnelle rasante (lumière dure, ciel noir, pas d'atmosphère).
    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 0),
                                        unreal.Rotator(0, -15, 40))
    sun.set_actor_label("Soleil")
    sun_comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sun_comp.set_editor_property("intensity", 10.0)
    sun_comp.set_editor_property("atmosphere_sun_light", False)

    # Pion de vol libre de Cesium (gère les grandes distances) pour l'étape 2.
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    # Recommandé par Cesium : les acteurs très loin de l'origine ne doivent pas être détruits.
    world.get_world_settings().set_editor_property("enable_world_bounds_checks", False)

    game_mode = unreal.load_class(None, GAME_MODE_CLASS) if GAME_MODE_CLASS else unreal.load_object(None, FLOATING_GAME_MODE)
    if game_mode is not None:
        world.get_world_settings().set_editor_property("default_game_mode", game_mode)
    else:
        log("FloatingGameMode introuvable, mode de jeu par défaut conservé.")

    if not level_subsystem.save_current_level():
        raise RuntimeError("Échec de la sauvegarde de " + MAP_PATH)
    log("Carte créée : " + MAP_PATH)


main()
