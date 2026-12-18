package org.noxmac.android

import org.libsdl.app.SDLActivity
import java.io.File

class GameActivity : SDLActivity() {
    override fun getLibraries() = arrayOf("SDL3", "noxcore")

    override fun getArguments(): Array<String> {
        val directory = requireNotNull(intent.getStringExtra(DATA_PATH))
        return arrayOf(
            "--game-dir", directory,
            "--save-dir", File(filesDir, "user/Save").absolutePath,
            "--log", File(filesDir, "user/noxcore.log").absolutePath,
            "--gpu", "--gpu-driver", "vulkan",
            "--input-mode", "mouse",
            "--no-update-check", "--no-xwis", "--no-lan", "--no-motd"
        )
    }

    companion object {
        internal const val DATA_PATH = "game-data-directory"
    }
}
