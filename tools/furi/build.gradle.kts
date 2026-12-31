// Only the adapter and resources are bundled. PortHub downloads the pinned runtime at setup.
plugins { id("com.android.application") }
android {
    namespace = "dev.porthub.furi"
    compileSdk = 36
    defaultConfig {
        applicationId = "dev.porthub.furi"
        minSdk = 29
        targetSdk = 34
        versionCode = 4
        versionName = "0.1.2-ph1"
    }
    packaging.jniLibs.useLegacyPackaging = true
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
dependencies { compileOnly(project(":furi-stubs")) }
