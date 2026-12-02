# Dot-source from the other scripts. Abort if the machine is busy.
# Usage: . "$PSScriptRoot\Guard.ps1"; Confirm-UeMachineReady
function Confirm-UeMachineReady {
    param(
        [switch]$AllowGame  # allow an already-running game only when you intend to attach; default is abort
    )
    $gaming = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match 'Fortnite|^obs$' }
    if ($gaming) {
        Write-Error "ABORT: gaming/streaming process running ($($gaming.ProcessName -join ', '))"
        exit 2
    }
    $busyNames = @('UnrealEditor','UnrealEditor-Cmd','UnrealBuildTool','AutomationTool','LiveCodingConsole')
    if (-not $AllowGame) { $busyNames += @('Xenia','UnrealGame') }
    $busy = Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $n = $_.ProcessName
        ($busyNames -contains $n) -or ($n -match '^(UnrealEditor|AutomationTool|UnrealBuildTool|LiveCoding)')
    }
    if ($busy) {
        $list = $busy | ForEach-Object { "{0}({1})" -f $_.ProcessName, $_.Id }
        Write-Error "ABORT: Unreal/game already running: $($list -join ', '). Another worker may own this machine."
        exit 3
    }
}

function Stop-LeftoverLiveCoding {
    # Safe to run when the editor is closed and YOU are about to UBT.
    Get-Process LiveCodingConsole -ErrorAction SilentlyContinue | Stop-Process -Force
}

function Get-UePaths {
    $needLoad = $false
    foreach ($k in @('UE_ROOT','UE_PROJECT','UE_UPROJECT','UE_TARGET','UE_MAP','UE_WORK')) {
        if (-not [Environment]::GetEnvironmentVariable($k)) { $needLoad = $true; break }
    }
    if ($needLoad) {
        $local = Join-Path $PSScriptRoot 'paths.ps1'
        if (Test-Path $local) { . $local }
    }
    if (-not $env:UE_ROOT -or -not $env:UE_UPROJECT) {
        Write-Error "Set UE_ROOT and UE_UPROJECT (see paths.example.ps1)."
        exit 4
    }
    if (-not $env:UE_WORK) { $env:UE_WORK = Split-Path $env:UE_PROJECT -Parent }
    if (-not $env:UE_GAME_TARGET) { $env:UE_GAME_TARGET = ($env:UE_TARGET -replace 'Editor$','') }
}

function Write-UeTiming {
    param([string]$Label, [double]$Seconds, [int]$ExitCode, [string]$Path)
    $line = "{0} exit={1} seconds={2}" -f $Label, $ExitCode, ([math]::Round($Seconds, 2))
    $line | Tee-Object -FilePath $Path
}
