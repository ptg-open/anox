package org.noxmac.android

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import android.util.AtomicFile
import java.io.File
import java.io.InputStream
import java.security.MessageDigest
import java.util.UUID
import java.util.concurrent.CancellationException
import java.util.zip.ZipInputStream

internal class GameData(private val context: Context) {
    private val root = File(context.filesDir, "game-data").apply { mkdirs() }
    private val pointer = AtomicFile(File(root, "active"))
    private val gameFiles = setOf(
        "audio.bag", "audio.idx", "default.cfg", "default.fnt", "default.pal",
        "gamedata.bin", "large.fnt", "mapcycle.txt", "modifier.bin", "monster.bin",
        "motd.txt", "nox.csf", "number.fnt", "small.fnt", "soundset.bin", "thing.bin",
        "video.bag", "video.idx", "video8.bag", "video8.idx"
    )
    private val gameFolders = mapOf(
        "dialog" to setOf("wav"), "maps" to setOf("map", "nxz", "rul"),
        "movies" to setOf("vqa"), "music" to setOf("wav", "mp3"),
        "window" to setOf("wnd")
    )
    private val required = setOf(
        "thing.bin", "gamedata.bin", "modifier.bin", "monster.bin", "soundset.bin",
        "audio.bag", "audio.idx", "video.bag", "video.idx", "nox.csf", "default.cfg",
        "window/mainmenu.wnd", "maps/war01a/war01a.map", "maps/wiz01a/wiz01a.map",
        "maps/con01a/con01a.map"
    )

    private fun generations(): List<File> = runCatching { pointer.readFully().decodeToString() }
        .getOrDefault("").lineSequence()
        .filter(generationName::matches)
        .map { File(root, it) }.filter { File(it, manifestName).isFile }.take(2).toList()

    fun active(): File? = generations().firstOrNull()

    fun beginLaunch(selected: File) {
        val current = generations()
        check(current.firstOrNull() == selected) { "The selected game files changed. Tap Play again." }
        if (current.size > 1) File(selected, ".launching").createNewFile()
    }

    fun recoverInterruptedImport(): String? {
        val selected = active()
        val message = selected?.takeIf { File(it, ".launching").isFile }
            ?.let { completeLaunch(it.absolutePath) }
        root.listFiles()?.filter {
            it.isDirectory && generationName.matches(it.name) && !File(it, manifestName).exists()
        }?.forEach { it.deleteRecursively() }
        return message
    }

    fun completeLaunch(attempted: String): String? {
        val current = generations()
        val selected = current.firstOrNull()?.takeIf { it.absolutePath == attempted } ?: return null
        if (File(selected, ".opened").isFile) {
            if (current.size > 1) {
                pointTo(listOf(selected))
                current[1].deleteRecursively()
            }
            File(selected, ".launching").delete()
            return null
        }
        if (current.size == 2) {
            pointTo(listOf(current[1]))
            selected.deleteRecursively()
            return "The replacement could not open. The previous game files are available."
        }
        return "The game did not finish loading. Verify or reimport your game files."
    }

    private fun pointTo(directories: List<File>) {
        val value = directories.joinToString("\n") { it.name }
        val output = pointer.startWrite()
        try {
            output.write(value.encodeToByteArray())
        } catch (failure: Exception) {
            pointer.failWrite(output)
            throw failure
        }
        pointer.finishWrite(output)
        check(pointer.readFully().decodeToString() == value) { "Could not activate the imported files." }
    }

    fun replace(uri: Uri, folder: Boolean, cancelled: () -> Boolean, progress: (Int) -> Unit) {
        val staging = File(root, "data-${UUID.randomUUID()}")
        check(staging.mkdir()) { "Could not create a private import folder." }
        val imported = sortedMapOf<String, String>()
        var bytes = 0L
        var prefix: String? = null
        var committed = false

        fun add(path: List<String>, stream: InputStream) {
            if (cancelled()) throw CancellationException()
            val relative = if (accepted(path)) path else path.drop(1).takeIf { accepted(it) } ?: return
            val sourceRoot = if (relative.size == path.size) "" else path.first()
            check(prefix == null || prefix == sourceRoot) { "Choose a single Nox game folder." }
            prefix = sourceRoot
            val key = relative.joinToString("/") { it.lowercase() }
            check(key !in imported && imported.size < 10_000) { "Duplicate or excess game files." }
            val target = File(staging, key)
            target.parentFile?.mkdirs()
            val hash = MessageDigest.getInstance("SHA-256")
            target.outputStream().buffered().use { output ->
                val buffer = ByteArray(128 * 1024)
                var length = 0L
                while (true) {
                    if (cancelled()) throw CancellationException()
                    val count = stream.read(buffer)
                    if (count < 0) break
                    length += count
                    bytes += count
                    check(bytes <= 4L * 1024 * 1024 * 1024) { "The game data exceeds 4 GB." }
                    hash.update(buffer, 0, count)
                    output.write(buffer, 0, count)
                }
                imported[key] = "$length\t${hash.hexDigest()}"
            }
            if (imported.size % 30 == 0) progress(imported.size)
        }

        try {
            if (folder) {
                val doc = DocumentsContract.getTreeDocumentId(uri)
                visitFolder(uri, doc, emptyList(), cancelled, ::add)
            } else {
                val input = context.contentResolver.openInputStream(uri)
                    ?: error("Could not open the ZIP.")
                ZipInputStream(input.buffered()).use { archive ->
                    var entries = 0
                    while (true) {
                        val entry = archive.nextEntry ?: break
                        check(++entries <= 20_000) { "Too many entries in the ZIP." }
                        if (cancelled()) throw CancellationException()
                        val path = entry.name.trimEnd('/').split('/')
                        validatePath(path)
                        if (!entry.isDirectory) add(path, archive)
                        // Advancing drains an ignored member. Bound that work too.
                        if (!entry.isDirectory && !accepted(path) && !accepted(path.drop(1))) {
                            val buffer = ByteArray(32 * 1024)
                            while (true) {
                                if (cancelled()) throw CancellationException()
                                val count = archive.read(buffer)
                                if (count < 0) break
                                bytes += count
                                check(bytes <= 4L * 1024 * 1024 * 1024) { "The ZIP is too large." }
                            }
                        }
                    }
                }
            }
            val missing = required.filter { !File(staging, it).let { f -> f.isFile && f.length() > 0 } }
            check(missing.isEmpty()) { "Missing game files: ${missing.take(5).joinToString()}." }
            File(staging, manifestName).writeText(
                imported.entries.joinToString("\n", postfix = "\n") { "${it.key}\t${it.value}" }
            )
            if (cancelled()) throw CancellationException()
            val existing = generations()
            val previous = existing.firstOrNull { File(it, ".opened").isFile } ?: existing.firstOrNull()
            pointTo(listOfNotNull(staging, previous))
            committed = true
            existing.filter { it != previous }.forEach { it.deleteRecursively() }
        } finally {
            if (!committed) staging.deleteRecursively()
        }
    }

    fun verify(cancelled: () -> Boolean, progress: (Int) -> Unit): List<String> {
        val data = active() ?: error("Import game files first.")
        return File(data, manifestName).useLines { lines ->
            lines.mapIndexedNotNull { index, line ->
                if (cancelled()) throw CancellationException()
                val (path, size, hash) = line.split('\t', limit = 3)
                val file = File(data, path)
                if (index % 30 == 0) progress(index)
                path.takeUnless { file.isFile && file.length().toString() == size && checksum(file, cancelled) == hash }
            }.toList()
        }
    }

    private fun visitFolder(
        uri: Uri, id: String, prefix: List<String>, cancelled: () -> Boolean,
        add: (List<String>, InputStream) -> Unit
    ) {
        val resolver = context.contentResolver
        val children = DocumentsContract.buildChildDocumentsUriUsingTree(uri, id)
        val columns = arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE)
        val cursor = resolver.query(children, columns, null, null, null) ?: error("Could not read the selected folder.")
        cursor.use {
            while (it.moveToNext()) {
                if (cancelled()) throw CancellationException()
                val child = it.getString(0)
                val name = it.getString(1)
                val path = prefix + name
                validatePath(path)
                if (it.getString(2) == Document.MIME_TYPE_DIR) {
                    if (path.size < 2 || (path.size < 5 && path.take(2).any { name -> name.lowercase() in gameFolders })) {
                        visitFolder(uri, child, path, cancelled, add)
                    }
                } else if (accepted(path) || accepted(path.drop(1))) {
                    val document = DocumentsContract.buildDocumentUriUsingTree(uri, child)
                    val stream = resolver.openInputStream(document) ?: error("Could not read $name.")
                    stream.buffered().use { input -> add(path, input) }
                }
            }
        }
    }

    private fun accepted(path: List<String>): Boolean {
        if (path.any { it.startsWith(".") || it == "__MACOSX" }) return false
        return when (path.size) {
            0 -> false
            1 -> path.first().lowercase() in gameFiles
            else -> path.last().substringAfterLast('.', "").lowercase() in
                gameFolders[path.first().lowercase()].orEmpty()
        }
    }

    private fun validatePath(path: List<String>) {
        check(path.size <= 32 && path.none {
            it.isBlank() || it == "." || it == ".." || it.any { c -> c == '\\' || c == '/' || c == ':' || c.code < 32 }
        }) { "The archive contains an unsafe path." }
    }

    private fun checksum(file: File, cancelled: () -> Boolean): String {
        val hash = MessageDigest.getInstance("SHA-256")
        file.inputStream().buffered().use { input ->
            val buffer = ByteArray(128 * 1024)
            while (true) {
                if (cancelled()) throw CancellationException()
                val count = input.read(buffer)
                if (count < 0) break
                hash.update(buffer, 0, count)
            }
        }
        return hash.hexDigest()
    }

    private fun MessageDigest.hexDigest() = digest().joinToString("") { "%02x".format(it.toInt() and 255) }

    private companion object {
        val generationName = Regex("data-[0-9a-f-]{36}")
        const val manifestName = ".import-manifest"
    }
}
