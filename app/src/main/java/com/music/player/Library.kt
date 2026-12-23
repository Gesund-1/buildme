package com.music.player

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document

data class Track(val uri: Uri, val name: String, val folder: String)

private val EXTENSIONS = setOf("mp3", "m4a", "flac", "wav", "ogg", "opus", "aac")

private fun clean(name: String) = name.replace('-', ' ').replace(Regex(" +"), " ").trim()

fun scan(context: Context, tree: Uri): List<Track> {
    val out = mutableListOf<Track>()
    val columns = arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE)
    fun walk(id: String, folder: String) {
        val children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id)
        context.contentResolver.query(children, columns, null, null, null)?.use { c ->
            while (c.moveToNext()) {
                val child = c.getString(0)
                val name = c.getString(1) ?: continue
                if (c.getString(2) == Document.MIME_TYPE_DIR) {
                    walk(child, if (folder.isEmpty()) name else "$folder/$name")
                } else if (name.substringAfterLast('.').lowercase() in EXTENSIONS) {
                    val uri = DocumentsContract.buildDocumentUriUsingTree(tree, child)
                    out.add(Track(uri, clean(name.substringBeforeLast('.')), folder))
                }
            }
        }
    }
    walk(DocumentsContract.getTreeDocumentId(tree), "")
    return out.sortedBy { it.name.lowercase() }
}
