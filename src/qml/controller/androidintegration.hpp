#pragma once

#include <QObject>

/*!
 * \brief Android-only state and actions for the QML UI, exposed to it as the
 * `androidIntegration` context property (set only on Android).
 *
 * Covers "Usage access", the special permission WorkTime needs on Android to
 * name the foreground app (the counterpart of the desktop's focused window
 * title). The user can only grant it in system settings, so its state is
 * re-read whenever WorkTime comes back to the foreground.
 */
class AndroidIntegration final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool usageAccessGranted READ usageAccessGranted NOTIFY usageAccessGrantedChanged)

public:
    explicit AndroidIntegration(QObject *parent = nullptr);

    //! \brief Whether "Usage access" is granted, as of the last time WorkTime became active.
    bool usageAccessGranted() const;

    //! \brief Opens the system screen where "Usage access" is granted.
    Q_INVOKABLE void openUsageAccessSettings() const;

signals:
    void usageAccessGrantedChanged();

private:
    void refresh();

    bool m_usageAccessGranted = false;
};
