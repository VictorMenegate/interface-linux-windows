# Interface do Linux no Windows

A shell do notebook (Hyprland + tema end-4 "illogical-impulse", que roda no Quickshell) portada para
o Windows: a barra, os painéis, a visão geral e os atalhos são os mesmos arquivos QML do tema,
rodando num Quickshell compilado para Windows. As janelas e áreas de trabalho ficam com o
[komorebi](https://github.com/LGUG2Z/komorebi); os cantos arredondados, com um mod do Windhawk.

Estado em 18/12/2026: funciona numa máquina virtual do Windows 11 (sem placa de vídeo). **Ainda não
rodou em máquina de verdade, com placa de vídeo, jogo ou anti-cheat.** O que foi e o que não foi
testado está em `extras/instalador/LEIA-ME.txt` (o que vai para quem instala).

## O que tem aqui

Este repositório tem dois ramos:

- **`main`** (este): os roteiros, os extras e a cópia das entradas do tema.
- **`quickshell`**: o motor, que é o Quickshell 0.3.2 (commit `4f508be` do original) mais o porte.
  O porte está quase todo em `src/win/`: painel (`panel_window.cpp`), janelas e sistema
  (`desktop.cpp`), atalhos (`hotkeys.cpp`), mídia (`media.cpp`), bandeja (`tray.cpp`), komorebi
  (`komorebi.cpp`) e, em `src/win/shims/`, os módulos QML com os MESMOS nomes dos de Linux
  (`Quickshell.Hyprland`, `Quickshell.Wayland`, `Quickshell.Services.*`), para a shell rodar sem mudança.

| Pasta ou arquivo | O que é |
| --- | --- |
| `entrada/` | Cópia do que vem do notebook: a shell do tema (`ii/`), os `.lua` do Hyprland, configuração, cores e papel de parede. Refeita por `tirar-instantaneo.sh` |
| `sobreposicao/` | O que troca na shell para o Windows: arquivos inteiros e `ajustes.py` (trocas de uma linha) |
| `extras/` | Instalador, scripts com nome de comando Linux, busybox e jq, fontes, komorebi, mod do Windhawk |
| `gerar-atalhos.lua`, `gerar-aparencia.lua` | Leem atalhos e medidas (margens, raio) executando os `.lua` do Hyprland |
| `configurar.sh`, `empacotar.sh` | Configuram a compilação e montam `pacote/` (e `pacote.zip`) |
| `windows/` | Compilar e aplicar DENTRO do Windows, pelo MSYS2 (**ainda não testado**) |
| `vm/`, `ciclo.sh`, `rodar-na-vm.sh`, `atualizar-*.sh` | Teste na máquina virtual do notebook (QEMU): só servem lá |
| `deps/` | CLI11 e a nota de como compilar o Qt5Compat no Fedora |

## Montar

Clonar e trazer o motor para `quickshell/`:

```
git clone <este repositório> interface-linux-windows && cd interface-linux-windows
git worktree add quickshell origin/quickshell
```

**No notebook (Fedora, compilação cruzada):** `mingw64-cmake`, `mingw64-qt6-*`, `lua`, `jq`, `rsync`;
o Qt5Compat conforme `deps/LEIA-ME.md`. Depois `./configurar.sh && ninja -C build && ./empacotar.sh`.

**No Windows:** instalar o [MSYS2](https://www.msys2.org), abrir o terminal "MSYS2 MINGW64" e rodar
`windows/preparar.sh` uma vez; depois `windows/compilar.sh` e, com a interface já instalada,
`windows/aplicar.sh`. Estes três ainda não foram testados.

## Instalar

Extrair `pacote.zip` e rodar `Instalar.cmd`. Ele instala o komorebi e o Windhawk se faltarem, cria o
serviço que liga a interface no login e pede permissão de administrador. Ctrl+Alt+Backspace desliga
tudo. Detalhes e limites em `extras/instalador/LEIA-ME.txt`.

## Licenças do que vem junto

O papel de parede do notebook não está aqui (é arte de terceiros): o pacote montado a partir do
repositório usa um degradê nas cores do tema (`extras/papel-de-parede-padrao.jpg`).

O Quickshell é LGPL-3.0; a shell do tema (end-4/dots-hyprland) é GPL-3.0; o mod do Windhawk
(`custom-corner-radius`, de m417z) é GPL-3.0; o busybox-w32 é GPL-2.0 (binário e código em https://frippery.org/busybox/); o jq é MIT. As fontes em
`extras/fonts` têm as licenças de cada uma.
