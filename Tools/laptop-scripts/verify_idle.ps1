Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Idle3 {
 [StructLayout(LayoutKind.Sequential)] struct LII { public uint cbSize; public uint dwTime; }
 [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref LII p);
 public static double Seconds() { var l = new LII(); l.cbSize = (uint)Marshal.SizeOf(l); GetLastInputInfo(ref l); return ((uint)Environment.TickCount - l.dwTime) / 1000.0; }
}
'@
function Wait-Idle { $t=Get-Date; while ([Idle3]::Seconds() -lt 120 -and ((Get-Date)-$t).TotalSeconds -lt 180) { Start-Sleep 5 }; "idle_s=$([Idle3]::Seconds())" }
