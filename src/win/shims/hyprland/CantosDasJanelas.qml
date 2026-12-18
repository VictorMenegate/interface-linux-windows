import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import Quickshell
import Quickshell.Win

// Cantos arredondados nas janelas dos programas (ver src/win/corners.hpp): uma camada por tela, por
// cima de tudo, onde cada canto de janela recebe um remendo do papel de
// parede com a forma do lado de fora do arco. O "papel de parede" é o retrato do painel de fundo
// da própria shell, que é exatamente o que está atrás das janelas (com relógio e deslocamento).
Variants {
    // Só na shell principal e só com raio: a camada é uma janela do tamanho da tela, e uma delas
    // sem recorte (a da janela de Configurações, que é outra instância) tampava o rato inteiro.
    model: WinDesktop.primary && WinDesktop.cornerRadius > 0 ? Quickshell.screens : []

    PanelWindow {
        id: camada
        required property var modelData
        screen: modelData
        color: "transparent"
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore

        readonly property var dados: WinDesktop.windowCorners[modelData.name] ?? null
        readonly property var cantos: dados?.cantos ?? []
        readonly property string fundo: dados?.fundo ?? ""
        property int quadro: 0

        // A camada é do tamanho da tela, mas só "existe" nos remendos: o WinDesktop recorta a janela
        // nessa forma a cada mudança, e o clique em qualquer outro lugar vai para o que está embaixo.
        // (A janela nativa só existe depois de mostrada, por isso o registro se repete.)
        onBackingWindowVisibleChanged: WinDesktop.registerCornerLayer(camada, modelData.name)
        Component.onCompleted: WinDesktop.registerCornerLayer(camada, modelData.name)

        // O retrato do painel de fundo, refeito de tempos em tempos (o relógio da área de trabalho
        // muda, o papel de parede desliza ao trocar de área).
        Image {
            id: retrato
            visible: false
            width: camada.width
            height: camada.height
            cache: false
            asynchronous: true
            retainWhileLoading: true
            source: camada.fundo !== "" && camada.cantos.length > 0
                ? "image://qswin-captura/janela/" + camada.fundo + "?" + camada.quadro : ""
        }
        Timer { interval: 3000; repeat: true; running: camada.cantos.length > 0; onTriggered: camada.quadro++ }
        Connections { target: WinDesktop; function onWallpaperChanged() { camada.quadro++ } }

        Repeater {
            // A contagem muda pouco (abrir ou fechar janela); a posição de cada canto, o tempo todo.
            model: retrato.status === Image.Ready ? camada.cantos.length : 0

            delegate: Item {
                id: canto
                required property int index
                readonly property var d: camada.cantos[index] ?? null
                readonly property real r: d?.r ?? 0
                readonly property int c: d?.c ?? 0
                visible: d !== null
                width: r
                height: r
                x: (d?.x ?? 0) - (c % 2 === 1 ? r : 0)
                y: (d?.y ?? 0) - (c >= 2 ? r : 0)

                ShaderEffectSource {
                    id: pedaco
                    visible: false
                    width: canto.r
                    height: canto.r
                    sourceItem: retrato
                    sourceRect: Qt.rect(canto.x, canto.y, canto.r, canto.r)
                }

                // O quadrado do canto menos o quarto de círculo, desenhado para o canto de cima à
                // esquerda e espelhado para os outros três.
                Item {
                    id: forma
                    visible: false
                    width: canto.r
                    height: canto.r
                    layer.enabled: true
                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        transform: Scale {
                            origin.x: canto.r / 2
                            origin.y: canto.r / 2
                            xScale: canto.c % 2 === 1 ? -1 : 1
                            yScale: canto.c >= 2 ? -1 : 1
                        }
                        ShapePath {
                            strokeWidth: -1
                            fillColor: "white"
                            startX: 0; startY: 0
                            PathLine { x: canto.r; y: 0 }
                            PathArc { x: 0; y: canto.r; radiusX: canto.r; radiusY: canto.r; direction: PathArc.Counterclockwise }
                            PathLine { x: 0; y: 0 }
                        }
                    }
                }

                MultiEffect {
                    anchors.fill: parent
                    source: pedaco
                    maskEnabled: true
                    maskSource: forma
                }
            }
        }
    }
}
