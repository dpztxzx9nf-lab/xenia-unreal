# Turns on "Used with Instanced Static Meshes" for every base material in /Game/Xenia/Materials, so instanced plants,
# rocks and landmarks get their real colours instead of the engine's grey default material (December 5, 2026).
# Run in the editor (no window):
#   UnrealEditor-Cmd.exe Xenia.uproject -ExecutePythonScript="<repo>/Tools/generators/fix_ism_usage.py" -unattended -nullrhi -nosplash
# Done token: "XeniaGen ISM DONE".
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
for path in EAL.list_assets('/Game/Xenia/Materials', recursive=True, include_folder=False):
    a = EAL.load_asset(path)
    if not isinstance(a, unreal.Material):
        continue
    if a.get_editor_property('used_with_instanced_static_meshes'):
        unreal.log('XeniaGen ISM ok ' + path)
        continue
    a.set_editor_property('used_with_instanced_static_meshes', True)
    MEL.recompile_material(a)
    EAL.save_loaded_asset(a)
    unreal.log('XeniaGen ISM fixed ' + path)
unreal.log('XeniaGen ISM DONE')
