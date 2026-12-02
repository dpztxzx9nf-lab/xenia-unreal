param([string]$Zip)
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; $p="$u\Xenia"; $f="$u\fastiter"; . "$f\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
& "$u\compile.ps1" -Zip $Zip
$sw=[Diagnostics.Stopwatch]::StartNew()
& "$f\Invoke-Package.ps1" -Config Shipping -Out "$u\PackagedShipping" 2>&1 | Select -Last 3
"package_s=$([int]$sw.Elapsed.TotalSeconds)"
$d = $env:XENIA_INSTALL; if (-not $d) { throw "set XENIA_INSTALL to the install folder" }
if (-not (Get-Process Xenia* -ErrorAction SilentlyContinue)) { robocopy "$u\PackagedShipping\Windows" $d /E /NFL /NDL /NJH /NJS /NP | Out-Null; Copy-Item "$u\README-ship.txt" "$d\README.txt" -Force; "INSTALLED" } else { "SKIP install: Xenia running" }
# packaged test runs (menu, camp, cave, base, raid+bag, duel) on the TEST profile only
& "$u\shiptests.ps1"
