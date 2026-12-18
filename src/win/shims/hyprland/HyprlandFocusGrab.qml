import QtQuick
import Quickshell.Win

// "Clicou fora, fecha": no Hyprland é um protocolo próprio. No Windows o painel com teclado vira a
// janela da frente; quando a frente passa a ser de outro programa, o clique foi fora.
QtObject {
    id: root
    property var windows: []
    property bool active: false
    signal cleared()

    property bool jaTeveAFrente: false
    property int semAFrente: 0
    property int cliques: 0
    onActiveChanged: { jaTeveAFrente = false; semAFrente = 0; cliques = WinDesktop.clickSerial() }
    property Timer vigia: Timer {
        interval: 200; repeat: true; running: root.active
        onTriggered: {
            // Clique no fundo (papel de parede): a janela da frente não muda, porque o fundo é um
            // painel da própria shell, mas é clique fora do mesmo jeito.
            const serie = WinDesktop.clickSerial()
            if (serie !== root.cliques) {
                root.cliques = serie
                // (Vale mesmo sem o painel ter chegado a ter a frente: a lateral aberta pelo teclado
                // sobre a área de trabalho vazia nem sempre a recebe.)
                if (WinDesktop.lastClickOnDesktop() && !Hyprland.passoAtual) { root.active = false; root.cleared(); return }
            }
            if (WinDesktop.ownForeground) { root.jaTeveAFrente = true; root.semAFrente = 0; return }
            // A própria shell tirou a frente de si por um instante (mover uma janela de área exige
            // pôr essa janela na frente): não é clique fora.
            if (Hyprland.segurarFoco) return
            // Só depois de ter tido a frente: enquanto o painel abre, ela ainda é de quem estava antes.
            // Duas conferidas seguidas: uma só pode ser a passagem do foco de um painel da shell a outro.
            if (root.jaTeveAFrente && ++root.semAFrente >= 2) {
                console.info(`[porte Windows] painel fechado por perder a frente para: ${WinDesktop.frontInfo()}`)
                root.active = false; root.cleared()
            }
        }
    }
}
