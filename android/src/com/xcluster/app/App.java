/*
 * xcluster for Android: what every entry of the app shares (the activity, the watch service, the receivers): its last crash kept
 */

package com.xcluster.app;

import android.app.Application;

public class App extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        Crashes.watch(this);
    }
}
