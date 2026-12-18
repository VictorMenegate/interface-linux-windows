// vigia.exe: liga a interface (komorebi + a shell) e toma conta dela.
//
//   vigia.exe           liga e fica vigiando; se já há um vigia rodando, sai
//   vigia.exe --parar   desliga: fecha a shell, devolve a barra de tarefas do Windows e para o
//                       komorebi, se foi o vigia que o ligou
//   desligar.exe        o mesmo programa com outro nome: faz o --parar
//   <cópia> --servico "<DOMÍNIO\usuário>" "<caminho do vigia.exe>"
//                       modo serviço do Windows (como o MyDockFinder faz): roda como serviço e, no
//                       instante em que esse usuário faz login, lança o vigia na sessão dele, com
//                       as permissões dele. É o jeito mais cedo de ligar: a pasta Inicializar só é
//                       atendida bem depois do login (84 s medidos). A cópia que vira serviço fica
//                       em Arquivos de Programas, onde só administrador grava: um serviço que rodasse
//                       de uma pasta do usuário daria a qualquer programa dele um caminho para virar
//                       SYSTEM.
//
// Por que existe: a shell esconde a barra de tarefas do Windows. Se ela cair, alguém precisa
// devolver a barra, senão o usuário fica sem interface nenhuma. O vigia devolve a barra, religa a
// shell e, se ela cair três vezes em um minuto, desiste e deixa o Windows normal. Ctrl+Alt+Backspace
// desliga tudo na hora (a saída de emergência, igual à do X11).
//
// Sem Qt e sem janela, de propósito: é o que roda junto com o Windows.

// clang-format off
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <userenv.h>
#include <wtsapi32.h>
// clang-format on

#include <string>
#include <vector>

namespace {

const wchar_t* const RUNNING = L"Local\\quickshell-ii-vigia";
const wchar_t* const STOP = L"Local\\quickshell-ii-vigia-parar";

std::wstring exeDir() {
	wchar_t path[MAX_PATH];
	auto size = GetModuleFileNameW(nullptr, path, MAX_PATH);
	std::wstring dir(path, size);
	return dir.substr(0, dir.find_last_of(L'\\'));
}

std::wstring localAppData() {
	wchar_t path[MAX_PATH] = {};
	SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path);
	return path;
}

bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

void showTaskbar() {
	for (const auto* cls: {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
		HWND bar = nullptr;
		while ((bar = FindWindowExW(nullptr, bar, cls, nullptr)) != nullptr) {
			if (IsWindowVisible(bar) == 0) ShowWindow(bar, SW_SHOWNA);
		}
	}
}

// Processos cujo executável mora em `prefix` (a própria shell, ou os utilitários de bin/).
std::vector<DWORD> processesUnder(const std::wstring& prefix) {
	std::vector<DWORD> result;
	auto* snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return result;

	PROCESSENTRY32W entry = {};
	entry.dwSize = sizeof entry;
	for (auto ok = Process32FirstW(snapshot, &entry); ok != 0; ok = Process32NextW(snapshot, &entry)) {
		if (entry.th32ProcessID == GetCurrentProcessId()) continue;

		auto* process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
		if (process == nullptr) continue;

		wchar_t path[MAX_PATH];
		DWORD size = MAX_PATH;
		if (QueryFullProcessImageNameW(process, 0, path, &size) != 0) {
			if (_wcsnicmp(path, prefix.c_str(), prefix.size()) == 0) result.push_back(entry.th32ProcessID);
		}
		CloseHandle(process);
	}

	CloseHandle(snapshot);
	return result;
}

bool processRunning(const wchar_t* name) {
	auto found = false;
	auto* snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return false;

	PROCESSENTRY32W entry = {};
	entry.dwSize = sizeof entry;
	for (auto ok = Process32FirstW(snapshot, &entry); ok != 0; ok = Process32NextW(snapshot, &entry)) {
		if (_wcsicmp(entry.szExeFile, name) == 0) found = true;
	}

	CloseHandle(snapshot);
	return found;
}

void killAll(const std::vector<DWORD>& pids) {
	for (auto pid: pids) {
		if (auto* process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid)) {
			TerminateProcess(process, 0);
			WaitForSingleObject(process, 3000);
			CloseHandle(process);
		}
	}
}

// Roda um comando sem janela. Com `output`, a saída dele vai para esse arquivo.
HANDLE run(std::wstring command, const std::wstring& dir, HANDLE output = nullptr) {
	STARTUPINFOW startup = {};
	startup.cb = sizeof startup;
	if (output != nullptr) {
		startup.dwFlags = STARTF_USESTDHANDLES;
		startup.hStdOutput = output;
		startup.hStdError = output;
	}

	PROCESS_INFORMATION info = {};
	if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, output != nullptr, CREATE_NO_WINDOW, nullptr, dir.c_str(), &startup, &info) == 0) {
		return nullptr;
	}

	CloseHandle(info.hThread);
	return info.hProcess;
}

std::wstring komorebic() {
	wchar_t found[MAX_PATH];
	if (SearchPathW(nullptr, L"komorebic.exe", nullptr, MAX_PATH, found, nullptr) != 0) return found;

	wchar_t programs[MAX_PATH] = {};
	SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, programs);
	auto path = std::wstring(programs) + L"\\komorebi\\bin\\komorebic.exe";
	return exists(path) ? path : L"";
}

void cleanup(const std::wstring& dir) {
	killAll(processesUnder(dir + L"\\quickshell.exe"));
	killAll(processesUnder(dir + L"\\bin\\"));
	showTaskbar();
}

int stopRunning(const std::wstring& dir) {
	if (auto* stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, STOP)) {
		SetEvent(stop);
		CloseHandle(stop);

		// Espera o vigia que está rodando terminar a parte dele (ele também para o komorebi).
		for (auto i = 0; i < 80; i++) {
			auto* running = OpenMutexW(SYNCHRONIZE, FALSE, RUNNING);
			if (running == nullptr) break;
			CloseHandle(running);
			Sleep(100);
		}
	}

	// Com ou sem vigia rodando, garante o Windows de volta.
	cleanup(dir);
	return 0;
}

// ---------------------------------------------------------------- modo serviço

const wchar_t* const SERVICE = L"InterfaceLinux";
SERVICE_STATUS_HANDLE serviceHandle = nullptr; // NOLINT
HANDLE serviceStop = nullptr; // NOLINT
std::wstring serviceUser; // NOLINT
std::wstring serviceTarget; // NOLINT

void reportService(DWORD state) {
	SERVICE_STATUS status = {};
	status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
	status.dwCurrentState = state;
	status.dwControlsAccepted = state == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_SESSIONCHANGE : 0;
	SetServiceStatus(serviceHandle, &status);
}

// Lança o vigia na sessão dada, com a credencial de quem está nela, se for o usuário da instalação.
void launchInSession(DWORD session) {
	HANDLE token = nullptr;
	if (WTSQueryUserToken(session, &token) == 0) return; // ninguém logado nessa sessão

	auto match = false;
	DWORD size = 0;
	GetTokenInformation(token, TokenUser, nullptr, 0, &size);
	std::vector<BYTE> buffer(size);
	if (size != 0 && GetTokenInformation(token, TokenUser, buffer.data(), size, &size) != 0) {
		wchar_t name[256];
		wchar_t domain[256];
		DWORD nameSize = 256;
		DWORD domainSize = 256;
		SID_NAME_USE use = SidTypeUnknown;
		auto* user = reinterpret_cast<TOKEN_USER*>(buffer.data()); // NOLINT
		if (LookupAccountSidW(nullptr, user->User.Sid, name, &nameSize, domain, &domainSize, &use) != 0) {
			match = _wcsicmp((std::wstring(domain) + L"\\" + name).c_str(), serviceUser.c_str()) == 0;
		}
	}

	if (match) {
		LPVOID environment = nullptr;
		CreateEnvironmentBlock(&environment, token, FALSE);

		STARTUPINFOW startup = {};
		startup.cb = sizeof startup;
		wchar_t desktop[] = L"winsta0\\default";
		startup.lpDesktop = desktop;

		auto dir = serviceTarget.substr(0, serviceTarget.find_last_of(L'\\'));
		auto command = L"\"" + serviceTarget + L"\"";
		PROCESS_INFORMATION info = {};
		if (CreateProcessAsUserW(token, serviceTarget.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT, environment, dir.c_str(), &startup, &info) != 0) {
			CloseHandle(info.hThread);
			CloseHandle(info.hProcess);
		}
		if (environment != nullptr) DestroyEnvironmentBlock(environment);
	}

	CloseHandle(token);
}

DWORD WINAPI serviceControl(DWORD control, DWORD type, LPVOID data, LPVOID /*context*/) {
	if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
		reportService(SERVICE_STOP_PENDING);
		SetEvent(serviceStop);
	} else if (control == SERVICE_CONTROL_SESSIONCHANGE && type == WTS_SESSION_LOGON && data != nullptr) {
		launchInSession(static_cast<WTSSESSION_NOTIFICATION*>(data)->dwSessionId);
	}
	return NO_ERROR;
}

void WINAPI serviceMain(DWORD /*argc*/, LPWSTR* /*argv*/) {
	serviceHandle = RegisterServiceCtrlHandlerExW(SERVICE, serviceControl, nullptr);
	if (serviceHandle == nullptr) return;

	serviceStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	reportService(SERVICE_RUNNING);

	// Quem já estava logado quando o serviço subiu (login automático mais rápido que o serviço, ou
	// o serviço instalado agora): o aviso de login já passou.
	PWTS_SESSION_INFOW sessions = nullptr;
	DWORD count = 0;
	if (WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &sessions, &count) != 0) {
		for (DWORD i = 0; i < count; i++) {
			if (sessions[i].State == WTSActive) launchInSession(sessions[i].SessionId);
		}
		WTSFreeMemory(sessions);
	}

	WaitForSingleObject(serviceStop, INFINITE);
	reportService(SERVICE_STOPPED);
}

int runService(const std::wstring& user, const std::wstring& target) {
	serviceUser = user;
	serviceTarget = target;
	wchar_t name[] = L"InterfaceLinux";
	const SERVICE_TABLE_ENTRYW table[] = {{name, serviceMain}, {nullptr, nullptr}};
	return StartServiceCtrlDispatcherW(table) != 0 ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR commandLine, int /*show*/) {
	{
		auto count = 0;
		auto** args = CommandLineToArgvW(GetCommandLineW(), &count);
		if (args != nullptr && count >= 4 && wcscmp(args[1], L"--servico") == 0) return runService(args[2], args[3]);
	}

	auto dir = exeDir();

	// A cópia chamada desligar.exe só desliga: assim "Ligar" e "Desligar" são dois programas no
	// menu Iniciar (dois atalhos para o mesmo executável o Windows mostra como um só).
	wchar_t self[MAX_PATH];
	std::wstring name(self, GetModuleFileNameW(nullptr, self, MAX_PATH));
	name = name.substr(name.find_last_of(L'\\') + 1);
	if (wcsstr(commandLine, L"--parar") != nullptr || _wcsnicmp(name.c_str(), L"desligar", 8) == 0) return stopRunning(dir);

	auto* running = CreateMutexW(nullptr, TRUE, RUNNING);
	if (running == nullptr || GetLastError() == ERROR_ALREADY_EXISTS) return 0;

	auto* stop = CreateEventW(nullptr, TRUE, FALSE, STOP);
	auto shell = dir + L"\\quickshell.exe";
	if (stop == nullptr || !exists(shell)) return 1;

	// O komorebi faz as áreas de trabalho e o lado a lado. Se já estava rodando, não é nosso.
	auto komorebi = komorebic();
	auto startedKomorebi = false;
	if (!komorebi.empty() && !processRunning(L"komorebi.exe")) {
		// Sem esperar: o komorebi leva uns 10 s para ficar pronto, e a shell sobe enquanto isso
		// (ela relê o estado dele até ele responder).
		if (auto* process = run(L"\"" + komorebi + L"\" start", dir)) {
			CloseHandle(process);
			startedKomorebi = true;
		}
	}

	// A shell chama comandos com nome de Linux (bin/) e o komorebic.
	{
		std::wstring path(32767, L'\0');
		path.resize(GetEnvironmentVariableW(L"PATH", path.data(), 32767));
		auto extra = dir + L"\\bin;";
		if (!komorebi.empty()) extra += komorebi.substr(0, komorebi.find_last_of(L'\\')) + L";";
		SetEnvironmentVariableW(L"PATH", (extra + path).c_str());
	}

	// O vidro (desfoque) dos painéis: "vidro" em ii\\windows\\aparencia.json pode ser "sempre" ou
	// "nunca"; sem isso a shell decide sozinha (só com placa de vídeo). Vai por variável de ambiente
	// porque a decisão é tomada antes de a shell ler qualquer arquivo dela.
	{
		std::string text;
		auto* file = CreateFileW((dir + L"\\ii\\windows\\aparencia.json").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
		if (file != INVALID_HANDLE_VALUE) {
			char buffer[4096];
			DWORD read = 0;
			if (ReadFile(file, buffer, sizeof buffer, &read, nullptr) != 0) text.assign(buffer, read);
			CloseHandle(file);
		}
		if (text.find("\"vidro\":\"sempre\"") != std::string::npos) SetEnvironmentVariableW(L"QS_WIN_VIDRO", L"sempre");
		else if (text.find("\"vidro\":\"nunca\"") != std::string::npos) SetEnvironmentVariableW(L"QS_WIN_VIDRO", L"nunca");
	}

	auto logDir = localAppData() + L"\\quickshell";
	CreateDirectoryW(logDir.c_str(), nullptr);
	auto logFile = logDir + L"\\registro.txt";
	auto previousLog = logDir + L"\\registro-anterior.txt";

	RegisterHotKey(nullptr, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_BACK);

	std::vector<DWORD> crashes;
	auto gaveUp = false;

	for (auto stopping = false; !stopping;) {
		MoveFileExW(logFile.c_str(), previousLog.c_str(), MOVEFILE_REPLACE_EXISTING);

		SECURITY_ATTRIBUTES inherit = {sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
		auto* log = CreateFileW(logFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (log == INVALID_HANDLE_VALUE) log = nullptr;

		auto* process = run(L"\"" + shell + L"\" -p \"" + dir + L"\\ii\"", dir, log);
		if (log != nullptr) CloseHandle(log);
		if (process == nullptr) break;

		// Espera a shell sair, o pedido de parar ou o atalho de emergência.
		auto exited = false;
		while (!exited && !stopping) {
			HANDLE handles[2] = {process, stop};
			auto result = MsgWaitForMultipleObjects(2, handles, FALSE, INFINITE, QS_ALLINPUT);

			if (result == WAIT_OBJECT_0) exited = true;
			else if (result == WAIT_OBJECT_0 + 1) stopping = true;
			else {
				MSG message;
				while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0) {
					if (message.message == WM_HOTKEY) stopping = true;
				}
			}
		}

		DWORD code = 0;
		if (stopping) {
			TerminateProcess(process, 0);
			WaitForSingleObject(process, 5000);
		} else {
			GetExitCodeProcess(process, &code);
		}
		CloseHandle(process);

		// Em qualquer saída a barra de tarefas volta; se a shell religar, ela a esconde de novo.
		killAll(processesUnder(dir + L"\\bin\\"));
		showTaskbar();

		if (stopping || code == 0) break; // pedido de parar, ou a shell saiu por conta própria

		auto now = GetTickCount();
		crashes.push_back(now);
		while (!crashes.empty() && now - crashes.front() > 60000) crashes.erase(crashes.begin());
		if (crashes.size() >= 3) {
			gaveUp = true;
			break;
		}

		Sleep(1500);
	}

	UnregisterHotKey(nullptr, 1);

	if (startedKomorebi) {
		if (auto* process = run(L"\"" + komorebi + L"\" stop", dir)) {
			WaitForSingleObject(process, 15000);
			CloseHandle(process);
		}
	}

	cleanup(dir);
	ReleaseMutex(running);
	CloseHandle(running);

	if (gaveUp) {
		auto text = L"A interface caiu 3 vezes em um minuto e foi desligada. O Windows voltou ao normal.\n\nRegistro da última tentativa:\n" + logFile;
		MessageBoxW(nullptr, text.c_str(), L"Interface Linux", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
	}

	return 0;
}
