// Only the adapter and resources are bundled. PortHub downloads the pinned runtime at setup.
plugins { id("com.android.application") }
android {
    namespace = "dev.porthub.dishonored"
    compileSdk = 36
    defaultConfig {
        applicationId = "dev.porthub.dishonored"
        minSdk = 29
        targetSdk = 35
        versionCode = 10130
        versionName = "0.1.13-ph1"
    }
    packaging.jniLibs.useLegacyPackaging = true
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
dependencies { compileOnly(project(":dishonored-stubs")) }
