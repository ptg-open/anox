package org.noxmac.android

import android.content.Context
import android.net.Uri
import java.io.File
import java.nio.file.Files
import java.util.concurrent.CancellationException
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

internal class SavedGames(private val context: Context) {
    private val user = File(context.filesDir, "user").apply { mkdirs() }
    private val saves = File(user, "Save")
    private val rollback = File(user, ".save-rollback")
    private val replacement = File(user, ".save-replacement")
    val destinations = (1..13).map { "SAVE%04d".format(java.util.Locale.ROOT, it) }

    data class Candidate(val name: String, val directory: File, val description: String)

    class Collection(val directory: File, val slots: List<Candidate>) : AutoCloseable {
        override fun close() { directory.deleteRecursively() }
    }

    fun recoverPendingImport() {
        if (rollback.isDirectory) {
            if (!saves.exists()) check(rollback.renameTo(saves)) { "Could not restore the previous saves." }
            else rollback.deleteRecursively()
        }
        replacement.deleteRecursively()
    }

    fun occupied(): Set<String> = saves.list()?.map { it.uppercase() }?.toSet().orEmpty()

    fun description(slot: String): String? {
        val directory = saves.listFiles()?.firstOrNull { it.name.equals(slot, true) } ?: return null
        return describe(directory)
    }

    fun recovery(): Candidate? {
        val marker = File(user, "recovery")
        val slot = runCatching { marker.readText() }.getOrNull()
        if (slot != "RECOVERY_A" && slot != "RECOVERY_B") return null
        val directory = File(saves, slot)
        val description = describe(directory) ?: return null
        val timestamp = java.text.DateFormat.getDateTimeInstance().format(java.util.Date(marker.lastModified()))
        return Candidate("Recovery · $timestamp", directory, description)
    }

    fun export(uri: Uri) {
        val slots = saves.listFiles()?.filter { it.name.uppercase() in destinations + "AUTOSAVE" && complete(it) }.orEmpty()
        check(slots.isNotEmpty()) { "Start a campaign and save before exporting." }
        val stream = context.contentResolver.openOutputStream(uri) ?: error("Could not open the export location.")
        ZipOutputStream(stream.buffered()).use { zip ->
            for (slot in slots) {
                for (file in slot.walkTopDown().filter { it.isFile && !Files.isSymbolicLink(it.toPath()) }) {
                    zip.putNextEntry(ZipEntry("Save/${slot.name}/${file.relativeTo(slot).invariantSeparatorsPath}"))
                    file.inputStream().use { it.copyTo(zip) }
                    zip.closeEntry()
                }
            }
        }
    }

    fun inspect(uri: Uri, cancelled: () -> Boolean): Collection {
        val staging = Files.createTempDirectory(context.cacheDir.toPath(), "save-import-").toFile()
        try {
            val stream = context.contentResolver.openInputStream(uri) ?: error("Could not open the save ZIP.")
            var bytes = 0L
            val names = hashSetOf<String>()
            ZipInputStream(stream.buffered()).use { zip ->
                val buffer = ByteArray(65536)
                var entries = 0
                while (true) {
                    if (cancelled()) throw CancellationException()
                    val entry = zip.nextEntry ?: break
                    check(++entries <= 8192) { "Too many files in the save ZIP." }
                    val path = entry.name.trimEnd('/').split('/')
                    check(path.size <= 12 && path.none { part ->
                        part.isBlank() || part == "." || part == ".." ||
                            part.any { it.code < 32 || it in "\\:" }
                    }) { "The save ZIP contains an unsafe path." }
                    val relative = if (path.first().equals("Save", true)) path.drop(1) else path
                    val slotName = relative.firstOrNull()?.uppercase()
                    val output = if (!entry.isDirectory && relative.size >= 2 && slotName in destinations + "AUTOSAVE") {
                        val fileName = relative.last()
                        check(fileName.endsWith(".map", true) || fileName.equals("Player.plr", true)) {
                            "Unexpected content in campaign slot."
                        }
                        val target = File(staging, (listOf(slotName!!) + relative.drop(1)).joinToString("/"))
                        check(names.add(target.relativeTo(staging).path.lowercase())) { "Duplicate save file." }
                        target.parentFile?.mkdirs()
                        target.outputStream().buffered()
                    } else null
                    output.use {
                        while (true) {
                            if (cancelled()) throw CancellationException()
                            val count = zip.read(buffer)
                            if (count < 0) break
                            bytes += count
                            check(bytes <= 256L * 1024 * 1024) { "The save ZIP is too large." }
                            output?.write(buffer, 0, count)
                        }
                    }
                }
            }
            val slots = staging.listFiles().orEmpty().map { directory ->
                val description = describe(directory) ?: error("Incomplete or invalid save in ${directory.name}.")
                Candidate(directory.name, directory, description)
            }.sortedBy { it.name }
            check(slots.isNotEmpty()) { "No complete campaign slots were found." }
            return Collection(staging, slots)
        } catch (failure: Exception) {
            staging.deleteRecursively()
            throw failure
        }
    }

    fun install(selected: Map<String, Candidate>) {
        check(selected.isNotEmpty() && selected.keys.all { it in destinations })
        recoverPendingImport()
        check(replacement.mkdir())
        var committed = false
        try {
            if (saves.isDirectory) check(saves.copyRecursively(replacement, overwrite = true))
            for ((name, candidate) in selected) {
                val old = replacement.listFiles()?.firstOrNull { it.name.equals(name, true) }
                if (old != null) check(old.deleteRecursively())
                check(candidate.directory.copyRecursively(File(replacement, name)))
                check(complete(File(replacement, name)))
            }
            if (saves.exists()) check(saves.renameTo(rollback))
            check(replacement.renameTo(saves)) { "Could not install the selected saves." }
            committed = true
        } finally {
            if (!committed && !saves.exists() && rollback.exists()) rollback.renameTo(saves)
            if (committed) rollback.deleteRecursively()
            replacement.deleteRecursively()
        }
    }

    private fun complete(slot: File): Boolean = describe(slot) != null

    private fun describe(slot: File): String? {
        val player = slot.listFiles().orEmpty().firstOrNull {
            it.name.equals("Player.plr", true) && it.isFile && it.length() > 0
        } ?: return null
        if (slot.walkTopDown().none { it.isFile && it.extension.equals("map", true) && it.length() > 0 }) return null
        return NativeSaveInfo.describe(player.absolutePath)
    }
}

private object NativeSaveInfo {
    init {
        System.loadLibrary("SDL3")
        System.loadLibrary("noxcore")
    }

    external fun describe(path: String): String?
}
