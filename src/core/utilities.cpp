#include "utilities.hpp"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
#    include <QDBusArgument>
#    include <QDBusConnection>
#    include <QDBusMessage>
#    include <QDBusObjectPath>
#    include <QDBusVariant>
#    include <QJsonArray>
#    include <QJsonDocument>
#    include <QJsonObject>
#    include <QRandomGenerator>

#    include "kdefocusedwindowtitle.hpp"
#elif defined(Q_OS_WINDOWS)
// clang-format off
// windows.h must be included before shellapi.h, which depends on it.
#    include <windows.h>
#    include <shellapi.h>
// clang-format on
#endif

Q_LOGGING_CATEGORY(worktimeUtilities, "worktime.utilities")

QUrl Utilities::extractResourceToDisk(const QString &sourcePath, const QString &fileName)
{
    const QString destinationPath
        = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(fileName);
    QFile::remove(destinationPath);
    if (!QFile::copy(sourcePath, destinationPath))
        qCCritical(worktimeUtilities) << "failed to copy" << sourcePath << "to" << destinationPath;
    return QUrl::fromLocalFile(destinationPath);
}

QString Utilities::truncateUtf8Safe(const QString &value, qsizetype maxCodePoints)
{
    const QList<uint> codePoints = value.toUcs4();
    if (codePoints.size() <= maxCodePoints)
        return value;

    return QString::fromUcs4(reinterpret_cast<const char32_t *>(codePoints.constData()), maxCodePoints);
}

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)

QString Utilities::s_gnomeShellService = QStringLiteral("org.gnome.Shell");
QString Utilities::s_cinnamonService = QStringLiteral("org.Cinnamon");

QString Utilities::focusedWindowTitle()
{
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("gnome", Qt::CaseInsensitive)) {
        QDBusMessage msg = QDBusMessage::createMethodCall(s_gnomeShellService,
                                                          "/org/gnome/shell/extensions/FocusedWindow",
                                                          "org.gnome.shell.extensions.FocusedWindow",
                                                          "Get");
        QDBusMessage reply = QDBusConnection::sessionBus().call(msg);
        QString title;

        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QString json = reply.arguments().at(0).toString();

            QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
            QJsonObject obj = doc.object();

            title = obj["title"].toString();
        } else {
            qCWarning(worktimeUtilities) << "GNOME FocusedWindow D-Bus call failed:" << reply.errorMessage();
        }

        return title;
    } else if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("kde", Qt::CaseInsensitive)) {
        return KDEFocusedWindowTitle::instance()->activeWindowTitle();
    } else if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("cinnamon", Qt::CaseInsensitive)) {
        QDBusMessage msg = QDBusMessage::createMethodCall(s_cinnamonService, "/org/Cinnamon", "org.Cinnamon", "Eval");
        msg << QVariant("global.display.focus_window.title");
        QDBusMessage reply = QDBusConnection::sessionBus().call(msg);
        QString title;

        if (reply.type() == QDBusMessage::ReplyMessage && reply.arguments().size() >= 2) {
            const bool success = reply.arguments().at(0).toBool();
            const QString result = reply.arguments().at(1).toString();

            if (success) {
                QJsonDocument doc = QJsonDocument::fromJson('[' + result.toUtf8() + ']');
                if (doc.isArray() && !doc.array().isEmpty()) {
                    title = doc.array().first().toString();
                }
            }
        } else {
            qCWarning(worktimeUtilities) << "Cinnamon Eval D-Bus call failed:" << reply.errorMessage();
        }

        return title;
    }

    return QString();
}

#elif defined(Q_OS_WIN)

QString Utilities::focusedWindowTitle()
{
    HWND hwnd = GetForegroundWindow();
    if (!hwnd) {
        qCWarning(worktimeUtilities) << "GetForegroundWindow returned no window";
        return QString();
    }

    wchar_t title[256]{};
    GetWindowTextW(hwnd, title, std::size(title));

    return QString::fromWCharArray(title);
}

#elif defined(Q_OS_MACOS)

// Implemented in utilities_mac.mm

#endif

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)

QString Utilities::s_clockSyncService = QStringLiteral("org.freedesktop.timedate1");

bool Utilities::isClockSyncEnabled()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        qCWarning(worktimeUtilities) << "system D-Bus bus not connected, assuming clock sync is enabled";
        return true;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(s_clockSyncService,
                                                      QStringLiteral("/org/freedesktop/timedate1"),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    msg << QStringLiteral("org.freedesktop.timedate1") << QStringLiteral("NTP");

    QDBusMessage reply = bus.call(msg);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        qCWarning(worktimeUtilities) << "timedate1 Properties.Get(NTP) D-Bus call failed:" << reply.errorMessage();
        return true;
    }

    const QVariant outer = reply.arguments().constFirst();
    if (!outer.canConvert<QDBusVariant>()) {
        qCWarning(worktimeUtilities) << "timedate1 Properties.Get(NTP) reply had an unexpected type";
        return true;
    }

    return outer.value<QDBusVariant>().variant().toBool();
}

#elif defined(Q_OS_WINDOWS)

QString Utilities::s_clockSyncRegistryKey = QStringLiteral(
    "HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Services\\W32Time\\Parameters");

bool Utilities::isClockSyncEnabled()
{
    // TimeProviders\NtpClient\Enabled (an earlier approach) controls whether
    // that provider module is loaded into the time service - it stays 1
    // essentially always and does NOT reflect the Settings app's "Set time
    // automatically" toggle. That toggle actually writes Parameters\Type to
    // "NTP" (on) or "NoSync" (off). A domain-joined machine may instead show
    // "NT5DS"/"AllSync" (syncing from the domain hierarchy rather than a
    // public NTP server) - that's still automatic sync, just via a different
    // source, so only the explicit "NoSync" value is treated as disabled.
    QSettings registry(s_clockSyncRegistryKey, QSettings::NativeFormat);

    const QVariant typeValue = registry.value(QStringLiteral("Type"));
    if (!typeValue.isValid())
        return true; // key/value absent - can't tell, assume enabled

    return typeValue.toString().compare(QStringLiteral("NoSync"), Qt::CaseInsensitive) != 0;
}

#elif defined(Q_OS_MACOS)

// Implemented in utilities_mac.mm

#endif

#if !defined(BUILD_WITHOUT_AUTOSTART)

#    if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)

QString Utilities::s_autostartPortalService = QStringLiteral("org.freedesktop.portal.Desktop");

namespace {

QString hostAutostartDirectory()
{
    if (qEnvironmentVariableIsSet("SNAP_REAL_HOME"))
        return qEnvironmentVariable("SNAP_REAL_HOME") + QStringLiteral("/.config/autostart");
    if (qEnvironmentVariableIsSet("FLATPAK_ID"))
        return QDir::homePath() + QStringLiteral("/.config/autostart");
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart");
}

} // namespace

QString Utilities::s_autostartDirectory = hostAutostartDirectory();

void Utilities::autostart(bool autostart)
{
    qCInfo(worktimeUtilities) << (autostart ? "enabling" : "disabling") << "autostart";

    QDBusConnection bus = QDBusConnection::sessionBus();

    QDBusMessage msg = QDBusMessage::createMethodCall(s_autostartPortalService,
                                                      "/org/freedesktop/portal/desktop",
                                                      "org.freedesktop.portal.Background",
                                                      "RequestBackground");

    int token = QRandomGenerator::global()->bounded(1000, 9999);
    QStringList commandLine;
    if (qEnvironmentVariableIsSet("FLATPAK_ID")) {
        commandLine = {"flatpak", "run", "io.github.filesfm.worktime"};
    } else if (qEnvironmentVariableIsSet("SNAP")) {
        commandLine = {"snap", "run", "files-fm-worktime"};
    } else {
        commandLine = {"worktime"};
    }
    QMap<QString, QVariant> options = {{"autostart", autostart},
                                       {"background", autostart},
                                       {"reason", "Automatically launch application at login"},
                                       {"handle_token", QString("worktime_%1").arg(token)},
                                       {"commandline", commandLine}};

    msg << "" << options;
    QDBusMessage response = bus.call(msg);

    if (response.type() != QDBusMessage::ReplyMessage) {
        qCWarning(worktimeUtilities) << "RequestBackground D-Bus call failed:" << response.errorMessage();
    }
}

bool Utilities::isAutostartEnabled()
{
    const QDir directory(s_autostartDirectory);
    const QStringList entries = directory.entryList({QStringLiteral("*worktime*.desktop")}, QDir::Files);

    for (const QString &entry : entries) {
        QSettings desktopFile(directory.filePath(entry), QSettings::IniFormat);
        if (!desktopFile.value(QStringLiteral("Desktop Entry/Hidden")).toBool())
            return true;
    }

    return false;
}

#    elif defined(Q_OS_MACOS)

#    elif defined(Q_OS_WINDOWS)

QString Utilities::s_autostartRegistryKey = QStringLiteral(
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");

void Utilities::autostart(bool autostart)
{
    qCInfo(worktimeUtilities) << (autostart ? "enabling" : "disabling") << "autostart";

    QSettings registry(s_autostartRegistryKey, QSettings::NativeFormat);

    if (autostart)
        registry.setValue(QStringLiteral("WorkTime"), QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
    else
        registry.remove(QStringLiteral("WorkTime"));
}

bool Utilities::isAutostartEnabled()
{
    QSettings registry(s_autostartRegistryKey, QSettings::NativeFormat);
    const QString registeredPath = registry.value(QStringLiteral("WorkTime")).toString();
    const QString currentPath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());

    return registeredPath.compare(currentPath, Qt::CaseInsensitive) == 0;
}

#    endif

#endif // !defined(BUILD_WITHOUT_AUTOSTART)

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)

QString Utilities::s_gnomeExtensionsService = QStringLiteral("org.gnome.Shell.Extensions");
QString Utilities::s_notificationsService = QStringLiteral("org.freedesktop.Notifications");

bool Utilities::isGNOMEFocusedWindowDBusInstalled()
{
    QDBusConnection bus = QDBusConnection::sessionBus();

    QDBusMessage msg = QDBusMessage::createMethodCall(s_gnomeExtensionsService,
                                                      "/org/gnome/Shell/Extensions",
                                                      "org.gnome.Shell.Extensions",
                                                      "GetExtensionInfo");

    msg << QStringLiteral("focused-window-dbus@flexagoon.com");
    QDBusMessage response = bus.call(msg);

    if (response.type() != QDBusMessage::ReplyMessage || response.arguments().isEmpty()) {
        qCWarning(worktimeUtilities) << "GetExtensionInfo D-Bus call failed:" << response.errorMessage();
        return false;
    }

    return !qdbus_cast<QVariantMap>(response.arguments().constFirst()).isEmpty();
}

bool Utilities::isGNOMEFocusedWindowDBusEnabled()
{
    QDBusConnection bus = QDBusConnection::sessionBus();

    QDBusMessage msg = QDBusMessage::createMethodCall(s_gnomeExtensionsService,
                                                      "/org/gnome/Shell/Extensions",
                                                      "org.gnome.Shell.Extensions",
                                                      "GetExtensionInfo");

    msg << QStringLiteral("focused-window-dbus@flexagoon.com");
    QDBusMessage response = bus.call(msg);

    if (response.type() != QDBusMessage::ReplyMessage || response.arguments().isEmpty()) {
        qCWarning(worktimeUtilities) << "GetExtensionInfo D-Bus call failed:" << response.errorMessage();
        return false;
    }

    const QVariantMap info = qdbus_cast<QVariantMap>(response.arguments().constFirst());
    return info.value("state").toUInt() == 1;
}

void Utilities::installGNOMEFocusedWindowDBus()
{
    qCInfo(worktimeUtilities) << "installing GNOME focused-window D-Bus extension";

    QDBusConnection bus = QDBusConnection::sessionBus();

    QDBusMessage msg = QDBusMessage::createMethodCall(s_gnomeExtensionsService,
                                                      "/org/gnome/Shell/Extensions",
                                                      "org.gnome.Shell.Extensions",
                                                      "InstallRemoteExtension");

    msg << QStringLiteral("focused-window-dbus@flexagoon.com");
    QDBusMessage response = bus.call(msg);

    if (response.type() != QDBusMessage::ReplyMessage) {
        qCWarning(worktimeUtilities) << "InstallRemoteExtension D-Bus call failed:" << response.errorMessage();
    }
}

void Utilities::enableGNOMEFocusedWindowDBus()
{
    qCInfo(worktimeUtilities) << "enabling GNOME focused-window D-Bus extension";

    QDBusConnection bus = QDBusConnection::sessionBus();

    QDBusMessage msg = QDBusMessage::createMethodCall(s_gnomeExtensionsService,
                                                      "/org/gnome/Shell/Extensions",
                                                      "org.gnome.Shell.Extensions",
                                                      "EnableExtension");

    msg << QStringLiteral("focused-window-dbus@flexagoon.com");
    QDBusMessage response = bus.call(msg);

    if (response.type() != QDBusMessage::ReplyMessage) {
        qCWarning(worktimeUtilities) << "EnableExtension D-Bus call failed:" << response.errorMessage();
    }
}

#endif

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)

void Utilities::showNotification(const QString &title, const QString &message)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(s_notificationsService,
                                                      "/org/freedesktop/Notifications",
                                                      "org.freedesktop.Notifications",
                                                      "Notify");

    msg << QStringLiteral("WorkTime") << quint32(0) << QStringLiteral("io.github.filesfm.worktime") << title << message
        << QStringList() << QVariantMap() << qint32(-1);

    QDBusMessage response = QDBusConnection::sessionBus().call(msg);

    if (response.type() != QDBusMessage::ReplyMessage)
        qCWarning(worktimeUtilities) << "Notify D-Bus call failed:" << response.errorMessage();
}

#elif defined(Q_OS_WIN)

void Utilities::showNotification(const QString &title, const QString &message)
{
    HWND hwnd = CreateWindowW(L"STATIC", L"", 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
    HICON hIcon = (HICON)LoadImageW(nullptr, L"icon.ico", IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);

    NOTIFYICONDATAW nid = {sizeof(nid)};
    nid.hWnd = hwnd;
    nid.uFlags = NIF_ICON | NIF_INFO;
    nid.hIcon = hIcon;
    nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
    wcsncpy_s(nid.szInfoTitle, reinterpret_cast<const wchar_t *>(title.utf16()), _TRUNCATE);
    wcsncpy_s(nid.szInfo, reinterpret_cast<const wchar_t *>(message.utf16()), _TRUNCATE);

    Shell_NotifyIconW(NIM_ADD, &nid);

    // Clean up asynchronously instead of blocking this thread with Sleep():
    // this thread also runs ActivityMonitor's global low-level keyboard/mouse
    // hooks (see activitymonitor.cpp), which Windows calls synchronously on
    // the installing thread for every system-wide input event - blocking it
    // for 5s caused system-wide input lag, not just an app freeze.
    QTimer::singleShot(5000, qApp, [nid, hwnd, hIcon]() mutable {
        Shell_NotifyIconW(NIM_DELETE, &nid);
        DestroyIcon(hIcon);
        DestroyWindow(hwnd);
    });
}

#elif defined(Q_OS_MACOS)

// Implemented in utilities_mac.mm

#endif
