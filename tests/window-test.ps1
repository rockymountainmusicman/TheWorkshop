# Drives the real program on Windows: maximize, restore, drag the corner far past the screen, drag the right edge.
param([string]$exe, [string]$out)
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public struct R { public int L,T,Ri,B; }
public class U {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] public static extern void mouse_event(uint f,int x,int y,uint d,UIntPtr e);
 [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr h);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
}
"@
[U]::SetProcessDPIAware() | Out-Null
Import-Module DisplaySettings -ErrorAction SilentlyContinue
try { Set-DisplayResolution -Width 1920 -Height 1080 -Force } catch { Write-Host "resolution stays: $_" }
Start-Sleep 2
New-Item -ItemType Directory -Force $out | Out-Null
$area = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
Write-Host "work area $area"
$p = Start-Process $exe -PassThru; Start-Sleep 8; $p.Refresh(); $h = $p.MainWindowHandle
[U]::SetForegroundWindow($h) | Out-Null
$fails = 0
function Rect { $r = New-Object R; [U]::GetWindowRect($h, [ref]$r) | Out-Null; $r }
function Say($n) { $r = Rect; Write-Host ("{0,-9} {1},{2} to {3},{4}  size {5}x{6} zoomed {7}" -f $n,$r.L,$r.T,$r.Ri,$r.B,($r.Ri-$r.L),($r.B-$r.T),[U]::IsZoomed($h)); Shot $n; $r }
function Shot($n) { $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $i = New-Object Drawing.Bitmap $b.Width,$b.Height; $g = [Drawing.Graphics]::FromImage($i); $g.CopyFromScreen(0,0,0,0,$i.Size); $i.Save("$out/$n.png") }
function Click($x,$y) { [U]::SetCursorPos($x,$y)|Out-Null; Start-Sleep -m 300; [U]::mouse_event(2,0,0,0,[UIntPtr]::Zero); Start-Sleep -m 80; [U]::mouse_event(4,0,0,0,[UIntPtr]::Zero); Start-Sleep 2 }
function Drag([int]$x,[int]$y,[int]$dx,[int]$dy) { [U]::SetCursorPos($x,$y)|Out-Null; Start-Sleep -m 400; [U]::mouse_event(2,0,0,0,[UIntPtr]::Zero); foreach ($k in 1..10) { [U]::SetCursorPos([int]($x+$dx*$k/10),[int]($y+$dy*$k/10))|Out-Null; Start-Sleep -m 120 }; [U]::mouse_event(4,0,0,0,[UIntPtr]::Zero); Start-Sleep 2 }
function Check($what,$ok) { if ($ok) { Write-Host "ok    $what" } else { Write-Host "WRONG $what"; $script:fails++ } }
function Inside($r) { $r.L -ge $area.Left-1 -and $r.T -ge $area.Top-1 -and $r.Ri -le $area.Right+1 -and $r.B -le $area.Bottom+1 }
$a = Say start; Check "opens inside the screen" (Inside $a)
Click ($a.Ri-58) ($a.T+14); $m = Say max
Check "fills the screen, not the taskbar" ([Math]::Abs($m.Ri-$m.L-$area.Width) -le 16 -and [Math]::Abs($m.B-$m.T-$area.Height) -le 16)
Click ($area.Right-58) ($area.Top+14); $b = Say restored
Check "restores" ([Math]::Abs($a.Ri-$b.Ri) -le 2 -and [Math]::Abs($a.B-$b.B) -le 2)
Drag ($b.Ri-9) ($b.B-9) 1500 1500; $g = Say grip
Check "grip stays inside" (Inside $g); Check "grip still grows the window" ($g.Ri -ge $b.Ri)
Drag ($g.Ri-9) ($g.B-9) (-300) (-300); $s = Say smaller; Check "grip shrinks it" ($s.Ri -lt $g.Ri)
Drag ($s.Ri-2) ([int](($s.T+$s.B)/2)) 1500 0; $e = Say edge; Check "edge stays inside" (Inside $e)
Drag ([int](($e.L+$e.Ri)/2)) ($e.B-2) 0 (-250); $u = Say up; Drag ([int](($u.L+$u.Ri)/2)) ($u.B-2) 0 900; $d = Say bottom; Check "bottom edge stays inside" (Inside $d)
$p.CloseMainWindow() | Out-Null; Start-Sleep 3; Check "closes" $p.HasExited; if (-not $p.HasExited) { $p.Kill() }
exit $fails
