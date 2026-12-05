# v0.3 handoff: package Shipping and STAGE it (never touches the install folder or the Desktop).
# Then: install-staged.ps1 swaps the stage into the install folder only when Xenia isn't running;
# shiptests.ps1 runs the packaged tests (only when nobody is playing).
param([string]$Zip)
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; $f="$u\fastiter"; . "$f\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
if ($Zip) { & "$u\compile.ps1" -Zip $Zip }
$sw=[Diagnostics.Stopwatch]::StartNew()
& "$f\Invoke-Package.ps1" -Config Shipping -Out "$u\PackagedShipping" 2>&1 | Select -Last 3
"package_s=$([int]$sw.Elapsed.TotalSeconds)"
$h="$u\handoff"; $s="$u\staged\Xenia"
Remove-Item "$u\staged" -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $s | Out-Null
robocopy "$u\PackagedShipping\Windows" $s /E /NFL /NDL /NJH /NJS /NP | Out-Null
Copy-Item "$u\README-ship.txt" "$s\README.txt" -Force; Copy-Item "$h\*" $s -Force
"STAGED $s"
# plain Xenia install zip for the second player: same build without debug symbols
$o="$u\handoff-out"; $c="$o\Xenia-v0.3"
Remove-Item $o -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $c | Out-Null
robocopy $s $c /E /XF *.pdb /NFL /NDL /NJH /NJS /NP | Out-Null
Push-Location $o; tar.exe -a -c -f Xenia-v0.3.zip Xenia-v0.3; Pop-Location
Remove-Item $c -Recurse -Force
"INSTALLZIP $((Get-Item "$o\Xenia-v0.3.zip").Length)"
