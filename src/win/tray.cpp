#include "tray.hpp"

#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qimage.h>
#include <qlist.h>
#include <qobject.h>
#include <qpointer.h>
#include <qstring.h>
#include <qtimer.h>
#include <qurl.h>
#include <qvariant.h>

#include "../core/winplatform.hpp"

// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on

namespace {

// O que o Shell_NotifyIcon manda por WM_COPYDATA (dwData = 1). Formato fixo, igual em programas de
// 32 e de 64 bits: as alças de janela e de ícone vão em 32 bits.
struct TrayIconData {
	quint32 cbSize;
	quint32 hWnd;
	quint32 uID;
	quint32 uFlags;
	quint32 uCallbackMessage;
	quint32 hIcon;
	wchar_t szTip[128];
	quint32 dwState;
	quint32 dwStateMask;
	wchar_t szInfo[256];
	quint32 uVersion;
	wchar_t szInfoTitle[64];
	quint32 dwInfoFlags;
	GUID guidItem;
	quint32 hBalloonIcon;
};

struct TrayMessage {
	quint32 signature;
	quint32 message;
	TrayIconData icon;
};

struct Entry {
	QString key;
	HWND hwnd = nullptr;
	quint32 uid = 0;
	GUID guid {};
	bool hasGuid = false;
	quint32 callback = 0;
	quint32 version = 0;
	QString tip;
	QString id;
	QString iconFile;
	QImage image;
	bool hidden = false;
	DWORD lastClick = 0;
};

HWND trayWindow = nullptr; // NOLINT
HWND explorerTray = nullptr; // NOLINT
QList<Entry> entries; // NOLINT
QList<QPointer<WinTray>> listeners; // NOLINT
int revision = 0; // NOLINT
int serial = 0; // NOLINT
QTimer* sweeper = nullptr; // NOLINT

QString iconDir() { return QDir(qs::win::iconsDir()).filePath("bandeja"); }

// A bandeja de verdade: a janela Shell_TrayWnd que não é a nossa.
HWND findExplorerTray() {
	if (explorerTray != nullptr && IsWindow(explorerTray)) return explorerTray;

	explorerTray = nullptr;
	HWND window = nullptr;
	while ((window = FindWindowExW(nullptr, window, L"Shell_TrayWnd", nullptr)) != nullptr) {
		DWORD pid = 0;
		GetWindowThreadProcessId(window, &pid);
		if (pid != GetCurrentProcessId()) {
			explorerTray = window;
			break;
		}
	}

	return explorerTray;
}

void notify(bool keysChanged) {
	revision++;
	for (const auto& listener: listeners) {
		if (!listener) continue;
		if (keysChanged) emit listener->keysChanged();
		emit listener->revisionChanged();
	}
}

QString processName(HWND window) {
	DWORD pid = 0;
	GetWindowThreadProcessId(window, &pid);
	auto name = QString("pid%1").arg(pid);

	if (auto* process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
		wchar_t path[MAX_PATH];
		DWORD size = MAX_PATH;
		if (QueryFullProcessImageNameW(process, 0, path, &size)) {
			name = QFileInfo(QString::fromWCharArray(path, static_cast<qsizetype>(size))).completeBaseName().toLower();
		}
		CloseHandle(process);
	}

	return name;
}

Entry* findEntry(const TrayIconData& data) {
	const auto byGuid = (data.uFlags & NIF_GUID) != 0;
	auto* window = reinterpret_cast<HWND>(static_cast<quintptr>(data.hWnd)); // NOLINT

	for (auto& entry: entries) {
		if (byGuid && entry.hasGuid && IsEqualGUID(entry.guid, data.guidItem)) return &entry;
		if (!byGuid && entry.hwnd == window && entry.uid == data.uID) return &entry;
	}

	return nullptr;
}

void removeEntry(Entry* entry) {
	if (!entry->iconFile.isEmpty()) QFile::remove(entry->iconFile);
	const auto key = entry->key;
	entries.removeIf([&](const Entry& e) { return e.key == key; });
}

// Aplica o que o programa mandou. Devolve se a lista de ícones visíveis mudou.
bool apply(Entry& entry, const TrayIconData& data) {
	auto wasVisible = !entry.hidden && !entry.iconFile.isEmpty();

	if ((data.uFlags & NIF_MESSAGE) != 0) entry.callback = data.uCallbackMessage;
	if ((data.uFlags & NIF_TIP) != 0) {
		entry.tip = QString::fromWCharArray(data.szTip, static_cast<qsizetype>(wcsnlen(data.szTip, 128)));
	}
	if ((data.uFlags & NIF_STATE) != 0 && (data.dwStateMask & NIS_HIDDEN) != 0) {
		entry.hidden = (data.dwState & NIS_HIDDEN) != 0;
	}

	if ((data.uFlags & NIF_ICON) != 0 && data.hIcon != 0) {
		auto image = QImage::fromHICON(reinterpret_cast<HICON>(static_cast<quintptr>(data.hIcon))); // NOLINT
		// Muito programa reenvia o mesmo ícone a cada segundo: só regrava quando o desenho muda.
		if (!image.isNull() && image != entry.image) {
			QDir().mkpath(iconDir());
			auto file = QDir(iconDir()).filePath(QString("%1-%2.png").arg(entry.key).arg(++serial));
			if (image.save(file, "PNG")) {
				if (!entry.iconFile.isEmpty()) QFile::remove(entry.iconFile);
				entry.iconFile = file;
				entry.image = image;
			}
		}
	}

	return wasVisible != (!entry.hidden && !entry.iconFile.isEmpty());
}

bool handleTray(const TrayMessage& message) {
	const auto& data = message.icon;

	switch (message.message) {
	case NIM_ADD:
	case NIM_MODIFY: {
		auto* entry = findEntry(data);
		auto created = false;

		// Um NIM_MODIFY de ícone desconhecido também cria: é o que chega dos programas que puseram
		// o ícone antes de a shell abrir e não refazem o NIM_ADD.
		if (entry == nullptr) {
			auto* window = reinterpret_cast<HWND>(static_cast<quintptr>(data.hWnd)); // NOLINT
			if (window == nullptr || !IsWindow(window)) return false;

			Entry fresh;
			fresh.hwnd = window;
			fresh.uid = data.uID;
			fresh.hasGuid = (data.uFlags & NIF_GUID) != 0;
			if (fresh.hasGuid) fresh.guid = data.guidItem;
			fresh.key = QString("i%1").arg(++serial);
			fresh.id = processName(window);
			for (const auto& other: entries) {
				if (other.id == fresh.id) {
					fresh.id += QString("-%1").arg(data.uID);
					break;
				}
			}
			entries.append(fresh);
			entry = &entries.last();
			created = true;
		}

		auto listChanged = apply(*entry, data);
		notify(listChanged || (created && !entry->hidden && !entry->iconFile.isEmpty()));
		return true;
	}
	case NIM_DELETE: {
		if (auto* entry = findEntry(data)) {
			removeEntry(entry);
			notify(true);
		}
		return true;
	}
	case NIM_SETVERSION: {
		if (auto* entry = findEntry(data)) entry->version = data.uVersion;
		return true;
	}
	default: return false;
	}
}

LRESULT CALLBACK trayProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
	auto handled = false;

	if (message == WM_COPYDATA) {
		const auto* copy = reinterpret_cast<const COPYDATASTRUCT*>(lParam); // NOLINT
		if (copy != nullptr && copy->dwData == 1 && copy->lpData != nullptr && copy->cbData >= sizeof(TrayMessage)) {
			handled = handleTray(*static_cast<const TrayMessage*>(copy->lpData));
		}
	}

	// Tudo o que os programas mandam à bandeja segue para a do Explorer: zona reservada das barras
	// (AppBar), posição dos ícones, comandos. Sem isso o próprio painel da shell perderia a reserva.
	if (message == WM_COPYDATA || message == WM_ACTIVATEAPP || message == WM_COMMAND || message >= WM_USER) {
		if (auto* explorer = findExplorerTray()) {
			auto result = SendMessageW(explorer, message, wParam, lParam);
			return handled ? TRUE : result;
		}
		if (handled) return TRUE;
	}

	return DefWindowProcW(window, message, wParam, lParam);
}

void sweep() {
	auto changed = false;
	for (auto i = entries.size() - 1; i >= 0; i--) {
		if (!IsWindow(entries[i].hwnd)) {
			if (!entries[i].iconFile.isEmpty()) QFile::remove(entries[i].iconFile);
			entries.removeAt(i);
			changed = true;
		}
	}
	if (changed) notify(true);

	// Quem procura a bandeja acha a primeira janela da classe, de cima para baixo: fica no topo.
	if (trayWindow != nullptr) {
		SetWindowPos(trayWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}
}

void ensureHost() {
	if (trayWindow != nullptr) return;

	QDir(iconDir()).removeRecursively();
	findExplorerTray();

	WNDCLASSW cls {};
	cls.lpfnWndProc = trayProc;
	cls.hInstance = GetModuleHandleW(nullptr);
	cls.lpszClassName = L"Shell_TrayWnd";
	RegisterClassW(&cls);

	RECT rect {0, 0, 0, 0};
	if (explorerTray != nullptr) GetWindowRect(explorerTray, &rect);

	// Nunca é mostrada; ocupa o retângulo da barra do Explorer para quem pergunta onde ela está.
	trayWindow = CreateWindowExW(
	    WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
	    L"Shell_TrayWnd",
	    L"",
	    WS_POPUP,
	    rect.left,
	    rect.top,
	    rect.right - rect.left,
	    rect.bottom - rect.top,
	    nullptr,
	    nullptr,
	    cls.hInstance,
	    nullptr
	);
	if (trayWindow == nullptr) return;

	sweeper = new QTimer();
	QObject::connect(sweeper, &QTimer::timeout, sweeper, sweep);
	sweeper->start(5000);
	sweep();

	// Pede aos programas que entreguem os ícones de novo, como quando o Explorer reinicia.
	SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
}

} // namespace

// A procura pela barra de tarefas devolve a primeira janela da classe, de cima para baixo. Fora do
// topo, a nossa fica atrás da do Explorer (que é "sempre no topo" mesmo escondida).
qs::win::RealTaskbar::RealTaskbar() {
	if (trayWindow != nullptr) {
		SetWindowPos(trayWindow, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		SetWindowPos(trayWindow, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}
}

qs::win::RealTaskbar::~RealTaskbar() {
	if (trayWindow != nullptr) {
		SetWindowPos(trayWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}
}

WinTray::WinTray(QObject* parent): QObject(parent) {
	listeners.append(this);
	ensureHost();
}

WinTray::~WinTray() {
	listeners.removeIf([this](const QPointer<WinTray>& p) { return p.isNull() || p.data() == this; });
}

QStringList WinTray::keys() const { // NOLINT
	QStringList result;
	for (const auto& entry: entries) {
		if (!entry.hidden && !entry.iconFile.isEmpty()) result.append(entry.key);
	}
	return result;
}

int WinTray::revision() const { return ::revision; } // NOLINT

QVariantMap WinTray::info(const QString& key) const { // NOLINT
	for (const auto& entry: entries) {
		if (entry.key != key) continue;
		return {
		    {"id", entry.id},
		    {"tip", entry.tip},
		    {"icon", QUrl::fromLocalFile(entry.iconFile).toString()},
		    {"clickable", entry.callback != 0},
		};
	}
	return {};
}

void WinTray::click(const QString& key, int button) { // NOLINT
	for (auto& entry: entries) {
		if (entry.key != key) continue;
		if (!IsWindow(entry.hwnd) || entry.callback == 0) return;

		// O programa vai querer vir para a frente (janela ou menu): só pode se quem tem a vez deixar.
		DWORD pid = 0;
		GetWindowThreadProcessId(entry.hwnd, &pid);
		AllowSetForegroundWindow(pid);

		POINT cursor {};
		GetCursorPos(&cursor);

		// Do Vista em diante (versão 4) a posição vai junto e o código da ação muda de lugar.
		auto send = [&](UINT action) {
			if (entry.version >= 4) {
				PostMessageW(entry.hwnd, entry.callback, MAKEWPARAM(cursor.x, cursor.y), MAKELPARAM(action, entry.uid));
			} else {
				PostMessageW(entry.hwnd, entry.callback, entry.uid, static_cast<LPARAM>(action));
			}
		};

		if (button == 1) {
			send(WM_RBUTTONDOWN);
			send(WM_RBUTTONUP);
			if (entry.version >= 4) send(WM_CONTEXTMENU);
		} else if (button == 2) {
			send(WM_MBUTTONDOWN);
			send(WM_MBUTTONUP);
		} else {
			auto now = GetTickCount();
			auto twice = entry.lastClick != 0 && now - entry.lastClick <= GetDoubleClickTime();
			entry.lastClick = twice ? 0 : now;

			send(twice ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN);
			send(WM_LBUTTONUP);
			if (entry.version >= 4) send(NIN_SELECT);
		}
		return;
	}
}
