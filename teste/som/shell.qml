// Prova do som no porte Windows: lê o volume pela cara do PipeWire, muda para 25 % e confere se o
// Windows acompanhou (o WinDesktop relê o volume do Windows a cada 0,3 s).
import QtQuick
import Quickshell
import Quickshell.Services.Pipewire
import Quickshell.Win

ShellRoot {
    readonly property var saida: Pipewire.defaultAudioSink
    Component.onCompleted: console.info(`SOM inicio: shell=${saida.audio.volume.toFixed(2)} windows=${WinDesktop.volume.toFixed(2)} mudo=${saida.audio.muted} pronto=${Pipewire.ready}`)
    Timer { interval: 2500; running: true; onTriggered: { saida.audio.volume = 0.25; console.info("SOM pedi 0.25 pela shell") } }
    Timer { interval: 4500; running: true; onTriggered: console.info(`SOM depois: shell=${saida.audio.volume.toFixed(2)} windows=${WinDesktop.volume.toFixed(2)}`) }
    Timer { interval: 5500; running: true; onTriggered: { WinDesktop.volume = 0.40; } }
    Timer { interval: 7500; running: true; onTriggered: console.info(`SOM de volta: shell=${saida.audio.volume.toFixed(2)} windows=${WinDesktop.volume.toFixed(2)}`) }
}
