#!/bin/bash
# Compila, empacota e troca os arquivos da cópia INSTALADA na VM (a que o vigia liga), depois
# religa pelo vigia. O aparencia.json do pacote não diz quem cuida dos cantos (é o instalador que
# grava "cantos"); aqui isso é reposto, senão a camada de cantos da shell volta junto com o Windhawk. Uso: ./atualizar-instalada.sh [segundos de espera, padrão 75]
# Registro da shell instalada: /tmp/qs-instalada.log
RAIZ="$(cd "$(dirname "$0")" && pwd)"
ESPERA=${1:-75}
cd $RAIZ/build && ninja -j3 > ../build.log 2>&1; grep -E "error" ../build.log | head -5
cd $RAIZ && ./empacotar.sh > /dev/null 2>&1
(python3 -I -m http.server 8765 --bind 0.0.0.0 > /dev/null 2>&1 & echo $! > /tmp/http.pid); sleep 1
cd /mnt/dados/vm/ferramentas
timeout 200 python3 -I win.py user '$d = "$env:LOCALAPPDATA\Programs\InterfaceLinux"; Start-Process "$d\desligar.exe" -Wait; curl.exe -s -o "$env:TEMP\atualiza.zip" http://10.0.2.2:8765/atualiza.zip; Expand-Archive "$env:TEMP\atualiza.zip" $d -Force; $ap = "$d\ii\windows\aparencia.json"; if (Test-Path "HKLM:\SOFTWARE\Windhawk\Engine\Mods\custom-corner-radius") { $j = Get-Content $ap -Raw | ConvertFrom-Json; $j | Add-Member -NotePropertyName cantos -NotePropertyValue windhawk -Force; [IO.File]::WriteAllText($ap, ($j | ConvertTo-Json -Compress), (New-Object System.Text.UTF8Encoding $false)) }; Remove-Item "$env:TEMP\atualiza.zip"; Start-Process "$d\vigia.exe" -WorkingDirectory $d' 180 > /dev/null
kill "$(cat /tmp/http.pid)" 2> /dev/null
sleep "$ESPERA"
timeout 60 python3 -I win.py sys '"processos: " + ((Get-Process vigia,quickshell,komorebi,nmcli -ErrorAction SilentlyContinue | ForEach-Object { $_.Name }) -join ","); Get-Content C:\Users\Quickemu\AppData\Local\quickshell\registro.txt' 40 | tr -d '\000\r' | sed 's/\x1b\[[0-9;]*m//g' > /tmp/qs-instalada.log
head -1 /tmp/qs-instalada.log; echo "avisos: $(grep -ciE 'warn|error' /tmp/qs-instalada.log)"
