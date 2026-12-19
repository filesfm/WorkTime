#pragma once

#include <QHash>
#include <QLoggingCategory>
#include <QObject>

#include <memory>

class QSocketNotifier;
class QTimer;

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
struct udev;
struct udev_monitor;
class QDBusInterface;
#endif

Q_DECLARE_LOGGING_CATEGORY(worktimeActivityMonitor)

/*!
 * \brief Emits activityDetected() on any global keyboard or mouse input,
 * even while no Worktime window has focus.
 */
#if defined(BUILD_TESTING)
class ActivityMonitor : public QObject
#else
class ActivityMonitor final : public QObject
#endif
{
    Q_OBJECT

public:
    /*!
     * \brief Constructs the monitor without installing any hook yet (see start()).
     * \par Cyclomatic complexity: 1
     */
    explicit ActivityMonitor(QObject *parent = nullptr);
    /*!
     * \brief Calls stop() to release the platform hook, if still installed.
     * \par Cyclomatic complexity: 1
     */
    ~ActivityMonitor() override;

    /*!
     * \brief Installs the platform-specific global input hook. No-op if already running.
     */
    void start();
    /*!
     * \brief Removes the platform-specific global input hook. No-op if not running.
     */
    void stop();

signals:
    /*! \brief Emitted on any global key press/release or mouse click/move/scroll. */
    void activityDetected();

#if defined(BUILD_TESTING)
protected:
#else
private:
#endif
#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
    // GNOME/Mutter session: no /dev/input access needed, so no "input" group
    // membership is required. Preferred whenever available.
    bool startGnomeIdleMonitor();
    void stopGnomeIdleMonitor();
    void armGnomeUserActiveWatch();

    // KDE Plasma session: KIdleTime (KF6::IdleTime) catches the next input
    // event via the compositor's idle protocol, so no "input" group membership
    // is required. Only available when built with KF6IdleTime.
    bool startKdeIdleMonitor();
    void stopKdeIdleMonitor() const;
    void armKdeResumeWatch() const;

    // Fallback for desktops without an idle monitor above: reads
    // /dev/input/event* directly, which requires "input" group membership
    // (or an equivalent udev ACL) on most distros.
    void scanInputDevices();
    void addInputDevice(const QString &devNode);
    void removeInputDevice(const QString &devNode);
    void readInputDevice(int fd);
    void readUdevMonitor();

    //! \brief D-Bus destination startGnomeIdleMonitor() talks to; overridable in tests.
    static QString s_gnomeIdleMonitorService;

    std::unique_ptr<QDBusInterface> m_gnomeIdleMonitor;
    uint m_gnomeWatchId = 0;
    bool m_usingGnomeIdleMonitor = false;
    bool m_usingKdeIdleMonitor = false;

    udev *m_udev = nullptr;
    udev_monitor *m_udevMonitor = nullptr;
    std::unique_ptr<QSocketNotifier> m_udevMonitorNotifier;
    QHash<QString, QSocketNotifier *> m_deviceNotifiers;
#elif defined(Q_OS_WIN)
    void *m_keyboardHook = nullptr;
    void *m_mouseHook = nullptr;
#elif defined(Q_OS_MACOS)
    void *m_eventTap = nullptr;
    void *m_runLoopSource = nullptr;
#elif defined(Q_OS_ANDROID)
    // Android lets no app observe other apps' input, so activity is
    // approximated as "screen on and unlocked", polled by this timer
    // (parented to the monitor). See activitymonitor_android.cpp.
    QTimer *m_pollTimer = nullptr;
#endif

    bool m_running = false;

#if (defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)) && !defined(Q_OS_ANDROID)
#    if defined(BUILD_TESTING)
protected slots:
#    else
private slots:
#    endif
    void handleGnomeIdleWatchFired(uint watchId);
    void handleKdeResumingFromIdle();
#endif
};
