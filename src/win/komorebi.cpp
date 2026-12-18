#include "komorebi.hpp"

// clang-format off
#include <winsock2.h>
#include <windows.h>
#include <afunix.h>
// clang-format on

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include <qbytearray.h>
#include <qcoreapplication.h>
#include <qdebug.h>
#include <qdir.h>
#include <qfile.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qjsonvalue.h>
#include <qlist.h>
#include <qmetaobject.h>
#include <qpointer.h>
#include <qstring.h>
#include <qvariant.h>

#include "desktop.hpp"

namespace {

const char* const SUBSCRIBER = "quickshell-ii.sock";

QList<QPointer<WinKomorebi>> listeners; // NOLINT  (thread da interface)
QString latestState; // NOLINT              (thread da interface)
bool isAvailable = false; // NOLINT         (thread da interface)

std::mutex queueMutex; // NOLINT
std::condition_variable queueSignal; // NOLINT
std::deque<QByteArray> queue; // NOLINT  comandos por mandar; vazio = "peça o estado"
std::atomic<bool> started = false; // NOLINT

QString dataDir() { return QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath("komorebi"); }

bool fillAddress(sockaddr_un& address, const QString& path) {
	auto bytes = QDir::toNativeSeparators(path).toUtf8();
	if (bytes.size() >= static_cast<qsizetype>(sizeof(address.sun_path))) return false; // caminho longo demais
	address = {};
	address.sun_family = AF_UNIX;
	memcpy(address.sun_path, bytes.constData(), static_cast<size_t>(bytes.size()));
	return true;
}

// Manda `message` ao komorebi. Com `reply`, espera a resposta (uma consulta).
bool talk(const QByteArray& message, QByteArray* reply) {
	sockaddr_un address;
	if (!fillAddress(address, QDir(dataDir()).filePath("komorebi.sock"))) return false;

	auto sock = socket(AF_UNIX, SOCK_STREAM, 0);
	if (sock == INVALID_SOCKET) return false;

	DWORD timeout = 1500;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout); // NOLINT
	setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout); // NOLINT

	auto ok = connect(sock, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0; // NOLINT
	if (ok) ok = send(sock, message.constData(), static_cast<int>(message.size()), 0) == message.size();

	// O komorebi lê linha a linha e só vê a última quando o envio é encerrado.
	if (ok) shutdown(sock, SD_SEND);

	if (ok && reply != nullptr) {
		char buffer[16384];
		for (;;) {
			auto count = recv(sock, buffer, sizeof buffer, 0);
			if (count <= 0) break;
			reply->append(buffer, count);
		}
		ok = !reply->isEmpty();
	}

	closesocket(sock);
	return ok;
}

// Na thread da interface: guarda o estado e avisa quem escuta, só se mudou.
void deliver(const QByteArray& json) {
	auto document = QJsonDocument::fromJson(json);
	if (!document.isObject()) return;

	// Um aviso é { event, state }; a resposta a uma consulta é o estado puro.
	auto object = document.object();
	auto state = object.contains("state") ? object.value("state").toObject() : object;
	if (!state.contains("monitors")) return;

	auto text = QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact));
	QMetaObject::invokeMethod(qApp, [text] {
		if (text == latestState) return;
		latestState = text;
		for (const auto& listener: listeners) {
			if (listener) emit listener->stateChanged();
		}
	});
}

void setAvailable(bool available) {
	QMetaObject::invokeMethod(qApp, [available] {
		if (available == isAvailable) return;
		isAvailable = available;
		if (!available) latestState.clear();
		for (const auto& listener: listeners) {
			if (listener) emit listener->availableChanged();
		}
	});
}

// O komorebi abre uma conexão por aviso, escreve o JSON inteiro e fecha.
void listenLoop() {
	auto path = QDir(dataDir()).filePath(SUBSCRIBER);
	sockaddr_un address;
	if (!fillAddress(address, path)) return;

	for (;;) {
		QFile::remove(path);
		auto server = socket(AF_UNIX, SOCK_STREAM, 0);
		if (server == INVALID_SOCKET
		    || bind(server, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0 // NOLINT
		    || listen(server, 16) != 0)
		{
			if (server != INVALID_SOCKET) closesocket(server);
			Sleep(5000); // a pasta do komorebi ainda não existe: ele nunca rodou
			continue;
		}

		for (;;) {
			auto client = accept(server, nullptr, nullptr);
			if (client == INVALID_SOCKET) break;

			DWORD timeout = 1500;
			setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout); // NOLINT

			QByteArray data;
			char buffer[16384];
			for (;;) {
				auto count = recv(client, buffer, sizeof buffer, 0);
				if (count <= 0) break;
				data.append(buffer, count);
			}
			closesocket(client);
			if (!data.isEmpty()) deliver(data);
		}

		closesocket(server);
	}
}

// Manda os comandos em ordem e mantém a inscrição: o komorebi a esquece quando reinicia, então ela
// é refeita a cada 10 s (inscrever-se de novo não custa nada e ainda devolve o estado).
void sendLoop() {
	auto subscribe = QJsonDocument(QJsonObject {
	    {"type", "AddSubscriberSocketWithOptions"},
	    {"content", QJsonArray {SUBSCRIBER, QJsonObject {{"filter_state_changes", true}}}},
	}).toJson(QJsonDocument::Compact);
	const QByteArray query = R"({"type":"State"})";

	auto connected = false;

	for (;;) {
		std::deque<QByteArray> pending;
		{
			std::unique_lock lock(queueMutex);
			queueSignal.wait_for(lock, std::chrono::seconds(connected ? 10 : 3), [] { return !queue.empty(); });
			pending.swap(queue);
		}

		if (pending.empty() || !connected) {
			auto ok = talk(subscribe, nullptr);
			if (ok && !connected) {
				QByteArray reply;
				if (talk(query, &reply)) deliver(reply);
			}
			connected = ok;
			setAvailable(ok);
			if (!ok) continue;
		}

		for (const auto& message: pending) {
			if (message.isEmpty()) {
				QByteArray reply;
				if (talk(query, &reply)) deliver(reply);
			} else if (!talk(message, nullptr)) {
				connected = false;
				setAvailable(false);
				break;
			}
		}
	}
}

void start() {
	if (started.exchange(true)) return;

	WSADATA data;
	WSAStartup(MAKEWORD(2, 2), &data);
	std::thread(listenLoop).detach();
	std::thread(sendLoop).detach();
}

void enqueue(const QByteArray& message) {
	{
		const std::lock_guard lock(queueMutex);
		queue.push_back(message);
	}
	queueSignal.notify_one();
}

} // namespace

WinKomorebi::WinKomorebi(QObject* parent): QObject(parent) {
	listeners.append(this);
	// Só a shell principal: a janela de Configurações é outra instância e tomaria a inscrição.
	if (WinDesktop::primary()) start();
}

WinKomorebi::~WinKomorebi() {
	listeners.removeIf([this](const QPointer<WinKomorebi>& p) { return p.isNull() || p.data() == this; });
}

bool WinKomorebi::available() const { return isAvailable; } // NOLINT
QString WinKomorebi::state() const { return latestState; } // NOLINT

void WinKomorebi::send(const QString& type, const QVariant& content) { // NOLINT
	QJsonObject message {{"type", type}};
	if (content.isValid() && !content.isNull()) message.insert("content", QJsonValue::fromVariant(content));
	enqueue(QJsonDocument(message).toJson(QJsonDocument::Compact));
}

void WinKomorebi::refresh() { enqueue({}); } // NOLINT
