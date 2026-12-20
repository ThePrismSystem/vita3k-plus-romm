// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import android.app.Activity
import android.content.Context
import androidx.fragment.app.FragmentActivity
import io.github.theprismsystem.romm.RomMCovers
import io.github.theprismsystem.romm.RomMFile
import io.github.theprismsystem.romm.RomMGameNames
import io.github.theprismsystem.romm.RomMManager
import io.github.theprismsystem.romm.sync.RomMGameSession
import io.github.theprismsystem.romm.sync.RomMSaveSync
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.channels.BufferOverflow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.drop
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import org.vita3k.emulator.NativeLib
import org.vita3k.emulator.data.AppInfo
import org.vita3k.emulator.data.CompatibilityState
import org.vita3k.emulator.romm.RomMGameRules.OnDevice

/**
 * Vita3K's side of the games in RomM. A game's title ID, name and version are in the game, so they
 * are read when it first starts. Until then the list has RomM's name for it.
 */
object RomMLibrary {
    private const val INSTALLED = "ux0:app/"

    internal class KnownGame(val titleId: String, val title: String, val savedata: String)

    private val _changes = MutableSharedFlow<Unit>(extraBufferCapacity = 1, onBufferOverflow = BufferOverflow.DROP_OLDEST)

    /** Emits when the app list should be put together again. */
    val changes: SharedFlow<Unit> = _changes

    private val titles = RomMTitleStore { RomMManager.rommDirectory() }

    fun initialize(context: Context) {
        RomMSaveSync.install(VitaSaveAdapter)
        RomMManager.initialize(context, VitaRomMHost(context))
        RomMManager.scope.launch {
            RomMManager.status.map { isSignedIn }.distinctUntilChanged().drop(1).collect { onLibraryChanged() }
        }
    }

    val isSignedIn: Boolean get() = RomMManager.isInitialized && RomMManager.prefs.hasCredentials

    internal fun onLibraryChanged() {
        _changes.tryEmit(Unit)
    }

    /** Gets the list from RomM again; [changes] emits when it's there. */
    fun refresh() {
        if (isSignedIn) RomMManager.scope.launch { if (RomMManager.ensureConnected()) RomMManager.refreshLibrary() }
    }

    // The app list

    /** RomM's games for the list, without those among the [installed] apps. Blocking. */
    fun apps(installed: List<AppInfo>): List<AppInfo> {
        if (!isSignedIn) return emptyList()
        RomMManager.gamePaths() // reads the stored list if that hasn't happened yet
        val catalog = RomMManager.catalog
        val known = titles.of(catalog)
        val titleIds = known.mapValues { it.value.titleId }
        val onDevice = installed.map { OnDevice(it.titleId, it.title) }
        RomMManager.onGamesScanned(catalog.mapTo(HashSet()) { it.path }, RomMGameRules.links(onDevice, catalog, titleIds))
        RomMManager.onScanStarted() // ends at once, because the list doesn't read games
        val names = RomMGameNames.names(catalog)
        return RomMGameRules.remoteGames(onDevice, catalog, titleIds).map { file ->
            appOf(file, names.getValue(file.fileId), RomMGameRules.titleIdOf(file, titleIds), known[file.fileId])
        }
    }

    private fun appOf(file: RomMFile, name: String, titleId: String?, title: RomMTitle?): AppInfo {
        val app = AppInfo(
            titleId = titleId.orEmpty(),
            title = name,
            category = title?.category.orEmpty(),
            appVer = title?.version.orEmpty(),
            iconPath = RomMCovers.coverFile(file.romId)?.path,
            rommPath = file.path,
        )
        if (titleId == null) return app
        val (hasCustomConfig, compatibility, lastPlayed, playtime) = NativeRomM.titleState(titleId)
        return app.copy(
            hasCustomConfig = hasCustomConfig != 0L,
            compatibility = CompatibilityState.fromValue(compatibility.toInt()),
            lastPlayed = lastPlayed,
            playtime = playtime,
        )
    }

    /** The size of a game in RomM. */
    fun sizeOf(app: AppInfo): Long = app.rommPath?.let(RomMManager::fileForPath)?.sizeBytes ?: 0

    // What the games say

    /** What the kit knows an installed app by. */
    internal fun installedPath(titleId: String) = INSTALLED + titleId

    internal fun installedTitleId(path: String) = path.removePrefix(INSTALLED).takeIf { it != path }

    internal fun knownGame(path: String): KnownGame? {
        installedTitleId(path)?.let { titleId ->
            val (title, savedata) = NativeRomM.installedApp(titleId) ?: return null
            return KnownGame(titleId, title, savedata)
        }
        val file = RomMManager.fileForPath(path) ?: return null
        return titles.of(listOf(file))[file.fileId]?.let { KnownGame(it.titleId, it.title, it.savedata) }
    }

    /** Reads a game's title ID if that hasn't happened yet. Blocking. */
    internal fun learnGame(path: String) {
        val file = RomMManager.fileForPath(path) ?: return
        if (knownGame(path) == null) open(file)
    }

    /** Opens a game for [NativeRomM.selectGame], with its updates and add-ons. Null if it can't be read. Blocking. */
    internal fun open(file: RomMFile): NativeRomM.Game? {
        val files = RomMGameRules.filesOf(file, RomMManager.filesOfRom(file.romId))
        val game = NativeRomM.openGame(files.content.toTypedArray(), files.licenses.toTypedArray()) ?: return null
        if (game.titleId.isNotEmpty()) {
            titles.add(file, RomMTitle(game.titleId, game.title, game.category, game.version, game.savedata, file.sizeBytes))
        }
        return game
    }

    // A game's screen

    /** Completes once the saves of the installed app that is starting are in place; with false if it shouldn't start. */
    @Volatile private var preparing: CompletableDeferred<Boolean>? = null

    @Volatile private var startedPath: String? = null

    /** The screen of the game at [path] is about to open. */
    internal fun onStarting(path: String) {
        startedPath = path
    }

    internal fun isRunning(path: String) = startedPath == path && NativeLib.isAppRunning()

    /** Call when a game's screen opens. For an installed app, the saves in RomM are looked up before it starts. */
    @JvmStatic
    fun onScreenOpened(screen: Activity, titleId: String) {
        if (RomMGameSession.isPlaying) return // RomMStartActivity opened it
        NativeRomM.selectGame(null)
        if (!isSignedIn || titleId.isEmpty()) return
        preparing = CompletableDeferred()
        screen.startActivity(RomMStartActivity.beforeStart(screen, titleId))
    }

    internal fun onPrepared(start: Boolean) {
        preparing?.complete(start)
    }

    /** Waits until the game can start, and returns whether it should. Not for the main thread. */
    @JvmStatic
    fun awaitPrepared(): Boolean = runBlocking { preparing?.await() ?: true }

    /** Call once a game has ended and its save is written, or if it never started. */
    @JvmStatic
    fun onGameEnded() {
        preparing = null
        startedPath = null
        RomMGameSession.stopped()
        onLibraryChanged()
    }

    // The game's menu

    private fun pathOf(app: AppInfo) = app.rommPath ?: installedPath(app.titleId)

    /** Whether the app's menu offers the saves in RomM. */
    fun canPickSaves(app: AppInfo) = isSignedIn && RomMSaveSync.canPick(pathOf(app))

    fun pickSaves(app: AppInfo, activity: FragmentActivity) {
        RomMSaveSync.openPicker(pathOf(app)) { activity.supportFragmentManager }
    }
}
