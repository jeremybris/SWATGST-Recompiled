# Prints how loud one process plays, from Windows' own volume meter for it (nothing is recorded).
# usage: powershell -File tools\audio_level.ps1 -Id <process id> [-Seconds 10]
param([int]$Id, [int]$Seconds = 10)
Add-Type @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class Enumerator {}
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnumerator_ { int A(); int GetDefault(int flow, int role, out IDevice d); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDevice { int Activate(ref Guid id, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IManager { int A(); int B(); int GetSessions(out ISessions s); }
[Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface ISessions { int Count(out int n); int Get(int i, [MarshalAs(UnmanagedType.IUnknown)] out object s); }
[Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IControl2 { int a(); int b(); int c(); int d(); int e(); int f(); int g(); int h(); int i(); int j(); int k(); int Pid(out int pid); }
[Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IMeter { int Peak(out float p); }
public class Meter {
    public static float Peak(int pid) {
        IDevice d; ((IEnumerator_)(object)new Enumerator()).GetDefault(0, 1, out d); object o; Guid g = typeof(IManager).GUID; d.Activate(ref g, 23, IntPtr.Zero, out o);
        ISessions s; ((IManager)o).GetSessions(out s); int n; s.Count(out n); float best = -1;
        for (int i = 0; i < n; i++) { object c; s.Get(i, out c); int p; ((IControl2)c).Pid(out p); if (p != pid) continue; float v; ((IMeter)c).Peak(out v); best = Math.Max(best, v); }
        return best;
    }
}
'@
$v = @(); 1..($Seconds * 5) | ForEach-Object { $v += [Meter]::Peak($Id); Start-Sleep -Milliseconds 200 }
$m = $v | Measure-Object -Maximum -Average
"samples $($v.Count), playing in $(($v | Where-Object { $_ -gt 0.001 }).Count), average $([math]::Round($m.Average, 3)), peak $([math]::Round($m.Maximum, 3))  (-1: no audio session)"
