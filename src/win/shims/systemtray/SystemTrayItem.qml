import QtQuick
QtObject {
    property string id; property string title; property string icon; property string tooltipTitle
    property string tooltipDescription; property int status: 1; property int category: 0
    property bool hasMenu: false; property bool onlyMenu: false; property var menu: null
    // No Windows o menu é o do próprio programa, aberto por ele no lugar do cursor.
    property bool nativeMenu: false
    // Quem cria o item diz o que fazer com o clique: 0 = esquerdo, 1 = direito, 2 = do meio.
    property var handler: null
    function activate() { if (handler) handler(0) }
    function secondaryActivate() { if (handler) handler(1) }
    function scroll(d, h) {}
    function display(w, x, y) { if (handler) handler(1) }
}
