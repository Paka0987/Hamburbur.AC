package com.hamburbur.launcher;

import java.util.List;

final class Script {
    static final String GAME = "woosterGames.animalCompany";

    private Script() {
    }

    static String build(String common, String body, String libs, String work, String data) {
        return set("GAME", GAME) + set("LIBS", libs) + set("WORK", work) + set("DATA", data) + common + "\n" + body;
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
