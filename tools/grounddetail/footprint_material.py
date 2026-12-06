"""Matériau des empreintes de pas (lot « sol proche », chantier 2) : /Game/GroundDetail/M_Empreinte.

Décalque différé, relief seul (normale et opacité) : le creux et ses crampons se lisent par la lumière
rasante, sans changer la couleur du sol en dessous. Appelle FootprintShade (Shaders/GroundDetail/Footprint.ush).

Données par décalque (APanCleaningNet::UpdateFootprintDecals, SetDecalColor) :
  R = profondeur / 3 cm, G = drapeaux / 255 (bit 0 gauche, bit 1 patrimoine, bit 2 sur propre).
Taille du décalque : 38 × 18 cm. UV (DeferredDecal.usf) : x le long du Z local du décalque (vers la
pointe), y le long du Y local (vers la droite du pied), d'où P.y = (0.5 - UV.y) vers la gauche. La normale
en espace tangent suit les mêmes axes (x vers la pointe, y vers la droite, z vers le haut), d'où le signe
de sa composante y.

Lancer :
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="C:/Dev/Panselinos/tools/grounddetail/footprint_material.py"
"""
import unreal

DEST = "/Game/GroundDetail"
NAME = "M_Empreinte"
SHADER = "/Project/GroundDetail/Footprint.ush"
MPC = "/Game/Regolith/MPC_Lune"
CLEAN_MASK = "/Game/Regolith/T_CleanMask"
FEEL_SHADER = "/Project/CleanFeel/CleanFeel.ush"
FEEL_TEX = "/Game/CleanFeel/T_CleanFeel"

CODE = """float2 P = float2((UV.x - 0.5) * 0.38, (0.5 - UV.y) * 0.18);
float Depth = Col.r * 0.03;
uint Flags = (uint)(Col.g * 255.0 + 0.5);
// Masque de propreté (fenêtre proche d'E0-2, même lecture que M_Regolith) : la partie nettoyée d'une
// empreinte entamée disparaît avant que le passage ne l'efface du magasin.
float Clean = (all(MaskUV > 0.0) && all(MaskUV < 1.0)) ? smoothstep(0.08, 0.45, M) : 0.0;
// Creusé instantané (CleanFeel) : la brosse enlève 3 cm, plus que le creux d'un pas (2 cm au plus) ; là
// où elle est passée, même d'un quart de couche, l'empreinte n'est plus.
{
    FCleanFeelParams FP = CleanFeelDefaultParams();
    FP.DepthCm = FeelDepthCm;
    if (CleanFeelInside(FeelUV)) Clean = max(Clean, CleanFeelMask(FeelTex, FeelUV, FeelPos, FP));
}
float Op, H, Alb;
FootprintShade(P, Depth, Flags, Clean, Op, H, Alb);
const float E = 0.002;
float OpX, Hx, AlbX, OpY, Hy, AlbY;
FootprintShade(P + float2(E, 0.0), Depth, Flags, Clean, OpX, Hx, AlbX);
FootprintShade(P + float2(0.0, E), Depth, Flags, Clean, OpY, Hy, AlbY);
FootNormal = normalize(float3(-(Hx - H) / E, (Hy - H) / E, 1.0));
return Op;"""

mel = unreal.MaterialEditingLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()


def main():
    path = DEST + "/" + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = assets.create_asset(NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, 0)
    col = mel.create_material_expression(mat, unreal.MaterialExpressionDecalColor, -700, 150)
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -350, 0)
    c.set_editor_property("code", CODE)
    c.set_editor_property("description", "Empreinte (Footprint.ush)")
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in ["UV", "Col", "MaskUV", "M", "FeelTex", "FeelUV", "FeelPos", "FeelDepthCm"]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    out = unreal.CustomOutput()
    out.set_editor_property("output_name", "FootNormal")
    out.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("additional_outputs", [out])
    c.set_editor_property("include_file_paths", [FEEL_SHADER, SHADER])
    if not mel.connect_material_expressions(uv, "", c, "UV"):
        raise RuntimeError("UV")
    if not mel.connect_material_expressions(col, "", c, "Col"):
        raise RuntimeError("Col")

    # UV de la fenêtre proche du masque (comme window_uv dans tools/regolith_integrate.py).
    mpc = unreal.load_asset(MPC)
    tex = unreal.load_asset(CLEAN_MASK)
    feel_tex = unreal.load_asset(FEEL_TEX)
    if not mpc or not tex or not feel_tex:
        raise RuntimeError("MPC_Lune, T_CleanMask ou T_CleanFeel manquant (tools/regolith_integrate.py)")
    y = [400]

    def node(cls, x):
        y[0] += 60
        return mel.create_material_expression(mat, cls, x, y[0])

    def collection(param, rgb=False):
        p = node(unreal.MaterialExpressionCollectionParameter, -1400)
        p.set_editor_property("collection", mpc)
        p.set_editor_property("parameter_name", param)
        if not rgb:
            return p
        k = node(unreal.MaterialExpressionComponentMask, -1250)
        for ch, on in (("r", True), ("g", True), ("b", True), ("a", False)):
            k.set_editor_property(ch, on)
        mel.connect_material_expressions(p, "", k, "")
        return k

    wp = node(unreal.MaterialExpressionWorldPosition, -1400)

    def window_uv(prefix, size_name):
        d1 = node(unreal.MaterialExpressionSubtract, -1100)
        mel.connect_material_expressions(wp, "", d1, "A")
        mel.connect_material_expressions(collection(prefix + "Hi", True), "", d1, "B")
        d2 = node(unreal.MaterialExpressionSubtract, -1000)
        mel.connect_material_expressions(d1, "", d2, "A")
        mel.connect_material_expressions(collection(prefix + "Lo", True), "", d2, "B")
        du = node(unreal.MaterialExpressionDotProduct, -900)
        mel.connect_material_expressions(d2, "", du, "A")
        mel.connect_material_expressions(collection(prefix + "East", True), "", du, "B")
        dv = node(unreal.MaterialExpressionDotProduct, -900)
        mel.connect_material_expressions(d2, "", dv, "A")
        mel.connect_material_expressions(collection(prefix + "North", True), "", dv, "B")
        ap = node(unreal.MaterialExpressionAppendVector, -800)
        mel.connect_material_expressions(du, "", ap, "A")
        mel.connect_material_expressions(dv, "", ap, "B")
        out = node(unreal.MaterialExpressionDivide, -700)
        mel.connect_material_expressions(ap, "", out, "A")
        mel.connect_material_expressions(collection(size_name), "", out, "B")
        return out

    uvn = window_uv("CleanMask", "CleanMaskSizeCm")
    feel_uv = window_uv("CleanFeel", "CleanFeelSizeCm")
    feel_obj = node(unreal.MaterialExpressionTextureObject, -700)
    feel_obj.set_editor_property("texture", feel_tex)
    feel_pos = node(unreal.MaterialExpressionSubtract, -1100)
    mel.connect_material_expressions(wp, "", feel_pos, "A")
    mel.connect_material_expressions(collection("CleanFeelOrigin", True), "", feel_pos, "B")
    for src, pin in ((feel_obj, "FeelTex"), (feel_uv, "FeelUV"), (feel_pos, "FeelPos"), (collection("CleanFeelDepthCm"), "FeelDepthCm")):
        if not mel.connect_material_expressions(src, "", c, pin):
            raise RuntimeError(pin)
    smp = node(unreal.MaterialExpressionTextureSample, -550)
    smp.set_editor_property("texture", tex)
    smp.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    mel.connect_material_expressions(uvn, "", smp, "UVs")
    if not mel.connect_material_expressions(uvn, "", c, "MaskUV"):
        raise RuntimeError("MaskUV")
    if not mel.connect_material_expressions(smp, "R", c, "M"):
        raise RuntimeError("M")
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(c, "FootNormal", unreal.MaterialProperty.MP_NORMAL)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -350, 250)
    rough.set_editor_property("r", 1.0)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    unreal.log("[footprint_material] %s créé" % path)


main()
