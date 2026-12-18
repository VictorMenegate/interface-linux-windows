import QtQuick
import Quickshell.Win

// Uma janela do Windows com a cara do Toplevel do Wayland.
QtObject {
    property string address
    property string appId
    property string title
    property bool activated: false
    property bool maximized: false
    property bool minimized: false
    property bool fullscreen: false
    property var screens: []
    property var parent: null
    function activate() { WinDesktop.focusWindow(address) }
    function close() { WinDesktop.closeWindow(address) }
    function fullscreenOn(screen) {}
    function setRectangle(window, rect) {}
    function unsetRectangle() {}
}
