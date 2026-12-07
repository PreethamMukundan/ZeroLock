# Copyright Preetham Mukundan (C) 2026
"""Builds Patch, the glitch hero: glitch materials, cue notifies, ability BPs, projectiles, decoy/ghost BPs, the hero
BP (copy of BP_Tempest), its data asset, default stats, weapon, and the DT_HeroList row. Docs/Claude/Heroes.md "Patch".

Editor closed, after building the editor target (the Patch classes are C++):
  UnrealEditor-Cmd.exe ZeroLock.uproject -run=pythonscript -script="<abs path>/make_patch.py" -unattended -nosplash -nullrhi
Re-running updates in place (existing assets are reused; materials are rebuilt). Logs use log_warning with the tag PATCH
(the commandlet hides unreal.log). Effects are AZL_GlitchBlocks settings on each cue notify (no Niagara).
"""
import json
import math
import os

import unreal

ROOT = "/Game/ZERO/Heroes/Patch"
FX = ROOT + "/FX"
MATS = FX + "/Materials"
NS = "/Game/ZERO/HeroKit/FX/Niagara/"
TEMPLATE = "/Game/ZERO/Heroes/Tempest"
HERO_LIST = "/Game/ZERO/UI/BP/CharacterSelector/DT_HeroList"
SCRIPT = "/Script/ZeroLock."

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
BEL = unreal.BlueprintEditorLibrary
MEL = unreal.MaterialEditingLibrary
errors = []
SHAPE_MESHES = []  # SM_Glitch_X / SM_Glitch_O, filled by make_shapes()


def log(msg):
    unreal.log_warning("PATCH " + msg)


def fail(msg):
    errors.append(msg)
    unreal.log_error("PATCH ERROR " + msg)


def ensure_dir(path):
    if not EAL.does_directory_exist(path):
        EAL.make_directory(path)


def save(asset):
    EAL.save_loaded_asset(asset, False)


def native(name):
    cls = unreal.load_class(None, SCRIPT + name)
    if not cls:
        fail(f"no class {name}: build the editor target first")
    return cls


def make_tag(tag):
    result = unreal.GameplayTag()
    result.import_text(f'(TagName="{tag}")')
    return result


def tag_container(tags):
    container = unreal.GameplayTagContainer()
    if tags:
        container.import_text("(GameplayTags=(" + ",".join(f'(TagName="{t}")' for t in tags) + "))")
    return container


def kit_cue(tag, duration=0.0):
    cue = unreal.ZL_KitCue()
    cue.set_editor_property("cue", make_tag(tag) if tag else unreal.GameplayTag())
    cue.set_editor_property("duration", float(duration))
    return cue


def duplicate(source, folder, name):
    path = f"{folder}/{name}"
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    asset = AT.duplicate_asset(name, folder, EAL.load_asset(source))
    if not asset:
        fail(f"couldn't duplicate {source} to {path}")
    return asset


def blueprint(folder, name, parent):
    path = f"{folder}/{name}"
    if EAL.does_asset_exist(path):
        bp = EAL.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        bp = AT.create_asset(name, folder, unreal.Blueprint, factory)
        if not bp:
            fail(f"couldn't create {path}")
            return None
    BEL.compile_blueprint(bp)
    return bp


def generated(bp):
    return EAL.load_blueprint_class(bp.get_path_name())


def cdo(bp):
    return unreal.get_default_object(generated(bp))


def set_props(obj, values, where):
    for key, value in values.items():
        try:
            current = obj.get_editor_property(key)
            if isinstance(current, unreal.ScalableFloat):
                current.set_editor_property("value", float(value))
                value = current
            obj.set_editor_property(key, value)
        except Exception as exc:
            fail(f"{where}: {key} = {value!r}: {exc}")


# ---- materials -------------------------------------------------------------------------------------------------------

def new_material(name):
    path = f"{MATS}/{name}"
    if EAL.does_asset_exist(path):
        mat = unreal.load_asset(path)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = AT.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    return mat


def expr(mat, cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar(mat, name, value, x, y):
    e = expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", value)
    return e


def vector(mat, name, value, x, y):
    e = expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(*value))
    return e


def custom(mat, code, inputs, output, x, y):
    node = expr(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output)
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    return node


def finish(mat, name):
    MEL.recompile_material(mat)
    save(mat)
    log(f"material {name}")
    return mat


OVERLAY_CODE = """
float t = floor(T * 12.0);
float scan = step(0.5, frac(SP.y * 180.0 + T * 4.0));
float band = floor(SP.y * 24.0 + t * 7.13);
float r = frac(sin(band * 12.9898) * 43758.5453);
float flick = step(0.8, r);
float3 c = lerp(CA.rgb, CB.rgb, step(0.5, frac(band * 0.37)));
return c * (0.15 + 0.3 * scan + 1.6 * flick) * I;
"""

TEAR_CODE = """
float t = floor(T * 14.0);
float band = floor(WP.z / 7.0);
float r = frac(sin(band * 12.9898 + t * 78.233) * 43758.5453);
float k = r > 0.88 ? (r - 0.88) / 0.12 : 0.0;
float side = frac(r * 91.7) > 0.5 ? 1.0 : -1.0;
return float3(k * side * S, k * side * S * 0.5, 0.0);
"""

BLOCK_CODE = """
float t = floor(T * 16.0);
float r = frac(sin(dot(floor(WP.xyz / 12.0) + t, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float scan = 0.6 + 0.4 * step(0.5, frac(WP.z * 0.08 + T * 3.0));
float3 c = lerp(CA.rgb, CB.rgb, step(0.75, r));
return c * scan * (r > 0.92 ? 3.0 : 1.0) * I;
"""

PP_CODE = """
float2 uv = UV;
float t = floor(T * 15.0);
float band = floor(uv.y * 28.0);
float r = frac(sin(band * 78.233 + t * 12.9898) * 43758.5453);
float shift = (r > 0.7 ? (r - 0.7) * 0.25 : 0.0) * I;
float2 uvg = uv + float2(shift, 0.0);
float split = 0.006 * I + shift * 0.3;
float3 c;
c.r = SceneTextureLookup(ViewportUVToBufferUV(uvg + float2(split, 0.0)), 14, false).r;
c.g = SceneTextureLookup(ViewportUVToBufferUV(uvg), 14, false).g;
c.b = SceneTextureLookup(ViewportUVToBufferUV(uvg - float2(split, 0.0)), 14, false).b;
float scan = 0.85 + 0.15 * sin(uv.y * 900.0);
c *= lerp(1.0, scan, I);
float blk = step(0.93, frac(sin(dot(floor(uv * float2(16.0, 9.0)) + t, float2(12.9898, 78.233))) * 43758.5453));
c = lerp(c, float3(1.0, 0.0, 1.0) * 0.8, blk * I * 0.5);
float chk = fmod(floor(uv.x * 16.0) + floor(uv.y * 9.0), 2.0);
c = lerp(c, chk * float3(1.0, 0.0, 1.0), CH * I * 0.85);
float lum = dot(c, float3(0.3, 0.59, 0.11));
c = lerp(c, float3(0.0, 0.47, 0.84) * (0.6 + 0.4 * scan) + lum * 0.15, BS * I);
return c + Dummy.rgb * 0.0;
"""


def usage(mat, name, flags):
    for flag in flags:
        try:
            mat.set_editor_property(flag, True)
        except Exception as exc:
            fail(f"{name} {flag}: {exc}")


def make_overlay():
    """M_Glitch_Overlay: unlit additive overlay for the decoy/ghost copies: scanlines + flickering cyan/magenta bands.
    Also the whole body of the Rollback echo (MI_Glitch_Echo)."""
    mat = new_material("M_Glitch_Overlay")
    usage(mat, "M_Glitch_Overlay", ("used_with_skeletal_mesh",))
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    node = custom(mat, OVERLAY_CODE, ["SP", "T", "CA", "CB", "I"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0)
    sp = expr(mat, unreal.MaterialExpressionScreenPosition, -700, -200)
    time = expr(mat, unreal.MaterialExpressionTime, -700, -50)
    MEL.connect_material_expressions(sp, "ViewportUV", node, "SP")
    MEL.connect_material_expressions(time, "", node, "T")
    MEL.connect_material_expressions(vector(mat, "ColorA", (0.0, 1.0, 1.0, 1.0), -700, 100), "", node, "CA")
    MEL.connect_material_expressions(vector(mat, "ColorB", (1.0, 0.0, 1.0, 1.0), -700, 300), "", node, "CB")
    MEL.connect_material_expressions(scalar(mat, "Intensity", 1.0, -700, 500), "", node, "I")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # Slice tearing (world position offset): thin horizontal bands of the body jump sideways for a frame.
    # SliceShift 0 = off (decoy / ghost overlays); MI_Glitch_Echo turns it on.
    tear = custom(mat, TEAR_CODE, ["WP", "T", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 700)
    MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionWorldPosition, -700, 650), "", tear, "WP")
    MEL.connect_material_expressions(time, "", tear, "T")
    MEL.connect_material_expressions(scalar(mat, "SliceShift", 0.0, -700, 800), "", tear, "S")
    MEL.connect_material_property(tear, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    return finish(mat, "M_Glitch_Overlay")


def make_block():
    """M_Glitch_Block: unlit additive mesh/particle material, voxel-stepped flicker. Mesh + Niagara usage."""
    mat = new_material("M_Glitch_Block")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    usage(mat, "M_Glitch_Block", ("used_with_niagara_sprites", "used_with_niagara_mesh_particles",
                                  "used_with_niagara_ribbons", "used_with_instanced_static_meshes"))
    node = custom(mat, BLOCK_CODE, ["WP", "T", "CA", "CB", "I"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0)
    MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionWorldPosition, -700, -200), "", node, "WP")
    MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionTime, -700, -50), "", node, "T")
    MEL.connect_material_expressions(vector(mat, "ColorA", (0.0, 1.0, 1.0, 1.0), -700, 100), "", node, "CA")
    MEL.connect_material_expressions(vector(mat, "ColorB", (1.0, 0.0, 1.0, 1.0), -700, 300), "", node, "CB")
    MEL.connect_material_expressions(scalar(mat, "Intensity", 4.0, -700, 500), "", node, "I")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # Two-sided: the X / O shape meshes come from OBJ files whose winding the importer may flip.
    mat.set_editor_property("two_sided", True)
    return finish(mat, "M_Glitch_Block")


# ---- shape meshes ----------------------------------------------------------------------------------------------------

def _quad(verts, quad, centre):
    """Quad indices wound so their normal points away from centre (tested on the quad's own centre)."""
    a, b, c = (verts[i] for i in quad[:3])
    ab = [b[k] - a[k] for k in range(3)]
    ac = [c[k] - a[k] for k in range(3)]
    normal = [ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0]]
    mid = [sum(verts[i][k] for i in quad) / 4.0 for k in range(3)]
    out = [mid[k] - centre[k] for k in range(3)]
    return quad if sum(normal[k] * out[k] for k in range(3)) >= 0 else list(reversed(quad))


def _x_mesh(length=100.0, thick=24.0):
    """Two crossed bars (an X), 100 cm across: boxes rotated +-45 degrees in the XZ plane."""
    verts, faces = [], []
    for angle in (45.0, -45.0):
        c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        base = len(verts)
        for i in range(8):
            x = (length / 2) * (1 if i & 1 else -1)
            y = (thick / 2) * (1 if i & 2 else -1)
            z = (thick / 2) * (1 if i & 4 else -1)
            verts.append((x * c - z * s, y, x * s + z * c))
        box_centre = (0.0, 0.0, 0.0)
        for quad in ((0, 2, 6, 4), (1, 3, 7, 5), (0, 1, 5, 4), (2, 3, 7, 6), (0, 1, 3, 2), (4, 5, 7, 6)):
            faces.append(_quad(verts, [base + q for q in quad], box_centre))
    return verts, faces


def _o_mesh(major=38.0, minor=12.0, rings=20, sides=10):
    """A ring (an O, torus) 100 cm across in the XZ plane."""
    verts, faces = [], []
    for i in range(rings):
        u = 2 * math.pi * i / rings
        for j in range(sides):
            v = 2 * math.pi * j / sides
            r = major + minor * math.cos(v)
            verts.append((r * math.cos(u), minor * math.sin(v), r * math.sin(u)))
    for i in range(rings):
        u = 2 * math.pi * (i + 0.5) / rings
        tube_centre = (major * math.cos(u), 0.0, major * math.sin(u))
        for j in range(sides):
            quad = [i * sides + j, ((i + 1) % rings) * sides + j, ((i + 1) % rings) * sides + (j + 1) % sides,
                    i * sides + (j + 1) % sides]
            faces.append(_quad(verts, quad, tube_centre))
    return verts, faces


def make_shapes():
    """SM_Glitch_X / SM_Glitch_O (FX/Meshes): the shapes Rollback's body breaks into. Written as OBJ files to
    Saved/HeroKit and imported (no GeometryScripting plugin in the project)."""
    folder = FX + "/Meshes"
    ensure_dir(folder)
    out_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "HeroKit")
    os.makedirs(out_dir, exist_ok=True)
    meshes = []
    for name, (verts, faces) in (("SM_Glitch_X", _x_mesh()), ("SM_Glitch_O", _o_mesh())):
        path = os.path.join(out_dir, name + ".obj")
        with open(path, "w") as f:
            f.write(f"o {name}\n")
            for v in verts:
                f.write(f"v {v[0]:.4f} {v[1]:.4f} {v[2]:.4f}\n")
            # One dummy UV: Interchange's OBJ translator ensures (UVs.IsValidIndex) on faces without one.
            f.write("vt 0 0\n")
            for face in faces:
                f.write("f " + " ".join(f"{i + 1}/1" for i in face) + "\n")
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        AT.import_asset_tasks([task])
        mesh = unreal.load_asset(f"{folder}/{name}")
        if not isinstance(mesh, unreal.StaticMesh):
            fail(f"{name}: import made {task.get_editor_property('imported_object_paths')}")
            continue
        box = mesh.get_bounding_box()
        size = box.max - box.min
        log(f"mesh {name} {size.x:.0f} x {size.y:.0f} x {size.z:.0f} cm")
        meshes.append(mesh)
    return meshes


def make_post_process():
    """M_PP_Glitch: post process after tonemapping. Intensity (driven 0→1 by AZL_GCN_ScreenEffect), Checker (missing
    texture blind), BlueScreen (Blue Screen ult). RGB split, line shifts, scanlines, magenta blocks."""
    mat = new_material("M_PP_Glitch")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    try:
        mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    except Exception as exc:
        fail(f"M_PP_Glitch blendable location: {exc}")
    node = custom(mat, PP_CODE, ["UV", "T", "I", "CH", "BS", "Dummy"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0)
    MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionScreenPosition, -800, -300), "ViewportUV", node, "UV")
    MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionTime, -800, -150), "", node, "T")
    MEL.connect_material_expressions(scalar(mat, "Intensity", 1.0, -800, 0), "", node, "I")
    MEL.connect_material_expressions(scalar(mat, "Checker", 0.0, -800, 150), "", node, "CH")
    MEL.connect_material_expressions(scalar(mat, "BlueScreen", 0.0, -800, 300), "", node, "BS")
    # SceneTextureLookup needs a SceneTexture node in the graph so PostProcessInput0 gets bound.
    scene = expr(mat, unreal.MaterialExpressionSceneTexture, -800, 450)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    MEL.connect_material_expressions(scene, "Color", node, "Dummy")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return finish(mat, "M_PP_Glitch")


def instance(parent, name, scalars=None, vectors=None):
    path = f"{MATS}/{name}"
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = AT.create_asset(name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for key, value in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, key, value)
    for key, value in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value))
    save(mi)
    return mi


# ---- cues ------------------------------------------------------------------------------------------------------------

# role: (kind, glitch, extra). kind: burst | loop | screen (AZL_GCN_ScreenEffect: loop + post process on the victim).
# glitch: AZL_GlitchBlocks settings (shape, radius, count, block size, lifetime, colour) or None.
# extra: attach (follow the target), stay (loop stays where it was played), radius (scale with the cue radius: the
# glitch radius is that reference, so it matches the gameplay radius), pp (screen material), niagara (optional system).
def g(shape, radius, count, size=10.0, life=0.4, color="Cyan", slices=0.35, churn=0.4, up=0.0):
    return {"shape": shape, "radius": radius, "count": count, "size": size, "life": life, "color": color,
            "slices": slices, "churn": churn, "up": up}


CUES = {
    "Weapon.Trail": ("loop", g("Sphere", 14, 6, 4, 0, churn=0.7), {"attach": True}),
    "Weapon.HitHero": ("burst", g("Burst", 45, 10, 6, 0.25), {}),
    "Weapon.HitWorld": ("burst", g("Burst", 30, 8, 5, 0.2), {}),
    "Corruption.Stack": ("burst", g("Column", 60, 16, 8, 0.35, "Magenta"), {"attach": True}),
    "Corruption.Crashed": ("screen", g("Column", 80, 36, 10, 0, "Magenta", churn=0.6), {"attach": True, "pp": "MI_PP_Glitch_Crash"}),
    # Floor: glitch tiles over the whole zone, a sweeping scanline, a flickering wall on the edge (2026-12-06).
    "PacketLoss.Zone": ("loop", g("Floor", 300, 320, 16, 0, "Magenta", slices=0.4, churn=0.3), {"stay": True, "radius": 300.0}),
    "PacketLoss.Pulse": ("burst", g("Column", 50, 10, 7, 0.3, "Magenta"), {"attach": True}),
    "StackOverflow.Cast": ("burst", g("Ring", 1000, 120, 18, 0.5, "Magenta"), {"radius": 1000.0}),
    "StackOverflow.Pop": ("burst", g("Burst", 130, 40, 11, 0.45, "Magenta"), {}),
    "Rollback.Depart": ("burst", g("Column", 90, 44, 10, 0.6, slices=0.6), {}),
    "Rollback.Arrive": ("burst", g("Burst", 110, 44, 10, 0.5), {}),
    "Rollback.Echo": ("loop", g("Column", 55, 14, 7, 0, slices=0.7, churn=0.5), {"attach": True}),
    "BlueScreen.Cast": ("burst", g("Ring", 800, 120, 18, 0.6, "Blue"), {"radius": 800.0}),
    "BlueScreen.Crash": ("loop", g("Column", 80, 34, 10, 0, "Blue", churn=0.3), {"attach": True}),
    "BlueScreen.Screen": ("screen", None, {"attach": True, "pp": "MI_PP_BlueScreen"}),
}

SHAPES = {"Sphere": "SPHERE", "Ring": "RING", "Column": "COLUMN", "Burst": "BURST", "Floor": "FLOOR"}
# Second colour mixed into each palette.
SECOND = {"Cyan": "Magenta", "Magenta": "Cyan", "Blue": "Cyan"}


def tag(role):
    return f"GameplayCue.HeroKit.Patch.{role}"


def glitch_settings(spec):
    settings = unreal.ZL_GlitchBlocksSettings()
    if not spec:
        settings.set_editor_property("enabled", False)
        return settings
    settings.set_editor_property("enabled", True)
    settings.set_editor_property("shape", getattr(unreal.ZL_GlitchShape, SHAPES[spec["shape"]]))
    settings.set_editor_property("radius", float(spec["radius"]))
    settings.set_editor_property("count", int(spec["count"]))
    settings.set_editor_property("block_size", float(spec["size"]))
    settings.set_editor_property("lifetime", float(spec["life"]))
    settings.set_editor_property("slice_chance", float(spec["slices"]))
    settings.set_editor_property("churn", float(spec["churn"]))
    settings.set_editor_property("up_offset", float(spec["up"]))
    settings.set_editor_property("material", unreal.load_asset(f"{MATS}/MI_Glitch_Block_{spec['color']}"))
    settings.set_editor_property("second_material", unreal.load_asset(f"{MATS}/MI_Glitch_Block_{SECOND[spec['color']]}"))
    settings.set_editor_property("second_share", 0.3)
    return settings


def build_cues():
    ensure_dir(FX)
    parents = {"burst": native("ZL_GCN_KitBurst"), "loop": native("ZL_GCN_KitLoop"), "screen": native("ZL_GCN_ScreenEffect")}
    for role, (kind, glitch, extra) in CUES.items():
        name = "GCN_" + role.replace(".", "_")
        bp = blueprint(FX, name, parents[kind])
        if not bp:
            continue
        obj = cdo(bp)
        where = f"cue {role}"
        try:
            obj.set_editor_property("gameplay_cue_tag", make_tag(tag(role)))
            visual = obj.get_editor_property("visual")
            system = extra.get("niagara")
            visual.set_editor_property("niagara_system", unreal.load_asset(NS + system) if system else None)
            visual.set_editor_property("scale", 1.0)
            visual.set_editor_property("attach_to_target", bool(extra.get("attach", False)))
            visual.set_editor_property("stay_at_cue_location", bool(extra.get("stay", False)))
            visual.set_editor_property("scale_with_radius", "radius" in extra)
            if "radius" in extra:
                visual.set_editor_property("reference_radius", float(extra["radius"]))
            visual.set_editor_property("glitch", glitch_settings(glitch))
            obj.set_editor_property("visual", visual)
            if kind == "screen":
                obj.set_editor_property("post_process_material", unreal.load_asset(f"{MATS}/{extra['pp']}"))
        except Exception as exc:
            fail(f"{where}: {exc}")
        save(bp)
    build_disintegrate_cue()
    log(f"{len(CUES) + 1} cues")


def build_disintegrate_cue():
    """GCN_Rollback_Travel (UZL_GCN_Disintegrate): Patch breaks into blocks that stream along his rewind path and rebuild
    him at the end. Executed with RawMagnitude = the travel time. Tuning lives in its Settings (defaults in C++)."""
    bp = blueprint(FX, "GCN_Rollback_Travel", native("ZL_GCN_Disintegrate"))
    if not bp:
        return
    obj = cdo(bp)
    try:
        obj.set_editor_property("gameplay_cue_tag", make_tag(tag("Rollback.Travel")))
        settings = obj.get_editor_property("settings")
        settings.set_editor_property("material", unreal.load_asset(f"{MATS}/MI_Glitch_Block_Cyan"))
        settings.set_editor_property("second_material", unreal.load_asset(f"{MATS}/MI_Glitch_Block_Magenta"))
        settings.set_editor_property("second_share", 0.3)
        settings.set_editor_property("shapes", SHAPE_MESHES)
        # Tuned in the editor 2026-12-06: lots of shapes, wide size range, long trail.
        settings.set_editor_property("count", 280)
        settings.set_editor_property("block_size_min", 3.0)
        settings.set_editor_property("block_size_max", 18.0)
        settings.set_editor_property("grid_snap", 3.0)
        settings.set_editor_property("trail_lag", 0.7)
        settings.set_editor_property("stream_radius", 45.0)
        settings.set_editor_property("recombine_time", 0.4)
        obj.set_editor_property("settings", settings)
    except Exception as exc:
        fail(f"cue Rollback.Travel: {exc}")
    save(bp)


# ---- abilities -------------------------------------------------------------------------------------------------------


def ability(name, cls, values):
    folder = f"{ROOT}/Abilities/{name}"
    ensure_dir(folder)
    bp = blueprint(folder, f"BP_Patch_{name}", native(cls))
    if not bp:
        return None, folder
    obj = cdo(bp)
    set_props(obj, values, f"BP_Patch_{name}")
    save(bp)
    log(f"ability {name}")
    return generated(bp), folder


def build_abilities():
    out = {}
    out["Corruption"], _ = ability("Corruption", "ZL_Patch_Corruption", {
        "stack_cue": kit_cue(tag("Corruption.Stack")), "crashed_cue": kit_cue(tag("Corruption.Crashed"), 1.5)})

    # Kit order (2026-12-06): Packet Loss (slot 1, secondary key), Rollback (slot 2, ability 1), Stack Overflow
    # (slot 3, ability 2), Blue Screen (ult). Slot drives the HUD position and charges.
    out["PacketLoss"], _ = ability("PacketLoss", "ZL_Patch_PacketLoss", {
        "zone_cue": kit_cue(tag("PacketLoss.Zone"), 5.0), "pulse_cue": kit_cue(tag("PacketLoss.Pulse")),
        "slot": unreal.GameplayAbilitySlot.ABILITY_SLOT1})
    out["StackOverflow"], _ = ability("StackOverflow", "ZL_Patch_StackOverflow", {
        "cast_cue": kit_cue(tag("StackOverflow.Cast")), "pop_cue": kit_cue(tag("StackOverflow.Pop")),
        "slot": unreal.GameplayAbilitySlot.ABILITY_SLOT3})
    folder = f"{ROOT}/Abilities/Rollback"
    ensure_dir(folder)
    echo = blueprint(folder, "BP_Patch_RollbackEcho", native("ZL_Patch_RollbackEcho"))
    set_props(cdo(echo), {"body_material": unreal.load_asset(f"{MATS}/MI_Glitch_Echo"),
                          "loop_cue": make_tag(tag("Rollback.Echo"))}, "BP_Patch_RollbackEcho")
    save(echo)
    out["Rollback"], _ = ability("Rollback", "ZL_Patch_Rollback", {
        "echo_class": generated(echo),
        "depart_cue": kit_cue(tag("Rollback.Depart")), "arrive_cue": kit_cue(tag("Rollback.Arrive")),
        "travel_cue": kit_cue(tag("Rollback.Travel")),
        "slot": unreal.GameplayAbilitySlot.ABILITY_SLOT2})
    out["BlueScreen"], _ = ability("BlueScreen", "ZL_Patch_BlueScreen", {
        "cast_cue": kit_cue(tag("BlueScreen.Cast")), "crash_cue": kit_cue(tag("BlueScreen.Crash"), 2.0),
        "screen_cue": kit_cue(tag("BlueScreen.Screen"), 2.0)})
    return out


# ---- hero ------------------------------------------------------------------------------------------------------------

def build_weapon():
    folder = f"{ROOT}/Weapon"
    ensure_dir(folder)
    bullets = []
    for suffix in ("", "_Server"):
        bp = duplicate(f"{TEMPLATE}/Weapon/BP_Tempest_Bullet{suffix}", folder, f"BP_Patch_Bullet{suffix}")
        if bp:
            set_props(cdo(bp), {"trail_cue": make_tag(tag("Weapon.Trail")),
                                "hit_character_cue": make_tag(tag("Weapon.HitHero")),
                                "hit_world_cue": make_tag(tag("Weapon.HitWorld"))}, f"BP_Patch_Bullet{suffix}")
            save(bp)
        bullets.append(bp)
    weapon = duplicate(f"{TEMPLATE}/Weapon/BP_Tempest_Weapon", folder, "BP_Patch_Weapon")
    if weapon and all(bullets):
        set_props(cdo(weapon), {"projectile_class": generated(bullets[0]), "server_projectile_class": generated(bullets[1]),
                                "ability_name": "Patch weapon"}, "BP_Patch_Weapon")
        save(weapon)
    return generated(weapon) if weapon else None


def add_hero_row(da, name="Patch"):
    table = EAL.load_asset(HERO_LIST)
    rows = [str(r) for r in unreal.DataTableFunctionLibrary.get_data_table_row_names(table)]
    if name in rows:
        return
    data = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    template = next((r for r in data if r.get("Name") == "Tempest"), data[0])
    row = dict(template)
    row["Name"] = name
    for key in row:
        if key.lower() == "heroasset":
            row[key] = da.get_path_name()
    data.append(row)
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(data)):
        fail("DT_HeroList fill failed")
        return
    save(table)
    log(f"DT_HeroList row {name}")


# Patch loadouts (secondary, ability 1, ability 2, ult). Kit chosen 2026-12-06.
LOADOUTS = {
    "Patch": ("PacketLoss", "Rollback", "StackOverflow", "BlueScreen",
              "A walking bug. Glitches enemies, rolls back his own mistakes, then crashes them."),
}

# Removed 2026-12-06 (kit cut to four): test heroes and the dropped abilities (Lag Spike, Clip Through, Missing Texture,
# Duplicate Entry, Desync; their C++ is gone too). Deleted if still there, with the test heroes' DT_HeroList rows.
REMOVED_HEROES = ("Patch_B", "Patch_C")
REMOVED_ABILITY_DIRS = ("LagSpike", "ClipThrough", "MissingTexture", "DuplicateEntry", "Desync")
REMOVED_CUE_PREFIXES = ("GCN_LagSpike_", "GCN_ClipThrough_", "GCN_MissingTexture_", "GCN_DuplicateEntry_", "GCN_Desync_")
REMOVED_MATERIALS = ("M_Glitch_Checker", "MI_PP_Glitch_Blind", "MI_Glitch_Overlay_Ghost")


def remove_old_content():
    for name in REMOVED_ABILITY_DIRS:
        path = f"{ROOT}/Abilities/{name}"
        if EAL.does_directory_exist(path):
            if EAL.delete_directory(path):
                log(f"deleted {path}")
            else:
                fail(f"couldn't delete {path}")
    for asset in EAL.list_assets(FX, recursive=False):
        short = asset.split("/")[-1].split(".")[0]
        if short.startswith(REMOVED_CUE_PREFIXES) and EAL.delete_asset(asset):
            log(f"deleted {short}")
    for name in REMOVED_MATERIALS:
        if EAL.does_asset_exist(f"{MATS}/{name}") and EAL.delete_asset(f"{MATS}/{name}"):
            log(f"deleted {name}")
    remove_test_heroes()


def remove_test_heroes():
    table = EAL.load_asset(HERO_LIST)
    data = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    kept = [r for r in data if r.get("Name") not in REMOVED_HEROES]
    if len(kept) != len(data):
        if unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(kept)):
            save(table)
            log(f"DT_HeroList removed {len(data) - len(kept)} test row(s)")
        else:
            fail("DT_HeroList test row removal failed")
    for name in REMOVED_HEROES:
        for path in (f"{ROOT}/BP_{name}", f"{ROOT}/DA_{name}_Hero"):
            if EAL.does_asset_exist(path):
                if EAL.delete_asset(path):
                    log(f"deleted {path}")
                else:
                    fail(f"couldn't delete {path}")


def build_hero(abilities):
    ge = duplicate(f"{TEMPLATE}/GE_Tempest_DefaultStats", ROOT, "GE_Patch_DefaultStats")
    if not ge:
        return
    save(ge)
    weapon = build_weapon()
    for name, (secondary, ability_1, ability_2, ult, description) in LOADOUTS.items():
        hero_bp = duplicate(f"{TEMPLATE}/BP_Tempest", ROOT, f"BP_{name}")
        da = duplicate(f"{TEMPLATE}/DA_Tempest_Hero", ROOT, f"DA_{name}_Hero")
        if not (hero_bp and da):
            continue
        hero = cdo(hero_bp)
        defaults = [c for c in hero.get_editor_property("default_abilities")
                    if c and "/Heroes/Tempest/" not in c.get_path_name() and "/Heroes/Patch/" not in c.get_path_name()]
        defaults.append(abilities["Corruption"])
        set_props(hero, {
            "primary_fire_ability": weapon,
            "secondry_fire_ability": abilities[secondary],
            "ability_1": abilities[ability_1],
            "ability_2": abilities[ability_2],
            "ultimate_ability": abilities[ult],
            "default_abilities": defaults,
            "default_gameplay_effect": generated(ge),
        }, f"BP_{name}")
        save(hero_bp)
        set_props(da, {"character_name": name.replace("_", " "), "character_description": description,
                       "character_class": generated(hero_bp), "icon_color": unreal.Color(255, 0, 255, 255)}, f"DA_{name}_Hero")
        save(da)
        add_hero_row(da, name)


def main():
    ensure_dir(ROOT)
    ensure_dir(MATS)
    overlay = make_overlay()
    instance(overlay, "MI_Glitch_Echo", scalars={"Intensity": 0.9, "SliceShift": 12.0})
    block = make_block()
    instance(block, "MI_Glitch_Block_Cyan")
    instance(block, "MI_Glitch_Block_Magenta", vectors={"ColorA": (1.0, 0.0, 1.0, 1.0), "ColorB": (0.0, 1.0, 1.0, 1.0)})
    instance(block, "MI_Glitch_Block_Blue", vectors={"ColorA": (0.0, 0.25, 1.0, 1.0), "ColorB": (1.0, 1.0, 1.0, 1.0)})
    SHAPE_MESHES.extend(make_shapes())
    pp = make_post_process()
    instance(pp, "MI_PP_Glitch_Crash", scalars={"Intensity": 1.0})
    instance(pp, "MI_PP_BlueScreen", scalars={"Intensity": 1.0, "BlueScreen": 1.0})
    build_cues()
    abilities = build_abilities()
    build_hero(abilities)
    remove_old_content()
    log(f"finished with {len(errors)} error(s)")
    for e in errors:
        log("  " + e)


main()
