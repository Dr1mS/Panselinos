"""E0-12 : crée la carte de la tranche verticale de l'ère 0, /Game/Maps/VS_Ere0.

Copie de la balade d'Apollo 11 (georeference lunaire avec le tag DEFAULT_GEOREFERENCE, tileset
Cesium avec M_Regolith), plus :
- le site patrimonial d'Apollo 11 (APanHeritageSiteActor, lot E0-8 : il se pose seul d'après la
  georeference) ;
- le dépôt (APanDepotActor, lot E0-3) à 150 m à l'est de l'étage de descente, hors de la zone de
  75 m et du rayon calme de 125 m (Proposition du lot E0-3), au sol mesuré par le banc réseau.

Lancement (éditeur fermé) :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script="C:/Dev/Panselinos/tools/slice/make_vs_ere0.py" -unattended
"""

import math

import unreal

SOURCE = "/Game/Maps/Apollo11_Balade"
TARGET = "/Game/Maps/VS_Ere0"
MOON_RADIUS_M = 1737400.0
LM_LAT, LM_LON = 0.67416, 23.47314
DEPOT_EAST_M = 150.0
GROUND_H_M = 593.6  # hauteur Cesium du sol à 100-150 m à l'est du module (banc réseau C, colonne sol_local_h_m)


def log(msg):
    unreal.log_warning("[VS_Ere0] " + msg)


def main():
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(TARGET):
        assets.delete_asset(TARGET)
    if not assets.duplicate_asset(SOURCE, TARGET):
        raise RuntimeError("Copie impossible : " + SOURCE)
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not level.load_level(TARGET):
        raise RuntimeError("Carte introuvable : " + TARGET)

    georef = None
    for a in actors.get_all_level_actors():
        if isinstance(a, unreal.CesiumGeoreference) and "DEFAULT_GEOREFERENCE" in [str(t) for t in a.tags]:
            georef = a
    if georef is None:
        raise RuntimeError("Pas de georeference lunaire marquée DEFAULT_GEOREFERENCE dans " + SOURCE)

    site = actors.spawn_actor_from_class(unreal.PanHeritageSiteActor, unreal.Vector(0, 0, 0))
    site.set_actor_label("Site_Apollo11")

    lon = LM_LON + math.degrees(DEPOT_EAST_M / (MOON_RADIUS_M * math.cos(math.radians(LM_LAT))))
    where = georef.transform_longitude_latitude_height_position_to_unreal(unreal.Vector(lon, LM_LAT, GROUND_H_M))
    depot = actors.spawn_actor_from_class(unreal.PanDepotActor, where)
    depot.set_actor_label("Depot_Tranquillite")
    log("dépôt à %.6f° E, %.1f m (Unreal %s)" % (lon, GROUND_H_M, where))

    level.save_current_level()
    log("carte enregistrée : " + TARGET)


main()
