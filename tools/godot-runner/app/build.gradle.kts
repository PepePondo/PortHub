plugins { id("com.android.application") }

// Godot's own player, from Maven Central. It has to match the version the game was made with: -Pgodot=4.1.1
val godot = providers.gradleProperty("godot").getOrElse("4.1.1")

android {
    namespace = "dev.porthub.godot"
    compileSdk = 36
    defaultConfig {
        applicationId = "dev.porthub.godot.test"
        minSdk = 24
        targetSdk = 35
        versionCode = 1
        versionName = godot
        ndk { abiFilters += "arm64-v8a" }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    packaging { jniLibs.useLegacyPackaging = true }
}

dependencies {
    implementation("org.godotengine:godot:$godot.stable")
    // Godot's activity is built on it, but its library doesn't pass it on.
    implementation("androidx.fragment:fragment:1.3.6")
}
