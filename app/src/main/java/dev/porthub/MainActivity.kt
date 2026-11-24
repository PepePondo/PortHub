package dev.porthub

import android.Manifest
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.porthub.steam.SteamState
import dev.porthub.store.Store
import dev.porthub.ui.AccountsScreen
import dev.porthub.ui.GameScreen
import dev.porthub.ui.StoreLoginScreen
import kotlinx.coroutines.launch
import dev.porthub.ui.LibraryScreen
import dev.porthub.ui.LoginScreen
import dev.porthub.ui.PortHubTheme

class MainActivity : ComponentActivity() {
    private val notifPermission = registerForActivityResult(ActivityResultContracts.RequestPermission()) {}

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (Build.VERSION.SDK_INT >= 33) notifPermission.launch(Manifest.permission.POST_NOTIFICATIONS)

        val services = PortHubApp.services
        val actions = services.actions

        setContent {
            PortHubTheme {
                val state by services.steam.state.collectAsStateWithLifecycle()
                val anySignedIn by services.anySignedIn.collectAsStateWithLifecycle()
                // "library" | "accounts" | "login:STEAM|GOG|EPIC" | "game:<store>:<id>"
                var screen by rememberSaveable {
                    val hasAccount = services.steam.hasSavedLogin || services.gog.signedIn.value || services.epic.signedIn.value ||
                        services.backups.folders.value.isNotEmpty() || services.backups.files.value.isNotEmpty()
                    mutableStateOf(if (hasAccount) "library" else "accounts")
                }
                val started = remember { mutableStateOf(false) }
                val treeRequest by actions.treeRequest.collectAsStateWithLifecycle()
                val treePicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) {
                    actions.completeTreeRequest(it)
                }
                val fileRequest by actions.fileRequest.collectAsStateWithLifecycle()
                val filePicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) {
                    actions.completeFileRequest(it)
                }
                LaunchedEffect(fileRequest) {
                    if (fileRequest != null) {
                        runCatching { filePicker.launch(arrayOf("*/*")) }.onFailure { actions.completeFileRequest(null) }
                    }
                }
                // Setup asks for a folder (e.g. a port's own storage); open the picker right on it.
                LaunchedEffect(treeRequest) {
                    treeRequest?.let { req ->
                        runCatching { treePicker.launch(req.initialUri) }
                            .onFailure { actions.completeTreeRequest(null) }
                    }
                }

                LaunchedEffect(Unit) {
                    if (!started.value) {
                        started.value = true
                        services.steam.resume()
                        launch { services.gog.refreshLibrary() }
                        launch { services.epic.refreshLibrary() }
                        launch { services.backups.rescan() }
                        services.catalog.load()
                        services.backups.rematch()
                    }
                }

                // Finishing Steam sign-in returns to wherever the user came from.
                LaunchedEffect(state) {
                    if (state is SteamState.SignedIn && screen == "login:STEAM") screen = "library"
                }
                val firstRun = !anySignedIn && !services.steam.hasSavedLogin

                when {
                    screen == "login:STEAM" -> {
                        BackHandler { services.steam.cancelLogin(); screen = "accounts" }
                        LoginScreen(services.steam, state)
                    }
                    screen.startsWith("login:") -> {
                        val store = Store.valueOf(screen.removePrefix("login:"))
                        BackHandler { screen = "accounts" }
                        StoreLoginScreen(store, onDone = { screen = if (anySignedIn) "library" else "accounts" })
                    }
                    screen == "accounts" || firstRun -> {
                        if (!firstRun) BackHandler { screen = "library" }
                        AccountsScreen(
                            onSignIn = { st -> screen = "login:${st.name}" },
                            onDone = if (firstRun) null else ({ screen = "library" }),
                        )
                    }
                    screen.startsWith("game:") -> {
                        BackHandler { screen = "library" }
                        GameScreen(gameKey = screen.removePrefix("game:"), actions = actions, onBack = { screen = "library" }, onOpen = { screen = "game:$it" })
                    }
                    else -> LibraryScreen(onOpen = { screen = "game:$it" }, onAccounts = { screen = "accounts" })
                }
            }
        }
    }
}
