import unreal

LOG_PATH = r"L:\GitHub Projects\Astrosol Unreal Main\temp\cleanup_moon_blend.log"


def log(msg):
    unreal.log(str(msg))
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(LOG_PATH, "w", encoding="utf-8").write("cleanup start\n")
for path in (
    "/Game/Astrosol/Terrain/MC_MoonLayers_Basic",
    "/Game/Astrosol/Terrain/MI_MoonLayersBlend_1x",
    "/Game/Astrosol/Terrain/MI_MoonLayersBlend_2x",
    "/Game/Astrosol/Terrain/MI_MoonLayersBlend_3x",
    "/Game/Astrosol/Terrain/MI_MoonLayersBlend_4x",
):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        ok = unreal.EditorAssetLibrary.delete_asset(path)
        log("delete %s -> %s" % (path, ok))
    else:
        log("missing %s" % path)

mat = unreal.EditorAssetLibrary.load_asset("/Game/Astrosol/Materials/Masters/M_MoonLayersBlend")
errors = unreal.MaterialEditingLibrary.get_material_error_expressions(mat)
log("blend material errors=%s" % errors)
collection = unreal.EditorAssetLibrary.load_asset("/Game/Astrosol/Terrain/MC_MoonLayers")
log("collection class=%s max=%s templates=%s layers=%d" % (
    collection.get_class().get_name(),
    collection.get_editor_property("max_materials_to_blend_at_once"),
    collection.get_editor_property("templates").get_path_name() if collection.get_editor_property("templates") else None,
    len(collection.get_editor_property("layers")),
))
log("cleanup done")
