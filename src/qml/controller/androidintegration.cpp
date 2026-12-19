#include "androidintegration.hpp"

#include "core/utilities.hpp"

#include <QGuiApplication>

AndroidIntegration::AndroidIntegration(QObject *parent)
    : QObject(parent)
    , m_usageAccessGranted(Utilities::hasUsageAccess())
{
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            refresh();
    });
}

bool AndroidIntegration::usageAccessGranted() const
{
    return m_usageAccessGranted;
}

void AndroidIntegration::openUsageAccessSettings() const
{
    Utilities::openUsageAccessSettings();
}

void AndroidIntegration::refresh()
{
    const bool granted = Utilities::hasUsageAccess();
    if (granted == m_usageAccessGranted)
        return;
    m_usageAccessGranted = granted;
    emit usageAccessGrantedChanged();
}
