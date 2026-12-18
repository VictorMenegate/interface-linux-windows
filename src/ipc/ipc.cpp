#include "ipc.hpp"
#include <functional>
#include <variant>

#include <qbuffer.h>
#include <qcoreapplication.h>
#include <qlocalserver.h>
#include <qlocalsocket.h>
#include <qlogging.h>
#include <qloggingcategory.h>
#include <qobject.h>

#include "../core/generation.hpp"
#include "../core/logcat.hpp"
#include "../core/paths.hpp"
#include <qsystemdetection.h>
#ifdef Q_OS_WIN
#include "../core/winplatform.hpp"
#endif
#include <qtimer.h>
#include "ipccommand.hpp"

namespace qs::ipc {

QS_LOGGING_CATEGORY(logIpc, "quickshell.ipc", QtWarningMsg);

IpcServer::IpcServer(const QString& socketPath) {
	QObject::connect(&this->server, &QLocalServer::newConnection, this, &IpcServer::onNewConnection);

#ifdef Q_OS_WIN
	auto path = qs::win::pipeName(socketPath);
#else
	const auto& path = socketPath;
#endif

	QLocalServer::removeServer(path);

	if (!this->server.listen(path)) {
		qCCritical(logIpc) << "Failed to start IPC server on path" << path;
		return;
	}

	qCInfo(logIpc) << "Started IPC server on path" << path;
}

void IpcServer::start() {
	if (auto* run = QsPaths::instance()->instanceRunDir()) {
		auto path = run->filePath("ipc.sock");
		new IpcServer(path);
	} else {
		qCCritical(
		    logIpc
		) << "Could not start IPC server as the instance runtime path could not be created.";
	}
}

void IpcServer::onNewConnection() {
	while (auto* connection = this->server.nextPendingConnection()) {
		new IpcServerConnection(connection, this);
	}
}

IpcServerConnection::IpcServerConnection(QLocalSocket* socket, IpcServer* server)
    : QObject(server)
    , socket(socket) {
	socket->setParent(this);
	this->stream.setDevice(socket);
	QObject::connect(socket, &QLocalSocket::disconnected, this, &IpcServerConnection::onDisconnected);
	QObject::connect(socket, &QLocalSocket::readyRead, this, &IpcServerConnection::onReadyRead);

	qCInfo(logIpc) << "New IPC connection" << this;
}

void IpcServerConnection::onDisconnected() {
	qCInfo(logIpc) << "IPC connection disconnected" << this;
	QObject::disconnect(this->socket, nullptr, this, nullptr);
	this->deleteLater();
}

void IpcServerConnection::onReadyRead() {
	this->stream.startTransaction();

	this->stream.startTransaction();
	IpcCommand command;
	this->stream >> command;
	if (!this->stream.commitTransaction()) {
#ifdef Q_OS_WIN
		// No Windows o pedido chega em pedaços (5 bytes, depois o resto). Sem desfazer também a
		// transação de fora, os bytes já lidos ficam consumidos e o estado de erro fica preso: o
		// comando nunca mais é lido e o cliente espera para sempre. No Linux o pedido chega inteiro.
		this->stream.rollbackTransaction();
#endif
		return;
	}

	std::visit(
	    [this]<typename Command>(Command& command) {
		    if constexpr (std::is_same_v<std::monostate, Command>) {
			    qCCritical(logIpc) << "Received invalid IPC command from" << this;
			    this->socket->disconnectFromServer();
		    } else {
			    command.exec(this);
		    }
	    },
	    command
	);

	if (!this->stream.commitTransaction()) return;

	// async connections reparent
	if (dynamic_cast<IpcServer*>(this->parent()) != nullptr) {
#ifdef Q_OS_WIN
		// No Windows, fechar o pipe logo depois de escrever joga fora a resposta que o cliente
		// ainda não leu (num soquete Unix ela continua lá). Quem fecha é o cliente, ao terminar de
		// ler; onDisconnected apaga a conexão. O prazo é só para cliente que nunca fecha.
		this->socket->flush();
		QTimer::singleShot(30000, this, &QObject::deleteLater);
#else
		this->deleteLater();
#endif
	}
}

IpcClient::IpcClient(const QString& path) {
	QObject::connect(&this->socket, &QLocalSocket::connected, this, &IpcClient::connected);
	QObject::connect(&this->socket, &QLocalSocket::disconnected, this, &IpcClient::disconnected);
	QObject::connect(&this->socket, &QLocalSocket::errorOccurred, this, &IpcClient::onError);

#ifdef Q_OS_WIN
	this->socket.connectToServer(qs::win::pipeName(path));
#else
	this->socket.connectToServer(path);
#endif
	this->stream.setDevice(&this->socket);
}

bool IpcClient::isConnected() const { return this->socket.isValid(); }

void IpcClient::waitForConnected() { this->socket.waitForConnected(); }

void IpcClient::waitForDisconnected() {
	this->waitingForDisconnect = true;
	this->socket.waitForDisconnected();
}

void IpcClient::kill() {
	this->sendMessage(IpcCommand(IpcKillCommand()));
	this->waitForDisconnected();
}

void IpcClient::onError(QLocalSocket::LocalSocketError error) const {
	if (this->waitingForDisconnect && error == QLocalSocket::PeerClosedError) return;
	qCCritical(logIpc) << "Socket Error" << error;
}

int IpcClient::connect(const QString& id, const std::function<void(IpcClient& client)>& callback) {
	auto path = QsPaths::ipcPath(id);
	auto client = IpcClient(path);
	qCDebug(logIpc) << "Connecting to instance" << id << "at" << path;

	client.waitForConnected();
	if (!client.isConnected()) return -1;
	qCDebug(logIpc) << "Connected.";

	callback(client);
	return 0;
}

void IpcKillCommand::exec(IpcServerConnection* /*unused*/) {
	qInfo() << "Exiting due to IPC request.";
	auto* generation = EngineGeneration::currentGeneration();
	if (generation) generation->quit();
	else QCoreApplication::exit(0);
}

} // namespace qs::ipc
