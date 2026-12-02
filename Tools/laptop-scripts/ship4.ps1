param([string]$Zip)
$u='C:\Users\Golf\engine-test\unreal'; $p="$u\Xenia"; $f="$u\fastiter"; . "$f\paths.ps1"
if (Get-Process | ? { $_.ProcessName -match 'Fortnite|^obs' }) { "ABORT gaming"; exit 2 }
& "$u\compile.ps1" -Zip $Zip
$sw=[Diagnostics.Stopwatch]::StartNew()
& "$f\Invoke-Package.ps1" -Config Shipping -Out "$u\PackagedShipping" 2>&1 | Select -Last 3
"package_s=$([int]$sw.Elapsed.TotalSeconds)"
$d="C:\Users\Golf\Desktop\Xenia-Unreal-Slice"
if (-not (Get-Process Xenia* -ErrorAction SilentlyContinue)) { robocopy "$u\PackagedShipping\Windows" $d /MIR /NFL /NDL /NJH /NJS /NP | Out-Null; Copy-Item "$u\README-ship.txt" "$d\README.txt" -Force; "INSTALLED" } else { "SKIP install: Xenia running" }
. "$u\verify_idle.ps1"; Wait-Idle
$null = & "$f\Invoke-PlayGame.ps1" -Packaged -Exe "$d\Xenia.exe" -GameArgs "-XeniaProfile=Test -XeniaMenuTour" -Seconds 22 -ShotAt @(1,6,12,18) -Tag shipmenu -ResX 1600 -ResY 900 2>&1
Wait-Idle
$null = & "$f\Invoke-PlayGame.ps1" -Packaged -Exe "$d\Xenia.exe" -GameArgs "-XeniaProfile=Test -XeniaCampTest" -Seconds 120 -ShotAt @(20,40,60,90) -Tag shipcamp -ResX 1600 -ResY 900 2>&1
Wait-Idle
$null = & "$f\Invoke-PlayGame.ps1" -Packaged -Exe "$d\Xenia.exe" -GameArgs "-XeniaProfile=Test -XeniaCaveTest" -Seconds 200 -ShotAt @(20,45,70,100,140,180) -Tag shipcave -ResX 1600 -ResY 900 2>&1
Wait-Idle
$null = & "$f\Invoke-PlayGame.ps1" -Packaged -Exe "$d\Xenia.exe" -GameArgs "-XeniaProfile=Test -XeniaMode=duel -XeniaAuto" -Seconds 30 -ShotAt @(12,24) -Tag shipduel -ResX 1600 -ResY 900 2>&1
"ALLDONE"
