package com.hamburbur.launcher;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.Intent;
import android.media.MediaPlayer;
import android.os.Bundle;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;

public final class MainActivity extends Activity {
    private static final String PAGE = "file:///android_asset/index.html";

    private WebView page;
    private Launcher launcher;
    private MediaPlayer sound;

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        page = new WebView(this);
        page.setBackgroundColor(getColor(R.color.background));
        page.getSettings().setJavaScriptEnabled(true);
        page.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return true;
            }
        });
        launcher = new Launcher(getApplicationContext(), state -> runOnUiThread(() -> {
            if (page != null) page.evaluateJavascript("show(" + state + ")", null);
        }));
        page.addJavascriptInterface(new Buttons(), "Native");
        setContentView(page);
        page.loadUrl(PAGE);
    }

    @Override
    protected void onDestroy() {
        stopSound();
        page.destroy();
        page = null;
        super.onDestroy();
    }

    private void playSound() {
        stopSound();
        sound = MediaPlayer.create(this, R.raw.loading);
        if (sound == null) return;
        sound.setOnCompletionListener(player -> stopSound());
        sound.start();
    }

    private void stopSound() {
        if (sound != null) sound.release();
        sound = null;
    }

    private void play() {
        Intent intent = getPackageManager().getLaunchIntentForPackage(Script.GAME);
        if (intent == null) launcher.note("Animal Company is not installed");
        else startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    private final class Buttons {
        @JavascriptInterface
        public void ready() {
            runOnUiThread(MainActivity.this::playSound);
            launcher.refresh();
        }

        @JavascriptInterface
        public void refresh() {
            launcher.refresh();
        }

        @JavascriptInterface
        public void patch() {
            launcher.patch();
        }

        @JavascriptInterface
        public void unpatch() {
            launcher.unpatch();
        }

        @JavascriptInterface
        public void sounds() {
            launcher.importSounds();
        }

        @JavascriptInterface
        public void play() {
            runOnUiThread(MainActivity.this::play);
        }
    }
}
