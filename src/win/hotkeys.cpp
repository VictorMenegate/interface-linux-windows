#include "hotkeys.hpp"
#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>

#include <qhash.h>
#include <qmetaobject.h>
#include <qobject.h>
#include <qpointer.h>
#include <qstring.h>
#include <qvariant.h>
#include <windows.h>

namespace {

struct Binding {
	int id = -1;
	bool repeat = false;
};

// Tudo abaixo é lido pela thread do gancho e escrito pela da interface.
std::mutex mutex; // NOLINT
std::unordered_map<quint32, Binding> bindings; // NOLINT  chave: (mods << 16) | vk
int tapId = -1; // NOLINT  "Super sozinho"
QPointer<WinHotkeys> instance; // NOLINT

std::thread hookThread; // NOLINT
DWORD hookThreadId = 0; // NOLINT
HHOOK hook = nullptr; // NOLINT
HHOOK mouseHook = nullptr; // NOLINT  só existe enquanto a tecla Super está segurada

// "Teclas" da roda do rato (mouse_up e mouse_down nos atalhos do Hyprland), fora da faixa das de verdade.
constexpr quint32 WHEEL_UP = 0x1001;
constexpr quint32 WHEEL_DOWN = 0x1002;

// Só a thread do gancho mexe nestes.
bool winDown = false; // NOLINT
bool winUsed = false; // NOLINT
std::unordered_map<DWORD, int> held; // NOLINT  tecla segurada -> id do atalho que ela disparou

void emitTriggered(int id, bool pressed) {
	auto* target = instance.data();
	if (target == nullptr) return;
	QMetaObject::invokeMethod(
	    target,
	    [target, id, pressed] { emit target->triggered(id, pressed); },
	    Qt::QueuedConnection
	);
}

void emitSuper(bool down) {
	auto* target = instance.data();
	if (target == nullptr) return;
	QMetaObject::invokeMethod(
	    target,
	    [target, down] { emit target->superChanged(down); },
	    Qt::QueuedConnection
	);
}

void key(WORD vk, bool up) {
	INPUT input = {};
	input.type = INPUT_KEYBOARD;
	input.ki.wVk = vk;
	input.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
	SendInput(1, &input, sizeof(INPUT));
}

// Devolve ao Windows um Win+tecla (ou só Win) que a shell não quis. O gancho deixa passar o que
// ele mesmo injeta.
void giveBack(WORD vk) {
	key(VK_LWIN, false);
	if (vk != 0) {
		key(vk, false);
		key(vk, true);
	}
	key(VK_LWIN, true);
}

quint32 currentMods();

// Super + roda do rato. O gancho do rato só fica instalado enquanto Super está segurada: fora disso
// nenhum movimento ou clique passa por aqui (num jogo, por exemplo, ele nem existe).
LRESULT CALLBACK mouseProc(int code, WPARAM wparam, LPARAM lparam) {
	if (code != HC_ACTION || wparam != WM_MOUSEWHEEL || !winDown) return CallNextHookEx(mouseHook, code, wparam, lparam);

	auto* event = reinterpret_cast<MSLLHOOKSTRUCT*>(lparam); // NOLINT
	if ((event->flags & LLMHF_INJECTED) != 0) return CallNextHookEx(mouseHook, code, wparam, lparam);

	auto delta = static_cast<short>(HIWORD(event->mouseData));
	if (delta == 0) return CallNextHookEx(mouseHook, code, wparam, lparam);

	Binding binding;
	{
		auto lock = std::scoped_lock(mutex);
		auto it = bindings.find((currentMods() << 16) | (delta > 0 ? WHEEL_UP : WHEEL_DOWN));
		if (it != bindings.end()) binding = it->second;
	}

	if (binding.id < 0) return CallNextHookEx(mouseHook, code, wparam, lparam);

	winUsed = true; // soltar Super depois de rolar não é "Super sozinha"
	emitTriggered(binding.id, true);
	emitTriggered(binding.id, false);
	return 1;
}

void setMouseHook(bool on) {
	if (on && mouseHook == nullptr) mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, GetModuleHandleW(nullptr), 0);
	else if (!on && mouseHook != nullptr) {
		UnhookWindowsHookEx(mouseHook);
		mouseHook = nullptr;
	}
}

quint32 currentMods() {
	quint32 mods = winDown ? WinHotkeys::Super : 0;
	if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) mods |= WinHotkeys::Shift;
	if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) mods |= WinHotkeys::Ctrl;
	if ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) mods |= WinHotkeys::Alt;
	return mods;
}

bool isModifier(DWORD vk) {
	return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_CONTROL
	    || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_MENU || vk == VK_LMENU
	    || vk == VK_RMENU;
}

LRESULT CALLBACK hookProc(int code, WPARAM wparam, LPARAM lparam) {
	if (code != HC_ACTION) return CallNextHookEx(hook, code, wparam, lparam);

	auto* event = reinterpret_cast<KBDLLHOOKSTRUCT*>(lparam); // NOLINT
	if ((event->flags & LLKHF_INJECTED) != 0) return CallNextHookEx(hook, code, wparam, lparam);

	auto vk = event->vkCode;
	auto down = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;

	if (vk == VK_LWIN || vk == VK_RWIN) {
		if (down) {
			if (!winDown) {
				winDown = true;
				winUsed = false;
				setMouseHook(true);
				emitSuper(true);
			}
			return 1;
		}

		if (!winDown) return CallNextHookEx(hook, code, wparam, lparam);
		winDown = false;
		setMouseHook(false);
		emitSuper(false);

		if (!winUsed) {
			int id;
			{
				auto lock = std::scoped_lock(mutex);
				id = tapId;
			}

			if (id >= 0) {
				emitTriggered(id, true);
				emitTriggered(id, false);
			} else {
				giveBack(0);
			}
		}

		return 1;
	}

	if (isModifier(vk)) return CallNextHookEx(hook, code, wparam, lparam);

	if (!down) {
		auto it = held.find(vk);
		if (it == held.end()) return CallNextHookEx(hook, code, wparam, lparam);
		emitTriggered(it->second, false);
		held.erase(it);
		return 1;
	}

	auto mods = currentMods();

	Binding binding;
	{
		auto lock = std::scoped_lock(mutex);
		auto it = bindings.find((mods << 16) | vk);
		if (it != bindings.end()) binding = it->second;
	}

	if (binding.id >= 0) {
		if (winDown) winUsed = true;
		auto repeating = held.contains(vk);
		if (!repeating || binding.repeat) emitTriggered(binding.id, true);
		held[vk] = binding.id;
		return 1;
	}

	if (winDown) {
		// Super+tecla que a shell não registrou: é do Windows.
		winUsed = true;
		giveBack(static_cast<WORD>(vk));
		return 1;
	}

	return CallNextHookEx(hook, code, wparam, lparam);
}

void runHook() {
	hookThreadId = GetCurrentThreadId();
	hook = SetWindowsHookExW(WH_KEYBOARD_LL, hookProc, GetModuleHandleW(nullptr), 0);

	MSG message;
	while (GetMessageW(&message, nullptr, 0, 0) > 0) {
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}

	setMouseHook(false);
	if (hook != nullptr) UnhookWindowsHookEx(hook);
	hook = nullptr;
}

} // namespace

WinHotkeys::WinHotkeys(QObject* parent): QObject(parent) { instance = this; }

WinHotkeys::~WinHotkeys() {
	if (hookThread.joinable()) {
		PostThreadMessageW(hookThreadId, WM_QUIT, 0, 0);
		hookThread.join();
	}
}

void WinHotkeys::setBindings(const QVariantList& list) {
	{
		auto lock = std::scoped_lock(mutex);
		bindings.clear();
		tapId = -1;

		for (const auto& item: list) {
			auto map = item.toMap();
			auto id = map.value("id", -1).toInt();
			auto vk = map.value("vk").toUInt();
			auto mods = map.value("mods").toUInt();
			if (id < 0) continue;

			if (vk == 0) {
				tapId = id;
			} else {
				bindings[(mods << 16) | vk] = Binding {.id = id, .repeat = map.value("repeat").toBool()};
			}
		}
	}

	if (!hookThread.joinable() && !list.isEmpty()) hookThread = std::thread(runHook);
}

int WinHotkeys::keyCode(const QString& name) {
	static const QHash<QString, int> names = {
	    {"tab", VK_TAB},          {"return", VK_RETURN},     {"enter", VK_RETURN},
	    {"space", VK_SPACE},      {"escape", VK_ESCAPE},     {"backspace", VK_BACK},
	    {"delete", VK_DELETE},    {"insert", VK_INSERT},     {"home", VK_HOME},
	    {"end", VK_END},          {"page_up", VK_PRIOR},     {"page_down", VK_NEXT},
	    {"prior", VK_PRIOR},      {"next", VK_NEXT},         {"left", VK_LEFT},
	    {"right", VK_RIGHT},      {"up", VK_UP},             {"down", VK_DOWN},
	    {"print", VK_SNAPSHOT},   {"period", VK_OEM_PERIOD}, {"comma", VK_OEM_COMMA},
	    {"minus", VK_OEM_MINUS},  {"equal", VK_OEM_PLUS},    {"slash", VK_OEM_2},
	    {"semicolon", VK_OEM_1},  {"apostrophe", VK_OEM_7},  {"grave", VK_OEM_3},
	    {"bracketleft", VK_OEM_4}, {"bracketright", VK_OEM_6}, {"backslash", VK_OEM_5},
	};

	auto key = name.trimmed().toLower();
	// A roda do rato: no Hyprland, mouse_up é rolar para cima e mouse_down, para baixo.
	if (key == "mouse_up") return static_cast<int>(WHEEL_UP);
	if (key == "mouse_down") return static_cast<int>(WHEEL_DOWN);
	if (key.size() == 1) {
		auto c = key[0].toUpper().unicode();
		if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
		return 0;
	}

	if (key.startsWith('f') && key.size() <= 3) {
		bool ok = false;
		auto n = key.mid(1).toInt(&ok);
		if (ok && n >= 1 && n <= 24) return VK_F1 + n - 1;
	}

	// "code:10" a "code:19": a fileira de números (1, 2, ... 9, 0) pela posição da tecla.
	if (key.startsWith("code:")) {
		bool ok = false;
		auto n = key.mid(5).toInt(&ok);
		if (ok && n >= 10 && n <= 18) return '1' + (n - 10);
		if (ok && n == 19) return '0';
		return 0;
	}

	return names.value(key, 0);
}
