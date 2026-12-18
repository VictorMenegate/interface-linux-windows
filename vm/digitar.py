#!/usr/bin/env python3
"""Digita um texto na VM pelo teclado do QEMU. Só letras, dígitos, espaço, hífen e ponto: são as
teclas que ficam no mesmo lugar no teclado americano (o que o QEMU manda) e no ABNT2 (o do Windows).
  digitar.py "net start qemu-ga"
"""
import socket, sys, time
MAPA = {' ': 'spc', '-': 'minus', '.': 'dot'}
s = socket.socket(socket.AF_UNIX); s.connect('/mnt/dados/vm/windows-11-Brazilian-Portuguese/windows-11-Brazilian-Portuguese-monitor.socket'); s.settimeout(2)
for ch in sys.argv[1]:
    if ch.isalnum(): k = ('shift-' + ch.lower()) if ch.isupper() else ch
    elif ch in MAPA: k = MAPA[ch]
    else: sys.exit(f'caractere sem tecla segura: {ch!r}')
    s.sendall(f'sendkey {k}\n'.encode()); time.sleep(0.25)
