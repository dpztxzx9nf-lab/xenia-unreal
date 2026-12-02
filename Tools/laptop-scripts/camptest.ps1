# automated camp/loot run (no synthetic input). Waits (max 3 min) for the player to be idle 2 min first.
param([int]$Seconds=150, [string]$Tag='camp', [string]$Args2='')
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; . "$u\fastiter\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
. "$u\verify_idle.ps1"
Wait-Idle
$shots = @(8, 20, 35, 50, 70, 90, 110, 130) | ? { $_ -lt $Seconds }
$null = & "$u\fastiter\Invoke-PlayGame.ps1" -GameArgs "-XeniaProfile=Test -XeniaCampTest $Args2" -Seconds $Seconds -ShotAt $shots -Tag $Tag -ResX 1600 -ResY 900 2>&1
$log = "$u\Xenia\Saved\Logs\Xenia.log"
Select-String $log -Pattern 'XeniaAI tree|XeniaCamps|XeniaCamp |XeniaLoot|XeniaBanner|XeniaFeed|Error|Ensure|Assertion' | % Line | % { $_.Substring([Math]::Min(30,$_.Length)) } | select -First 80
Select-String $log -Pattern 'XeniaAI eqs' | select -First 6 | % Line
"eqs_count=" + (Select-String $log -Pattern 'XeniaAI eqs').Count + " flee_count=" + (Select-String $log -Pattern 'XeniaAI flee').Count
Select-String $log -Pattern 'XeniaCamp(Test|Diag) t=' | ? { $_.Line -match 't=(\d+)' -and ([int]$matches[1] % 10 -eq 0) } | % Line | % { $_.Substring([Math]::Min(30,$_.Length)) }
