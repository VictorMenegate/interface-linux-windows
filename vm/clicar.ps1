param([int]$x, [int]$y, [string]$botao = "e")
Add-Type @"
using System; using System.Runtime.InteropServices;
public class Rato {
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
[Rato]::SetProcessDPIAware() | Out-Null
[Rato]::SetCursorPos($x, $y) | Out-Null
Start-Sleep -Milliseconds 300
if ($botao -eq "d") { [Rato]::mouse_event(8,0,0,0,[UIntPtr]::Zero); [Rato]::mouse_event(16,0,0,0,[UIntPtr]::Zero) }
else { [Rato]::mouse_event(2,0,0,0,[UIntPtr]::Zero); [Rato]::mouse_event(4,0,0,0,[UIntPtr]::Zero) }
