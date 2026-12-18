// Prova da mídia no porte Windows: só o leitor nativo, sem a shell do tema.
import QtQuick
import Quickshell
import Quickshell.Win

ShellRoot {
    Component.onCompleted: console.info("MIDIA inicio")
    Connections {
        target: WinMedia
        function onChanged() { console.info(`MIDIA disponivel=${WinMedia.available} tocando=${WinMedia.playing} titulo=[${WinMedia.title}] artista=[${WinMedia.artist}] disco=[${WinMedia.album}] app=[${WinMedia.app}]`) }
    }
    Timer { interval: 6000; running: true; onTriggered: { console.info("MIDIA pedi pausar"); WinMedia.togglePlaying() } }
    Timer { interval: 10000; running: true; onTriggered: { console.info("MIDIA pedi tocar"); WinMedia.togglePlaying() } }
}
