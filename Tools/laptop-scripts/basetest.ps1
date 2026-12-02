# automated base run (no synthetic input): the -XeniaBaseTest autopilot claims a plot, builds, crafts, upgrades, collects.
# Uses the test save slot only. -Keep reuses the test save (second run = offline production check, e.g. -Args2 "-XeniaOfflineSim=1800").
param([int]$Seconds=150, [string]$Tag='base', [string]$Args2='', [switch]$Keep, [string]$Shots="10,25,40,55,70,85,100,115,130,145")
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; . "$u\fastiter\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
. "$u\verify_idle.ps1"
Wait-Idle
if (-not $Keep) { Remove-Item "$u\Xenia\Saved\SaveGames\XeniaProfile_Test.sav" -ErrorAction SilentlyContinue }
$shotList = $Shots.Split(",") | % { [int]$_ } | ? { $_ -lt $Seconds }
$null = & "$u\fastiter\Invoke-PlayGame.ps1" -GameArgs "-XeniaProfile=Test -XeniaBaseTest $Args2" -Seconds $Seconds -ShotAt $shotList -Tag $Tag -ResX 1600 -ResY 900 2>&1
$log = "$u\Xenia\Saved\Logs\Xenia.log"
Select-String $log -Pattern 'XeniaBase|Error|Ensure|Assertion|Accessed None' | ? { $_.Line -notmatch 'UnifiedErrorTest|XeniaBase collect' } | % Line | % { $_.Substring([Math]::Min(30,$_.Length)) } | select -First 150
"collect_lines=" + (Select-String $log -Pattern 'XeniaBase collect').Count
Select-String $log -Pattern 'XeniaBase collect' | select -Last 3 | % Line
