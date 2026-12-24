param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Codes\xx12\examples\kingdomrush_db\build\Release\flash_recent.png',
    [int]$After = 12,
    [string]$Clicks = ''
)

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class M {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr menu, int pos);
    [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuString(IntPtr menu, int item, StringBuilder buf, int max, uint flags);
    [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr menu, int item);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
}
"@

$player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$p = Start-Process -FilePath $player -PassThru
Start-Sleep -Seconds 4
$p.Refresh()
$h = $p.MainWindowHandle

$sub = [M]::GetSubMenu([M]::GetMenu($h), 0)
$n = [M]::GetMenuItemCount($sub)
$targetId = 0
for ($i = 0; $i -lt $n; $i++) {
    $sb = New-Object System.Text.StringBuilder 512
    [M]::GetMenuString($sub, $i, $sb, 512, 0x400) | Out-Null
    if ($sb.ToString().TrimEnd('"').Trim() -eq $Swf) { $targetId = [M]::GetMenuItemID($sub, $i) }
}
Write-Output "recent id=$targetId"
if ($targetId -eq 0) { $p.Kill(); exit 1 }
[M]::PostMessage($h, 0x0111, [IntPtr]$targetId, [IntPtr]::Zero) | Out-Null
Start-Sleep -Seconds $After
$p.Refresh()
Write-Output ("title='" + $p.MainWindowTitle + "'")

if ($Clicks) {
    foreach ($pair in $Clicks.Split(';')) {
        $xy = $pair.Split(',')
        $pt = New-Object M+POINT
        $pt.X = [int]$xy[0]; $pt.Y = [int]$xy[1]
        [M]::ClientToScreen($h, [ref]$pt) | Out-Null
        [M]::SetCursorPos($pt.X, $pt.Y) | Out-Null
        Start-Sleep -Milliseconds 150
        [M]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 60
        [M]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 1200
    }
    Start-Sleep -Seconds 2
}

$r = New-Object M+RECT
[M]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
$bmp = New-Object System.Drawing.Bitmap($w, $hh)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
[M]::PrintWindow($h, $hdc, 2) | Out-Null
$g.ReleaseHdc($hdc)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output ("saved ${w}x${hh} " + $Out)
$p.Kill()
