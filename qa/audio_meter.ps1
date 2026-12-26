# Loudness (peak, 0..1) of two processes, 10 times a second, and which one is in front; from the
# middle of the run the first one is brought to the front.
param([int]$A, [int]$B, [int]$Seconds, [string]$Out)
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Collections.Generic;
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDE { }
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnum { int f0(); [PreserveSig] int GetDefaultAudioEndpoint(int flow, int role, out IDev d); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDev { [PreserveSig] int Activate(ref Guid iid, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IMgr { int f0(); int f1(); [PreserveSig] int GetSessionEnumerator(out ISessEnum e); }
[Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface ISessEnum { [PreserveSig] int GetCount(out int n); [PreserveSig] int GetSession(int i, out ICtl2 s); }
[Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface ICtl2 { int a0(); int a1(); int a2(); int a3(); int a4(); int a5(); int a6(); int a7(); int a8(); int a9(); int a10(); [PreserveSig] int GetProcessId(out uint pid); }
[Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IMeter { [PreserveSig] int GetPeakValue(out float v); }
public static class Meter {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
  public static uint Front() { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); return p; }
  public static void Bring(IntPtr h) { keybd_event(0x12,0,0,UIntPtr.Zero); keybd_event(0x12,0,2,UIntPtr.Zero); SetForegroundWindow(h); }
  static ISessEnum Sessions() {
    IDev d; ((IEnum)new MMDE()).GetDefaultAudioEndpoint(0, 1, out d); var g = typeof(IMgr).GUID; object o; d.Activate(ref g, 23, IntPtr.Zero, out o);
    ISessEnum e; ((IMgr)o).GetSessionEnumerator(out e); return e; }
  public static float[] Peaks(int a, int b) {
    var r = new float[] { -1, -1 }; var e = Sessions(); int n; e.GetCount(out n);
    for (int i = 0; i < n; i++) { ICtl2 c; e.GetSession(i, out c); uint p; c.GetProcessId(out p); int k = p == a ? 0 : p == b ? 1 : -1; if (k < 0) continue; float v; ((IMeter)c).GetPeakValue(out v); if (v > r[k]) r[k] = v; }
    return r; }
}
"@
"wall,peakA,peakB,front" | Set-Content $Out
$end = (Get-Date).AddSeconds($Seconds); $switched = $false; $start = Get-Date
while ((Get-Date) -lt $end) {
    if (-not $switched -and ((Get-Date) - $start).TotalSeconds -gt 45) { $switched = $true; [Meter]::Bring((Get-Process -Id $A).MainWindowHandle) }
    $p = [Meter]::Peaks($A, $B); $f = [Meter]::Front()
    $inv = [Globalization.CultureInfo]::InvariantCulture
    ("{0},{1},{2},{3}" -f [DateTimeOffset]::Now.ToUnixTimeMilliseconds(), $p[0].ToString($inv), $p[1].ToString($inv), $(if ($f -eq $A) { "host" } elseif ($f -eq $B) { "friend" } else { "other" })) | Add-Content $Out
    Start-Sleep -Milliseconds 100
}
