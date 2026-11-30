// SPDX-License-Identifier: LGPL-3.0-or-later

package io.github.wszqkzqk.pvzportable;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.util.Log;
import android.widget.Toast;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public class GameLaunchActivity extends Activity {
    private static final String TAG = "PvZPortable";
    private static final String BUNDLE = "pvz-game-resources.zip";
    static final String RESOURCE_DIR = "io.github.wszqkzqk.pvzportable.RESOURCE_DIR";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (!BuildConfig.BUNDLED_GAME_RESOURCES) {
            File resources = getExternalFilesDir(null);
            if (resources != null && new File(resources, "main.pak").isFile()
                && new File(resources, "properties").isDirectory()) {
                launchGame(resources);
            } else {
                startActivity(new Intent(this, ResourceImportActivity.class));
                finish();
            }
            return;
        }

        new Thread(() -> {
            try {
                File resources = installBundledResources();
                runOnUiThread(() -> launchGame(resources));
            } catch (IOException | PackageManager.NameNotFoundException e) {
                Log.e(TAG, "Could not unpack bundled game resources", e);
                runOnUiThread(() -> {
                    if (!isFinishing() && !isDestroyed()) {
                        Toast.makeText(this, R.string.bundled_resources_failed, Toast.LENGTH_LONG).show();
                        finish();
                    }
                });
            }
        }, "PvZ resource installer").start();
    }

    private void launchGame(File resources) {
        if (isFinishing() || isDestroyed()) return;
        Intent intent = new Intent(this, PvZPortableActivity.class);
        intent.putExtra(RESOURCE_DIR, resources.getAbsolutePath());
        startActivity(intent);
        finish();
    }

    private File installBundledResources() throws IOException, PackageManager.NameNotFoundException {
        // A launcher recreated during extraction must wait for the same installation.
        synchronized (GameLaunchActivity.class) {
            File root = getNoBackupFilesDir();
            File installed = new File(root, "pvz-game-resources");
            long apkUpdateTime = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            String marker = ".apk-" + apkUpdateTime;
            if (new File(installed, marker).isFile()) return installed;

            File staging = new File(root, "pvz-game-resources.pending");
            deleteTree(staging);
            makeDirectory(staging);
            unpackResources(staging);
            if (!new File(staging, "main.pak").isFile()
                || !new File(staging, "properties/pvz-portable.xml").isFile()
                || !new File(staging, "data").isDirectory()) {
                throw new IOException("Bundled game resources are incomplete");
            }
            if (!new File(staging, marker).createNewFile()) {
                throw new IOException("Could not mark bundled game resources as ready");
            }
            deleteTree(installed);
            if (!staging.renameTo(installed)) {
                throw new IOException("Could not activate bundled game resources");
            }
            return installed;
        }
    }

    private void unpackResources(File staging) throws IOException {
        String prefix = staging.getCanonicalPath() + File.separator;
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(getAssets().open(BUNDLE)))) {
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
                    }
                }
                zip.closeEntry();
            }
        }
    }

    private static void makeDirectory(File directory) throws IOException {
        if (!directory.isDirectory() && !directory.mkdirs()) {
            throw new IOException("Could not create directory: " + directory);
        }
    }

    private static void deleteTree(File path) throws IOException {
        if (!path.exists()) return;
        if (path.isDirectory()) {
            File[] children = path.listFiles();
            if (children == null) throw new IOException("Could not read directory: " + path);
            for (File child : children) deleteTree(child);
        }
        if (!path.delete()) throw new IOException("Could not remove: " + path);
    }
}
