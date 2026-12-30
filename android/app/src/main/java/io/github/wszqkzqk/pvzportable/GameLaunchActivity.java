// SPDX-License-Identifier: LGPL-3.0-or-later

package io.github.wszqkzqk.pvzportable;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructStat;
import android.util.Log;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.EOFException;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Locale;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public class GameLaunchActivity extends Activity {
    private static final String TAG = "PvZPortable";
    private static final String BUNDLE = "pvz-game-resources.zip";
    private static final String MANIFEST = "properties/resources.xml";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        boolean ready = BuildConfig.BUNDLED_GAME_RESOURCES || hasImportedResources(getExternalFilesDir(null));
        startActivity(new Intent(this, ready ? PvZPortableActivity.class : ResourceImportActivity.class));
        finish();
    }

    static File requireExternalDirectory(Context context) throws IOException {
        File directory = context.getExternalFilesDir(null);
        if (directory == null) {
            throw new IOException("getExternalFilesDir(null) returned null");
        }
        makeDirectory(directory);
        return directory;
    }

    static File bundledResourcesDirectory(Context context) {
        return new File(context.getNoBackupFilesDir(), "pvz-game-resources");
    }

    static File installBundledResources(Context context) throws IOException, PackageManager.NameNotFoundException {
        synchronized (GameLaunchActivity.class) {
            File root = context.getNoBackupFilesDir();
            if (root == null) throw new IOException("getNoBackupFilesDir() returned null");
            makeDirectory(root);
            File installed = bundledResourcesDirectory(context);
            long apkUpdateTime = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).lastUpdateTime;
            String marker = ".apk-" + apkUpdateTime;
            if (new File(installed, marker).isFile()) {
                try {
                    checkBundledResources(installed);
                    return installed;
                } catch (IOException e) {
                    logResourceFailure(installed, e);
                }
            }

            File staging = new File(root, "pvz-game-resources.pending");
            File previous = new File(root, "pvz-game-resources.previous");
            try {
                deleteTree(staging);
                makeDirectory(staging);
                unpackResources(context, staging);
                unpackOptionalPlants(context, staging);
                checkBundledResources(staging);
                File readyMarker = new File(staging, marker);
                if (!readyMarker.createNewFile()) {
                    throw new IOException("Could not create ready marker: " + readyMarker);
                }
                if (installed.exists()) {
                    deleteTree(previous);
                    rename(installed, previous);
                }
                try {
                    rename(staging, installed);
                } catch (IOException e) {
                    if (previous.exists() && !installed.exists()) {
                        try {
                            rename(previous, installed);
                        } catch (IOException restoreError) {
                            e.addSuppressed(restoreError);
                        }
                    }
                    throw e;
                }
            } catch (IOException e) {
                logResourceFailure(staging, e);
                throw e;
            }
            try {
                for (String name : new String[]{"hd.pak", "ext_plants.pak", "ext_zombies.pak", "ext_maps.pak"}) {
                    File oldPack = new File(previous, name);
                    File newPack = new File(installed, name);
                    if (isBundledExtensionPack(name) && new File(installed, "bundled/" + name).isFile()) continue;
                    if (oldPack.isFile() && !newPack.exists()) rename(oldPack, newPack);
                }
                deleteTree(previous);
            } catch (IOException e) {
                Log.w(TAG, "Could not clean up old resources: " + previous, e);
            }
            return installed;
        }
    }

    static boolean isBundledExtensionPack(String name) {
        return "ext_plants.pak".equals(name) || "ext_zombies.pak".equals(name) || "ext_maps.pak".equals(name);
    }

    static boolean hasImportedResources(File root) {
        if (root == null) {
            Log.e(TAG, "getExternalFilesDir(null) returned null");
            return false;
        }
        try {
            checkResources(root);
            return true;
        } catch (IOException e) {
            logResourceFailure(root, e);
            return false;
        }
    }

    private static void checkBundledResources(File root) throws IOException {
        checkResources(root);
        requireNonEmpty(new File(root, "properties/pvz-portable.xml"));
        requireNonEmpty(new File(root, "properties/default.xml"));
        requireNonEmpty(new File(root, "properties/LawnStrings.txt"));
        if (!new File(root, "data").isDirectory()) {
            throw new IOException("Missing resource directory: " + new File(root, "data"));
        }
    }

    private static void checkResources(File root) throws IOException {
        File pakFile = new File(root, "main.pak");
        requireNonEmpty(pakFile);
        if (!new File(root, "properties").isDirectory()) {
            throw new IOException("Missing resource directory: " + new File(root, "properties"));
        }
        long manifestLength = checkPakIndex(pakFile, false);
        if (manifestLength == 0) throw new IOException("Empty " + MANIFEST + " in " + pakFile);
        if (manifestLength < 0) requireNonEmpty(new File(root, MANIFEST));
    }

    static String optionalPakName(File pakFile) throws IOException {
        long kind = checkPakIndex(pakFile, true);
        if (kind == -2) return "ext_plants.pak";
        if (kind == -3) return "ext_maps.pak";
        if (kind == -4) return "ext_zombies.pak";
        return "hd.pak";
    }

    private static long checkPakIndex(File pakFile, boolean hd) throws IOException {
        // Native PakInterface looks in the archive before falling back to loose files.
        try (FileInputStream stream = new FileInputStream(pakFile);
             DataInputStream pak = new DataInputStream(new BufferedInputStream(stream))) {
            long archiveLength = stream.getChannel().size();
            if (archiveLength > Integer.MAX_VALUE) throw new IOException("Oversized PAK: " + pakFile);
            if (readPakInt(pak) != 0xBAC04AC0L || readPakInt(pak) != 0) {
                throw new IOException("Invalid PAK header: " + pakFile);
            }
            long payloadLength = 0;
            long indexLength = 9; // Magic, version and the final record flag.
            long manifestLength = -1;
            Set<String> hdNames = hd ? new HashSet<>() : null;
            while (((pak.readUnsignedByte() ^ 0xF7) & 0x80) == 0) {
                byte[] name = new byte[pak.readUnsignedByte() ^ 0xF7];
                pak.readFully(name);
                for (int i = 0; i < name.length; i++) name[i] ^= (byte) 0xF7;
                long length = readPakInt(pak);
                pak.readLong(); // Timestamp is not used by startup validation.
                indexLength += 2 + name.length + Integer.BYTES + Long.BYTES;
                payloadLength += length;
                if (payloadLength > archiveLength - indexLength) {
                    throw new IOException("Truncated PAK payload: " + pakFile);
                }
                String path = new String(name, StandardCharsets.US_ASCII).replace('\\', '/');
                if (hd && (path.isEmpty() || path.startsWith("/") || path.indexOf(':') >= 0 ||
                    path.indexOf('\0') >= 0 || Arrays.asList(path.split("/")).contains("..") ||
                    hdNames.size() >= 65_536 || !hdNames.add(path.toLowerCase(Locale.ROOT)))) {
                    throw new IOException("Invalid HD PAK index");
                }
                if (manifestLength < 0 && MANIFEST.equalsIgnoreCase(path)) manifestLength = length;
            }
            if (hd && (hdNames.isEmpty() || payloadLength != archiveLength - indexLength)) {
                throw new IOException("Invalid HD PAK length");
            }
            if (hd && hdNames.stream().allMatch(name -> name.startsWith("ext_plants/"))) return -2;
            if (hd && hdNames.stream().allMatch(name -> name.startsWith("ext_maps/"))) return -3;
            if (hd && hdNames.stream().allMatch(name -> name.startsWith("ext_zombies/"))) return -4;
            return manifestLength;
        } catch (EOFException e) {
            throw new IOException("Truncated PAK index: " + pakFile, e);
        }
    }

    private static long readPakInt(DataInputStream pak) throws IOException {
        return (Integer.reverseBytes(pak.readInt()) ^ 0xF7F7F7F7) & 0xffffffffL;
    }

    private static void requireNonEmpty(File file) throws IOException {
        try {
            StructStat status = Os.stat(file.getPath());
            if (!OsConstants.S_ISREG(status.st_mode) || status.st_size <= 0) {
                throw new IOException("Not a non-empty resource file: " + file);
            }
        } catch (ErrnoException e) {
            throw new IOException("Could not stat resource: " + file + " (errno=" + e.errno + ")", e);
        }
    }

    static void rename(File from, File to) throws IOException {
        try {
            Os.rename(from.getPath(), to.getPath());
        } catch (ErrnoException e) {
            throw new IOException("Could not rename " + from + " to " + to + " (errno=" + e.errno + ")", e);
        }
    }

    static void logResourceFailure(File root, Exception error) {
        if (root == null) {
            Log.e(TAG, "Resource directory unavailable", error);
            return;
        }
        Log.e(TAG, "Resource preparation failed at " + root + "; entries=" + Arrays.toString(root.list())
            + "; properties=" + Arrays.toString(new File(root, "properties").list()), error);
    }

    private static boolean assetMatchesFile(Context context, String assetName, File target) throws IOException {
        if (!target.isFile() || target.length() <= 0) return false;
        byte[] assetBuf = new byte[32 * 1024];
        byte[] fileBuf = new byte[32 * 1024];
        long total = 0;
        try (InputStream asset = context.getAssets().open(assetName);
             FileInputStream installed = new FileInputStream(target)) {
            while (true) {
                int assetRead = readChunk(asset, assetBuf);
                int fileRead = readChunk(installed, fileBuf);
                if (assetRead != fileRead) return false;
                if (assetRead == 0) return total > 0;
                for (int i = 0; i < assetRead; i++) {
                    if (assetBuf[i] != fileBuf[i]) return false;
                }
                total += assetRead;
            }
        }
    }

    private static int readChunk(InputStream stream, byte[] buffer) throws IOException {
        int offset = 0;
        while (offset < buffer.length) {
            int count = stream.read(buffer, offset, buffer.length - offset);
            if (count == -1) break;
            offset += count;
        }
        return offset;
    }

    static void installModImages(Context context, File root) {
        String[] modImages = {"mod_assets/images/driftwood.png", "mod_assets/images/driftwood_splinters.png"};
        String[] bushImages = {
            "widescreen_bush/bush_cover.png", "widescreen_bush/bush_cover_night.png",
            "widescreen_bush/bush_base.png", "widescreen_bush/b3_1.png", "widescreen_bush/b3_2.png",
            "widescreen_bush/b3_3.png", "widescreen_bush/b3_4.png", "widescreen_bush/b3_5.png",
            "widescreen_bush/b3_6.png", "widescreen_bush/b3_7.png", "widescreen_bush/b4_1.png",
            "widescreen_bush/b4_2.png", "widescreen_bush/b4_3.png", "widescreen_bush/leaf.png",
            "widescreen_bush/nbush_base.png", "widescreen_bush/nb3_1.png", "widescreen_bush/nb3_2.png",
            "widescreen_bush/nb3_3.png", "widescreen_bush/nb3_4.png", "widescreen_bush/nb3_5.png",
            "widescreen_bush/nb3_6.png", "widescreen_bush/nb3_7.png", "widescreen_bush/nb4_1.png",
            "widescreen_bush/nb4_2.png", "widescreen_bush/nb4_3.png", "widescreen_bush/nleaf.png"
        };
        String[] uiImages = listAssetPngs(context, "ui");
        String[] vfxImages = listAssetPngs(context, "vfx");
        synchronized (GameLaunchActivity.class) {
            for (String name : modImages) {
                installAssetImage(context, root, name, name);
            }
            for (String name : bushImages) {
                installAssetImage(context, root, name, "assets/" + name);
            }
            for (String name : uiImages) {
                installAssetImage(context, root, name, "assets/" + name);
            }
            for (String name : vfxImages) {
                installAssetImage(context, root, name, "assets/" + name);
            }
        }
    }

    // Every bundled ui/*.png and vfx/*.png must be unpacked: the native client reads them as plain files.
    private static String[] listAssetPngs(Context context, String folder) {
        try {
            String[] names = context.getAssets().list(folder);
            if (names == null) return new String[0];
            Arrays.sort(names);
            java.util.ArrayList<String> images = new java.util.ArrayList<>();
            for (String name : names) {
                if (name.toLowerCase(java.util.Locale.ROOT).endsWith(".png")) images.add(folder + "/" + name);
            }
            return images.toArray(new String[0]);
        } catch (IOException e) {
            Log.w(TAG, "Could not list bundled " + folder + " images", e);
            return new String[0];
        }
    }

    private static void installAssetImage(Context context, File root, String assetName, String targetRelPath) {
        File target = new File(root, targetRelPath);
        File pending = new File(root, targetRelPath + ".pending");
        try {
            if (assetMatchesFile(context, assetName, target)) return;
            makeDirectory(target.getParentFile());
            long written = 0;
            byte[] buffer = new byte[32 * 1024];
            try (InputStream asset = context.getAssets().open(assetName);
                 FileOutputStream out = new FileOutputStream(pending)) {
                int count;
                while ((count = asset.read(buffer)) != -1) {
                    out.write(buffer, 0, count);
                    written += count;
                }
                out.flush();
            }
            if (written <= 0) {
                pending.delete();
                throw new IOException("Empty bundled image: " + assetName);
            }
            rename(pending, target);
            requireNonEmpty(target);
        } catch (IOException e) {
            if (pending.exists()) pending.delete();
            Log.w(TAG, "Image unavailable, using the game fallback: " + assetName, e);
        }
    }

    private static void unpackOptionalPlants(Context context, File staging) throws IOException {
        for (String packName : new String[]{"ext_plants.pak", "ext_zombies.pak", "ext_maps.pak"}) {
            InputStream asset;
            try {
                asset = context.getAssets().open(packName);
            } catch (java.io.FileNotFoundException missing) {
                continue;
            }
            // Keep the imported pack at the resource root across APK updates.
            try (InputStream source = asset) {
                File bundled = new File(staging, "bundled");
                makeDirectory(bundled);
                try (FileOutputStream target = new FileOutputStream(new File(bundled, packName))) {
                    byte[] buffer = new byte[64 * 1024];
                    int count;
                    while ((count = source.read(buffer)) != -1) {
                        target.write(buffer, 0, count);
                    }
                }
            }
        }
    }

    private static void unpackResources(Context context, File staging) throws IOException {
        String prefix = staging.getCanonicalPath() + File.separator;
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(context.getAssets().open(BUNDLE)))) {
            byte[] buffer = new byte[64 * 1024];
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) {
                File output = new File(staging, entry.getName()).getCanonicalFile();
                if (!output.getPath().startsWith(prefix)) {
                    throw new IOException("Invalid bundled resource path: " + entry.getName());
                }
                if (entry.isDirectory()) {
                    makeDirectory(output);
                } else {
                    makeDirectory(output.getParentFile());
                    try (FileOutputStream target = new FileOutputStream(output)) {
                        int count;
                        while ((count = zip.read(buffer)) != -1) {
                            target.write(buffer, 0, count);
                        }
                        target.flush();
                    } catch (IOException e) {
                        throw new IOException("Could not extract resource: " + output, e);
                    }
                }
                zip.closeEntry();
            }
        }
    }

    private static void makeDirectory(File directory) throws IOException {
        if (directory.isDirectory()) return;
        File parent = directory.getParentFile();
        if (parent != null && !parent.isDirectory()) makeDirectory(parent);
        try {
            Os.mkdir(directory.getPath(), 0700);
        } catch (ErrnoException e) {
            if (e.errno == OsConstants.EEXIST && directory.isDirectory()) return;
            throw new IOException("Could not create directory: " + directory + " (errno=" + e.errno + ")", e);
        }
    }

    private static void deleteTree(File path) throws IOException {
        if (!path.exists()) return;
        if (path.isDirectory()) {
            File[] children = path.listFiles();
            if (children == null) throw new IOException("Could not read directory: " + path);
            for (File child : children) deleteTree(child);
        }
        try {
            Os.remove(path.getPath());
        } catch (ErrnoException e) {
            throw new IOException("Could not remove: " + path + " (errno=" + e.errno + ")", e);
        }
    }
}
