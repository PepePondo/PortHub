package dev.porthub.ports

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.Settings

/** Access to all of shared storage: "All files access" from Android 11, the Storage permission before that. */
object FileAccess {
    fun granted(context: Context): Boolean =
        if (Build.VERSION.SDK_INT >= 30) Environment.isExternalStorageManager()
        else context.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED

    /** The Settings screen that grants it. Before Android 11 that's PortHub's app info page, under Permissions. */
    fun settingsIntent(context: Context): Intent = Intent(
        if (Build.VERSION.SDK_INT >= 30) Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION
        else Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
        Uri.parse("package:${context.packageName}"),
    )

    /** What Android calls it, for telling the player what to turn on. */
    val label: String get() = if (Build.VERSION.SDK_INT >= 30) "All files access" else "the Storage permission"
}
