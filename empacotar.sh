#!/bin/bash
# Junta o quickshell.exe com as DLLs, plugins e módulos QML do Qt que ele precisa (pasta pacote/)
# e gera pacote.zip para levar ao Windows.
# Roda no notebook (Fedora, compilação cruzada) e no Windows (MSYS2 MINGW64, ver windows/LEIA-ME.md).
set -e
RAIZ="$(cd "$(dirname "$0")" && pwd)"
# Onde mora o Qt para Windows: no MSYS2 é o próprio prefixo (/mingw64); no Fedora, a raiz do mingw.
M="${MINGW_PREFIX:-/usr/x86_64-w64-mingw32/sys-root/mingw}"
QTP="$M/lib/qt6/plugins"; [ -d "$QTP" ] || QTP="$M/share/qt6/plugins"
QTQ="$M/lib/qt6/qml";     [ -d "$QTQ" ] || QTQ="$M/share/qt6/qml"
OBJDUMP="$(command -v x86_64-w64-mingw32-objdump || command -v objdump)"
# As entradas que vêm do Hyprland e da shell do notebook (tema, atalhos, configuração, cores, papel
# de parede) ficam copiadas em entrada/, para o pacote poder ser montado também fora dele. No
# notebook a cópia é refeita a cada empacotamento.
E="$RAIZ/entrada"
if [ -d "$HOME/.config/quickshell/ii" ] && [ -z "$QS_SEM_INSTANTANEO" ]; then "$RAIZ/tirar-instantaneo.sh"; fi
[ -d "$E/ii" ] || { echo "falta a pasta entrada/ (no notebook: ./tirar-instantaneo.sh)"; exit 1; }
P="$RAIZ/pacote"
rm -rf "$P"; mkdir -p "$P/plugins" "$P/qml"
cp "$RAIZ/build/quickshell.exe" "$P/"
for d in platforms imageformats iconengines styles tls generic; do [ -d "$QTP/$d" ] && cp -r "$QTP/$d" "$P/plugins/"; done
for d in QtQuick QtQml QtCore Qt QML QtPositioning Qt5Compat; do [ -d "$QTQ/$d" ] && cp -r "$QTQ/$d" "$P/qml/"; done
printf '[Paths]\nPlugins = plugins\nQmlImports = qml\n' > "$P/qt.conf"
# Efeitos gráficos (Qt5Compat.GraphicalEffects): o Qt para Windows do Fedora não traz; compilado
# à parte em deps/qt5compat (ver deps/LEIA-ME.md). No MSYS2 ele é um pacote e já veio na linha acima.
[ -d "$P/qml/Qt5Compat" ] || cp -r "$RAIZ/deps/qt5compat/build/lib/qt6/qml/Qt5Compat" "$P/qml/"
find "$P/qml/Qt5Compat" -name '*.a' -delete
# DLLs: tudo o que o exe e os plugins pedem, em cascata.
falta=1
while [ $falta = 1 ]; do
  falta=0
  for f in $(find "$P" -name '*.exe' -o -name '*.dll'); do
    for dll in $("$OBJDUMP" -p "$f" 2>/dev/null | awk '/DLL Name/ {print $3}'); do
      if [ ! -e "$P/$dll" ] && [ -e "$M/bin/$dll" ]; then cp "$M/bin/$dll" "$P/"; falta=1; fi
    done
  done
done
cp -r "$RAIZ/teste" "$RAIZ/sonda" "$P/"
# A shell de verdade: a do notebook inteira, com os arquivos de sobreposicao/ por cima.
rsync -a "$E/ii/" "$P/ii/"
rsync -a --exclude LEIA-ME.md --exclude ajustes.py "$RAIZ/sobreposicao/" "$P/ii/"
python3 -I "$RAIZ/sobreposicao/ajustes.py" "$P/ii"
# No menu do ícone da bandeja, "Unpin"/"Pin" não têm tradução no tema: aqui é o que esconde o ícone.
jq '. + {"Unpin": "Esconder da barra", "Pin": "Mostrar na barra"}' "$P/ii/translations/pt_BR.json" > "$P/ii/translations/pt_BR.json.novo" && mv "$P/ii/translations/pt_BR.json.novo" "$P/ii/translations/pt_BR.json"
# Fontes do tema (carregadas pelo programa, sem instalar) e utilitários de linha de comando: o
# busybox responde por bash, mkdir, rm etc. conforme o nome com que é chamado.
cp -r "$RAIZ/extras/fonts" "$P/fonts"
mkdir -p "$P/bin" && cp "$RAIZ/extras/bin/jq.exe" "$P/bin/"
for n in busybox bash sh mkdir rm ls cat cp mv touch find grep sed awk head tail cut tr sort wc xargs sleep killall pidof whoami which date test printf readlink dirname basename env uniq tee; do
  cp "$RAIZ/extras/bin/busybox.exe" "$P/bin/$n.exe"
done
# Comandos de nome Linux que a shell chama (qs, systemctl, loginctl...): scripts que o motor roda
# com "sh" quando não acha um executável com esse nome.
cp "$RAIZ"/extras/scripts/* "$P/bin/"
# kill e pkill são scripts do porte (extras/scripts): a cópia do busybox com esses nomes não pode
# existir em bin/, porque o executável vence o script.
rm -f "$P/bin/kill.exe" "$P/bin/pkill.exe"
# O nmcli do porte (src/win/tools/nmcli.cpp): rede e Wi-Fi pelas APIs do Windows.
cp "$RAIZ/build/nmcli.exe" "$P/bin/"
# O vigia (liga, religa se cair, devolve a barra de tarefas) e a cópia dele que só desliga; o
# instalador, o desinstalador e a configuração do komorebi que o instalador usa.
cp "$RAIZ/build/vigia.exe" "$P/vigia.exe" && cp "$RAIZ/build/vigia.exe" "$P/desligar.exe"
# Os .ps1 do instalador saem das fontes (extras/instalador/fonte) com BOM e CRLF, que é como o
# PowerShell 5 lê acento sem estragar.
mkdir -p "$P/instalador" && python3 -I -c "
import sys, glob, os
for f in glob.glob('$RAIZ/extras/instalador/fonte/*.ps1'):
    t = open(f, encoding='utf-8').read().replace('\r\n', '\n').replace('\n', '\r\n')
    open(os.path.join(sys.argv[1], os.path.basename(f)), 'w', encoding='utf-8-sig', newline='').write(t)" "$P/instalador"
# O mod do Windhawk que arredonda os cantos das janelas (fonte de ramensoftware/windhawk-mods, GPLv3)
# e o roteiro que o instala sem abrir a interface do Windhawk. O .ps1 vai com BOM e CRLF.
mkdir -p "$P/windhawk" && cp "$RAIZ/extras/windhawk/custom-corner-radius.wh.cpp" "$P/windhawk/"
python3 -I -c "
import sys
t = open('$RAIZ/extras/windhawk/instalar-mod.ps1', encoding='utf-8').read().replace('\r\n', '\n').replace('\n', '\r\n')
open(sys.argv[1], 'w', encoding='utf-8-sig', newline='').write(t)" "$P/windhawk/instalar-mod.ps1"
cp "$RAIZ/extras/instalador/Instalar.cmd" "$RAIZ/extras/instalador/Desinstalar.cmd" "$RAIZ/extras/instalador/LEIA-ME.txt" "$P/"
# Os atalhos de teclado do tema, lidos dos arquivos Lua do Hyprland do notebook.
mkdir -p "$P/ii/windows" && QS_HYPR="$E/hypr" lua "$RAIZ/gerar-atalhos.lua" > "$P/ii/windows/atalhos.json"
# Margens, borda e raio dos cantos das janelas, lidos do Hyprland do notebook.
QS_HYPR="$E/hypr" lua "$RAIZ/gerar-aparencia.lua" > "$P/ii/windows/aparencia.json"
# Configuração e cores do tema do notebook, para pôr nas pastas que o Qt usa no Windows.
mkdir -p "$P/dados" && cp "$E/colors.json" "$P/dados/"
# O papel de parede do tema é um vídeo; no Windows vai, por enquanto, o quadro parado dele. O
# "__QS__" da configuração é trocado pela pasta de instalação na hora de instalar.
# O papel de parede do notebook não vai no repositório (é arte de terceiros): sem ele, ou com
# QS_PAPEL_PADRAO=1, entra um degradê nas cores do tema.
if [ -f "$E/papel-de-parede.jpg" ] && [ -z "$QS_PAPEL_PADRAO" ]; then cp "$E/papel-de-parede.jpg" "$P/dados/papel-de-parede.jpg"
else cp "$RAIZ/extras/papel-de-parede-padrao.jpg" "$P/dados/papel-de-parede.jpg"; fi
# A configuração do notebook, menos o que é só dele: a lista de telas da barra (nomes dos monitores
# de lá; vazia = todas) e a tela de bloqueio ao iniciar (no Windows o bloqueio é o do Windows).
jq '.bar.screenList = [] | .lock.launchOnStartup = false | .lock.security.unlockKeyring = false
    | .background.wallpaperPath = "__QS__/dados/papel-de-parede.jpg"
    | .background.thumbnailPath = "__QS__/dados/papel-de-parede.jpg"
    | .apps.bluetooth = "cmd.exe /c start ms-settings:bluetooth"
    | .apps.network = "cmd.exe /c start ms-settings:network"
    | .apps.networkEthernet = "cmd.exe /c start ms-settings:network-ethernet"
    | .apps.manageUser = "cmd.exe /c start ms-settings:accounts"
    | .apps.changePassword = "cmd.exe /c start ms-settings:signinoptions"
    | .apps.taskManager = "taskmgr.exe"
    | .apps.terminal = "wt.exe"
    | .apps.update = "cmd.exe /c start ms-settings:windowsupdate"
    | .apps.volumeMixer = "cmd.exe /c start ms-settings:apps-volume"' \
  "$E/config.json" > "$P/dados/config.json"
cp "$RAIZ/extras/komorebi/komorebi.modelo.json" "$RAIZ/extras/komorebi/applications.json" "$P/dados/"
cd "$P/.." && rm -f pacote.zip && python3 -I -c "import shutil; shutil.make_archive('pacote', 'zip', 'pacote')"
rm -rf atualiza && mkdir atualiza && cp "$P/quickshell.exe" atualiza/ && cp -r "$P/ii" "$P/teste" "$P/sonda" "$P/dados" atualiza/
mkdir -p atualiza/bin && cp "$RAIZ"/extras/scripts/* atualiza/bin/
cp "$P/bin/nmcli.exe" atualiza/bin/
cp "$P/vigia.exe" "$P/desligar.exe" atualiza/
cp -r "$P/instalador" "$P/windhawk" "$P/Instalar.cmd" "$P/Desinstalar.cmd" "$P/LEIA-ME.txt" atualiza/
rm -f atualiza.zip && python3 -I -c "import shutil; shutil.make_archive('atualiza', 'zip', 'atualiza')" && rm -rf atualiza
du -sh "$P" pacote.zip atualiza.zip | tr '\n' ' '; echo; ls "$P"/*.dll | wc -l
