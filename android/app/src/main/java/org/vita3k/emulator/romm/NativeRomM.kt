// SPDX-License-Identifier: GPL-2.0-or-later

package org.vita3k.emulator.romm

import androidx.annotation.Keep

/** The emulator's side of streaming, in vita3k/android/jni/native_romm.cpp. */
@Keep
internal object NativeRomM {
    // content::TitleError
    const val OPENED = 0
    const val NO_GAME = 1
    const val MISSING_LICENSE = 2
    const val WRONG_LICENSE = 3

    /** What a game's param.sfo says. [details] is the content ID if the license for it is missing or wrong. */
    @Keep
    class Game(
        @JvmField val error: Int,
        @JvmField val details: String,
        @JvmField val titleId: String,
        @JvmField val title: String,
        @JvmField val category: String,
        @JvmField val version: String,
        @JvmField val savedata: String,
    )

    /** Opens the game at the first of [paths] with the updates and add-ons at the others. Null if it can't be read. */
    @JvmStatic external fun openGame(paths: Array<String>, licenses: Array<String>): Game?

    /** The next launch streams the game at [path], which has to be the last one that was opened; with null, none. */
    @JvmStatic external fun selectGame(path: String?): Boolean

    /** Returns [has its own settings, compatibility, last played, seconds played]. */
    @JvmStatic external fun titleState(titleId: String): LongArray

    /** The folder with the active user's saves; null until the emulator has started. */
    @JvmStatic external fun saveFolder(): String?

    /** The name and the save folder of an installed app. */
    @JvmStatic external fun installedApp(titleId: String): Array<String>?
}
