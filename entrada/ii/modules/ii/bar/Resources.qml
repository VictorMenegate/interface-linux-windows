import qs.modules.common
import qs.services
import QtQuick
import QtQuick.Layouts
import Quickshell.Io

MouseArea {
    id: root
    property bool borderless: Config.options.bar.borderless
    property bool alwaysShowAllResources: false
    implicitWidth: rowLayout.implicitWidth + rowLayout.anchors.leftMargin + rowLayout.anchors.rightMargin
    implicitHeight: Appearance.sizes.barHeight
    hoverEnabled: !Config.options.bar.tooltips.clickToShow

    RowLayout {
        id: rowLayout

        spacing: 0
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4

        Resource {
            iconName: "memory"
            percentage: ResourceUsage.memoryUsedPercentage
            warningThreshold: Config.options.bar.resources.memoryWarningThreshold
        }

        // No lugar da troca (que quase sempre fica em 0): o uso da NVIDIA, que desenha a tela desde
        // 01/12/2026. Mesmos três assuntos do balão: memória, vídeo e processador.
        Resource {
            iconName: "videogame_asset"
            percentage: root.nvidiaUso
            // Sempre à vista, como a memória (a troca escondia com música tocando; ele quer ver a NVIDIA)
            Layout.leftMargin: 6
            warningThreshold: 90
        }

        Resource {
            iconName: "planner_review"
            percentage: ResourceUsage.cpuUsage
            shown: Config.options.bar.resources.alwaysShowCpu || 
                !(MprisController.activePlayer?.trackTitle?.length > 0) ||
                root.alwaysShowAllResources
            Layout.leftMargin: shown ? 6 : 0
            warningThreshold: Config.options.bar.resources.cpuWarningThreshold
        }

    }

    ResourcesPopup {
        hoverTarget: root
    }

    // Uso da NVIDIA (0 a 1). Um nvidia-smi só, que imprime a cada 3 s (-l 3), em vez de abrir um
    // processo novo toda vez. Se ele sair (driver recarregado, sessão sem NVIDIA), tenta de novo.
    property real nvidiaUso: 0
    Item {
        visible: false
        Process {
            id: nvidiaSmi
            running: true
            command: ["nvidia-smi", "--query-gpu=utilization.gpu", "--format=csv,noheader,nounits", "-l", "3"]
            stdout: SplitParser {
                onRead: linha => {
                    const v = parseFloat(linha);
                    if (!isNaN(v)) root.nvidiaUso = v / 100;
                }
            }
            onExited: reabrir.start()
        }
        Timer {
            id: reabrir
            interval: 30000
            onTriggered: nvidiaSmi.running = true
        }
    }
}
