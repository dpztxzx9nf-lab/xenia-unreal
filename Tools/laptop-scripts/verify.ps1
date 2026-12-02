# compile, then automated runs only (no synthetic input). Waits (max 3 min) for the player to be idle 2 min before opening game windows.
param([string]$Zip)
$u = if ($env:XENIA_WORK) { $env:XENIA_WORK } else { Split-Path (Split-Path (Split-Path $PSScriptRoot)) }; . "$u\fastiter\paths.ps1"
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Idle2 {
 [StructLayout(LayoutKind.Sequential)] struct LII { public uint cbSize; public uint dwTime; }
 [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref LII p);
 public static double Seconds() { var l = new LII(); l.cbSize = (uint)Marshal.SizeOf(l); GetLastInputInfo(ref l); return ((uint)Environment.TickCount - l.dwTime) / 1000.0; }
}
'@
function Wait-Idle { $t=Get-Date; while ([Idle2]::Seconds() -lt 120 -and ((Get-Date)-$t).TotalSeconds -lt 180) { Start-Sleep 5 }; "idle_s=$([Idle2]::Seconds())" }
& "$u\compile.ps1" -Zip $Zip
Wait-Idle
$null = & "$u\fastiter\Invoke-PlayGame.ps1" -GameArgs "-XeniaProfile=Test -XeniaMenuTour" -Seconds 22 -ShotAt @(1,3,6,9,12,15,18) -Tag menu -ResX 1600 -ResY 900 2>&1
Select-String "$u\Xenia\Saved\Logs\Xenia.log" -Pattern 'XeniaMenuTour' | Select -Last 2 | % Line
Wait-Idle
$null = & "$u\fastiter\Invoke-PlayGame.ps1" -GameArgs "-XeniaProfile=Test -XeniaMode=duel -XeniaAuto" -Seconds 60 -ShotAt @(10,30,50) -Tag duel -ResX 1600 -ResY 900 2>&1
Select-String "$u\Xenia\Saved\Logs\Xenia.log" -Pattern 'XeniaBanner|XeniaFeed' | Select -Last 14 | % Line
Select-String "$u\Xenia\Saved\Logs\Xenia.log" -Pattern 'XeniaAuto t=' | Select -Last 2 | % Line
