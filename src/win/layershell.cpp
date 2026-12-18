#include "layershell.hpp"

#include <qhash.h>
#include <qobject.h>
#include <qstring.h>

#include "panel_window.hpp"

WlrLayershell::WlrLayershell(QObject* attachee)
    : QObject(attachee)
    , panel(qobject_cast<WinPanelInterface*>(attachee)) {}

void WlrLayershell::setLayer(WlrLayer::Enum layer) {
	if (layer == this->mLayer) return;
	this->mLayer = layer;
	// Top e Overlay ficam por cima das janelas; Bottom e Background, por baixo.
	if (this->panel != nullptr) this->panel->setAboveWindows(layer >= WlrLayer::Top);
	emit this->layerChanged();
}

void WlrLayershell::setNamespace(const QString& ns) {
	if (ns == this->mNamespace) return;
	this->mNamespace = ns;

	// Os mesmos painéis e limiares de alfa das regras de camada do tema no Hyprland
	// (hyprland/rules.lua do end-4 e custom/rules.lua do Victor): blur com xray e ignore_alpha.
	if (this->panel != nullptr) {
		static const QHash<QString, qreal> glass = {
		    {"quickshell:bar", 0.1},
		    {"quickshell:verticalBar", 0.1},
		    {"quickshell:dock", 0.1},
		    {"quickshell:sidebarRight", 0.3},
		    {"quickshell:sidebarLeft", 0.3},
		    {"quickshell:overview", 0.3},
		    {"quickshell:notificationPopup", 0.3},
		    {"quickshell:onScreenDisplay", 0.3},
		    {"quickshell:cheatsheet", 0.3},
		    {"quickshell:wallpaperSelector", 0.3},
		    {"quickshell:popup", 0.3},
		    {"quickshell:mediaControls", 0.3},
		    {"quickshell:session", 0.3},
		};
		this->panel->setBackdrop(glass.value(ns, -1));
	}

	emit this->namespaceChanged();
}

void WlrLayershell::setKeyboardFocus(WlrKeyboardFocus::Enum focus) {
	if (focus == this->mKeyboardFocus) return;
	this->mKeyboardFocus = focus;
	if (this->panel != nullptr) this->panel->setFocusable(focus != WlrKeyboardFocus::None);
	emit this->keyboardFocusChanged();
}

WlrLayershell* WlrLayershell::qmlAttachedProperties(QObject* object) {
	return new WlrLayershell(object);
}
