#pragma once

#include <qobject.h>
#include <qrect.h>
#include <qstringlist.h>
#include <qpair.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qset.h>
#include <qtimer.h>
#include <qtmetamacros.h>
#include <qurl.h>
#include <qvariant.h>

struct IAudioEndpointVolume;

///! Estado do Windows para os módulos que imitam os do Linux (porte Windows).
/// Janelas abertas, janela ativa, volume e bateria, lidos direto das APIs do Windows.
/// As listas saem no formato do `hyprctl -j`, que é o que a shell já sabe ler.
class WinDesktop: public QObject {
	Q_OBJECT;
	// clang-format off
	Q_PROPERTY(QVariantList clients READ clients NOTIFY clientsChanged);
	Q_PROPERTY(QVariantMap activeWindow READ activeWindow NOTIFY activeWindowChanged);
	Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY audioChanged);
	Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY audioChanged);
	Q_PROPERTY(bool audioReady READ audioReady NOTIFY audioChanged);
	Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY batteryChanged);
	Q_PROPERTY(qreal batteryPercent READ batteryPercent NOTIFY batteryChanged);
	Q_PROPERTY(bool charging READ charging NOTIFY batteryChanged);
	/// O papel de parede atual do Windows (endereço de arquivo), para o vidro dos painéis.
	Q_PROPERTY(QUrl wallpaper READ wallpaper NOTIFY wallpaperChanged);
	/// A janela da frente no Windows é desta shell (um painel com teclado)?
	Q_PROPERTY(bool ownForeground READ ownForeground NOTIFY ownForegroundChanged);
	/// Esconde a barra de tarefas do Windows enquanto a shell roda. Ela volta quando a shell sai.
	Q_PROPERTY(bool hideTaskbar READ hideTaskbar WRITE setHideTaskbar NOTIFY hideTaskbarChanged);
	/// Se esta é a shell principal, e não uma segunda instância (a janela de Configurações do tema).
	Q_PROPERTY(bool primary READ primary CONSTANT);
	/// Endereços das janelas que o gerenciador de janelas (komorebi) administra. As dele que estão
	/// ocultas (em outra área de trabalho) entram na lista de janelas mesmo assim.
	Q_PROPERTY(QStringList managedWindows READ managedWindows WRITE setManagedWindows NOTIFY managedWindowsChanged);
	/// Raio, em pixels, dos cantos arredondados das janelas dos programas. 0 = cantos do Windows.
	Q_PROPERTY(int cornerRadius READ cornerRadius WRITE setCornerRadius NOTIFY cornerRadiusChanged);
	/// Onde desenhar os cantos, por tela. Ver `corners.hpp`.
	Q_PROPERTY(QVariantMap windowCorners READ windowCorners NOTIFY windowCornersChanged);
	// clang-format on
	QML_ELEMENT;
	QML_SINGLETON;

public:
	explicit WinDesktop(QObject* parent = nullptr);
	~WinDesktop() override;
	Q_DISABLE_COPY_MOVE(WinDesktop);

	[[nodiscard]] QVariantList clients() const { return this->mClients; }
	[[nodiscard]] QVariantMap activeWindow() const { return this->mActive; }
	[[nodiscard]] qreal volume() const { return this->mVolume; }
	[[nodiscard]] bool muted() const { return this->mMuted; }
	[[nodiscard]] bool audioReady() const { return this->endpoint != nullptr; }
	[[nodiscard]] bool hasBattery() const { return this->mHasBattery; }
	[[nodiscard]] qreal batteryPercent() const { return this->mBatteryPercent; }
	[[nodiscard]] bool charging() const { return this->mCharging; }
	[[nodiscard]] QUrl wallpaper() const { return this->mWallpaper; }
	[[nodiscard]] bool ownForeground() const { return this->mOwnForeground; }
	[[nodiscard]] bool hideTaskbar() const { return this->mHideTaskbar; }
	void setHideTaskbar(bool hide);

	void setVolume(qreal volume);
	void setMuted(bool muted);

	/// Traz para a frente a janela de endereço "0x..." (o identificador da janela no Windows).
	[[nodiscard]] static bool primary();
	[[nodiscard]] QStringList managedWindows() const { return this->mManagedWindows; }
	void setManagedWindows(const QStringList& addresses);
	[[nodiscard]] int cornerRadius() const { return this->mCornerRadius; }
	void setCornerRadius(int radius);
	[[nodiscard]] QVariantMap windowCorners() const { return this->mWindowCorners; }
	/// Registra a camada dos cantos de uma tela: daí em diante ela só existe nos remendos.
	Q_INVOKABLE void registerCornerLayer(QObject* window, const QString& screen);

	Q_INVOKABLE void focusWindow(const QString& address);
	/// Devolve a frente ao painel da shell que aceita teclado e está à vista (busca, visão geral).
	Q_INVOKABLE void focusShell();
	/// Se a janela da frente é da shell, conferido agora (e `ownForeground` fica em dia).
	Q_INVOKABLE bool shellHasFront();
	/// Classe, título e programa da janela da frente, para diagnóstico ("por que o painel fechou?").
	Q_INVOKABLE QString frontInfo();
	/// Sobe a cada clique do rato, em qualquer lugar da tela (conferido 20 vezes por segundo).
	Q_INVOKABLE [[nodiscard]] int clickSerial() const { return this->mClickSerial; }
	/// Se o último clique caiu no fundo: a área de trabalho do Windows ou o painel de fundo da shell.
	Q_INVOKABLE [[nodiscard]] bool lastClickOnDesktop() const { return this->mLastClickOnDesktop; }
	Q_INVOKABLE void closeWindow(const QString& address);
	Q_INVOKABLE void moveWindow(const QString& address, qreal x, qreal y);
	Q_INVOKABLE QRectF workArea(const QString& screenName);
	/// Chama uma função de um IpcHandler desta mesma shell, como `qs ipc call alvo funcao args`,
	/// sem abrir outro processo. Devolve o retorno da função, ou vazio se não achou.
	Q_INVOKABLE QString ipcCall(const QString& target, const QString& function, const QStringList& arguments = {});

signals:
	void clientsChanged();
	void activeWindowChanged();
	void audioChanged();
	void batteryChanged();
	void wallpaperChanged();
	void ownForegroundChanged();
	void hideTaskbarChanged();
	void cornerRadiusChanged();
	void managedWindowsChanged();
	void windowCornersChanged();

private slots:
	void poll();

private:
	void pollWindows();
	int mCornerRadius = 0;
	QTimer clickTimer;
	void pollClicks();
	int mClickSerial = 0;
	bool mLastClickOnDesktop = false;
	bool mouseWasDown = false;
	QStringList mManagedWindows;
	QSet<quintptr> managed;
	QVariantMap mWindowCorners;
	QList<void*> appWindows;
	QTimer cornersTimer;
	void updateCorners();
	void shapeCornerLayers();
	QList<QPair<QPointer<QObject>, QString>> cornerLayers;
	void pollAudio();
	void pollBattery();
	void pollWallpaper();

	QTimer timer;
	quint32 ticks = 0;
	QVariantList mClients;
	QVariantMap mActive;
	QString clientsKey;
	QSet<QString> iconsSaved;
	qreal mVolume = 0;
	bool mMuted = false;
	bool mHasBattery = false;
	qreal mBatteryPercent = 1;
	bool mCharging = false;
	QUrl mWallpaper;
	bool mOwnForeground = false;
	bool mHideTaskbar = false;
	void applyTaskbar(bool hide);
	IAudioEndpointVolume* endpoint = nullptr;
};
