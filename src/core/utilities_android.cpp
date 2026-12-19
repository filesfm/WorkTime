// Android implementations of Utilities. The platform work is done by the Java
// class io.github.filesfm.worktime.WorkTimeAndroid
// (resource/android/src/...), called here through JNI.

#include "utilities.hpp"

#include <QCoreApplication>
#include <QJniObject>

namespace {

constexpr auto kHelperClass = "io/github/filesfm/worktime/WorkTimeAndroid";

QJniObject androidContext()
{
    return QJniObject(QNativeInterface::QAndroidApplication::context());
}

} // namespace

QString Utilities::focusedWindowTitle()
{
    // Android has no focused window title another app may read; the closest
    // equivalent is the name of the app in the foreground.
    return QJniObject::callStaticObjectMethod(kHelperClass,
                                              "foregroundAppLabel",
                                              "(Landroid/content/Context;)Ljava/lang/String;",
                                              androidContext().object())
        .toString();
}

bool Utilities::isClockSyncEnabled()
{
    return QJniObject::callStaticMethod<jboolean>(kHelperClass,
                                                  "isAutoTimeEnabled",
                                                  "(Landroid/content/Context;)Z",
                                                  androidContext().object());
}

void Utilities::showNotification(const QString &title, const QString &message)
{
    const QJniObject javaTitle = QJniObject::fromString(title);
    const QJniObject javaMessage = QJniObject::fromString(message);
    QJniObject::callStaticMethod<void>(kHelperClass,
                                       "showNotification",
                                       "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V",
                                       androidContext().object(),
                                       javaTitle.object<jstring>(),
                                       javaMessage.object<jstring>());
}

void Utilities::setKeepAlive(bool keepAlive)
{
    qCInfo(worktimeUtilities) << (keepAlive ? "starting" : "stopping") << "the tracking foreground service";
    QJniObject::callStaticMethod<void>(kHelperClass,
                                       "setKeepAlive",
                                       "(Landroid/content/Context;Z)V",
                                       androidContext().object(),
                                       jboolean(keepAlive));
}

void Utilities::requestNotificationPermission()
{
    QJniObject::callStaticMethod<void>(kHelperClass,
                                       "requestNotificationPermission",
                                       "(Landroid/content/Context;)V",
                                       androidContext().object());
}

bool Utilities::hasUsageAccess()
{
    return QJniObject::callStaticMethod<jboolean>(kHelperClass,
                                                  "hasUsageAccess",
                                                  "(Landroid/content/Context;)Z",
                                                  androidContext().object());
}

void Utilities::openUsageAccessSettings()
{
    QJniObject::callStaticMethod<void>(kHelperClass,
                                       "openUsageAccessSettings",
                                       "(Landroid/content/Context;)V",
                                       androidContext().object());
}
