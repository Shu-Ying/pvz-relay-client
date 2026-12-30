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

import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.util.Log;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.RelativeLayout;
import android.widget.Toast;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import androidx.core.content.FileProvider;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.IOException;

public class PvZPortableActivity extends SDLActivity {
    private static final String TAG = "PvZPortable";
    private OnBackInvokedCallback mBackCallback;
    private File resourceDir;
    private File saveDir;
    private String pendingInstallApkPath;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        hideSystemUI();
        setupImeLayoutAdjustment();

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            mBackCallback = this::dispatchBackToSdl;
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                OnBackInvokedDispatcher.PRIORITY_DEFAULT,
                mBackCallback
            );
        }
        AppUpdateHelper.cleanupOnStartupAsync(this);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (pendingInstallApkPath != null) {
            String apkPath = pendingInstallApkPath;
            pendingInstallApkPath = null;
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O || getPackageManager().canRequestPackageInstalls()) {
                installApk(apkPath);
            }
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUI();
    }

    @Override
    public void onBackPressed() {
        dispatchBackToSdl();
    }

    @Override
    protected void onDestroy() {
        if (mBackCallback != null) {
            getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(mBackCallback);
            mBackCallback = null;
        }
        super.onDestroy();
    }

    private void dispatchBackToSdl() {
        SDLActivity.onNativeKeyDown(KeyEvent.KEYCODE_BACK);
        SDLActivity.onNativeKeyUp(KeyEvent.KEYCODE_BACK);
    }

    private void hideSystemUI() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            Window window = getWindow();
            window.setDecorFitsSystemWindows(false);
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    private void setupImeLayoutAdjustment() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING); // legacy adjustPan is inert with edge-to-edge on R+
            View content = findViewById(android.R.id.content);
            content.setOnApplyWindowInsetsListener((v, insets) -> {
                int shift = 0;
                if (insets.isVisible(WindowInsets.Type.ime()) && mTextEdit != null) {
                    int imeBottom = insets.getInsets(WindowInsets.Type.ime()).bottom;
                    View dummyEdit = mTextEdit; // DummyEdit is package-private, access via View
                    if (dummyEdit.getLayoutParams() instanceof RelativeLayout.LayoutParams) {
                        RelativeLayout.LayoutParams p = (RelativeLayout.LayoutParams) dummyEdit.getLayoutParams();
                        shift = Math.max(0, p.topMargin + p.height - (v.getHeight() - imeBottom));
                    }
                }
                mLayout.setTranslationY(-shift);
                return v.onApplyWindowInsets(insets);
            });
        } else {
            getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN);
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{"main"};
    }

    @Override
    protected void main() {
        // SDL calls this on its game thread, including when Android restores this activity.
        // Complete resource preparation before SDLActivity.main() invokes SDL_main.
        try {
            saveDir = GameLaunchActivity.requireExternalDirectory(this);
            if (BuildConfig.BUNDLED_GAME_RESOURCES) {
                resourceDir = GameLaunchActivity.installBundledResources(this);
            } else {
                if (!GameLaunchActivity.hasImportedResources(saveDir)) {
                    runOnUiThread(() -> Toast.makeText(getApplicationContext(),
                        R.string.status_missing, Toast.LENGTH_LONG).show());
                    return;
                }
                resourceDir = saveDir;
            }
            GameLaunchActivity.installModImages(this, resourceDir);
        } catch (IOException | PackageManager.NameNotFoundException e) {
            Log.e(TAG, "Cannot start game; external directory: " + saveDir
                + "; internal directory: " + getNoBackupFilesDir(), e);
            runOnUiThread(() -> Toast.makeText(getApplicationContext(),
                R.string.resource_preparation_failed, Toast.LENGTH_LONG).show());
            return;
        }
        Log.i(TAG, "Resource directory: " + resourceDir + "; save directory: " + saveDir);
        if (!isFinishing() && !isDestroyed()) super.main();
    }

    @Override
    protected String[] getArguments() {
        return new String[]{"-resdir", resourceDir.getAbsolutePath(), "-savedir", saveDir.getAbsolutePath()};
    }

    @Override
    public void setRequestedOrientation(int requestedOrientation) {
        if (requestedOrientation == android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE) {
            requestedOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE;
        }
        super.setRequestedOrientation(requestedOrientation);
    }

    public String getUpdateCacheDir() {
        File dir = AppUpdateHelper.getBaseCacheDir(this);
        return dir != null ? dir.getAbsolutePath() : "";
    }

    public String getUpdateTargetApkPath(String version) {
        return AppUpdateHelper.getTargetApkPath(this, version);
    }

    public boolean startVerifyCachedApk(String apkPath, String expectedSha256) {
        return AppUpdateHelper.startVerifyCachedApk(this, apkPath, expectedSha256);
    }

    public int pollVerifyCachedApkResult() {
        return AppUpdateHelper.pollVerifyResult();
    }

    public void cancelVerifyCachedApk() {
        AppUpdateHelper.cancelVerify();
    }

    public void cleanupOldUpdates(String keepApkPath) {
        AppUpdateHelper.cleanupOldUpdatesAsync(this, keepApkPath);
    }

    public void beginUpdateDownload() {
        AppUpdateHelper.beginDownload();
    }

    public void endUpdateDownload() {
        AppUpdateHelper.endDownload();
    }

    public boolean installApk(String apkPath) {
        if (apkPath == null || apkPath.isEmpty()) {
            return false;
        }
        try {
            File apkFile = new File(apkPath);
            if (!apkFile.isFile()) {
                return false;
            }
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && !getPackageManager().canRequestPackageInstalls()) {
                try {
                    pendingInstallApkPath = apkPath;
                    Intent settingsIntent = new Intent(
                        Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:" + getPackageName())
                    );
                    settingsIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    startActivity(settingsIntent);
                    return true;
                } catch (ActivityNotFoundException e) {
                    pendingInstallApkPath = null;
                    Log.w(TAG, "Manage unknown app sources settings unavailable, falling back to installer", e);
                }
            }
            Uri apkUri = FileProvider.getUriForFile(
                this, getPackageName() + ".fileprovider", apkFile);
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(apkUri, "application/vnd.android.package-archive");
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(intent);
            return true;
        } catch (Exception e) {
            Log.e(TAG, "Failed to launch APK installer", e);
            return false;
        }
    }
}
