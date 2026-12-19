package io.github.filesfm.worktime;

import android.Manifest;
import android.app.Activity;
import android.app.AppOpsManager;
import android.app.KeyguardManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.usage.UsageEvents;
import android.app.usage.UsageStatsManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.PowerManager;
import android.os.Process;
import android.provider.Settings;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import android.util.Log;

import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.util.concurrent.atomic.AtomicInteger;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/**
 * Static helpers the native (C++) side of WorkTime calls through JNI for the
 * Android counterparts of its desktop OS integrations: activity detection,
 * the focused-window title, clock-sync checks, notifications, the background
 * keep-alive service and the password store. Every method catches its own
 * failures, so a JNI caller never sees a pending Java exception.
 */
public final class WorkTimeAndroid {
    private static final String TAG = "WorkTime";

    static final String ALERTS_CHANNEL_ID = "alerts";
    static final String TRACKING_CHANNEL_ID = "tracking";

    private static final String KEYSTORE_PROVIDER = "AndroidKeyStore";
    private static final String PASSWORD_KEY_ALIAS = "worktime-password";
    private static final String CREDENTIALS_PREFS = "credentials";
    private static final String PREF_PASSWORD_IV = "password_iv";
    private static final String PREF_PASSWORD_DATA = "password_data";
    private static final int GCM_TAG_BITS = 128;

    // Foreground-app lookups only see events from this window, so the last
    // seen package is remembered for when the user stays in one app longer.
    private static final long USAGE_EVENTS_WINDOW_MS = 10 * 60 * 1000;
    private static String s_lastForegroundPackage = "";

    private static final AtomicInteger s_nextNotificationId = new AtomicInteger(100);

    private WorkTimeAndroid() {}

    // ---- Activity ------------------------------------------------------

    /** Whether the screen is on and unlocked, i.e. someone is using the device. */
    public static boolean isUserPresent(Context context) {
        try {
            PowerManager power = (PowerManager) context.getSystemService(Context.POWER_SERVICE);
            KeyguardManager keyguard = (KeyguardManager) context.getSystemService(Context.KEYGUARD_SERVICE);
            boolean interactive = power != null && power.isInteractive();
            boolean locked = keyguard != null && keyguard.isKeyguardLocked();
            return interactive && !locked;
        } catch (Exception e) {
            Log.w(TAG, "isUserPresent failed", e);
            return false;
        }
    }

    // ---- Focused "window" title -----------------------------------------

    /** Whether the user granted "Usage access", which foregroundAppLabel() needs. */
    @SuppressWarnings("deprecation")
    public static boolean hasUsageAccess(Context context) {
        try {
            AppOpsManager appOps = (AppOpsManager) context.getSystemService(Context.APP_OPS_SERVICE);
            int mode = appOps.checkOpNoThrow(AppOpsManager.OPSTR_GET_USAGE_STATS, Process.myUid(),
                                             context.getPackageName());
            return mode == AppOpsManager.MODE_ALLOWED;
        } catch (Exception e) {
            Log.w(TAG, "hasUsageAccess failed", e);
            return false;
        }
    }

    /** Opens the system screen where the user can grant "Usage access". */
    public static void openUsageAccessSettings(Context context) {
        try {
            Intent intent = new Intent(Settings.ACTION_USAGE_ACCESS_SETTINGS);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            context.startActivity(intent);
        } catch (Exception e) {
            Log.w(TAG, "openUsageAccessSettings failed", e);
        }
    }

    /**
     * User-visible name of the app in the foreground, the Android stand-in for
     * the desktop's focused window title. Empty without "Usage access".
     */
    @SuppressWarnings("deprecation")
    public static String foregroundAppLabel(Context context) {
        if (!hasUsageAccess(context))
            return "";
        try {
            UsageStatsManager usage = (UsageStatsManager) context.getSystemService(Context.USAGE_STATS_SERVICE);
            long now = System.currentTimeMillis();
            UsageEvents events = usage.queryEvents(now - USAGE_EVENTS_WINDOW_MS, now);
            UsageEvents.Event event = new UsageEvents.Event();
            String packageName = null;
            while (events.hasNextEvent()) {
                events.getNextEvent(event);
                // Same value as ACTIVITY_RESUMED (API 29+).
                if (event.getEventType() == UsageEvents.Event.MOVE_TO_FOREGROUND)
                    packageName = event.getPackageName();
            }
            synchronized (WorkTimeAndroid.class) {
                if (packageName != null)
                    s_lastForegroundPackage = packageName;
                packageName = s_lastForegroundPackage;
            }
            if (packageName.isEmpty())
                return "";

            PackageManager pm = context.getPackageManager();
            try {
                ApplicationInfo info = pm.getApplicationInfo(packageName, 0);
                return pm.getApplicationLabel(info).toString();
            } catch (PackageManager.NameNotFoundException e) {
                return packageName;
            }
        } catch (Exception e) {
            Log.w(TAG, "foregroundAppLabel failed", e);
            return "";
        }
    }

    // ---- Clock sync -------------------------------------------------------

    /** Whether "Set time automatically" is on. Fails open, like the desktop checks. */
    public static boolean isAutoTimeEnabled(Context context) {
        try {
            return Settings.Global.getInt(context.getContentResolver(), Settings.Global.AUTO_TIME, 1) != 0;
        } catch (Exception e) {
            Log.w(TAG, "isAutoTimeEnabled failed", e);
            return true;
        }
    }

    // ---- Notifications ----------------------------------------------------

    /** Asks for the notification permission on Android 13+, if not granted yet. */
    public static void requestNotificationPermission(Context context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU || !(context instanceof Activity))
            return;
        final Activity activity = (Activity) context;
        if (activity.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED)
            return;
        activity.runOnUiThread(() -> {
            try {
                activity.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 1);
            } catch (Exception e) {
                Log.w(TAG, "requestPermissions failed", e);
            }
        });
    }

    static void ensureChannels(Context context) {
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(
            ALERTS_CHANNEL_ID, context.getString(R.string.alerts_channel_name),
            NotificationManager.IMPORTANCE_DEFAULT));
        manager.createNotificationChannel(new NotificationChannel(
            TRACKING_CHANNEL_ID, context.getString(R.string.tracking_channel_name),
            NotificationManager.IMPORTANCE_LOW));
    }

    /** Intent that brings WorkTime's window back to the front. */
    static PendingIntent openAppIntent(Context context) {
        Intent launch = context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
        if (launch == null)
            return null;
        launch.addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return PendingIntent.getActivity(context, 0, launch,
                                         PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
    }

    /** Posts a regular notification, the counterpart of the desktop notifications. */
    public static void showNotification(Context context, String title, String message) {
        try {
            ensureChannels(context);
            Notification notification = new Notification.Builder(context, ALERTS_CHANNEL_ID)
                .setSmallIcon(R.drawable.ic_stat_worktime)
                .setContentTitle(title)
                .setContentText(message)
                .setStyle(new Notification.BigTextStyle().bigText(message))
                .setContentIntent(openAppIntent(context))
                .setAutoCancel(true)
                .build();
            context.getSystemService(NotificationManager.class)
                .notify(s_nextNotificationId.getAndIncrement(), notification);
        } catch (Exception e) {
            Log.w(TAG, "showNotification failed", e);
        }
    }

    // ---- Background keep-alive ------------------------------------------

    /**
     * Starts or stops TrackingService, the foreground service that keeps the
     * process running (and so sending) while the user works in other apps.
     */
    public static void setKeepAlive(Context context, boolean keepAlive) {
        try {
            Intent intent = new Intent(context, TrackingService.class);
            if (keepAlive)
                context.startForegroundService(intent);
            else
                context.stopService(intent);
        } catch (Exception e) {
            Log.w(TAG, "setKeepAlive(" + keepAlive + ") failed", e);
        }
    }

    // ---- Password store ---------------------------------------------------

    private static SecretKey passwordKey(boolean create) throws Exception {
        KeyStore keyStore = KeyStore.getInstance(KEYSTORE_PROVIDER);
        keyStore.load(null);
        if (keyStore.containsAlias(PASSWORD_KEY_ALIAS))
            return ((KeyStore.SecretKeyEntry) keyStore.getEntry(PASSWORD_KEY_ALIAS, null)).getSecretKey();
        if (!create)
            return null;

        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, KEYSTORE_PROVIDER);
        generator.init(new KeyGenParameterSpec.Builder(
                           PASSWORD_KEY_ALIAS, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                           .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                           .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                           .setKeySize(256)
                           .build());
        return generator.generateKey();
    }

    private static SharedPreferences credentials(Context context) {
        return context.getSharedPreferences(CREDENTIALS_PREFS, Context.MODE_PRIVATE);
    }

    /** The stored password, or null if none is stored or it can't be decrypted. */
    public static synchronized String readPassword(Context context) {
        try {
            SharedPreferences prefs = credentials(context);
            String iv = prefs.getString(PREF_PASSWORD_IV, null);
            String data = prefs.getString(PREF_PASSWORD_DATA, null);
            if (iv == null || data == null)
                return null;
            SecretKey key = passwordKey(false);
            if (key == null)
                return null;

            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.DECRYPT_MODE, key,
                        new GCMParameterSpec(GCM_TAG_BITS, Base64.decode(iv, Base64.NO_WRAP)));
            byte[] plain = cipher.doFinal(Base64.decode(data, Base64.NO_WRAP));
            return new String(plain, StandardCharsets.UTF_8);
        } catch (Exception e) {
            Log.w(TAG, "readPassword failed", e);
            return null;
        }
    }

    /** Encrypts the password with a key held by the Android Keystore and stores it. */
    public static synchronized boolean writePassword(Context context, String password) {
        try {
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.ENCRYPT_MODE, passwordKey(true));
            byte[] encrypted = cipher.doFinal(password.getBytes(StandardCharsets.UTF_8));
            return credentials(context)
                .edit()
                .putString(PREF_PASSWORD_IV, Base64.encodeToString(cipher.getIV(), Base64.NO_WRAP))
                .putString(PREF_PASSWORD_DATA, Base64.encodeToString(encrypted, Base64.NO_WRAP))
                .commit();
        } catch (Exception e) {
            Log.w(TAG, "writePassword failed", e);
            return false;
        }
    }

    /** Removes the stored password; succeeds if there was none. */
    public static synchronized boolean deletePassword(Context context) {
        try {
            return credentials(context).edit().remove(PREF_PASSWORD_IV).remove(PREF_PASSWORD_DATA).commit();
        } catch (Exception e) {
            Log.w(TAG, "deletePassword failed", e);
            return false;
        }
    }
}
