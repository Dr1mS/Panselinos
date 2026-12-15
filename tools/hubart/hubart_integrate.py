"""Intègre l'art du hub (lot E0-21) dans le projet : maillages glTF, textures, matériaux du hub.

Lancement (éditeur fermé, aucune fenêtre) :
  UnrealEditor-Cmd.exe C:/Dev/Panselinos/PanselinosPOC/PanselinosPOC.uproject ^
      -run=pythonscript -script="C:/Dev/Panselinos/tools/hubart/hubart_integrate.py" -unattended -RenderOffscreen

- Importe art/hub/meshes/*.glb dans /Game/Hub/<SM_...>/ (Interchange glTF : 1 m = 100 cm, Z en haut,
  X = est des sources ; les matériaux glTF importés gardent leurs couleurs).
- Crée /Game/Hub/Materials : M_Hub_Emissive (feux, tuyère, jauge : paramètres pilotés par
  APanHubActor), M_Hub_Additive (panache, flamme, traînée), M_Hub_Grain (éjectas), M_Hub_Halo
  (décal de l'auréole de souffle) et remplace les emplacements M_Albedo_Feux, M_Albedo_Tuyere et
  M_Albedo_Jauge des maillages par des instances de M_Hub_Emissive.
Tout est Proposition (lot E0-21) sauf mention ; rien n'est fait à la main dans l'éditeur.
"""
import os

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ART = os.path.join(ROOT, "art", "hub")
DEST = "/Game/Hub"
MATS = DEST + "/Materials"
ONLY = os.environ.get("PAN_HUB_ONLY", "")

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[hubart_integrate] " + msg)


def new_material(name, blend=unreal.BlendMode.BLEND_OPAQUE, shading=unreal.MaterialShadingModel.MSM_DEFAULT_LIT,
                 domain=unreal.MaterialDomain.MD_SURFACE):
    path = MATS + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = assets.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", shading)
    mat.set_editor_property("material_domain", domain)
    return mat


def vparam(mat, name, value, x, y):
    n = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(*value))
    return n


def sparam(mat, name, value, x, y):
    n = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    return n


def mul(mat, a, b, x, y, a_out="", b_out=""):
    n = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    mel.connect_material_expressions(a, a_out, n, "A")
    mel.connect_material_expressions(b, b_out, n, "B")
    return n


def make_emissive():
    """Couleur de base × couleur de sommet (poussière du bas des coques), émissif = couleur × Intensite,
    limité à la part UV.v < Remplissage (jauge ; Remplissage = 1 partout ailleurs)."""
    mat = new_material("M_Hub_Emissive")
    base = vparam(mat, "Couleur", (0.8, 0.8, 0.8, 1), -900, -200)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 0)
    bc = mul(mat, base, vc, -600, -100)
    mel.connect_material_property(bc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = sparam(mat, "Rugosite", 0.5, -600, 100)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = sparam(mat, "Metal", 0.0, -600, 200)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    glow = vparam(mat, "CouleurEmissive", (1.0, 0.55, 0.12, 1), -900, 300)
    inten = sparam(mat, "Intensite", 0.0, -900, 450)
    e = mul(mat, glow, inten, -600, 350)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 550)
    v = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1000, 550)
    v.set_editor_property("r", False)
    v.set_editor_property("g", True)
    mel.connect_material_expressions(uv, "", v, "")
    fill = sparam(mat, "Remplissage", 1.0, -1000, 650)
    # 1 - v : la jauge se remplit de bas en haut (UV v glTF = 0 en haut une fois importé).
    inv = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -850, 550)
    mel.connect_material_expressions(v, "", inv, "")
    flip = sparam(mat, "InverserV", 1.0, -1000, 750)
    lv = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -700, 600)
    mel.connect_material_expressions(v, "", lv, "A")
    mel.connect_material_expressions(inv, "", lv, "B")
    mel.connect_material_expressions(flip, "", lv, "Alpha")
    step = mel.create_material_expression(mat, unreal.MaterialExpressionIf, -500, 600)
    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, 750)
    one.set_editor_property("r", 1.0)
    zero = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, 820)
    zero.set_editor_property("r", 0.0)
    mel.connect_material_expressions(lv, "", step, "A")
    mel.connect_material_expressions(fill, "", step, "B")
    mel.connect_material_expressions(zero, "", step, "A > B")
    mel.connect_material_expressions(one, "", step, "A == B")
    mel.connect_material_expressions(one, "", step, "A < B")
    em = mul(mat, e, step, -300, 400)
    mel.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def make_additive():
    """Panache, flamme, traînée, dégazage : additif non éclairé, Couleur × Intensite × Opacite."""
    mat = new_material("M_Hub_Additive", unreal.BlendMode.BLEND_ADDITIVE, unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    col = vparam(mat, "Couleur", (1.0, 0.85, 0.6, 1), -900, 0)
    inten = sparam(mat, "Intensite", 4.0, -900, 150)
    op = sparam(mat, "Opacite", 1.0, -900, 250)
    # Bords adoucis (fresnel inversé) : un cône plein paraît alors un jet diffus.
    fr = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -900, 350)
    soft = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -700, 350)
    mel.connect_material_expressions(fr, "", soft, "")
    a = mul(mat, col, inten, -600, 50)
    b = mul(mat, a, op, -450, 100)
    c = mul(mat, b, soft, -300, 150)
    # Fondu le long de l'axe (FonduAxe = 1 pour les cônes de panache) : plein à la pointe (+Z local du
    # cône moteur, +50 cm), nul à la base. Sans lui, la base du cône se voit comme un disque net.
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1300, 500)
    lp = mel.create_material_expression(mat, unreal.MaterialExpressionTransformPosition, -1100, 500)
    lp.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    lp.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    mel.connect_material_expressions(wp, "", lp, "")
    z = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -950, 500)
    for ch, on in (("r", False), ("g", False), ("b", True), ("a", False)):
        z.set_editor_property(ch, on)
    mel.connect_material_expressions(lp, "", z, "")
    k = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -950, 600)
    k.set_editor_property("r", 0.01)
    zs = mul(mat, z, k, -800, 500)
    half = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -800, 600)
    half.set_editor_property("r", 0.5)
    t = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -650, 500)
    mel.connect_material_expressions(zs, "", t, "A")
    mel.connect_material_expressions(half, "", t, "B")
    sat = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, -500, 500)
    mel.connect_material_expressions(t, "", sat, "")
    sq = mul(mat, sat, sat, -380, 500)
    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -380, 600)
    one.set_editor_property("r", 1.0)
    fon = sparam(mat, "FonduAxe", 0.0, -380, 680)
    f = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -230, 550)
    mel.connect_material_expressions(one, "", f, "A")
    mel.connect_material_expressions(sq, "", f, "B")
    mel.connect_material_expressions(fon, "", f, "Alpha")
    c = mul(mat, c, f, -120, 200)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def make_grain():
    """Grains d'éjectas et paquets du convoyeur : gris régolithe, éclairés (opaques)."""
    mat = new_material("M_Hub_Grain")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    col = vparam(mat, "Couleur", (0.16, 0.155, 0.15, 1), -600, 0)
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = sparam(mat, "Rugosite", 0.95, -600, 150)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def make_additive_instanced():
    mat = new_material("M_Hub_AdditiveISM", unreal.BlendMode.BLEND_ADDITIVE, unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    col = vparam(mat, "Couleur", (0.9, 0.85, 0.8, 1), -900, 0)
    inten = sparam(mat, "Intensite", 0.6, -900, 150)
    a = mul(mat, col, inten, -600, 50)
    mel.connect_material_property(a, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def make_halo(tex):
    """Auréole de souffle : décal translucide qui éclaircit l'albédo du sol (pas le masque de propreté)."""
    mat = new_material("M_Hub_Halo", unreal.BlendMode.BLEND_TRANSLUCENT, domain=unreal.MaterialDomain.MD_DEFERRED_DECAL)
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
    t.set_editor_property("parameter_name", "Masque")
    t.set_editor_property("texture", tex)
    t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    col = vparam(mat, "Couleur", (0.42, 0.41, 0.4, 1), -600, -150)
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    force = sparam(mat, "Force", 0.0, -900, 200)
    m = mul(mat, t, force, -500, 100, "R")
    mel.connect_material_property(m, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def import_texture(name, srgb):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(ART, "textures", name + ".png")
    task.destination_path = DEST + "/Textures"
    task.automated = True
    task.replace_existing = True
    task.save = False
    assets.import_asset_tasks([task])
    tex = unreal.load_asset(DEST + "/Textures/" + name)
    if tex is None:
        raise RuntimeError("Import raté : " + name)
    tex.set_editor_property("srgb", srgb)
    eal.save_loaded_asset(tex)
    return tex


# Emplacements pilotés à l'exécution (instances dynamiques de M_Hub_Emissive) : couleur de base,
# couleur émissive par défaut.
EMISSIVE_SLOTS = {
    "M_Albedo_Feux": ((0.35, 0.22, 0.05, 1), (1.0, 0.55, 0.1, 1), 0.4),
    "M_Albedo_Tuyere": ((0.08, 0.075, 0.07, 1), (1.0, 0.35, 0.08, 1), 0.35),
    "M_Albedo_Jauge": ((0.25, 0.25, 0.25, 1), (1.0, 0.6, 0.15, 1), 0.4),
}


def import_meshes(emissive):
    files = sorted(f for f in os.listdir(os.path.join(ART, "meshes")) if f.endswith(".glb"))
    if ONLY:
        files = [f for f in files if f.startswith(ONLY)]
    done = 0
    for f in files:
        name = f[:-4]
        task = unreal.AssetImportTask()
        task.filename = os.path.join(ART, "meshes", f)
        task.destination_path = DEST
        task.automated = True
        task.replace_existing = True
        task.save = False
        assets.import_asset_tasks([task])
        mesh = unreal.load_asset(DEST + "/" + name + "/StaticMeshes/" + name)
        if mesh is None:
            unreal.log_error("[hubart_integrate] import raté : " + f)
            continue
        mats = list(mesh.static_materials)
        changed = False
        for i, sm in enumerate(mats):
            slot = str(sm.material_slot_name)
            if slot in EMISSIVE_SLOTS:
                base, glow, rough = EMISSIVE_SLOTS[slot]
                mi_path = MATS + "/MI_" + slot[2:]
                mi = unreal.load_asset(mi_path)
                if mi is None:
                    mi = assets.create_asset("MI_" + slot[2:], MATS, unreal.MaterialInstanceConstant,
                                             unreal.MaterialInstanceConstantFactoryNew())
                mi.set_editor_property("parent", emissive)
                mel.set_material_instance_vector_parameter_value(mi, "Couleur", unreal.LinearColor(*base))
                mel.set_material_instance_vector_parameter_value(mi, "CouleurEmissive", unreal.LinearColor(*glow))
                mel.set_material_instance_scalar_parameter_value(mi, "Rugosite", rough)
                eal.save_loaded_asset(mi)
                mesh.set_material(i, mi)
                changed = True
        b = mesh.get_bounding_box()
        log("%s : %d emplacements, boîte (%.0f, %.0f, %.0f) .. (%.0f, %.0f, %.0f) cm%s" % (
            name, len(mats), b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z, ", émissifs pilotés" if changed else ""))
        eal.save_loaded_asset(mesh)
        done += 1
    return done


def main():
    if os.environ.get("HUBART_MATERIAUX_SEULS") == "1":
        # Reprise des seuls matériaux autonomes (aucun maillage ne les référence) : panache, grains.
        make_additive()
        make_additive_instanced()
        make_grain()
        log("matériaux additifs et grains refaits")
        return
    halo_tex = import_texture("T_Aureole_Souffle", False)
    emissive = make_emissive()
    make_additive()
    make_additive_instanced()
    make_grain()
    make_halo(halo_tex)
    n = import_meshes(emissive)
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    log("%d maillages importés dans %s" % (n, DEST))


main()
