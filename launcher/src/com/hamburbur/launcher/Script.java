package com.hamburbur.launcher;

import java.util.List;

final class Script {
    static final String GAME = "woosterGames.animalCompany";
    private static final int USERS = 100000;

    private Script() {
    }

    static String build(String common, String body, String libs, String work, int uid) {
        String data = "/data/media/" + uid / USERS + "/Android/data";
        return set("GAME", GAME) + set("LIBS", libs) + set("WORK", work) + set("DATA", data) + set("APP", String.valueOf(uid)) + common + "\n" + body;
    }

    static String error(List<String> lines) {
        String last = "";
        for (String line : lines) {
            if (line.equals("done")) return null;
            if (line.startsWith("error: ")) return line.substring(7);
            if (!line.trim().isEmpty()) last = line;
        }
        return last.isEmpty() ? "The patch steps stopped early" : last;
    }

    private static String set(String name, String value) {
        return name + "='" + value.replace("'", "'\\''") + "'\n";
    }
}
