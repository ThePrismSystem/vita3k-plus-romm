// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class VitaSaveRulesTest {
    @get:Rule
    val folder = TemporaryFolder()

    private fun write(name: String) = File(folder.root, name).apply {
        parentFile!!.mkdirs()
        writeText(name)
    }

    @Test
    fun `a save is everything in the game's folder`() {
        write("PCSE00001/slot0/data.bin")
        write("PCSE00001/sce_sys/param.sfo")
        write("PCSE00002/data.bin")
        val members = VitaSaveRules.members(folder.root, "PCSE00001")
        assertEquals(listOf("PCSE00001/sce_sys/param.sfo", "PCSE00001/slot0/data.bin"), members.map { it.name })
        assertEquals("PCSE00001/slot0/data.bin", members.last().file.readText())
    }

    @Test
    fun `a game that wasn't played has none`() {
        assertEquals(emptyList<String>(), VitaSaveRules.members(folder.root, "PCSE00001").map { it.name })
        write("other.txt")
        assertEquals(emptyList<String>(), VitaSaveRules.members(folder.root, "").map { it.name })
    }

    @Test
    fun `an archive may only write to the game's folder`() {
        assertTrue(VitaSaveRules.accepts("PCSE00001", "PCSE00001/slot0/data.bin"))
        for (name in listOf(
            "PCSE00002/data.bin", "PCSE00001", "PCSE00001/", "PCSE00001/../PCSE00002/a", "/PCSE00001/a", "PCSE00001x/a", "data.bin",
        )) {
            assertFalse(name, VitaSaveRules.accepts("PCSE00001", name))
        }
        assertFalse(VitaSaveRules.accepts("", "/data.bin"))
    }
}
