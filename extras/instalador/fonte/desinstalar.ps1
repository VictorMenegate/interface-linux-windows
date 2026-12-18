# Desliga a interface e tira o que o instalador pôs: atalhos, papel de parede e a pasta do programa.
# O komorebi e a configuração dele ficam (desinstale com: winget uninstall LGUG2Z.komorebi).
#
#   -ManterArquivos        não apaga a pasta do programa
#   -ApagarConfiguracao    apaga também a configuração do tema (%LOCALAPPDATA%\quickshell)
param([switch]$ManterArquivos, [switch]$ApagarConfiguracao)
$ErrorActionPreference = 'Stop'
$pasta = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$base = "$env:LOCALAPPDATA\quickshell"
function Dizer($texto) { Write-Host "   $texto" }

if (Test-Path "$pasta\desligar.exe") { Start-Process "$pasta\desligar.exe" -Wait; Dizer "interface desligada" }

Remove-Item "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Startup\Interface Linux.lnk" -ErrorAction SilentlyContinue
# O serviço (e a tarefa do Agendador de versões anteriores) foi criado com administrador, e só com
# administrador sai: é o mesmo roteiro elevado do instalador, no modo "tirar".
if ((Get-Service InterfaceLinux -ErrorAction SilentlyContinue) -or (Get-ScheduledTask -TaskName 'Interface Linux' -ErrorAction SilentlyContinue)) {
    $desfecho = "$env:TEMP\interface-linux-elevado.txt"
    Remove-Item $desfecho -ErrorAction SilentlyContinue
    try {
        Start-Process powershell.exe -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$pasta\instalador\elevado.ps1`"", '-Usuario', 'x', '-Destino', "`"$pasta`"", '-Resultado', "`"$desfecho`"", '-Tarefa', 'tirar')
    } catch { }
    if (Get-Service InterfaceLinux -ErrorAction SilentlyContinue) { Dizer "AVISO: o serviço InterfaceLinux ficou (permissão negada). Para tirar: sc delete InterfaceLinux, como administrador" }
    else { Dizer "serviço de partida removido" }
}
Remove-Item "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Interface Linux" -Recurse -Force -ErrorAction SilentlyContinue
Dizer "atalhos removidos"

$anterior = "$base\papel-de-parede-anterior.txt"
if (Test-Path $anterior) {
    $caminho = (Get-Content $anterior -Raw).Trim()
    Add-Type -Namespace Interface -Name Fundo -MemberDefinition '[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool SystemParametersInfo(int acao, int n, string caminho, int avisar);'
    [Interface.Fundo]::SystemParametersInfo(20, 0, $caminho, 3) | Out-Null
    Remove-Item $anterior
    Dizer "papel de parede anterior de volta"
}

if ($ApagarConfiguracao) {
    Remove-Item $base -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item "$env:LOCALAPPDATA\quickshell-run" -Recurse -Force -ErrorAction SilentlyContinue
    Dizer "configuração do tema apagada"
}

# A pasta só é apagada se for mesmo a nossa (tem as duas marcas), e por um comando à parte, porque
# este script está dentro dela.
if (-not $ManterArquivos -and (Test-Path "$pasta\vigia.exe") -and (Test-Path "$pasta\ii\shell.qml")) {
    Start-Process cmd.exe -ArgumentList "/c timeout /t 2 /nobreak >nul & rd /s /q `"$pasta`"" -WindowStyle Hidden -WorkingDirectory $env:TEMP
    Dizer "pasta do programa apagada: $pasta"
}

Write-Host "`nPronto. O Windows está como antes." -ForegroundColor Green
