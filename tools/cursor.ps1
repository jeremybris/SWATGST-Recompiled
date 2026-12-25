# Starts a copy in out\sweep\<Slot> and reports the window and the mouse cursor at each moment.
# usage: powershell -File tools\cursor.ps1 -Slot 5 [-Mode borderless|fullscreen|windowed] [-At 6,12] [-Script file] [-Level 2-01] [-Keys 9:121]
#   without -Mode there is no settings.toml, as on a first start; -Keys as in capture.ps1; -Nudge moves the mouse a little before each look
#   -Other 8   a small window of another program takes the focus at 8 s; -Under puts it under the mouse
# The game has to be the foreground window: do not run two at once. "cursor 0" is hidden.
param([int]$Slot = 5, [string]$Mode = '', [string]$At = '6,12', [string]$Script = '', [string]$Level = '', [string]$Keys = '', [string]$Exe = 'SWATGST', [switch]$Nudge, [double]$Other = 0, [switch]$Under)
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Cur {
    [StructLayout(LayoutKind.Sequential)] public struct CI { public int size, flags; public IntPtr cursor; public int x, y; }
    [DllImport("user32.dll")] public static extern bool GetCursorInfo(ref CI c);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [StructLayout(LayoutKind.Sequential)] public struct PT { public int x, y; }
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(PT p);
    [DllImport("user32.dll")] public static extern bool GetClipCursor(int[] r);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, int[] r);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, IntPtr e);
}
'@
[void][Cur]::SetProcessDPIAware()
$root = Split-Path $PSScriptRoot -Parent; $build = Join-Path $root 'out\build\release'; $out = Join-Path $root "out\sweep\$Slot"
New-Item -ItemType Directory -Force (Join-Path $out 'assets') | Out-Null
foreach ($f in 'SWATGST.exe', 'SWATGST.dll', 'SWATGST_Videos.exe', 'SWATGST_Videos.dll', 'dxcompiler.dll', 'dxil.dll', 'assets\SWAT.iso') {
    $t = Join-Path $out $f; if (Test-Path $t) { Remove-Item -LiteralPath $t -Force }
    New-Item -ItemType HardLink -Path $t -Target (Join-Path $build $f) | Out-Null
}
$toml = Join-Path $out 'settings.toml'
if ($Mode) { [IO.File]::WriteAllText($toml, "display_mode = '$Mode'`npause_on_focus_loss = false`n") } elseif (Test-Path $toml) { Remove-Item -LiteralPath $toml -Force }
$env:SWAT_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
$env:SWAT_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
$env:SWAT_LEVEL = $Level
$exes = 'SWATGST', 'SWATGST_Videos' | ForEach-Object { Join-Path $out "$_.exe" }
function Get-Game { Get-Process SWATGST, SWATGST_Videos -ErrorAction SilentlyContinue | Where-Object { $_.Path -in $exes } }
[void](Start-Process (Join-Path $out "$Exe.exe") -WorkingDirectory $out -PassThru); $start = Get-Date
$events = @($At -split ',' | ForEach-Object { [pscustomobject]@{ T = [double]$_; K = 0 } }) + @($Keys -split ',' | Where-Object { $_ } | ForEach-Object { $a = $_ -split ':'; [pscustomobject]@{ T = [double]$a[0]; K = [int]$a[1] } })
if ($Other) { $events += [pscustomobject]@{ T = $Other; K = -1 } }
$small = $null
foreach ($e in ($events | Sort-Object T)) {
    $w = $e.T - ((Get-Date) - $start).TotalSeconds; if ($w -gt 0) { Start-Sleep -Milliseconds ([int]($w * 1000)) }
    if ($e.K -eq -1) {
        $x, $y = 0, 0
        if ($Under) { $c = New-Object Cur+CI; $c.size = [Runtime.InteropServices.Marshal]::SizeOf($c); [void][Cur]::GetCursorInfo([ref]$c); $x = $c.x - 150; $y = $c.y - 100 }
        $body = "Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -Name D -Namespace N -MemberDefinition '[DllImport(`"user32.dll`")] public static extern bool SetProcessDPIAware();'
[void][N.D]::SetProcessDPIAware()
`$f = New-Object Windows.Forms.Form; `$f.StartPosition = 'Manual'; `$f.TopMost = `$true
`$f.Bounds = New-Object Drawing.Rectangle $x, $y, 300, 200
`$f.Add_Shown({ `$f.Activate() }); [void]`$f.ShowDialog()"
        $small = Start-Process powershell -PassThru -WindowStyle Minimized -ArgumentList '-NoProfile', '-EncodedCommand', ([Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($body)))
        continue
    }
    $g = Get-Game | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $g) { "$($e.T)s: no window"; continue }
    $h = $g.MainWindowHandle
    if ($e.K) { [void][Cur]::PostMessage($h, 0x100, [IntPtr]$e.K, [IntPtr]0); [void][Cur]::PostMessage($h, 0x101, [IntPtr]$e.K, [IntPtr]0); "$($e.T)s: key $($e.K)"; continue }
    if ($Nudge) { foreach ($i in 1..6) { [Cur]::mouse_event(1, $(if ($i % 2) { 3 } else { -3 }), 0, 0, [IntPtr]0); Start-Sleep -Milliseconds 30 } }
    $c = New-Object Cur+CI; $c.size = [Runtime.InteropServices.Marshal]::SizeOf($c); [void][Cur]::GetCursorInfo([ref]$c)
    $r = New-Object int[] 4; [void][Cur]::GetWindowRect($h, $r)
    $f = [Cur]::GetForegroundWindow(); $id = [uint32]0; [void][Cur]::GetWindowThreadProcessId($f, [ref]$id); $n = New-Object Text.StringBuilder 99; [void][Cur]::GetClassName($f, $n, 99)
    $pt = New-Object Cur+PT; $pt.x = $c.x; $pt.y = $c.y; $over = [Cur]::WindowFromPoint($pt) -eq $h; $k = New-Object int[] 4; [void][Cur]::GetClipCursor($k)
    $front = if ($f -eq $h) { 'the game' } else { "$((Get-Process -Id $id -ErrorAction SilentlyContinue).Name)/$n" }
    "$($e.T)s: $($g.Name) window $($r -join ',') style $('{0:X8}' -f [Cur]::GetWindowLong($h, -16)) front $front cursor $($c.cursor) flags $($c.flags) at $($c.x),$($c.y) over the game $over held to $($k -join ',')"
}
Get-Game | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue; Wait-Process -Id $_.Id -Timeout 10 -ErrorAction SilentlyContinue }
if ($small) { Stop-Process -Id $small.Id -Force -ErrorAction SilentlyContinue }
