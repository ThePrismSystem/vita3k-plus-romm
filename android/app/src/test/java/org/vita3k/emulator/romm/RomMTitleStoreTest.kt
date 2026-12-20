// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import io.github.theprismsystem.romm.RomMFile
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class RomMTitleStoreTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file = RomMFile(5, 1, "game.zip", 1000)
    private val title = RomMTitle("PCSE00001", "Game", "gd", "01.02", "PCSE00001", 1000)

    @Test
    fun `titles are there after a restart`() {
        RomMTitleStore { folder.root }.add(file, title)
        assertEquals(mapOf(5L to title), RomMTitleStore { folder.root }.of(listOf(file, file.copy(fileId = 6))))
    }

    @Test
    fun `a file that changed is read again`() {
        val store = RomMTitleStore { folder.root }
        store.add(file, title)
        assertEquals(emptyMap<Long, RomMTitle>(), store.of(listOf(file.copy(sizeBytes = 2000))))
    }

    @Test
    fun `a damaged store starts over`() {
        File(folder.root, "titles.json").writeText("{")
        val store = RomMTitleStore { folder.root }
        assertEquals(emptyMap<Long, RomMTitle>(), store.of(listOf(file)))
        store.add(file, title)
        assertEquals(mapOf(5L to title), RomMTitleStore { folder.root }.of(listOf(file)))
    }
}
