import QtCore
import QtQuick
import Quickshell
ShellRoot {
    Component.onCompleted: {
        const n = { Config: StandardPaths.ConfigLocation, State: StandardPaths.StateLocation, Cache: StandardPaths.CacheLocation,
                    GenericCache: StandardPaths.GenericCacheLocation, Home: StandardPaths.HomeLocation, Pictures: StandardPaths.PicturesLocation }
        for (const k in n) console.info(`SONDA ${k}=${StandardPaths.standardLocations(n[k])[0]}`)
        console.info(`SONDA tela=${Quickshell.screens[0].name} ${Quickshell.screens[0].width}x${Quickshell.screens[0].height}`)
        Qt.quit()
    }
}
