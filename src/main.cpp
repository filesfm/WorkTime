#include <QApplication>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QSystemTrayIcon>

#include <iostream>
#include <memory>

#include "core/logging/betterstackconfig.hpp"
#include "core/logging/betterstacklogger.hpp"
#include "core/oneinstanceguarantor.hpp"
#include "core/settings/settings.hpp"
#include "core/utilities.hpp"
#include "qml/controller/appquitter.hpp"
#include "qml/controller/popupplacement.hpp"
#include "qml/controller/screengeometry.hpp"

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
#    include "core/kdefocusedwindowtitle.hpp"
#endif

#if defined(Q_OS_MACOS)
#    include "qml/controller/traymenuopener.hpp"
#endif

#if defined(Q_OS_ANDROID)
#    include "qml/controller/androidintegration.hpp"
#endif

Q_LOGGING_CATEGORY(worktimeMain, "worktime.main")

int main(int argc, char *argv[])
{
#if defined(WORKTIME_DRY_RUN)
    // Dry-run builds exist to watch what the app does, so its info and
    // warning messages are shown too (on Android: `adb logcat`).
    QLoggingCategory::setFilterRules(
        QStringLiteral("worktime.*=false\nworktime.*.critical=true\nworktime.*.warning=true\nworktime.*.info=true"));
#else
    QLoggingCategory::setFilterRules(QStringLiteral("worktime.*=false\nworktime.*.critical=true"));
#endif

    // QApplication is constructed here, before OneInstanceGuarantor and the
    // GNOME D-Bus setup below, specifically so BetterStackLogger::install()
    // covers their qCCritical/qCFatal calls too.
    QApplication app(argc, argv);
    BetterStackLogger::install();

#if !defined(Q_OS_ANDROID)
    // Android itself never runs a second process of the same app, and a lock
    // file left behind by a killed process could block every later launch.
    std::unique_ptr<OneInstanceGuarantor> instanceGuard;
    try {
        instanceGuard = std::make_unique<OneInstanceGuarantor>();
    } catch (const std::runtime_error &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
#endif

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("gnome", Qt::CaseInsensitive)) {
        if (Utilities::isGNOMEFocusedWindowDBusInstalled()) {
            if (!Utilities::isGNOMEFocusedWindowDBusEnabled()) {
                Utilities::enableGNOMEFocusedWindowDBus();
            }
        } else {
            Utilities::installGNOMEFocusedWindowDBus();
            Utilities::enableGNOMEFocusedWindowDBus();
        }
    }
#endif

    QApplication::setDesktopFileName(QStringLiteral("io.github.filesfm.worktime"));
    QApplication::setQuitOnLastWindowClosed(false);

#if !defined(BUILD_WITHOUT_AUTOSTART)
    if (const bool autostartWanted = Settings::instance()->autoStartup();
        Utilities::isAutostartEnabled() != autostartWanted)
        Utilities::autostart(autostartWanted);
#endif

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("kde", Qt::CaseInsensitive)) {
        KDEFocusedWindowTitle::instance()->start();
        QObject::connect(&app, &QCoreApplication::aboutToQuit, [] { KDEFocusedWindowTitle::instance()->stop(); });
    }
#endif

    QQuickStyle::setStyle(QStringLiteral("Material"));

    QQmlApplicationEngine engine;
    AppQuitter appQuitter;
    engine.rootContext()->setContextProperty("appQuitter", &appQuitter);
#if defined(Q_OS_MACOS)
    TrayMenuOpener trayMenuOpener;
    engine.rootContext()->setContextProperty("trayMenuOpener", &trayMenuOpener);
#endif
#if defined(Q_OS_ANDROID)
    Utilities::requestNotificationPermission();
    AndroidIntegration androidIntegration;
    engine.rootContext()->setContextProperty("androidIntegration", &androidIntegration);
#endif
    ScreenGeometry screenGeometry;
    engine.rootContext()->setContextProperty("screenGeometry", &screenGeometry);
    PopupPlacement popupPlacement;
    engine.rootContext()->setContextProperty("popupPlacement", &popupPlacement);
    const bool trayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    if (trayAvailable) {
        popupPlacement.start();
        QObject::connect(&app, &QCoreApplication::aboutToQuit, [&popupPlacement] { popupPlacement.stop(); });
    }
    engine.setInitialProperties({
        {"trayAvailable", trayAvailable},
        {"appVersion", QString::fromUtf8(WORKTIME_APP_VERSION)},
#if defined(WORKTIME_DRY_RUN)
        {"dryRun", true},
#endif
#if defined(BUILD_WITHOUT_AUTOSTART)
        {"autoStartupAvailable", false},
#else
        {"autoStartupAvailable", true},
#endif
    });
    engine.loadFromModule("Worktime", "Main");

    if (engine.rootObjects().isEmpty()) {
        qCCritical(worktimeMain) << "failed to load QML root object from module Worktime/Main";
        return -1;
    }

    QObject::connect(&engine, &QQmlApplicationEngine::quit, &appQuitter, &AppQuitter::quit);

    return QApplication::exec();
}
