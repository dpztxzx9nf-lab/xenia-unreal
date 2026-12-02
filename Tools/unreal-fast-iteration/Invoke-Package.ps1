# Outer-loop package. Use Shipping for player-facing builds; skip this in the inner loop.
# Usage:
#   .\Invoke-Package.ps1 -Config Shipping -Out C:\builds\XeniaShipping
#   .\Invoke-Package.ps1 -Config Development -SkipBuild
param(
    [ValidateSet("Development","Shipping","DebugGame")][string]$Config = "Shipping",
    [string]$Out,
    [switch]$SkipBuild,
    [switch]$ForceRecook
)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\Guard.ps1"
Get-UePaths
Confirm-UeMachineReady

if (-not $Out) {
    $Out = Join-Path $env:UE_WORK ("Packaged{0}" -f $Config)
}
$uat = Join-Path $env:UE_ROOT "Engine\Build\BatchFiles\RunUAT.bat"
$log = Join-Path $env:UE_WORK ("uat_{0}.log" -f $Config)
$timePath = Join-Path $env:UE_WORK ("uat_{0}.time.txt" -f $Config)

$args = @(
    "BuildCookRun",
    "-project=$env:UE_UPROJECT",
    "-platform=Win64",
    "-clientconfig=$Config",
    "-noP4",
    "-cook",
    "-stage",
    "-pak",
    "-iostore",
    "-archive",
    "-archivedirectory=$Out",
    "-map=$env:UE_MAP",
    "-unattended",
    "-utf8output",
    "-nocompileeditor"
)
if ($SkipBuild) { $args += "-skipbuild" } else { $args += "-build" }
# UE 5.8 incremental cook is off unless we opt in. A forced recook wipes Saved\Cooked.
if ($ForceRecook) { $args += "-forcerecook=true" } else { $args += "-forcerecook=false" }

$sw = [Diagnostics.Stopwatch]::StartNew()
& $uat @args *> $log
$exit = $LASTEXITCODE
Write-UeTiming -Label "UAT $Config" -Seconds $sw.Elapsed.TotalSeconds -ExitCode $exit -Path $timePath
Select-String -Path $log -Pattern "Build command time|Cook command time|Stage command time|Archive command time|BuildCookRun time|BUILD SUCCESSFUL|Error:" |
    ForEach-Object { $_.Line }
if ($exit -ne 0) { exit $exit }
"packaged -> $Out"
