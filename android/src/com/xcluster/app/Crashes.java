/*
 * xcluster for Android: its last crash kept on the phone (the stack, the versions, the screen - never a text of a conversation:
 * the messages of the errors are left out), offered to the computer at the next start
 */

package com.xcluster.app;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;

import org.json.JSONObject;

final class Crashes {
    private Crashes() {}

    // the screen shown now, named in a report
    static volatile String screen = "background";

    static void watch(Context context) {
        final Context app = context.getApplicationContext();
        final Thread.UncaughtExceptionHandler before = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            try {
                keep(app, trace(error));
            } catch (Throwable lost) {
                // the crash itself first
            }
            if (before != null) before.uncaughtException(thread, error); // Android ends the app as usual
        });
    }

    // the classes and the frames of an error and of its causes: no message (it may quote a page, a session, a file)
    static String trace(Throwable error) {
        StringBuilder out = new StringBuilder();
        for (int depth = 0; error != null && depth < 5; depth++, error = error.getCause()) {
            out.append(depth > 0 ? "caused by " : "").append(error.getClass().getName()).append('\n');
            StackTraceElement[] frames = error.getStackTrace();
            for (int i = 0; i < frames.length && i < 30; i++) out.append("  at ").append(frames[i]).append('\n');
        }
        return out.toString();
    }

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences("xcluster", Context.MODE_PRIVATE);
    }

    // written at once (commit): the process ends right after
    static void keep(Context context, String stack) {
        try {
            JSONObject report = new JSONObject().put("stack", stack.length() > 8000 ? stack.substring(0, 8000) : stack).put("screen", screen)
                .put("version", BuildConfig.VERSION).put("android", Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")")
                .put("phone", Build.MANUFACTURER + " " + Build.MODEL).put("time", System.currentTimeMillis() / 1000);
            prefs(context).edit().putString("crash", report.toString()).commit();
        } catch (Exception e) {
            // not kept
        }
    }

    // the report waiting to be sent, empty: none
    static String last(Context context) {
        return prefs(context).getString("crash", "");
    }

    static void forget(Context context) {
        prefs(context).edit().remove("crash").apply();
    }
}
