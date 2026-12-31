package dev.porthub.ports

import android.Manifest
import android.app.AppOpsManager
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

    /** Whether the installed app [pkg] has it. */
    fun granted(context: Context, pkg: String): Boolean {
        if (Build.VERSION.SDK_INT < 30) {
            return context.packageManager.checkPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE, pkg) == PackageManager.PERMISSION_GRANTED
        }
        return try {
            val uid = context.packageManager.getPackageUid(pkg, 0)
            context.getSystemService(AppOpsManager::class.java)
                .unsafeCheckOpNoThrow("android:manage_external_storage", uid, pkg) == AppOpsManager.MODE_ALLOWED
        } catch (_: PackageManager.NameNotFoundException) {
            false
        }
    }

    /**
     * What a report says about [pkg]'s access. PortHub's own runners ask for the Storage permission, which still covers shared storage for
     * them on every Android, and other ports ask for "All files access".
     */
    fun said(context: Context, pkg: String): String {
        if (granted(context, pkg)) return "yes"
        val asks = runCatching { context.packageManager.getPackageInfo(pkg, PackageManager.GET_PERMISSIONS).requestedPermissions }.getOrNull().orEmpty()
        val storage = Manifest.permission.WRITE_EXTERNAL_STORAGE
        return when {
            storage in asks && context.packageManager.checkPermission(storage, pkg) == PackageManager.PERMISSION_GRANTED -> "yes, the Storage permission"
            storage in asks || Manifest.permission.MANAGE_EXTERNAL_STORAGE in asks -> "no"
            else -> "it doesn't ask for it"
        }
    }

    /** The Settings screen that grants it. Before Android 11 that's PortHub's app info page, under Permissions. */
    fun settingsIntent(context: Context): Intent = Intent(
        if (Build.VERSION.SDK_INT >= 30) Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION
        else Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
        Uri.parse("package:${context.packageName}"),
    )

    /** What Android calls it, for telling the player what to turn on. */
    val label: String get() = if (Build.VERSION.SDK_INT >= 30) "All files access" else "the Storage permission"
}
