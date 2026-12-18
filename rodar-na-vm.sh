#!/bin/bash
# Atualiza C:\qs na VM com o atualiza.zip (exe + shell), põe a configuração e as cores do tema nas
# pastas que o Qt usa no Windows, reinicia o Quickshell com a shell pedida e mostra o registro.
#   rodar-na-vm.sh [pasta da shell em C:\qs, padrão ii] [segundos de espera, padrão 25]
RAIZ="$(cd "$(dirname "$0")" && pwd)"
CFG=${1:-ii}; ESPERA=${2:-25}
cd $RAIZ || exit 1
# O que do Qt (DLLs, módulos QML, plugins) a VM ainda não tem vai num zip à parte.
cd /mnt/dados/vm/ferramentas
timeout 60 python3 -I win.py sys '(Get-ChildItem C:\qs\*.dll).Name; (Get-ChildItem C:\qs\qml -Directory).Name | ForEach-Object { "qml/$_" }' 40 | tr -d '\000\r' > /tmp/qs-vm-tem.txt
cd $RAIZ; rm -rf falta falta.zip; mkdir -p falta/qml
for f in pacote/*.dll; do grep -qxF "$(basename "$f")" /tmp/qs-vm-tem.txt || cp "$f" falta/; done
for d in pacote/qml/*/; do n=$(basename "$d"); grep -qxF "qml/$n" /tmp/qs-vm-tem.txt || cp -r "$d" falta/qml/; done
python3 -I -c "import shutil; shutil.make_archive('falta', 'zip', 'falta')"; rm -rf falta
(timeout 150 python3 -I -m http.server 8765 --bind 0.0.0.0 >/dev/null 2>&1 &); sleep 1
cd /mnt/dados/vm/ferramentas
timeout 200 python3 -I win.py user '
Get-Process quickshell -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
curl.exe -s -o C:\qs\atualiza.zip http://10.0.2.2:8765/atualiza.zip
Remove-Item C:\qs\ii -Recurse -Force -ErrorAction SilentlyContinue
Expand-Archive C:\qs\atualiza.zip C:\qs -Force; Remove-Item C:\qs\atualiza.zip
curl.exe -s -o C:\qs\falta.zip http://10.0.2.2:8765/falta.zip
Expand-Archive C:\qs\falta.zip C:\qs -Force; Remove-Item C:\qs\falta.zip
$base = "$env:LOCALAPPDATA\quickshell"
New-Item -ItemType Directory -Force "$base\illogical-impulse","$base\State\user\generated" | Out-Null
(Get-Content C:\qs\dados\config.json -Raw).Replace("__QS__", "C:/qs") | Set-Content "$base\illogical-impulse\config.json" -Encoding UTF8
# O papel de parede do Windows passa a ser o do tema: o vidro dos painéis lê o do Windows.
Add-Type "using System.Runtime.InteropServices; public class PapelQs { [DllImport(`"user32.dll`", CharSet=CharSet.Unicode)] public static extern bool SystemParametersInfo(int a, int b, string c, int d); }"
[void][PapelQs]::SystemParametersInfo(20, 0, "C:\qs\dados\papel-de-parede.jpg", 3)
Copy-Item C:\qs\dados\colors.json "$base\State\user\generated\colors.json" -Force
$env:PATH = "C:\qs\bin;C:\Program Files\komorebi\bin;" + $env:PATH
Remove-Item C:\qs\saida.txt,C:\qs\erro.txt -ErrorAction SilentlyContinue
Start-Process C:\qs\quickshell.exe -ArgumentList "-p","C:\qs\'"$CFG"'" -WorkingDirectory C:\qs -RedirectStandardOutput C:\qs\saida.txt -RedirectStandardError C:\qs\erro.txt -WindowStyle Hidden
"iniciado"' 180 | tr -d '\000\r' | grep -v "^$" | tail -2
sleep "$ESPERA"
timeout 60 python3 -I win.py sys '"vivo: " + [bool](Get-Process quickshell -ErrorAction SilentlyContinue); Get-Content C:\qs\erro.txt,C:\qs\saida.txt -ErrorAction SilentlyContinue' 40 | tr -d '\000\r' | sed 's/\x1b\[[0-9;]*m//g' > /tmp/qs-vm.log
head -1 /tmp/qs-vm.log; wc -l < /tmp/qs-vm.log
