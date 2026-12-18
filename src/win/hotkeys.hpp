#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qtmetamacros.h>
#include <qvariant.h>

///! Atalhos globais de teclado no Windows (porte Windows).
/// No Linux quem ouve o teclado é o Hyprland, que avisa a shell. Aqui a shell ouve direto, com um
/// gancho de teclado de baixo nível (o mesmo mecanismo do PowerToys e do AutoHotkey), numa thread
/// só dele: se a interface travar, o teclado do Windows não trava junto.
///
/// A tecla Windows é segurada pelo gancho. Um atalho Super+tecla registrado vai para a shell; um
/// não registrado é devolvido ao Windows como se nada tivesse acontecido (Win+E, Win+R etc.).
class WinHotkeys: public QObject {
	Q_OBJECT;
	QML_ELEMENT;
	QML_SINGLETON;

public:
	enum Modifier : quint8 { Super = 1, Shift = 2, Ctrl = 4, Alt = 8 };
	Q_ENUM(Modifier);

	explicit WinHotkeys(QObject* parent = nullptr);
	~WinHotkeys() override;
	Q_DISABLE_COPY_MOVE(WinHotkeys);

	/// Troca a lista de atalhos. Cada item: `{ id, mods, vk, repeat }`. `mods` é a soma dos
	/// modificadores; `vk` é o código da tecla (ver @@keyCode()), ou 0 para "Super sozinho"
	/// (apertar e soltar a tecla Windows sem mais nada).
	Q_INVOKABLE void setBindings(const QVariantList& bindings);
	/// Código de tecla do Windows para um nome de tecla do Hyprland ("Tab", "Period", "code:10"...).
	/// 0 quando a tecla não tem equivalente.
	Q_INVOKABLE [[nodiscard]] static int keyCode(const QString& name);

signals:
	/// Um atalho registrado foi apertado (pressed = true) ou solto.
	void triggered(int id, bool pressed);
	/// A tecla Windows desceu ou subiu (para o que a shell mostra enquanto ela está segurada).
	void superChanged(bool down);
};
