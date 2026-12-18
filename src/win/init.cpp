#include <qcoreapplication.h>
#include <qdebug.h>
#include <qdir.h>
#include <qfontdatabase.h>
#include <qguiapplication.h>
#include <qlist.h>
#include <qqml.h>
#include <qqmlengine.h>
#include <qquickimageprovider.h>
#include <qstring.h>

#include "../core/plugin.hpp"
#include "../core/generation.hpp"
#include "apps.hpp"
#include "capture.hpp"
#include "panel_window.hpp"

namespace {

// Porte para Windows: fornece o tipo PanelWindow, como o X11 e o layer-shell fazem no Linux.
class WinPlugin: public QsEnginePlugin {
	QList<QString> dependencies() override { return {"window"}; }

	bool applies() override { return QGuiApplication::platformName() == "windows"; }

	// As fontes do tema não existem no Windows: as da pasta "fonts", ao lado do executável, são
	// carregadas só para este programa, sem instalar nada no sistema.
	void init() override {
		auto dir = QDir(QCoreApplication::applicationDirPath() + "/fonts");
		for (const auto& file: dir.entryList({"*.ttf", "*.otf"}, QDir::Files)) {
			if (QFontDatabase::addApplicationFont(dir.filePath(file)) == -1) {
				qWarning() << "Could not load font" << file;
			}
		}

		qs::win::exportStartMenu();
	}

	void constructGeneration(EngineGeneration& generation) override {
		generation.engine->addImageProvider("qswin-captura", qs::win::createCaptureProvider());
	}

	void registerTypes() override {
		qmlRegisterType<WinPanelInterface>("Quickshell._WinOverlay", 1, 0, "PanelWindow");

		qmlRegisterModuleImport(
		    "Quickshell",
		    QQmlModuleImportModuleAny,
		    "Quickshell._WinOverlay",
		    QQmlModuleImportLatest
		);
	}
};

QS_REGISTER_PLUGIN(WinPlugin);

} // namespace
