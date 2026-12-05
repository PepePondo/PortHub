plugins { id("com.android.application") }
android {
    namespace = "dev.porthub.unitytest"
    compileSdk = 36
    defaultConfig {
        applicationId = "dev.porthub.unitytest"
        minSdk = 26
        targetSdk = 28
        versionCode = 1
        versionName = "0.1"
        ndk { abiFilters += "armeabi-v7a" }
    }
    androidResources { noCompress += listOf(".unity3d", ".ress", ".resource", ".obb", ".resS", ".assets", ".dll", ".bnk", "") }
    packaging { jniLibs { useLegacyPackaging = true } }
    buildTypes { getByName("debug") { isMinifyEnabled = false } }
    lint { abortOnError = false; checkReleaseBuilds = false }
}
dependencies { implementation(files("libs/unity-classes.jar")) }
