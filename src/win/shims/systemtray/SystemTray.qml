pragma Singleton
import QtQuick
import QtQml
import Quickshell
import Quickshell.Win

// A bandeja do sistema do Windows (WinTray) com a cara do StatusNotifierItem do Linux.
Scope {
    id: root
    readonly property QtObject items: QtObject { property var values: [] }

    Instantiator {
        // Só a shell principal hospeda a bandeja (a janela de Configurações é outra instância).
        model: WinDesktop.primary ? WinTray.keys : []
        delegate: SystemTrayItem {
            required property string modelData
            readonly property var info: { WinTray.revision; return WinTray.info(modelData) }
            title: info.tip ?? ""
            tooltipTitle: info.tip ?? ""
            icon: info.icon ?? ""
            // O clique direito abre o menu do tema (fixar/desafixar); dele se chega ao menu do programa.
            hasMenu: true
            nativeMenu: info.clickable ?? false
            handler: button => WinTray.click(modelData, button)
            Component.onCompleted: id = info.id ?? modelData
        }
        onObjectAdded: (index, object) => root.items.values = [...root.items.values, object]
        onObjectRemoved: (index, object) => root.items.values = root.items.values.filter(o => o !== object)
    }
}
