"""Intègre le lot E0-3 (outils, réserve, dépôt) : matériau du faisceau du dépôt.

Lancement (éditeur fermé), sur le PC, par le fil POC :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script="C:/Dev/Panselinos/tools/cleaningtools/cleaningtools_integrate.py" -unattended

Crée ou remplace /Game/CleaningTools/M_PanDepotBeam : matériau non éclairé,
additif, émissif ambré, à deux faces, sans ombre (Proposition : couleur des
balises de chantier, lisible sur le régolithe gris et le ciel noir). Le faisceau
s'estompe vers le haut pour ne pas finir en bâton coupé net.
Ne touche à aucune carte : APanDepotActor est posé par E0-12 (voir INTEGRATION.md).
"""

import unreal

DEST = "/Game/CleaningTools"
NAME = "M_PanDepotBeam"

mel = unreal.MaterialEditingLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[cleaningtools_integrate] " + msg)


def new_material():
    path = DEST + "/" + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = assets.create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("two_sided", True)
    return mat


def connect(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("Connexion impossible : %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def build():
    mat = new_material()

    # Couleur ambrée × intensité (paramètres, réglables par instance).
    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, 0)
    color.set_editor_property("parameter_name", "Couleur")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.62, 0.18, 1.0))
    intensity = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 200)
    intensity.set_editor_property("parameter_name", "Intensite")
    intensity.set_editor_property("default_value", 8.0)

    # Fondu vertical : la coordonnée V du cylindre de base va de 0 (haut) à 1 (bas).
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 400)
    mask_v = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1100, 400)
    mask_v.set_editor_property("r", False)
    mask_v.set_editor_property("g", True)
    fade = mel.create_material_expression(mat, unreal.MaterialExpressionPower, -900, 400)
    exponent = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -1100, 550)
    exponent.set_editor_property("r", 1.5)
    connect(uv, "", mask_v, "")
    connect(mask_v, "", fade, "Base")
    connect(exponent, "", fade, "Exp")

    mul_a = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -600, 100)
    connect(color, "", mul_a, "A")
    connect(intensity, "", mul_a, "B")
    mul_b = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 200)
    connect(mul_a, "", mul_b, "A")
    connect(fade, "", mul_b, "B")
    mel.connect_material_property(mul_b, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("créé : %s/%s" % (DEST, NAME))


build()
