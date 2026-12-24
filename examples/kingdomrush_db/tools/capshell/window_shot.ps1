param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Soft\kr_pw',
    [string]$Player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe',
    [string]$Plan = 'w12;s00',
    [int]$X = 0,
    [int]$Y = 0,
    [int]$Alpha = 1,
    [int]$Style = 0
)
# Plan grammar, ';' separated: w<sec> wait | c<x>:<y> client click | m<x>:<y> move | s<name> shot | q quit
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace W -Name K -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
[DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr h, EnumProc cb, IntPtr p);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
public delegate bool EnumProc(IntPtr h, IntPtr p);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
[DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
[DllImport("user32.dll")] public static extern int GetWindowLongW(IntPtr h, int idx);
[DllImport("user32.dll")] public static extern int SetWindowLongW(IntPtr h, int idx, int v);
[DllImport("user32.dll")] public static extern bool SetLayeredWindowAttributes(IntPtr h, int key, byte alpha, int flags);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int left, top, right, bottom; }
[DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern bool CreateProcessW(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
[StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
public struct STARTUPINFO { public int cb; public string reserved, desktop, title; public int x, y, x2, y2, xc, yc, fill, flags, show, r2; public IntPtr r3, stdin, stdout, stderr; }
[StructLayout(LayoutKind.Sequential)] public struct PROCESS_INFORMATION { public IntPtr process, thread; public int pid, tid; }
[DllImport("kernel32.dll")] public static extern uint WaitForSingleObject(IntPtr h, uint ms);
[DllImport("kernel32.dll")] public static extern bool TerminateProcess(IntPtr h, uint code);
[DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
'@

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$si = New-Object W.K+STARTUPINFO
$si.cb = [Runtime.InteropServices.Marshal]::SizeOf($si)
$si.flags = 1          # STARTF_USESHOWWINDOW
$si.show = 0           # SW_HIDE: never paint on the visible desktop
$pi = New-Object W.K+PROCESS_INFORMATION
$cmd = '"' + $Player + '" "' + $Swf + '"'
if (-not [W.K]::CreateProcessW($Player, $cmd, [IntPtr]::Zero, [IntPtr]::Zero, $false, 0, [IntPtr]::Zero, (Split-Path $Player), [ref]$si, [ref]$pi)) {
    throw "CreateProcess failed: $([ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error()).Message)"
}

function Get-ClientShot([IntPtr]$hwnd, [string]$path) {
    $wr = New-Object W.K+RECT; [void][W.K]::GetWindowRect($hwnd, [ref]$wr)
    $cr = New-Object W.K+RECT; [void][W.K]::GetClientRect($hwnd, [ref]$cr)
    $ww = $wr.right - $wr.left; $wh = $wr.bottom - $wr.top
    $cw = $cr.right; $ch = $cr.bottom
    $bmp = New-Object System.Drawing.Bitmap($cw, $ch, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    $ok = [W.K]::PrintWindow($hwnd, $hdc, 1)
    $g.ReleaseHdc($hdc); $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    return "shot=$path clientonly=$ok client=${cw}x${ch} win=${ww}x${wh}"
}

try {
    $hwnd = [IntPtr]::Zero
    $deadline = (Get-Date).AddSeconds(20)
    while ($hwnd -eq [IntPtr]::Zero -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 150
        $script:hit = [IntPtr]::Zero
        $cb = [W.K+EnumProc]{ param($h, $p)
            $other = 0
            [void][W.K]::GetWindowThreadProcessId($h, [ref]$other)
            if ($other -eq $pi.pid) {
                $r = New-Object W.K+RECT
                [void][W.K]::GetClientRect($h, [ref]$r)
                if ($r.right -ge 320 -and $r.bottom -ge 240) { $script:hit = $h; return $false }
            }
            return $true
        }
        [void][W.K]::EnumWindows($cb, [IntPtr]::Zero)
        $hwnd = $script:hit
    }
    if ($hwnd -eq [IntPtr]::Zero) { throw 'no window' }

    $ex = [W.K]::GetWindowLongW($hwnd, -20)
    # TOOLWINDOW(no taskbar) | LAYERED | TRANSPARENT(mouse pass-through) | NOACTIVATE, drop APPWINDOW
    $ex = ($ex -bor 0x80 -bor 0x80000 -bor 0x20 -bor 0x08000000 -bor $Style) -band (-bnot 0x40000)
    [void][W.K]::SetWindowLongW($hwnd, -20, $ex)
    [void][W.K]::SetWindowPos($hwnd, [IntPtr]::Zero, $X, $Y, 0, 0, 0x0013)            # NOSIZE|NOZORDER|NOACTIVATE
    [void][W.K]::SetLayeredWindowAttributes($hwnd, 0, [byte]$Alpha, 2)                 # LWA_ALPHA
    [void][W.K]::ShowWindow($hwnd, 8)                                                  # SW_SHOWNA
    Write-Output "hwnd=$hwnd pid=$($pi.pid) at ${X},${Y} ex=$ex"
    $script:kids = @()
    $kcb = [W.K+EnumProc]{ param($h, $p)
        $sb = New-Object Text.StringBuilder 256
        [void][W.K]::GetClassNameW($h, $sb, 256)
        $r = New-Object W.K+RECT
        [void][W.K]::GetClientRect($h, [ref]$r)
        $script:kids += ,@($h, $sb.ToString(), $r.right, $r.bottom)
        return $true
    }
    [void][W.K]::EnumChildWindows($hwnd, $kcb, [IntPtr]::Zero)
    foreach ($k in $script:kids) { Write-Output ("child {0} {1} {2}x{3}" -f $k[0], $k[1], $k[2], $k[3]) }

    foreach ($step in $Plan.Split(';')) {
        if ($step -eq '') { continue }
        $op = $step.Substring(0, 1); $arg = $step.Substring(1)
        switch ($op) {
            'w' { Start-Sleep -Milliseconds ([int]([double]$arg * 1000)) }
            'c' {
                $parts = $arg.Split(':')
                $cx = [int]$parts[0]; $cy = [int]$parts[1]
                $lp = [IntPtr](($cy -shl 16) -bor ($cx -band 0xFFFF))
                [void][W.K]::PostMessageW($hwnd, 0x0200, [IntPtr]1, $lp)
                Start-Sleep -Milliseconds 100
                [void][W.K]::PostMessageW($hwnd, 0x0201, [IntPtr]1, $lp)
                Start-Sleep -Milliseconds 80
                [void][W.K]::PostMessageW($hwnd, 0x0202, [IntPtr]0, $lp)
                Write-Output "click $cx,$cy"
            }
            'm' {
                $parts = $arg.Split(':')
                $cx = [int]$parts[0]; $cy = [int]$parts[1]
                [void][W.K]::PostMessageW($hwnd, 0x0200, [IntPtr]0, [IntPtr](($cy -shl 16) -bor ($cx -band 0xFFFF)))
            }
            's' { Write-Output (Get-ClientShot $hwnd (Join-Path $Out ($arg + '.png'))) }
        }
    }
}
finally {
    if ($pi.process -ne [IntPtr]::Zero) {
        [void][W.K]::TerminateProcess($pi.process, 0)
        [void][W.K]::WaitForSingleObject($pi.process, 2000)
        [void][W.K]::CloseHandle($pi.process); [void][W.K]::CloseHandle($pi.thread)
    }
}
