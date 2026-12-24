param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Codes\xx12\examples\kingdomrush_db\build\Release\flash_open.png',
    [int]$Warmup = 4,
    [int]$After = 10
)

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class W {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
}
"@

$player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$p = Start-Process -FilePath $player -WorkingDirectory (Split-Path $Swf) -PassThru
Start-Sleep -Seconds $Warmup
$p.Refresh()
$h = $p.MainWindowHandle
[W]::ShowWindow($h, 9) | Out-Null
[W]::SetWindowPos($h, [IntPtr](-1), 40, 40, 0, 0, 0x0001 -bor 0x0040) | Out-Null
[W]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 600

# File > Open, then type the SWF path.
[System.Windows.Forms.SendKeys]::SendWait('^o')
Start-Sleep -Seconds 2
[System.Windows.Forms.SendKeys]::SendWait($Swf)
Start-Sleep -Milliseconds 400
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}')
Start-Sleep -Seconds $After

$p.Refresh()
Write-Output ("title='" + $p.MainWindowTitle + "'")
$r = New-Object W+RECT
[W]::GetClientRect($h, [ref]$r) | Out-Null
$pt = New-Object W+POINT
[W]::ClientToScreen($h, [ref]$pt) | Out-Null
$w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
$bmp = New-Object System.Drawing.Bitmap($w, $hh)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($pt.X, $pt.Y, 0, 0, $bmp.Size)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output ("saved ${w}x${hh} " + $Out)
