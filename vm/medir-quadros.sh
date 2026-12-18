#!/bin/bash
# Abre a visão geral, arrasta uma miniatura e mede os quadros da janela mais ativa da shell.
cd /mnt/dados/vm/ferramentas
sleep 15
T0=$(timeout 30 python3 -I ag.py '(Get-Date).ToString("HH:mm:ss")' 20 | tr -d '\r\n ')
python3 -I tecla.py ctrl >/dev/null 2>&1; python3 -I tecla.py meta_l >/dev/null 2>&1; sleep 5
timeout 40 python3 -I ag.py '[Rato]::Arrastar(960, 250, 1100, 300)' 30 >/dev/null 2>&1; sleep 3
python3 -I tecla.py esc >/dev/null 2>&1; sleep 3
T1=$(timeout 30 python3 -I ag.py '(Get-Date).ToString("HH:mm:ss"); Copy-Item "$env:TEMP\qs-medir-o.txt" C:\vt\medir.txt -Force' 20 | tr -d '\r\n ')
python3 -I - "$T0" "$T1" <<'PY'
import sys, re, collections
sys.path.insert(0,'/mnt/dados/vm/ferramentas')
import win
t0,t1=sys.argv[1],sys.argv[2]
txt=re.sub(r'\x1b\[[0-9;]*m','',win.ler(r'C:\vt\medir.txt').decode('utf-8','ignore'))
L=[l for l in txt.splitlines() if len(l)>24 and t0<=l[11:19]<=t1]
por=collections.defaultdict(list)
for l in L:
    m=re.search(r'\[window (0x[0-9a-f]+)\].*frame rendered in (\d+)ms, sync=(\d+), render=(\d+), swap=(\d+)',l)
    if m: por[m.group(1)].append((l[11:23],)+tuple(int(x) for x in m.groups()[1:]))
def q(v,p): v=sorted(v); return v[min(len(v)-1,int(len(v)*p))]
def ms(t): h,m,s=t.split(':'); return (int(h)*3600+int(m)*60+float(s))*1000
for k,v in sorted(por.items(), key=lambda kv:-len(kv[1]))[:3]:
    t=[x[1] for x in v]; ts=[ms(x[0]) for x in v]; d=[b-a for a,b in zip(ts,ts[1:]) if b-a<1500] or [0]
    print(f'{t0}-{t1} janela {k[-5:]}: {len(v)} quadros | desenho med {q(t,.5)} p90 {q(t,.9)} ms | intervalo med {round(q(d,.5))} p90 {round(q(d,.9))} ms (~{round(1000/max(1,q(d,.5)))} qps)')
PY
