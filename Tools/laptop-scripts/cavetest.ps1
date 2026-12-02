# automated cave run (no synthetic input): the -XeniaCaveTest autopilot walks each cave, mines, digs, rides the updraft.
# Uses the test save slot. Waits (max 3 min) for the player to be idle 2 min first.
param([int]$Seconds=300, [string]$Tag='cave', [string]$Args2='', [int[]]$Shots=@(12, 30, 50, 75, 100, 130, 160, 190, 220, 250, 280))
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; . "$u\fastiter\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
. "$u\verify_idle.ps1"
Wait-Idle
Remove-Item "$u\Xenia\Saved\SaveGames\XeniaProfile_Test.sav" -ErrorAction SilentlyContinue
$shots = $Shots | ? { $_ -lt $Seconds }
$null = & "$u\fastiter\Invoke-PlayGame.ps1" -GameArgs "-XeniaProfile=Test -XeniaCaveTest $Args2" -Seconds $Seconds -ShotAt $shots -Tag $Tag -ResX 1600 -ResY 900 2>&1
$log = "$u\Xenia\Saved\Logs\Xenia.log"
Select-String $log -Pattern 'XeniaCave |XeniaCaves|XeniaCaveTest (go|done|reached|dropped|updraft)|XeniaCamp (populate|alert|cleared)|XeniaNavCheck|Error|Ensure|Assertion' | ? { $_.Line -notmatch 'UnifiedErrorTest' } | % Line | % { $_.Substring([Math]::Min(30,$_.Length)) } | select -First 60
Select-String $log -Pattern 'XeniaCaveTest t=' | ? { $_.Line -match 't=(\d+) ' -and ([int]$matches[1] % 5 -eq 0) } | % Line | % { $_.Substring([Math]::Min(30,$_.Length)) } | select -First 120
"bank_lines=" + (Select-String $log -Pattern 'XeniaOre bank').Count
Select-String $log -Pattern 'XeniaOre bank' | select -Last 1 | % Line
