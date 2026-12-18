#!/bin/bash
# Troca os arquivos da interface INSTALADA pelos do pacote recém-montado e religa. Para o ciclo
# "mudei, compilei, quero ver": windows/compilar.sh && windows/aplicar.sh
# AINDA NÃO TESTADO no Windows (18/12/2026).
set -e
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
D="$(cygpath "$LOCALAPPDATA")/Programs/InterfaceLinux"
[ -f "$D/vigia.exe" ] || { echo "a interface não está instalada em $D: rode pacote/Instalar.cmd primeiro"; exit 1; }
"$D/desligar.exe" || true
# Quem cuida dos cantos ("cantos":"windhawk") é o instalador que grava; o pacote não traz.
cantos="$(jq -r '.cantos // empty' "$D/ii/windows/aparencia.json" 2> /dev/null || true)"
rm -rf "$D/ii"
rsync -a --exclude dados "$RAIZ/pacote/" "$D/"
if [ -n "$cantos" ]; then
  jq -c --arg c "$cantos" '.cantos = $c' "$D/ii/windows/aparencia.json" > "$D/ii/windows/aparencia.novo" && mv "$D/ii/windows/aparencia.novo" "$D/ii/windows/aparencia.json"
fi
(cd "$D" && ./vigia.exe &)
echo "religada; registro em $(cygpath "$LOCALAPPDATA")/quickshell/registro.txt"
