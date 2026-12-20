package org.noxmac.android

import android.content.Context
import android.view.MotionEvent
import android.view.View
import org.libsdl.app.SDLActivity
import org.libsdl.app.SDLSurface
import java.io.File

class GameActivity : SDLActivity() {
    override fun getLibraries() = arrayOf("SDL3", "noxcore")

    override fun createSDLSurface(context: Context): SDLSurface = object : SDLSurface(context) {
        override fun onTouch(view: View, event: MotionEvent): Boolean {
            // MotionEvent positions are in view coordinates. SDL's surface dimensions
            // describe the render buffer, which Android may scale to fit the view.
            val surfaceWidth = mWidth
            val surfaceHeight = mHeight
            try {
                if (width > 1) mWidth = width.toFloat()
                if (height > 1) mHeight = height.toFloat()
                return super.onTouch(view, event)
            } finally {
                mWidth = surfaceWidth
                mHeight = surfaceHeight
            }
        }
    }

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
