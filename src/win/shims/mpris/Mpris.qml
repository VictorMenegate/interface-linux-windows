pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Win

// O que está tocando no Windows (WinMedia) com a cara do MPRIS: um tocador, o da sessão de mídia
// atual do sistema.
Scope {
    id: root
    readonly property QtObject players: QtObject { readonly property var values: WinMedia.available ? [tocador] : [] }

    MprisPlayer {
        id: tocador
        dbusName: "org.mpris.MediaPlayer2.windows"
        uniqueId: "windows"
        // "Spotify.exe" ou "Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic" -> um nome curto
        identity: {
            const a = WinMedia.app
            return a.endsWith(".exe") ? a.slice(0, -4) : (a.split("!")[0].split("_")[0].split(".").pop() || a)
        }
        desktopEntry: identity.toLowerCase()
        trackTitle: WinMedia.title
        trackArtist: WinMedia.artist
        trackAlbum: WinMedia.album
        trackArtUrl: WinMedia.art
        // Posição e duração por atribuição, não por ligação: a shell escreve em `position` para
        // pular na faixa, e isso desfaria a ligação.
        length: WinMedia.length
        lengthSupported: WinMedia.length > 0
        positionSupported: WinMedia.length > 0
        canSeek: WinMedia.length > 0
        property bool deDentro: false
        onPositionChanged: if (!deDentro && Math.abs(position - WinMedia.position) > 1.5) WinMedia.seek(position)
        isPlaying: WinMedia.playing
        playbackState: WinMedia.playing ? 1 : 2          // MprisPlaybackState.Playing / Paused
        canControl: true; canPlay: true; canPause: true; canTogglePlaying: true
        canGoNext: true; canGoPrevious: true
        metadata: ({ "xesam:title": WinMedia.title, "xesam:artist": [WinMedia.artist], "xesam:album": WinMedia.album })
        function togglePlaying() { WinMedia.togglePlaying() }
        function play() { if (!WinMedia.playing) WinMedia.togglePlaying() }
        function pause() { if (WinMedia.playing) WinMedia.togglePlaying() }
        function next() { WinMedia.next() }
        function previous() { WinMedia.previous() }
        onTrackTitleChanged: postTrackChanged()
    }
    Connections {
        target: WinMedia
        function onPositionChanged() { tocador.deDentro = true; tocador.position = WinMedia.position; tocador.deDentro = false }
    }
}
