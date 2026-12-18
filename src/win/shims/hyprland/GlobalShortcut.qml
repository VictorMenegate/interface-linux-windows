import QtQuick
// Atalho global. Fica registrado em Hyprland.atalhos; o módulo liga a tecla do tema (lida dos
// arquivos de atalhos do Hyprland) a ele pelo WinHotkeys.
QtObject {
    id: root
    property string name
    property string description
    property string appid: "quickshell"
    property string triggerDescription
    signal pressed()
    signal released()
    Component.onCompleted: { Hyprland.atalhos[name] = root; Hyprland.atalhosMudaram() }
    Component.onDestruction: { delete Hyprland.atalhos[name]; Hyprland.atalhosMudaram() }
}
