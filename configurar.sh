#!/bin/bash
# Configura a compilação do Quickshell para Windows, com tudo o que é de Linux desligado.
# No notebook (Fedora) é compilação cruzada pelo mingw64-cmake; no Windows, dentro do MSYS2
# MINGW64, é o cmake comum (ver windows/LEIA-ME.md).
RAIZ="$(cd "$(dirname "$0")" && pwd)"
cd "$RAIZ/quickshell" || exit 1
CMAKE=cmake; command -v mingw64-cmake > /dev/null && CMAKE=mingw64-cmake
exec $CMAKE -S . -B ../build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DQS_WIN_DEPS="$RAIZ/deps" -DDISTRIBUTOR="porte Windows" \
  -DUSE_JEMALLOC=OFF -DCRASH_HANDLER=OFF -DWAYLAND=OFF -DX11=OFF -DI3=OFF \
  -DSERVICE_STATUS_NOTIFIER=OFF -DSERVICE_PIPEWIRE=OFF -DSERVICE_MPRIS=OFF -DSERVICE_PAM=OFF \
  -DSERVICE_POLKIT=OFF -DSERVICE_GREETD=OFF -DSERVICE_UPOWER=OFF -DSERVICE_NOTIFICATIONS=OFF \
  -DBLUETOOTH=OFF -DNETWORK=OFF "$@"
