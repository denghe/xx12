param([int]$Seconds = 12, [string]$Out = 'C:\Soft\kr_pw')
# Does an offscreen Flash projector keep animating if we keep forcing repaints?
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace P -Name K -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
public delegate bool EnumProc(IntPtr h, IntPtr p);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
[DllImport("user32.dll")] public static extern int SetWindowLongW(IntPtr h, int i, int v);
[DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr h, IntPtr r, IntPtr rg, uint flags);
[DllImport("user32.dll")] public static extern bool InvalidateRect(IntPtr h, IntPtr r, bool erase);
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int left, top, right, bottom; }
[DllImport("kernel32.dll", CharSet=CharSet.Unicode)]
public static extern bool CreateProcessW(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
[StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
public struct STARTUPINFO { public int cb; public string reserved, desktop, title; public int x, y, x2, y2, xc, yc, fill, flags, show, r2; public IntPtr r3, stdin, stdout, stderr; }
[StructLayout(LayoutKind.Sequential)] public struct PROCESS_INFORMATION { public IntPtr process, thread; public int pid, tid; }
[DllImport("kernel32.dll")] public static extern bool TerminateProcess(IntPtr h, uint c);
[DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
'@

function Shot([IntPtr]$h, [string]$path) {
    $wr = New-Object P.K+RECT; [void][P.K]::GetWindowRect($h, [ref]$wr)
    $cr = New-Object P.K+RECT; [void][P.K]::GetClientRect($h, [ref]$cr)
    $ww = $wr.right - $wr.left; $wh = $wr.bottom - $wr.top
    $bmp = New-Object System.Drawing.Bitmap($ww, $wh, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp); $hdc = $g.GetHdc()
    [void][P.K]::PrintWindow($h, $hdc, 2)
    $g.ReleaseHdc($hdc); $g.Dispose()
    $ox = [int](($ww - $cr.right) / 2); $oy = [int]($wh - $cr.bottom - (($ww - $cr.right) / 2))
    $crop = $bmp.Clone((New-Object System.Drawing.Rectangle($ox, $oy, $cr.right, $cr.bottom)), $bmp.PixelFormat)
    $crop.Save($path, [System.Drawing.Imaging.ImageFormat]::Png); $crop.Dispose(); $bmp.Dispose()
}

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$si = New-Object P.K+STARTUPINFO
$si.cb = [Runtime.InteropServices.Marshal]::SizeOf($si)
$si.flags = 1; $si.show = 0
$pi = New-Object P.K+PROCESS_INFORMATION
$swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf'
$pl = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
[void][P.K]::CreateProcessW($pl, '"' + $pl + '" "' + $swf + '"', [IntPtr]::Zero, [IntPtr]::Zero, $false, 0, [IntPtr]::Zero, 'C:\Soft', [ref]$si, [ref]$pi)
try {
    Start-Sleep -Seconds 3
    $script:hh = [IntPtr]::Zero
    $cb = [P.K+EnumProc]{ param($h, $p)
        $o = 0; [void][P.K]::GetWindowThreadProcessId($h, [ref]$o)
        if ($o -eq $pi.pid) { $r = New-Object P.K+RECT; [void][P.K]::GetClientRect($h, [ref]$r); if ($r.right -ge 320) { $script:hh = $h; return $false } }
        return $true }
    [void][P.K]::EnumWindows($cb, [IntPtr]::Zero); $hwnd = $script:hh
    if ($hwnd -eq [IntPtr]::Zero) { throw 'no window' }
    $old = [P.K]::SetWindowLongW($hwnd, -20, 0)
    [void][P.K]::SetWindowLongW($hwnd, -20, (($old -bor 0x80) -band (-bnot 0x40000)))
    [void][P.K]::SetWindowPos($hwnd, [IntPtr]::Zero, -4000, -200, 0, 0, 0x0013)
    [void][P.K]::ShowWindow($hwnd, 8)
    $cpu0 = (Get-Process -Id $pi.pid).CPU
    for ($i = 0; $i -lt ($Seconds * 10); $i++) {
        [void][P.K]::InvalidateRect($hwnd, [IntPtr]::Zero, $false)
        [void][P.K]::RedrawWindow($hwnd, [IntPtr]::Zero, [IntPtr]::Zero, 0x0185)
        Start-Sleep -Milliseconds 100
        if ($i -eq 20 -or $i -eq 60 -or $i -eq (($Seconds * 10) - 5)) { Shot $hwnd (Join-Path $Out ("pump$i.png")) }
    }
    $cpu1 = (Get-Process -Id $pi.pid).CPU
    "cpu during pump: {0:N2}s" -f ($cpu1 - $cpu0)
    Get-FileHash (Join-Path $Out 'pump20.png'), (Join-Path $Out 'pump60.png'), (Join-Path $Out ("pump" + (($Seconds * 10) - 5) + ".png")) |
        ForEach-Object { "$($_.Hash.Substring(0,10)) $([IO.Path]::GetFileName($_.Path))" }
}
finally {
    if ($pi.process -ne [IntPtr]::Zero) { [void][P.K]::TerminateProcess($pi.process, 0); [void][P.K]::CloseHandle($pi.process); [void][P.K]::CloseHandle($pi.thread) }
}
