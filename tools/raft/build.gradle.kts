// Only the adapter and resources are bundled. PortHub downloads the pinned runtime at setup.
plugins { id("com.android.application") }
android {
    namespace = "dev.porthub.raft"
    compileSdk = 36
    defaultConfig {
        applicationId = "dev.porthub.raft"
        minSdk = 29
        targetSdk = 35
        versionCode = 1001
        versionName = "0.1.0-ph2"
    }
    packaging.jniLibs.useLegacyPackaging = true
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
dependencies { compileOnly(project(":raft-stubs")) }
