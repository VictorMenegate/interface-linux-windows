pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Win

// As janelas abertas no Windows, no formato que o Quickshell entrega no Wayland.
Scope {
    id: root
    property list<Toplevel> lista
    readonly property QtObject toplevels: QtObject { readonly property var values: root.lista }
    readonly property Toplevel activeToplevel: {
        const ativo = WinDesktop.activeWindow.address
        for (const t of root.lista) if (t.address === ativo) return t
        return null
    }

    Component { id: fabrica; Toplevel {} }

    // Reaproveita o objeto de cada janela entre atualizações: quem guarda a referência não a perde.
    property var porEndereco: ({})
    function atualizar() {
        const vistos = {}
        const nova = []
        for (const c of WinDesktop.clients) {
            let t = porEndereco[c.address]
            if (!t) t = fabrica.createObject(root, { address: c.address })
            t.appId = c.class
            t.title = c.title
            t.activated = c.activated
            t.minimized = c.hidden
            vistos[c.address] = t
            nova.push(t)
        }
        for (const e in porEndereco) if (!vistos[e]) porEndereco[e].destroy()
        porEndereco = vistos
        lista = nova
    }
    Connections { target: WinDesktop; function onClientsChanged() { root.atualizar() } }
    Component.onCompleted: atualizar()
}
