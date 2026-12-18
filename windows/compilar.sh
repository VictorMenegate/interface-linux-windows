#!/bin/bash
# Compila o motor e monta o pacote, no terminal "MSYS2 MINGW64" do Windows. O motor tem de estar em
# quickshell/ (ver LEIA-ME.md: git worktree add quickshell origin/quickshell).
# AINDA NÃO TESTADO no Windows (18/12/2026).
set -e
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
cd "$RAIZ"
[ -d quickshell/src ] || { echo "falta a pasta quickshell/: git worktree add quickshell origin/quickshell"; exit 1; }
[ -f build/build.ninja ] || ./configurar.sh
ninja -C build
QS_SEM_INSTANTANEO=1 ./empacotar.sh
echo "pacote em $RAIZ/pacote (instalar: pacote/Instalar.cmd; atualizar a instalada: windows/aplicar.sh)"
