package org.noxmac.android

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.res.AssetManager
import android.graphics.Color
import android.graphics.Typeface
import android.os.Bundle
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import java.io.File
import java.util.concurrent.CancellationException
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

class LauncherActivity : Activity() {
    private val data by lazy { GameData(this) }
    private val saves by lazy { SavedGames(this) }
    private val cancelled = AtomicBoolean(false)
    private val executor = Executors.newSingleThreadExecutor()
    private lateinit var controls: LinearLayout
    private lateinit var status: TextView
    private lateinit var progress: ProgressBar
    private lateinit var cancel: Button
    private var busy = false
    private var saveCollection: SavedGames.Collection? = null
    private var launchedData: String? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        launchedData = savedInstanceState?.getString("launched-data")
        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            setPadding(dp(24), dp(40), dp(24), dp(24))
        }
        val scroll = ScrollView(this).apply {
            isFillViewport = true
            setBackgroundColor(Color.rgb(27, 23, 20))
            addView(body)
        }
        setContentView(scroll)
        fun label(text: String, size: Float) = TextView(this).apply {
            setText(text)
            textSize = size
            setTextColor(Color.rgb(247, 232, 213))
            gravity = Gravity.CENTER
        }
        body.addView(label("Nox", 42f).apply { typeface = Typeface.SERIF })
        status = label("", 16f).apply { setPadding(0, dp(12), 0, dp(20)) }
        body.addView(status)
        controls = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        body.addView(controls, LinearLayout.LayoutParams(dp(320), LinearLayout.LayoutParams.WRAP_CONTENT))
        progress = ProgressBar(this).apply { visibility = GONE }
        body.addView(progress)
        cancel = Button(this).apply {
            text = "Cancel"
            visibility = GONE
            setOnClickListener { cancelled.set(true) }
        }
        body.addView(cancel)
        saves.recoverPendingImport()
        val firstLauncher = started.compareAndSet(false, true)
        if (firstLauncher && savedInstanceState == null) {
            runWork("Checking game files", cancellable = false) { data.recoverInterruptedImport() }
        } else {
            refresh()
        }
    }

    override fun onDestroy() {
        cancelled.set(true)
        saveCollection?.close()
        executor.shutdown()
        super.onDestroy()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        outState.putString("launched-data", launchedData)
    }

    private fun refresh(message: String? = null) {
        controls.removeAllViews()
        val installed = data.active()
        status.text = message ?: if (installed == null)
            "Choose a ZIP or folder containing your extracted Nox game files."
        else "Your game files are ready for offline play."

        if (installed != null) {
            addButton("Play") {
                runWork("Starting Nox", cancellable = false) {
                    installEngineResources(assets, File(filesDir, "engine"))
                    val user = File(filesDir, "user")
                    check(user.mkdirs() || user.isDirectory)
                    data.beginLaunch(installed)
                    runOnUiThread {
                        if (!isDestroyed) {
                            launchedData = installed.absolutePath
                            startActivityForResult(Intent(this, GameActivity::class.java)
                                .putExtra(GameActivity.DATA_PATH, installed.absolutePath), GAME)
                        }
                    }
                    null
                }
            }
            saves.recovery()?.let { recovery ->
                addButton("Restore recovery save") {
                    AlertDialog.Builder(this).setTitle(recovery.name)
                        .setMessage(recovery.description)
                        .setPositiveButton("Choose slot") { _, _ ->
                            pickDestination(listOf(recovery), linkedMapOf())
                        }
                        .setNegativeButton("Cancel", null).show()
                }
            }
            addButton("Verify game files") {
                runWork("Verifying files") {
                    val issues = data.verify(cancelled::get, ::fileProgress)
                    if (issues.isEmpty()) "Game files match the imported copy."
                    else "Missing or changed files: ${issues.take(4).joinToString()}. Reimport to repair."
                }
            }
            addButton("Storage information") {
                val gameBytes = installed.walkTopDown().filter { it.isFile }.sumOf { it.length() }
                val saves = File(filesDir, "user/Save")
                val saveBytes = saves.walkTopDown().filter { it.isFile }.sumOf { it.length() }
                AlertDialog.Builder(this).setTitle("Storage")
                    .setMessage("Game data: ${formatSize(gameBytes)}\nSaves: ${formatSize(saveBytes)}")
                    .setPositiveButton("Done", null).show()
            }
            addButton("Touch settings") { showTouchSettings() }
            addButton("Import saves") {
                startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/zip"), SAVE_IMPORT)
            }
            addButton("Export saves") {
                startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/zip").putExtra(Intent.EXTRA_TITLE, "Nox-saves.zip"), SAVE_EXPORT)
            }
        }
        addButton(if (installed == null) "Import ZIP" else "Reimport ZIP") {
            startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("application/zip"), ZIP)
        }
        addButton(if (installed == null) "Select folder" else "Reimport folder") {
            startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), FOLDER)
        }
    }

    @Deprecated("Activity results are used to keep the launcher independent of AndroidX.")
    override fun onActivityResult(requestCode: Int, resultCode: Int, result: Intent?) {
        super.onActivityResult(requestCode, resultCode, result)
        if (requestCode == GAME) {
            val attempted = launchedData ?: return
            launchedData = null
            refresh(runCatching { data.completeLaunch(attempted) }.getOrElse { it.message })
            return
        }
        val uri = result?.data ?: return
        if (resultCode != RESULT_OK) return
        if (requestCode == SAVE_IMPORT) {
            runWork("Reading save ZIP") {
                val archive = saves.inspect(uri, cancelled::get)
                runOnUiThread { if (isDestroyed) archive.close() else chooseSaves(archive) }
                null
            }
            return
        }
        if (requestCode == SAVE_EXPORT) {
            runWork("Exporting saves", cancellable = false) {
                saves.export(uri)
                "Saves exported."
            }
            return
        }
        if (requestCode !in ZIP..FOLDER) return
        runWork("Importing game files") {
            data.replace(uri, requestCode == FOLDER, cancelled::get, ::fileProgress)
            "Game files imported. Tap Play to start Nox."
        }
    }

    private fun runWork(label: String, cancellable: Boolean = true, work: () -> String?) {
        if (busy) return
        busy = true
        cancelled.set(false)
        status.text = label
        progress.visibility = VISIBLE
        cancel.visibility = if (cancellable) VISIBLE else GONE
        controls.visibility = GONE
        executor.execute {
            val message = try {
                work()
            } catch (_: CancellationException) {
                "Cancelled."
            } catch (failure: Exception) {
                failure.localizedMessage ?: "The operation could not finish."
            }
            runOnUiThread {
                if (!isDestroyed) {
                    busy = false
                    progress.visibility = GONE
                    cancel.visibility = GONE
                    controls.visibility = VISIBLE
                    refresh(message)
                }
            }
        }
    }

    private fun fileProgress(count: Int) = runOnUiThread {
        if (!isDestroyed && busy) status.text = "Processed $count files"
    }

    private fun addButton(title: String, action: () -> Unit) {
        controls.addView(Button(this).apply { text = title; setOnClickListener { action() } })
    }

    private fun showTouchSettings() {
        val file = File(filesDir, "user/touch-settings")
        val previous = if (file.isFile) file.readText().trim().split(" ") else listOf("0", "1")
        val choices = booleanArrayOf(previous.getOrNull(0) == "1", previous.getOrNull(1) != "0")
        AlertDialog.Builder(this).setTitle("Touch settings")
            .setMultiChoiceItems(arrayOf("Use tap-to-move", "Close panels on movement"), choices) { _, index, checked ->
                choices[index] = checked
            }
            .setNegativeButton("Cancel", null)
            .setNeutralButton("Reset zoom") { _, _ ->
                val zoom = File(filesDir, "user/camera-zoom")
                val reset = !zoom.exists() || zoom.delete()
                refresh(if (reset) "Camera zoom reset to 1×." else "Could not reset camera zoom.")
            }
            .setPositiveButton("Save") { _, _ ->
                file.parentFile?.mkdirs()
                file.writeText("${if (choices[0]) 1 else 0} ${if (choices[1]) 1 else 0}\n")
            }.show()
    }

    private fun chooseSaves(archive: SavedGames.Collection) {
        saveCollection = archive
        val selected = BooleanArray(archive.slots.size)
        val names = archive.slots.map { "${it.name} · ${it.description}" }.toTypedArray()
        AlertDialog.Builder(this).setTitle("Select campaign saves")
            .setMultiChoiceItems(names, selected) { _, index, checked -> selected[index] = checked }
            .setNegativeButton("Cancel") { _, _ -> closeSaveCollection() }
            .setOnCancelListener { closeSaveCollection() }
            .setPositiveButton("Choose slots") { _, _ ->
                pickDestination(archive.slots.filterIndexed { index, _ -> selected[index] }, linkedMapOf())
            }.show()
    }

    private fun pickDestination(remaining: List<SavedGames.Candidate>, assignments: MutableMap<String, SavedGames.Candidate>) {
        val next = remaining.firstOrNull()
        if (next == null) {
            if (assignments.isEmpty()) {
                closeSaveCollection()
                return
            }
            val archive = saveCollection
            saveCollection = null
            runWork("Restoring selected saves", cancellable = false) {
                archive.use { saves.install(assignments) }
                "Imported ${assignments.size} campaign save(s)."
            }
            return
        }

        val occupied = saves.occupied()
        val slots = saves.destinations.filter { it !in assignments }.sortedBy { it in occupied }
        val labels = slots.map { if (it in occupied) "$it (occupied)" else "$it (empty)" }
        fun proceed(slot: String?) {
            if (slot != null) assignments[slot] = next
            pickDestination(remaining.drop(1), assignments)
        }
        AlertDialog.Builder(this).setTitle("Destination for ${next.description}")
            .setItems((labels + "Skip this save").toTypedArray()) { _, index ->
                val slot = slots.getOrNull(index)
                if (slot == null || slot !in occupied) proceed(slot)
                else AlertDialog.Builder(this).setTitle("Replace $slot?")
                    .setMessage("Incoming: ${next.description}\nExisting: ${saves.description(slot) ?: slot}")
                    .setPositiveButton("Replace") { _, _ -> proceed(slot) }
                    .setNegativeButton("Choose another") { _, _ -> pickDestination(remaining, assignments) }
                    .setOnCancelListener { pickDestination(remaining, assignments) }.show()
            }
            .setNegativeButton("Cancel import") { _, _ -> closeSaveCollection() }
            .setOnCancelListener { closeSaveCollection() }.show()
    }

    private fun closeSaveCollection() {
        saveCollection?.close()
        saveCollection = null
    }

    private fun dp(size: Int) = (size * resources.displayMetrics.density).toInt()
    private fun formatSize(bytes: Long) = android.text.format.Formatter.formatFileSize(this, bytes)

    private fun installEngineResources(manager: AssetManager, target: File, path: String = "engine") {
        val entries = manager.list(path).orEmpty()
        if (entries.isNotEmpty()) {
            check(target.mkdirs() || target.isDirectory)
            for (name in entries) installEngineResources(manager, File(target, name), "$path/$name")
        } else {
            manager.open(path).use { input -> target.outputStream().use { output -> input.copyTo(output) } }
        }
    }

    private companion object {
        val started = AtomicBoolean(false)
        const val ZIP = 10
        const val FOLDER = 11
        const val SAVE_IMPORT = 12
        const val SAVE_EXPORT = 13
        const val GAME = 14
        const val VISIBLE = android.view.View.VISIBLE
        const val GONE = android.view.View.GONE
    }
}
