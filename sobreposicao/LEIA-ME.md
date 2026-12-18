# Sobreposição do Windows

Os únicos arquivos da shell (`~/.config/quickshell/ii`) que mudam para o porte Windows. O
`empacotar.sh` copia a shell inteira do notebook e põe estes por cima.

- `panelFamilies/IllogicalImpulseFamily.qml`: o arquivo do notebook com uma linha a menos, a da tela
  de bloqueio (no Windows o bloqueio é o do próprio sistema). Gerado a partir do original.
- `services/HyprlandData.qml`: o original chama `hyprctl ... -j` cinco vezes. Aqui os mesmos dados
  (mesmos nomes de propriedade, mesmo formato) vêm do módulo `Quickshell.Hyprland` do porte.
