param([string]$Seq, [string]$Tag = "p", [int]$SmallW = 800, [string]$Proc = "Xenia-Win64-Shipping")
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
if (-not ("XIn2" -as [type])) {
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public class XIn2 {
 [StructLayout(LayoutKind.Sequential)] public struct MI { public int dx; public int dy; public uint data; public uint flags; public uint time; public IntPtr extra; }
 [StructLayout(LayoutKind.Sequential)] public struct KI { public ushort vk; public ushort scan; public uint flags; public uint time; public IntPtr extra; }
 [StructLayout(LayoutKind.Explicit)] public struct IN { [FieldOffset(0)] public uint type; [FieldOffset(8)] public MI mi; [FieldOffset(8)] public KI ki; }
 [DllImport("user32.dll")] public static extern uint SendInput(uint n, IN[] i, int sz);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
 [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint c, uint t);
 [StructLayout(LayoutKind.Sequential)] public struct LII { public uint cbSize; public uint dwTime; }
 [DllImport("user32.dll")] public static extern bool GetLastInputInfo(ref LII p);
 [StructLayout(LayoutKind.Sequential)] public struct RC { public int l; public int t; public int r; public int b; }
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RC r);
 public static uint LastInput() { LII l = new LII(); l.cbSize = 8; GetLastInputInfo(ref l); return l.dwTime; }
 public static void Key(ushort vk, bool up) { IN[] a = new IN[1]; a[0].type = 1; a[0].ki.scan = (ushort)MapVirtualKey(vk, 0); a[0].ki.flags = 8u | (up ? 2u : 0u); SendInput(1, a, Marshal.SizeOf(typeof(IN))); }
 public static void Mouse(int dx, int dy, uint f, uint data) { IN[] a = new IN[1]; a[0].type = 0; a[0].mi.dx = dx; a[0].mi.dy = dy; a[0].mi.flags = f; a[0].mi.data = data; SendInput(1, a, Marshal.SizeOf(typeof(IN))); }
}
"@ }
$out = "C:\Users\Golf\engine-test\playtest"
function Fg { $p = 0; [XIn2]::GetWindowThreadProcessId([XIn2]::GetForegroundWindow(), [ref]$p) | Out-Null; try { (Get-Process -Id $p).ProcessName } catch { "?" } }
$sendF = Join-Path $out "lastsend.txt"
function Sent { [string][Environment]::TickCount | Set-Content $sendF }
function Guard { $f = Fg; $script:started = $true; if ($f -ne $Proc) { foreach ($v in 0x57,0x41,0x53,0x44,0x45,0x10,0x20,0x11) { [XIn2]::Key($v, $true) }; [XIn2]::Mouse(0,0,0x0004,0); [XIn2]::Mouse(0,0,0x0010,0); throw "ABORT: foreground is $f" } }
function VK($k) { switch ($k) { "Shift" {0x10} "Ctrl" {0x11} "Space" {0x20} "Esc" {0x1B} "Escape" {0x1B} "Tab" {0x09} "Enter" {0x0D} "Tilde" {0xC0} "One" {0x31} "Two" {0x32} "Three" {0x33} "Four" {0x34} "Five" {0x35} "Six" {0x36} "F1" {0x70} "F2" {0x71} "F3" {0x72} "F4" {0x73} "F5" {0x74} "F6" {0x75} default { [int][char]$k.ToUpper() } } }
function Shot($n) { $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $r = New-Object XIn2+RC; if ([XIn2]::GetWindowRect([XIn2]::GetForegroundWindow(), [ref]$r) -and ($r.r - $r.l) -gt 200 -and ($r.r - $r.l) -lt $b.Width) { $b = New-Object System.Drawing.Rectangle ($r.l + 8), ($r.t + 31), ($r.r - $r.l - 16), ($r.b - $r.t - 39) }; $bm = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($bm); $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size); $g.Dispose(); $f = Join-Path $out ("{0}_{1}.jpg" -f $Tag, $n); $bm.Save($f, [System.Drawing.Imaging.ImageFormat]::Jpeg); $h = [int]($SmallW * $b.Height / $b.Width); $sm = New-Object System.Drawing.Bitmap $bm, $SmallW, $h; $sf = Join-Path $out "now.jpg"; $sm.Save($sf, [System.Drawing.Imaging.ImageFormat]::Jpeg); $sm.Dispose(); $bm.Dispose(); "shot $f" }
# v0.24: no idle wait. The only guard is that Xenia is the foreground window.
Guard
foreach ($c in ($Seq -split ";")) {
  $c = $c.Trim(); if (-not $c) { continue }
  Guard
  $a = $c -split ":"
  switch ($a[0]) {
    "cmd" { $txt = ($c.Substring(4)); [XIn2]::Key(0xC0,$false); Start-Sleep -Milliseconds 40; [XIn2]::Key(0xC0,$true); Start-Sleep -Milliseconds 250; foreach ($ch in $txt.ToCharArray()) { $sh = $false; $v = 0; if ($ch -eq " ") { $v = 0x20 } elseif ($ch -eq ".") { $v = 0xBE } elseif ($ch -eq "-") { $v = 0xBD } elseif ($ch -eq "_") { $v = 0xBD; $sh = $true } elseif ([char]::IsLetterOrDigit($ch)) { $v = [int][char]([string]$ch).ToUpper(); $sh = [char]::IsUpper($ch) }; if ($v -eq 0) { continue }; if ($sh) { [XIn2]::Key(0x10,$false) }; [XIn2]::Key($v,$false); Start-Sleep -Milliseconds 15; [XIn2]::Key($v,$true); if ($sh) { [XIn2]::Key(0x10,$true) }; Start-Sleep -Milliseconds 15 }; [XIn2]::Key(0x0D,$false); Start-Sleep -Milliseconds 30; [XIn2]::Key(0x0D,$true); Start-Sleep -Milliseconds 150 }
    "level" { $up = if ($a.Count -gt 1) { [int]$a[1] } else { 640 }; for ($i = 0; $i -lt 10; $i++) { [XIn2]::Mouse(0, -500, 1, 0); Start-Sleep -Milliseconds 10 }; Start-Sleep -Milliseconds 60; for ($i = 0; $i -lt 10; $i++) { [XIn2]::Mouse(0, [int]($up / 10), 1, 0); Start-Sleep -Milliseconds 10 } }
    "scan" { for ($k = 0; $k -lt 6; $k++) { Guard; for ($i = 0; $i -lt 10; $i++) { [XIn2]::Mouse(40, 0, 1, 0); Start-Sleep -Milliseconds 10 }; Sent; Start-Sleep -Milliseconds 120; Shot ("{0}_scan{1}" -f $a[1], $k) } }
    "hold" { $ks = $a[1] -split "\+"; foreach ($k in $ks) { [XIn2]::Key((VK $k), $false) }; Start-Sleep -Milliseconds ([int]$a[2]); foreach ($k in $ks) { [XIn2]::Key((VK $k), $true) } }
    "tap"  { [XIn2]::Key((VK $a[1]), $false); Start-Sleep -Milliseconds 80; [XIn2]::Key((VK $a[1]), $true) }
    "look" { $dx = [int]$a[1]; $dy = [int]$a[2]; $n = 10; for ($i = 0; $i -lt $n; $i++) { [XIn2]::Mouse([int]($dx / $n), [int]($dy / $n), 1, 0); Start-Sleep -Milliseconds 15 } }
    "lmb"  { [XIn2]::Mouse(0,0,0x0002,0); Start-Sleep -Milliseconds ([int]$a[1]); [XIn2]::Mouse(0,0,0x0004,0) }
    "rmb"  { [XIn2]::Mouse(0,0,0x0008,0); Start-Sleep -Milliseconds ([int]$a[1]); [XIn2]::Mouse(0,0,0x0010,0) }
    "wheel" { [XIn2]::Mouse(0,0,0x0800,[uint32]([int]$a[1] -band 0xFFFFFFFF)) }
    "click" { [XIn2]::Mouse([int]([double]$a[1] * 65535), [int]([double]$a[2] * 65535), 0x8001, 0); Start-Sleep -Milliseconds 120; [XIn2]::Mouse(0,0,0x0002,0); Start-Sleep -Milliseconds 80; [XIn2]::Mouse(0,0,0x0004,0) }
    "wait" { Start-Sleep -Milliseconds ([int]$a[1]) }
    "shot" { Shot $a[1] }
    default { "unknown $c" }
  }
  Sent
}
"done fg=$(Fg)"


