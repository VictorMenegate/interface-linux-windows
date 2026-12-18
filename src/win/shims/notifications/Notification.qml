import QtQuick
QtObject {
    property int id; property string appName; property string appIcon; property string summary; property string body
    property string image; property int urgency: 1; property var actions: []; property real expireTimeout: 0
    property bool tracked: false; property bool resident: false
    property bool hasInlineReply: false; property string desktopEntry; property var hints: ({})
    signal closed(int reason)
    function expire() {} function dismiss() {} function sendInlineReply(t) {}
}
