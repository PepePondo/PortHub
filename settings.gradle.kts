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
