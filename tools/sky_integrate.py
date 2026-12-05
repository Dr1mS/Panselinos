"""Intègre le lot ciel (C) : texture de la Terre et matériaux M_PanStars, M_PanEarth, M_PanSun.

Prérequis : python art/sky/fetch_sky_data.py puis python art/sky/make_star_catalog.py (le
catalogue d'étoiles est compilé en C++, seule la texture de la Terre passe par l'éditeur).

Lancement (éditeur fermé) :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script="C:/Dev/Panselinos/tools/sky_integrate.py" -unattended

Crée ou remplace sous /Game/Sky : Textures/T_EarthBlueMarble, M_PanStars, M_PanEarth, M_PanSun.
Ne touche à aucune carte : APanSky est créé en C++ par le mode de jeu (voir le README du lot).
"""

import os

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EARTH_IMAGE = os.path.join(ROOT, "art", "sky", "source", "earth_blue_marble_2048.jpg")
HLSL_DIR = os.path.join(ROOT, "tools", "sky")
DEST = "/Game/Sky"

mel = unreal.MaterialEditingLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[sky_integrate] " + msg)


def import_earth_texture():
    if not os.path.exists(EARTH_IMAGE):
        unreal.log_warning("[sky_integrate] %s absent : Terre blanche en attendant (lancer art/sky/fetch_sky_data.py)" % EARTH_IMAGE)
        return unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    task = unreal.AssetImportTask()
    task.filename = EARTH_IMAGE
    task.destination_path = DEST + "/Textures"
    task.destination_name = "T_EarthBlueMarble"
    task.automated = True
    task.replace_existing = True
    task.save = False
    assets.import_asset_tasks([task])
    tex = unreal.load_asset(DEST + "/Textures/T_EarthBlueMarble")
    if tex is None:
        raise RuntimeError("Import raté : " + EARTH_IMAGE)
    tex.set_editor_property("srgb", True)
    # Image source 1920×960 : étirée en puissance de deux pour avoir des mips (Terre de ~40 px à l'écran).
    tex.set_editor_property("power_of_two_mode", unreal.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    # Équirectangulaire : boucle en longitude, pas en latitude.
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def new_material(name):
    path = DEST + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = assets.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    return mat


class Graph:
    def __init__(self, mat):
        self.mat = mat
        self.y = 0

    def node(self, cls, x=-900):
        self.y += 100
        return mel.create_material_expression(self.mat, cls, x, self.y)

    def connect(self, a, a_out, b, b_in):
        if not mel.connect_material_expressions(a, a_out, b, b_in):
            raise RuntimeError("Connexion impossible : %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))

    def scalar(self, name, value):
        p = self.node(unreal.MaterialExpressionScalarParameter)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", value)
        return p

    def rgb(self, source, out=""):
        m = self.node(unreal.MaterialExpressionComponentMask, -600)
        for c, on in (("r", True), ("g", True), ("b", True), ("a", False)):
            m.set_editor_property(c, on)
        self.connect(source, out, m, "")
        return m

    def custom(self, hlsl_file, description, input_names):
        c = mel.create_material_expression(self.mat, unreal.MaterialExpressionCustom, -300, 0)
        with open(os.path.join(HLSL_DIR, hlsl_file), encoding="utf-8") as f:
            c.set_editor_property("code", f.read())
        c.set_editor_property("description", description)
        c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        inputs = []
        for n in input_names:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            inputs.append(ci)
        c.set_editor_property("inputs", inputs)
        return c


def finish(mat, custom_or_node):
    mel.connect_material_property(custom_or_node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(mat.get_path_name() + " créé")


def make_stars():
    mat = new_material("M_PanStars")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("two_sided", True)
    g = Graph(mat)
    c = g.custom("stars.hlsl", "PanStars", ["UV0", "Mag", "VColor", "LimitingMagnitude", "FadeMagnitudes", "Gain",
                                             "Compression", "MaxBrightness", "Saturation", "Exposure"])
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate)
    uv0.set_editor_property("coordinate_index", 0)
    g.connect(uv0, "", c, "UV0")
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate)
    uv1.set_editor_property("coordinate_index", 1)
    mag = g.node(unreal.MaterialExpressionComponentMask, -600)
    for ch, on in (("r", True), ("g", False), ("b", False), ("a", False)):
        mag.set_editor_property(ch, on)
    g.connect(uv1, "", mag, "")
    g.connect(mag, "", c, "Mag")
    g.connect(g.node(unreal.MaterialExpressionVertexColor), "", c, "VColor")
    for name, value in (("LimitingMagnitude", -5.0), ("FadeMagnitudes", 1.0), ("Gain", 0.6),
                        ("Compression", 0.5), ("MaxBrightness", 12.0), ("Saturation", 0.5)):
        g.connect(g.scalar(name, value), "", c, name)
    g.connect(g.node(unreal.MaterialExpressionEyeAdaptation), "", c, "Exposure")
    finish(mat, c)


def make_earth(texture):
    mat = new_material("M_PanEarth")
    g = Graph(mat)
    c = g.custom("earth.hlsl", "PanEarth", ["LocalNormal", "WorldNormal", "CameraVec", "SunDir", "SunLux",
                                             "AlbedoScale", "LocalYSign", "EarthTex"])
    normal = g.node(unreal.MaterialExpressionVertexNormalWS)
    g.connect(normal, "", c, "WorldNormal")
    to_local = g.node(unreal.MaterialExpressionTransform, -600)
    to_local.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    to_local.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    g.connect(g.node(unreal.MaterialExpressionVertexNormalWS), "", to_local, "")
    g.connect(to_local, "", c, "LocalNormal")
    g.connect(g.node(unreal.MaterialExpressionCameraVectorWS), "", c, "CameraVec")
    sun = g.node(unreal.MaterialExpressionVectorParameter)
    sun.set_editor_property("parameter_name", "SunDirection")
    sun.set_editor_property("default_value", unreal.LinearColor(0, 0, 1, 0))
    g.connect(g.rgb(sun), "", c, "SunDir")
    g.connect(g.scalar("SunIlluminance", 10.0), "", c, "SunLux")
    g.connect(g.scalar("AlbedoScale", 2.0), "", c, "AlbedoScale")
    g.connect(g.scalar("LocalYSign", -1.0), "", c, "LocalYSign")
    tex = g.node(unreal.MaterialExpressionTextureObjectParameter)
    tex.set_editor_property("parameter_name", "EarthTexture")
    tex.set_editor_property("texture", texture)
    g.connect(tex, "", c, "EarthTex")
    finish(mat, c)


def make_sun():
    mat = new_material("M_PanSun")
    g = Graph(mat)
    lum = g.scalar("Luminance", 1.0e5)
    finish(mat, lum)


def main():
    texture = import_earth_texture()
    log("texture de la Terre : " + texture.get_path_name())
    make_stars()
    make_earth(texture)
    make_sun()


main()
