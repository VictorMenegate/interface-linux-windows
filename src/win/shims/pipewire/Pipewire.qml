pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Win

// O som padrão do Windows com a cara do PipeWire: a saída padrão é o volume geral do Windows.
Scope {
    id: root
    readonly property bool ready: WinDesktop.audioReady
    readonly property PwNode defaultAudioSink: saida
    readonly property PwNode defaultAudioSource: null
    property PwNode preferredDefaultAudioSink: saida
    property PwNode preferredDefaultAudioSource: null
    readonly property QtObject nodes: QtObject { readonly property var values: [saida] }
    readonly property QtObject links: QtObject { readonly property var values: [] }
    readonly property QtObject linkGroups: QtObject { readonly property var values: [] }

    PwNode {
        id: saida
        name: "windows"; description: "Windows"; nickname: "Windows"; isSink: true; type: 17
    }
    // Mexeram no volume pela shell: vai para o Windows.
    Connections {
        target: saida.audio
        function onVolumeChanged() { WinDesktop.volume = saida.audio.volume }
        function onMutedChanged() { WinDesktop.muted = saida.audio.muted }
    }
    function puxar() { saida.audio.volume = WinDesktop.volume; saida.audio.muted = WinDesktop.muted }
    Connections { target: WinDesktop; function onAudioChanged() { root.puxar() } }
    Component.onCompleted: puxar()
}
