pragma Singleton
pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Quickshell.Hyprland

/**
 * Versão do porte Windows: as mesmas propriedades e funções do original, mas em vez de chamar
 * `hyprctl ... -j` os dados vêm prontos (no mesmo formato) do módulo Quickshell.Hyprland do porte.
 */
Singleton {
    id: root
    readonly property var windowList: Hyprland.clientes
    readonly property var addresses: windowList.map(win => win.address)
    readonly property var windowByAddress: {
        const mapa = {};
        for (const win of windowList) mapa[win.address] = win;
        return mapa;
    }
    readonly property var workspaces: Hyprland.areasJson
    readonly property var workspaceIds: workspaces.map(ws => ws.id)
    readonly property var workspaceById: {
        const mapa = {};
        for (const ws of workspaces) mapa[ws.id] = ws;
        return mapa;
    }
    readonly property var activeWorkspace: workspaceById[Hyprland.areaAtiva] ?? null
    readonly property var monitors: Hyprland.monitoresJson
    property var layers: ({})

    function toplevelsForWorkspace(workspace) {
        return ToplevelManager.toplevels.values.filter(toplevel => {
            const address = `0x${toplevel.HyprlandToplevel?.address}`;
            var win = HyprlandData.windowByAddress[address];
            return win?.workspace?.id === workspace;
        })
    }

    function hyprlandClientsForWorkspace(workspace) {
        return root.windowList.filter(win => win.workspace.id === workspace);
    }

    function clientForToplevel(toplevel) {
        if (!toplevel || !toplevel.HyprlandToplevel) {
            return null;
        }
        const address = `0x${toplevel?.HyprlandToplevel?.address}`;
        return root.windowByAddress[address];
    }

    // No Windows os dados se atualizam sozinhos; as funções ficam para quem as chama.
    function updateWindowList() {}
    function updateLayers() {}
    function updateMonitors() {}
    function updateWorkspaces() {}
    function updateAll() {}

    function biggestWindowForWorkspace(workspaceId) {
        const windowsInThisWorkspace = HyprlandData.windowList.filter(w => w.workspace.id == workspaceId);
        return windowsInThisWorkspace.reduce((maxWin, win) => {
            const maxArea = (maxWin?.size?.[0] ?? 0) * (maxWin?.size?.[1] ?? 0);
            const winArea = (win?.size?.[0] ?? 0) * (win?.size?.[1] ?? 0);
            return winArea > maxArea ? win : maxWin;
        }, null);
    }
}
