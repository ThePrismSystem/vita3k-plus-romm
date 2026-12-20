// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import io.github.theprismsystem.romm.RomMGameNames
import io.github.theprismsystem.romm.RomMManager
import io.github.theprismsystem.romm.sync.SaveAdapter
import io.github.theprismsystem.romm.sync.SaveMember
import io.github.theprismsystem.romm.sync.SaveTarget
import java.io.File

/** Vita3K's saves for the RomM kit. A game in RomM is known by its title ID, so not before it first started. */
internal object VitaSaveAdapter : SaveAdapter {
    override val emulator = "vita3k"

    override fun target(path: String): SaveTarget? {
        val game = RomMLibrary.knownGame(path) ?: return null
        val romId = RomMManager.romIdFor(path, game.titleId) ?: return null
        val nameInRomM = RomMManager.fileForPath(path)?.filename ?: RomMManager.linkFor(path, game.titleId)?.fileName.orEmpty()
        return SaveTarget(
            key = game.titleId,
            romId = romId,
            title = game.title,
            baseName = RomMGameNames.baseName(nameInRomM).ifEmpty { game.titleId },
            detail = game.savedata,
        )
    }

    override fun saveRoot(target: SaveTarget) = File(checkNotNull(NativeRomM.saveFolder()) { "Vita3K hasn't started" })

    override fun saveMembers(target: SaveTarget): List<SaveMember> = VitaSaveRules.members(saveRoot(target), target.detail)

    override fun accepts(target: SaveTarget, entryName: String) = VitaSaveRules.accepts(target.detail, entryName)
}
