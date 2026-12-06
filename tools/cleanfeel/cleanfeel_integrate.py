"""Ressenti du nettoyage : branchement du creusé dans M_Regolith (à appeler depuis tools/regolith_integrate.py).

M_Regolith est reconstruit en entier par tools/regolith_integrate.py (fichier du fil POC), donc ce
module ne s'exécute pas seul : le POC ajoute trois appels (voir tools/cleanfeel/INTEGRATION.md) :

    import cleanfeel_integrate as cf                      # sys.path : tools/cleanfeel
    ...vector_parameters = [...] + cf.MPC_VECTORS        # dans make_mpc()
    ...scalar_parameters = [...] + cf.mpc_scalars(scalar)
    cf.wire(mat, mpc, node, connect, collection, window_uv, custom, inside)   # fin de make_material()

Crée aussi /Game/CleanFeel/T_CleanFeel (RGBA8 1600², sans mips, au plus proche : la fenêtre de
Pan::CleanFeel::FeelWindow) et /Game/CleanFeel/M_Grain (grains de poussière, teinte par instance).
Non exécuté dans le cloud (pas d'Unreal) : à essayer par le fil POC.
"""

import os
import struct
import tempfile
import zlib

import unreal

DEST = "/Game/CleanFeel"
SHADER = "/Project/CleanFeel/CleanFeel.ush"   # même dossier virtuel que /Project/Regolith/Regolith.ush
SIZE = 1600

MPC_VECTORS_NAMES = ["CleanFeelHi", "CleanFeelLo", "CleanFeelEast", "CleanFeelNorth", "CleanFeelOrigin"]

mel = unreal.MaterialEditingLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[cleanfeel_integrate] " + msg)


def _vector(name):
    v = unreal.CollectionVectorParameter()
    v.set_editor_property("parameter_name", name)
    v.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    return v


MPC_VECTORS = [_vector(n) for n in MPC_VECTORS_NAMES]


def mpc_scalars(scalar):
    """Paramètres scalaires (scalar = la fonction de make_mpc)."""
    return [
        scalar("CleanFeelSizeCm", 6400.0),
        scalar("CleanFeelDepthCm", 3.0),       # 3 cm, choix d'Adrien après l'essai du 6 décembre 2026 (pan.Nettoyage.ProfondeurCm le change)
        scalar("CleanFeelPixelAngle", 0.0008),  # ~ FOV 75° sur 1 600 px de large (sillons estompés sous le pixel)
        scalar("CleanFeelRelief", 1.0),         # 0 coupe le relief (comparaison, réglages graphiques bas)
    ]


def make_feel_texture(name="T_CleanFeel"):
    path = os.path.join(tempfile.gettempdir(), name + ".png")
    raw = b"".join(b"\x00" + bytes(SIZE * 4) for _ in range(SIZE))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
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
    # RGBA8 non compressé : B et A sont des codes (outil, sens), pas des couleurs.
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def make_grain_material():
    """Grain : couleur de régolithe, plus clair pour les éclats (donnée par instance 0)."""
    path = DEST + "/M_Grain"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = assets.create_asset("M_Grain", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    shade = mel.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData, -600, 0)
    shade.set_editor_property("data_index", 0)
    lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -300, 0)
    lerp.set_editor_property("const_a", 0.06)
    lerp.set_editor_property("const_b", 0.30)
    mel.connect_material_expressions(shade, "", lerp, "Alpha")
    mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 150)
    rough.set_editor_property("r", 0.9)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


PRE_CODE = """FCleanFeelParams P = CleanFeelDefaultParams();
P.DepthCm = DepthCm;
// Le fond ne devient « blanc-gris » (Regolith_CleanAlbedo) qu'avec la profondeur : un quart à chaque
// passage de brosse, entièrement quand le centimètre est enlevé (retour d'Adrien du 6 décembre 2026).
// Dans la fenêtre du creusé, son bord seul (la fenêtre proche d'E0-2, plus floue, laissait un liseré
// plus clair autour du sillon) ; au-delà, la fenêtre lointaine d'E0-2.
if (CleanFeelInside(UV)) return CleanFeelMask(Tex, UV, Pos, P) * saturate(CleanFeelFetch(Tex, UV, P).y);
return Fallback;"""

POST_CODE = """FCleanFeelParams P = CleanFeelDefaultParams();
P.DepthCm = DepthCm * Relief;
P.PixelAngle = PixelAngle;
float3 OutBase, OutN;
CleanFeelSurface(Tex, UV, Pos, East, North, CameraVec, normalize(SunDir), PixelDist, BaseIn, NormalIn, P, OutBase, OutN);
FeelNormal = OutN;
return OutBase;"""


def _custom(mat, node, code, inputs, description, extra_outputs=()):
    c = node(unreal.MaterialExpressionCustom, -150)
    c.set_editor_property("code", code)
    c.set_editor_property("description", description)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1 if not extra_outputs else unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    outs = []
    for n, t in extra_outputs:
        co = unreal.CustomOutput()
        co.set_editor_property("output_name", n)
        co.set_editor_property("output_type", t)
        outs.append(co)
    if outs:
        c.set_editor_property("additional_outputs", outs)
    c.set_editor_property("include_file_paths", [SHADER])
    return c


def wire(mat, mpc, node, connect, collection, window_uv, custom, inside):
    """custom = nœud Custom « Regolith » ; inside = nœud qui donnait CleanMask (fenêtres d'E0-2)."""
    tex = make_feel_texture()
    make_grain_material()
    tex_obj = node(unreal.MaterialExpressionTextureObject, -650)
    tex_obj.set_editor_property("texture", tex)
    uv = window_uv("CleanFeel", "CleanFeelSizeCm")

    # Position (cm) depuis l'origine CleanFeelOrigin (réseau de 2 048 m) : bruit du bord, sillons.
    wp = node(unreal.MaterialExpressionWorldPosition, -1400)
    pos = node(unreal.MaterialExpressionSubtract, -1250)
    connect(wp, "", pos, "A")
    connect(collection("CleanFeelOrigin", rgb=True), "", pos, "B")

    depth_cm = collection("CleanFeelDepthCm")

    # 1. Masque à bord irrégulier -> entrée CleanMask du nœud Regolith (à la place de « inside »).
    pre = _custom(mat, node, PRE_CODE, ["Tex", "UV", "Pos", "DepthCm", "Fallback"], "CleanFeel masque")
    connect(tex_obj, "", pre, "Tex")
    connect(uv, "", pre, "UV")
    connect(pos, "", pre, "Pos")
    connect(depth_cm, "", pre, "DepthCm")
    connect(inside, "", pre, "Fallback")
    connect(pre, "", custom, "CleanMask")

    # 2. Relief, ombre de la paroi, sillons, éclats -> couleur de base et normale du matériau.
    post = _custom(mat, node, POST_CODE,
                   ["Tex", "UV", "Pos", "East", "North", "CameraVec", "SunDir", "PixelDist", "BaseIn", "NormalIn",
                    "DepthCm", "Relief", "PixelAngle"],
                   "CleanFeel relief",
                   extra_outputs=[("FeelNormal", unreal.CustomMaterialOutputType.CMOT_FLOAT3)])
    connect(tex_obj, "", post, "Tex")
    connect(uv, "", post, "UV")
    connect(pos, "", post, "Pos")
    connect(collection("CleanFeelEast", rgb=True), "", post, "East")
    connect(collection("CleanFeelNorth", rgb=True), "", post, "North")
    connect(node(unreal.MaterialExpressionCameraVectorWS), "", post, "CameraVec")
    connect(collection("SunDirection", rgb=True), "", post, "SunDir")
    connect(node(unreal.MaterialExpressionPixelDepth), "", post, "PixelDist")
    connect(custom, "", post, "BaseIn")
    connect(custom, "RegNormal", post, "NormalIn")
    connect(depth_cm, "", post, "DepthCm")
    connect(collection("CleanFeelRelief"), "", post, "Relief")
    connect(collection("CleanFeelPixelAngle"), "", post, "PixelAngle")
    mel.connect_material_property(post, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(post, "FeelNormal", unreal.MaterialProperty.MP_NORMAL)
    log("creusé branché dans " + mat.get_name())
