# packaged (installed build in the install folder) test runs only, no compile/package. -Only picks a subset: menu,camp,cave,base,raid,duel
param([string[]]$Only = @('menu','camp','cave','base','raid','duel'))
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; $f="$u\fastiter"; . "$f\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
$d = $env:XENIA_INSTALL; if (-not $d) { throw "set XENIA_INSTALL to the install folder" }; . "$u\verify_idle.ps1"
$runs = [ordered]@{
  menu = @('-XeniaMenuTour', 22, @(1,6,12,18))
  camp = @('-XeniaCampTest', 120, @(20,40,60,90))
  cave = @('-XeniaCaveTest', 200, @(20,45,70,100,140,180))
  base = @('-XeniaBaseTest', 200, @(10,40,80,105))
  raid = @('-XeniaBaseTest -XeniaRaidTest', 330, @(70,120,170,260,290))
  duel = @('-XeniaMode=duel -XeniaAuto', 30, @(12,24))
}
foreach ($k in ($Only -join ',' -split '[, ]+' | ? { $_ })) {
  if (-not $runs.Contains($k)) { "SKIP unknown $k"; continue }
  $r = $runs[$k]; Wait-Idle
  if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
  # base runs start fresh on the TEST profile only (the player's XeniaProfile.sav and the autotest backup are never touched)
  if ($k -in 'base','raid') { Remove-Item "$env:LOCALAPPDATA\Xenia\Saved\SaveGames\XeniaProfile_Test.sav" -ErrorAction SilentlyContinue }
  $null = & "$f\Invoke-PlayGame.ps1" -Packaged -Exe "$d\Xenia.exe" -GameArgs "-XeniaProfile=Test $($r[0])" -Seconds $r[1] -ShotAt $r[2] -Tag "ship$k" -ResX 1600 -ResY 900 2>&1
  Get-Process Xenia-Win64-Shipping, Xenia -ErrorAction SilentlyContinue | Stop-Process -Force
  "DONE $k $(Get-Date -Format HH:mm:ss)"
}
"ALLDONE"
