#include "winplatform.hpp"
#include <vector>

#include <fcntl.h>
#include <io.h>
#include <qcoreapplication.h>
#include <qcryptographichash.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qprocess.h>
#include <qstandardpaths.h>
#include <qsysinfo.h>
#include <qtenvironmentvariables.h>
#include <sys/stat.h>
#include <windows.h>
#include <winioctl.h>

namespace qs::win {

namespace {
constexpr DWORD LOCK_OFFSET_HIGH = 0x7fffffff; // muito além de qualquer conteúdo

OVERLAPPED lockRange() {
	OVERLAPPED ov = {};
	ov.Offset = 0;
	ov.OffsetHigh = LOCK_OFFSET_HIGH;
	return ov;
}

HANDLE handleOf(int fd) {
	return reinterpret_cast<HANDLE>(_get_osfhandle(fd)); // NOLINT
}
} // namespace

bool tryLockFd(int fd) {
	auto ov = lockRange();
	return LockFileEx(handleOf(fd), LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov)
	    != 0;
}

bool isFdLocked(int fd) {
	auto ov = lockRange();
	// trava de leitura: só falha se outro processo segura a exclusiva.
	if (LockFileEx(handleOf(fd), LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov) != 0) {
		auto ov2 = lockRange();
		UnlockFileEx(handleOf(fd), 0, 1, 0, &ov2);
		return false;
	}

	return true;
}

bool waitFdUnlocked(int fd) {
	auto ov = lockRange();
	if (LockFileEx(handleOf(fd), 0, 0, 1, 0, &ov) == 0) return false;
	auto ov2 = lockRange();
	UnlockFileEx(handleOf(fd), 0, 1, 0, &ov2);
	return true;
}

bool linkDir(const QString& target, const QString& link) {
	// Estrutura do ponto de montagem (junção), como em ntifs.h.
	struct ReparseHeader {
		ULONG tag;
		USHORT dataLength;
		USHORT reserved;
		USHORT substituteNameOffset;
		USHORT substituteNameLength;
		USHORT printNameOffset;
		USHORT printNameLength;
	};

	QDir().rmdir(link);
	if (!QDir().mkpath(link)) return false;

	auto native = QDir::toNativeSeparators(QDir(target).absolutePath());
	auto substitute = (QStringLiteral("\\??\\") + native).toStdWString();
	auto print = native.toStdWString();

	auto substituteBytes = static_cast<USHORT>(substitute.size() * sizeof(wchar_t));
	auto printBytes = static_cast<USHORT>(print.size() * sizeof(wchar_t));
	auto pathBytes = static_cast<size_t>(substituteBytes + printBytes) + 2 * sizeof(wchar_t);

	auto buffer = std::vector<char>(sizeof(ReparseHeader) + pathBytes, 0);
	auto* header = reinterpret_cast<ReparseHeader*>(buffer.data()); // NOLINT
	header->tag = IO_REPARSE_TAG_MOUNT_POINT;
	header->dataLength = static_cast<USHORT>(pathBytes + 4 * sizeof(USHORT));
	header->substituteNameOffset = 0;
	header->substituteNameLength = substituteBytes;
	header->printNameOffset = static_cast<USHORT>(substituteBytes + sizeof(wchar_t));
	header->printNameLength = printBytes;

	auto* names = buffer.data() + sizeof(ReparseHeader);
	memcpy(names, substitute.data(), substituteBytes);
	memcpy(names + substituteBytes + sizeof(wchar_t), print.data(), printBytes);

	auto handle = CreateFileW(
	    reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(link).utf16()), // NOLINT
	    GENERIC_WRITE,
	    0,
	    nullptr,
	    OPEN_EXISTING,
	    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS,
	    nullptr
	);

	if (handle == INVALID_HANDLE_VALUE) return false;

	DWORD returned = 0;
	auto ok = DeviceIoControl(
	    handle,
	    FSCTL_SET_REPARSE_POINT,
	    buffer.data(),
	    static_cast<DWORD>(buffer.size()),
	    nullptr,
	    0,
	    &returned,
	    nullptr
	);

	CloseHandle(handle);
	if (ok == 0) QDir().rmdir(link);
	return ok != 0;
}

int tempFd() {
	auto dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
	static int serial = 0;
	auto path = QDir(dir).filePath(
	    QStringLiteral("quickshell-%1-%2.tmp").arg(GetCurrentProcessId()).arg(serial++)
	);

	return _wopen(
	    reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()), // NOLINT
	    _O_RDWR | _O_CREAT | _O_TRUNC | _O_BINARY | _O_TEMPORARY | _O_NOINHERIT,
	    _S_IREAD | _S_IWRITE
	);
}

namespace {
quint64 fileTime(const FILETIME& t) {
	return (static_cast<quint64>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

QString writeProc(const QString& name, const QByteArray& content) {
	auto dir = QDir(QDir(runtimeDir()).filePath("proc"));
	dir.mkpath(".");
	auto path = dir.filePath(name);
	auto file = QFile(path);
	if (file.open(QFile::WriteOnly | QFile::Truncate)) file.write(content);
	return path;
}
} // namespace

QString mapPath(const QString& path) {
	if (path == "/proc/meminfo") {
		MEMORYSTATUSEX mem = {};
		mem.dwLength = sizeof(mem);
		GlobalMemoryStatusEx(&mem);
		// "Swap" aqui é o arquivo de paginação: o total comprometível menos a memória física.
		auto swapTotal = mem.ullTotalPageFile > mem.ullTotalPhys ? mem.ullTotalPageFile - mem.ullTotalPhys : 0;
		auto swapFree = mem.ullAvailPageFile > mem.ullAvailPhys ? mem.ullAvailPageFile - mem.ullAvailPhys : 0;
		if (swapFree > swapTotal) swapFree = swapTotal;
		auto text = QStringLiteral(
		                "MemTotal:       %1 kB\nMemFree:        %2 kB\nMemAvailable:   %2 kB\n"
		                "SwapTotal:      %3 kB\nSwapFree:       %4 kB\n"
		)
		                .arg(mem.ullTotalPhys / 1024)
		                .arg(mem.ullAvailPhys / 1024)
		                .arg(swapTotal / 1024)
		                .arg(swapFree / 1024);
		return writeProc("meminfo", text.toUtf8());
	}

	if (path == "/proc/stat") {
		FILETIME idle, kernel, user;
		GetSystemTimes(&idle, &kernel, &user);
		// no Windows o tempo de kernel inclui o ocioso.
		auto idleT = fileTime(idle) / 100000;
		auto systemT = (fileTime(kernel) - fileTime(idle)) / 100000;
		auto userT = fileTime(user) / 100000;
		auto text =
		    QStringLiteral("cpu  %1 0 %2 %3 0 0 0 0 0 0\n").arg(userT).arg(systemT).arg(idleT);
		return writeProc("stat", text.toUtf8());
	}

	if (path == "/proc/uptime") {
		auto seconds = static_cast<double>(GetTickCount64()) / 1000.0;
		return writeProc("uptime", QStringLiteral("%1 0.00\n").arg(seconds, 0, 'f', 2).toUtf8());
	}

	if (path == "/etc/os-release") {
		auto build = QSysInfo::kernelVersion();
		auto text = QStringLiteral(
		                "NAME=\"Windows\"\nPRETTY_NAME=\"%1\"\nID=windows\nVERSION_ID=\"%2\"\n"
		                "BUILD_ID=\"%3\"\nLOGO=windows\n"
		)
		                .arg(QSysInfo::prettyProductName(), QSysInfo::productVersion(), build);
		return writeProc("os-release", text.toUtf8());
	}

	// "/C:/pasta": sobra de quem tirou "file://" de um endereço de arquivo do Windows.
	if (path.size() > 3 && path[0] == '/' && path[2] == ':' && path[1].isLetter()) return path.mid(1);

	if (path.startsWith("/tmp/") || path == "/tmp") {
		return QStandardPaths::writableLocation(QStandardPaths::TempLocation) + path.mid(4);
	}

	return path;
}

void resolveCommand(QString& program, QStringList& arguments) {
	if (program.contains('/') || program.contains('\\')) return;
	// bin/ vem antes do PATH: o Windows tem find.exe e sort.exe próprios, com outro significado.
	auto bin = QDir(QCoreApplication::applicationDirPath() + "/bin");
	auto tool = bin.filePath(program + ".exe");
	if (QFileInfo(tool).isFile()) {
		program = tool;
		return;
	}

	if (!QStandardPaths::findExecutable(program).isEmpty()) return;

	auto script = bin.filePath(program);
	if (!QFileInfo(script).isFile()) return;

	arguments.prepend(script);
	program = bin.filePath("sh.exe");
}

void hideConsole(QProcess& process) {
	process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
		args->flags |= CREATE_NO_WINDOW;
	});
}

QString pipeName(const QString& socketPath) {
	auto clean = QDir::cleanPath(socketPath).toLower().toUtf8();
	return "quickshell-" + QString::fromLatin1(QCryptographicHash::hash(clean, QCryptographicHash::Sha1).toHex());
}

QString applicationsDir() {
	return QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath("quickshell/share/applications");
}

QString iconsDir() { return QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath("quickshell/icons"); }

QString runtimeDir() {
	auto base = qEnvironmentVariable("LOCALAPPDATA");
	if (base.isEmpty()) base = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
	return QDir(base).filePath("quickshell-run");
}

} // namespace qs::win
