import QtQuick
// O Kirigami.Icon que a shell usa para ícone de programa, só com o que ela pede dele.
Item {
    id: root
    property var source
    property color color: "transparent"
    property bool isMask: false
    property bool animated: false
    property bool roundToIconSize: true
    property string fallback
    property bool valid: imagem.status === Image.Ready
    implicitWidth: 32; implicitHeight: 32
    Image {
        id: imagem
        anchors.fill: parent
        sourceSize: Qt.size(root.width, root.height)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        source: {
            const s = `${root.source ?? ""}`
            if (s === "") return ""
            return s.includes("/") || s.includes(":") ? s : `image://icon/${s}`
        }
    }
}
