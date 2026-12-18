import qs.modules.common
import qs.modules.common.widgets
import qs.services
import QtQuick
import QtQuick.Layouts
import Quickshell.Io

// Balão de recursos da barra (refeito em 01/12/2026 para o Victor): memória com o total instalado,
// as duas placas de vídeo (a NVIDIA desenha a tela desde 01/12; a integrada só mostra) e a CPU com
// temperatura. Números com vírgula. As placas e a temperatura são lidas a cada 2 s só enquanto o balão
// está aberto (o balão só existe durante o hover).
StyledPopup {
    id: root

    function gb(kb) {
        return (kb / (1024 * 1024)).toFixed(1).replace(".", ",") + " GB";
    }

    // Reserva fixa da integrada (UMA, 512 MB desde 01/12) e total instalado (soma arredondada para cima)
    property real videoKB: 0
    readonly property real instaladaGB: Math.ceil((ResourceUsage.memoryTotal + videoKB) / (1024 * 1024))

    // Placas e temperatura
    property string nvUso: "--"
    property string nvMem: "--"
    property string nvTemp: "--"
    property string igpuUso: "--"
    property string cpuTemp: "--"

    Item {
        visible: false
        Process {
            id: leitura
            running: true
            command: ["bash", "-c",
                "v=$(cat /sys/class/drm/card*/device/mem_info_vram_total 2>/dev/null | head -1); " +
                "b=$(cat /sys/class/drm/card*/device/gpu_busy_percent 2>/dev/null | head -1); " +
                "n=$(nvidia-smi --query-gpu=utilization.gpu,memory.used,memory.total,temperature.gpu --format=csv,noheader,nounits 2>/dev/null | head -1); " +
                "t=''; for h in /sys/class/hwmon/hwmon*; do case \"$(cat $h/name 2>/dev/null)\" in k10temp|coretemp) t=$(cat $h/temp1_input);; esac; done; " +
                "echo \"$v|$b|$n|$t\""]
            stdout: StdioCollector {
                id: saida
                onStreamFinished: {
                    const p = saida.text.trim().split("|");
                    root.videoKB = (parseFloat(p[0]) || 0) / 1024;
                    root.igpuUso = p[1] !== "" ? p[1] + "%" : "--";
                    const n = (p[2] || "").split(",").map(x => x.trim());
                    if (n.length === 4 && n[0] !== "") {
                        root.nvUso = n[0] + "%";
                        root.nvMem = (n[1] / 1024).toFixed(1).replace(".", ",") + " de " + Math.round(n[2] / 1024) + " GB";
                        root.nvTemp = Math.round(parseFloat(n[3])) + " °C";
                    }
                    root.cpuTemp = p[3] ? Math.round(parseInt(p[3]) / 1000) + " °C" : "--";
                }
            }
        }
        Timer {
            interval: 2000
            running: true
            repeat: true
            onTriggered: leitura.running = true
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: 16

        Column {
            anchors.top: parent.top
            spacing: 8

            StyledPopupHeaderRow {
                icon: "memory"
                label: "Memória"
            }
            Column {
                spacing: 4
                StyledPopupValueRow {
                    icon: "clock_loader_60"
                    label: "Em uso:"
                    value: root.gb(ResourceUsage.memoryUsed)
                }
                StyledPopupValueRow {
                    icon: "check_circle"
                    label: "Livre:"
                    value: root.gb(ResourceUsage.memoryFree)
                }
                StyledPopupValueRow {
                    icon: "empty_dashboard"
                    label: "Total:"
                    value: root.instaladaGB + " GB"
                }
                StyledPopupValueRow {
                    visible: ResourceUsage.swapTotal > 0
                    icon: "swap_horiz"
                    label: "Troca:"
                    value: root.gb(ResourceUsage.swapUsed) + " de " + Math.round(ResourceUsage.swapTotal / (1024 * 1024)) + " GB"
                }
            }
        }

        Column {
            anchors.top: parent.top
            spacing: 8

            StyledPopupHeaderRow {
                icon: "videogame_asset"
                label: "Vídeo"
            }
            Column {
                spacing: 4
                StyledPopupValueRow {
                    icon: "bolt"
                    label: "NVIDIA:"
                    value: root.nvUso
                }
                StyledPopupValueRow {
                    icon: "memory_alt"
                    label: "Memória:"
                    value: root.nvMem
                }
                StyledPopupValueRow {
                    icon: "thermostat"
                    label: "Temperatura:"
                    value: root.nvTemp
                }
                StyledPopupValueRow {
                    // Só aparece onde há placa integrada AMD (no PC de mesa só com NVIDIA, some)
                    visible: root.igpuUso !== "--"
                    icon: "developer_board"
                    label: "Integrada:"
                    value: root.igpuUso + (root.videoKB > 0 ? " · " + root.gb(root.videoKB) : "")
                }
            }
        }

        Column {
            anchors.top: parent.top
            spacing: 8

            StyledPopupHeaderRow {
                icon: "planner_review"
                label: "Processador"
            }
            Column {
                spacing: 4
                StyledPopupValueRow {
                    icon: "bolt"
                    label: "Uso:"
                    value: `${Math.round(ResourceUsage.cpuUsage * 100)}%`
                }
                StyledPopupValueRow {
                    icon: "thermostat"
                    label: "Temperatura:"
                    value: root.cpuTemp
                }
                StyledPopupValueRow {
                    icon: "speed"
                    label: "Máximo:"
                    value: ResourceUsage.maxAvailableCpuString.replace(".", ",")
                }
            }
        }
    }
}
