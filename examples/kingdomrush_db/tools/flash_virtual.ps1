param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Codes\xx12\examples\kingdomrush_db\build\Release\flash_v.png',
    [int]$Warmup = 5,
    [int]$After = 12,
    [string]$Clicks = ''
)

# Runs the Flash projector on an isolated Win32 desktop (never visible, never
# focused), opens the SWF through the File>Recent menu entry, optionally sends
# clicks in stage coordinates, then captures that desktop via GDI from a helper
# process attached to the same desktop.
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class V {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct SI {
        public int cb;
        public string lpReserved, lpDesktop, lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2;
        public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct PI { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr CreateDesktop(string name, IntPtr dev, IntPtr dm, int flags, uint access, IntPtr sa);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool CloseDesktop(IntPtr desk);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern bool CreateProcess(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit,
        uint flags, IntPtr env, string dir, ref SI si, out PI pi);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool TerminateProcess(IntPtr process, uint code);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool CloseHandle(IntPtr handle);

    public static int Spawn(string exe, string argLine, string dir, string deskName, out PI pi) {
        SI si = new SI();
        si.cb = Marshal.SizeOf(si);
        si.lpDesktop = "WinSta0\\" + deskName;
        string cmd = "\"" + exe + "\"" + (argLine.Length > 0 ? " " + argLine : "");
        bool ok = CreateProcess(null, cmd, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, dir, ref si, out pi);
        if (!ok) return Marshal.GetLastWin32Error();
        return 0;
    }
}
"@

$deskName = "krflash_" + [Guid]::NewGuid().ToString("N").Substring(0, 10)
$desk = [V]::CreateDesktop($deskName, [IntPtr]::Zero, [IntPtr]::Zero, 0, 0x01FF, [IntPtr]::Zero)
if ($desk -eq [IntPtr]::Zero) { throw "CreateDesktop failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }

$player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$pi = New-Object V+PI
$rc = [V]::Spawn($player, '', (Split-Path $Swf), $deskName, [ref]$pi)
if ($rc -ne 0) { [V]::CloseDesktop($desk) | Out-Null; throw "CreateProcess failed: $rc" }
Write-Output "desktop=$deskName pid=$($pi.dwProcessId)"
Start-Sleep -Seconds $Warmup

# The projector records recent files in the user profile; use that menu entry so
# the movie loads even when the CLI argument is ignored.
$menuScript = @"
Add-Type -TypeDefinition 'using System; using System.Text; using System.Runtime.InteropServices; public static class MM { [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h); [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m, int p); [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m); [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuString(IntPtr m, int i, StringBuilder b, int n, uint f); [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr m, int i); [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l); }'
`$proc = Get-Process -Id $($pi.dwProcessId)
`$h = `$proc.MainWindowHandle
`$sub = [MM]::GetSubMenu([MM]::GetMenu(`$h), 0)
`$n = [MM]::GetMenuItemCount(`$sub)
`$id = 0
for (`$i = 0; `$i -lt `$n; `$i++) {
  `$sb = New-Object System.Text.StringBuilder 512
  [MM]::GetMenuString(`$sub, `$i, `$sb, 512, 0x400) | Out-Null
  if (`$sb.ToString().TrimEnd('"').Trim() -eq '$Swf') { `$id = [MM]::GetMenuItemID(`$sub, `$i) }
}
[MM]::PostMessage(`$h, 0x0111, [IntPtr]`$id, [IntPtr]::Zero) | Out-Null
"@
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($menuScript))
$ps = 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe'
$helper = New-Object V+PI
[V]::Spawn($ps, "-NoProfile -ExecutionPolicy Bypass -EncodedCommand " + $b64, $env:TEMP, $deskName, [ref]$helper) | Out-Null
Start-Sleep -Seconds 3

if ($Clicks) {
    $clickScript = @"
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class CC { [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; } [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r); [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; } [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p); [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y); [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e); }'
`$h = (Get-Process -Id $($pi.dwProcessId)).MainWindowHandle
foreach (`$pair in '$Clicks'.Split(';')) {
  `$xy = `$pair.Split(',')
  `$pt = New-Object CC+POINT
  `$pt.X = [int]`$xy[0]; `$pt.Y = [int]`$xy[1]
  [CC]::ClientToScreen(`$h, [ref]`$pt) | Out-Null
  [CC]::SetCursorPos(`$pt.X, `$pt.Y) | Out-Null
  Start-Sleep -Milliseconds 200
  [CC]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero)
  Start-Sleep -Milliseconds 80
  [CC]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
  Start-Sleep -Milliseconds 1500
}
"@
    $b64c = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($clickScript))
    [V]::Spawn($ps, "-NoProfile -ExecutionPolicy Bypass -EncodedCommand " + $b64c, $env:TEMP, $deskName, [ref]$helper) | Out-Null
}

Start-Sleep -Seconds $After

$capScript = @"
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class PP { [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; } [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f); }'
`$proc = Get-Process -Id $($pi.dwProcessId)
`$proc.Refresh()
`$h = `$proc.MainWindowHandle
Write-Output ("title=" + `$proc.MainWindowTitle + " hwnd=" + `$h)
`$r = New-Object PP+RECT
[PP]::GetWindowRect(`$h, [ref]`$r) | Out-Null
`$w = `$r.R - `$r.L; `$hh = `$r.B - `$r.T
`$bmp = New-Object System.Drawing.Bitmap(`$w, `$hh)
`$g = [System.Drawing.Graphics]::FromImage(`$bmp)
`$hdc = `$g.GetHdc()
[PP]::PrintWindow(`$h, `$hdc, 2) | Out-Null
`$g.ReleaseHdc(`$hdc)
`$bmp.Save('$Out', [System.Drawing.Imaging.ImageFormat]::Png)
"@
$b64s = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($capScript))
[V]::Spawn($ps, "-NoProfile -ExecutionPolicy Bypass -EncodedCommand " + $b64s, $env:TEMP, $deskName, [ref]$helper) | Out-Null
Start-Sleep -Seconds 5

if (Test-Path $Out) { Write-Output ("captured " + (Get-Item $Out).Length) } else { Write-Output 'capture missing' }

[V]::TerminateProcess($pi.hProcess, 0) | Out-Null
[V]::CloseHandle($pi.hThread) | Out-Null
[V]::CloseHandle($pi.hProcess) | Out-Null
[V]::CloseDesktop($desk) | Out-Null
