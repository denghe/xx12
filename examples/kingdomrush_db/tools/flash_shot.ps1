param(
    [string]$Player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe',
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [string]$Out = 'C:\Codes\xx12\examples\kingdomrush_db\build\Release\flash.png',
    [int]$WaitSeconds = 10,
    [string]$KeyScript = ''
)

# Launch the Flash projector on an isolated Win32 desktop, optionally send
# clicks/keys from a helper process on the same desktop, then capture that
# desktop with GDI (Flash renders through GDI, so BitBlt sees the frame).
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;

public static class FD {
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
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern bool CreateProcess(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit,
        uint flags, IntPtr env, string dir, ref SI si, out PI pi);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool TerminateProcess(IntPtr process, uint code);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool CloseHandle(IntPtr handle);
    public static int Spawn(string exe, string args, string dir, string deskName, out PI pi) {
        SI si = new SI();
        si.cb = Marshal.SizeOf(si);
        si.lpDesktop = "WinSta0\\" + deskName;
        string cmd = "\"" + exe + "\" " + args;
        bool ok = CreateProcess(null, cmd, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, dir, ref si, out pi);
        if (!ok) return Marshal.GetLastWin32Error();
        return 0;
    }
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool CloseDesktop(IntPtr desk);
}
"@

$deskName = "krflash_" + [Guid]::NewGuid().ToString("N").Substring(0, 10)
$desk = [FD]::CreateDesktop($deskName, [IntPtr]::Zero, [IntPtr]::Zero, 0, 0x01FF, [IntPtr]::Zero)
if ($desk -eq [IntPtr]::Zero) { throw "CreateDesktop failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
Write-Output "desktop=$deskName"

function Spawn([string]$exe, [string]$args, [string]$dir) {
    $pi = New-Object FD+PI
    $rc = [FD]::Spawn($exe, $args, $dir, $deskName, [ref]$pi)
    if ($rc -ne 0) { throw "CreateProcess failed: $rc for $exe" }
    return $pi
}

$pi = Spawn $Player ('"' + $Swf + '"') (Split-Path $Swf)
Write-Output "flash pid=$($pi.dwProcessId)"
Start-Sleep -Seconds 4

$ps = 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe'

if ($KeyScript) {
    $scriptPath = Join-Path $env:TEMP ("krkeys_" + [Guid]::NewGuid().ToString("N") + ".ps1")
    Set-Content -LiteralPath $scriptPath -Value $KeyScript -Encoding UTF8
    Spawn $ps ("-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$scriptPath`"") $env:TEMP | Out-Null
}

Start-Sleep -Seconds $WaitSeconds

$capCode = @"
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
`$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
`$bmp = New-Object System.Drawing.Bitmap(`$b.Width, `$b.Height)
`$g = [System.Drawing.Graphics]::FromImage(`$bmp)
`$g.CopyFromScreen(`$b.X, `$b.Y, 0, 0, `$bmp.Size)
`$bmp.Save('$Out', [System.Drawing.Imaging.ImageFormat]::Png)
"@
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($capCode))
Spawn $ps ("-NoProfile -ExecutionPolicy Bypass -EncodedCommand " + $b64) $env:TEMP | Out-Null
Start-Sleep -Seconds 5

if (Test-Path $Out) { Write-Output ("captured bytes=" + (Get-Item $Out).Length) } else { Write-Output 'capture missing' }

[FD]::TerminateProcess($pi.hProcess, 0) | Out-Null
[FD]::CloseHandle($pi.hThread) | Out-Null
[FD]::CloseHandle($pi.hProcess) | Out-Null
[FD]::CloseDesktop($desk) | Out-Null
