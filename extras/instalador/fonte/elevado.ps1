# A parte do instalador que precisa de administrador, numa chamada só (um pedido de permissão):
#   1. o serviço do Windows que liga a interface no instante do login, sem o atraso da pasta Inicializar;
#   2. o mod do Windhawk que arredonda os cantos das janelas.
# O desfecho volta em -Resultado, uma linha por parte: "tarefa: ok|erro ..." e "windhawk: ok|erro ...".
param(
    [string]$Usuario,            # DOMÍNIO\usuário de quem instala (o administrador pode ser outra conta)
    [string]$Destino,
    [string]$Resultado,
    [ValidateSet('criar', 'tirar', 'nada')][string]$Tarefa = 'criar',
    [int]$RaioWindhawk = 0       # 0 = não mexe no Windhawk
)
$linhas = @()

# O Windhawk vem antes: o serviço, ao subir, já liga a interface, e as duas coisas juntas brigam
# pelo processador.
if ($RaioWindhawk -gt 0) {
    $saida = "$env:TEMP\interface-linux-windhawk-mod.txt"
    Remove-Item $saida -ErrorAction SilentlyContinue
    try { & "$Destino\windhawk\instalar-mod.ps1" -Raio $RaioWindhawk -SoNoDwm -Resultado $saida | Out-Null } catch { }
    $texto = if (Test-Path $saida) { (Get-Content $saida -Raw).Trim() } else { 'erro: o roteiro do mod não terminou' }
    $linhas += "windhawk: $texto"
}

if ($Tarefa -ne 'nada') {
    # O serviço "InterfaceLinux" (como o MyDockFinder faz): roda como serviço do Windows e, no
    # instante do login deste usuário, lança o vigia na sessão dele, com as permissões dele. O
    # executável do serviço é uma cópia do vigia em Arquivos de Programas, onde só administrador
    # grava: serviço que roda de pasta do usuário é porta para qualquer programa virar SYSTEM.
    try {
        $pasta = "$env:ProgramFiles\InterfaceLinux"
        $exe = "$pasta\interface-linux-servico.exe"
        if (Get-Service InterfaceLinux -ErrorAction SilentlyContinue) {
            Stop-Service InterfaceLinux -Force -ErrorAction SilentlyContinue
            & sc.exe delete InterfaceLinux | Out-Null
            Start-Sleep -Milliseconds 800
        }
        # A tarefa do Agendador de uma versão anterior deste instalador fazia o mesmo papel.
        Unregister-ScheduledTask -TaskName 'Interface Linux' -Confirm:$false -ErrorAction SilentlyContinue
        if ($Tarefa -eq 'criar') {
            New-Item -ItemType Directory -Force $pasta | Out-Null
            Copy-Item "$Destino\vigia.exe" $exe -Force
            New-Service -Name InterfaceLinux -DisplayName 'Interface Linux' -StartupType Automatic -Description 'Liga a interface (barra, painéis e áreas de trabalho) no instante do login.' -BinaryPathName "`"$exe`" --servico `"$Usuario`" `"$Destino\vigia.exe`"" -ErrorAction Stop | Out-Null
            # Sem reinício automático por falha: ele não faz nada além de esperar o login.
            Start-Service InterfaceLinux -ErrorAction Stop
            $linhas += 'tarefa: ok'
        } else {
            Remove-Item $pasta -Recurse -Force -ErrorAction SilentlyContinue
            $linhas += 'tarefa: ok (tirada)'
        }
    } catch { $linhas += "tarefa: erro $_" }
}

[IO.File]::WriteAllText($Resultado, ($linhas -join "`r`n"))
