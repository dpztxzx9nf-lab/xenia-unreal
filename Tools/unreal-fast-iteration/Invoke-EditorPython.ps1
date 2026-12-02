# Headless UnrealEditor-Cmd Python script (asset / level edits). Default -nullrhi.
# Usage:
#   .\Invoke-EditorPython.ps1 -Script $env:UE_PROJECT\Scripts\BuildSlice.py
#   .\Invoke-EditorPython.ps1 -Script .\Import-Assets.py -NeedRhi
param(
    [Parameter(Mandatory=$true)][string]$Script,
    [string]$DonePattern = "DONE",
    [switch]$NeedRhi
)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\Guard.ps1"
Get-UePaths
Confirm-UeMachineReady

$cmd = Join-Path $env:UE_ROOT "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$log = Join-Path $env:UE_WORK "editor_python.log"
$timePath = Join-Path $env:UE_WORK "editor_python.time.txt"
$flags = @($env:UE_UPROJECT, "-ExecutePythonScript=$Script", "-unattended", "-nosplash", "-stdout", "-FullStdOutLogOutput")
if (-not $NeedRhi) { $flags += "-nullrhi" }

$sw = [Diagnostics.Stopwatch]::StartNew()
& $cmd @flags 2>&1 | Tee-Object -FilePath $log | Out-Null
$exit = $LASTEXITCODE
Write-UeTiming -Label "EditorPython" -Seconds $sw.Elapsed.TotalSeconds -ExitCode $exit -Path $timePath

$err = Select-String -Path $log -Pattern "LogPython: Error|Traceback" | Select-Object -First 10
$done = Select-String -Path $log -Pattern $DonePattern | Select-Object -Last 5
$err | ForEach-Object { $_.Line }
$done | ForEach-Object { $_.Line }
if ($err) { exit 1 }
# UE can exit non-zero on asset warnings; succeed if the script logged its token.
if ($done) { exit 0 }
exit $exit
