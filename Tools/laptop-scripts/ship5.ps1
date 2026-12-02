# v0.3 handoff: compile, package Shipping, install to the Desktop, build the one-file cousin zip, run packaged tests.
param([string]$Zip, [switch]$NoTests)
$u='C:\Users\Golf\engine-test\unreal'; $f="$u\fastiter"; . "$f\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
if ($Zip) { & "$u\compile.ps1" -Zip $Zip }
$sw=[Diagnostics.Stopwatch]::StartNew()
& "$f\Invoke-Package.ps1" -Config Shipping -Out "$u\PackagedShipping" 2>&1 | Select -Last 3
"package_s=$([int]$sw.Elapsed.TotalSeconds)"
$h="$u\handoff"
$d="C:\Users\Golf\Desktop\Xenia-Unreal-Slice"
if (-not (Get-Process Xenia* -ErrorAction SilentlyContinue)) {
  robocopy "$u\PackagedShipping\Windows" $d /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
  Copy-Item "$u\README-ship.txt" "$d\README.txt" -Force; Copy-Item "$h\*" $d -Force; "INSTALLED"
} else { "SKIP install: Xenia running" }
# cousin zip: the same build without debug symbols, plus the guide, firewall helper and checklist
$o="$u\handoff-out"; $c="$o\Xenia-v0.3"
Remove-Item $o -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $c | Out-Null
robocopy "$u\PackagedShipping\Windows" $c /E /XF *.pdb /NFL /NDL /NJH /NJS /NP | Out-Null
Copy-Item "$u\README-ship.txt" "$c\README.txt" -Force; Copy-Item "$h\*" $c -Force
Push-Location $o; tar.exe -a -c -f Xenia-v0.3.zip Xenia-v0.3; Pop-Location
Remove-Item $c -Recurse -Force
"COUSINZIP $((Get-Item "$o\Xenia-v0.3.zip").Length)"
if (-not $NoTests) { & "$u\shiptests.ps1" }
