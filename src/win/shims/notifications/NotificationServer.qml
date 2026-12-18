import QtQuick
// Servidor de notificações: o Windows não deixa substituir o dele. Fica mudo.
QtObject {
    property bool keepOnReload: true; property bool persistenceSupported: false; property bool bodySupported: true
    property bool bodyMarkupSupported: false; property bool bodyHyperlinksSupported: false
    property bool bodyImagesSupported: false; property bool actionsSupported: false
    property bool actionIconsSupported: false; property bool imageSupported: false
    property bool inlineReplySupported: false; property var extraHints: []
    readonly property QtObject trackedNotifications: QtObject { readonly property var values: [] }
    signal notification(var notification)
}
