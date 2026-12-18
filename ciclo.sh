#!/bin/bash
# Um ciclo de teste: compila, empacota, roda na VM e mostra os erros de carga da shell.
#   ciclo.sh [shell, padrão ii] [espera em s, padrão 35]
RAIZ="$(cd "$(dirname "$0")" && pwd)"
cd $RAIZ/build && { ninja -j3 > ../build.log 2>&1 || { grep -E "error|Error" ../build.log | head -8; exit 1; }; }
cd $RAIZ && ./empacotar.sh > /dev/null 2>&1 || { echo "empacotar falhou"; ./empacotar.sh 2>&1 | tail -3; exit 1; }
./rodar-na-vm.sh "${1:-ii}" "${2:-35}"
grep -E "ERROR|is not a type|is not installed" /tmp/qs-vm.log | sed 's|file:///C:/qs/ii/||g' | grep -v "Type .* unavailable$" | cut -c1-240 | sort | uniq -c | sort -rn | head -16
echo "avisos: $(grep -c WARN /tmp/qs-vm.log)"
