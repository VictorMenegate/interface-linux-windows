#pragma once

#include <qstring.h>

namespace qs::win {

// Salva em PNG o ícone de um item do shell do Windows (executável, atalho ou "shell:AppsFolder\\id").
bool saveShellIcon(const QString& parsingName, const QString& png, int size = 96);

// Escreve o menu Iniciar do Windows no formato que o Quickshell já sabe ler: um arquivo .desktop
// por programa (com Exec que abre o programa pelo Windows) e o ícone de cada um. Roda numa thread
// à parte; o leitor de programas do Quickshell vigia a pasta e pega os arquivos conforme aparecem.
void exportStartMenu();

} // namespace qs::win
