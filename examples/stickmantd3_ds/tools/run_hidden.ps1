# Run a GUI executable on a throw-away hidden desktop so nothing ever appears on the
# user's screen (no window, no taskbar entry, no focus steal).  Matches the project rule
# in AGENTS.md: CreateDesktopW + STARTUPINFOW.lpDesktop instead of popping windows.
#
# usage:  powershell -File tools\run_hidden.ps1 <exe> [args...]
#         powershell -File tools\run_hidden.ps1 .\kingdomrush.exe --hidden --native --map --shot t1

param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest
)

$src = @'
using System;
using System.Runtime.InteropServices;

namespace HiddenDesk
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct STARTUPINFO
    {
        public int cb;
        public string lpReserved;
        public string lpDesktop;
        public string lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2;
        public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct PROCESS_INFORMATION
    {
        public IntPtr hProcess, hThread;
        public int dwProcessId, dwThreadId;
    }

    public static class Runner
    {
        const uint DESKTOP_ALL_ACCESS = 0x000F01FF;
        const uint STARTF_USESHOWWINDOW = 0x00000001;

        [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr CreateDesktopW(string name, IntPtr device, IntPtr devMode, int flags, uint access, IntPtr sa);

        [DllImport("user32.dll", SetLastError = true)]
        static extern bool CloseDesktop(IntPtr desktop);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool CreateProcessW(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit,
            uint flags, IntPtr env, string dir, ref STARTUPINFO si, out PROCESS_INFORMATION pi);

        [DllImport("kernel32.dll")]
        static extern uint WaitForSingleObject(IntPtr handle, uint ms);

        [DllImport("kernel32.dll")]
        static extern bool GetExitCodeProcess(IntPtr process, out uint code);

        [DllImport("kernel32.dll")]
        static extern bool CloseHandle(IntPtr handle);

        public static int Run(string exe, string args, string workDir)
        {
            string deskName = "kr_silent_" + Guid.NewGuid().ToString("N").Substring(0, 8);
            IntPtr desk = CreateDesktopW(deskName, IntPtr.Zero, IntPtr.Zero, 0, DESKTOP_ALL_ACCESS, IntPtr.Zero);
            if (desk == IntPtr.Zero) throw new Exception("CreateDesktopW failed: " + Marshal.GetLastWin32Error());

            try
            {
                var si = new STARTUPINFO();
                si.cb = Marshal.SizeOf(si);
                si.lpDesktop = deskName;
                si.dwFlags = (int)STARTF_USESHOWWINDOW;
                si.wShowWindow = 0;          // SW_HIDE

                var cmd = "\"" + exe + "\"" + (args.Length > 0 ? " " + args : "");
                PROCESS_INFORMATION pi;
                if (!CreateProcessW(exe, cmd, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, workDir, ref si, out pi))
                    throw new Exception("CreateProcessW failed: " + Marshal.GetLastWin32Error());

                WaitForSingleObject(pi.hProcess, 0xFFFFFFFF);
                uint code;
                GetExitCodeProcess(pi.hProcess, out code);
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                return (int)code;
            }
            finally
            {
                CloseDesktop(desk);
            }
        }
    }
}
'@

if (-not ("HiddenDesk.Runner" -as [type])) { Add-Type -TypeDefinition $src -Language CSharp }

$full = (Resolve-Path $Exe).Path
$work = Split-Path $full -Parent      # child runs beside its exe, so relative outputs land there
$exit = [HiddenDesk.Runner]::Run($full, ($Rest -join ' '), $work)
exit $exit
