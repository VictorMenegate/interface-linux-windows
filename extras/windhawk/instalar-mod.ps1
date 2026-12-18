# Instala no Windhawk, sem abrir a interface dele, o mod "Custom Window Corner Radius" (m417z) com
# o raio pedido. Faz o que a interface faz ao clicar em Instalar: compila o .wh.cpp com o
# compilador que vem no Windhawk, registra o mod e libera o dwm.exe. Precisa de administrador
# (o Windhawk guarda tudo em HKLM e em ProgramData).
#   -Raio <px>       raio dos cantos (o do Hyprland)
#   -Fonte <arquivo> o .wh.cpp do mod
#   -SoNoDwm         proíbe o Windhawk de entrar em qualquer programa que não seja o dwm.exe
#   -Resultado <arq> grava ali "ok: ..." ou "erro: ..."
param([int]$Raio = 18, [string]$Fonte = "$PSScriptRoot\custom-corner-radius.wh.cpp", [switch]$SoNoDwm, [string]$Resultado = '')
$ErrorActionPreference = 'Stop'
# Quem chama com permissão de administrador não vê a saída: o desfecho vai para -Resultado
# ("ok ..." ou "erro: ...").
trap {
    if ($Resultado) { [IO.File]::WriteAllText($Resultado, "erro: $_") }
    Write-Error $_
    exit 1
}
$id = 'custom-corner-radius'
$ini = Get-Content "$env:ProgramFiles\Windhawk\windhawk.ini"
$motor = ($ini | Where-Object { $_ -like 'EnginePath=*' }).Split('=')[1]
$wh = "$env:ProgramFiles\Windhawk"
$dados = "$env:ProgramData\Windhawk"
$versao = ((Get-Content $Fonte | Where-Object { $_ -match '^// @version\s+(\S+)' } | Select-Object -First 1) -replace '^// @version\s+', '').Trim()
$opcoes = ((Get-Content $Fonte | Where-Object { $_ -match '^// @compilerOptions\s+' } | Select-Object -First 1) -replace '^// @compilerOptions\s+', '').Trim()

# Já instalado nesta mesma versão: só as opções mudam (compilar leva de 1 a 10 minutos).
$chave = "HKLM:\SOFTWARE\Windhawk\Engine\Mods\$id"
$atual = Get-ItemProperty $chave -ErrorAction SilentlyContinue
$jaCompilado = $atual -and $atual.Version -eq $versao -and $atual.LibraryFileName -and (Test-Path "$dados\Engine\Mods\64\$($atual.LibraryFileName)")

if (-not $jaCompilado) {
# 1. O fonte, onde a interface o guarda (assim o mod aparece nela como instalado).
New-Item -ItemType Directory -Force "$dados\ModsSource", "$dados\Engine\Mods\64" | Out-Null
Copy-Item $Fonte "$dados\ModsSource\$id.wh.cpp" -Force

# 2. As bibliotecas de apoio que todo mod compilado usa.
# Com um mod já carregado elas estão em uso (o dwm.exe as segura): a que já é igual fica como
# está, e a que mudou é renomeada antes de entrar a nova, como a interface do Windhawk faz.
$libs = "$wh\Compiler\x86_64-w64-mingw32\bin"
foreach ($par in @(@('libc++.dll', 'libc++.whl'), @('libunwind.dll', 'libunwind.whl'), @('windhawk-mod-shim.dll', 'windhawk-mod-shim.dll'))) {
    $de = Get-Item "$libs\$($par[0])"
    $para = "$dados\Engine\Mods\64\$($par[1])"
    $atual = Get-Item $para -ErrorAction SilentlyContinue
    if ($atual -and $atual.Length -eq $de.Length -and $atual.LastWriteTimeUtc -eq $de.LastWriteTimeUtc) { continue }
    try { Copy-Item $de.FullName $para -Force }
    catch {
        Rename-Item $para ("{0}_temp{1}{2}" -f [IO.Path]::GetFileNameWithoutExtension($para), (Get-Random -Maximum 99999), [IO.Path]::GetExtension($para))
        Copy-Item $de.FullName $para -Force
    }
}

# 3. Compilar (os mesmos argumentos da interface; o fonte entra pela entrada padrão).
$dll = "${id}_${versao}_$(Get-Random -Minimum 100000 -Maximum 999999).dll"
$saida = "$dados\Engine\Mods\64\$dll"
$log = "$env:TEMP\windhawk-compilar.txt"
$cmd = "$env:TEMP\windhawk-compilar.cmd"
$linha = 'bin\clang++.exe -std=c++23 -O2 -shared -DUNICODE -D_UNICODE -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -D_WIN32_IE=0x0A00 -DNTDDI_VERSION=0x0A000008 -D__USE_MINGW_ANSI_STDIO=0 -DWH_MOD -DWH_MOD_ID=L\"' + $id + '\" -DWH_MOD_VERSION=L\"' + $versao + '\" "' + "$wh\$motor\64\windhawk.lib" + '" -x c++ - -include windhawk_api.h -target x86_64-w64-mingw32 -Wl,--export-all-symbols -o "' + $saida + '" ' + $opcoes + ' < "' + "$dados\ModsSource\$id.wh.cpp" + '" > "' + $log + '" 2>&1'
[IO.File]::WriteAllText($cmd, "@echo off`r`ncd /d `"$wh\Compiler`"`r`n$linha`r`nexit /b %errorlevel%`r`n", (New-Object System.Text.ASCIIEncoding))
cmd.exe /c "`"$cmd`""
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $saida)) { throw "A compilação do mod falhou (código $LASTEXITCODE). Veja $log" }

} else { $dll = $atual.LibraryFileName }

# 4. Registrar o mod e as opções dele (os mesmos valores que a interface grava).
$antigo = (Get-ItemProperty $chave -ErrorAction SilentlyContinue).LibraryFileName
New-Item -Force "$chave\Settings" | Out-Null
$texto = @{ LibraryFileName = $dll; Include = 'dwm.exe'; Exclude = ''; IncludeCustom = ''; ExcludeCustom = ''; Architecture = 'x86-64'; Version = $versao }
$numero = @{ Disabled = 0; LoggingEnabled = 0; DebugLoggingEnabled = 0; IncludeExcludeCustomOnly = 0; PatternsMatchCriticalSystemProcesses = 0 }
foreach ($n in $texto.Keys) { Set-ItemProperty $chave $n $texto[$n] -Type String }
foreach ($n in $numero.Keys) { Set-ItemProperty $chave $n $numero[$n] -Type DWord }
Set-ItemProperty "$chave\Settings" radius $Raio -Type DWord
Set-ItemProperty "$chave\Settings" perCornerRadius '' -Type String
Set-ItemProperty "$chave\Settings" smallRadius 6 -Type DWord
Set-ItemProperty "$chave\Settings" tooltipRadius ([BitConverter]::ToInt32([BitConverter]::GetBytes([uint32]4294967295), 0)) -Type DWord
Set-ItemProperty "$chave\Settings" roundMaximizedAndSnapped 'none' -Type String
Set-ItemProperty "$chave\Settings" 'excludedPrograms[0]' '' -Type String
Set-ItemProperty $chave SettingsChangeTime ([int]([DateTimeOffset]::UtcNow.ToUnixTimeSeconds() -band 0x7fffffff)) -Type DWord
if ($antigo -and $antigo -ne $dll) { Remove-Item "$dados\Engine\Mods\64\$antigo" -ErrorAction SilentlyContinue }

# 5. O mod age dentro do dwm.exe, que o Windhawk só toca se estiver na lista de inclusão.
$motorReg = 'HKLM:\SOFTWARE\Windhawk\Engine\Settings'
$lista = @(((Get-ItemProperty $motorReg).Include -split '\|') | Where-Object { $_ })
if ($lista -notcontains 'dwm.exe') { Set-ItemProperty $motorReg Include ((@($lista) + 'dwm.exe') -join '|') -Type String }

# 6. Com -SoNoDwm o Windhawk fica proibido de entrar em qualquer outro programa (lista de exclusão
# "*"; a de inclusão vence). É o padrão do instalador da interface: este é um PC de jogo, e um
# programa que se injeta em tudo é o tipo de coisa que anti-cheat estranha. Só se mexe na lista de
# exclusão se ela estiver vazia, para não desfazer uma escolha do dono.
if ($SoNoDwm -and -not (Get-ItemProperty $motorReg).Exclude) { Set-ItemProperty $motorReg Exclude '*' -Type String }

# 7. Sem placa de vídeo com aceleração (máquina virtual), o Windows 11 desliga os cantos
# arredondados por conta própria: ForceEffectMode = 2 os religa. Em PC com placa não se toca nisso.
$placas = @(Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name })
$virtual = 'Basic Display|Basic Render|QXL|VirtIO|VMware|Hyper-V|VirtualBox|Parallels|Red Hat'
if ($placas.Count -eq 0 -or -not ($placas | Where-Object { $_ -notmatch $virtual })) {
    New-Item -Force 'HKLM:\SOFTWARE\Microsoft\Windows\Dwm' | Out-Null
    Set-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\Dwm' ForceEffectMode 2 -Type DWord
    Get-Process dwm -ErrorAction SilentlyContinue | Stop-Process -Force   # o Windows o reabre na hora
    "sem placa de vídeo com aceleração: efeitos do DWM forçados"
}

$fim = "ok: mod $id $versao instalado, raio $Raio ($dll)"
if ($Resultado) { [IO.File]::WriteAllText($Resultado, $fim) }
$fim


