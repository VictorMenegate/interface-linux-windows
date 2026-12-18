import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Quickshell.Win

// O vidro dos painéis no Windows.
// No Hyprland o tema usa blur com `xray` (o que aparece desfocado é o papel de parede, não as
// janelas de trás) e `ignore_alpha` (só desfoca onde o painel é opaco o bastante). Aqui é o mesmo
// desenho, feito pelo próprio painel: o papel de parede do Windows desfocado, alinhado à tela,
// aparecendo só onde o conteúdo do painel tem alfa acima do limiar.
Item {
    id: root
    property Item alvo                       // o conteúdo do painel, que serve de máscara
    property real limiar: 0.1                // o ignore_alpha da regra de camada

    anchors.fill: parent
    visible: WinDesktop.wallpaper.toString() !== "" && root.alvo !== null

    // O papel de parede do tamanho da tela, posto onde a tela está em relação a esta janela.
    Image {
        id: papel
        visible: false
        x: Screen.virtualX - (root.Window.window?.x ?? 0)
        y: Screen.virtualY - (root.Window.window?.y ?? 0)
        width: Screen.width
        height: Screen.height
        source: WinDesktop.wallpaper
        fillMode: Image.PreserveAspectCrop      // o "Preencher" do Windows
        asynchronous: true
        cache: false
        sourceSize.width: Screen.width
    }

    // Desfocado inteiro (a imagem é parada, então isto é calculado uma vez). Valores próximos do
    // blur do tema no Hyprland: size 10 com 3 passadas, contraste 0,89, vibrancy 0,5.
    MultiEffect {
        id: desfocado
        visible: false
        x: papel.x; y: papel.y; width: papel.width; height: papel.height
        source: papel
        autoPaddingEnabled: false
        blurEnabled: true; blur: 1.0; blurMax: 64; blurMultiplier: 1.5
        contrast: -0.11; saturation: 0.3
    }

    // Só o pedaço que fica atrás desta janela.
    ShaderEffectSource {
        id: pedaco
        visible: false
        sourceItem: desfocado
        sourceRect: Qt.rect(-papel.x, -papel.y, root.width, root.height)
        width: root.width; height: root.height
    }

    ShaderEffectSource {
        id: mascara
        visible: false
        sourceItem: root.alvo
        width: root.width; height: root.height
        live: true
        hideSource: false
    }

    MultiEffect {
        anchors.fill: parent
        source: pedaco
        maskEnabled: true
        maskSource: mascara
        maskThresholdMin: root.limiar
        maskSpreadAtMin: 0.04
    }
}
