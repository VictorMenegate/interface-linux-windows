// "nmcli" para o Windows: responde, com as APIs do Windows (WLAN, adaptadores, Network List
// Manager), exatamente os comandos que o serviço de rede da shell executa, no mesmo formato de
// saída do nmcli de verdade. Assim services/Network.qml roda sem mudança.
//
// Comandos atendidos (os únicos que a shell usa):
//   nmcli monitor
//   nmcli -t -f TYPE,STATE d status
//   nmcli -t -f CONNECTIVITY g
//   nmcli -t -f NAME c show --active
//   nmcli -f IN-USE,SIGNAL,SSID device wifi
//   nmcli -g ACTIVE,SIGNAL,FREQ,SSID,BSSID,SECURITY d w
//   nmcli dev wifi list --rescan yes
//   nmcli radio wifi [on|off]
//   nmcli dev wifi connect <ssid>
//   nmcli connection down <ssid>
//   nmcli connection modify <ssid> wifi-sec.psk <senha>
//
// Programa à parte e sem Qt de propósito: a shell o chama várias vezes por minuto.

// clang-format off
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netlistmgr.h>
#include <shellapi.h>
#include <wlanapi.h>
// clang-format on

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include <fcntl.h>
#include <io.h>

namespace {

const GUID CLSID_Nlm = {0xdcb00c01, 0x570f, 0x4a9b, {0x8d, 0x69, 0x19, 0x9f, 0xdb, 0xa5, 0x72, 0x3b}};
const GUID IID_Nlm = {0xdcb00000, 0x570f, 0x4a9b, {0x8d, 0x69, 0x19, 0x9f, 0xdb, 0xa5, 0x72, 0x3b}};

std::string utf8(const wchar_t* text) {
	if (text == nullptr) return {};
	auto size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (size <= 1) return {};
	std::string out(static_cast<size_t>(size - 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
	return out;
}

std::wstring wide(const std::string& text) {
	auto size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
	if (size <= 1) return {};
	std::wstring out(static_cast<size_t>(size - 1), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
	return out;
}

std::string ssidText(const DOT11_SSID& ssid) {
	return {reinterpret_cast<const char*>(ssid.ucSSID), ssid.uSSIDLength}; // NOLINT
}

std::string bssidText(const UCHAR* mac) {
	char buffer[24];
	snprintf(buffer, sizeof buffer, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	return buffer;
}

// Nome que o nmcli daria à segurança, pelo algoritmo de autenticação do Windows. Vazio = aberta.
std::string securityName(int auth, int cipher) {
	switch (auth) {
	case 1: return cipher == 0 ? "" : "WEP"; // 802.11 aberta
	case 2: return "WEP";
	case 3: return "WPA1 802.1X";
	case 4: return "WPA1";
	case 6: return "WPA2 802.1X";
	case 7: return "WPA2";
	case 8:
	case 11: return "WPA3 802.1X";
	case 9: return "WPA3";
	case 10: return "OWE";
	default: return "";
	}
}

struct Wlan {
	HANDLE handle = nullptr;
	GUID guid {};
	bool present = false;
	WLAN_INTERFACE_STATE state = wlan_interface_state_not_ready;
};

Wlan openWlan() {
	Wlan wlan;
	DWORD version = 0;
	if (WlanOpenHandle(2, nullptr, &version, &wlan.handle) != ERROR_SUCCESS) {
		wlan.handle = nullptr;
		return wlan;
	}

	PWLAN_INTERFACE_INFO_LIST list = nullptr;
	if (WlanEnumInterfaces(wlan.handle, nullptr, &list) == ERROR_SUCCESS && list != nullptr) {
		if (list->dwNumberOfItems > 0) {
			wlan.present = true;
			wlan.guid = list->InterfaceInfo[0].InterfaceGuid;
			wlan.state = list->InterfaceInfo[0].isState;
		}
		WlanFreeMemory(list);
	}

	return wlan;
}

bool radioOn(const Wlan& wlan) {
	if (!wlan.present) return false;

	DWORD size = 0;
	PWLAN_RADIO_STATE state = nullptr;
	auto on = false;
	if (WlanQueryInterface(wlan.handle, &wlan.guid, wlan_intf_opcode_radio_state, nullptr, &size, reinterpret_cast<PVOID*>(&state), nullptr) == ERROR_SUCCESS && state != nullptr) { // NOLINT
		for (DWORD i = 0; i < state->dwNumberOfPhys; i++) {
			if (state->PhyRadioState[i].dot11SoftwareRadioState == dot11_radio_state_on
			    && state->PhyRadioState[i].dot11HardwareRadioState == dot11_radio_state_on)
				on = true;
		}
		WlanFreeMemory(state);
	}

	return on;
}

void setRadio(const Wlan& wlan, bool on) {
	if (!wlan.present) return;

	DWORD size = 0;
	PWLAN_RADIO_STATE state = nullptr;
	if (WlanQueryInterface(wlan.handle, &wlan.guid, wlan_intf_opcode_radio_state, nullptr, &size, reinterpret_cast<PVOID*>(&state), nullptr) != ERROR_SUCCESS || state == nullptr) return; // NOLINT

	for (DWORD i = 0; i < state->dwNumberOfPhys; i++) {
		WLAN_PHY_RADIO_STATE phy = state->PhyRadioState[i];
		phy.dot11SoftwareRadioState = on ? dot11_radio_state_on : dot11_radio_state_off;
		WlanSetInterface(wlan.handle, &wlan.guid, wlan_intf_opcode_radio_state, sizeof phy, &phy, nullptr);
	}

	WlanFreeMemory(state);
}

struct Current {
	bool connected = false;
	std::string ssid;
	std::string bssid;
	std::string profile;
	int signal = 0;
};

Current currentConnection(const Wlan& wlan) {
	Current current;
	if (!wlan.present || wlan.state != wlan_interface_state_connected) return current;

	DWORD size = 0;
	PWLAN_CONNECTION_ATTRIBUTES attributes = nullptr;
	if (WlanQueryInterface(wlan.handle, &wlan.guid, wlan_intf_opcode_current_connection, nullptr, &size, reinterpret_cast<PVOID*>(&attributes), nullptr) == ERROR_SUCCESS && attributes != nullptr) { // NOLINT
		current.connected = true;
		current.ssid = ssidText(attributes->wlanAssociationAttributes.dot11Ssid);
		current.bssid = bssidText(attributes->wlanAssociationAttributes.dot11Bssid);
		current.profile = utf8(attributes->strProfileName);
		current.signal = static_cast<int>(attributes->wlanAssociationAttributes.wlanSignalQuality);
		WlanFreeMemory(attributes);
	}

	return current;
}

struct Network {
	bool active = false;
	int signal = 0;
	int frequency = 0;
	std::string ssid;
	std::string bssid;
	std::string security;
};

// Segurança de cada rede visível, por SSID (o Windows só a informa na lista "por rede").
std::map<std::string, std::string> securities(const Wlan& wlan) {
	std::map<std::string, std::string> result;
	if (!wlan.present) return result;

	PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
	if (WlanGetAvailableNetworkList(wlan.handle, &wlan.guid, 0, nullptr, &list) == ERROR_SUCCESS && list != nullptr) {
		for (DWORD i = 0; i < list->dwNumberOfItems; i++) {
			const auto& item = list->Network[i];
			result[ssidText(item.dot11Ssid)] = securityName(static_cast<int>(item.dot11DefaultAuthAlgorithm), static_cast<int>(item.dot11DefaultCipherAlgorithm));
		}
		WlanFreeMemory(list);
	}

	return result;
}

std::vector<Network> networks(const Wlan& wlan) {
	std::vector<Network> result;
	if (!wlan.present) return result;

	auto current = currentConnection(wlan);
	auto security = securities(wlan);

	PWLAN_BSS_LIST list = nullptr;
	if (WlanGetNetworkBssList(wlan.handle, &wlan.guid, nullptr, dot11_BSS_type_any, FALSE, nullptr, &list) == ERROR_SUCCESS && list != nullptr) {
		for (DWORD i = 0; i < list->dwNumberOfItems; i++) {
			const auto& item = list->wlanBssEntries[i];
			Network network;
			network.ssid = ssidText(item.dot11Ssid);
			if (network.ssid.empty()) continue;
			network.bssid = bssidText(item.dot11Bssid);
			network.signal = static_cast<int>(item.uLinkQuality);
			network.frequency = static_cast<int>(item.ulChCenterFrequency / 1000);
			network.active = current.connected && network.ssid == current.ssid;
			auto found = security.find(network.ssid);
			if (found != security.end()) network.security = found->second;
			else if ((item.usCapabilityInformation & 0x10) != 0) network.security = "WPA2";
			result.push_back(network);
		}
		WlanFreeMemory(list);
	}

	return result;
}

struct Wired {
	bool connected = false;
	bool present = false;
	std::string name;
};

// Cabo: adaptador Ethernet ligado E com gateway. Sem o gateway, os adaptadores virtuais do
// Hyper-V/WSL (sempre "ligados") passariam por rede cabeada.
Wired wired() {
	Wired result;
	ULONG size = 16 * 1024;
	std::vector<unsigned char> buffer(size);
	const ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;

	auto status = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size); // NOLINT
	if (status == ERROR_BUFFER_OVERFLOW) {
		buffer.resize(size);
		status = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size); // NOLINT
	}
	if (status != ERROR_SUCCESS) return result;

	for (auto* adapter = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()); adapter != nullptr; adapter = adapter->Next) { // NOLINT
		if (adapter->IfType != IF_TYPE_ETHERNET_CSMACD) continue;
		if (adapter->OperStatus == IfOperStatusUp && adapter->FirstGatewayAddress != nullptr) {
			result.connected = true;
			result.present = true;
			result.name = utf8(adapter->FriendlyName);
			return result;
		}
		if (adapter->OperStatus != IfOperStatusUp) result.present = true;
	}

	return result;
}

// "full", "limited" ou "none", como o `nmcli -f CONNECTIVITY g`.
const char* connectivity() {
	const char* result = "none";
	if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return result;

	INetworkListManager* manager = nullptr;
	if (SUCCEEDED(CoCreateInstance(CLSID_Nlm, nullptr, CLSCTX_ALL, IID_Nlm, reinterpret_cast<void**>(&manager))) && manager != nullptr) { // NOLINT
		NLM_CONNECTIVITY value = NLM_CONNECTIVITY_DISCONNECTED;
		if (SUCCEEDED(manager->GetConnectivity(&value))) {
			if ((value & (NLM_CONNECTIVITY_IPV4_INTERNET | NLM_CONNECTIVITY_IPV6_INTERNET)) != 0) result = "full";
			else if (value != NLM_CONNECTIVITY_DISCONNECTED) result = "limited";
		}
		manager->Release();
	}

	CoUninitialize();
	return result;
}

void printStatus(const Wlan& wlan) {
	auto cable = wired();
	if (cable.connected) puts("ethernet:connected");
	// "unavailable" e não "disconnected": a shell procura "connected" dentro da linha.
	else if (cable.present) puts("ethernet:unavailable");

	if (wlan.present) {
		if (!radioOn(wlan)) puts("wifi:unavailable");
		else if (wlan.state == wlan_interface_state_connected) puts("wifi:connected");
		else if (wlan.state == wlan_interface_state_associating || wlan.state == wlan_interface_state_authenticating) puts("wifi:connecting (configuring)");
		else puts("wifi:disconnected");
	}

	puts("loopback:connected (externally)");
}

void printTable(const Wlan& wlan) {
	puts("IN-USE  SIGNAL  SSID");
	for (const auto& network: networks(wlan)) {
		printf("%-6s  %-6d  %s\n", network.active ? "*" : "", network.signal, network.ssid.c_str());
	}
}

std::string escaped(const std::string& text) {
	std::string out;
	for (auto c: text) {
		if (c == ':' || c == '\\') out += '\\';
		out += c;
	}
	return out;
}

void printTerse(const Wlan& wlan) {
	for (const auto& network: networks(wlan)) {
		printf("%s:%d:%d MHz:%s:%s:%s\n", network.active ? "yes" : "no", network.signal, network.frequency, escaped(network.ssid).c_str(), escaped(network.bssid).c_str(), network.security.c_str());
	}
}

std::wstring xmlEscaped(const std::wstring& text) {
	std::wstring out;
	for (auto c: text) {
		if (c == L'&') out += L"&amp;";
		else if (c == L'<') out += L"&lt;";
		else if (c == L'>') out += L"&gt;";
		else if (c == L'"') out += L"&quot;";
		else if (c == L'\'') out += L"&apos;";
		else out += c;
	}
	return out;
}

// Grava o perfil da rede (o Windows só conecta a uma rede que tenha perfil). Sem senha = aberta.
bool saveProfile(const Wlan& wlan, const std::string& ssid, const std::string& password) {
	auto name = xmlEscaped(wide(ssid));
	auto security = securities(wlan);
	auto kind = security.count(ssid) != 0 ? security[ssid] : std::string("WPA2");

	std::wstring auth = L"WPA2PSK";
	std::wstring cipher = L"AES";
	if (kind == "WPA3") auth = L"WPA3SAE";
	else if (kind == "WPA1") {
		auth = L"WPAPSK";
		cipher = L"TKIP";
	}

	std::wstring xml = L"<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">";
	xml += L"<name>" + name + L"</name><SSIDConfig><SSID><name>" + name + L"</name></SSID></SSIDConfig>";
	xml += L"<connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security>";
	if (password.empty()) {
		xml += L"<authEncryption><authentication>open</authentication><encryption>none</encryption><useOneX>false</useOneX></authEncryption>";
	} else {
		xml += L"<authEncryption><authentication>" + auth + L"</authentication><encryption>" + cipher + L"</encryption><useOneX>false</useOneX></authEncryption>";
		xml += L"<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>" + xmlEscaped(wide(password)) + L"</keyMaterial></sharedKey>";
	}
	xml += L"</security></MSM></WLANProfile>";

	DWORD reason = 0;
	return WlanSetProfile(wlan.handle, &wlan.guid, 0, xml.c_str(), nullptr, TRUE, nullptr, &reason) == ERROR_SUCCESS;
}

struct Attempt {
	HANDLE done = nullptr;
	bool ok = false;
};

void WINAPI onWlanEvent(PWLAN_NOTIFICATION_DATA data, PVOID context) {
	auto* attempt = static_cast<Attempt*>(context);
	if (data == nullptr || data->NotificationSource != WLAN_NOTIFICATION_SOURCE_ACM) return;
	if (data->NotificationCode != wlan_notification_acm_connection_complete) return;

	auto* info = static_cast<PWLAN_CONNECTION_NOTIFICATION_DATA>(data->pData);
	attempt->ok = info != nullptr && info->wlanReasonCode == WLAN_REASON_CODE_SUCCESS;
	SetEvent(attempt->done);
}

int connectTo(const Wlan& wlan, const std::string& ssid) {
	if (!wlan.present) {
		fputs("Error: No Wi-Fi device found.\n", stderr);
		return 10;
	}

	auto name = wide(ssid);
	LPWSTR existing = nullptr;
	auto hasProfile = WlanGetProfile(wlan.handle, &wlan.guid, name.c_str(), nullptr, &existing, nullptr, nullptr) == ERROR_SUCCESS;
	if (existing != nullptr) WlanFreeMemory(existing);

	if (!hasProfile) {
		auto security = securities(wlan);
		auto open = security.count(ssid) != 0 && security[ssid].empty();
		if (!open || !saveProfile(wlan, ssid, "")) {
			// A shell procura este texto para pedir a senha.
			fputs("Error: Connection activation failed: Secrets were required, but not provided.\n", stderr);
			return 4;
		}
	}

	Attempt attempt;
	attempt.done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	WlanRegisterNotification(wlan.handle, WLAN_NOTIFICATION_SOURCE_ACM, TRUE, onWlanEvent, &attempt, nullptr, nullptr);

	WLAN_CONNECTION_PARAMETERS parameters {};
	parameters.wlanConnectionMode = wlan_connection_mode_profile;
	parameters.strProfile = name.c_str();
	parameters.dot11BssType = dot11_BSS_type_infrastructure;

	if (WlanConnect(wlan.handle, &wlan.guid, &parameters, nullptr) != ERROR_SUCCESS) {
		fputs("Error: Connection activation failed.\n", stderr);
		return 4;
	}

	WaitForSingleObject(attempt.done, 20000);
	WlanRegisterNotification(wlan.handle, WLAN_NOTIFICATION_SOURCE_NONE, TRUE, nullptr, nullptr, nullptr, nullptr);

	if (!attempt.ok) {
		fputs("Error: Connection activation failed: Secrets were required, but not provided.\n", stderr);
		return 4;
	}

	puts("Device 'wlan0' successfully activated.");
	return 0;
}

HANDLE changed = nullptr; // NOLINT

void WINAPI onAnyWlanEvent(PWLAN_NOTIFICATION_DATA /*data*/, PVOID /*context*/) { SetEvent(changed); }

// Uma linha a cada mudança de rede (a shell relê o estado a cada linha). Sai quando a shell some:
// a escrita no cano fechado falha.
int monitor(const Wlan& wlan) {
	changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (wlan.handle != nullptr) {
		WlanRegisterNotification(wlan.handle, WLAN_NOTIFICATION_SOURCE_ACM | WLAN_NOTIFICATION_SOURCE_MSM, TRUE, onAnyWlanEvent, nullptr, nullptr, nullptr);
	}

	OVERLAPPED overlapped {};
	overlapped.hEvent = changed;

	for (;;) {
		HANDLE handle = nullptr;
		NotifyAddrChange(&handle, &overlapped);
		// Sem mudança, relê a cada minuto: a força do sinal não gera aviso de endereço.
		auto result = WaitForSingleObject(changed, 60000);
		CancelIPChangeNotify(&overlapped);
		if (result == WAIT_OBJECT_0) Sleep(1500); // deixa a rede assentar e junta avisos em rajada
		ResetEvent(changed);

		if (fputs("Connectivity changed\n", stdout) < 0 || fflush(stdout) != 0) return 0;
	}
}

bool has(const std::vector<std::string>& args, const char* value) {
	for (const auto& arg: args) {
		if (arg == value) return true;
	}
	return false;
}

std::string after(const std::vector<std::string>& args, const char* value) {
	for (size_t i = 0; i + 1 < args.size(); i++) {
		if (args[i] == value) return args[i + 1];
	}
	return {};
}

} // namespace

int main() {
	_setmode(_fileno(stdout), _O_BINARY);
	_setmode(_fileno(stderr), _O_BINARY);

	std::vector<std::string> args;
	auto count = 0;
	auto** raw = CommandLineToArgvW(GetCommandLineW(), &count);
	for (auto i = 1; raw != nullptr && i < count; i++) args.push_back(utf8(raw[i]));

	auto wlan = openWlan();
	auto fields = after(args, "-f");
	if (fields.empty()) fields = after(args, "-g");

	if (has(args, "monitor")) return monitor(wlan);

	if (has(args, "radio")) {
		if (has(args, "on")) setRadio(wlan, true);
		else if (has(args, "off")) setRadio(wlan, false);
		else puts(radioOn(wlan) ? "enabled" : "disabled");
		return 0;
	}

	if (has(args, "connect")) return connectTo(wlan, after(args, "connect"));

	if (has(args, "modify")) {
		auto ssid = after(args, "modify");
		auto password = after(args, "wifi-sec.psk");
		if (!wlan.present || ssid.empty() || !saveProfile(wlan, ssid, password)) {
			fputs("Error: failed to modify connection.\n", stderr);
			return 1;
		}
		return 0;
	}

	if (has(args, "down")) {
		if (wlan.present) WlanDisconnect(wlan.handle, &wlan.guid, nullptr);
		puts("Connection successfully deactivated.");
		return 0;
	}

	if (fields == "TYPE,STATE") {
		printStatus(wlan);
		return 0;
	}

	if (fields == "CONNECTIVITY") {
		puts(connectivity());
		return 0;
	}

	if (fields == "NAME") {
		auto cable = wired();
		auto current = currentConnection(wlan);
		if (cable.connected) puts(cable.name.c_str());
		if (current.connected) puts(current.profile.empty() ? current.ssid.c_str() : current.profile.c_str());
		return 0;
	}

	if (has(args, "--rescan")) {
		if (wlan.present) {
			WlanScan(wlan.handle, &wlan.guid, nullptr, nullptr, nullptr);
			Sleep(4000);
		}
		printTable(wlan);
		return 0;
	}

	if (fields == "IN-USE,SIGNAL,SSID") {
		printTable(wlan);
		return 0;
	}

	if (fields == "ACTIVE,SIGNAL,FREQ,SSID,BSSID,SECURITY") {
		printTerse(wlan);
		return 0;
	}

	fputs("nmcli (Windows): comando sem resposta nesta versão\n", stderr);
	return 2;
}
