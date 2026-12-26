// PortHub's template APK for games run by its Windows runner. PortHub ships it in its assets (windows/windows-template.apk);
// on the device WindowsBuilder adds the runner library and DXVK, gives it the game's package name and title, and signs it.
plugins { id("com.android.application") }
android {
    namespace = "dev.porthub.windowsrunner"
    compileSdk = 36
    defaultConfig {
        // Placeholder, replaced per game (WindowsBuilder.TEMPLATE_PACKAGE).
        applicationId = "dev.porthub.windows.template"
        // The picture's layer (GameActivity.renderSurface) came with Android 12.
        minSdk = 31
        // Up to 28 so READ_EXTERNAL_STORAGE still reads the game's files in Internal storage/PortHub.
        targetSdk = 28
        versionCode = 1
        versionName = "1.0"
    }
    sourceSets["main"].apply {
        manifest.srcFile("AndroidManifest.xml")
        java.srcDirs("java", "../../bridge/java", "../../bridge/touch")
        res.srcDirs("res")
    }
    buildTypes { getByName("release") { isMinifyEnabled = false } }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    lint { abortOnError = false; checkReleaseBuilds = false }
}
