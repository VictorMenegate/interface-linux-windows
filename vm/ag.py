#!/usr/bin/env python3
"""Roda PowerShell na sessão do usuário da VM pelo agente de teste (agente.ps1), em menos de 1 s.
  ag.py '<powershell>' [segundos]     ag.py --ligar   (envia e inicia o agente; demora uma vez só)"""
import sys, time
sys.path.insert(0, '/mnt/dados/vm/ferramentas')
import win
def ligar():
    win.ps_sys(r'New-Item -ItemType Directory -Force C:\vt | Out-Null; Remove-Item C:\vt\agente.txt -ErrorAction SilentlyContinue', 30)
    win.escrever(r'C:\vt\agente.ps1', b'\xef\xbb\xbf' + open('/mnt/dados/vm/ferramentas/agente.ps1', 'rb').read())
    win.ps_user(r'Start-Process conhost.exe -ArgumentList "--headless","powershell","-NoProfile","-ExecutionPolicy","Bypass","-File","C:\vt\agente.ps1"', 300)
    for _ in range(120):
        try:
            win.ler(r'C:\vt\agente.txt'); return 'agente no ar'
        except Exception: time.sleep(3)
    return 'agente NÃO subiu'
def rodar(ps, t=30):
    win.ps_sys(r'Remove-Item C:\vt\pronto.txt,C:\vt\resposta.txt -ErrorAction SilentlyContinue', 30)
    win.escrever(r'C:\vt\pedido.ps1', b'\xef\xbb\xbf' + ps.encode('utf-8'))
    fim = time.time() + t
    while time.time() < fim:
        try: win.ler(r'C:\vt\pronto.txt'); break
        except Exception: time.sleep(0.3)
    else: return '[sem resposta do agente]'
    try: return win.ler(r'C:\vt\resposta.txt').decode('utf-16', 'ignore')
    except Exception: return ''
if __name__ == '__main__':
    print(ligar() if sys.argv[1] == '--ligar' else rodar(sys.argv[2] if False else sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 30))
