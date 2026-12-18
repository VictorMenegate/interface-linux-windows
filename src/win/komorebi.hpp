#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qtmetamacros.h>
#include <qvariant.h>

///! Conversa direta com o komorebi (porte Windows).
/// O komorebi atende num soquete (`%LOCALAPPDATA%\komorebi\komorebi.sock`): é o que o programa
/// `komorebic` usa por baixo. Falar com ele daqui poupa abrir um programa a cada comando (de 70 a
/// 200 ms cada, medido em 14/12) e a cada consulta de estado. E em vez de perguntar o estado de
/// tempos em tempos, a shell se inscreve: o komorebi manda o estado novo a cada mudança.
/// Protocolo conferido no código do komorebi 0.1.41 (komorebi-client/src/lib.rs).
class WinKomorebi: public QObject {
	Q_OBJECT;
	// clang-format off
	/// Se o komorebi está rodando e respondendo.
	Q_PROPERTY(bool available READ available NOTIFY availableChanged);
	/// O estado do komorebi em JSON (o mesmo do `komorebic state`), em dia a cada mudança.
	Q_PROPERTY(QString state READ state NOTIFY stateChanged);
	// clang-format on
	QML_ELEMENT;
	QML_SINGLETON;

public:
	explicit WinKomorebi(QObject* parent = nullptr);
	~WinKomorebi() override;
	Q_DISABLE_COPY_MOVE(WinKomorebi);

	[[nodiscard]] bool available() const;
	[[nodiscard]] QString state() const;

	/// Manda um comando: `send("FocusWorkspaceNumber", 2)`, `send("ToggleFloat")`. O nome e o
	/// conteúdo são os do `SocketMessage` do komorebi. Não espera resposta; o efeito chega como
	/// estado novo.
	Q_INVOKABLE void send(const QString& type, const QVariant& content = QVariant());
	/// Pede o estado agora (para quando um aviso esperado não veio).
	Q_INVOKABLE void refresh();

signals:
	void availableChanged();
	void stateChanged();
};
