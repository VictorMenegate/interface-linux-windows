import QtQuick
QtObject {
    property bool isActive: false; property bool isRegistered: false; property var flow: null; property string path
    signal authenticationRequestStarted()
}
