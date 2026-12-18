#include "corners.hpp"

#include <qguiapplication.h>
#include <qlist.h>
#include <qscreen.h>
#include <qset.h>
#include <qstring.h>
#include <qvariant.h>

// clang-format off
#include <windows.h>
#include <dwmapi.h>
// clang-format on

namespace {

const wchar_t* const IGNORED = L"QsCamadaDeCantos";

struct Entry {
	HWND window = nullptr;
	RECT frame = {};
	bool desktop = false; // a área de trabalho ou o painel de fundo da shell
	bool own = false;
};

struct Collected {
	QList<Entry> entries; // de cima para baixo, na ordem de empilhamento
};

bool covers(const RECT& rect, const RECT& area) {
	return rect.left <= area.left && rect.top <= area.top && rect.right >= area.right && rect.bottom >= area.bottom;
}

RECT monitorRect(HWND window) {
	MONITORINFO info = {};
	info.cbSize = sizeof(MONITORINFO);
	GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
	return info.rcMonitor;
}

BOOL CALLBACK collect(HWND window, LPARAM data) {
	auto* collected = reinterpret_cast<Collected*>(data); // NOLINT

	if (IsWindowVisible(window) == 0 || IsIconic(window) != 0) return TRUE;

	// Janela "camuflada": de outra área de trabalho (o komorebi as esconde assim) ou suspensa.
	DWORD cloaked = 0;
	if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked != 0) return TRUE;

	// Camadas que deixam o clique passar não tampam nada: a nossa dos cantos e as de outros
	// programas (sobreposições de placa de vídeo, de bate-papo em jogo).
	auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
	if ((style & WS_EX_TRANSPARENT) != 0 || GetPropW(window, IGNORED) != nullptr) return TRUE;

	Entry entry;
	entry.window = window;
	if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &entry.frame, sizeof entry.frame))) {
		if (GetWindowRect(window, &entry.frame) == 0) return TRUE;
	}
	if (entry.frame.right <= entry.frame.left || entry.frame.bottom <= entry.frame.top) return TRUE;

	DWORD pid = 0;
	GetWindowThreadProcessId(window, &pid);
	entry.own = pid == GetCurrentProcessId();

	// Painel da shell com máscara (a barra é uma janela mais alta que a parte que aparece): só o
	// pedaço que existe tampa alguma coisa.
	if (entry.own) {
		RECT outer = {};
		RECT box = {};
		auto kind = GetWindowRgnBox(window, &box);
		if ((kind == SIMPLEREGION || kind == COMPLEXREGION) && GetWindowRect(window, &outer) != 0) {
			OffsetRect(&box, outer.left, outer.top);
			if (IntersectRect(&entry.frame, &entry.frame, &box) == 0) return TRUE;
		}
	}

	wchar_t cls[64] = {};
	GetClassNameW(window, cls, 64);
	entry.desktop = wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0
	             || (entry.own && (style & WS_EX_TOPMOST) == 0 && covers(entry.frame, monitorRect(window)));

	collected->entries.push_back(entry);
	return TRUE;
}

// A primeira janela, de `from` para baixo, que contém o ponto. -1 = nenhuma.
qsizetype topAt(const QList<Entry>& entries, POINT point, qsizetype from) {
	for (auto i = from; i < entries.size(); i++) {
		const auto& frame = entries[i].frame;
		if (point.x >= frame.left && point.x < frame.right && point.y >= frame.top && point.y < frame.bottom) return i;
	}
	return -1;
}

void (*notify)() = nullptr; // NOLINT
HWINEVENTHOOK hook = nullptr; // NOLINT

void CALLBACK onMoved(HWINEVENTHOOK /*hook*/, DWORD /*event*/, HWND window, LONG object, LONG child, DWORD /*thread*/, DWORD /*time*/) {
	// O mesmo aviso chega para o cursor, o texto e cada controle: só interessa a janela inteira.
	if (object != OBJID_WINDOW || child != 0 || window == nullptr) return;
	if (GetAncestor(window, GA_ROOT) != window) return;
	if (notify != nullptr) notify();
}

} // namespace

namespace qs::win::corners {

QVariantMap compute(const QList<void*>& appWindows, int radius) {
	QVariantMap result;
	if (radius <= 0) return result;

	Collected collected;
	EnumWindows(collect, reinterpret_cast<LPARAM>(&collected)); // NOLINT
	const auto& entries = collected.entries;

	QSet<HWND> apps;
	for (auto* window: appWindows) apps.insert(static_cast<HWND>(window));

	for (auto* screen: QGuiApplication::screens()) {
		auto* native = screen->nativeInterface<QNativeInterface::QWindowsScreen>();
		if (native == nullptr) continue;

		MONITORINFO info = {};
		info.cbSize = sizeof(MONITORINFO);
		if (GetMonitorInfoW(native->handle(), &info) == 0) continue;
		const auto& area = info.rcMonitor;
		auto ratio = screen->devicePixelRatio();
		auto scaled = static_cast<int>(radius * ratio);

		QVariantList list;
		QString background;

		for (qsizetype i = 0; i < entries.size(); i++) {
			const auto& entry = entries[i];

			// O painel de fundo da shell neste monitor: é dele que sai a imagem dos remendos.
			if (entry.own && entry.desktop && background.isEmpty() && covers(entry.frame, area)) {
				background = QString("0x%1").arg(reinterpret_cast<quintptr>(entry.window), 0, 16); // NOLINT
			}

			if (!apps.contains(entry.window)) continue;
			if (MonitorFromWindow(entry.window, MONITOR_DEFAULTTONEAREST) != native->handle()) continue;
			if (IsZoomed(entry.window) != 0 || covers(entry.frame, area)) continue; // maximizada ou em tela cheia

			const auto& f = entry.frame;
			if (f.right - f.left < scaled * 3 || f.bottom - f.top < scaled * 3) continue;

			for (auto c = 0; c < 4; c++) {
				auto right = c % 2 == 1;
				auto bottom = c >= 2;
				auto x = right ? f.right : f.left;
				auto y = bottom ? f.bottom : f.top;
				auto dx = right ? -1 : 1;
				auto dy = bottom ? -1 : 1;

				// Por dentro do arco tem de estar esta janela à vista, e logo atrás dela a área de trabalho.
				const POINT inside = {x + dx * (scaled / 2), y + dy * (scaled / 2)};
				if (topAt(entries, inside, 0) != i) continue;
				auto behind = topAt(entries, inside, i + 1);
				if (behind < 0 || !entries[behind].desktop) continue;

				// Por fora do canto, na diagonal, também: senão o remendo cobriria um vizinho.
				const POINT outside = {x - dx * 2, y - dy * 2};
				auto around = topAt(entries, outside, 0);
				if (around >= 0 && !entries[around].desktop) continue;

				list.push_back(QVariantMap {
				    {"x", (x - area.left) / ratio},
				    {"y", (y - area.top) / ratio},
				    {"r", scaled / ratio},
				    {"c", c},
				});
			}
		}

		result.insert(screen->name(), QVariantMap {{"fundo", background}, {"cantos", list}});
	}

	return result;
}

void watchMoves(void (*changed)()) {
	notify = changed;
	if (hook == nullptr) {
		hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, onMoved, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
	}
}

void shape(void* window, const QVariantList& corners, qreal ratio) {
	auto* hwnd = static_cast<HWND>(window);
	if (hwnd == nullptr || IsWindow(hwnd) == 0) return;

	// A camada não conta como janela na conta de quem tampa quem.
	SetPropW(hwnd, IGNORED, reinterpret_cast<HANDLE>(1)); // NOLINT

	auto* total = CreateRectRgn(0, 0, 0, 0);

	for (const auto& item: corners) {
		auto corner = item.toMap();
		auto x = qRound(corner.value("x").toReal() * ratio);
		auto y = qRound(corner.value("y").toReal() * ratio);
		auto r = qRound(corner.value("r").toReal() * ratio);
		auto c = corner.value("c").toInt();
		auto right = c % 2 == 1;
		auto bottom = c >= 2;
		if (r <= 1) continue;

		// O quadrado do canto menos o círculo do arco (um pixel menor, para a borda suavizada caber).
		auto left = right ? x - r : x;
		auto top = bottom ? y - r : y;
		auto cx = right ? x - r : x + r;
		auto cy = bottom ? y - r : y + r;

		auto* square = CreateRectRgn(left, top, left + r, top + r);
		auto* circle = CreateEllipticRgn(cx - r + 1, cy - r + 1, cx + r, cy + r);
		CombineRgn(square, square, circle, RGN_DIFF);
		CombineRgn(total, total, square, RGN_OR);
		DeleteObject(square);
		DeleteObject(circle);
	}

	// O Windows passa a ser o dono da região: não se apaga aqui.
	SetWindowRgn(hwnd, total, TRUE);
}

} // namespace qs::win::corners
