"""Headless Unreal asset import.

Run with Invoke-EditorPython.ps1 -Script Import-Assets.py
or:
  UnrealEditor-Cmd.exe YourGame.uproject -ExecutePythonScript=Import-Assets.py -unattended -nullrhi -nosplash -stdout

Reads UE_IMPORT_DIR (folder of .uasset sources: fbx, gltf, png, wav, ...)
and UE_IMPORT_DEST (Content path, default /Game/Imported).
"""
import os
import unreal

src = os.environ.get("UE_IMPORT_DIR")
dest = os.environ.get("UE_IMPORT_DEST", "/Game/Imported")
done_token = "IMPORT DONE"

def log(msg):
    unreal.log(msg)

if not src or not os.path.isdir(src):
    log("IMPORT ERROR: set UE_IMPORT_DIR to a folder of source files")
    raise SystemExit(1)

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
exts = {".fbx", ".gltf", ".glb", ".obj", ".png", ".jpg", ".jpeg", ".tga", ".wav", ".ogg", ".mp3", ".exr", ".hdr"}
tasks = []
for root, _dirs, files in os.walk(src):
    for name in files:
        ext = os.path.splitext(name)[1].lower()
        if ext not in exts:
            continue
        task = unreal.AssetImportTask()
        task.filename = os.path.join(root, name)
        task.destination_path = dest
        task.automated = True
        task.save = True
        task.replace_existing = True
        tasks.append(task)

if not tasks:
    log("IMPORT ERROR: no supported files in " + src)
    raise SystemExit(1)

asset_tools.import_asset_tasks(tasks)
imported = []
for t in tasks:
    for obj in list(t.imported_object_paths or []):
        imported.append(obj)
        log("IMPORT " + str(t.filename) + " -> " + str(obj))

unreal.EditorAssetLibrary.save_directory(dest, only_if_is_dirty=False, recursive=True)
log("%s count=%d" % (done_token, len(imported)))
