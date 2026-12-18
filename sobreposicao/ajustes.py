#!/usr/bin/env python3
"""Ajustes de uma linha em arquivos da shell, aplicados na cópia do pacote (nunca em ~/.config).
Cada um é uma troca de texto exata; se o trecho original sumir numa versão nova do end-4, o
empacotamento para e avisa, em vez de seguir com a shell quebrada."""
import sys
RAIZ = sys.argv[1]
AJUSTES = [
    # No Windows o endereço de arquivo é "file:///C:/pasta": tirar só "file://" deixa "/C:/pasta",
    # que não é caminho válido. Tira-se também a barra antes da letra da unidade.
    ('modules/common/functions/FileUtils.qml',
     '        return s.startsWith("file://") ? s.slice(7) : s;',
     '        if (s.startsWith("file://")) s = s.slice(7);\n'
     '        return /^\\/[A-Za-z]:\\//.test(s) ? s.slice(1) : s; // porte Windows'),
    # Bandeja no Windows: o menu do ícone é o do próprio programa (não vem por D-Bus). O menu do
    # tema continua abrindo no clique direito, com Fixar/Desafixar, e ganha a entrada "Menu do
    # programa", que entrega o clique direito ao programa (ele abre o menu dele no cursor).
    ('modules/ii/bar/SysTrayMenu.qml',
     'import Quickshell\n',
     'import Quickshell\nimport Quickshell.Services.SystemTray // porte Windows\n'),
    ('modules/ii/bar/SysTrayMenu.qml',
     '        Repeater {\n            id: menuEntriesRepeater\n',
     '        RippleButton { // porte Windows\n'
     '            id: nativeEntry\n'
     '            readonly property var trayItem: SystemTray.items.values.find(i => i.id === root.trayItemId) ?? null\n'
     '            buttonRadius: popupBackground.radius - popupBackground.padding\n'
     '            horizontalPadding: 12\n'
     '            implicitWidth: contentItem.implicitWidth + horizontalPadding * 2\n'
     '            implicitHeight: 36\n'
     '            Layout.fillWidth: true\n'
     '            visible: (trayItem?.nativeMenu ?? false) && stackView.depth === 1\n'
     '            releaseAction: () => { const item = trayItem; root.close(); if (item) item.secondaryActivate(); }\n'
     '            contentItem: RowLayout {\n'
     '                anchors { verticalCenter: parent.verticalCenter; left: parent.left; right: parent.right\n'
     '                          leftMargin: nativeEntry.horizontalPadding; rightMargin: nativeEntry.horizontalPadding }\n'
     '                spacing: 8\n'
     '                MaterialSymbol { iconSize: 18; text: "menu" }\n'
     '                StyledText { Layout.fillWidth: true; text: "Menu do programa" }\n'
     '            }\n'
     '        }\n'
     '\n'
     '        Repeater {\n            id: menuEntriesRepeater\n'),
    # Os cantos curvos embaixo da barra (estilo "abraço") ficam FORA da máscara da janela. No Wayland
    # a máscara é só de clique; no Windows ela recorta também o desenho, e os cantos sumiam. Aqui a
    # máscara ganha os dois cantos, na forma exata deles (o quadrado menos o círculo, com 2 px de
    # folga para a borda suavizada), sem tampar o clique no resto da faixa.
    ('modules/ii/bar/Bar.qml',
     '                mask: Region {\n                    item: hoverMaskRegion\n                }\n',
     '                // porte Windows: cantos curvos da barra dentro da máscara\n'
     '                readonly property int cantoR: (showBarBackground && Config.options.bar.cornerStyle === 0) ? Appearance.rounding.screenRounding : 0\n'
     '                readonly property int cantoY: Config.options.bar.bottom ? 0 : Appearance.sizes.barHeight\n'
     '                readonly property int circuloY: Config.options.bar.bottom ? -cantoR : Appearance.sizes.barHeight\n'
     '                mask: Region {\n'
     '                    item: hoverMaskRegion\n'
     '                    Region {\n'
     '                        x: 0; y: barRoot.cantoY; width: barRoot.cantoR; height: barRoot.cantoR\n'
     '                        Region {\n'
     '                            x: 2; y: barRoot.circuloY + 2\n'
     '                            width: Math.max(0, barRoot.cantoR * 2 - 4); height: Math.max(0, barRoot.cantoR * 2 - 4)\n'
     '                            shape: RegionShape.Ellipse; intersection: Intersection.Subtract\n'
     '                        }\n'
     '                    }\n'
     '                    Region {\n'
     '                        x: barRoot.width - barRoot.cantoR; y: barRoot.cantoY; width: barRoot.cantoR; height: barRoot.cantoR\n'
     '                        Region {\n'
     '                            x: barRoot.width - barRoot.cantoR * 2 + 2; y: barRoot.circuloY + 2\n'
     '                            width: Math.max(0, barRoot.cantoR * 2 - 4); height: Math.max(0, barRoot.cantoR * 2 - 4)\n'
     '                            shape: RegionShape.Ellipse; intersection: Intersection.Subtract\n'
     '                        }\n'
     '                    }\n'
     '                }\n'),
]
for arquivo, antes, depois in AJUSTES:
    caminho = f'{RAIZ}/{arquivo}'
    texto = open(caminho, encoding='utf-8').read()
    if depois in texto: continue
    if texto.count(antes) != 1: sys.exit(f'ajuste não se aplica mais: {arquivo}: {antes.strip()[:60]}')
    open(caminho, 'w', encoding='utf-8').write(texto.replace(antes, depois))
print(len(AJUSTES), 'ajuste(s) aplicado(s)')
