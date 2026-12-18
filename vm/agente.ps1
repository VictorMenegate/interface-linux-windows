# Agente de teste: fica rodando na sessão do usuário da VM e executa o que aparecer em
# C:\vt\pedido.ps1 (resposta em C:\vt\resposta.txt, fim em C:\vt\pronto.txt). Existe porque abrir um
# PowerShell novo a cada comando (win.py user) leva de 40 s a 4 min com a VM ocupada; aqui o
# PowerShell e as funções de rato já estão carregados. Uso: ferramentas/ag.py '<powershell>'.
#   Rato::Clicar(x, y, direito)   Rato::Arrastar(x, y, x2, y2)
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Threading;
public class Rato {
  [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  public static void Clicar(int x, int y, bool direito) {
    SetCursorPos(x, y); Thread.Sleep(250);
    mouse_event(direito ? 8u : 2u, 0, 0, 0, UIntPtr.Zero); Thread.Sleep(60); mouse_event(direito ? 16u : 4u, 0, 0, 0, UIntPtr.Zero);
  }
  public static void Arrastar(int x, int y, int x2, int y2) {
    SetCursorPos(x, y); Thread.Sleep(350); mouse_event(2, 0, 0, 0, UIntPtr.Zero); Thread.Sleep(250);
    for (int i = 1; i <= 20; i++) { SetCursorPos(x + (x2 - x) * i / 20, y + (y2 - y) * i / 20); mouse_event(1, 0, 0, 0, UIntPtr.Zero); Thread.Sleep(50); }
    Thread.Sleep(350); mouse_event(4, 0, 0, 0, UIntPtr.Zero);
  }
}
"@
[Rato]::SetProcessDPIAware() | Out-Null
'no ar' | Out-File C:\vt\agente.txt
while ($true) {
  if (Test-Path C:\vt\pedido.ps1) {
    $c = Get-Content C:\vt\pedido.ps1 -Raw; Remove-Item C:\vt\pedido.ps1 -Force
    try { Invoke-Expression $c *> C:\vt\resposta.txt } catch { "ERRO: $_" | Out-File C:\vt\resposta.txt }
    'fim' | Out-File C:\vt\pronto.txt
  }
  Start-Sleep -Milliseconds 150
}
