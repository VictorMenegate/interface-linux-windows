// Prova da etapa 1 do porte: o motor do Quickshell rodando no Windows.
// Um painel no topo da tela, que reserva espaço como a barra de tarefas, com relógio (SystemClock)
// e a saída de um comando do Windows (Quickshell.Io).
import QtQuick
import Quickshell
import Quickshell.Io

ShellRoot {
    PanelWindow {
        id: barra
        anchors { top: true; left: true; right: true }
        implicitHeight: 44
        color: "#d9101417"

        SystemClock { id: relogio; precision: SystemClock.Seconds }

        Process {
            running: true
            command: ["cmd", "/c", "ver"]
            stdout: StdioCollector { onStreamFinished: versao.text = text.trim() }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: 12; width: esquerda.implicitWidth + 28; height: 30; radius: 15; color: "#2296cdf8"
            Text { id: esquerda; anchors.centerIn: parent; color: "#e0e3e8"; font.pixelSize: 14
                   text: "Quickshell no Windows  •  painel " + barra.width + "×" + barra.height }
        }
        Rectangle {
            anchors.centerIn: parent
            width: hora.implicitWidth + 32; height: 30; radius: 15; color: "#2296cdf8"
            Text { id: hora; anchors.centerIn: parent; color: "#96cdf8"; font.pixelSize: 15; font.bold: true
                   text: Qt.formatDateTime(relogio.date, "HH:mm:ss  •  ddd, dd/MM") }
        }
        Text { id: versao; anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right
               anchors.rightMargin: 16; color: "#e0e3e8"; font.pixelSize: 13; text: "..." }
    }
}
