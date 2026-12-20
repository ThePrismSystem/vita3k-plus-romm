// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import android.content.Context
import androidx.appcompat.app.AppCompatActivity
import io.github.theprismsystem.romm.RomMHost
import io.github.theprismsystem.romm.StreamingStatsSetting
import io.github.theprismsystem.romm.ui.StreamingStatsPreference
import org.vita3k.emulator.R
import org.vita3k.emulator.data.AppRepository
import org.vita3k.emulator.data.AppStorage
import java.io.File

/** What the RomM kit needs from Vita3K. */
internal class VitaRomMHost(private val context: Context) : RomMHost {
    private companion object {
        const val VITA = "psvita"
    }

    override val tabsBySlug = mapOf(VITA to VITA)

    override val platformsJson = """["$VITA"]"""

    /** Games read from several threads at once, in pieces of up to some hundred KiB. */
    override val engineTuningJson = """{"cache":{"block_size_mib":1.0,"foreground_slots":6,""" +
        """"background_workers":4,"read_ahead":{"maximum_blocks":128},""" +
        """"progressive":{"minimum_open_seconds":5.0,"minimum_read_calls":64}}}"""

    override val supportsSaveStates = false

    override val streamingStats: StreamingStatsSetting = StreamingStatsPreference(context)

    override fun userDirectory() = File(AppStorage.storageRootPath(context))

    /** The saves are in a folder that the emulator names once it has started. */
    override suspend fun awaitDirectories() {
        AppRepository.awaitInitialized()
    }

    override fun requestLibraryRescan() = RomMLibrary.onLibraryChanged()

    override fun isSupportedFileName(name: String) = RomMGameRules.isSupportedFileName(name)

    override fun learnGame(path: String) = RomMLibrary.learnGame(path)

    override fun applyTheme(activity: AppCompatActivity) = activity.setTheme(R.style.Theme_Vita3K_RomM)

    override fun materialTheme(context: Context) = R.style.Theme_Vita3K_RomM
}
