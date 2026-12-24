param(
    [string]$Swf = 'C:\Codes\xx12\examples\kingdomrush_db\kingdom-rush-12141.swf',
    [int]$Wait = 8,
    [switch]$ListMenuOnly
)

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class M {
    [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr menu, int pos);
    [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuString(IntPtr menu, int item, StringBuilder buf, int max, uint flags);
    [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr menu, int item);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool SetWindowText(IntPtr h, string s);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    public delegate bool EnumProc(IntPtr h, IntPtr l);
}
"@

$player = 'C:\Soft\flashplayer_32_sa_32.0.0.465.exe'
$p = Start-Process -FilePath $player -PassThru
Start-Sleep -Seconds 4
$p.Refresh()
$h = $p.MainWindowHandle

$menu = [M]::GetMenu($h)
$sub = [M]::GetSubMenu($menu, 0)
$n = [M]::GetMenuItemCount($sub)
for ($i = 0; $i -lt $n; $i++) {
    $sb = New-Object System.Text.StringBuilder 128
    [M]::GetMenuString($sub, $i, $sb, 128, 0x400) | Out-Null
    Write-Output ("$i id=" + [M]::GetMenuItemID($sub, $i) + " text=" + $sb.ToString())
}
if ($ListMenuOnly) { $p.Kill(); exit 0 }

# Open the most recent entry that points at our SWF, then capture with PrintWindow.
$itemId = 20093
[M]::PostMessage($h, 0x0111, [IntPtr]$itemId, [IntPtr]::Zero) | Out-Null
Start-Sleep -Seconds 12
$p.Refresh()
Write-Output ("after open title='" + $p.MainWindowTitle + "'")

Add-Type -AssemblyName System.Drawing
$r = New-Object M+RECT