param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Codes\xx12\examples\kingdomrush_db\build\Release\flash_pw.png',
    [int]$Wait = 9,
    [string]$Clicks = ''
)

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class PW {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
}
"@

$player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$p = Start-Process -FilePath $player -ArgumentList "`"$Swf`"" -WorkingDirectory (Split-Path $Swf) -PassThru
Start-Sleep -Seconds $Wait
$p.Refresh()
if ($p.HasExited) { Write-Output 'player exited'; exit 1 }
$h = $p.MainWindowHandle
Write-Output ("title='" + $p.MainWindowTitle + "' hwnd=" + $h)

if ($Clicks) {
    foreach ($pair in $Clicks.Split(';')) {
        $xy = $pair.Split(',')
        $pt = New-Object PW+POINT
        $pt.X = [int]$xy[0]; $pt.Y = [int]$xy[1]
        [PW]::ClientToScreen($h, [ref]$pt) | Out-Null
        [PW]::SetCursorPos($pt.X, $pt.Y) | Out-Null
        Start-Sleep -Milliseconds 150
        [PW]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 60
        [PW]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 900
    }
    Start-Sleep -Seconds 2
}

$r = New-Object PW+RECT
[PW]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
$bmp = New-Object System.Drawing.Bitmap($w, $hh)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
[PW]::PrintWindow($h, $hdc, 2) | Out-Null
$g.ReleaseHdc($hdc)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output ("saved ${w}x${hh} " + $Out)
$p.Kill()
