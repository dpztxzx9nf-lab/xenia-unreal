# Package the Linux build that runs the always-on Xenia server (headless). Development config so it keeps logs.
# Needs: Linux target platform installed for UE 5.8 in the Epic Games Launcher, and LINUX_MULTIARCH_ROOT (v26 toolchain).
param([string]$Out = (Join-Path (Split-Path (Split-Path (Split-Path $PSScriptRoot))) 'linux-server-out'))
$ErrorActionPreference = 'Stop'
$UE = 'C:\Program Files\Epic Games\UE_5.8'
$Proj = Join-Path (Split-Path (Split-Path $PSScriptRoot)) 'Xenia.uproject'
if (Get-Process -Name Fortnite*,obs*,UnrealEditor*,AutomationTool,UnrealBuildTool -ErrorAction SilentlyContinue) { throw 'busy: gaming, streaming or another Unreal job is running' }
if (-not $env:LINUX_MULTIARCH_ROOT) { $env:LINUX_MULTIARCH_ROOT = [Environment]::GetEnvironmentVariable('LINUX_MULTIARCH_ROOT','Machine') }
if (-not $env:LINUX_MULTIARCH_ROOT) { $env:LINUX_MULTIARCH_ROOT = [Environment]::GetEnvironmentVariable('LINUX_MULTIARCH_ROOT','User') }
if (-not $env:LINUX_MULTIARCH_ROOT) { $t = Get-ChildItem 'C:\UnrealToolchains' -Directory -Filter 'v26_*' -ErrorAction SilentlyContinue | Select-Object -First 1; if ($t) { $env:LINUX_MULTIARCH_ROOT = $t.FullName + '\' } }
if (-not $env:LINUX_MULTIARCH_ROOT) { throw 'Linux toolchain missing (LINUX_MULTIARCH_ROOT)' }
$t0 = Get-Date
& "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Proj" -platform=Linux -clientconfig=Development -noP4 -build -cook -stage -pak -iostore -archive "-archivedirectory=$Out" -map=/Game/XeniaSlice -unattended -utf8output -nocompileeditor -forcerecook=false
"exit=$LASTEXITCODE seconds=$([int]((Get-Date)-$t0).TotalSeconds)"
