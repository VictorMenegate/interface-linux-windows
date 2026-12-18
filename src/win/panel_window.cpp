#include "panel_window.hpp"
#include "tray.hpp"
#include <array>
#include <map>

#include <qabstractnativeeventfilter.h>
#include <qbytearray.h>
#include <qcoreapplication.h>
#include <qevent.h>
#include <qset.h>
#include <qlist.h>
#include <qnamespace.h>
#include <qobject.h>
#include <qqmlcomponent.h>
#include <qqmlcontext.h>
#include <qqmlengine.h>
#include <qquickitem.h>
#include <qurl.h>
#include <qvariant.h>
#include <qqmllist.h>
#include <qquickwindow.h>
#include <qscreen.h>
#include <qtenvironmentvariables.h>
#include <qtimer.h>
#include <qtmetamacros.h>
#include <qtypes.h>

#include "../core/generation.hpp"
#include "../core/qmlscreen.hpp"
#include "../core/types.hpp"
#include "../window/panelinterface.hpp"
#include "../window/proxywindow.hpp"

// clang-format off
#include <windows.h>
#include <shellapi.h>
#include <dxgi.h>
// clang-format on

namespace {
// As janelas de painel "de fundo" (camadas Background e Bottom: papel de parede, relógio da área
// de trabalho). O Windows não tem camada de fundo: o Qt põe a janela embaixo uma vez, e ela sobe
// de novo quando é mostrada ou clicada. Este filtro responde a cada pedido de mudança de ordem
// mandando a janela de volta para baixo de todas as outras.
class BottomKeeper: public QAbstractNativeEventFilter {
public:
	static BottomKeeper* instance() {
		static BottomKeeper* keeper = nullptr; // NOLINT
		if (keeper == nullptr) {
			keeper = new BottomKeeper();
			QCoreApplication::instance()->installNativeEventFilter(keeper);
		}
		return keeper;
	}

	QSet<HWND> windows;

	bool nativeEventFilter(const QByteArray& /*type*/, void* message, qintptr* /*result*/) override {
		auto* msg = static_cast<MSG*>(message);
		if (msg->message == WM_WINDOWPOSCHANGING && this->windows.contains(msg->hwnd)) {
			auto* pos = reinterpret_cast<WINDOWPOS*>(msg->lParam); // NOLINT
			pos->hwndInsertAfter = HWND_BOTTOM;
			pos->flags &= ~static_cast<UINT>(SWP_NOZORDER);
		}
		return false;
	}
};
} // namespace

class WinPanelStack {
public:
	static WinPanelStack* instance() {
		static WinPanelStack* stack = nullptr; // NOLINT

		if (stack == nullptr) {
			stack = new WinPanelStack();
		}

		return stack;
	}

	[[nodiscard]] const QList<WinPanelWindow*>& panels(WinPanelWindow* panel) {
		return this->mPanels[EngineGeneration::findObjectGeneration(panel)];
	}

	void addPanel(WinPanelWindow* panel) {
		panel->engineGeneration = EngineGeneration::findObjectGeneration(panel);
		auto& panels = this->mPanels[panel->engineGeneration];
		if (!panels.contains(panel)) {
			panels.push_back(panel);
		}
	}

	void removePanel(WinPanelWindow* panel) {
		if (!panel->engineGeneration) return;

		auto& panels = this->mPanels[panel->engineGeneration];
		if (panels.removeOne(panel)) {
			if (panels.isEmpty()) {
				this->mPanels.erase(panel->engineGeneration);
			}

			// from the bottom up, update all panels
			for (auto* panel: this->mPanels[panel->engineGeneration]) {
				panel->updateDimensions();
			}
		}
	}

	void updateLowerDimensions(WinPanelWindow* exclude) {
		if (!exclude->engineGeneration) return;
		auto& panels = this->mPanels[exclude->engineGeneration];

		// update all panels lower than the one we start from
		auto found = false;
		for (auto* panel: panels) {
			if (panel == exclude) found = true;
			else if (found) panel->updateDimensions(false);
		}
	}

	void applyFullscreen(HWND fullscreen) {
		for (auto& [generation, panels]: this->mPanels) {
			for (auto* panel: panels) panel->applyFullscreen(fullscreen);
		}
	}

private:
	std::map<EngineGeneration*, QList<WinPanelWindow*>> mPanels;
};

namespace {

// A janela da frente, se ela ocupa o monitor inteiro e não é da shell nem da área de trabalho.
// Janela maximizada não conta: ela para na borda do painel, que reserva a faixa dele.
HWND fullscreenWindow() {
	auto* foreground = GetForegroundWindow();
	if (foreground == nullptr || IsWindowVisible(foreground) == 0) return nullptr;

	DWORD pid = 0;
	GetWindowThreadProcessId(foreground, &pid);
	if (pid == GetCurrentProcessId()) return nullptr;

	wchar_t cls[64] = {};
	GetClassNameW(foreground, cls, 64);
	for (const auto* shell: {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
		if (wcscmp(cls, shell) == 0) return nullptr;
	}

	RECT rect = {};
	MONITORINFO monitor = {};
	monitor.cbSize = sizeof(MONITORINFO);
	if (GetWindowRect(foreground, &rect) == 0) return nullptr;
	if (GetMonitorInfoW(MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST), &monitor) == 0) return nullptr;

	const auto& screen = monitor.rcMonitor;
	auto covers = rect.left <= screen.left && rect.top <= screen.top && rect.right >= screen.right && rect.bottom >= screen.bottom;
	return covers ? foreground : nullptr;
}

// Confere a janela da frente algumas vezes por segundo. Não há aviso do Windows que cubra todos os
// painéis: o ABN_FULLSCREENAPP só chega aos que reservam espaço (a barra), não às laterais e avisos.
void startFullscreenWatch() {
	static QTimer* timer = nullptr; // NOLINT
	if (timer != nullptr) return;

	timer = new QTimer(QCoreApplication::instance());
	QObject::connect(timer, &QTimer::timeout, timer, [] { WinPanelStack::instance()->applyFullscreen(fullscreenWindow()); });
	timer->start(400);
}

} // namespace

bool WinPanelEventFilter::eventFilter(QObject* watched, QEvent* event) {
	if (event->type() == QEvent::PlatformSurface) {
		auto* surfaceEvent = static_cast<QPlatformSurfaceEvent*>(event); // NOLINT

		if (surfaceEvent->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated) {
			emit this->surfaceCreated();
		}
	}

	return this->QObject::eventFilter(watched, event);
}

WinPanelWindow::WinPanelWindow(QObject* parent): ProxyWindowBase(parent) {
	QObject::connect(
	    &this->eventFilter,
	    &WinPanelEventFilter::surfaceCreated,
	    this,
	    &WinPanelWindow::winInit
	);

	this->bcExclusiveZone.setBinding([this]() -> qint32 {
		switch (this->bExclusionMode.value()) {
		case ExclusionMode::Ignore: return 0;
		case ExclusionMode::Normal: return this->bExclusiveZone;
		case ExclusionMode::Auto:
			auto edge = this->bcExclusionEdge.value();
			auto margins = this->bMargins.value();

			if (edge == Qt::TopEdge || edge == Qt::BottomEdge) {
				return this->bImplicitHeight + margins.top + margins.bottom;
			} else if (edge == Qt::LeftEdge || edge == Qt::RightEdge) {
				return this->bImplicitWidth + margins.left + margins.right;
			} else {
				return 0;
			}
		}

		return 0;
	});

	this->bcExclusionEdge.setBinding([this] { return this->bAnchors.value().exclusionEdge(); });
}

WinPanelWindow::~WinPanelWindow() {
	if (this->keptHwnd != nullptr) BottomKeeper::instance()->windows.remove(reinterpret_cast<HWND>(this->keptHwnd)); // NOLINT
	this->removeAppBar();
	WinPanelStack::instance()->removePanel(this);
}

void WinPanelWindow::connectWindow() {
	this->ProxyWindowBase::connectWindow();

	this->window->installEventFilter(&this->eventFilter);
	this->updateScreen();

	QObject::connect(
	    this->window,
	    &QQuickWindow::visibleChanged,
	    this,
	    &WinPanelWindow::updatePanelStack
	);

	// Sem moldura, e "Tool" para não aparecer na barra de tarefas nem no Alt+Tab.
	this->window->setFlag(Qt::FramelessWindowHint);
	this->window->setFlag(Qt::Tool);
	this->updateAboveWindows();
	this->updateFocusable();

	this->updateBackdrop();

	if (this->window->handle() != nullptr) {
		this->winInit();
		this->updatePanelStack();
	}
}

void WinPanelWindow::trySetWidth(qint32 implicitWidth) {
	// only update the actual size if not blocked by anchors
	if (!this->bAnchors.value().horizontalConstraint()) {
		this->ProxyWindowBase::trySetWidth(implicitWidth);
		this->updateDimensions();
	}
}

void WinPanelWindow::trySetHeight(qint32 implicitHeight) {
	// only update the actual size if not blocked by anchors
	if (!this->bAnchors.value().verticalConstraint()) {
		this->ProxyWindowBase::trySetHeight(implicitHeight);
		this->updateDimensions();
	}
}

void WinPanelWindow::setScreen(QuickshellScreenInfo* screen) {
	this->ProxyWindowBase::setScreen(screen);
	this->updateScreen();
}

void WinPanelWindow::setBackdrop(qreal threshold) {
	if (threshold == this->backdropThreshold) return;
	this->backdropThreshold = threshold;
	this->updateBackdrop();
}

namespace {

// O vidro custa caro sem placa de vídeo: cada quadro do painel é desenhado duas vezes (uma para a
// máscara) e passa por dois efeitos, tudo no processador. Medido em 14/12 numa máquina virtual
// (Qt no "Microsoft Basic Render Driver"): a visão geral andava a 16 quadros por segundo.
// QS_WIN_VIDRO = "sempre" ou "nunca" força; sem isso, só há vidro com placa de vídeo de verdade.
bool glassAllowed() {
	static const bool allowed = [] {
		auto mode = qEnvironmentVariable("QS_WIN_VIDRO");
		if (mode == "sempre") return true;
		if (mode == "nunca") return false;

		auto software = false;
		IDXGIFactory1* factory = nullptr;
		if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) { // NOLINT
			IDXGIAdapter1* adapter = nullptr;
			if (SUCCEEDED(factory->EnumAdapters1(0, &adapter))) {
				DXGI_ADAPTER_DESC1 desc = {};
				adapter->GetDesc1(&desc);
				software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0 || (desc.VendorId == 0x1414 && desc.DeviceId == 0x8c);
				adapter->Release();
			}
			factory->Release();
		}

		if (software) qInfo() << "No video acceleration: panel glass (blur) is off. QS_WIN_VIDRO=sempre forces it on.";
		return !software;
	}();
	return allowed;
}

} // namespace

void WinPanelWindow::updateBackdrop() {
	if (this->window == nullptr) return;

	if (this->backdropThreshold < 0 || !glassAllowed()) {
		if (this->backdropItem != nullptr) this->backdropItem->deleteLater();
		this->backdropItem = nullptr;
		return;
	}

	if (this->backdropItem == nullptr) {
		auto* engine = qmlEngine(this);
		if (engine == nullptr) return;

		auto component = QQmlComponent(engine, QUrl("qrc:/qt/qml/Quickshell/Win/PanelBackdrop.qml"));
		auto* object = component.createWithInitialProperties(
		    {{"alvo", QVariant::fromValue(this->contentItem())}},
		    qmlContext(this)
		);

		this->backdropItem = qobject_cast<QQuickItem*>(object);
		if (this->backdropItem == nullptr) {
			qWarning() << "Could not create the panel backdrop:" << component.errorString();
			delete object;
			return;
		}

		this->backdropItem->setParent(this);
	}

	// Irmão do conteúdo, por baixo dele: assim o conteúdo pode servir de máscara sem se incluir.
	// (z negativo em vez de stackBefore: neste ponto o conteúdo ainda pode não estar na janela.)
	this->backdropItem->setParentItem(this->window->contentItem());
	this->backdropItem->setZ(-1);
	this->backdropItem->setProperty("limiar", this->backdropThreshold);
}

void WinPanelWindow::winInit() {
	if (this->window == nullptr || this->window->handle() == nullptr) return;
	startFullscreenWatch();
	this->updateDimensions();
	this->updateBottomKeeper();
}

void WinPanelWindow::removeAppBar() {
	if (!this->appBarRegistered || this->window == nullptr || this->window->handle() == nullptr) return;

	APPBARDATA data = {};
	data.cbSize = sizeof(APPBARDATA);
	data.hWnd = reinterpret_cast<HWND>(this->window->winId()); // NOLINT
	{
		const qs::win::RealTaskbar real;
		SHAppBarMessage(ABM_REMOVE, &data);
	}
	this->appBarRegistered = false;
}

void WinPanelWindow::updateScreen() {
	auto* newScreen =
	    this->mScreen ? this->mScreen : (this->window ? this->window->screen() : nullptr);

	if (newScreen == this->mTrackedScreen) return;

	if (this->mTrackedScreen != nullptr) {
		QObject::disconnect(this->mTrackedScreen, nullptr, this, nullptr);
	}

	this->mTrackedScreen = newScreen;

	if (this->mTrackedScreen != nullptr) {
		QObject::connect(
		    this->mTrackedScreen,
		    &QScreen::geometryChanged,
		    this,
		    &WinPanelWindow::updateDimensionsSlot
		);

		QObject::connect(
		    this->mTrackedScreen,
		    &QScreen::virtualGeometryChanged,
		    this,
		    &WinPanelWindow::onScreenVirtualGeometryChanged
		);
	}

	this->updateDimensions();
}

// For some reason this gets sent multiple times with the same value.
void WinPanelWindow::onScreenVirtualGeometryChanged() {
	auto geometry = this->mTrackedScreen->virtualGeometry();
	if (geometry != this->lastScreenVirtualGeometry) {
		this->lastScreenVirtualGeometry = geometry;
		this->updateStrut(false);
	}
}

void WinPanelWindow::updateDimensionsSlot() { this->updateDimensions(); }

void WinPanelWindow::updateDimensions(bool propagate) {
	if (this->window == nullptr || this->window->handle() == nullptr
	    || this->mTrackedScreen == nullptr)
		return;

	auto screenGeometry = this->mTrackedScreen->geometry();

	if (this->bExclusionMode != ExclusionMode::Ignore) {
		for (auto* panel: WinPanelStack::instance()->panels(this)) {
			// we only care about windows below us
			if (panel == this) break;

			// we only care about windows in the same layer
			if (panel->bAboveWindows != this->bAboveWindows) continue;

			if (panel->mTrackedScreen != this->mTrackedScreen) continue;

			auto edge = panel->bcExclusionEdge.value();
			auto exclusiveZone = panel->bcExclusiveZone.value();

			screenGeometry.adjust(
			    edge == Qt::LeftEdge ? exclusiveZone : 0,
			    edge == Qt::TopEdge ? exclusiveZone : 0,
			    edge == Qt::RightEdge ? -exclusiveZone : 0,
			    edge == Qt::BottomEdge ? -exclusiveZone : 0
			);
		}
	}

	auto geometry = QRect();

	auto anchors = this->bAnchors.value();
	auto margins = this->bMargins.value();

	if (anchors.horizontalConstraint()) {
		geometry.setX(screenGeometry.x() + margins.left);
		geometry.setWidth(screenGeometry.width() - margins.left - margins.right);
	} else {
		if (anchors.mLeft) {
			geometry.setX(screenGeometry.x() + margins.left);
		} else if (anchors.mRight) {
			geometry.setX(
			    screenGeometry.x() + screenGeometry.width() - this->implicitWidth() - margins.right
			);
		} else {
			geometry.setX(screenGeometry.x() + screenGeometry.width() / 2 - this->implicitWidth() / 2);
		}

		geometry.setWidth(this->implicitWidth());
	}

	if (anchors.verticalConstraint()) {
		geometry.setY(screenGeometry.y() + margins.top);
		geometry.setHeight(screenGeometry.height() - margins.top - margins.bottom);
	} else {
		if (anchors.mTop) {
			geometry.setY(screenGeometry.y() + margins.top);
		} else if (anchors.mBottom) {
			geometry.setY(
			    screenGeometry.y() + screenGeometry.height() - this->implicitHeight() - margins.bottom
			);
		} else {
			geometry.setY(screenGeometry.y() + screenGeometry.height() / 2 - this->implicitHeight() / 2);
		}

		geometry.setHeight(this->implicitHeight());
	}

	this->window->setGeometry(geometry);
	this->updateStrut(propagate);
}

void WinPanelWindow::updatePanelStack() {
	this->updateStrut(false);
	if (this->bFocusable) QTimer::singleShot(0, this, &WinPanelWindow::grabFocus);

	if (this->window->isVisible()) {
		WinPanelStack::instance()->addPanel(this);
	} else {
		WinPanelStack::instance()->removePanel(this);
	}
}

// O espaço reservado (a "exclusive zone") no Windows é uma AppBar: a mesma API que a barra de
// tarefas usa. O Explorer encolhe a área de trabalho e as janelas maximizadas respeitam o painel.
void WinPanelWindow::updateStrut(bool propagate) {
	if (this->window == nullptr || this->window->handle() == nullptr) return;

	auto edge = this->bcExclusionEdge.value();
	auto exclusiveZone = this->bcExclusiveZone.value();

	if (edge == 0 || exclusiveZone <= 0 || this->bExclusionMode == ExclusionMode::Ignore
	    || !this->window->isVisible())
	{
		this->removeAppBar();
		return;
	}

	auto hwnd = reinterpret_cast<HWND>(this->window->winId()); // NOLINT

	APPBARDATA data = {};
	data.cbSize = sizeof(APPBARDATA);
	data.hWnd = hwnd;

	const qs::win::RealTaskbar real; // ver tray.hpp: a janela do leitor de bandeja sai da frente

	if (!this->appBarRegistered) {
		data.uCallbackMessage = WM_APP + 0x51;
		if (SHAppBarMessage(ABM_NEW, &data) == 0) return; // sem shell do Windows rodando
		this->appBarRegistered = true;
	}

	// A AppBar trabalha em pixels físicos do monitor; o Qt, em pixels lógicos.
	MONITORINFO monitor = {};
	monitor.cbSize = sizeof(MONITORINFO);
	GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);

	auto zone = static_cast<LONG>(exclusiveZone * this->window->devicePixelRatio());
	data.rc = monitor.rcMonitor;

	switch (edge) {
	case Qt::LeftEdge:
		data.uEdge = ABE_LEFT;
		data.rc.right = data.rc.left + zone;
		break;
	case Qt::RightEdge:
		data.uEdge = ABE_RIGHT;
		data.rc.left = data.rc.right - zone;
		break;
	case Qt::TopEdge:
		data.uEdge = ABE_TOP;
		data.rc.bottom = data.rc.top + zone;
		break;
	case Qt::BottomEdge:
		data.uEdge = ABE_BOTTOM;
		data.rc.top = data.rc.bottom - zone;
		break;
	default: break;
	}

	SHAppBarMessage(ABM_SETPOS, &data);

	if (propagate) WinPanelStack::instance()->updateLowerDimensions(this);
}

void WinPanelWindow::updateAboveWindows() {
	if (this->window == nullptr) return;

	auto above = this->bAboveWindows.value();
	this->window->setFlag(Qt::WindowStaysOnBottomHint, !above);
	this->window->setFlag(Qt::WindowStaysOnTopHint, above);
	this->updateBottomKeeper();
}

void WinPanelWindow::applyFullscreen(void* fullscreen) {
	if (this->window == nullptr || this->window->handle() == nullptr || !this->bAboveWindows.value()) return;

	auto* hwnd = reinterpret_cast<HWND>(this->window->winId()); // NOLINT
	auto* target = static_cast<HWND>(fullscreen);
	const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;

	// Só os painéis do monitor que a janela em tela cheia ocupa.
	auto sameMonitor = target != nullptr
	                && MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) == MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST);

	if (sameMonitor) {
		// Repete a cada conferida enquanto o painel estiver no topo: o Qt o põe lá de novo quando
		// ele é mostrado ou muda de tamanho.
		auto topmost = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
		if (!this->lowered || topmost) {
			SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
			SetWindowPos(hwnd, target, 0, 0, 0, 0, flags);
			this->lowered = true;
		}
	} else if (this->lowered) {
		SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, flags);
		this->lowered = false;
	}
}

void WinPanelWindow::updateBottomKeeper() {
	auto* keeper = BottomKeeper::instance();
	if (this->keptHwnd != nullptr) keeper->windows.remove(reinterpret_cast<HWND>(this->keptHwnd)); // NOLINT
	this->keptHwnd = nullptr;

	if (this->window == nullptr || this->window->handle() == nullptr || this->bAboveWindows.value()) return;

	auto hwnd = reinterpret_cast<HWND>(this->window->winId()); // NOLINT
	keeper->windows.insert(hwnd);
	this->keptHwnd = hwnd;
	SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void WinPanelWindow::updateFocusable() {
	if (this->window == nullptr) return;
	this->window->setFlag(Qt::WindowDoesNotAcceptFocus, !this->bFocusable);
	if (this->bFocusable) QTimer::singleShot(0, this, &WinPanelWindow::grabFocus);
}

// Um painel que aceita teclado (busca, sessão, lateral) precisa virar a janela da frente. O Windows
// só deixa trocar a janela da frente quem está ligado à fila de entrada da atual.
void WinPanelWindow::grabFocus() {
	if (this->window == nullptr || !this->bFocusable || !this->window->isVisible()) return;

	auto hwnd = reinterpret_cast<HWND>(this->window->winId()); // NOLINT
	auto foreground = GetForegroundWindow();
	if (foreground == hwnd) return;

	auto self = GetCurrentThreadId();
	DWORD other = foreground == nullptr ? 0 : GetWindowThreadProcessId(foreground, nullptr);
	auto attach = other != 0 && other != self;

	if (attach) AttachThreadInput(self, other, TRUE);
	BringWindowToTop(hwnd);
	SetForegroundWindow(hwnd);
	SetFocus(hwnd);
	if (attach) AttachThreadInput(self, other, FALSE);

	this->window->requestActivate();
}

// WinPanelInterface

WinPanelInterface::WinPanelInterface(QObject* parent)
    : PanelWindowInterface(parent)
    , panel(new WinPanelWindow(this)) {
	this->connectSignals();

	// clang-format off
	QObject::connect(this->panel, &WinPanelWindow::anchorsChanged, this, &WinPanelInterface::anchorsChanged);
	QObject::connect(this->panel, &WinPanelWindow::marginsChanged, this, &WinPanelInterface::marginsChanged);
	QObject::connect(this->panel, &WinPanelWindow::exclusiveZoneChanged, this, &WinPanelInterface::exclusiveZoneChanged);
	QObject::connect(this->panel, &WinPanelWindow::exclusionModeChanged, this, &WinPanelInterface::exclusionModeChanged);
	QObject::connect(this->panel, &WinPanelWindow::aboveWindowsChanged, this, &WinPanelInterface::aboveWindowsChanged);
	QObject::connect(this->panel, &WinPanelWindow::focusableChanged, this, &WinPanelInterface::focusableChanged);
	// clang-format on
}

void WinPanelInterface::onReload(QObject* oldInstance) {
	QQmlEngine::setContextForObject(this->panel, QQmlEngine::contextForObject(this));

	auto* old = qobject_cast<WinPanelInterface*>(oldInstance);
	this->panel->reload(old != nullptr ? old->panel : nullptr);
}

ProxyWindowBase* WinPanelInterface::proxyWindow() const { return this->panel; }

// NOLINTBEGIN
#define proxyPair(type, get, set)                                                                  \
	type WinPanelInterface::get() const { return this->panel->get(); }                                 \
	void WinPanelInterface::set(type value) { this->panel->set(value); }

proxyPair(Anchors, anchors, setAnchors);
proxyPair(Margins, margins, setMargins);
proxyPair(qint32, exclusiveZone, setExclusiveZone);
proxyPair(ExclusionMode::Enum, exclusionMode, setExclusionMode);
proxyPair(bool, focusable, setFocusable);
proxyPair(bool, aboveWindows, setAboveWindows);

#undef proxyPair
// NOLINTEND
