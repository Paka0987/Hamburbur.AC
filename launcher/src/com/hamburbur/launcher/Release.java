package com.hamburbur.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

final class Release {
    static final String REPO = "Paka0987/Hamburbur.AC";
    static final String LIST = "https://api.github.com/repos/" + REPO + "/releases?per_page=30";
    static final String FILE = "libHamburburAC.so";
    private static final String DOWNLOADS = "https://github.com/" + REPO + "/releases/download/";

    final String name;
    final String date;
    final String url;
    final String sha256;
    final long size;

    private Release(String name, String date, String url, String sha256, long size) {
        this.name = name;
        this.date = date;
        this.url = url;
        this.sha256 = sha256;
        this.size = size;
    }

    static Release newest(String json) throws JSONException {
        JSONArray releases = new JSONArray(json);
        Release newest = null;
        for (int i = 0; i < releases.length(); ++i) {
            JSONObject release = releases.getJSONObject(i);
            if (release.optBoolean("draft") || release.optBoolean("prerelease")) continue;
            Release found = read(release);
            if (found != null && (newest == null || found.date.compareTo(newest.date) > 0)) newest = found;
        }
        return newest;
    }

    private static Release read(JSONObject release) throws JSONException {
        JSONArray assets = release.getJSONArray("assets");
        for (int i = 0; i < assets.length(); ++i) {
            JSONObject asset = assets.getJSONObject(i);
            String url = asset.optString("browser_download_url", "");
            String digest = asset.optString("digest", "");
            if (!FILE.equals(asset.optString("name", "")) || !url.startsWith(DOWNLOADS) || !digest.matches("sha256:[0-9a-f]{64}")) continue;
            String name = release.optString("name", "");
            if (name.isEmpty()) name = release.optString("tag_name", "");
            return new Release(name, release.optString("published_at", ""), url, digest.substring(7), asset.optLong("size"));
        }
        return null;
    }
}
