plugins {
    id("com.android.application")
}

// The on-device packer prepares the playback and controller sources from pinned SDL.
val sdlJava = rootProject.file("../build/ondevice/java")
check(sdlJava.isDirectory) { "Run tools/pack_ondevice.py first" }

// Only the on-device converter is allowed in the PortHub build.
val onDevice = true
val folderTest = false

// This is an unsigned template. PortHub signs the assembled app on the player's device.
// Only the public PortHub certificate is needed here. Never pass a release keystore.
val releaseHost = "dev.porthub"
val releaseCert = "75C153DCC2C91342B9C87D17BE790429F3E8595B4F60A6B9080EEEB50307C840"
val testCert = providers.gradleProperty("porthubQaCert").orNull

android {
    namespace = "com.ffxthor.game"
    compileSdk = 36

    defaultConfig {
        applicationId = "dev.porthub.ffxrunner"
        resValue("string", "app_name", "FINAL FANTASY X HD (PortHub)")
        buildConfigField("boolean", "ON_DEVICE", onDevice.toString())
        buildConfigField("boolean", "PLAY_FOLDER", onDevice.toString())
        buildConfigField("boolean", "FOLDER_TEST", folderTest.toString())
        minSdk = 31 // signature|knownSigner
        targetSdk = 36
        versionCode = 11
        versionName = "0.2.0-ph4"
        ndk { abiFilters += listOf("arm64-v8a") }
    }

    buildFeatures { buildConfig = true; resValues = true }
    androidResources { noCompress += "zip" }

    buildTypes {
        // An existing QA app has a different game-signing key. Never ask Android to replace it.
        getByName("release").applicationIdSuffix = ".release"
        configureEach {
            val qa = name == "debug" && testCert != null
            val host = if (qa) "dev.porthub.rp5qa" else releaseHost
            val cert = if (qa) requireNotNull(testCert).uppercase() else releaseCert
            require(cert.matches(Regex("[0-9A-F]{64}")))
            manifestPlaceholders["launcher"] = host
            manifestPlaceholders["launcherCert"] = cert
            buildConfigField("String", "LAUNCHER", "\"" + host + "\"")
            buildConfigField("String", "LAUNCHER_CERT", "\"" + cert + "\"")
        }
    }

    sourceSets {
        getByName("main") {
            jniLibs.srcDir(rootProject.file("../build/ondevice/jniLibs"))
            assets.srcDir(rootProject.file("../build/ondevice/assets"))
            java.srcDir(sdlJava)
            // Build against PortHub's pinned bridge sources, without copying a prebuilt library.
            val bridge = rootProject.file(providers.gradleProperty("porthubBridge").get())
            java.srcDir(bridge.resolve("java"))
            java.srcDir(bridge.resolve("touch"))
            assets.srcDir(rootProject.file("../build/tables/assets"))   // releases.txt: hashes only (tools/release.py)
        }
    }

    packaging {
        jniLibs { useLegacyPackaging = true }
        resources.excludes += listOf("META-INF/{AL2.0,LGPL2.1,DEPENDENCIES,LICENSE*,NOTICE*,INDEX.LIST,*.md,*.kotlin_module}", "META-INF/versions/9/OSGI-INF/**", "google/protobuf/*.proto")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
