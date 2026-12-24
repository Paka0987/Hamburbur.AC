package com.hamburbur.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Pattern;

final class Sound {
    static final String LIST = "https://api.github.com/repos/" + Release.REPO + "/contents/Emote-Sounds";
    private static final String DOWNLOADS = "https://raw.githubusercontent.com/" + Release.REPO + "/";
    private static final Pattern SAFE = Pattern.compile("[^./\\\\\\p{Cntrl}][^/\\\\\\p{Cntrl}]{0,120}");
    private static final Pattern KIND = Pattern.compile(".+\\.(mp3|ogg|wav|m4a)");
    private static final long LARGEST = 40L << 20;

    final String name;
    final String url;
    final String sha1;
    final long size;

    private Sound(String name, String url, String sha1, long size) {
        this.name = name;
        this.url = url;
        this.sha1 = sha1;
        this.size = size;
    }

    static boolean named(String name) {
        return SAFE.matcher(name).matches() && KIND.matcher(name.toLowerCase(Locale.ROOT)).matches();
    }

    static List<Sound> all(String json) throws JSONException {
        JSONArray files = new JSONArray(json);
        List<Sound> sounds = new ArrayList<>();
        for (int i = 0; i < files.length(); ++i) {
            JSONObject file = files.getJSONObject(i);
            String name = file.optString("name", "");
            String url = file.optString("download_url", "");
            String sha1 = file.optString("sha", "");
            long size = file.optLong("size");
            if (!"file".equals(file.optString("type", "")) || !named(name) || !url.startsWith(DOWNLOADS)) continue;
            if (!sha1.matches("[0-9a-f]{40}") || size <= 0 || size > LARGEST) continue;
            sounds.add(new Sound(name, url, sha1, size));
        }
        return sounds;
    }
}
