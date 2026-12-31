# Imports the shared interface fonts and icons into /Game/Astrosol/UI.
import os, unreal

here = os.path.dirname(os.path.abspath(__file__))
tools = unreal.AssetToolsHelpers.get_asset_tools()

def run(src, dest, name, factory=None):
    t = unreal.AssetImportTask()
    t.filename = src
    t.destination_path = dest
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    if factory:
        t.factory = factory
    tools.import_asset_tasks([t])
    return unreal.load_asset(f"{dest}/{name}")

fonts = os.path.join(here, "fonts")
for f in os.listdir(fonts):
    if f.endswith(".ttf"):
        fac = unreal.FontFileImportFactory()
        try:
            fac.set_editor_property("batch_create_font_asset", unreal.BatchCreateFontAsset.NO)
        except Exception as e:
            unreal.log_warning(f"UIIMPORT {e}")
        a = run(os.path.join(fonts, f), "/Game/Astrosol/UI/Fonts", "FF_" + f[:-4].replace("-", "_"), fac)
        unreal.log_warning(f"UIIMPORT {f} -> {a.get_class().get_name() if a else 'FAILED'}")

icons = os.path.join(here, "icons")
for f in os.listdir(icons):
    if f.endswith(".png"):
        a = run(os.path.join(icons, f), "/Game/Astrosol/UI/Icons", f[:-4])
        if a:
            a.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
            a.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            a.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
            a.set_editor_property("never_stream", True)
            unreal.EditorAssetLibrary.save_loaded_asset(a)
        unreal.log_warning(f"UIIMPORT {f} -> {'ok' if a else 'FAILED'}")
