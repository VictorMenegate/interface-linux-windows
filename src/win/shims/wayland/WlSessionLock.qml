import QtQuick
// A tela de bloqueio no Windows é a do próprio Windows.
QtObject {
    property bool locked: false
    property bool secure: false
    default property Component surface
}
