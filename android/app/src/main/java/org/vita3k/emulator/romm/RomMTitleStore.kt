// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import android.util.Log
import io.github.theprismsystem.romm.RomMFile
import kotlinx.serialization.Serializable
import kotlinx.serialization.builtins.MapSerializer
import kotlinx.serialization.builtins.serializer
import kotlinx.serialization.json.Json
import java.io.File

/** What was read from a game in RomM when it first started. [savedata] is the name of the folder with its saves. */
@Serializable
internal data class RomMTitle(
    val titleId: String,
    val title: String,
    val category: String,
    val version: String,
    val savedata: String,
    val sizeBytes: Long,
)

/** Keeps what was read from RomM's games, by file ID. */
internal class RomMTitleStore(private val directory: () -> File) {
    private val json = Json { ignoreUnknownKeys = true }
    private val serializer = MapSerializer(Long.serializer(), RomMTitle.serializer())
    private val known: MutableMap<Long, RomMTitle> by lazy {
        runCatching { json.decodeFromString(serializer, stored().readText()) }.getOrDefault(emptyMap()).toMutableMap()
    }

    private fun stored() = File(directory(), "titles.json")

    /** The titles of those [files] that were read and haven't changed since. */
    @Synchronized
    fun of(files: List<RomMFile>): Map<Long, RomMTitle> = files.mapNotNull { file ->
        known[file.fileId]?.takeIf { it.sizeBytes == file.sizeBytes }?.let { file.fileId to it }
    }.toMap()

    @Synchronized
    fun add(file: RomMFile, title: RomMTitle) {
        if (known.put(file.fileId, title) == title) return
        val partial = File(directory(), "titles.json.part")
        runCatching {
            partial.writeText(json.encodeToString(serializer, known))
            check(partial.renameTo(stored())) { "can't replace it" }
        }.onFailure { Log.w("RomM", "Saving the titles of RomM's games failed: ${it.message}") }
    }
}
