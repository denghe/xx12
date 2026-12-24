$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class T {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct SI { public int cb; public string r, d, t; public int x,y,xs,ys,xc,yc,fa,fl; public short sw, cr; public IntPtr r2, i, o, e; }
    [StructLayout(LayoutKind.Sequential)] public struct PI { public IntPtr p, th; public int pid, tid; }
    [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] public static extern IntPtr CreateDesktop(string n, IntPtr a, IntPtr b, int f, uint acc, IntPtr sa);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] public static extern bool CreateProcess(string app, string cmd, IntPtr pa, IntPtr ta, bool inh, uint fl, IntPtr env, string dir, ref SI si, out PI pi);
    public static int Go(string exe, string args, string dir, string desk) {
        SI si = new SI(); si.cb = Marshal.SizeOf(si); si.d = "WinSta0\\" + desk;
        PI pi;
        bool ok = CreateProcess(null, "\"" + exe + "\" " + args, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, dir, ref si, out pi);
        if (!ok) return Marshal.GetLastWin32Error();
        return 1000;
    }
}
"@
$name = "krtest_" + [Guid]::NewGuid().ToString("N")
$d = [T]::CreateDesktop($name, [IntPtr]::Zero, [IntPtr]::Zero, 0, 0x1FF, [IntPtr]::Zero)
"desktop=$d err=$([Runtime.InteropServices.Marshal]::GetLastWin32Error())"
"create=" + [T]::Go("C:\Windows\System32\notepad.exe", "", "C:\Windows", $name)
