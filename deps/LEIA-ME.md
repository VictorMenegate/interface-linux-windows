# deps

- `include/CLI/`: os cabeçalhos do CLI11, que o Quickshell usa para a linha de comando. O Fedora
  não tem o pacote para mingw; o CMake do porte os acha por `-DQS_WIN_DEPS=<esta pasta>`.
- `qt5compat/` (fora do Git): o módulo Qt5Compat (os `GraphicalEffects` que a shell usa), que o Qt
  para Windows do Fedora não traz. Compilado à parte a partir do código do Qt, na mesma versão do
  `mingw64-qt6-qtbase` instalado (6.11.2 em dezembro de 2026):

  ```
  mkdir -p deps/qt5compat && cd deps/qt5compat
  curl -LO https://download.qt.io/official_releases/qt/6.11/6.11.2/submodules/qt5compat-everywhere-src-6.11.2.tar.xz
  mkdir src && tar -xf qt5compat-*.tar.xz -C src --strip-components=1
  mingw64-cmake -S src -B build -G Ninja -DQT_HOST_PATH=/usr && ninja -C build
  ```

  No Windows (MSYS2) isto não é preciso: o Qt5Compat é o pacote `mingw-w64-x86_64-qt6-5compat`.
