import QtQuick
import Quickshell
import Quickshell.Win

// Animação da troca de área de trabalho. No Hyprland a área antiga desliza para fora e a nova para
// dentro; o komorebi troca seco (esconde umas janelas e mostra outras). Aqui a shell tira um
// retrato da tela, cobre a área útil com ele, manda trocar e desliza o retrato para fora: a área
// nova aparece parada por baixo. É meia animação (só a antiga se move), a que dá para fazer sem
// ser o compositor. Vale para as trocas pedidas pela shell (atalhos, barra, visão geral).
Scope {
    id: root
    property bool ativa: false
    property int quadro: 0
    property int sentido: 1          // 1: para uma área de número maior (o retrato sai pela esquerda)
    property var fazer: null         // o que troca de área de fato
    property real avanco: 0          // 0 = retrato parado, 1 = fora da tela
    property int duracao: 320        // ms; 0 = sem animação (windows/aparencia.json, animacao_area_ms)

    function trocar(sentido, fazer) {
        // Já animando, ou com um painel da shell em uso (o retrato o pegaria no meio): troca seca.
        if (root.duracao <= 0 || root.ativa || WinDesktop.ownForeground) { fazer(); return }
        root.sentido = sentido
        root.fazer = fazer
        root.avanco = 0
        root.quadro++
        root.ativa = true
        prazo.restart()
    }
    function retratoPronto() {
        if (!root.fazer) return
        const f = root.fazer
        root.fazer = null
        prazo.stop()
        f()
        folga.restart()
    }
    // O retrato não veio a tempo: troca sem animação, para o atalho nunca ficar esperando.
    Timer { id: prazo; interval: 350; onTriggered: { const f = root.fazer; root.fazer = null; root.ativa = false; if (f) f() } }
    // Tempo para o komorebi trocar as janelas por baixo do retrato antes de ele começar a sair.
    Timer { id: folga; interval: 90; onTriggered: saida.restart() }
    NumberAnimation {
        id: saida
        target: root; property: "avanco"; from: 0; to: 1
        duration: root.duracao; easing.type: Easing.OutCubic
        onFinished: { root.ativa = false; root.avanco = 0 }
    }

    Variants {
        model: WinDesktop.primary ? Quickshell.screens : []

        PanelWindow {
            id: camada
            required property var modelData
            screen: modelData
            visible: root.ativa
            color: "transparent"
            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore

            // Só a área útil desliza: a barra fica no lugar, como no Hyprland.
            property rect util: Qt.rect(0, 0, width, height)
            onBackingWindowVisibleChanged: if (backingWindowVisible) { const u = WinDesktop.workArea(modelData.name); if (u.width > 0) util = u }

            Item {
                x: camada.util.x; y: camada.util.y
                width: camada.util.width; height: camada.util.height
                clip: true

                Image {
                    x: -camada.util.x - root.sentido * root.avanco * camada.util.width
                    y: -camada.util.y
                    width: camada.width; height: camada.height
                    opacity: 1 - root.avanco * 0.6
                    cache: false
                    asynchronous: true
                    source: root.ativa ? "image://qswin-captura/tela/" + encodeURIComponent(camada.modelData.name) + "?" + root.quadro : ""
                    onStatusChanged: if (status === Image.Ready) root.retratoPronto()
                }
            }
        }
    }
}
