import QtQuick
QtObject {
    property string name; property string deviceName; property string address; property string icon
    property bool connected: false; property bool paired: false; property bool bonded: false
    property bool trusted: false; property bool blocked: false; property bool pairing: false
    property bool batteryAvailable: false; property real battery: 0; property int state: 0
    property var adapter: null; property string dbusPath
    function connect() {} function disconnect() {} function pair() {} function cancelPair() {} function forget() {}
}
