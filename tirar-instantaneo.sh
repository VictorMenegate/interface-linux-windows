#!/bin/bash
# Copia para entrada/ o que o pacote tira do notebook: a shell do tema (end-4 com as mudanças do
# Victor), os arquivos Lua do Hyprland de onde saem atalhos e medidas, a configuração, as cores e o
# papel de parede. É o que permite montar o pacote no Windows. Só roda no notebook.
set -e
RAIZ="$(cd "$(dirname "$0")" && pwd)"
E="$RAIZ/entrada"
mkdir -p "$E/hypr"
rsync -a --delete --exclude __pycache__ --exclude '*.pyc' --exclude .git ~/.config/quickshell/ii/ "$E/ii/"
# Do Hyprland, só os .lua de onde saem os atalhos e as medidas (e o que eles carregam).
rm -rf "$E/hypr" && mkdir -p "$E/hypr/hyprland" "$E/hypr/custom"
for f in hyprland/keybinds.lua hyprland/general.lua hyprland/variables.lua custom/keybinds.lua custom/general.lua custom/variables.lua; do
  [ -f ~/.config/hypr/$f ] && cp ~/.config/hypr/$f "$E/hypr/$f"
done
cp -r ~/.config/hypr/hyprland/lib "$E/hypr/hyprland/"
cp ~/.config/illogical-impulse/config.json "$E/config.json"
cp ~/.local/state/quickshell/user/generated/colors.json "$E/colors.json"
# Fica só na máquina (ignorado pelo Git): é arte de terceiros.
cp ~/.config/hypr/custom/scripts/mpvpaper_thumbnails/verao-oceano-15qps.mp4.jpg "$E/papel-de-parede.jpg"
