#include "capture.hpp"

#include <qimage.h>
#include <qquickimageprovider.h>
#include <qsize.h>
#include <qstring.h>
#include <qurl.h>

// clang-format off
#include <windows.h>
#include <dwmapi.h>
// clang-format on

namespace {

// Um DIB de 32 bits de cima para baixo, selecionado num DC de memória.
struct Canvas {
	HDC screen = nullptr;
	HDC memory = nullptr;
	HBITMAP bitmap = nullptr;
	HGDIOBJ previous = nullptr;
	void* bits = nullptr;
	int width = 0;
	int height = 0;

	Canvas(int w, int h): width(w), height(h) {
		this->screen = GetDC(nullptr);
		this->memory = CreateCompatibleDC(this->screen);

		BITMAPINFO info = {};
		info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		info.bmiHeader.biWidth = w;
		info.bmiHeader.biHeight = -h;
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		info.bmiHeader.biCompression = BI_RGB;

		this->bitmap = CreateDIBSection(this->memory, &info, DIB_RGB_COLORS, &this->bits, nullptr, 0);
		if (this->bitmap != nullptr) this->previous = SelectObject(this->memory, this->bitmap);
	}

	~Canvas() {
		if (this->previous != nullptr) SelectObject(this->memory, this->previous);
		if (this->bitmap != nullptr) DeleteObject(this->bitmap);
		if (this->memory != nullptr) DeleteDC(this->memory);
		if (this->screen != nullptr) ReleaseDC(nullptr, this->screen);
	}

	Canvas(const Canvas&) = delete;
	Canvas& operator=(const Canvas&) = delete;

	[[nodiscard]] bool valid() const { return this->bitmap != nullptr && this->bits != nullptr; }

	// Cópia própria: o DIB some junto com este objeto.
	[[nodiscard]] QImage image(const QRect& crop) const {
		GdiFlush();
		const QImage view(static_cast<const uchar*>(this->bits), this->width, this->height, this->width * 4, QImage::Format_RGB32);
		return view.copy(crop.isValid() ? crop : view.rect());
	}
};

QImage captureWindow(HWND window) {
	if (window == nullptr || IsWindow(window) == 0 || IsIconic(window) != 0) return {};

	RECT rect = {};
	if (GetWindowRect(window, &rect) == 0) return {};
	auto width = static_cast<int>(rect.right - rect.left);
	auto height = static_cast<int>(rect.bottom - rect.top);
	if (width <= 0 || height <= 0 || width > 16384 || height > 16384) return {};

	const Canvas canvas(width, height);
	if (!canvas.valid()) return {};

	// 2 = PW_RENDERFULLCONTENT: pede o quadro ao compositor, que é o que funciona com programas
	// desenhados por placa de vídeo (navegador, jogo em janela) e com janela coberta por outra.
	if (PrintWindow(window, canvas.memory, 2) == 0) return {};

	// A janela do Windows 10/11 tem uma borda invisível de redimensionar em volta: corta-se nela.
	QRect crop;
	RECT frame = {};
	if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof frame))) {
		crop = QRect(
		    static_cast<int>(frame.left - rect.left),
		    static_cast<int>(frame.top - rect.top),
		    static_cast<int>(frame.right - frame.left),
		    static_cast<int>(frame.bottom - frame.top)
		).intersected(QRect(0, 0, width, height));
	}

	return canvas.image(crop);
}

struct MonitorSearch {
	const wchar_t* name = nullptr;
	RECT rect = {};
	bool found = false;
};

BOOL CALLBACK matchMonitor(HMONITOR monitor, HDC /*dc*/, LPRECT /*rect*/, LPARAM data) {
	auto* search = reinterpret_cast<MonitorSearch*>(data); // NOLINT
	MONITORINFOEXW info = {};
	info.cbSize = sizeof info;
	if (GetMonitorInfoW(monitor, &info) == 0) return TRUE;

	if (wcscmp(info.szDevice, search->name) == 0) {
		search->rect = info.rcMonitor;
		search->found = true;
		return FALSE;
	}
	return TRUE;
}

QImage captureScreen(const QString& name) {
	auto wide = name.toStdWString();
	MonitorSearch search;
	search.name = wide.c_str();
	EnumDisplayMonitors(nullptr, nullptr, matchMonitor, reinterpret_cast<LPARAM>(&search)); // NOLINT

	// Nome que não bate com nenhum monitor (o Qt às vezes dá o modelo, não "\\.\DISPLAY1"): o principal.
	if (!search.found) {
		MONITORINFO info = {};
		info.cbSize = sizeof info;
		GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &info);
		search.rect = info.rcMonitor;
	}

	auto width = static_cast<int>(search.rect.right - search.rect.left);
	auto height = static_cast<int>(search.rect.bottom - search.rect.top);
	if (width <= 0 || height <= 0) return {};

	const Canvas canvas(width, height);
	if (!canvas.valid()) return {};
	if (BitBlt(canvas.memory, 0, 0, width, height, canvas.screen, search.rect.left, search.rect.top, SRCCOPY | CAPTUREBLT) == 0) return {};

	return canvas.image({});
}

class CaptureProvider: public QQuickImageProvider {
public:
	// Carga sempre fora da thread da interface: capturar uma janela leva dezenas de milissegundos.
	CaptureProvider(): QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}

	QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override {
		// Depois do "?" vem só o contador que força a recarga. O nome da tela vem codificado (no
		// Windows ele é do tipo \\.\DISPLAY1, que um endereço não carrega inteiro).
		auto target = QUrl::fromPercentEncoding(id.section('?', 0, 0).toUtf8());
		QImage image;

		if (target.startsWith("janela/")) {
			auto address = target.mid(7);
			auto ok = false;
			auto value = address.mid(address.startsWith("0x") ? 2 : 0).toULongLong(&ok, 16);
			if (ok) image = captureWindow(reinterpret_cast<HWND>(static_cast<quintptr>(value))); // NOLINT
		} else if (target.startsWith("tela/")) {
			image = captureScreen(target.mid(5));
		}

		if (image.isNull()) {
			image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
			image.fill(Qt::transparent);
		}

		if (size != nullptr) *size = image.size();

		if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0
		    && (requestedSize.width() < image.width() || requestedSize.height() < image.height()))
		{
			image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}

		return image;
	}
};

} // namespace

QQuickImageProvider* qs::win::createCaptureProvider() { return new CaptureProvider(); }
