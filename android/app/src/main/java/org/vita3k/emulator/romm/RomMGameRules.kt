// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import io.github.theprismsystem.romm.RomMCatalog
import io.github.theprismsystem.romm.RomMFile
import io.github.theprismsystem.romm.RomMGameLink
import io.github.theprismsystem.romm.RomMGameNames
import io.github.theprismsystem.romm.RomMPaths

/** How the games in RomM and those on the device belong together. */
internal object RomMGameRules {
    private val GAMES = setOf("pkg", "zip", "vpk")
    private val LICENSES = setOf("rif", "bin")
    private const val LICENSE_SIZE = 512L
    private val TITLE_ID = Regex("""(?<![A-Z0-9])PC[A-Z]{2}\d{5}(?!\d)""")

    class OnDevice(val titleId: String, val title: String)

    /** The paths that a game is opened with: its own first. */
    class Files(val content: List<String>, val licenses: List<String>)

    fun isSupportedFileName(name: String) = RomMPaths.hasExtension(name, GAMES)

    fun filesOf(game: RomMFile, ofRom: List<RomMFile>): Files {
        val addOns = ofRom.filter { it.category in RomMCatalog.ADD_ON_CATEGORIES && isSupportedFileName(it.filename) }
        val licenses = ofRom.filter { RomMPaths.hasExtension(it.filename, LICENSES) && it.sizeBytes == LICENSE_SIZE }
        return Files((listOf(game) + addOns).map { it.path }, licenses.map { it.path })
    }

    /** [titles]: the title IDs of the games read so far, by RomM's file ID. */
    fun titleIdOf(file: RomMFile, titles: Map<Long, String>): String? =
        titles[file.fileId] ?: TITLE_ID.find(file.filename)?.value

    private fun nameKey(name: String) = name.filter(Char::isLetterOrDigit).lowercase()

    /** For each of the [catalog]'s games that is on the device too, the title ID. */
    private fun matches(onDevice: List<OnDevice>, catalog: List<RomMFile>, titles: Map<Long, String>): Map<RomMFile, String> {
        val titleIds = onDevice.mapTo(HashSet()) { it.titleId }
        val byName = onDevice.associate { nameKey(it.title) to it.titleId } - ""
        val names = RomMGameNames.names(catalog)
        return catalog.mapNotNull { file ->
            val titleId = titleIdOf(file, titles)?.let { id -> id.takeIf { it in titleIds } ?: return@mapNotNull null }
                ?: byName[nameKey(names.getValue(file.fileId))]
            titleId?.let { file to it }
        }.toMap()
    }

    /** The games that aren't on the device. */
    fun remoteGames(onDevice: List<OnDevice>, catalog: List<RomMFile>, titles: Map<Long, String>): List<RomMFile> =
        catalog - matches(onDevice, catalog, titles).keys

    /** The games on the device that RomM has as well, by title ID. */
    fun links(onDevice: List<OnDevice>, catalog: List<RomMFile>, titles: Map<Long, String>): Map<String, RomMGameLink> =
        matches(onDevice, catalog.sortedByDescending { it.fileId }, titles).entries
            .associate { (file, titleId) -> titleId to RomMGameLink(file.romId, file.fileId, file.filename) }
}
