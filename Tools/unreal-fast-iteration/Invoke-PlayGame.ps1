# Launch the uncooked game through the editor (-game). No cook or package.
# Usage:
#   .\Invoke-PlayGame.ps1 -GameArgs "-XeniaDemo" -Seconds 30
#   .\Invoke-PlayGame.ps1 -GameArgs "-XeniaLagTest" -Seconds 20 -Tag lag
#   .\Invoke-PlayGame.ps1 -Packaged -Exe "C:\builds\Windows\Xenia.exe" -GameArgs "-XeniaDemo"
param(
    [string]$GameArgs = "",
    [int[]]$ShotAt = @(5, 9, 16, 24),
    [int]$Seconds = 30,
    [string]$Tag = "demo",
    [int]$ResX = 1600,
    [int]$ResY = 900,
    [switch]$Packaged,
    [string]$Exe
)
$ErrorActionPreference = "Continue"
. "$PSScriptRoot\Guard.ps1"
Get-UePaths
Confirm-UeMachineReady

Add-Type -AssemblyName System.Drawing
$shotDir = Join-Path $env:UE_WORK "shots"
New-Item -ItemType Directory -Force -Path $shotDir | Out-Null

$procName = $env:UE_GAME_TARGET
if ($Packaged) {
    if (-not $Exe) { $Exe = Join-Path $env:UE_WORK "PackagedSlice\Windows\$($env:UE_GAME_TARGET).exe" }
    $logDir = Join-Path (Split-Path $Exe -Parent) "$($env:UE_GAME_TARGET)\Saved\Logs"
    $csvRoot = Join-Path (Split-Path $Exe -Parent) "$($env:UE_GAME_TARGET)\Saved"
} else {
    $Exe = Join-Path $env:UE_ROOT "Engine\Binaries\Win64\UnrealEditor.exe"
    $logDir = Join-Path $env:UE_PROJECT "Saved\Logs"
    $csvRoot = Join-Path $env:UE_PROJECT "Saved"
    $procName = "UnrealEditor"
}

Remove-Item "$logDir\*" -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
New-Item -ItemType Directory -Force -Path "$csvRoot\Profiling\CSV" | Out-Null
Remove-Item "$csvRoot\Profiling\CSV\*" -Force -ErrorAction SilentlyContinue
Remove-Item "$csvRoot\input_lag.json" -Force -ErrorAction SilentlyContinue

$exec = 'r.VSync 0,t.MaxFPS 0,csvprofile start,stat unit'
$a = @()
if (-not $Packaged) { $a += @($env:UE_UPROJECT, $env:UE_MAP, "-game") }
$a += @("-windowed", "-ResX=$ResX", "-ResY=$ResY", "-WinX=0", "-WinY=0", "-log", "-nosplash", "-ExecCmds=$exec")
if ($GameArgs) { $a += ($GameArgs -split "\s+" | Where-Object { $_ }) }

$sw = [Diagnostics.Stopwatch]::StartNew()
$proc = Start-Process -FilePath $Exe -ArgumentList $a -PassThru
$ready = $null
$token = $env:UE_READY_TOKEN
while ($sw.Elapsed.TotalSeconds -lt 90 -and -not $ready) {
    if ($token) {
        $lf = Get-ChildItem $logDir -Filter *.log -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($lf) {
            try {
                $fs = [IO.File]::Open($lf.FullName, "Open", "Read", "ReadWrite")
                $t = (New-Object IO.StreamReader($fs)).ReadToEnd()
                $fs.Close()
                if ($t -match [regex]::Escape($token)) { $ready = $sw.Elapsed.TotalSeconds }
            } catch {}
        }
    } else {
        Start-Sleep -Milliseconds 200
        if ($sw.Elapsed.TotalSeconds -ge 8) { $ready = $sw.Elapsed.TotalSeconds; break }
    }
    Start-Sleep -Milliseconds 50
}
"ready_after_s=$ready"
$t0 = $sw.Elapsed.TotalSeconds
foreach ($s in $ShotAt) {
    if ($s -gt $Seconds) { continue }
    while (($sw.Elapsed.TotalSeconds - $t0) -lt $s) { Start-Sleep -Milliseconds 50 }
    $bmp = New-Object System.Drawing.Bitmap ($ResX + 20), ($ResY + 40)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
    $bmp.Save((Join-Path $shotDir "$Tag-$s.png"))
    $g.Dispose(); $bmp.Dispose()
}
while (($sw.Elapsed.TotalSeconds - $t0) -lt $Seconds) { Start-Sleep -Milliseconds 200 }

# Only close the process we started (and its children: a packaged Xenia.exe is a stub that spawns *-Shipping.exe).
if ($proc) {
    Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id)" -ErrorAction SilentlyContinue |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
}
if ($proc -and -not $proc.HasExited) {
    $null = $proc.CloseMainWindow()
    if (-not $proc.WaitForExit(5000)) { Stop-Process -Id $proc.Id -Force }
}
Start-Sleep 2

$csv = Get-ChildItem "$csvRoot\Profiling\CSV" -Filter *.csv -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
$fps = $null
if ($csv) {
    $lines = [IO.File]::ReadAllLines($csv.FullName)
    $hdr = $lines[0].Split(",")
    $fi = [array]::IndexOf($hdr, "FrameTime")
    $ft = New-Object System.Collections.Generic.List[double]
    for ($j = 1; $j -lt $lines.Count; $j++) {
        $p = $lines[$j].Split(",")
        if ($fi -ge 0 -and $p.Count -gt $fi) {
            $v = 0.0
            if ([double]::TryParse($p[$fi], [ref]$v)) { $ft.Add($v) }
        }
    }
    $trim = @($ft | Select-Object -Skip 120)
    if ($trim.Count -gt 0) {
        $sum = ($trim | Measure-Object -Sum).Sum
        $sorted = $trim | Sort-Object -Descending
        $n = [math]::Max(1, [math]::Ceiling($sorted.Count * 0.01))
        $worst = ($sorted | Select-Object -First $n | Measure-Object -Average).Average
        $fps = [ordered]@{
            average = [math]::Round(1000.0 * $trim.Count / $sum, 1)
            avgFrameMs = [math]::Round($sum / $trim.Count, 2)
            onePercentLow = [math]::Round(1000.0 / $worst, 1)
            frames = $trim.Count
            csv = $csv.FullName
        }
    }
}
$lag = $null
$lagPath = Join-Path $csvRoot "input_lag.json"
if (Test-Path $lagPath) { $lag = Get-Content $lagPath -Raw | ConvertFrom-Json }

$result = [ordered]@{
    mode = $(if ($Packaged) { "packaged" } else { "game" })
    readyAfterS = $ready
    seconds = $Seconds
    shots = $ShotAt | ForEach-Object { Join-Path $shotDir "$Tag-$_.png" }
    fps = $fps
    inputLag = $lag
}
$out = Join-Path $env:UE_WORK ("play_{0}.json" -f $Tag)
$result | ConvertTo-Json -Depth 6 | Set-Content $out
Get-Content $out
