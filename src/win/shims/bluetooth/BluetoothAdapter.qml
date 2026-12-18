import QtQuick
QtObject {
    property string name; property string adapterId; property bool enabled: false; property int state: 0
    property bool discovering: false; property bool discoverable: false; property bool pairable: false
    property real discoverableTimeout: 0; property real pairableTimeout: 0; property string dbusPath
    readonly property QtObject devices: QtObject { readonly property var values: [] }
}
