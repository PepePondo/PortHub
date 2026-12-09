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
