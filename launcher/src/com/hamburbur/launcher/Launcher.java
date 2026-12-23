package com.hamburbur.launcher;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.net.UnknownHostException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.function.Consumer;

final class Launcher {
    private static final String LOADER = "libmain.so";
    private static final String ORIGINAL = "libmain_original.so";
    private static final String IN_APK = "lib/arm64-v8a/libmain.so";
    private static final int LOG_LINES = 60;
    private static final long SPARE_BYTES = 50L << 20;

    private final Context context;
    private final Consumer<String> show;
    private final ExecutorService jobs = Executors.newSingleThreadExecutor();
    private final ExecutorService checks = Executors.newFixedThreadPool(2);
    private final ArrayDeque<String> log = new ArrayDeque<>();
    private final Root root = new Root();
    private final File work;

    private String rootState = "wait";
    private String rootText = "Checking";
    private String gameState = "wait";
    private String gameText = "Checking";
    private String menuState = "wait";
    private String menuText = "Checking";
    private boolean loaderInstalled;
    private boolean menuInstalled;
    private boolean newestInstalled;
    private boolean busy;
    private int percent = -1;
    private PackageInfo game;
    private Release release;

    Launcher(Context context, Consumer<String> show) {
        this.context = context;
        this.show = show;
        work = new File(context.getFilesDir(), "work");
    }

    void refresh() {
        start(this::check);
    }

    void patch() {
        start(() -> {
            if (!root.ready() || game == null || release == null) check();
            if (!root.ready() || game == null || release == null) throw new IOException("Fix the red parts, then press Patch again");
            File menu = menuFile();
            if (!menu.isFile() || !release.sha256.equals(Files.sha256(menu))) {
                long space = work.getUsableSpace();
                if (space < release.size * 3 + SPARE_BYTES) throw new IOException("There is not enough free space on your headset");
                note("Downloading " + release.name + " from GitHub");
                Files.download(release, menu, total -> progress((int) (total * 100 / Math.max(release.size, 1))));
                progress(-1);
            }
            prepare();
            run("patch.sh");
            note("Patched. Open Animal Company and press Y");
            readInstalled();
        });
    }

    void unpatch() {
        start(() -> {
            if (!root.ready() || game == null) check();
            if (!root.ready() || game == null) throw new IOException("Superuser and Animal Company are both needed to unpatch");
            prepare();
            run("unpatch.sh");
            note("Unpatched. Your menu settings were kept");
            readInstalled();
        });
    }

    synchronized void note(String text) {
        if (log.size() >= LOG_LINES) log.removeFirst();
        log.addLast(text);
        publish();
    }

    private interface Job {
        void run() throws Exception;
    }

    private synchronized void start(Job job) {
        if (busy) return;
        busy = true;
        publish();
        jobs.execute(() -> {
            try {
                job.run();
            } catch (UnknownHostException offline) {
                note("No internet. Connect your headset and try again");
            } catch (Exception problem) {
                note(problem.getMessage() == null ? problem.toString() : problem.getMessage());
            } finally {
                synchronized (this) {
                    busy = false;
                    percent = -1;
                    publish();
                }
            }
        });
    }

    private void check() throws Exception {
        synchronized (this) {
            rootState = gameState = menuState = "wait";
            rootText = gameText = menuText = "Checking";
            publish();
        }
        findGame();
        Future<?> rootCheck = checks.submit(this::findRoot);
        Future<?> menuCheck = checks.submit(this::findMenu);
        rootCheck.get();
        menuCheck.get();
        readInstalled();
    }

    private void findRoot() {
        boolean found = root.check();
        synchronized (this) {
            rootState = found ? "ok" : "bad";
            rootText = found ? "Ready" : "Not allowed yet. Allow Hamburbur.AC in your root app, then press Refresh";
            publish();
        }
    }

    private synchronized void findGame() {
        try {
            game = context.getPackageManager().getPackageInfo(Script.GAME, 0);
            gameState = "ok";
            gameText = "Version " + game.versionName;
        } catch (PackageManager.NameNotFoundException missing) {
            game = null;
            gameState = "bad";
            gameText = "Not installed";
        }
        publish();
    }

    private void findMenu() {
        Release found = null;
        String text = "No release with " + Release.FILE + " on GitHub";
        try {
            found = Release.newest(Files.read(Release.LIST));
            if (found != null) text = found.name + ", " + (found.size >> 20) + " MB";
        } catch (UnknownHostException offline) {
            text = "No internet. Connect your headset, then press Refresh";
        } catch (IOException | JSONException problem) {
            text = problem.getMessage();
        }
        synchronized (this) {
            release = found;
            menuState = found == null ? "bad" : "ok";
            menuText = text;
            publish();
        }
    }

    private void readInstalled() throws Exception {
        if (!root.ready() || game == null) return;
        prepare();
        boolean loader = false;
        List<String> menus = new ArrayList<>();
        for (String line : root.run(script("status.sh"), line -> {})) {
            if (line.equals("loader: yes")) loader = true;
            if (line.startsWith("menu: ")) menus.add(line.substring(6));
        }
        synchronized (this) {
            loaderInstalled = loader;
            menuInstalled = !menus.isEmpty() && !menus.contains("none");
            newestInstalled = menuInstalled && release != null && Collections.frequency(menus, release.sha256) == menus.size();
            publish();
        }
    }

    private void prepare() throws IOException {
        if (!work.isDirectory() && !work.mkdirs()) throw new IOException("Could not make the work folder");
        try (InputStream input = context.getAssets().open(LOADER)) {
            Files.write(new File(work, LOADER), input);
        }
        ApplicationInfo info = game.applicationInfo;
        List<String> apks = new ArrayList<>();
        apks.add(info.sourceDir);
        if (info.splitSourceDirs != null) Collections.addAll(apks, info.splitSourceDirs);
        for (String apk : apks) {
            if (Files.extract(new File(apk), IN_APK, new File(work, ORIGINAL))) return;
        }
        throw new IOException("This Animal Company version has no " + LOADER);
    }

    private String script(String name) throws IOException {
        String text = Script.build(asset("common.sh"), asset(name), game.applicationInfo.nativeLibraryDir, work.getPath(), "/data/user");
        File file = new File(work, "run.sh");
        Files.write(file, new ByteArrayInputStream(text.getBytes(StandardCharsets.UTF_8)));
        return file.getPath();
    }

    private void run(String name) throws IOException {
        String error = Script.error(root.run(script(name), line -> {
            if (line.startsWith("step: ")) note(line.substring(6));
        }));
        if (error != null) throw new IOException(error);
    }

    private String asset(String name) throws IOException {
        try (InputStream input = context.getAssets().open(name)) {
            return Files.text(input);
        }
    }

    private File menuFile() throws IOException {
        if (!work.isDirectory() && !work.mkdirs()) throw new IOException("Could not make the work folder");
        return new File(work, Release.FILE);
    }

    private synchronized void progress(int value) {
        if (percent == value) return;
        percent = value;
        publish();
    }

    private synchronized void publish() {
        try {
            JSONObject state = new JSONObject();
            state.put("root", part(rootState, rootText));
            state.put("game", part(gameState, gameText));
            state.put("menu", part(menuState, menuText));
            state.put("patched", loaderInstalled && menuInstalled);
            state.put("newest", newestInstalled);
            state.put("busy", busy);
            state.put("percent", percent);
            state.put("log", new JSONArray(log));
            show.accept(state.toString());
        } catch (JSONException impossible) {
            throw new IllegalStateException(impossible);
        }
    }

    private static JSONObject part(String state, String text) throws JSONException {
        return new JSONObject().put("state", state).put("text", text);
    }
}
