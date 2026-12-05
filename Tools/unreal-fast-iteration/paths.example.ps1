# Copy to paths.ps1 and edit. Dot-source it before the Invoke-* scripts,
# or set the same environment variables in the calling shell.
# This example is the Xenia laptop slice; change it for any other project.

$env:UE_ROOT        = "C:\Program Files\Epic Games\UE_5.8"
$env:UE_PROJECT     = "C:\Users\Golf\engine-test\unreal\Xenia"
$env:UE_UPROJECT    = "C:\Users\Golf\engine-test\unreal\Xenia\Xenia.uproject"
$env:UE_TARGET      = "XeniaEditor"
$env:UE_GAME_TARGET = "Xenia"
$env:UE_MAP         = "/Game/XeniaSlice"
$env:UE_WORK        = "C:\Users\Golf\engine-test\unreal"
$env:UE_READY_TOKEN = "XeniaSliceReady"
