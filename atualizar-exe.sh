#!/bin/bash
# Troca SÓ o quickshell.exe da cópia instalada na VM e religa pelo vigia. Bem mais rápido que o
# atualizar-instalada.sh quando a mudança é só no motor (C++ ou QML embutido): não regrava os
# outros 3 mil arquivos, que o antivírus da VM varreria de novo um por um.
RAIZ="$(cd "$(dirname "$0")" && pwd)"
ESPERA=${1:-60}
cd $RAIZ/build && ninja -j3 > ../build.log 2>&1; grep -E "error" ../build.log | head -5
cd $RAIZ/build && (python3 -I -m http.server 8765 --bind 0.0.0.0 > /dev/null 2>&1 & echo $! > /tmp/http.pid); sleep 1
cd /mnt/dados/vm/ferramentas
# Baixa para um nome à parte e só então troca: com o executável ainda em uso o curl falhava calado
# e a VM seguia com a versão velha (aconteceu em 14/12, três testes rodaram código antigo).
LOCAL=$(stat -c %s $RAIZ/build/quickshell.exe)
timeout 200 python3 -I win.py sys '$d = "C:\Users\Quickemu\AppData\Local\Programs\InterfaceLinux"; Get-Process vigia,quickshell,nmcli -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3; curl.exe -sS -f -o "$d\quickshell.novo" http://10.0.2.2:8765/quickshell.exe; Move-Item "$d\quickshell.novo" "$d\quickshell.exe" -Force; Remove-Item C:\Users\Quickemu\AppData\Local\quickshell\registro.txt -ErrorAction SilentlyContinue; "exe: " + (Get-Item "$d\quickshell.exe").Length' 180 | tr -d '\000\r' | grep "exe:" | tee /tmp/exe-vm.txt
grep -q "exe: $LOCAL" /tmp/exe-vm.txt || echo "ATENÇÃO: o executável da VM não é o que foi compilado ($LOCAL bytes)"
kill "$(cat /tmp/http.pid)" 2> /dev/null
timeout 120 python3 -I win.py user 'Start-Process "$env:LOCALAPPDATA\Programs\InterfaceLinux\vigia.exe" -WorkingDirectory "$env:LOCALAPPDATA\Programs\InterfaceLinux"' 100 > /dev/null
for i in $(seq 1 $((ESPERA / 5))); do # espera a shell registrar os atalhos
  r=$(timeout 40 python3 -I win.py sys '[bool]((Get-Content C:\Users\Quickemu\AppData\Local\quickshell\registro.txt) -match "atalhos de teclado")' 30 2> /dev/null | tr -d '\000\r' | grep -E "True|False" | tail -1)
  [ "$r" = "True" ] && break; sleep 5
done
echo "carregada: $r"
