// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts.OpenDocument
import androidx.annotation.StringRes
import androidx.appcompat.app.AppCompatActivity
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.lifecycle.lifecycleScope
import io.github.theprismsystem.romm.RomMManager
import io.github.theprismsystem.romm.RomMPaths
import io.github.theprismsystem.romm.sync.RomMGameSession
import io.github.theprismsystem.romm.sync.RomMGameSession.Start
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import org.vita3k.emulator.Emulator
import org.vita3k.emulator.NativeLib
import org.vita3k.emulator.R
import org.vita3k.emulator.data.AppRepository
import org.vita3k.emulator.data.AppStorage
import org.vita3k.emulator.ui.screens.LicenseSourceDialog
import org.vita3k.emulator.ui.theme.Vita3KTheme
import java.io.File
import io.github.theprismsystem.romm.R as KitR

/**
 * Gets a game ready: its saves come down, a game in RomM is opened, and its license is asked for if
 * there is none. Frontends start it with the address of a game in RomM, romm://<file ID>/<name>.
 */
class RomMStartActivity : AppCompatActivity() {
    companion object {
        private const val TITLE_ID = "title_id"
        private const val BEFORE_START = "before_start"
        private const val COMMERCIAL_GAME = "PCS"
        private const val STOP_TIMEOUT_MS = 10_000L
        private const val POLL_MS = 100L

        /** Plays the game in RomM at [path]. */
        fun play(context: Context, path: String): Intent =
            Intent(Intent.ACTION_VIEW, Uri.parse(path), context, RomMStartActivity::class.java)

        /** Plays an installed app. */
        @JvmStatic
        fun playInstalled(context: Context, titleId: String): Intent =
            Intent(context, RomMStartActivity::class.java).putExtra(TITLE_ID, titleId)

        /** Gets an installed app ready whose screen has opened and waits for [RomMLibrary.onPrepared]. */
        internal fun beforeStart(context: Context, titleId: String): Intent =
            playInstalled(context, titleId).putExtra(BEFORE_START, true)
    }

    private sealed interface Question {
        class Failed(@StringRes val message: Int) : Question
        class License(val contentId: String, val isWrong: Boolean) : Question
    }

    private var question by mutableStateOf<Question?>(null)
    private var isReady = false
    private val screenWaits get() = intent.getBooleanExtra(BEFORE_START, false)
    private val path: String? get() =
        intent.dataString ?: intent.getStringExtra(TITLE_ID)?.let(RomMLibrary::installedPath)

    private val licensePicker = registerForActivityResult(OpenDocument()) { uri ->
        if (uri != null) addLicense { copyLicense(uri) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        setTheme(R.style.Theme_Vita3K)
        super.onCreate(savedInstanceState)
        setContent { Vita3KTheme { Content() } }
        val path = path ?: return finish()
        RomMGameSession.attach(this)
        lifecycleScope.launch { prepare(path) }
    }

    override fun onDestroy() {
        if (isFinishing && !isReady) {
            RomMGameSession.stopped()
            if (screenWaits) RomMLibrary.onPrepared(start = false)
        }
        super.onDestroy()
    }

    private suspend fun prepare(path: String) {
        val hasStarted = withContext(Dispatchers.IO) { NativeLib.isInitialized() || NativeLib.init(AppStorage.storageRootPath(this@RomMStartActivity)) }
        if (!hasStarted) return fail(R.string.apps_list_init_failed)
        if (!screenWaits && RomMLibrary.isRunning(path)) return returnToGame(path)
        if (!screenWaits && !endRunningGame()) return fail(R.string.romm_other_game_runs)
        when (RomMGameSession.start(path)) {
            Start.READY -> open(path)
            Start.UNREACHABLE -> fail(KitR.string.romm_stream_unavailable)
            Start.NOT_IN_ROMM -> fail(KitR.string.romm_game_not_found)
        }
    }

    /** Frontends also use a start to get back to the game. */
    private suspend fun returnToGame(path: String) {
        val game = withContext(Dispatchers.IO) { RomMLibrary.knownGame(path) } ?: return fail(KitR.string.romm_game_not_found)
        startActivity(
            Emulator.createLaunchIntent(this, game.titleId, game.title)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP)
        )
        ready(path)
    }

    /** Another game has to end first, so that its saves are uploaded. */
    private suspend fun endRunningGame(): Boolean {
        if (!NativeLib.isAppRunning()) return true
        NativeLib.requestAppQuit()
        return withTimeoutOrNull(STOP_TIMEOUT_MS) {
            while (NativeLib.isAppRunning() || RomMGameSession.isPlaying) delay(POLL_MS)
        } != null
    }

    private suspend fun open(path: String) {
        RomMLibrary.installedTitleId(path)?.let { titleId ->
            if (!screenWaits) {
                NativeRomM.selectGame(null)
                startActivity(Emulator.createLaunchIntent(this, titleId, RomMLibrary.knownGame(path)?.title))
            }
            return ready(path)
        }
        val file = RomMManager.fileForPath(path) ?: return fail(KitR.string.romm_game_not_found)
        val game = withContext(Dispatchers.IO) { RomMLibrary.open(file) } ?: return fail(KitR.string.romm_stream_unavailable)
        when (game.error) {
            NativeRomM.OPENED -> when {
                game.titleId.startsWith(COMMERCIAL_GAME) && !AppRepository.getFirmwareInstallState().hasRequiredComponents ->
                    fail(R.string.romm_needs_firmware)
                !NativeRomM.selectGame(file.path) -> fail(KitR.string.romm_stream_unavailable)
                else -> {
                    startActivity(Emulator.createLaunchIntent(this, game.titleId, game.title))
                    ready(path)
                }
            }
            NativeRomM.MISSING_LICENSE, NativeRomM.WRONG_LICENSE ->
                question = Question.License(game.details, isWrong = game.error == NativeRomM.WRONG_LICENSE)
            NativeRomM.NO_GAME -> fail(R.string.romm_no_game)
            else -> fail(R.string.romm_unreadable_game)
        }
    }

    private fun ready(path: String) {
        isReady = true
        RomMLibrary.onStarting(path)
        if (screenWaits) RomMLibrary.onPrepared(start = true)
        finish()
    }

    private fun fail(@StringRes message: Int) {
        question = Question.Failed(message)
    }

    /** Adds a license and opens the game again, which asks again if it's for something else. */
    private fun addLicense(add: () -> Unit) {
        question = null
        lifecycleScope.launch {
            withContext(Dispatchers.IO) { add() }
            open(path ?: return@launch)
        }
    }

    private fun copyLicense(uri: Uri) {
        val copy = File.createTempFile("license", ".rif", cacheDir)
        try {
            contentResolver.openInputStream(uri)?.use { source -> copy.outputStream().use(source::copyTo) }
            NativeLib.copyLicense(copy.path)
        } finally {
            copy.delete()
        }
    }

    @Composable
    private fun Content() {
        Surface(Modifier.fillMaxSize()) {
            Column(
                verticalArrangement = Arrangement.spacedBy(16.dp, Alignment.CenterVertically),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                if (question == null) {
                    CircularProgressIndicator()
                    Text(stringResource(KitR.string.romm_game_starting))
                }
            }
        }
        when (val asked = question) {
            null -> Unit
            is Question.Failed -> AlertDialog(
                onDismissRequest = ::finish,
                text = { Text(stringResource(asked.message)) },
                confirmButton = { TextButton(onClick = ::finish) { Text(stringResource(R.string.action_ok)) } },
            )
            is Question.License -> LicenseSourceDialog(
                title = stringResource(R.string.license_required_title),
                message = stringResource(if (asked.isWrong) R.string.romm_wrong_license else R.string.romm_missing_license, asked.contentId),
                onSelectLicenseFile = { licensePicker.launch(arrayOf("*/*")) },
                onEnterZrif = { zrif -> addLicense { NativeLib.createLicense(zrif) } },
                onDismiss = ::finish,
            )
        }
    }
}
