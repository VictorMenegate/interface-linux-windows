#!/usr/bin/env python3
"""Aperta teclas na VM como se fosse o teclado de verdade (monitor do QEMU).  tecla.py meta_l-2 [meta_l-q ...]"""
import socket, sys, time
s = socket.socket(socket.AF_UNIX); s.connect('/mnt/dados/vm/windows-11-Brazilian-Portuguese/windows-11-Brazilian-Portuguese-monitor.socket'); s.settimeout(2)
for t in sys.argv[1:]:
    s.sendall(f'sendkey {t}\n'.encode()); time.sleep(1.2)
