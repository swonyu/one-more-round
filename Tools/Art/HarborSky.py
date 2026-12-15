"""Build two unlit, camera-relative sky materials for the waterfront."""
import os
from pathlib import Path
import unreal as u

ed = u.EditorAssetLibrary
graph = u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
folder = Path(os.environ.get("ROUND_PACKED", Path(__file__).resolve().parent/"Baked"))
directory = "/Game/Materials"
ed.make_directory(directory)


def read_cube(name):
    package = directory + "/" + name
    if not ed.does_asset_exist(package) or os.environ.get("ROUND_REPACK") == "1":
        path = folder/(name+".hdr")
        if not path.is_file():
            raise FileNotFoundError(path)
        task = u.AssetImportTask()
        for prop, value in {
            "filename":str(path), "automated":True, "destination_path":directory,
            "destination_name":name, "replace_existing":True, "save":True
        }.items():
            task.set_editor_property(prop, value)
        tools.import_asset_tasks([task])
    cube = ed.load_asset(package)
    if not isinstance(cube, u.TextureCube):
        raise TypeError(f"{name} expected a Radiance longlat cubemap but got {cube}")
    cube.set_editor_property("max_texture_size", 1024)
    cube.set_editor_property("srgb", False)
    cube.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_HDR_COMPRESSED)
    cube.set_editor_property("never_stream", True)
    ed.save_loaded_asset(cube, False)
    u.log("TIDEWAY sky cubemap "+name)
    return cube


def sky(name, period, gain):
    texture = read_cube(name)
    output = "M_Harbor" + period
    path = directory + "/" + output
    material = ed.load_asset(path) if ed.does_asset_exist(path) else tools.create_asset(
        output, directory, u.Material, u.MaterialFactoryNew())
    graph.delete_all_material_expressions(material)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("is_sky", True)

    def node(kind, x, y, **attributes):
        item = graph.create_material_expression(material, getattr(u, "MaterialExpression"+kind), x,y)
        for key, value in attributes.items():
            item.set_editor_property(key, value)
        return item

    inputs = {
        "ViewBack":node("CameraVectorWS", -950, -270),
        "Clouds":node("TextureObjectParameter", -950, -80, parameter_name="Clouds",
                      texture=texture, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR),
        "Radiance":node("ScalarParameter", -950, 240, parameter_name="Radiance", default_value=gain),
        "Heading":node("ScalarParameter", -950, 415, parameter_name="Heading", default_value=0.0)
    }
    pins = []
    for key in inputs:
        pin = u.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    shader = node("Custom", -375, -90, description="Camera relative harbor light", inputs=pins,
                  code=Path(__file__).with_name("HarborSky.ush").read_text(),
                  output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    for key,item in inputs.items():
        if not graph.connect_material_expressions(item, "", shader, key):
            raise RuntimeError("Missing sky input "+key)
    if not graph.connect_material_property(shader,"",u.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Connecting the sky radiance failed")
    if os.environ.get("OMR_DEFER_SKY") != "1":
        graph.recompile_material(material)
    if not ed.save_loaded_asset(material, False):
        raise RuntimeError("Could not save "+output)
    u.log("TIDEWAY saved sky "+output)


sky("QwantaniMorning", "Morning", 1.24)
sky("QwantaniSunset", "Sunset", .55)
