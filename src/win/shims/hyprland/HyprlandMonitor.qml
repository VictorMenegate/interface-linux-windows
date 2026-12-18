import QtQuick
QtObject {
    property int id: 0
    property string name
    property string description
    property int x: 0
    property int y: 0
    property int width: 0
    property int height: 0
    property real scale: 1
    property bool focused: true
    property HyprlandWorkspace activeWorkspace: null
    property var lastIpcObject: ({})
}
