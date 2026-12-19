// Android implementation of ActivityMonitor.
//
// Android gives apps no way to observe input aimed at other apps, so "the
// user is active" is approximated as "the screen is on and unlocked", polled
// every few seconds. Each positive poll emits activityDetected(), which keeps
// MainController's inactivity timer from expiring; turning the screen off or
// locking the device lets it expire as usual.

#include "activitymonitor.hpp"

#include <QCoreApplication>
#include <QJniObject>
#include <QTimer>

namespace {

constexpr int kPollIntervalMs = 5000;

bool isUserPresent()
{
    return QJniObject::callStaticMethod<jboolean>("io/github/filesfm/worktime/WorkTimeAndroid",
                                                  "isUserPresent",
                                                  "(Landroid/content/Context;)Z",
                                                  QJniObject(QNativeInterface::QAndroidApplication::context()).object());
}

} // namespace

void ActivityMonitor::start()
{
    if (m_running)
        return;

    if (!m_pollTimer) {
        m_pollTimer = new QTimer(this);
        m_pollTimer->setInterval(kPollIntervalMs);
        connect(m_pollTimer, &QTimer::timeout, this, [this]() {
            if (isUserPresent())
                emit activityDetected();
        });
    }

    m_pollTimer->start();
    m_running = true;
}

void ActivityMonitor::stop()
{
    if (!m_running)
        return;

    m_pollTimer->stop();
    m_running = false;
}
