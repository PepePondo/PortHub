package dev.porthub

import android.app.Application
import dev.porthub.backup.Backups
import dev.porthub.ports.ApkInstaller
import dev.porthub.ports.Catalog
import dev.porthub.ports.DataPlacer
import dev.porthub.ports.RecipeRepository
import dev.porthub.steam.SteamDownloads
import dev.porthub.steam.SteamManager
import dev.porthub.steam.toLibraryGame
import dev.porthub.epic.EpicClient
import dev.porthub.gog.GogClient
import dev.porthub.store.GameFiles
import dev.porthub.store.LibraryGame
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import okhttp3.OkHttpClient
import org.bouncycastle.jce.provider.BouncyCastleProvider
import java.security.Security
import java.util.concurrent.TimeUnit

/** Holds the app-wide singletons. Long jobs run in [appScope] so they survive screen changes. */
class PortHubApp : Application(), coil.ImageLoaderFactory {
    lateinit var services: Services
        private set

    override fun onCreate() {
        super.onCreate()
        instance = this
        CrashReports.install(this)
        installFullBouncyCastle()
        dev.porthub.steam.LzmaWindows.install()
        android.util.Log.i("PortHubApp", "LZMA windows capped: ${dev.porthub.steam.LzmaWindows.installed()}")
        services = Services(this)
        // Unity builds left behind when Android killed PortHub mid-build (no build runs this early).
        Thread { java.io.File(cacheDir, "unitybuild").deleteRecursively() }.start()
    }

    /**
     * Wikimedia (where most catalog covers live) answers OkHttp's default user agent with 403,
     * so images go out with PortHub's own.
     */
    override fun newImageLoader(): coil.ImageLoader = coil.ImageLoader.Builder(this)
        .okHttpClient {
            OkHttpClient.Builder().addInterceptor { chain ->
                chain.proceed(chain.request().newBuilder().header("User-Agent", "PortHub/1.0 (Android port installer)").build())
            }.build()
        }
        .build()

    /**
     * JavaSteam looks crypto up by provider name "BC". Android registers its own stripped-down
     * Bouncy Castle under that name (no SHA-1 since Android 9), which breaks manifest checks.
     * Replace it with the full bcprov we bundle. Added last, so TLS still uses Conscrypt.
     */
    private fun installFullBouncyCastle() {
        Security.removeProvider(BouncyCastleProvider.PROVIDER_NAME)
        Security.addProvider(BouncyCastleProvider())
    }

    companion object {
        lateinit var instance: PortHubApp
            private set
        val services: Services get() = instance.services
    }
}

class Services(app: Application) {
    val appScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    val http: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(30, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .followRedirects(true)
        .build()

    val steam = SteamManager(app, appScope)
    val steamDownloads = SteamDownloads(steam)
    val cloudSaves = dev.porthub.steam.SteamCloudSaves(steam)
    val gog = GogClient(app, http, appScope)
    val epic = EpicClient(app, http, appScope)
    val files = GameFiles(app)
    val history = dev.porthub.store.PlayHistory(app)

    /** Every owned game across the signed-in stores. */
    val recipes = RecipeRepository(app)
    val credits = dev.porthub.ports.CreditsRepository(app)
    val catalog = Catalog(app, http)
    val backups = Backups(app, recipes, catalog)

    /** The user's backups plus a placeholder for each supported console port they haven't added yet. */
    private val consoleGames = combine(backups.library, catalog.ports) { b, _ -> b + backups.placeholders(b) }

    /** Every owned game across the signed-in stores, plus the user's own backups. */
    val library: StateFlow<List<LibraryGame>> =
        combine(steam.library, gog.library, epic.library, consoleGames) { s, g, e, b ->
            // Keys must be unique: the library grid crashes on duplicates.
            (s.map { it.toLibraryGame() } + g + e + b).distinctBy { it.key }.sortedBy { it.name.lowercase() }
        }.stateIn(appScope, SharingStarted.Eagerly, emptyList())

    val libraryLoading: StateFlow<Boolean> =
        combine(steam.libraryLoading, gog.loading, epic.loading, backups.scanning) { a, b, c, d ->
            a || b || c || d
        }.stateIn(appScope, SharingStarted.Eagerly, false)

    /** Something to show in the library: a signed-in store or a backup folder. */
    val anySignedIn: StateFlow<Boolean> =
        combine(steam.state, gog.signedIn, epic.signedIn, backups.folders, backups.files) { st, g, e, f, files ->
            st is dev.porthub.steam.SteamState.SignedIn || g || e || f.isNotEmpty() || files.isNotEmpty()
        }.stateIn(appScope, SharingStarted.Eagerly, false)

    fun refreshAll() {
        appScope.launch { steam.refreshLibrary() }
        appScope.launch { gog.refreshLibrary() }
        appScope.launch { epic.refreshLibrary() }
        appScope.launch { backups.rescan() }
        appScope.launch { systemFiles.rescan() }
        appScope.launch { catalog.load(forceRefresh = true); backups.rematch() }
    }
    val installer = ApkInstaller(app, http)
    val placer = DataPlacer(app)
    val unityPlayer = dev.porthub.ports.UnityPlayerFiles(app, http)
    val unityClassLibs = dev.porthub.ports.UnityClassLibs(app, http)
    val unityBuilder = dev.porthub.ports.UnityBuilder(app, unityPlayer, unityClassLibs, placer, dev.porthub.ports.GameIcon(steam, http))
    val switchConvert = dev.porthub.backup.SwitchConvert(app)
    val systemFiles = dev.porthub.backup.SystemFiles(app, switchConvert).also { appScope.launch { it.rescan() } }
    val jobs = Jobs()
    val actions = Actions(app)
    val updater = AppUpdater(app, http, installer, appScope).also { it.checkIfDue() }
}
