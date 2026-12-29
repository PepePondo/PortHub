// Only the adapter and resources are bundled. PortHub downloads the pinned runtime at setup.
plugins { id("com.android.application") }
android {
    namespace = "dev.porthub.bloodmoney"
    compileSdk = 36
    defaultConfig {
        applicationId = "dev.porthub.bloodmoney"
        minSdk = 30
        targetSdk = 36
        versionCode = 10250
        versionName = "0.1.25-ph1"
    }
    packaging.jniLibs.useLegacyPackaging = true
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
dependencies { compileOnly(project(":bloodmoney-stubs")) }
