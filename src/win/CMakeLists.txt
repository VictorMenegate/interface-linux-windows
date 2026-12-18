# Porte para Windows. Três coisas:
#  - Quickshell.Win: o PanelWindow e o leitor nativo do Windows (WinDesktop);
#  - módulos com os MESMOS nomes dos de Linux que a shell importa (Quickshell.Wayland,
#    Quickshell.Hyprland, Quickshell.Services.*), respondidos pelo Windows;
#  - o plugin que registra o PanelWindow quando a plataforma do Qt é "windows".

qt_add_library(quickshell-win STATIC
	panel_window.cpp
	desktop.cpp
	hotkeys.cpp
	apps.cpp
	media.cpp
	tray.cpp
	capture.cpp
	corners.cpp
	komorebi.cpp
)

qt_add_qml_module(quickshell-win
	URI Quickshell.Win
	VERSION 0.1
	DEPENDENCIES QtQuick
	QML_FILES PanelBackdrop.qml
	NO_LINT
)

install_qml_module(quickshell-win)

add_library(quickshell-win-init OBJECT init.cpp)

target_link_libraries(quickshell-win PRIVATE Qt::Quick quickshell-io shell32 user32 ole32 dwmapi uuid gdi32 runtimeobject dxgi ws2_32 shcore)
target_link_libraries(quickshell-win-init PRIVATE Qt::Quick Qt::Qml quickshell-win)

qs_module_pch(quickshell-win SET large)

target_link_libraries(quickshell PRIVATE quickshell-winplugin quickshell-win-init)

# nmcli.exe: responde no formato do nmcli os comandos de rede que a shell executa. Estático para
# rodar de bin/ sem depender das DLLs que ficam ao lado do quickshell.exe.
add_executable(qs-nmcli tools/nmcli.cpp)
set_target_properties(qs-nmcli PROPERTIES OUTPUT_NAME nmcli AUTOMOC OFF)
target_link_libraries(qs-nmcli PRIVATE wlanapi iphlpapi ole32 oleaut32 shell32 ws2_32)
target_link_options(qs-nmcli PRIVATE -static)

# vigia.exe: liga a shell junto com o komorebi, devolve a barra de tarefas do Windows se ela cair e
# desliga tudo com --parar ou Ctrl+Alt+Backspace. Sem janela e sem console.
add_executable(qs-vigia WIN32 tools/vigia.cpp)
set_target_properties(qs-vigia PROPERTIES OUTPUT_NAME vigia AUTOMOC OFF)
target_link_libraries(qs-vigia PRIVATE shell32 user32 advapi32 wtsapi32 userenv)
target_link_options(qs-vigia PRIVATE -static -municode)

# Um módulo QML "de mesmo nome": os .qml de shims/<pasta>, mais fontes C++ opcionais.
# SINGLETONS: os arquivos que são `pragma Singleton`.
function(qs_win_shim NAME URI DIR)
	cmake_parse_arguments(PARSE_ARGV 3 arg "" "" "SINGLETONS;SOURCES")
	file(GLOB shim_qml CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shims/${DIR}/*.qml")

	set(qml_files "")
	foreach(file ${shim_qml})
		get_filename_component(base "${file}" NAME)
		get_filename_component(type "${file}" NAME_WE)
		set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${base}")
		if ("${type}" IN_LIST arg_SINGLETONS)
			set_source_files_properties("${file}" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
		endif()
		list(APPEND qml_files "${file}")
	endforeach()

	qt_add_library(${NAME} STATIC ${arg_SOURCES})
	qt_add_qml_module(${NAME}
		URI ${URI}
		VERSION 0.1
		DEPENDENCIES QtQuick
		QML_FILES ${qml_files}
		NO_LINT
	)
	target_link_libraries(${NAME} PRIVATE Qt::Quick)
	target_link_libraries(quickshell PRIVATE ${NAME}plugin)
endfunction()

qs_win_shim(quickshell-shim-wayland Quickshell.Wayland wayland
	SINGLETONS ToplevelManager SOURCES layershell.cpp)
target_link_libraries(quickshell-shim-wayland PRIVATE quickshell-win)

qs_win_shim(quickshell-shim-hyprland Quickshell.Hyprland hyprland
	SINGLETONS Hyprland SOURCES hyprshim.cpp)

qs_win_shim(quickshell-shim-pipewire Quickshell.Services.Pipewire pipewire SINGLETONS Pipewire)
qs_win_shim(quickshell-shim-upower Quickshell.Services.UPower upower SINGLETONS UPower PowerProfiles)
qs_win_shim(quickshell-shim-mpris Quickshell.Services.Mpris mpris SINGLETONS Mpris)
qs_win_shim(quickshell-shim-systemtray Quickshell.Services.SystemTray systemtray SINGLETONS SystemTray)
qs_win_shim(quickshell-shim-notifications Quickshell.Services.Notifications notifications)
qs_win_shim(quickshell-shim-bluetooth Quickshell.Bluetooth bluetooth SINGLETONS Bluetooth)
qs_win_shim(quickshell-shim-polkit Quickshell.Services.Polkit polkit)
qs_win_shim(quickshell-shim-pam Quickshell.Services.Pam pam)
qs_win_shim(quickshell-shim-kirigami org.kde.kirigami kirigami)
