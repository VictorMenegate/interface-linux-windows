#include "desktop.hpp"
#include <initializer_list>
#include <cmath>

#include <qcoreapplication.h>
#include <qdatetime.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qlist.h>
#include <qobject.h>
#include <qstring.h>
#include <qtimer.h>
#include <qurl.h>
#include <qvariant.h>

#include "../core/generation.hpp"
#include "../core/winplatform.hpp"
#include "apps.hpp"
#include "corners.hpp"
#include <qguiapplication.h>
#include <qscreen.h>
#include <qquickwindow.h>
#include "../window/proxywindow.hpp"
#include "../window/windowinterface.hpp"
#include "../io/ipc.hpp"
#include "../io/ipchandler.hpp"

// clang-format off
#include <windows.h>
#include <dwmapi.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
// clang-format on

namespace {

struct WindowInfo {
	HWND hwnd;
	QString title;
	QString cls;
	QString exe;
	DWORD pid;
	RECT rect;
};

QString processName(DWORD pid, QString* path) {
	auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (process == nullptr) return {};

	wchar_t buffer[MAX_PATH]; // NOLINT
	DWORD size = MAX_PATH;
	QString name;
	if (QueryFullProcessImageNameW(process, 0, buffer, &size) != 0) { // NOLINT
		*path = QString::fromWCharArray(buffer, static_cast<qsizetype>(size)); // NOLINT
		name = QFileInfo(*path).completeBaseName();
	}

	CloseHandle(process);
	return name;
}

struct Collect {
	QList<WindowInfo>* list;
	const QSet<quintptr>* managed;
};

// As janelas "de aplicativo": visíveis, sem dona, fora da lista de ferramentas e não ocultas pelo
// compositor do Windows. É o critério da barra de tarefas. Uma exceção: janela oculta que o
// gerenciador de janelas (komorebi) diz ser dele está só em outra área de trabalho, e conta.
BOOL CALLBACK collectWindow(HWND hwnd, LPARAM param) {
	auto* collect = reinterpret_cast<Collect*>(param); // NOLINT
	auto* list = collect->list;

	if (IsWindowVisible(hwnd) == 0) return TRUE;
	if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
	if ((GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) return TRUE;

	int cloaked = 0;
	if (DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)) == S_OK && cloaked != 0
	    && !collect->managed->contains(reinterpret_cast<quintptr>(hwnd))) // NOLINT
		return TRUE;

	wchar_t title[512]; // NOLINT
	auto length = GetWindowTextW(hwnd, title, 512); // NOLINT
	if (length == 0) return TRUE;

	wchar_t cls[128]; // NOLINT
	GetClassNameW(hwnd, cls, 128); // NOLINT
	auto className = QString::fromWCharArray(cls); // NOLINT
	if (className == "Progman" || className == "Shell_TrayWnd" || className == "WorkerW")
		return TRUE;

	DWORD pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (pid == GetCurrentProcessId()) return TRUE;

	WindowInfo info;
	info.hwnd = hwnd;
	info.title = QString::fromWCharArray(title, length); // NOLINT
	info.cls = processName(pid, &info.exe);
	info.pid = pid;
	GetWindowRect(hwnd, &info.rect);
	list->push_back(info);
	return TRUE;
}

WinDesktop* cornersOwner = nullptr; // NOLINT  quem recebe o aviso de janela que se mexeu

QString addressOf(HWND hwnd) {
	return "0x" + QString::number(reinterpret_cast<quintptr>(hwnd), 16); // NOLINT
}

HWND hwndOf(const QString& address) {
	bool ok = false;
	auto value = address.mid(address.startsWith("0x") ? 2 : 0).toULongLong(&ok, 16);
	return ok ? reinterpret_cast<HWND>(value) : nullptr; // NOLINT
}

} // namespace

WinDesktop::WinDesktop(QObject* parent): QObject(parent) {
	// O Qt já iniciou o COM nesta thread (a da interface); aqui só pegamos a saída de som padrão.
	IMMDeviceEnumerator* enumerator = nullptr;
	auto hr = CoCreateInstance(
	    __uuidof(MMDeviceEnumerator),
	    nullptr,
	    CLSCTX_ALL,
	    __uuidof(IMMDeviceEnumerator),
	    reinterpret_cast<void**>(&enumerator) // NOLINT
	);

	if (SUCCEEDED(hr) && enumerator != nullptr) {
		IMMDevice* device = nullptr;
		if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))
		    && device != nullptr)
		{
			device->Activate(
			    __uuidof(IAudioEndpointVolume),
			    CLSCTX_ALL,
			    nullptr,
			    reinterpret_cast<void**>(&this->endpoint) // NOLINT
			);
			device->Release();
		}
		enumerator->Release();
	}

	QObject::connect(&this->timer, &QTimer::timeout, this, &WinDesktop::poll);
	QObject::connect(&this->clickTimer, &QTimer::timeout, this, &WinDesktop::pollClicks);
	this->clickTimer.start(50);
	this->timer.start(300);
	this->poll();
}

void WinDesktop::applyTaskbar(bool hide) {
	for (const auto* cls: {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
		HWND bar = nullptr;
		while ((bar = FindWindowExW(nullptr, bar, cls, nullptr)) != nullptr) {
			// A Shell_TrayWnd do leitor de bandeja (tray.cpp) é nossa e nunca aparece.
			DWORD pid = 0;
			GetWindowThreadProcessId(bar, &pid);
			if (pid == GetCurrentProcessId()) continue;

			if (hide == (IsWindowVisible(bar) != 0)) ShowWindow(bar, hide ? SW_HIDE : SW_SHOWNA);
		}
	}
}

void WinDesktop::setCornerRadius(int radius) {
	if (radius == this->mCornerRadius) return;
	this->mCornerRadius = radius;
	emit this->cornerRadiusChanged();

	// Entre uma conferida e outra as janelas se mexem (o komorebi as anima): o aviso de mudança
	// refaz a conta logo, juntando os avisos em rajada num só.
	if (radius > 0 && cornersOwner != this) {
		// Numa recarga da configuração nasce outro WinDesktop: o mais novo fica com o aviso.
		cornersOwner = this;
		this->cornersTimer.setSingleShot(true);
		this->cornersTimer.setInterval(8);
		QObject::connect(&this->cornersTimer, &QTimer::timeout, this, &WinDesktop::updateCorners, Qt::UniqueConnection);
		qs::win::corners::watchMoves([] {
			if (cornersOwner != nullptr && !cornersOwner->cornersTimer.isActive()) cornersOwner->cornersTimer.start();
		});
	}

	this->updateCorners();
}

void WinDesktop::updateCorners() {
	auto corners = qs::win::corners::compute(this->appWindows, this->mCornerRadius);
	if (corners == this->mWindowCorners) return;
	this->mWindowCorners = corners;
	this->shapeCornerLayers(); // antes de avisar o QML: a forma da janela já está certa quando ele desenha
	emit this->windowCornersChanged();
}

void WinDesktop::registerCornerLayer(QObject* window, const QString& screen) {
	if (window == nullptr) return;

	auto known = false;
	for (const auto& layer: this->cornerLayers) known = known || layer.first == window;
	if (!known) this->cornerLayers.push_back({window, screen});

	this->shapeCornerLayers();
}

void WinDesktop::shapeCornerLayers() {
	for (const auto& layer: this->cornerLayers) {
		auto* panel = qobject_cast<WindowInterface*>(layer.first.data());
		auto* backing = panel != nullptr && panel->proxyWindow() != nullptr ? panel->proxyWindow()->backingWindow() : nullptr;
		if (backing == nullptr || backing->handle() == nullptr) continue;

		auto corners = this->mWindowCorners.value(layer.second).toMap().value("cantos").toList();
		qs::win::corners::shape(reinterpret_cast<void*>(backing->winId()), corners, backing->devicePixelRatio()); // NOLINT
	}
}

void WinDesktop::setManagedWindows(const QStringList& addresses) {
	if (addresses == this->mManagedWindows) return;
	this->mManagedWindows = addresses;
	this->managed.clear();
	for (const auto& address: addresses) {
		if (auto* hwnd = hwndOf(address)) this->managed.insert(reinterpret_cast<quintptr>(hwnd)); // NOLINT
	}
	emit this->managedWindowsChanged();
	this->pollWindows();
}

void WinDesktop::setHideTaskbar(bool hide) {
	if (hide == this->mHideTaskbar) return;
	this->mHideTaskbar = hide;
	this->applyTaskbar(hide);
	emit this->hideTaskbarChanged();
}

QString WinDesktop::ipcCall(const QString& target, const QString& function, const QStringList& arguments) {
	using namespace qs::io::ipc;

	auto* generation = EngineGeneration::currentGeneration();
	if (generation == nullptr) return {};

	auto* handler = IpcHandlerRegistry::forGeneration(generation)->findHandler(target);
	if (handler == nullptr) {
		qWarning() << "ipcCall: no IpcHandler with target" << target;
		return {};
	}

	auto* func = handler->findFunction(function);
	if (func == nullptr || func->argumentTypes.length() != arguments.length()) {
		qWarning() << "ipcCall: no function" << function << "taking" << arguments.length()
		           << "argument(s) on target" << target;
		return {};
	}

	auto storage = IpcCallStorage(*func);
	for (auto i = 0; i < arguments.length(); i++) {
		if (!storage.setArgumentStr(i, arguments.value(i))) {
			qWarning() << "ipcCall: argument" << i << "of" << target << function << "has the wrong type";
			return {};
		}
	}

	func->invoke(handler, storage);
	return storage.getReturnStr();
}

WinDesktop::~WinDesktop() {
	if (cornersOwner == this) cornersOwner = nullptr;
	if (this->mHideTaskbar) this->applyTaskbar(false);
	if (this->endpoint != nullptr) this->endpoint->Release();
}

void WinDesktop::poll() {
	this->pollWindows();
	this->pollAudio();
	if (this->ticks % 20 == 0) this->pollBattery();
	if (this->ticks % 10 == 0) this->pollWallpaper();
	this->ticks++;
}

void WinDesktop::pollWindows() {
	auto windows = QList<WindowInfo>();
	Collect collect = {&windows, &this->managed};
	EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&collect)); // NOLINT

	auto foreground = GetForegroundWindow();

	DWORD foregroundPid = 0;
	if (foreground != nullptr) GetWindowThreadProcessId(foreground, &foregroundPid);
	// Sem janela da frente (acontece por um instante em toda troca de foco) não é "a frente é de
	// outro programa": fica valendo o que se sabia. Medido em 14/12: a visão geral fechava sozinha
	// por causa desse instante.
	auto own = foreground == nullptr ? this->mOwnForeground : foregroundPid == GetCurrentProcessId();
	if (own != this->mOwnForeground) {
		this->mOwnForeground = own;
		emit this->ownForegroundChanged();
	}

	// O Explorer reexibe a barra de tarefas por conta própria de vez em quando.
	if (this->mHideTaskbar && this->ticks % 4 == 0) this->applyTaskbar(true);
	auto key = QString();
	auto clients = QVariantList();
	auto active = QVariantMap();
	auto index = 0;

	for (const auto& w: windows) {
		// O ícone do programa de cada janela, uma vez por programa: é o que a barra e a visão geral
		// mostram (o nome do ícone é o nome do programa em minúsculas).
		if (!w.cls.isEmpty() && !w.exe.isEmpty() && !this->iconsSaved.contains(w.cls)) {
			this->iconsSaved.insert(w.cls);
			auto dir = QDir(qs::win::iconsDir());
			dir.mkpath(".");
			auto png = dir.filePath(w.cls.toLower() + ".png");
			if (!QFile::exists(png)) qs::win::saveShellIcon(QDir::toNativeSeparators(w.exe), png);
		}

		auto address = addressOf(w.hwnd);
		auto width = w.rect.right - w.rect.left;
		auto height = w.rect.bottom - w.rect.top;

		auto client = QVariantMap {
		    {"address", address},
		    {"title", w.title},
		    {"initialTitle", w.title},
		    {"class", w.cls},
		    {"initialClass", w.cls},
		    {"pid", static_cast<qulonglong>(w.pid)},
		    {"at", QVariantList {static_cast<int>(w.rect.left), static_cast<int>(w.rect.top)}},
		    {"size", QVariantList {static_cast<int>(width), static_cast<int>(height)}},
		    {"workspace", QVariantMap {{"id", 1}, {"name", "1"}}},
		    {"monitor", 0},
		    {"floating", true},
		    {"fullscreen", 0},
		    {"mapped", true},
		    {"hidden", IsIconic(w.hwnd) != 0},
		    {"focusHistoryID", index++},
		    {"activated", w.hwnd == foreground},
		};

		key += address % '|' % w.title % '|' % QString::number(w.rect.left) % ','
		     % QString::number(w.rect.top) % ',' % QString::number(width) % ','
		     % QString::number(height) % (w.hwnd == foreground ? "*" : "") % ';';

		if (w.hwnd == foreground) active = client;
		clients.push_back(client);
	}

	this->appWindows.clear();
	for (const auto& w: windows) this->appWindows.push_back(w.hwnd);
	this->updateCorners();

	if (key != this->clientsKey) {
		this->clientsKey = key;
		this->mClients = clients;
		emit this->clientsChanged();
	}

	if (active != this->mActive) {
		this->mActive = active;
		emit this->activeWindowChanged();
	}
}

void WinDesktop::pollAudio() {
	if (this->endpoint == nullptr) return;

	float level = 0;
	BOOL mute = FALSE;
	if (FAILED(this->endpoint->GetMasterVolumeLevelScalar(&level))) return;
	this->endpoint->GetMute(&mute);

	if (std::abs(level - this->mVolume) > 0.001 || (mute != FALSE) != this->mMuted) {
		this->mVolume = level;
		this->mMuted = mute != FALSE;
		emit this->audioChanged();
	}
}

void WinDesktop::pollBattery() {
	SYSTEM_POWER_STATUS status = {};
	if (GetSystemPowerStatus(&status) == 0) return;

	auto has = (status.BatteryFlag & 128) == 0 && status.BatteryFlag != 255;
	auto percent = status.BatteryLifePercent == 255 ? 1.0 : status.BatteryLifePercent / 100.0;
	auto charging = status.ACLineStatus == 1;

	if (has != this->mHasBattery || percent != this->mBatteryPercent || charging != this->mCharging) {
		this->mHasBattery = has;
		this->mBatteryPercent = percent;
		this->mCharging = charging;
		emit this->batteryChanged();
	}
}

void WinDesktop::pollWallpaper() {
	wchar_t path[MAX_PATH]; // NOLINT
	if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) == 0) return; // NOLINT

	auto info = QFileInfo(QString::fromWCharArray(path)); // NOLINT
	if (!info.exists()) return;

	auto url = QUrl::fromLocalFile(info.absoluteFilePath());

	if (url != this->mWallpaper) {
		this->mWallpaper = url;
		emit this->wallpaperChanged();
	}
}

void WinDesktop::setVolume(qreal volume) {
	if (this->endpoint == nullptr) return;
	auto clamped = static_cast<float>(qBound(0.0, volume, 1.0));
	if (std::abs(clamped - this->mVolume) < 0.001) return;
	this->endpoint->SetMasterVolumeLevelScalar(clamped, nullptr);
	this->pollAudio();
}

void WinDesktop::setMuted(bool muted) {
	if (this->endpoint == nullptr || muted == this->mMuted) return;
	this->endpoint->SetMute(muted ? TRUE : FALSE, nullptr);
	this->pollAudio();
}

namespace {

// O Windows só deixa trocar a janela da frente quem está ligado à fila de entrada da atual.
void bringToFront(HWND hwnd) {
	auto* foreground = GetForegroundWindow();
	if (foreground == hwnd) return;

	auto self = GetCurrentThreadId();
	DWORD other = foreground == nullptr ? 0 : GetWindowThreadProcessId(foreground, nullptr);
	auto attach = other != 0 && other != self;

	if (attach) AttachThreadInput(self, other, TRUE);
	SetForegroundWindow(hwnd);
	if (attach) AttachThreadInput(self, other, FALSE);
}

BOOL CALLBACK findOwnPanel(HWND hwnd, LPARAM param) {
	DWORD pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (pid != GetCurrentProcessId() || IsWindowVisible(hwnd) == 0) return TRUE;

	// Painel que aceita teclado: sem "não ativar" (é o que o Qt põe nos que não aceitam foco).
	auto style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
	if ((style & (WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) != 0) return TRUE;

	*reinterpret_cast<HWND*>(param) = hwnd; // NOLINT
	return FALSE;
}

} // namespace

void WinDesktop::focusWindow(const QString& address) {
	auto hwnd = hwndOf(address);
	if (hwnd == nullptr || IsWindow(hwnd) == 0) return;
	if (IsIconic(hwnd) != 0) ShowWindow(hwnd, SW_RESTORE);
	bringToFront(hwnd);
}

void WinDesktop::focusShell() {
	HWND panel = nullptr;
	EnumWindows(findOwnPanel, reinterpret_cast<LPARAM>(&panel)); // NOLINT
	if (panel != nullptr) bringToFront(panel);
	this->shellHasFront();
}

// Chamado 20 vezes por segundo: conta os cliques do rato e anota onde cada um caiu. Serve para
// separar "o usuário clicou fora do painel" de "outro programa tomou a frente sozinho", e para
// fechar um painel quando o clique cai no fundo (o papel de parede é uma janela da própria shell,
// e clicar nela não muda a janela da frente).
void WinDesktop::pollClicks() {
	auto down = false;
	for (auto button: {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) {
		// 0x8000: apertado agora; 0x0001: foi apertado desde a última pergunta (pega o clique curto).
		if ((GetAsyncKeyState(button) & 0x8001) != 0) down = true;
	}

	if (down && !this->mouseWasDown) {
		POINT cursor = {};
		GetCursorPos(&cursor);
		auto* hwnd = WindowFromPoint(cursor);
		if (hwnd != nullptr) hwnd = GetAncestor(hwnd, GA_ROOT);

		auto desktop = false;
		if (hwnd != nullptr) {
			wchar_t cls[64] = {};
			GetClassNameW(hwnd, cls, 64);
			DWORD pid = 0;
			GetWindowThreadProcessId(hwnd, &pid);
			RECT rect = {};
			MONITORINFO monitor = {};
			monitor.cbSize = sizeof(MONITORINFO);
			GetWindowRect(hwnd, &rect);
			GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
			const auto& area = monitor.rcMonitor;

			// A área de trabalho do Windows, ou o painel de fundo da shell: nosso, fora do topo e
			// do tamanho do monitor.
			auto covers = rect.left <= area.left && rect.top <= area.top && rect.right >= area.right && rect.bottom >= area.bottom;
			desktop = wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0
			       || (pid == GetCurrentProcessId() && (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0 && covers);
		}

		this->mClickSerial++;
		this->mLastClickOnDesktop = desktop;
	}

	this->mouseWasDown = down;
}

QString WinDesktop::frontInfo() {
	auto* foreground = GetForegroundWindow();
	if (foreground == nullptr) return "nenhuma";

	wchar_t cls[128] = {};
	wchar_t title[128] = {};
	GetClassNameW(foreground, cls, 128);
	GetWindowTextW(foreground, title, 128);
	DWORD pid = 0;
	GetWindowThreadProcessId(foreground, &pid);
	QString path;
	return QString("%1 [%2] de %3").arg(QString::fromWCharArray(cls), QString::fromWCharArray(title), processName(pid, &path));
}

// A conferida de rotina é a cada 0,3 s; quem acabou de mexer no foco precisa da resposta de agora.
bool WinDesktop::shellHasFront() {
	auto* foreground = GetForegroundWindow();
	DWORD pid = 0;
	if (foreground != nullptr) GetWindowThreadProcessId(foreground, &pid);

	auto own = foreground == nullptr ? this->mOwnForeground : pid == GetCurrentProcessId();
	if (own != this->mOwnForeground) {
		this->mOwnForeground = own;
		emit this->ownForegroundChanged();
	}
	return own;
}

// Põe o canto de cima à esquerda da janela em (x, y), em pixels lógicos do monitor em que ela
// está. É o "arrastar uma janela solta dentro da área" da visão geral.
void WinDesktop::moveWindow(const QString& address, qreal x, qreal y) {
	auto hwnd = hwndOf(address);
	if (hwnd == nullptr || IsWindow(hwnd) == 0 || IsZoomed(hwnd) != 0 || IsIconic(hwnd) != 0) return;

	auto* monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
	MONITORINFO info = {};
	info.cbSize = sizeof(MONITORINFO);
	if (GetMonitorInfoW(monitor, &info) == 0) return;

	qreal ratio = 1;
	for (auto* screen: QGuiApplication::screens()) {
		auto* native = screen->nativeInterface<QNativeInterface::QWindowsScreen>();
		if (native != nullptr && native->handle() == monitor) ratio = screen->devicePixelRatio();
	}

	SetWindowPos(
	    hwnd,
	    nullptr,
	    info.rcMonitor.left + qRound(x * ratio),
	    info.rcMonitor.top + qRound(y * ratio),
	    0,
	    0,
	    SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
	);
	this->pollWindows();
}

// A shell principal é a primeira instância do programa. A janela de Configurações do tema é uma
// SEGUNDA instância do quickshell, que carrega os mesmos módulos: sem esta distinção ela registrava
// os atalhos de novo, criava outra bandeja e, pior, outra camada de tela inteira que engolia todos
// os cliques (visto em 14/12: com as Configurações abertas nada mais respondia ao rato).
// É a dona de um mutex: se a principal cair e for religada com as Configurações abertas, a nova
// consegue a posse (a antiga morreu) e volta a ser a principal.
bool WinDesktop::primary() {
	static const bool primary = [] {
		auto* mutex = CreateMutexW(nullptr, TRUE, L"Local\\quickshell-ii-principal");
		if (mutex == nullptr) return true;
		if (GetLastError() != ERROR_ALREADY_EXISTS) return true;
		auto wait = WaitForSingleObject(mutex, 0);
		return wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
	}();
	return primary;
}

// A parte do monitor que as barras não ocupam, em pixels lógicos relativos ao monitor.
QRectF WinDesktop::workArea(const QString& screenName) {
	for (auto* screen: QGuiApplication::screens()) {
		if (screen->name() != screenName) continue;
		auto* native = screen->nativeInterface<QNativeInterface::QWindowsScreen>();
		MONITORINFO info = {};
		info.cbSize = sizeof(MONITORINFO);
		if (native == nullptr || GetMonitorInfoW(native->handle(), &info) == 0) break;

		auto ratio = screen->devicePixelRatio();
		const auto& work = info.rcWork;
		const auto& all = info.rcMonitor;
		return {(work.left - all.left) / ratio, (work.top - all.top) / ratio, (work.right - work.left) / ratio, (work.bottom - work.top) / ratio};
	}
	return {};
}

void WinDesktop::closeWindow(const QString& address) {
	auto hwnd = hwndOf(address);
	if (hwnd != nullptr && IsWindow(hwnd) != 0) PostMessageW(hwnd, WM_CLOSE, 0, 0);
}
