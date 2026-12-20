// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import io.github.theprismsystem.romm.RomMFile
import io.github.theprismsystem.romm.RomMGameLink
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.vita3k.emulator.romm.RomMGameRules.OnDevice

class RomMGameRulesTest {
    private fun file(id: Long, name: String, rom: Long = id, romName: String? = null, category: String? = null, size: Long = 1000) =
        RomMFile(id, rom, name, size, "psvita", category, romName)

    private val racer = file(1, "Racer (USA).zip", romName = "Racer")
    private val puzzle = file(2, "Puzzle [PCSE00002].pkg", romName = "Puzzle")
    private val titles = mapOf(1L to "PCSE00001")

    @Test
    fun `plays packages and archives`() {
        for (name in listOf("a.pkg", "a.zip", "A.VPK")) assertTrue(name, RomMGameRules.isSupportedFileName(name))
        for (name in listOf("a.rif", "work.bin", "a.7z", "a")) assertFalse(name, RomMGameRules.isSupportedFileName(name))
    }

    @Test
    fun `a title ID comes from the game or from the name of its file`() {
        assertEquals("PCSE00001", RomMGameRules.titleIdOf(racer, titles))
        assertNull(RomMGameRules.titleIdOf(racer, emptyMap()))
        assertEquals("PCSE00002", RomMGameRules.titleIdOf(puzzle, emptyMap()))
        assertEquals("PCSG00123", RomMGameRules.titleIdOf(file(3, "JP0000-PCSG00123_00-0000000000000000.pkg"), emptyMap()))
        assertNull(RomMGameRules.titleIdOf(file(4, "XPCSE000012.zip"), emptyMap()))
    }

    @Test
    fun `games on the device aren't listed twice`() {
        val catalog = listOf(racer, puzzle, file(5, "Other.zip", romName = "Other"))
        val onDevice = listOf(OnDevice("PCSE00001", "A different name"), OnDevice("PCSE00002", "Puzzle"))
        assertEquals(listOf(5L), RomMGameRules.remoteGames(onDevice, catalog, titles).map { it.fileId })
    }

    @Test
    fun `a game whose title ID isn't known is found by its name`() {
        val onDevice = listOf(OnDevice("PCSE00001", "RACER™"))
        assertEquals(emptyList<RomMFile>(), RomMGameRules.remoteGames(onDevice, listOf(racer), emptyMap()))
        assertEquals(mapOf("PCSE00001" to RomMGameLink(1, 1, "Racer (USA).zip")), RomMGameRules.links(onDevice, listOf(racer), emptyMap()))
    }

    @Test
    fun `the name doesn't count when the title IDs differ`() {
        val onDevice = listOf(OnDevice("PCSB00009", "Racer"))
        assertEquals(listOf(racer), RomMGameRules.remoteGames(onDevice, listOf(racer), titles))
        assertEquals(emptyMap<String, RomMGameLink>(), RomMGameRules.links(onDevice, listOf(racer), titles))
    }

    @Test
    fun `a game without a name in letters isn't found by it`() {
        val nameless = file(6, "---.zip", romName = "???")
        assertEquals(listOf(nameless), RomMGameRules.remoteGames(listOf(OnDevice("PCSE00001", "!!!")), listOf(nameless), emptyMap()))
    }

    @Test
    fun `several files with a title ID link to the first`() {
        val copy = file(9, "Copy [PCSE00002].zip", rom = 8)
        assertEquals(
            mapOf("PCSE00002" to RomMGameLink(2, 2, "Puzzle [PCSE00002].pkg")),
            RomMGameRules.links(listOf(OnDevice("PCSE00002", "Puzzle")), listOf(copy, puzzle), emptyMap()),
        )
    }

    @Test
    fun `a game opens with its updates, add-ons and licenses`() {
        val game = file(10, "Game.pkg", rom = 7)
        val update = file(11, "1.01.pkg", rom = 7, category = "update")
        val addOn = file(12, "extra.zip", rom = 7, category = "dlc")
        val license = file(13, "work.bin", rom = 7, size = 512)
        val rif = file(14, "UP0000-PCSE00001_00-0000000000000000.rif", rom = 7, category = "dlc", size = 512)
        val others = listOf(
            file(15, "Hack.zip", rom = 7, category = "hack"),
            file(16, "notes.txt", rom = 7, category = "update"),
            file(17, "data.bin", rom = 7, size = 4096),
        )
        val files = RomMGameRules.filesOf(game, listOf(license, addOn, update, game, rif) + others)
        assertEquals(listOf(game, addOn, update).map { it.path }, files.content)
        assertEquals(listOf(license, rif).map { it.path }, files.licenses)
    }
}
