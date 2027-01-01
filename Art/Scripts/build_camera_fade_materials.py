"""Generate the Orcen camera fade variants using Unreal's Python commandlet."""

import unreal


DEST = "/Game/CameraFade"
MANNY = "/Game/Characters/Mannequins/Materials"
LIBRARY = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary
MASK = unreal.MaterialProperty.MP_OPACITY_MASK
DITHER = "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA.DitherTemporalAA"


def asset(path):
    result = ASSETS.load_asset(path)
    if not result:
        raise RuntimeError(f"Missing asset {path}")
    return result


def duplicate(source, name):
    existing = DEST + "/" + name
    if ASSETS.does_asset_exist(existing):
        return asset(existing)
    result = ASSETS.duplicate_asset(source, existing)
    if not result:
        raise RuntimeError(f"Unable to duplicate {source} to {existing}")
    return result


def connect(source, output, target, pin):
    if not LIBRARY.connect_material_expressions(source, output, target, pin):
        raise RuntimeError(f"Unable to connect {source.get_name()} to {target.get_name()}.{pin}")


def property_input(source, output, prop):
    if not LIBRARY.connect_material_property(source, output, prop):
        raise RuntimeError(f"Unable to connect {source.get_name()} to {prop}")


def parameter(material, kind, name, value, x, y):
    node = LIBRARY.create_material_expression(material, kind, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def add_fade(material, mask_node=None, mask_output=""):
    opacity = parameter(material, unreal.MaterialExpressionScalarParameter, "CameraOpacity", 1.0, -680, 520)
    dither = LIBRARY.create_material_expression(material, unreal.MaterialExpressionMaterialFunctionCall, -480, 520)
    function = unreal.load_object(None, DITHER)
    if not function or not dither.set_material_function(function):
        raise RuntimeError(f"Unable to assign {DITHER} to fade node")
    connect(opacity, "", dither, "Alpha Threshold")
    output = LIBRARY.get_material_expression_output_names(dither)[0]
    if mask_node:
        multiply = LIBRARY.create_material_expression(material, unreal.MaterialExpressionMultiply, -270, 520)
        connect(dither, output, multiply, "A")
        connect(mask_node, mask_output, multiply, "B")
        property_input(multiply, "", MASK)
    else:
        property_input(dither, output, MASK)
    # NullRHI can author and save the graph. The rendering editor compiles
    # the shaders when it loads these assets.
    if "-nullrhi" not in unreal.SystemLibrary.get_command_line().lower():
        errors = LIBRARY.recompile_material(material)
        if errors:
            raise RuntimeError("\n".join(errors))
    if not ASSETS.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError(f"Unable to save {material.get_path_name()}")


def make_manny():
    name = "M_MannyCameraFade"
    path = DEST + "/" + name
    if ASSETS.does_asset_exist(path):
        base = asset(path)
    else:
        base = duplicate(MANNY + "/M_Mannequin", name)
        mask_node = LIBRARY.get_material_property_input_node(base, MASK)
        mask_output = LIBRARY.get_material_property_input_node_output_name(base, MASK)
        if mask_node:
            unreal.log(f"Preserving the Manny opacity mask from {mask_node.get_name()}.{mask_output}")
        add_fade(base, mask_node, mask_output)
    for name in ("MI_Manny_01_New", "MI_Manny_02_New"):
        variant = duplicate(MANNY + "/Manny/" + name, name + "_CameraFade")
        LIBRARY.set_material_instance_parent(variant, base)
        if not ASSETS.save_loaded_asset(variant, only_if_is_dirty=False):
            raise RuntimeError(f"Unable to save {variant.get_path_name()}")


def make_knife():
    name = "M_KnifeCameraFade"
    if ASSETS.does_asset_exist(DEST + "/" + name):
        return
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, DEST, unreal.Material, unreal.MaterialFactoryNew()
    )
    if not material:
        raise RuntimeError("Unable to create knife fade material")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("two_sided", True)
    color = parameter(material, unreal.MaterialExpressionVectorParameter, "BaseColorFactor",
                      unreal.LinearColor(0.18, 0.18, 0.18, 1.0), -480, 0)
    metallic = parameter(material, unreal.MaterialExpressionScalarParameter, "MetallicFactor", 1.0, -480, 160)
    roughness = parameter(material, unreal.MaterialExpressionScalarParameter, "RoughnessFactor", 0.5, -480, 300)
    property_input(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    property_input(metallic, "", unreal.MaterialProperty.MP_METALLIC)
    property_input(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    add_fade(material)


make_manny()
make_knife()
unreal.log("Orcen camera fade materials are ready in " + DEST)
