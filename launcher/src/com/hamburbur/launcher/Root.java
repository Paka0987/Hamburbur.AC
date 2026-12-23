package com.hamburbur.launcher;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;

final class Root {
    private static final String[] PLACES = {"/data/local/tmp/su", "/system/bin/su", "/system/xbin/su", "/sbin/su", "su"};
    private static final int ASK_SECONDS = 25;
    private static final int RUN_SECONDS = 180;

    private volatile String su;

    boolean ready() {
        return su != null;
    }

    boolean check() {
        su = null;
        for (String place : PLACES) {
            try {
                for (String line : execute(ASK_SECONDS, line -> {}, place, "-c", "id")) {
                    if (!line.contains("uid=0")) continue;
                    su = place;
                    return true;
                }
            } catch (IOException missing) {
                continue;
            }
        }
        return false;
    }

    List<String> run(String script, Consumer<String> onLine) throws IOException {
        if (su == null) throw new IOException("Superuser is not available");
        String file = "'" + script + "'";
        String command = "if nsenter -t 1 -m true 2>/dev/null; then nsenter -t 1 -m sh " + file + "; else sh " + file + "; fi";
        return execute(RUN_SECONDS, onLine, su, "-c", command);
    }

    static List<String> execute(int seconds, Consumer<String> onLine, String... command) throws IOException {
        Process process = new ProcessBuilder(command).redirectErrorStream(true).start();
        process.getOutputStream().close();
        List<String> lines = Collections.synchronizedList(new ArrayList<>());
        Thread reader = new Thread(() -> {
            try (BufferedReader input = new BufferedReader(new InputStreamReader(process.getInputStream(), StandardCharsets.UTF_8))) {
                for (String line = input.readLine(); line != null; line = input.readLine()) {
                    lines.add(line);
                    onLine.accept(line);
                }
            } catch (IOException closed) {
                lines.add("error: The output was cut off");
            }
        });
        reader.start();
        try {
            if (!process.waitFor(seconds, TimeUnit.SECONDS)) {
                process.destroyForcibly();
                throw new IOException("Superuser took too long to answer");
            }
            reader.join(2000);
        } catch (InterruptedException stopped) {
            process.destroyForcibly();
            Thread.currentThread().interrupt();
            throw new IOException("Stopped");
        }
        synchronized (lines) {
            return new ArrayList<>(lines);
        }
    }
}
