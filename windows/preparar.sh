#!/bin/bash
# Instala no MSYS2 o que a compilação do porte precisa. Rodar UMA vez, no terminal "MSYS2 MINGW64".
# AINDA NÃO TESTADO: escrito em 18/12/2026 a partir dos pacotes que o Fedora usa na compilação cruzada.
set -e
pacman -S --needed --noconfirm git rsync zip unzip jq lua python \
  mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-pkgconf \
  mingw-w64-x86_64-qt6-base mingw-w64-x86_64-qt6-declarative mingw-w64-x86_64-qt6-svg \
  mingw-w64-x86_64-qt6-shadertools mingw-w64-x86_64-qt6-5compat mingw-w64-x86_64-qt6-positioning
