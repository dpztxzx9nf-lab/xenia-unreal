# Incremental UnrealBuildTool for the Editor target (required by -game launches).
# Usage:
#   .\Invoke-UbtIncremental.ps1
#   .\Invoke-UbtIncremental.ps1 -Zip C:\work\src.zip
#   .\Invoke-UbtIncremental.ps1 -Target Xenia Win64 Shipping
param(
    [string]$Zip,
    [string]$Target,          # default: $env:UE_TARGET (Editor)
    [string]$Platform = "Win64",
    [string]$Config = "Development",
    [switch]$KillLiveCoding
)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\Guard.ps1"
Get-UePaths
Confirm-UeMachineReady
if ($KillLiveCoding) { Stop-LeftoverLiveCoding }

if ($Zip) {
    $in = Join-Path $env:UE_WORK "_in"
    Remove-Item $in -Recurse -Force -ErrorAction SilentlyContinue
    Expand-Archive $Zip -DestinationPath $in -Force
    Get-ChildItem $in -Recurse -File | ForEach-Object {
        $name = $_.Name
        if ($_.Extension -eq ".py") {
            $dstDir = Join-Path $env:UE_PROJECT "Scripts"
        } else {
            $dstDir = Join-Path $env:UE_PROJECT ("Source\{0}" -f $env:UE_GAME_TARGET)
        }
        New-Item -ItemType Directory -Force -Path $dstDir | Out-Null
        $dst = Join-Path $dstDir $name
        Copy-Item $_.FullName $dst -Force
        (Get-Item $dst).LastWriteTime = Get-Date   # zip mtimes would skip UBT
        "copied $name"
    }
}

if (-not $Target) { $Target = $env:UE_TARGET }
$buildBat = Join-Path $env:UE_ROOT "Engine\Build\BatchFiles\Build.bat"
$timePath = Join-Path $env:UE_WORK ("ubt_{0}_{1}.time.txt" -f $Target, $Config)
$sw = [Diagnostics.Stopwatch]::StartNew()
& $buildBat $Target $Platform $Config "-Project=$env:UE_UPROJECT" -WaitMutex 2>&1 |
    Select-String "error|Error|Result:|Total execution time" |
    ForEach-Object { $_.Line }
$exit = $LASTEXITCODE
Write-UeTiming -Label "UBT $Target $Config" -Seconds $sw.Elapsed.TotalSeconds -ExitCode $exit -Path $timePath
if ($exit -ne 0) { exit $exit }
