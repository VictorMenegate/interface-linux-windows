import QtQuick
QtObject {
    property bool ready: true
    property int id: 0
    property string name
    property string description
    property string nickname
    property bool isSink: false
    property bool isStream: false
    property int type: 0
    property var properties: ({})
    property QtObject audio: QtObject {
        property real volume: 0
        property bool muted: false
        property var volumes: [volume]
    }
}
