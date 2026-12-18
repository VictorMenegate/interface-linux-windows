#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qtmetamacros.h>
#include <qvariant.h>

namespace qs::win {

/// Enquanto um destes existe, quem procura a barra de tarefas acha a do Explorer, e não a janela
/// do leitor de bandeja. É para os pedidos de zona reservada (SHAppBarMessage) da própria shell:
/// repassados pela nossa janela eles chegam ao Explorer sem efeito (medido em 07/12/2026: a reserva
/// feita antes de a janela existir ficava, a mudança feita depois era ignorada), porque a memória
/// compartilhada do pedido é criada para o processo dono da janela encontrada.
class RealTaskbar {
public:
	RealTaskbar();
	~RealTaskbar();
	RealTaskbar(const RealTaskbar&) = delete;
	RealTaskbar& operator=(const RealTaskbar&) = delete;
};

} // namespace qs::win

///! Os ícones da bandeja do sistema do Windows (porte Windows).
/// O Windows não tem API para ler a bandeja dos outros programas. O jeito que existe, usado pelas
/// barras de tarefas alternativas, é ser a janela "Shell_TrayWnd" que os programas procuram para
/// entregar o ícone: este leitor cria uma, anota o que chega e repassa tudo ao Explorer, que
/// continua com a bandeja dele em dia. Só aparecem os ícones postos por programas; os do próprio
/// Windows (som, rede, bateria) não passam por esse caminho.
///
/// Limite conhecido: programa que já estava aberto e não se registra de novo quando a shell abre
/// (não responde ao aviso "TaskbarCreated"; a Segurança do Windows é um) aparece só pelas
/// atualizações que manda, sem informar para onde vão os cliques. O ícone e a dica aparecem, o
/// clique não faz nada até o programa reiniciar.
class WinTray: public QObject {
	Q_OBJECT;
	// clang-format off
	/// Chaves dos ícones visíveis, na ordem em que chegaram. Só muda quando um entra ou sai.
	Q_PROPERTY(QStringList keys READ keys NOTIFY keysChanged);
	/// Sobe a cada mudança de ícone ou de texto, para religar quem lê `info()`.
	Q_PROPERTY(int revision READ revision NOTIFY revisionChanged);
	// clang-format on
	QML_ELEMENT;
	QML_SINGLETON;

public:
	explicit WinTray(QObject* parent = nullptr);
	~WinTray() override;
	Q_DISABLE_COPY_MOVE(WinTray);

	[[nodiscard]] QStringList keys() const;
	[[nodiscard]] int revision() const;

	/// `{ id, tip, icon, clickable }` de um ícone: nome do programa, texto de dica, endereço da
	/// imagem e se o programa informou para onde mandar os cliques.
	Q_INVOKABLE [[nodiscard]] QVariantMap info(const QString& key) const;
	/// Clique no ícone: 0 = esquerdo, 1 = direito (o programa abre o menu dele), 2 = do meio.
	Q_INVOKABLE void click(const QString& key, int button);

signals:
	void keysChanged();
	void revisionChanged();
};
