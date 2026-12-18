#!/usr/bin/env python3
"""Controla o Windows da VM pelo agente do QEMU, sem tirar a janela do usuário.
  win.py sys  '<powershell>' [seg]   roda como SYSTEM
  win.py user '<powershell>' [seg]   roda na sessão do usuário logado (tarefa agendada)
  win.py foto saida.png              captura a tela de dentro do Windows
  win.py baixar C:\\caminho saida    copia um arquivo do Windows para cá
"""
import socket, json, sys, base64, time
S='/mnt/dados/vm/windows-11-Brazilian-Portuguese/windows-11-Brazilian-Portuguese-agent.sock'
_s=None
def _abrir():
    global _s
    import random
    for _ in range(6):
        try:
            _s=socket.socket(socket.AF_UNIX); _s.settimeout(8); _s.connect(S); time.sleep(0.3)
            n=random.randint(1,1<<30)
            _s.sendall((json.dumps({"execute":"guest-sync","arguments":{"id":n}})+"\n").encode())
            buf=b''
            while True:
                buf+=_s.recv(1<<20)
                if any(l.strip() and json.loads(l).get('return')==n for l in buf.split(b'\n') if l.strip().startswith(b'{') and l.strip().endswith(b'}')): return
        except (TimeoutError, OSError, ValueError):
            try: _s.close()
            except Exception: pass
            time.sleep(1)
    raise RuntimeError('agente do Windows não respondeu')
def call(cmd, args=None, timeout=60):
    global _s
    m={"execute":cmd}
    if args: m["arguments"]=args
    for tent in range(3):
        if _s is None: _abrir()
        try:
            _s.settimeout(timeout); _s.sendall((json.dumps(m)+"\n").encode()); buf=b''
            while b'\n' not in buf:
                d=_s.recv(1<<20)
                if not d: raise OSError('fechou')
                buf+=d
            r=json.loads(buf.split(b'\n')[0])
            if 'error' in r: raise RuntimeError(r['error'])
            return r['return']
        except (TimeoutError, OSError):
            try: _s.close()
            except Exception: pass
            _s=None
            if cmd in ('guest-exec','guest-file-write'): raise
    raise TimeoutError(cmd)
def ps_sys(ps, t=120):
    enc=base64.b64encode(("$ProgressPreference='SilentlyContinue'\n"+ps).encode('utf-16-le')).decode()
    pid=call('guest-exec',{"path":"powershell.exe","arg":["-NoProfile","-NonInteractive","-ExecutionPolicy","Bypass","-EncodedCommand",enc],"capture-output":True})['pid']
    end=time.time()+t
    while time.time()<end:
        st=call('guest-exec-status',{"pid":pid})
        if st['exited']:
            o=''.join(base64.b64decode(st[k]).decode('utf-8','replace') for k in ('out-data','err-data') if k in st)
            return o, st.get('exitcode')
        time.sleep(1)
    return '[ainda rodando]', None
def escrever(caminho, dados):
    h=call('guest-file-open',{"path":caminho,"mode":"wb"})
    for i in range(0,len(dados),1<<20):
        call('guest-file-write',{"handle":h,"buf-b64":base64.b64encode(dados[i:i+(1<<20)]).decode()})
    call('guest-file-close',{"handle":h})
def ler(caminho):
    h=call('guest-file-open',{"path":caminho,"mode":"rb"}); out=b''
    while True:
        r=call('guest-file-read',{"handle":h,"count":1<<20}); out+=base64.b64decode(r['buf-b64'])
        if r['eof']: break
    call('guest-file-close',{"handle":h}); return out
def ps_user(ps, t=120):
    ps_sys(r"New-Item -ItemType Directory -Force C:\vt | Out-Null; Remove-Item C:\vt\fim.txt,C:\vt\saida.txt -ErrorAction SilentlyContinue", 30)
    corpo="$ErrorActionPreference='Continue'\n& {\n"+ps+"\n} *> C:\\vt\\saida.txt\n'fim' | Out-File C:\\vt\\fim.txt\n"
    escrever(r"C:\vt\job.ps1", b'\xef\xbb\xbf'+corpo.encode('utf-8'))
    o,_=ps_sys(r'''schtasks /create /f /tn vt /sc once /st 23:59 /ru Quickemu /it /rl highest /tr "conhost.exe --headless powershell -NoProfile -ExecutionPolicy Bypass -File C:\vt\job.ps1" | Out-Null; schtasks /run /tn vt | Out-Null''', 30)
    end=time.time()+t
    while time.time()<end:
        try: o,_=ps_sys(r"Test-Path C:\vt\fim.txt",30)
        except (TimeoutError, OSError): time.sleep(5); continue
        if 'True' in o: break
        time.sleep(2)
    else: return '[ainda rodando]\n'+ps_sys(r"Get-Content C:\vt\saida.txt -Raw -ErrorAction SilentlyContinue",30)[0]
    return ps_sys(r"[Console]::OutputEncoding=[Text.Encoding]::UTF8; Get-Content C:\vt\saida.txt -Raw",30)[0]
FOTO=r'''
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public class D{[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();}'
[D]::SetProcessDPIAware() | Out-Null
$b=[System.Windows.Forms.SystemInformation]::VirtualScreen
$bmp=New-Object System.Drawing.Bitmap $b.Width,$b.Height
$g=[System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($b.Left,$b.Top,0,0,$bmp.Size)
$bmp.Save('C:\vt\foto.png',[System.Drawing.Imaging.ImageFormat]::Png); "$($b.Width)x$($b.Height)"
'''
if __name__=='__main__':
    a=sys.argv
    if a[1]=='sys': o,c=ps_sys(a[2], float(a[3]) if len(a)>3 else 120); print(o); print(f'[exit {c}]')
    elif a[1]=='user': print(ps_user(a[2], float(a[3]) if len(a)>3 else 120))
    elif a[1]=='foto': print(ps_user(FOTO,60).strip()); open(a[2],'wb').write(ler(r'C:\vt\foto.png'))
    elif a[1]=='baixar': open(a[3],'wb').write(ler(a[2]))
    elif a[1]=='enviar': escrever(a[3], open(a[2],'rb').read()); print('enviado', a[3])
