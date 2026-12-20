// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import io.github.theprismsystem.romm.sync.SaveMember
import io.github.theprismsystem.romm.sync.SaveSets
import java.io.File

/**
 * A save travels as files named relative to a user's `savedata` folder on the console's storage, so
 * the archive can also be unpacked there by hand.
 */
internal object VitaSaveRules {
    /** [folder] is the name of the game's folder, usually its title ID. */
    fun members(savedata: File, folder: String): List<SaveMember> {
        if (folder.isEmpty()) return emptyList()
        return File(savedata, folder).walkTopDown().filter { it.isFile }
            .map { SaveMember(it.relativeTo(savedata).invariantSeparatorsPath, it) }
            .sortedBy { it.name }.toList()
    }

    fun accepts(folder: String, name: String): Boolean =
        folder.isNotEmpty() && SaveSets.isSafeRelative(name) && name.startsWith("$folder/") && !name.endsWith('/')
}
