param([string]$Out = 'C:\Soft\kr_pw', [int]$Seconds = 12)
# Hidden Win32 desktop: does PrintWindow(PW_CLIENTONLY) return the live frame, and does it advance?
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace H -Name K -MemberDefinition @'
[DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern IntPtr CreateDesktopW(string name, IntPtr dev, IntPtr dm, int flags, int access, IntPtr sa);
[DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr d);
[DllImport("user32.dll")] public static extern bool EnumDesktopWindows(IntPtr d, EnumProc cb, IntPtr p);
public delegate bool EnumProc(IntPtr h, IntPtr p);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
[DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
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
    $cr = New-Object H.K+RECT; [void][H.K]::GetClientRect($h, [ref]$cr)
    $bmp = New-Object System.Drawing.Bitmap($cr.right, $cr.bottom, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp); $hdc = $g.GetHdc()
    $ok = [H.K]::PrintWindow($h, $hdc, 1)
    $g.ReleaseHdc($hdc); $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    return "shot=$path ok=$ok ${($cr.right)}x$($cr.bottom)"
}

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$name = 'krh_' + [guid]::NewGuid().ToString('N').Substring(0, 8)
$desk = [H.K]::CreateDesktopW($name, [IntPtr]::Zero, [IntPtr]::Zero, 0, 0x01FF, [IntPtr]::Zero)
if ($desk -eq [IntPtr]::Zero) { throw 'CreateDesktop failed' }
$si = New-Object H.K+STARTUPINFO
$si.cb = [Runtime.InteropServices.Marshal]::SizeOf($si)
$si.desktop = 'WinSta0\' + $name
$pi = New-Object H.K+PROCESS_INFORMATION
$pl = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf'
try {
    [void][H.K]::CreateProcessW($pl, '"' + $pl + '" "' + $swf + '"', [IntPtr]::Zero, [IntPtr]::Zero, $false, 0, [IntPtr]::Zero, 'C:\Soft', [ref]$si, [ref]$pi)
    $hwnd = [IntPtr]::Zero
    $deadline = (Get-Date).AddSeconds(15)
    while ($hwnd -eq [IntPtr]::Zero -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 200
        $script:hh = [IntPtr]::Zero
        $cb = [H.K+EnumProc]{ param($h, $p)
            $o = 0; [void][H.K]::GetWindowThreadProcessId($h, [ref]$o)
            if ($o -eq $pi.pid) { $r = New-Object H.K+RECT; [void][H.K]::GetClientRect($h, [ref]$r); if ($r.right -ge 320) { $script:hh = $h; return $false } }
            return $true }
        [void][H.K]::EnumDesktopWindows($desk, $cb, [IntPtr]::Zero)
        $hwnd = $script:hh
    }
    if ($hwnd -eq [IntPtr]::Zero) { throw 'no window on hidden desktop' }
    Write-Output "hwnd=$hwnd"
    Start-Sleep -Seconds 3
    Shot $hwnd (Join-Path $Out 'h1.png') | Write-Output
    Start-Sleep -Seconds 4
    Shot $hwnd (Join-Path $Out 'h2.png') | Write-Output
    # try a click on PLAY (client 349,433)
    $lp = [IntPtr]((433 -shl 16) -bor 349)
    [void][H.K]::PostMessageW($hwnd, 0x0200, [IntPtr]0, $lp)
    Start-Sleep -Milliseconds 150
    [void][H.K]::PostMessageW($hwnd, 0x0201, [IntPtr]1, $lp)
    Start-Sleep -Milliseconds 120
    [void][H.K]::PostMessageW($hwnd, 0x0202, [IntPtr]0, $lp)
    Start-Sleep -Seconds 4
    Shot $hwnd (Join-Path $Out 'h3.png') | Write-Output
    (Get-Process -Id $pi.pid).CPU | ForEach-Object { "cpu total {0:N2}" -f $_ }
    Get-FileHash (Join-Path $Out 'h1.png'), (Join-Path $Out 'h2.png'), (Join-Path $Out 'h3.png') |
        ForEach-Object { "$($_.Hash.Substring(0,10)) $([IO.Path]::GetFileName($_.Path))" }
}
finally {
    if ($pi.process -ne [IntPtr]::Zero) { [void][H.K]::TerminateProcess($pi.process, 0); [void][H.K]::CloseHandle($pi.process); [void][H.K]::CloseHandle($pi.thread) }
    [void][H.K]::CloseDesktop($desk)
}
