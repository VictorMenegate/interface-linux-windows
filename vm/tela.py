#!/usr/bin/env python3
"""Captura a tela da VM pelo monitor do QEMU (funciona com o Windows travado).  tela.py saida.png"""
import socket,time,sys,subprocess,os
s=socket.socket(socket.AF_UNIX); s.connect('/mnt/dados/vm/windows-11-Brazilian-Portuguese/windows-11-Brazilian-Portuguese-monitor.socket'); s.settimeout(3)
ppm=sys.argv[1]+'.ppm'
s.sendall(f'screendump {ppm}\n'.encode()); time.sleep(1.5)
from PIL import Image
Image.open(ppm).save(sys.argv[1]); os.remove(ppm)
