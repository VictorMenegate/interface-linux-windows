import QtQuick

// Retrato de uma janela ou de um monitor. No Wayland é o protocolo de captura do compositor; aqui
// é uma imagem pedida ao provedor "qswin-captura" (src/win/capture.cpp), refeita uma vez por
// segundo enquanto `live` e à vista. `captureSource` é um Toplevel (tem `address`) ou uma tela
// (tem `name`).
Item {
    id: root
    property var captureSource: null
    property bool live: false
    property bool paintCursor: false
    property int constraintSize: 0
    readonly property bool hasContent: imagem.status === Image.Ready && imagem.implicitWidth > 1
    readonly property size sourceSize: Qt.size(imagem.implicitWidth, imagem.implicitHeight)
    signal stopped()

    property int quadro: 0
    function captureFrame() { quadro++ }

    readonly property string alvo: {
        const s = captureSource
        if (!s) return ""
        if (s.address !== undefined) return "janela/" + s.address
        if (s.name !== undefined) return "tela/" + encodeURIComponent(s.name)
        return ""
    }

    // Como no original: com constraintSize, o tamanho sugerido é o do conteúdo cabendo nesse lado.
    readonly property real fator: constraintSize > 0 && hasContent
        ? constraintSize / Math.max(imagem.implicitWidth, imagem.implicitHeight) : 1
    implicitWidth: hasContent ? imagem.implicitWidth * fator : 0
    implicitHeight: hasContent ? imagem.implicitHeight * fator : 0

    Image {
        id: imagem
        anchors.fill: parent
        z: -1 // os filhos que a shell põe dentro do ScreencopyView (ícone, realce) ficam por cima
        asynchronous: true
        cache: false
        retainWhileLoading: true // sem isso a miniatura pisca a cada quadro novo
        fillMode: Image.Stretch
        // Pede já do tamanho em que vai aparecer: a redução é feita fora da thread da interface.
        sourceSize: Qt.size(Math.max(1, Math.ceil(root.width * 2)), Math.max(1, Math.ceil(root.height * 2)))
        source: root.alvo !== "" && root.width > 0 ? "image://qswin-captura/" + root.alvo + "?" + root.quadro : ""
    }

    Timer {
        running: root.live && root.visible && root.alvo !== ""
        interval: 1000
        repeat: true
        onTriggered: root.quadro++
    }
}
