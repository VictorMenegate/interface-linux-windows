#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qtmetamacros.h>

///! O que está tocando no Windows (porte Windows).
/// Lido dos "controles de mídia do sistema" do Windows, o mesmo lugar de onde saem o aviso de
/// volume e a tela de bloqueio dele: vale para navegador, Spotify, players etc. É o papel do MPRIS.
/// A leitura roda numa thread própria, uma vez por segundo.
class WinMedia: public QObject {
	Q_OBJECT;
	// clang-format off
	Q_PROPERTY(bool available READ available NOTIFY changed);
	Q_PROPERTY(bool playing READ playing NOTIFY changed);
	Q_PROPERTY(QString title READ title NOTIFY changed);
	Q_PROPERTY(QString artist READ artist NOTIFY changed);
	Q_PROPERTY(QString album READ album NOTIFY changed);
	Q_PROPERTY(QString app READ app NOTIFY changed);
	/// Endereço (file:///...) da capa da faixa, ou vazio. Muda de nome a cada capa nova.
	Q_PROPERTY(QString art READ art NOTIFY changed);
	/// Posição e duração da faixa, em segundos; duração 0 = o programa não informa.
	Q_PROPERTY(qreal position READ position NOTIFY positionChanged);
	Q_PROPERTY(qreal length READ length NOTIFY positionChanged);
	// clang-format on
	QML_ELEMENT;
	QML_SINGLETON;

public:
	explicit WinMedia(QObject* parent = nullptr);
	~WinMedia() override;
	Q_DISABLE_COPY_MOVE(WinMedia);

	[[nodiscard]] bool available() const { return this->mAvailable; }
	[[nodiscard]] bool playing() const { return this->mPlaying; }
	[[nodiscard]] QString title() const { return this->mTitle; }
	[[nodiscard]] QString artist() const { return this->mArtist; }
	[[nodiscard]] QString album() const { return this->mAlbum; }
	[[nodiscard]] QString app() const { return this->mApp; }
	[[nodiscard]] QString art() const { return this->mArt; }
	[[nodiscard]] qreal position() const { return this->mPosition; }
	[[nodiscard]] qreal length() const { return this->mLength; }

	Q_INVOKABLE void togglePlaying();
	Q_INVOKABLE void next();
	Q_INVOKABLE void previous();
	/// Vai para o ponto dado da faixa, em segundos (nem todo programa aceita).
	Q_INVOKABLE void seek(qreal seconds);

	void update(bool available, bool playing, const QString& title, const QString& artist, const QString& album, const QString& app, const QString& art, qreal position, qreal length);

signals:
	void changed();
	void positionChanged();

private:
	bool mAvailable = false;
	bool mPlaying = false;
	QString mTitle;
	QString mArtist;
	QString mAlbum;
	QString mApp;
	QString mArt;
	qreal mPosition = 0;
	qreal mLength = 0;
};
