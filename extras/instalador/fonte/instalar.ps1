# Instala a interface (a shell do end-4 portada para Windows) nesta conta do Windows.
# Não pede administrador: tudo fica na pasta do usuário. O komorebi, se faltar, vem pelo winget.
#
#   -Destino <pasta>          onde instalar (padrão: %LOCALAPPDATA%\Programs\InterfaceLinux)
#   -SemPapelDeParede         não troca o papel de parede do Windows pelo do tema
#   -SemIniciarComWindows     não liga sozinha quando o Windows abre
#   -SemLigar                 instala e não liga agora
#   -RefazerConfiguracao      regrava a configuração do tema mesmo que já exista (a antiga vira .antes)
#   -SemWindhawk              não instala o Windhawk; a shell desenha os cantos das janelas ela mesma
param(
    [string]$Destino = "$env:LOCALAPPDATA\Programs\InterfaceLinux",
    [switch]$SemPapelDeParede,
    [switch]$SemIniciarComWindows,
    [switch]$SemLigar,
    [switch]$RefazerConfiguracao,
    [switch]$SemWindhawk
)
$ErrorActionPreference = 'Stop'
$origem = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$semBom = New-Object System.Text.UTF8Encoding $false
function Passo($texto) { Write-Host "`n$texto" -ForegroundColor Cyan }
function Dizer($texto) { Write-Host "   $texto" }

if (-not (Test-Path "$origem\quickshell.exe") -or -not (Test-Path "$origem\ii\shell.qml")) {
    throw "Pacote incompleto: não achei quickshell.exe e ii\shell.qml em $origem. Extraia o zip inteiro antes de instalar."
}

Passo "1. Parando a interface, se estiver ligada"
foreach ($pasta in @($Destino, $origem)) {
    if (Test-Path "$pasta\desligar.exe") { Start-Process "$pasta\desligar.exe" -Wait }
}

Passo "2. Copiando os arquivos para $Destino"
if ((Resolve-Path $origem).Path.TrimEnd('\') -ne $Destino.TrimEnd('\')) {
    # A pasta do tema é trocada inteira, para arquivo que saiu de uma versão não ficar para trás.
    # Só se apaga o que tem a nossa marca (ii\shell.qml).
    if (Test-Path "$Destino\ii\shell.qml") { Remove-Item "$Destino\ii" -Recurse -Force }
    New-Item -ItemType Directory -Force $Destino | Out-Null
    robocopy $origem $Destino /E /NFL /NDL /NJH /NJS /NP /R:2 /W:1 | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "A cópia falhou (robocopy devolveu $LASTEXITCODE)." }
    # Sobras de versão anterior que mudariam o comportamento (o executável vence o script de mesmo nome).
    Remove-Item "$Destino\bin\kill.exe", "$Destino\bin\pkill.exe" -ErrorAction SilentlyContinue
    Dizer "copiado"
} else {
    Dizer "já está na pasta de destino"
}

$base = "$env:LOCALAPPDATA\quickshell"

Passo "3. komorebi (áreas de trabalho e janelas lado a lado)"
function AcharKomorebi {
    $c = Get-Command komorebic.exe -ErrorAction SilentlyContinue
    if ($c) { return $c.Source }
    $p = "$env:ProgramFiles\komorebi\bin\komorebic.exe"
    if (Test-Path $p) { return $p }
    return $null
}
$komorebic = AcharKomorebi
if (-not $komorebic) {
    if (Get-Command winget.exe -ErrorAction SilentlyContinue) {
        Dizer "instalando pelo winget (versão 0.1.41, a que foi testada)..."
        winget install --id LGUG2Z.komorebi -e --version 0.1.41 --accept-source-agreements --accept-package-agreements | Out-Null
        $komorebic = AcharKomorebi
        if (-not $komorebic) {
            Dizer "a 0.1.41 não veio; tentando a versão atual..."
            winget install --id LGUG2Z.komorebi -e --accept-source-agreements --accept-package-agreements | Out-Null
            $komorebic = AcharKomorebi
        }
    }
}
if ($komorebic) { Dizer "komorebi: $komorebic" }
else { Write-Host "   AVISO: komorebi não foi instalado. A barra e os painéis funcionam, mas sem áreas de trabalho nem lado a lado. Instale depois com: winget install LGUG2Z.komorebi" -ForegroundColor Yellow }

$casaKomorebi = if ($env:KOMOREBI_CONFIG_HOME) { $env:KOMOREBI_CONFIG_HOME } else { $env:USERPROFILE }
$cores = Get-Content "$Destino\dados\colors.json" -Raw | ConvertFrom-Json
# As medidas das janelas vêm do Hyprland do notebook (ii\windows\aparencia.json): no Hyprland a
# margem de dentro é metade do vão entre duas janelas e a de fora é a distância até a borda da tela.
$aparencia = Get-Content "$Destino\ii\windows\aparencia.json" -Raw | ConvertFrom-Json
$k = Get-Content "$Destino\dados\komorebi.modelo.json" -Raw
$k = $k.Replace('__PRIMARIA__', $cores.primary).Replace('__SECUNDARIA__', $cores.secondary).Replace('__TERCIARIA__', $cores.tertiary).Replace('__APAGADA__', $cores.outline_variant)
$k = $k.Replace('__MARGEM_JANELA__', [string]$aparencia.gaps_in).Replace('__MARGEM_TELA__', [string][Math]::Max(0, $aparencia.gaps_out - $aparencia.gaps_in))
$k = $k.Replace('__BORDA__', $(if ($aparencia.border_size -gt 0) { 'true' } else { 'false' })).Replace('__LARGURA_BORDA__', [string][Math]::Max(1, $aparencia.border_size))
# Um komorebi.json que já existe só é trocado se foi este instalador que o escreveu e ninguém mexeu
# depois (a marca guarda o resumo do arquivo gravado).
$arquivoK = "$casaKomorebi\komorebi.json"
$marcaK = "$base\komorebi-instalado.sha256"
$nosso = (Test-Path $arquivoK) -and (Test-Path $marcaK) -and ((Get-FileHash $arquivoK -Algorithm SHA256).Hash -eq (Get-Content $marcaK -Raw).Trim())
if (-not (Test-Path $arquivoK) -or $nosso) {
    [IO.File]::WriteAllText($arquivoK, $k, $semBom)
    New-Item -ItemType Directory -Force $base | Out-Null
    [IO.File]::WriteAllText($marcaK, (Get-FileHash $arquivoK -Algorithm SHA256).Hash, $semBom)
    Dizer "configuração do komorebi gravada: margens e borda do Hyprland, cores do tema"
} else {
    Dizer "já existe um komorebi.json seu: mantido como está"
}
if (-not (Test-Path "$casaKomorebi\applications.json")) { Copy-Item "$Destino\dados\applications.json" "$casaKomorebi\applications.json" }

Passo "4. Configuração e cores do tema"
New-Item -ItemType Directory -Force "$base\illogical-impulse", "$base\State\user\generated" | Out-Null
$config = "$base\illogical-impulse\config.json"
if ($RefazerConfiguracao -and (Test-Path $config)) { Copy-Item $config "$config.antes" -Force }
if ($RefazerConfiguracao -or -not (Test-Path $config)) {
    $texto = (Get-Content "$Destino\dados\config.json" -Raw).Replace('__QS__', $Destino.Replace('\', '/'))
    [IO.File]::WriteAllText($config, $texto, $semBom)
    Dizer "configuração gravada"
} else {
    Dizer "já existe configuração sua: mantida (use -RefazerConfiguracao para regravar)"
}
$arquivoCores = "$base\State\user\generated\colors.json"
if ($RefazerConfiguracao -or -not (Test-Path $arquivoCores)) { Copy-Item "$Destino\dados\colors.json" $arquivoCores -Force; Dizer "cores gravadas" }

Passo "5. Partida no login e cantos arredondados (precisa de administrador)"
# Duas coisas pedem administrador e vão numa chamada só (instalador\elevado.ps1):
#  - o serviço do Windows que liga a interface NO LOGIN (como o MyDockFinder faz). Pela pasta
#    Inicializar o Windows só chama o programa bem depois (84 s medidos numa máquina virtual);
#  - o mod do Windhawk ("Custom Window Corner Radius", dentro do dwm.exe) que faz o próprio Windows
#    arredondar as janelas no raio do Hyprland. Sem ele, a shell desenha os cantos por cima, que
#    fica pior.
$cantos = 'shell'
$tarefaOk = $false
$raioWindhawk = 0
if (-not $SemWindhawk -and $aparencia.rounding -gt 0) {
    $windhawk = "$env:ProgramFiles\Windhawk\windhawk.exe"
    if (-not (Test-Path $windhawk) -and (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        Dizer "instalando o Windhawk pelo winget (o Windows vai pedir permissão de administrador)..."
        winget install --id RamenSoftware.Windhawk -e --silent --accept-source-agreements --accept-package-agreements | Out-Null
    }
    if (Test-Path $windhawk) { $raioWindhawk = [int]$aparencia.rounding }
}
$tarefa = if ($SemIniciarComWindows) { 'tirar' } else { 'criar' }
$desfecho = "$env:TEMP\interface-linux-elevado.txt"
Remove-Item $desfecho -ErrorAction SilentlyContinue
Dizer "o Windows vai pedir permissão de administrador..."
try {
    $eu = [Security.Principal.WindowsIdentity]::GetCurrent().Name
    Start-Process powershell.exe -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$Destino\instalador\elevado.ps1`"", '-Usuario', "`"$eu`"", '-Destino', "`"$Destino`"", '-Resultado', "`"$desfecho`"", '-Tarefa', $tarefa, '-RaioWindhawk', "$raioWindhawk")
} catch { }
$linhas = if (Test-Path $desfecho) { @(Get-Content $desfecho) } else { @() }
if ($linhas.Count -eq 0) { Write-Host "   AVISO: a permissão de administrador foi negada ou o passo falhou." -ForegroundColor Yellow }
foreach ($l in $linhas) {
    if ($l -like 'tarefa: ok*') { $tarefaOk = ($tarefa -eq 'criar') }
    elseif ($l -like 'windhawk: ok*') { $cantos = 'windhawk' }
    else { Dizer $l }
}
if ($tarefaOk) { Dizer "vai ligar no instante do login, pelo serviço InterfaceLinux" }
if ($cantos -eq 'windhawk') {
    Start-Process "$env:ProgramFiles\Windhawk\windhawk.exe" -ArgumentList '-restart', '-tray-only'
    Dizer "cantos pelo Windhawk, raio $($aparencia.rounding); ele só age no dwm.exe"
} elseif ($aparencia.rounding -gt 0) {
    Dizer "cantos desenhados pela própria shell"
}
# A shell lê daqui quem cuida dos cantos.
$aparencia | Add-Member -NotePropertyName cantos -NotePropertyValue $cantos -Force
[IO.File]::WriteAllText("$Destino\ii\windows\aparencia.json", ($aparencia | ConvertTo-Json -Compress), $semBom)

if (-not $SemPapelDeParede) {
    Passo "6. Papel de parede"
    $anterior = "$base\papel-de-parede-anterior.txt"
    if (-not (Test-Path $anterior)) {
        [IO.File]::WriteAllText($anterior, (Get-ItemProperty 'HKCU:\Control Panel\Desktop').WallPaper, $semBom)
    }
    Add-Type -Namespace Interface -Name Fundo -MemberDefinition '[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool SystemParametersInfo(int acao, int n, string caminho, int avisar);'
    [Interface.Fundo]::SystemParametersInfo(20, 0, "$Destino\dados\papel-de-parede.jpg", 3) | Out-Null
    Dizer "trocado pelo do tema (o anterior volta ao desinstalar)"
}

Passo "7. Atalhos"
$shell = New-Object -ComObject WScript.Shell
function Atalho($arquivo, $alvo, $descricao) {
    $a = $shell.CreateShortcut($arquivo)
    $a.TargetPath = $alvo
    $a.WorkingDirectory = $Destino
    $a.Description = $descricao
    $a.Save()
}
$menu = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Interface Linux"
New-Item -ItemType Directory -Force $menu | Out-Null
Atalho "$menu\Ligar a interface.lnk" "$Destino\vigia.exe" "Liga a interface (barra, painéis e áreas de trabalho)"
Atalho "$menu\Desligar a interface.lnk" "$Destino\desligar.exe" "Desliga a interface e devolve o Windows normal"
Dizer "menu Iniciar: Ligar a interface / Desligar a interface"
$iniciar = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Startup\Interface Linux.lnk"
if ($SemIniciarComWindows) {
    Remove-Item $iniciar -ErrorAction SilentlyContinue
    Dizer "não vai ligar sozinha com o Windows"
} elseif ($tarefaOk) {
    Remove-Item $iniciar -ErrorAction SilentlyContinue   # o serviço já liga, e antes
} else {
    # Sem o serviço (permissão negada): pela pasta Inicializar, tirando o atraso que o Windows põe
    # nos programas dela.
    Atalho $iniciar "$Destino\vigia.exe" "Liga a interface quando o Windows abre"
    $serial = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Serialize'
    New-Item -Force $serial | Out-Null
    Set-ItemProperty $serial StartupDelayInMSec 0 -Type DWord
    Dizer "vai ligar sozinha quando o Windows abrir (pela pasta Inicializar)"
}

if (-not $SemLigar) {
    Passo "8. Ligando"
    Start-Process "$Destino\vigia.exe" -WorkingDirectory $Destino
    Dizer "ligada. Para desligar a qualquer hora: Ctrl+Alt+Backspace"
}

Write-Host "`nPronto. Registro da shell: $base\registro.txt" -ForegroundColor Green
