/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

package io.github.wszqkzqk.pvzportable;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

final class AppUpdateHelper {
    private static final String TAG = "PvZPortableUpdate";
    private static final String UPDATES_SUBDIR = "updates";
    private static final String APK_PREFIX = "pvz-relay-update-";
    private static final String APK_SUFFIX = ".apk";
    private static final String LEGACY_APK_NAME = "pvz-relay-update.apk";
    private static final String PART_SUFFIX = ".part";

    static final int VERIFY_PENDING = 0;
    static final int VERIFY_MATCH = 1;
    static final int VERIFY_MISMATCH = 2;

    private static final ExecutorService EXECUTOR = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "PvZUpdateWorker");
        t.setDaemon(true);
        return t;
    });

    private static final AtomicLong VERIFY_GENERATION = new AtomicLong(0);
    private static final AtomicInteger ACTIVE_DOWNLOADS = new AtomicInteger(0);
    private static volatile int verifyState = VERIFY_MISMATCH;

    private AppUpdateHelper() {}

    static void beginDownload() {
        ACTIVE_DOWNLOADS.incrementAndGet();
    }

    static void endDownload() {
        ACTIVE_DOWNLOADS.updateAndGet(v -> Math.max(0, v - 1));
    }

    static boolean isDownloadActive() {
        return ACTIVE_DOWNLOADS.get() > 0;
    }

    static File getBaseCacheDir(Context context) {
        File dir = context.getCacheDir();
        if (dir == null) {
            dir = context.getExternalCacheDir();
        }
        return dir;
    }

    static File getUpdateDir(Context context) {
        File base = getBaseCacheDir(context);
        if (base == null) {
            return null;
        }
        File dir = new File(base, UPDATES_SUBDIR);
        if (!dir.exists() && !dir.mkdirs() && !dir.isDirectory()) {
            return null;
        }
        return dir;
    }

    static String getTargetApkPath(Context context, String version) {
        File dir = getUpdateDir(context);
        if (dir == null) {
            return "";
        }
        String sanitized = sanitizeVersion(version);
        return new File(dir, APK_PREFIX + sanitized + APK_SUFFIX).getAbsolutePath();
    }

    private static String sanitizeVersion(String version) {
        if (version == null) {
            return "latest";
        }
        String trimmed = version.trim();
        if (trimmed.isEmpty()) {
            return "latest";
        }
        String cleaned = trimmed.replaceAll("[^0-9A-Za-z._-]", "_");
        return cleaned.isEmpty() ? "latest" : cleaned;
    }

    static boolean isValidSha256Hex(String sha256) {
        if (sha256 == null) {
            return false;
        }
        String trimmed = sha256.trim();
        if (trimmed.length() != 64) {
            return false;
        }
        for (int i = 0; i < trimmed.length(); i++) {
            char c = trimmed.charAt(i);
            boolean hex = (c >= '0' && c <= '9')
                || (c >= 'a' && c <= 'f')
                || (c >= 'A' && c <= 'F');
            if (!hex) {
                return false;
            }
        }
        return true;
    }

    static boolean startVerifyCachedApk(Context context, String apkPath, String expectedSha256) {
        if (!isValidSha256Hex(expectedSha256) || apkPath == null || apkPath.isEmpty()) {
            return false;
        }
        final File apkFile = new File(apkPath);
        if (!apkFile.isFile() || apkFile.length() <= 0) {
            if (apkFile.exists()) {
                deleteQuietly(apkFile);
            }
            return false;
        }

        final String targetSha = expectedSha256.trim().toLowerCase(Locale.ROOT);
        final long gen = VERIFY_GENERATION.incrementAndGet();
        verifyState = VERIFY_PENDING;

        EXECUTOR.execute(() -> {
            if (VERIFY_GENERATION.get() != gen) {
                return;
            }
            boolean matched = false;
            try {
                String actual = computeSha256Hex(apkFile, gen);
                matched = actual != null && actual.equalsIgnoreCase(targetSha);
            } catch (IOException | NoSuchAlgorithmException e) {
                Log.w(TAG, "Failed to verify cached APK SHA-256", e);
                matched = false;
            }

            if (VERIFY_GENERATION.get() != gen) {
                return;
            }

            if (matched) {
                verifyState = VERIFY_MATCH;
            } else {
                deleteQuietly(apkFile);
                verifyState = VERIFY_MISMATCH;
            }
        });
        return true;
    }

    static int pollVerifyResult() {
        return verifyState;
    }

    static void cancelVerify() {
        VERIFY_GENERATION.incrementAndGet();
        verifyState = VERIFY_MISMATCH;
    }

    static void cleanupOldUpdatesAsync(Context context, String keepApkPath) {
        final Context appContext = context.getApplicationContext();
        final String keepCanonical = canonicalOrAbsolute(keepApkPath);
        EXECUTOR.execute(() -> cleanupOldUpdatesSync(appContext, keepCanonical));
    }

    static void cleanupOnStartupAsync(Context context) {
        final Context appContext = context.getApplicationContext();
        EXECUTOR.execute(() -> cleanupOnStartupSync(appContext));
    }

    private static boolean isPartFileName(String name) {
        return name.endsWith(PART_SUFFIX) || name.contains(PART_SUFFIX + ".");
    }

    private static void cleanupOldUpdatesSync(Context context, String keepCanonical) {
        File updateDir = getUpdateDir(context);
        if (updateDir != null) {
            File[] files = updateDir.listFiles();
            if (files != null) {
                for (File file : files) {
                    if (!file.isFile()) {
                        continue;
                    }
                    String name = file.getName();
                    String path = canonicalOrAbsolute(file.getAbsolutePath());
                    if (isPartFileName(name)) {
                        if (!isDownloadActive()) {
                            deleteQuietly(file);
                        }
                    } else if (name.endsWith(APK_SUFFIX) && (keepCanonical == null || !keepCanonical.equals(path))) {
                        deleteQuietly(file);
                    }
                }
            }
        }

        File baseDir = getBaseCacheDir(context);
        if (baseDir != null) {
            deleteLegacyUpdateFile(new File(baseDir, LEGACY_APK_NAME), keepCanonical);
            deleteLegacyUpdateFile(new File(baseDir, LEGACY_APK_NAME + PART_SUFFIX), keepCanonical);
        }
        cleanupLegacyExternalCache(context, baseDir, keepCanonical);
    }

    private static void cleanupOnStartupSync(Context context) {
        String installedVersion = getInstalledVersionName(context);
        File updateDir = getUpdateDir(context);
        if (updateDir != null) {
            File[] files = updateDir.listFiles();
            if (files != null) {
                for (File file : files) {
                    if (!file.isFile()) {
                        continue;
                    }
                    String name = file.getName();
                    if (isPartFileName(name)) {
                        if (!isDownloadActive()) {
                            deleteQuietly(file);
                        }
                    } else if (name.endsWith(APK_SUFFIX)) {
                        String cachedVersion = getCachedApkVersion(context, file);
                        if (shouldDeleteCachedApk(installedVersion, cachedVersion)) {
                            deleteQuietly(file);
                        }
                    }
                }
            }
        }

        File baseDir = getBaseCacheDir(context);
        if (baseDir != null) {
            deleteQuietly(new File(baseDir, LEGACY_APK_NAME + PART_SUFFIX));
            File legacyApk = new File(baseDir, LEGACY_APK_NAME);
            if (legacyApk.isFile()) {
                String legacyVersion = getArchiveVersionName(context, legacyApk);
                if (shouldDeleteCachedApk(installedVersion, legacyVersion)) {
                    deleteQuietly(legacyApk);
                }
            }
        }
        cleanupLegacyExternalCache(context, baseDir, null);
    }

    private static void cleanupLegacyExternalCache(Context context, File activeBaseDir, String keepCanonical) {
        File externalCache = context.getExternalCacheDir();
        if (externalCache == null) {
            return;
        }
        String activePath = activeBaseDir != null ? canonicalOrAbsolute(activeBaseDir.getAbsolutePath()) : null;
        String externalPath = canonicalOrAbsolute(externalCache.getAbsolutePath());
        if (externalPath == null || externalPath.equals(activePath)) {
            return;
        }
        File legacyUpdatesDir = new File(externalCache, UPDATES_SUBDIR);
        if (legacyUpdatesDir.isDirectory()) {
            File[] files = legacyUpdatesDir.listFiles();
            if (files != null) {
                for (File file : files) {
                    if (!file.isFile()) {
                        continue;
                    }
                    String name = file.getName();
                    if (name.endsWith(APK_SUFFIX) || name.endsWith(PART_SUFFIX)) {
                        deleteLegacyUpdateFile(file, keepCanonical);
                    }
                }
            }
        }
        deleteLegacyUpdateFile(new File(externalCache, LEGACY_APK_NAME), keepCanonical);
        deleteLegacyUpdateFile(new File(externalCache, LEGACY_APK_NAME + PART_SUFFIX), keepCanonical);
    }

    private static void deleteLegacyUpdateFile(File file, String keepCanonical) {
        if (!file.isFile()) {
            return;
        }
        String path = canonicalOrAbsolute(file.getAbsolutePath());
        if (keepCanonical == null || !keepCanonical.equals(path)) {
            deleteQuietly(file);
        }
    }

    private static boolean shouldDeleteCachedApk(String installedVersion, String cachedVersion) {
        if (cachedVersion == null || cachedVersion.isEmpty()) {
            return true;
        }
        if (installedVersion == null || installedVersion.isEmpty()) {
            return false;
        }
        return compareVersions(installedVersion, cachedVersion) >= 0;
    }

    private static String getInstalledVersionName(Context context) {
        try {
            PackageInfo info = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            return info != null ? info.versionName : null;
        } catch (PackageManager.NameNotFoundException e) {
            return null;
        }
    }

    private static String getCachedApkVersion(Context context, File apkFile) {
        String archiveVersion = getArchiveVersionName(context, apkFile);
        if (archiveVersion != null && !archiveVersion.isEmpty()) {
            return archiveVersion;
        }
        String name = apkFile.getName();
        if (name.startsWith(APK_PREFIX) && name.endsWith(APK_SUFFIX)) {
            String fromName = name.substring(APK_PREFIX.length(), name.length() - APK_SUFFIX.length());
            if (!fromName.isEmpty() && !"latest".equals(fromName)) {
                return fromName;
            }
        }
        return null;
    }

    private static String getArchiveVersionName(Context context, File apkFile) {
        try {
            PackageInfo info = context.getPackageManager().getPackageArchiveInfo(apkFile.getAbsolutePath(), 0);
            return info != null ? info.versionName : null;
        } catch (Exception e) {
            return null;
        }
    }

    private static String computeSha256Hex(File file, long generation) throws IOException, NoSuchAlgorithmException {
        MessageDigest digest = MessageDigest.getInstance("SHA-256");
        byte[] buffer = new byte[64 * 1024];
        try (FileInputStream in = new FileInputStream(file)) {
            int read;
            while ((read = in.read(buffer)) != -1) {
                if (VERIFY_GENERATION.get() != generation) {
                    return null;
                }
                digest.update(buffer, 0, read);
            }
        }
        byte[] hash = digest.digest();
        StringBuilder sb = new StringBuilder(hash.length * 2);
        for (byte b : hash) {
            sb.append(Character.forDigit((b >> 4) & 0xF, 16));
            sb.append(Character.forDigit(b & 0xF, 16));
        }
        return sb.toString();
    }

    private static String canonicalOrAbsolute(String path) {
        if (path == null || path.isEmpty()) {
            return null;
        }
        File file = new File(path);
        try {
            return file.getCanonicalPath();
        } catch (IOException e) {
            return file.getAbsolutePath();
        }
    }

    private static void deleteQuietly(File file) {
        if (file != null && file.exists() && !file.delete()) {
            Log.w(TAG, "Failed to delete file: " + file.getAbsolutePath());
        }
    }

    // Mirrors RelayUpdate::CompareVersions in C++.
    static int compareVersions(String left, String right) {
        ParsedVersion a = parseVersion(left);
        ParsedVersion b = parseVersion(right);
        for (int i = 0; i < 4; i++) {
            if (a.core[i] != b.core[i]) {
                return Long.compare(a.core[i], b.core[i]);
            }
        }
        return comparePrerelease(a.prerelease, b.prerelease);
    }

    private static final class ParsedVersion {
        final long[] core = new long[4];
        String prerelease = "";
    }

    private static ParsedVersion parseVersion(String version) {
        ParsedVersion parsed = new ParsedVersion();
        if (version == null) {
            return parsed;
        }
        String v = version.trim();
        if (!v.isEmpty() && (v.charAt(0) == 'v' || v.charAt(0) == 'V')) {
            v = v.substring(1);
        }
        int plus = v.indexOf('+');
        if (plus >= 0) {
            v = v.substring(0, plus);
        }
        int dash = v.indexOf('-');
        if (dash >= 0) {
            parsed.prerelease = v.substring(dash + 1);
            v = v.substring(0, dash);
        }
        String[] parts = v.split("\\.", -1);
        for (int i = 0; i < Math.min(4, parts.length); i++) {
            if (parts[i].isEmpty()) {
                break;
            }
            try {
                parsed.core[i] = Long.parseLong(parts[i]);
            } catch (NumberFormatException e) {
                break;
            }
        }
        return parsed;
    }

    private static int comparePrerelease(String left, String right) {
        if (left.isEmpty() || right.isEmpty()) {
            return Boolean.compare(left.isEmpty(), right.isEmpty());
        }
        String[] aParts = left.split("\\.", -1);
        String[] bParts = right.split("\\.", -1);
        int len = Math.min(aParts.length, bParts.length);
        for (int i = 0; i < len; i++) {
            String a = aParts[i];
            String b = bParts[i];
            if (a.isEmpty() || b.isEmpty()) {
                return a.compareTo(b);
            }
            boolean aNum = isAllDigits(a);
            boolean bNum = isAllDigits(b);
            if (aNum != bNum) {
                return aNum ? -1 : 1;
            }
            if (aNum) {
                a = stripLeadingZeros(a);
                b = stripLeadingZeros(b);
                if (a.length() != b.length()) {
                    return Integer.compare(a.length(), b.length());
                }
            }
            int cmp = a.compareTo(b);
            if (cmp != 0) {
                return cmp;
            }
        }
        return Integer.compare(aParts.length, bParts.length);
    }

    private static boolean isAllDigits(String s) {
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c < '0' || c > '9') {
                return false;
            }
        }
        return true;
    }

    private static String stripLeadingZeros(String s) {
        int idx = 0;
        while (idx < s.length() && s.charAt(idx) == '0') {
            idx++;
        }
        return s.substring(idx);
    }
}
