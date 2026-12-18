#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qtmetamacros.h>
#include <qvariant.h>

// Porte Windows: a shell pergunta `janela.HyprlandToplevel.address` para casar uma janela com os
// dados do Hyprland. Aqui o endereço é o identificador da janela no Windows, lido da propriedade
// `address` do objeto Toplevel (sem o "0x", como no original).
class HyprlandToplevel: public QObject {
	Q_OBJECT;
	Q_PROPERTY(QString address READ address CONSTANT);
	QML_ELEMENT;
	QML_UNCREATABLE("HyprlandToplevel só existe como propriedade anexada de Toplevel.");
	QML_ATTACHED(HyprlandToplevel);

public:
	explicit HyprlandToplevel(QObject* attachee): QObject(attachee) {}

	[[nodiscard]] QString address() const {
		auto value = this->parent()->property("address").toString();
		return value.startsWith("0x") ? value.mid(2) : value;
	}

	static HyprlandToplevel* qmlAttachedProperties(QObject* object) {
		return new HyprlandToplevel(object);
	}
};
