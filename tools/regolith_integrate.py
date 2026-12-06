"""Intègre le lot régolithe dans le projet : textures, MPC_Lune, matériau M_Regolith, tileset.

Lancement (éditeur fermé) :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script="C:/Dev/Panselinos/tools/regolith_integrate.py /Game/Maps/Apollo11_Balade" -unattended

Suit tools/regolith/README.md (lot A). Ajout du POC : au-delà de ~1,5 km, la couleur de base
vient de l'imagerie Cesium (paramètres glTF « baseColorTexture » et « baseColorFactor »,
que Cesium remplit sur toute instance du matériau), pour garder les mers et hautes terres réelles.
"""

import os
import struct
import sys
import tempfile
import zlib

import unreal

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "cleanfeel"))
import cleanfeel_integrate as cf  # noqa: E402  creusé du nettoyage (PR 15)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "art", "regolith")
DEST = "/Game/Regolith"
MAPS = sys.argv[1:] or ["/Game/Maps/Apollo11_Balade"]
CODE_FILE = os.path.join(ROOT, "tools", "regolith", "custom_node_code.hlsl")
# Luminance linéaire moyenne de l'imagerie Cesium Moon autour d'Apollo 11 (réglée par captures :
# même luminosité moyenne avec Regolith_CesiumWeight à 0 et à 1 ; 0,012 donne +2 % au survol à 1 km).
CESIUM_REFERENCE = float(os.environ.get("PAN_CESIUM_REFERENCE", "0.0125"))

mel = unreal.MaterialEditingLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[regolith_integrate] " + msg)


def import_texture(name, normal):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(ART, name + ".png")
    task.destination_path = DEST + "/Textures"
    task.automated = True
    task.replace_existing = True
    task.save = False
    assets.import_asset_tasks([task])
    tex = unreal.load_asset(DEST + "/Textures/" + name)
    if tex is None:
        raise RuntimeError("Import raté : " + name)
    tex.set_editor_property("srgb", False)
    if normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def make_clean_mask_texture(name="T_CleanMask"):
    """Texture du masque de propreté autour du joueur (rendu E0-2) : 1600 × 1600 en niveaux de gris
    8 bits non compressés, sans mips, écrite à l'exécution par APanCleaningNet. T_CleanMask : fenêtre
    proche (64 × 64 m à 4 cm) ; T_CleanMaskFar : fenêtre lointaine (320 × 320 m à 20 cm)."""
    size = 1600
    path = os.path.join(tempfile.gettempdir(), name + ".png")
    raw = b"".join(b"\x00" + bytes(size) for _ in range(size))
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    assets.import_asset_tasks([task])
    tex = unreal.load_asset(DEST + "/" + name)
    if tex is None:
        raise RuntimeError("Import raté : " + name)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("never_stream", True)
    # Bilinéaire : le texel porte une couverture (0..255), le bord des traces reste lisse.
    tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def make_mpc():
    path = DEST + "/MPC_Lune"
    # Réutilisé s'il existe : il est référencé par le matériau et la carte, on ne peut pas le supprimer.
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mpc = unreal.load_asset(path)
    else:
        mpc = assets.create_asset("MPC_Lune", DEST, unreal.MaterialParameterCollection,
                                  unreal.MaterialParameterCollectionFactoryNew())

    def scalar(name, value):
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", value)
        return p

    def vector(name):
        v = unreal.CollectionVectorParameter()
        v.set_editor_property("parameter_name", name)
        v.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
        return v

    # PatchCenter / MoonCenter / PatchActive : enfoncement du terrain Cesium sous le patch local.
    mpc.set_editor_property("vector_parameters", [vector("SunDirection"), vector("PatchCenter"), vector("MoonCenter"),
                                                   # Masque de propreté (PROVISOIRE) : repère de la fenêtre, voir APanCleaningNet.
                                                   vector("CleanMaskHi"), vector("CleanMaskLo"),
                                                   vector("CleanMaskEast"), vector("CleanMaskNorth"),
                                                   # Fenêtre lointaine (E0-2) : traces visibles jusqu'à 160 m.
                                                   vector("CleanFarHi"), vector("CleanFarLo"),
                                                   vector("CleanFarEast"), vector("CleanFarNorth")]
                                                  # Creusé du nettoyage (PR 15) : fenêtre RGBA8 de UPanCleanFeelSubsystem.
                                                  + cf.MPC_VECTORS)
    mpc.set_editor_property("scalar_parameters", [
        scalar("SunIlluminance", 30.0),
        scalar("Regolith_ColorAccent", 0.0),
        scalar("Regolith_CleanDarken", 0.0),
        scalar("Regolith_CleanAlbedo", 0.30),  # fond nettoyé « blanc-gris » (6 décembre 2026)
        scalar("Regolith_MicroShadow", 1.0),   # ombre du micro-relief (PR 17), 0 = coupée
        scalar("Regolith_ShadowFill", 0.02),
        scalar("PatchActive", 0.0),
        # v2 : réglables en jeu par -PanReg_<Nom>=valeur (APanGameMode).
        scalar("Regolith_CesiumWeight", 1.0),
        scalar("Regolith_CesiumReference", CESIUM_REFERENCE),
        scalar("Regolith_AntiTiling", 1.0),
        scalar("Regolith_LowFreqAlbedo", 0.08),
        scalar("Regolith_MesoStrength", 1.0),
        scalar("Regolith_DistanceScale", 1.0),
        scalar("CleanMaskSizeCm", 6400.0),
        scalar("CleanFarSizeCm", 32000.0),
    ] + cf.mpc_scalars(scalar))
    unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    return mpc


def make_material(textures, mpc, clean_mask, clean_far, name="M_Regolith", pebble=False):
    """pebble : variante M_Caillou des cailloux semés (PR 17) : même sol, albédo de roche par instance."""
    path = DEST + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = assets.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("tangent_space_normal", False)
    # Les rochers du patch sont des instances (HISM) : sans ce drapeau, matériau par défaut en jeu.
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    y = [0]

    def node(cls, x=-1400):
        y[0] += 90
        return mel.create_material_expression(mat, cls, x, y[0])

    def connect(a, a_out, b, b_in):
        if not mel.connect_material_expressions(a, a_out, b, b_in):
            raise RuntimeError("Connexion impossible : %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))

    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    with open(CODE_FILE, encoding="utf-8") as f:
        code = f.read()
    names = ["UvwGrain", "UvwRelief", "UvwMacro", "UvwMeso", "UvwTile", "GeoNormal", "CameraVec", "SunDir", "PixelDist", "CesiumColor",
             "GrainNormal", "GrainPack", "ReliefNormal", "ReliefPack", "MareFactor", "ColorAccent",
             "CesiumColorWeight", "CleanMask", "CleanDarken", "ShadowFill", "SunIlluminance",
             "NormalStrength", "OppositionAmplitude", "LunarLambertWeight",
             "CesiumReference", "AntiTiling", "LowFreqAlbedo", "MesoStrength", "DistanceScale", "CleanAlbedo",
             "Horizon0", "Horizon1", "MicroShadow"]
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        inputs.append(ci)
    outs = []
    for n, t in [("RegNormal", unreal.CustomMaterialOutputType.CMOT_FLOAT3),
                 ("RegRoughness", unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                 ("RegSpecular", unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                 ("RegEmissive", unreal.CustomMaterialOutputType.CMOT_FLOAT3)]:
        co = unreal.CustomOutput()
        co.set_editor_property("output_name", n)
        co.set_editor_property("output_type", t)
        outs.append(co)
    custom.set_editor_property("code", code)
    custom.set_editor_property("description", "Regolith")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("inputs", inputs)
    custom.set_editor_property("additional_outputs", outs)
    custom.set_editor_property("include_file_paths", ["/Project/Regolith/Regolith.ush"])

    # Coordonnées : Frac(position absolue × échelle), calculé dans le graphe (précision LWC).
    for name, scale in [("UvwGrain", 0.02), ("UvwRelief", 0.00125), ("UvwMacro", 0.00015625),
                        ("UvwMeso", 0.00001953125), ("UvwTile", 6.103515625e-7)]:
        wp = node(unreal.MaterialExpressionWorldPosition)
        mul = node(unreal.MaterialExpressionMultiply, -1100)
        mul.set_editor_property("const_b", scale)
        frac = node(unreal.MaterialExpressionFrac, -800)
        connect(wp, "", mul, "A")
        connect(mul, "", frac, "")
        connect(frac, "", custom, name)

    connect(node(unreal.MaterialExpressionVertexNormalWS), "", custom, "GeoNormal")
    connect(node(unreal.MaterialExpressionCameraVectorWS), "", custom, "CameraVec")

    def collection(param, rgb=False):
        c = node(unreal.MaterialExpressionCollectionParameter, -1100)
        c.set_editor_property("collection", mpc)
        c.set_editor_property("parameter_name", param)
        if not rgb:
            return c
        m = node(unreal.MaterialExpressionComponentMask, -800)
        m.set_editor_property("r", True)
        m.set_editor_property("g", True)
        m.set_editor_property("b", True)
        m.set_editor_property("a", False)
        connect(c, "", m, "")
        return m

    connect(collection("SunDirection", rgb=True), "", custom, "SunDir")
    connect(collection("Regolith_ColorAccent"), "", custom, "ColorAccent")
    connect(collection("Regolith_CleanDarken"), "", custom, "CleanDarken")
    connect(collection("Regolith_CleanAlbedo"), "", custom, "CleanAlbedo")
    connect(collection("Regolith_ShadowFill"), "", custom, "ShadowFill")
    connect(collection("SunIlluminance"), "", custom, "SunIlluminance")
    for n in ["CesiumReference", "AntiTiling", "LowFreqAlbedo", "MesoStrength", "DistanceScale"]:
        connect(collection("Regolith_" + n), "", custom, n)

    depth = node(unreal.MaterialExpressionPixelDepth)
    depth_m = node(unreal.MaterialExpressionMultiply, -1100)
    depth_m.set_editor_property("const_b", 0.01)
    connect(depth, "", depth_m, "A")
    connect(depth_m, "", custom, "PixelDist")

    # Couleur Cesium (glTF) : texture × facteur, et poids qui passe de 0 à 1 entre 300 m et 1,5 km.
    base_tex = node(unreal.MaterialExpressionTextureSampleParameter2D, -1100)
    base_tex.set_editor_property("parameter_name", "baseColorTexture")
    base_tex.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    base_fac = node(unreal.MaterialExpressionVectorParameter, -1100)
    base_fac.set_editor_property("parameter_name", "baseColorFactor")
    base_fac.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    base_mul = node(unreal.MaterialExpressionMultiply, -800)
    connect(base_tex, "RGB", base_mul, "A")
    connect(base_fac, "", base_mul, "B")
    base_rgb = node(unreal.MaterialExpressionComponentMask, -600)
    base_rgb.set_editor_property("r", True)
    base_rgb.set_editor_property("g", True)
    base_rgb.set_editor_property("b", True)
    base_rgb.set_editor_property("a", False)
    connect(base_mul, "", base_rgb, "")
    connect(base_rgb, "", custom, "CesiumColor")

    # v2 : imagerie appliquée partout en multiplication. Poids = MPC × alpha de couleur de sommet
    # (0 sur le patch local, qui n'a pas d'imagerie) × CesiumMask (0 sur les rochers, via une MID).
    vcol_w = node(unreal.MaterialExpressionVertexColor, -1100)
    w1 = node(unreal.MaterialExpressionMultiply, -800)
    connect(collection("Regolith_CesiumWeight"), "", w1, "A")
    connect(vcol_w, "A", w1, "B")
    mask = node(unreal.MaterialExpressionScalarParameter, -1100)
    mask.set_editor_property("parameter_name", "CesiumMask")
    mask.set_editor_property("default_value", 1.0)
    w2 = node(unreal.MaterialExpressionMultiply, -600)
    connect(w1, "", w2, "A")
    connect(mask, "", w2, "B")
    connect(w2, "", custom, "CesiumColorWeight")

    def tex_object(tex, input_name):
        t = node(unreal.MaterialExpressionTextureObject, -800)
        t.set_editor_property("texture", tex)
        connect(t, "", custom, input_name)

    tex_object(textures["regolith_grain_normal"], "GrainNormal")
    tex_object(textures["regolith_grain_pack"], "GrainPack")
    tex_object(textures["regolith_relief_normal"], "ReliefNormal")
    tex_object(textures["regolith_relief_pack"], "ReliefPack")
    # Ombre du micro-relief (PR 17) : cartes d'horizon du grain (tools/grounddetail/bake_horizon.py).
    tex_object(textures["regolith_grain_horizon0"], "Horizon0")
    tex_object(textures["regolith_grain_horizon1"], "Horizon1")
    connect(collection("Regolith_MicroShadow"), "", custom, "MicroShadow")

    def param(name, value, input_name=None):
        p = node(unreal.MaterialExpressionScalarParameter, -800)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", value)
        connect(p, "", custom, input_name or name)

    param("MareFactor", 1.0)
    param("NormalStrength", 1.0)
    param("OppositionAmplitude", 0.6)
    param("LunarLambertWeight", 1.0)
    # Masque de propreté (rendu E0-2) : deux fenêtres, proche (64 m à 4 cm) et lointaine (320 m à 20 cm).
    # UV = ((P - Hi - Lo)·East, (P - Hi - Lo)·North) / taille. Hi est un multiple de 4 096 cm (exact en
    # flottant) : précision gardée loin de l'origine. La proche l'emporte là où elle couvre le point.
    def window_uv(prefix, size_name):
        wp_m = node(unreal.MaterialExpressionWorldPosition, -1400)
        d1 = node(unreal.MaterialExpressionSubtract, -1250)
        connect(wp_m, "", d1, "A")
        connect(collection(prefix + "Hi", rgb=True), "", d1, "B")
        d2 = node(unreal.MaterialExpressionSubtract, -1100)
        connect(d1, "", d2, "A")
        connect(collection(prefix + "Lo", rgb=True), "", d2, "B")
        du = node(unreal.MaterialExpressionDotProduct, -950)
        connect(d2, "", du, "A")
        connect(collection(prefix + "East", rgb=True), "", du, "B")
        dv = node(unreal.MaterialExpressionDotProduct, -950)
        connect(d2, "", dv, "A")
        connect(collection(prefix + "North", rgb=True), "", dv, "B")
        uv = node(unreal.MaterialExpressionAppendVector, -850)
        connect(du, "", uv, "A")
        connect(dv, "", uv, "B")
        uvn = node(unreal.MaterialExpressionDivide, -750)
        connect(uv, "", uvn, "A")
        connect(collection(size_name), "", uvn, "B")
        return uvn

    def window_sample(texture, uvn):
        sample = node(unreal.MaterialExpressionTextureSample, -650)
        sample.set_editor_property("texture", texture)
        sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        connect(uvn, "", sample, "UVs")
        return sample

    uv_near = window_uv("CleanMask", "CleanMaskSizeCm")
    uv_far = window_uv("CleanFar", "CleanFarSizeCm")
    s_near = window_sample(clean_mask, uv_near)
    s_far = window_sample(clean_far, uv_far)
    inside = node(unreal.MaterialExpressionCustom, -550)
    # Fenêtre proche : la texture bilinéaire donne un bord de ~3 texels (12 cm) ; smoothstep le ramène à
    # ~1 texel sans l'escalier du filtrage au plus proche. Une trace fine (couverture ~0,5) reste visible.
    inside.set_editor_property("code", "if (all(UV > 0.0) && all(UV < 1.0)) return smoothstep(0.08, 0.45, M);\n"
                                       "return all(UV2 > 0.0) && all(UV2 < 1.0) ? M2 : 0.0;")
    inside.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in ["UV", "M", "UV2", "M2"]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    inside.set_editor_property("inputs", ins)
    connect(uv_near, "", inside, "UV")
    connect(s_near, "R", inside, "M")
    connect(uv_far, "", inside, "UV2")
    connect(s_far, "R", inside, "M2")
    connect(inside, "", custom, "CleanMask")
    clean_inside = inside

    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(custom, "RegNormal", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(custom, "RegRoughness", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(custom, "RegSpecular", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(custom, "RegEmissive", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    zero = node(unreal.MaterialExpressionConstant, -300)
    zero.set_editor_property("r", 0.0)
    mel.connect_material_property(zero, "", unreal.MaterialProperty.MP_METALLIC)
    # Creusé du nettoyage (PR 15) : masque à bord irrégulier à la place de « inside » (la fenêtre
    # lointaine reste en secours), puis relief entre le nœud Regolith et la couleur et la normale.
    cf.wire(mat, mpc, node, connect, collection, window_uv, custom, clean_inside)
    if pebble:
        # Cailloux (PR 17, Pebble.ush) : roche un peu plus claire que la poussière, multiplicateur par
        # instance (PerInstanceCustomData 0, de 1,0 à 1,35, écrit par APanGroundPatchActor).
        base = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        data = node(unreal.MaterialExpressionPerInstanceCustomData, -150)
        data.set_editor_property("data_index", 0)
        data.set_editor_property("const_default_value", 1.0)
        mul = node(unreal.MaterialExpressionMultiply, -100)
        connect(base, "", mul, "A")
        connect(data, "", mul, "B")
        mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Enfoncement du terrain Cesium sous le patch local (approche B de l'étude, au service de C) :
    # les sommets à moins de 200 m du centre du patch descendent de 20 m le long de la verticale,
    # fondu jusqu'à 230 m. Le patch lui-même a une couleur de sommet alpha = 0 et ne bouge pas.
    wp = node(unreal.MaterialExpressionWorldPosition, -1100)
    moon = collection("MoonCenter", rgb=True)
    up_sub = node(unreal.MaterialExpressionSubtract, -800)
    connect(wp, "", up_sub, "A")
    connect(moon, "", up_sub, "B")
    up_n = node(unreal.MaterialExpressionNormalize, -600)
    connect(up_sub, "", up_n, "")
    center = collection("PatchCenter", rgb=True)
    dist = node(unreal.MaterialExpressionDistance, -800)
    connect(wp, "", dist, "A")
    connect(center, "", dist, "B")
    d_sub = node(unreal.MaterialExpressionSubtract, -600)
    d_sub.set_editor_property("const_b", 20000.0)
    connect(dist, "", d_sub, "A")
    d_div = node(unreal.MaterialExpressionDivide, -500)
    d_div.set_editor_property("const_b", 3000.0)
    connect(d_sub, "", d_div, "A")
    d_sat = node(unreal.MaterialExpressionSaturate, -400)
    connect(d_div, "", d_sat, "")
    inside = node(unreal.MaterialExpressionOneMinus, -300)
    connect(d_sat, "", inside, "")
    vcol = node(unreal.MaterialExpressionVertexColor, -600)
    active = collection("PatchActive")
    m1 = node(unreal.MaterialExpressionMultiply, -200)
    connect(inside, "", m1, "A")
    connect(vcol, "A", m1, "B")
    m2 = node(unreal.MaterialExpressionMultiply, -100)
    connect(m1, "", m2, "A")
    connect(active, "", m2, "B")
    # PatchSink = 0 sur les rochers (MID) : ils n'ont pas de couleur de sommet et ne doivent pas s'enfoncer.
    sink = node(unreal.MaterialExpressionScalarParameter, -300)
    sink.set_editor_property("parameter_name", "PatchSink")
    sink.set_editor_property("default_value", 1.0)
    m2b = node(unreal.MaterialExpressionMultiply, -50)
    connect(m2, "", m2b, "A")
    connect(sink, "", m2b, "B")
    m2 = m2b
    m3 = node(unreal.MaterialExpressionMultiply, 0)
    m3.set_editor_property("const_b", -2000.0)
    connect(m2, "", m3, "A")
    m4 = node(unreal.MaterialExpressionMultiply, 100)
    connect(up_n, "", m4, "A")
    connect(m3, "", m4, "B")
    mel.connect_material_property(m4, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def assign(material):
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for map_path in MAPS:
        if not level.load_level(map_path):
            raise RuntimeError("Carte introuvable : " + map_path)
        n = 0
        for a in actors.get_all_level_actors():
            if isinstance(a, unreal.Cesium3DTileset):
                a.set_editor_property("material", material)
                n += 1
        level.save_current_level()
        log("%s : matériau posé sur %d tileset(s)" % (map_path, n))


def main():
    textures = {}
    for name, normal in [("regolith_grain_normal", True), ("regolith_grain_pack", False),
                         ("regolith_relief_normal", True), ("regolith_relief_pack", False),
                         ("regolith_grain_horizon0", False), ("regolith_grain_horizon1", False)]:
        textures[name] = import_texture(name, normal)
    log("textures importées")
    clean_mask = make_clean_mask_texture("T_CleanMask")
    clean_far = make_clean_mask_texture("T_CleanMaskFar")
    log("T_CleanMask et T_CleanMaskFar créées")
    mpc = make_mpc()
    log("MPC_Lune créé")
    mat = make_material(textures, mpc, clean_mask, clean_far)
    log("M_Regolith créé")
    make_material(textures, mpc, clean_mask, clean_far, name="M_Caillou", pebble=True)
    log("M_Caillou créé")
    assign(mat)


main()
