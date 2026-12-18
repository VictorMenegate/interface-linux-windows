import QtQuick
QtObject {
    property int id: 1
    property string name: "1"
    property bool active: false
    property bool focused: false
    property bool urgent: false
    property bool hasFullscreen: false
    property var monitor: null
    property var toplevels: ({ values: [] })
    property var lastIpcObject: ({})
    function activate() { Hyprland.dispatch(`hl.dsp.focus({workspace = ${id}})`) }
}
