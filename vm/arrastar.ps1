# Arrasta com o botão esquerdo do rato de (x, y) até (x2, y2), em passos, dentro da VM.
param([int]$x, [int]$y, [int]$x2, [int]$y2)
Add-Type @"
using System; using System.Runtime.InteropServices;
public class Rato2 {
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
[Rato2]::SetProcessDPIAware() | Out-Null
[Rato2]::SetCursorPos($x, $y) | Out-Null; Start-Sleep -Milliseconds 400
[Rato2]::mouse_event(2,0,0,0,[UIntPtr]::Zero); Start-Sleep -Milliseconds 300
foreach ($i in 1..20) {
  $px = [int]($x + ($x2 - $x) * $i / 20); $py = [int]($y + ($y2 - $y) * $i / 20)
  [Rato2]::SetCursorPos($px, $py) | Out-Null; [Rato2]::mouse_event(1,0,0,0,[UIntPtr]::Zero); Start-Sleep -Milliseconds 60
}
Start-Sleep -Milliseconds 400
[Rato2]::mouse_event(4,0,0,0,[UIntPtr]::Zero)
