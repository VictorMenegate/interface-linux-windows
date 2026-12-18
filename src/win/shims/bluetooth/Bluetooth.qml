pragma Singleton
import QtQuick
// Bluetooth: ainda sem leitura no porte Windows.
QtObject {
    readonly property var defaultAdapter: null
    readonly property QtObject adapters: QtObject { readonly property var values: [] }
    readonly property QtObject devices: QtObject { readonly property var values: [] }
}
