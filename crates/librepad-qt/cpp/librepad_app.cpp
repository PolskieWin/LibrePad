#include "librepad_app.h"

#include "librepad/src/bridge.rs.h"
#include "main_window.h"
#include "theme.h"

#include <QApplication>
#include <QStringList>

#include <string>
#include <vector>

namespace librepad {

int32_t run_qt_app(rust::Slice<const rust::String> args) {
    std::vector<std::string> storage;
    storage.reserve(args.size());
    for (const rust::String& arg : args) {
        storage.emplace_back(arg.data(), arg.size());
    }

    std::vector<char*> argv;
    argv.reserve(storage.size());
    for (std::string& s : storage) {
        argv.push_back(s.data());
    }
    int argc = static_cast<int>(argv.size());
    char** argvPtr = argv.empty() ? nullptr : argv.data();

    QApplication app(argc, argvPtr);
    app.setApplicationName(QStringLiteral("LibrePad"));
    app.setOrganizationName(QStringLiteral("LibrePad"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));

    const SessionData session = core_load_session();

    ui::InitialSessionConfig cfg;
    cfg.restoreTabs = session.restore_tabs;
    cfg.activeIndex = static_cast<int>(session.active_index);
    cfg.theme = ui::themeModeFromString(
        QString::fromUtf8(session.theme.data(), session.theme.size()));
    cfg.wordWrap = session.word_wrap;
    cfg.fontPointSize = session.font_point_size;
    cfg.showToolbar = session.show_toolbar;
    cfg.windowWidth = session.window_width;
    cfg.windowHeight = session.window_height;
    for (const rust::String& f : session.open_files) {
        cfg.openFiles.append(QString::fromUtf8(f.data(), f.size()));
    }

    QStringList cliFiles;
    for (size_t i = 1; i < args.size(); ++i) {
        const QString candidate = QString::fromUtf8(args[i].data(), args[i].size());
        if (!candidate.startsWith(QLatin1Char('-'))) {
            cliFiles.append(candidate);
        }
    }

    ui::MainWindow window(cfg, cliFiles);
    window.show();
    return app.exec();
}

}  // namespace librepad
