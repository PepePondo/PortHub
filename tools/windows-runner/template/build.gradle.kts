import java.security.MessageDigest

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

// Local PE32 experiments only. The normal template gains no extra assets.
providers.gradleProperty("windowsDxvk9").orNull?.let { source ->
    val dll = rootProject.file(source)
    require(dll.isFile) { "windowsDxvk9 must name DXVK 1.10.3 x64/d3d9.dll" }
    val generated = layout.buildDirectory.dir("generated/dxvk9Assets")
    val stage = tasks.register<Sync>("stageDxvk9") {
        from(dll) { rename { "d3d9.dll" } }
        into(generated.map { it.dir("windows") })
        doFirst {
            val hash = MessageDigest.getInstance("SHA-256").digest(dll.readBytes())
            require(hash.joinToString("") { "%02x".format(it) } ==
                "7129d7e67b9abb06608fe1c30bec4c7a7c7f0649198e39425cd7ef322569c383") {
                "Expected the unmodified DXVK 1.10.3 x64/d3d9.dll"
            }
        }
    }
    android.sourceSets["main"].assets.srcDir(generated)
    tasks.named("preBuild").configure { dependsOn(stage) }
}
