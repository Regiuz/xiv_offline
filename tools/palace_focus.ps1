# Read-only focus/isolation check. No activation, no input, no changes.
Add-Type -TypeDefinition @'
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class W {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, StringBuilder l, uint f, uint t, out IntPtr r);
  public static uint FgPid() { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); return p; }
  static string Text(IntPtr h) {
    var sb = new StringBuilder(1024); IntPtr r;
    SendMessageTimeout(h, 0x000D, (IntPtr)1024, sb, 0x0002, 200, out r); // WM_GETTEXT, SMTO_ABORTIFHUNG
    return sb.ToString();
  }
  public static List<string> Dump(uint[] pids) {
    var want = new HashSet<uint>(pids); var lines = new List<string>();
    EnumWindows((h, l) => {
      uint pid; GetWindowThreadProcessId(h, out pid);
      if (!want.Contains(pid)) return true;
      lines.Add(string.Format("pid={0} hwnd=0x{1:X} visible={2} title='{3}'", pid, h.ToInt64(), IsWindowVisible(h), Text(h)));
      EnumChildWindows(h, (c, l2) => {
        var cls = new StringBuilder(64); GetClassName(c, cls, 64);
        var name = cls.ToString();
        if (string.Equals(name, "Static", StringComparison.OrdinalIgnoreCase))
          lines.Add(string.Format("  static visible={0} text='{1}'", IsWindowVisible(c), Text(c)));
        else if (string.Equals(name, "Button", StringComparison.OrdinalIgnoreCase))
          lines.Add(string.Format("  button class='{0}' hwnd=0x{1:X} enabled={2} text='{3}'",
            name, c.ToInt64(), IsWindowEnabled(c), Text(c)));
        return true;
      }, IntPtr.Zero);
      return true;
    }, IntPtr.Zero);
    return lines;
  }
}
'@
$startPids = @(Get-Process -Name Start -ErrorAction SilentlyContinue |
  Where-Object { $_.Path -match 'Sandboxie' } | ForEach-Object { [uint32]$_.Id })
"foreground pid=$([W]::FgPid())"
"Sandboxie Start.exe pids: $($startPids -join ',')"
if ($startPids.Count -gt 0) { [W]::Dump($startPids) }
