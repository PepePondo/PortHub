pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}
rootProject.name = "PortHub"
include(":app")
// Template APK for games run on Unity's Android player (see tools/unity-runner/template).
include(":unity-template", ":unity-template-stubs")
project(":unity-template").projectDir = file("tools/unity-runner/template")
project(":unity-template-stubs").projectDir = file("tools/unity-runner/template/stubs")
// Template APK for a home-screen app per game played in a shared runner (see tools/home-app/template).
include(":home-template")
project(":home-template").projectDir = file("tools/home-app/template")
// Template APK for games run by the macOS runner (see tools/macos-runner/template).
include(":macos-template")
project(":macos-template").projectDir = file("tools/macos-runner/template")
// Template APK for games run by the Windows runner (see tools/windows-runner/template).
include(":windows-template")
project(":windows-template").projectDir = file("tools/windows-runner/template")
// Template APK for Godot games (see tools/godot-runner/template).
include(":godot-template")
project(":godot-template").projectDir = file("tools/godot-runner/template")

// Adapter APKs for ports that get an app of their own (see app's ports/OwnApp.kt).
for (name in listOf("furi", "dishonored")) {
    include(":$name-template", ":$name-stubs")
    project(":$name-template").projectDir = file("tools/$name")
    project(":$name-stubs").projectDir = file("tools/$name/stubs")
}
