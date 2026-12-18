#include "media.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#include <qmetaobject.h>
#include <qobject.h>
#include <qpointer.h>
#include <qstring.h>
#include <qurl.h>
#include <qbytearray.h>
#include <qcryptographichash.h>
#include <qdir.h>
#include <qfile.h>

#include "../core/winplatform.hpp"

// clang-format off
#include <windows.h>
#include <inspectable.h>
#include <roapi.h>
#include <winstring.h>
#include <shcore.h>
// clang-format on

// As interfaces do WinRT usadas aqui, declaradas à mão: o mingw não traz o cabeçalho de
// Windows.Media.Control. Identificadores e ordem dos métodos conferidos em 07/12/2026 nas ligações
// oficiais da Microsoft (microsoft/windows-rs, Windows/Media/Control/mod.rs). A ordem dos métodos
// É o contrato: não reordenar nem tirar os que não são chamados.
// Fora de namespace anônimo de propósito: com ligação interna o GCC conclui que nenhuma classe
// implementa estes métodos puros e troca a chamada virtual por código inalcançável (a shell caía
// com 0xc0000005 saltando para a base do executável na primeira chamada).
namespace qs::win::winrt {

// IAsyncOperation<T>: só a forma; o tipo do resultado muda conforme quem a devolveu.
struct IAsyncOp: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE put_Completed(void* handler) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Completed(void** handler) = 0;
	virtual HRESULT STDMETHODCALLTYPE GetResults(void** result) = 0;
};

// IAsyncInfo {00000036-0000-0000-C000-000000000046}
struct IAsyncInfoRaw: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_Id(unsigned int* id) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Status(int* status) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_ErrorCode(HRESULT* code) = 0;
	virtual HRESULT STDMETHODCALLTYPE Cancel() = 0;
	virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};

struct IMediaProperties: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_Title(HSTRING* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Subtitle(HSTRING* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_AlbumArtist(HSTRING* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Artist(HSTRING* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_AlbumTitle(HSTRING* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_TrackNumber(INT32* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Genres(IInspectable** value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_AlbumTrackCount(INT32* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_PlaybackType(IInspectable** value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Thumbnail(struct IStreamRef** value) = 0;
};

// Windows.Storage.Streams.IRandomAccessStreamReference: a capa, como um arquivo a abrir.
struct IStreamRef: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE OpenReadAsync(IAsyncOp** operation) = 0;
};

// Tempos em unidades de 100 ns. LastUpdatedTime é um instante (contado desde 1601, como o FILETIME).
struct ITimeline: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_StartTime(INT64* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_EndTime(INT64* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_MinSeekTime(INT64* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_MaxSeekTime(INT64* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Position(INT64* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_LastUpdatedTime(INT64* value) = 0;
};

struct IPlaybackInfo: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_Controls(IInspectable** value) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_PlaybackStatus(int* value) = 0; // 4 = tocando, 5 = pausado
};

struct ISession: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_SourceAppUserModelId(HSTRING* value) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryGetMediaPropertiesAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE GetTimelineProperties(ITimeline** value) = 0;
	virtual HRESULT STDMETHODCALLTYPE GetPlaybackInfo(IPlaybackInfo** value) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryPlayAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryPauseAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryStopAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryRecordAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryFastForwardAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryRewindAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TrySkipNextAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TrySkipPreviousAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryChangeChannelUpAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryChangeChannelDownAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryTogglePlayPauseAsync(IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryChangeAutoRepeatModeAsync(int mode, IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryChangePlaybackRateAsync(double rate, IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryChangeShuffleActiveAsync(boolean active, IAsyncOp** operation) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryChangePlaybackPositionAsync(INT64 position, IAsyncOp** operation) = 0;
};

struct ISessionManager: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE GetCurrentSession(ISession** value) = 0;
};

struct ISessionManagerStatics: public IInspectable {
	virtual HRESULT STDMETHODCALLTYPE RequestAsync(IAsyncOp** operation) = 0;
};

} // namespace qs::win::winrt

namespace {
using namespace qs::win::winrt; // NOLINT

const GUID IID_SessionManagerStatics = {0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};
const GUID IID_AsyncInfoRaw = {0x00000036, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

QPointer<WinMedia> instance; // NOLINT
std::thread worker; // NOLINT
std::atomic<bool> running = false; // NOLINT
std::atomic<int> command = 0; // NOLINT  1 = tocar/pausar, 2 = próxima, 3 = anterior, 4 = ir para seekTo
std::atomic<qint64> seekTo = 0; // NOLINT  em unidades de 100 ns

QString text(HSTRING value) {
	UINT32 length = 0;
	const auto* raw = WindowsGetStringRawBuffer(value, &length);
	auto result = QString::fromWCharArray(raw, static_cast<qsizetype>(length));
	WindowsDeleteString(value);
	return result;
}

// Espera uma operação assíncrona do WinRT terminar (no máximo ~1 s) e devolve o resultado.
void* await(IAsyncOp* operation) {
	if (operation == nullptr) return nullptr;

	IAsyncInfoRaw* info = nullptr;
	void* result = nullptr;

	if (SUCCEEDED(operation->QueryInterface(IID_AsyncInfoRaw, reinterpret_cast<void**>(&info)))) { // NOLINT
		for (auto i = 0; i < 200; i++) {
			int status = 0;
			if (FAILED(info->get_Status(&status)) || status != 0) {
				if (status == 1) operation->GetResults(&result);
				break;
			}
			Sleep(5);
		}
		info->Release();
	}

	operation->Release();
	return result;
}

// A capa da faixa, como os bytes do arquivo de imagem (JPEG ou PNG, o que o programa entregou).
QByteArray readThumbnail(IMediaProperties* props) {
	QByteArray bytes;
	IStreamRef* reference = nullptr;
	if (FAILED(props->get_Thumbnail(&reference)) || reference == nullptr) return bytes;

	IAsyncOp* operation = nullptr;
	if (SUCCEEDED(reference->OpenReadAsync(&operation))) {
		auto* source = static_cast<IUnknown*>(await(operation));
		if (source != nullptr) {
			IStream* stream = nullptr;
			if (SUCCEEDED(CreateStreamOverRandomAccessStream(source, IID_IStream, reinterpret_cast<void**>(&stream))) && stream != nullptr) { // NOLINT
				char buffer[65536];
				ULONG read = 0;
				// Capa não passa de alguns MB; o teto é só contra um programa que nunca termine.
				while (bytes.size() < 16 * 1024 * 1024 && SUCCEEDED(stream->Read(buffer, sizeof buffer, &read)) && read > 0) {
					bytes.append(buffer, static_cast<qsizetype>(read));
				}
				stream->Release();
			}
			source->Release();
		}
	}

	reference->Release();
	return bytes;
}

// Grava a capa num arquivo novo a cada mudança (quem a mostra guarda por endereço) e apaga a anterior.
QString saveThumbnail(const QByteArray& bytes, QString& previous) {
	static int serial = 0;
	auto dir = QDir(QDir(qs::win::iconsDir()).filePath("midia"));
	if (serial == 0) dir.removeRecursively();
	dir.mkpath(".");

	if (!previous.isEmpty()) QFile::remove(previous);
	previous.clear();
	if (bytes.isEmpty()) return {};

	auto path = dir.filePath(QString("capa-%1-%2.img").arg(GetCurrentProcessId()).arg(++serial));
	auto file = QFile(path);
	if (!file.open(QFile::WriteOnly) || file.write(bytes) != bytes.size()) return {};
	file.close();
	previous = path;
	return QUrl::fromLocalFile(path).toString();
}

void run() {
	if (FAILED(RoInitialize(RO_INIT_MULTITHREADED))) return;

	QString trackKey;       // faixa em que se está, para saber quando reler a capa
	int sinceChange = 0;    // voltas desde que a faixa mudou
	QByteArray artHash;
	QString artFile;
	QString art;

	ISessionManager* manager = nullptr;

	{
		static const wchar_t name[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
		HSTRING cls = nullptr;
		ISessionManagerStatics* statics = nullptr;
		WindowsCreateString(name, static_cast<UINT32>(wcslen(name)), &cls); // NOLINT

		if (SUCCEEDED(RoGetActivationFactory(cls, IID_SessionManagerStatics, reinterpret_cast<void**>(&statics)))) { // NOLINT
			IAsyncOp* operation = nullptr;
			if (SUCCEEDED(statics->RequestAsync(&operation))) {
				manager = static_cast<ISessionManager*>(await(operation));
			}
			statics->Release();
		}

		WindowsDeleteString(cls);
	}

	while (running) {
		auto available = false;
		auto playing = false;
		QString title;
		QString artist;
		QString album;
		QString app;
		qreal position = 0;
		qreal length = 0;

		ISession* session = nullptr;
		if (manager != nullptr && SUCCEEDED(manager->GetCurrentSession(&session)) && session != nullptr) {
			available = true;

			auto pending = command.exchange(0);
			if (pending != 0) {
				IAsyncOp* operation = nullptr;
				if (pending == 1) session->TryTogglePlayPauseAsync(&operation);
				else if (pending == 2) session->TrySkipNextAsync(&operation);
				else if (pending == 3) session->TrySkipPreviousAsync(&operation);
				else if (pending == 4) session->TryChangePlaybackPositionAsync(seekTo.load(), &operation);
				if (operation != nullptr) operation->Release();
			}

			HSTRING id = nullptr;
			if (SUCCEEDED(session->get_SourceAppUserModelId(&id))) app = text(id);

			IPlaybackInfo* info = nullptr;
			if (SUCCEEDED(session->GetPlaybackInfo(&info)) && info != nullptr) {
				int status = 0;
				info->get_PlaybackStatus(&status);
				playing = status == 4;
				info->Release();
			}

			IAsyncOp* operation = nullptr;
			if (SUCCEEDED(session->TryGetMediaPropertiesAsync(&operation))) {
				auto* props = static_cast<IMediaProperties*>(await(operation));
				if (props != nullptr) {
					HSTRING value = nullptr;
					if (SUCCEEDED(props->get_Title(&value))) title = text(value);
					if (SUCCEEDED(props->get_Artist(&value))) artist = text(value);
					if (SUCCEEDED(props->get_AlbumTitle(&value))) album = text(value);

					// A capa é relida quando a faixa muda e mais duas vezes logo depois: os
					// navegadores entregam o título primeiro e a imagem um instante depois.
					auto key = app + '\n' + title + '\n' + artist;
					if (key != trackKey) {
						trackKey = key;
						sinceChange = 0;
					}
					if (sinceChange == 0 || sinceChange == 2 || sinceChange == 6) {
						auto bytes = readThumbnail(props);
						auto hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
						if (hash != artHash) {
							artHash = hash;
							art = saveThumbnail(bytes, artFile);
						}
					}
					sinceChange++;
					props->Release();
				}
			}

			// Posição e duração, em segundos. O programa informa a posição de quando ele avisou pela
			// última vez (os navegadores avisam pouco); tocando, o tempo passado desde lá é somado.
			ITimeline* timeline = nullptr;
			if (SUCCEEDED(session->GetTimelineProperties(&timeline)) && timeline != nullptr) {
				INT64 start = 0;
				INT64 end = 0;
				INT64 at = 0;
				INT64 updated = 0;
				timeline->get_StartTime(&start);
				timeline->get_EndTime(&end);
				timeline->get_Position(&at);
				timeline->get_LastUpdatedTime(&updated);
				timeline->Release();

				if (end > start) {
					if (playing && updated > 0) {
						FILETIME now = {};
						GetSystemTimeAsFileTime(&now);
						auto elapsed = static_cast<INT64>((static_cast<quint64>(now.dwHighDateTime) << 32) | now.dwLowDateTime) - updated;
						if (elapsed > 0) at += elapsed;
					}
					length = static_cast<qreal>(end - start) / 1e7;
					position = std::clamp(static_cast<qreal>(at - start) / 1e7, 0.0, length);
				}
			}

			session->Release();
		} else {
			command = 0;
			if (!trackKey.isEmpty() || !art.isEmpty()) {
				trackKey.clear();
				artHash.clear();
				art = saveThumbnail({}, artFile);
			}
		}
		if (auto* target = instance.data()) {
			QMetaObject::invokeMethod(
			    target,
			    [=] {
				    if (instance) instance->update(available, playing, title, artist, album, app, art, position, length);
			    },
			    Qt::QueuedConnection
			);
		}

		// Um comando pendente não espera o segundo inteiro.
		for (auto i = 0; i < 10 && running && command == 0; i++) {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
	}

	if (!artFile.isEmpty()) QFile::remove(artFile);
	if (manager != nullptr) manager->Release();
	RoUninitialize();
}

} // namespace

WinMedia::WinMedia(QObject* parent): QObject(parent) {
	instance = this;
	running = true;
	worker = std::thread(run);
}

WinMedia::~WinMedia() {
	running = false;
	if (worker.joinable()) worker.join();
}

void WinMedia::togglePlaying() { command = 1; }
void WinMedia::next() { command = 2; }
void WinMedia::previous() { command = 3; }
void WinMedia::seek(qreal seconds) {
	seekTo = static_cast<qint64>(std::max(0.0, seconds) * 1e7);
	command = 4;
}

void WinMedia::update(
    bool available,
    bool playing,
    const QString& title,
    const QString& artist,
    const QString& album,
    const QString& app,
    const QString& art,
    qreal position,
    qreal length
) {
	// A posição anda a cada segundo: tem aviso próprio, para não refazer título, capa e o resto.
	if (position != this->mPosition || length != this->mLength) {
		this->mPosition = position;
		this->mLength = length;
		emit this->positionChanged();
	}

	if (available == this->mAvailable && playing == this->mPlaying && title == this->mTitle
	    && artist == this->mArtist && album == this->mAlbum && app == this->mApp && art == this->mArt)
		return;

	this->mAvailable = available;
	this->mPlaying = playing;
	this->mTitle = title;
	this->mArtist = artist;
	this->mAlbum = album;
	this->mApp = app;
	this->mArt = art;
	emit this->changed();
}
