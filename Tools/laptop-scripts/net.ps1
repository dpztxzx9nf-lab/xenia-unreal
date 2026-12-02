# Two -game instances on this PC: a listen-server host and a client joining 127.0.0.1. No real input; both run -XeniaAuto.
param([string]$Mode = "coop", [int]$Seconds = 50, [string]$Tag = "net", [string]$HostArgs = "", [string]$ShotAt = "20,35")
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; $p="$u\Xenia"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
$ed='C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'
Add-Type -AssemblyName System.Drawing
$hl="$u\$Tag-host.log"; $cl="$u\$Tag-client.log"; Remove-Item $hl,$cl -ErrorAction SilentlyContinue
$common = @('-game','-windowed','-ResX=960','-ResY=540','-nosplash','-XeniaAuto','-ExecCmds=t.MaxFPS 120')
$hc = if ($HostArgs -match 'XeniaCampTest|XeniaBaseTest') { $common | ? { $_ -ne '-XeniaAuto' } } else { $common }
. "$u\verify_idle.ps1"; Wait-Idle
$h = Start-Process $ed -ArgumentList (@("$p\Xenia.uproject", "/Game/XeniaSlice?listen?mode=$Mode", '-WinX=0', '-WinY=0', "-abslog=$hl") + $hc + @('-XeniaProfile=TestHost') + @($HostArgs -split ' ' | ? { $_ })) -PassThru
Start-Sleep 14
$c = Start-Process $ed -ArgumentList (@("$p\Xenia.uproject", '127.0.0.1', '-WinX=962', '-WinY=0', "-abslog=$cl", '-XeniaProfile=TestClient') + $common) -PassThru
$t0 = Get-Date
foreach ($s in ($ShotAt.Split(',') | % { [int]$_ })) {
  while (((Get-Date) - $t0).TotalSeconds -lt $s) { Start-Sleep -Milliseconds 200 }
  $bmp = New-Object Drawing.Bitmap 1930, 580; $g = [Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen(0,0,0,0,$bmp.Size)
  $bmp.Save("$u\shots\$Tag-$s.png"); $g.Dispose(); $bmp.Dispose()
}
while (((Get-Date) - $t0).TotalSeconds -lt $Seconds) { Start-Sleep 1 }
foreach ($x in $c, $h) { if (-not $x.HasExited) { $null = $x.CloseMainWindow(); if (-not $x.WaitForExit(6000)) { Stop-Process -Id $x.Id -Force } } }
"--- host"; Select-String $hl -Pattern 'XeniaAuto t=|XeniaFeed|XeniaBanner|XeniaCamp |XeniaLoot|XeniaCampTest t=\d*0 |XeniaBaseTest|XeniaBase |Join succeeded|Login request|NetworkFailure|TravelFailure|Error:' | ? { $_.Line -notmatch 'UnifiedErrorTest' } | Select -Last 40 | % Line
"--- client"; Select-String $cl -Pattern 'XeniaAuto t=|XeniaFeed|XeniaBanner|ClientGetLoot|Welcomed by server|NetworkFailure|TravelFailure|Error:' | ? { $_.Line -notmatch 'UnifiedErrorTest' } | Select -Last 14 | % Line
