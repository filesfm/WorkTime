package io.github.filesfm.worktime;

import android.app.Notification;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

/**
 * Foreground service that runs while tracking is switched on. It does no work
 * itself: its ongoing notification just raises the process to foreground
 * priority, so Android neither kills nor freezes the Qt event loop (and with
 * it WorkTime's sending timer) while the user works in other apps.
 */
public class TrackingService extends Service {
    private static final int NOTIFICATION_ID = 1;

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        WorkTimeAndroid.ensureChannels(this);
        Notification notification = new Notification.Builder(this, WorkTimeAndroid.TRACKING_CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_stat_worktime)
            .setContentTitle(getString(R.string.tracking_notification_title))
            .setContentText(getString(R.string.tracking_notification_text))
            .setContentIntent(WorkTimeAndroid.openAppIntent(this))
            .setOngoing(true)
            .build();
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE)
                startForeground(NOTIFICATION_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            else
                startForeground(NOTIFICATION_ID, notification);
        } catch (Exception e) {
            Log.w("WorkTime", "startForeground failed", e);
            stopSelf();
        }
        // The native side starts the service again on its next launch; a
        // restart without it would only show a notification with nothing behind it.
        return START_NOT_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
