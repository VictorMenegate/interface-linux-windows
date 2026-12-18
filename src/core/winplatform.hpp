#pragma once
// Porte para Windows: os equivalentes das chamadas POSIX que o núcleo usa.
// Só entra na compilação quando o alvo é Windows (ver src/core/CMakeLists.txt).

#include <qprocess.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qtypes.h>

namespace qs::win {

// Trava exclusiva "de marcação" num arquivo aberto, sem esperar. No Linux isto é fcntl(F_SETLK).
// A trava do Windows é obrigatória (bloqueia a leitura do trecho travado por outros processos),
// então ela é posta num byte muito além do conteúdo: quem lê o arquivo não é afetado.
bool tryLockFd(int fd);
// Alguém segura a trava deste arquivo? (fcntl(F_GETLK)). O Windows não diz quem.
bool isFdLocked(int fd);
// Espera quem segura a trava soltar (fcntl(F_SETLKW) com trava de leitura).
bool waitFdUnlocked(int fd);

// "Atalho" de pasta. Symlink no Windows pede privilégio; junção de diretório não.
bool linkDir(const QString& target, const QString& link);

// Arquivo temporário anônimo, apagado ao fechar: o papel do memfd_create.
int tempFd();

// Onde ficam os arquivos de execução (o /run/user/<uid> do Linux).
QString runtimeDir();
// As pastas que fazem o papel de ~/.local/share/applications e do tema de ícones: o porte escreve
// nelas os programas do menu Iniciar e os ícones (PNG com o nome do ícone).
QString applicationsDir();
QString iconsDir();

// Programas que as configurações chamam pelo nome do Linux (loginctl, systemctl, qs...). Se não
// existe um executável com esse nome no PATH mas existe um script na pasta "bin" ao lado do
// quickshell.exe, o comando vira "sh <script> argumentos".
void resolveCommand(QString& program, QStringList& arguments);
// Programa de console iniciado pela shell não abre janela preta.
void hideConsole(QProcess& process);

// O "socket" de comandos entre processos. No Linux é um arquivo (ipc.sock) na pasta da instância;
// no Windows o QLocalServer usa pipes nomeados, que não aceitam um caminho de arquivo como nome.
// O nome sai do próprio caminho, então servidor e cliente chegam ao mesmo sem combinar nada.
QString pipeName(const QString& socketPath);

// Caminhos de Linux que as configurações leem. "/proc/meminfo" e "/proc/stat" são gerados na hora,
// no formato do Linux, com os números do Windows; "/tmp/..." vai para a pasta temporária. O resto
// volta igual.
QString mapPath(const QString& path);

} // namespace qs::win
