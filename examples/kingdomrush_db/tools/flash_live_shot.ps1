param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Codes\xx12\examples\kingdomrush_db\build\Release\flash_live.png',
    [int]$Warmup = 6,
    [string]$Clicks = ''
)

# Launches the Flash projector on the interactive desktop, captures its client
# area with GDI, then closes it.  Clicks are given as "x,y;x,y" in client coords.
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class W {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
}
"@

$player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$p = Start-Process -FilePath $player -ArgumentList "`"$Swf`"" -PassThru
Start-Sleep -Seconds $Warmup
$p.Refresh()
$h = $p.MainWindowHandle
if ($h -eq [IntPtr]::Zero) { Write-Output 'no window'; $p.Kill(); exit 1 }

if ($Clicks) {
    foreach ($pair in $Clicks.Split(';')) {
        $xy = $pair.Split(',')
        $pt = New-Object W+POINT
        $pt.X = [int]$xy[0]; $pt.Y = [int]$xy[1]
        [W]::ClientToScreen($h, [ref]$pt) | Out-Null
        [W]::SetCursorPos($pt.X, $pt.Y) | Out-Null
        Start-Sleep -Milliseconds 150
        [W]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 60
        [W]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 700
    }
    Start-Sleep -Seconds 2
}

[W]::ShowWindow($h, 9) | Out-Null
[W]::SetWindowPos($h, [IntPtr](-1), 40, 40, 0, 0, 0x0001 -bor 0x0040) | Out-Null
[W]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 900

$r = New-Object W+RECT
[W]::GetClientRect($h, [ref]$r) | Out-Null
$pt = New-Object W+POINT
[W]::ClientToScreen($h, [ref]$pt) | Out-Null
$w = $r.Right - $r.Left
$hh = $r.Bottom - $r.Top
$bmp = New-Object System.Drawing.Bitmap($w, $hh)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($pt.X, $pt.Y, 0, 0, $bmp.Size)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output ("saved $Out ${w}x${hh}")
$p.CloseMainWindow() | Out-Null
Start-Sleep -Milliseconds 500
if (-not $p.HasExited) { $p.Kill() }
