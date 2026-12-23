package com.hamburbur.launcher;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.DigestInputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.function.LongConsumer;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

final class Files {
    private static final int TIMEOUT = 20000;

    private Files() {
    }

    static void copy(InputStream input, OutputStream output, LongConsumer progress) throws IOException {
        byte[] buffer = new byte[65536];
        long total = 0;
        for (int count = input.read(buffer); count > 0; count = input.read(buffer)) {
            output.write(buffer, 0, count);
            total += count;
            progress.accept(total);
        }
    }

    static String text(InputStream input) throws IOException {
        ByteArrayOutputStream output = new ByteArrayOutputStream();
        copy(input, output, total -> {});
        return new String(output.toByteArray(), StandardCharsets.UTF_8);
    }

    static void write(File file, InputStream input) throws IOException {
        try (OutputStream output = new FileOutputStream(file)) {
            copy(input, output, total -> {});
        }
    }

    static String sha256(File file) throws IOException {
        MessageDigest digest = digest();
        try (InputStream input = new DigestInputStream(new FileInputStream(file), digest)) {
            byte[] buffer = new byte[65536];
            while (input.read(buffer) > 0) {
                continue;
            }
        }
        return hex(digest);
    }

    static String read(String address) throws IOException {
        HttpURLConnection connection = open(address);
        try (InputStream input = connection.getInputStream()) {
            return text(input);
        } finally {
            connection.disconnect();
        }
    }

    static void download(Release release, File target, LongConsumer progress) throws IOException {
        File part = new File(target.getPath() + ".part");
        HttpURLConnection connection = open(release.url);
        MessageDigest digest = digest();
        try (InputStream input = new DigestInputStream(connection.getInputStream(), digest); OutputStream output = new FileOutputStream(part)) {
            copy(input, output, progress);
        } finally {
            connection.disconnect();
        }
        if (!release.sha256.equals(hex(digest))) {
            part.delete();
            throw new IOException("The download is damaged. Press Patch again");
        }
        if (!part.renameTo(target)) throw new IOException("Could not save the download");
    }

    static boolean extract(File apk, String name, File target) throws IOException {
        try (ZipFile zip = new ZipFile(apk)) {
            ZipEntry entry = zip.getEntry(name);
            if (entry == null) return false;
            try (InputStream input = zip.getInputStream(entry)) {
                write(target, input);
            }
            return true;
        }
    }

    private static HttpURLConnection open(String address) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) new URL(address).openConnection();
        connection.setConnectTimeout(TIMEOUT);
        connection.setReadTimeout(TIMEOUT);
        connection.setRequestProperty("User-Agent", "Hamburbur.AC-Launcher");
        int code = connection.getResponseCode();
        if (code == 403 || code == 429) throw new IOException("GitHub is busy. Try again in a few minutes");
        if (code != 200) throw new IOException("GitHub answered with error " + code);
        return connection;
    }

    private static MessageDigest digest() throws IOException {
        try {
            return MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException missing) {
            throw new IOException(missing);
        }
    }

    private static String hex(MessageDigest digest) {
        StringBuilder text = new StringBuilder();
        for (byte value : digest.digest()) text.append(String.format("%02x", value));
        return text.toString();
    }
}
