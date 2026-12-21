package id.myconvert.app

import android.app.Activity
import android.os.Bundle
import android.content.Intent
import android.net.Uri
import android.graphics.Color
import android.view.Gravity
import android.view.View
import android.widget.*
import androidx.documentfile.provider.DocumentFile
import com.arthenica.ffmpegkit.FFmpegKit
import com.arthenica.ffmpegkit.ReturnCode
import java.io.File
import java.io.FileOutputStream
import java.util.Locale
import java.util.concurrent.Executors

class MainActivity : Activity() {
    private val pickSource = 100
    private val pickOutput = 101
    private var sourceTree: Uri? = null
    private var outputTree: Uri? = null
    private lateinit var sourceLabel: TextView
    private lateinit var outputLabel: TextView
    private lateinit var status: TextView
    private lateinit var progress: ProgressBar
    private lateinit var formatSpinner: Spinner
    private lateinit var modeSpinner: Spinner
    private lateinit var crfSpinner: Spinner
    private lateinit var resolutionSpinner: Spinner
    private lateinit var bitrateSpinner: Spinner
    private lateinit var filterSpinner: Spinner
    private lateinit var startButton: Button
    private val executor = Executors.newSingleThreadExecutor()
    private var busy = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.statusBarColor = Color.rgb(30, 38, 52)
        window.navigationBarColor = Color.BLACK
        buildUi()
    }

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.rgb(190, 190, 190))
            setPadding(dp(16), dp(12), dp(16), dp(12))
        }
        val header = TextView(this).apply {
            text = "MY CONVERT\\nFFmpeg Toolkit"
            textSize = 23f; setTextColor(Color.WHITE); gravity = Gravity.CENTER
            setBackgroundColor(Color.rgb(28, 48, 75)); setPadding(dp(10), dp(18), dp(10), dp(18))
        }
        root.addView(header)
        val card = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; setBackgroundColor(Color.WHITE)
            setPadding(dp(14), dp(14), dp(14), dp(14))
        }
        val scroller = ScrollView(this)
        scroller.addView(card)
        root.addView(scroller, LinearLayout.LayoutParams(-1, 0, 1f))

        card.addView(section("SUMBER & TUJUAN"))
        val pickSourceBtn = button("Pilih folder sumber")
        card.addView(pickSourceBtn)
        sourceLabel = label("Folder sumber belum dipilih")
        card.addView(sourceLabel)
        val pickOutputBtn = button("Pilih folder output")
        card.addView(pickOutputBtn)
        outputLabel = label("Folder output belum dipilih")
        card.addView(outputLabel)

        card.addView(section("MODE PEMROSESAN"))
        modeSpinner = spinner(listOf("Folder batch — filter extension", "Folder batch — semua file media"))
        card.addView(modeSpinner)
        filterSpinner = spinner(listOf(".mp4", ".mov", ".mkv", ".avi", ".mp3", ".wav", ".m4a", ".flac", ".webm", ".3gp", ".ogg"))
        card.addView(label("Extension sumber (filter batch)"))
        card.addView(filterSpinner)

        card.addView(section("FFMPEG • FORMAT & KUALITAS"))
        formatSpinner = spinner(listOf(
            "MP4 — H.264 + AAC", "MP4 — stream copy (tanpa encode)",
            "MKV — H.264 + AAC", "MP3 — audio 192 kbps",
            "MP3 — audio 128 kbps", "WAV — audio PCM",
            "AAC — audio 192 kbps", "GIF — animasi 10 FPS",
            "Tetap extension — kompres video"
        ))
        card.addView(label("Format output"))
        card.addView(formatSpinner)
        resolutionSpinner = spinner(listOf("Original", "1080p", "720p", "480p", "360p"))
        card.addView(label("Resolusi video"))
        card.addView(resolutionSpinner)
        crfSpinner = spinner((18..35).map { "CRF $it" })
        crfSpinner.setSelection(10) // CRF 28
        card.addView(label("Kualitas / kompresi video (CRF)"))
        card.addView(crfSpinner)
        bitrateSpinner = spinner(listOf("64k", "96k", "128k", "192k", "256k", "320k"))
        bitrateSpinner.setSelection(3)
        card.addView(label("Bitrate audio"))
        card.addView(bitrateSpinner)

        card.addView(section("ANTREAN"))
        progress = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply { max = 100 }
        card.addView(progress)
        status = label("Siap. File asli tidak diubah.")
        card.addView(status)
        startButton = button("MULAI BATCH CONVERT")
        card.addView(startButton)
        card.addView(label("Tips: gunakan filter extension untuk memproses semua file seperti *.mp4 di folder. Output disimpan dengan nama baru."))
        setContentView(root)

        pickSourceBtn.setOnClickListener { chooseFolder(pickSource) }
        pickOutputBtn.setOnClickListener { chooseFolder(pickOutput) }
        startButton.setOnClickListener { startBatch() }
        formatSpinner.onItemSelectedListener = simpleListener {
            val audio = it.contains("MP3") || it.contains("WAV") || it.contains("AAC")
            resolutionSpinner.isEnabled = !audio && !it.contains("GIF") && !it.contains("copy")
            crfSpinner.isEnabled = !audio && !it.contains("GIF") && !it.contains("copy")
            bitrateSpinner.isEnabled = audio || !it.contains("copy")
        }
    }

    private fun chooseFolder(request: Int) {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        startActivityForResult(intent, request)
    }

    @Deprecated("legacy result API used for simple SAF handling")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != RESULT_OK || data?.data == null) return
        val uri = data.data!!
        try {
            contentResolver.takePersistableUriPermission(uri,
                data.flags and (Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION))
        } catch (_: Exception) {}
        if (requestCode == pickSource) {
            sourceTree = uri
            sourceLabel.text = "Sumber: ${DocumentFile.fromTreeUri(this, uri)?.name ?: "folder dipilih"}"
        } else if (requestCode == pickOutput) {
            outputTree = uri
            outputLabel.text = "Output: ${DocumentFile.fromTreeUri(this, uri)?.name ?: "folder dipilih"}"
        }
    }

    private fun startBatch() {
        if (busy) return
        val src = sourceTree?.let { DocumentFile.fromTreeUri(this, it) }
        val dst = outputTree?.let { DocumentFile.fromTreeUri(this, it) }
        if (src == null || dst == null || !src.isDirectory || !dst.isDirectory) {
            status.text = "Pilih folder sumber dan folder output terlebih dahulu."
            return
        }
        val filter = filterSpinner.selectedItem.toString().lowercase(Locale.ROOT)
        val allMedia = modeSpinner.selectedItemPosition == 1
        val supported = setOf(".mp4", ".mov", ".mkv", ".avi", ".mp3", ".wav", ".m4a", ".flac", ".webm", ".3gp", ".ogg")
        val list = src.listFiles().filter { f ->
            f.isFile && f.name?.let { name ->
                val ext = name.substringAfterLast('.', "").lowercase(Locale.ROOT).let { if (it.isEmpty()) "" else ".$it" }
                if (allMedia) ext in supported else ext == filter
            } == true
        }
        if (list.isEmpty()) { status.text = "Tidak ada file cocok pada folder sumber."; return }
        busy = true
        startButton.isEnabled = false
        progress.max = list.size
        progress.progress = 0
        status.text = "Menyiapkan ${list.size} file…"
        executor.execute { processAt(list, 0, dst) }
    }

    private fun processAt(files: List<DocumentFile>, index: Int, outputDir: DocumentFile) {
        if (index >= files.size) {
            runOnUiThread {
                busy = false; startButton.isEnabled = true
                progress.progress = files.size
                status.text = "Batch selesai: ${files.size} file diproses."
            }
            return
        }
        val doc = files[index]
        val originalName = doc.name ?: "media_$index"
        val stem = originalName.substringBeforeLast('.', originalName)
        val choice = formatSpinner.selectedItem.toString()
        val ext = when {
            choice.startsWith("MP4") -> "mp4"
            choice.startsWith("MKV") -> "mkv"
            choice.startsWith("MP3") -> "mp3"
            choice.startsWith("WAV") -> "wav"
            choice.startsWith("AAC") -> "aac"
            choice.startsWith("GIF") -> "gif"
            else -> originalName.substringAfterLast('.', "mp4")
        }
        val uniqueName = "$stem-converted.$ext"
        val inFile = File(cacheDir, "in_${index}_${System.nanoTime()}.${originalName.substringAfterLast('.', "bin")}")
        val outFile = File(cacheDir, "out_${index}_${System.nanoTime()}.$ext")
        try {
            contentResolver.openInputStream(doc.uri)?.use { input -> inFile.outputStream().use { input.copyTo(it) } }
                ?: throw IllegalStateException("Input file cannot be opened")
        } catch (e: Exception) {
            updateProgress(index, files.size, "Gagal membaca $originalName: ${e.message}")
            processAt(files, index + 1, outputDir); return
        }
        val command = buildCommand(inFile.absolutePath, outFile.absolutePath, choice)
        FFmpegKit.executeAsync(command) { session ->
            val success = ReturnCode.isSuccess(session.returnCode)
            if (success && outFile.exists() && outFile.length() > 0) {
                try {
                    val mime = mimeFor(ext)
                    val existing = outputDir.findFile(uniqueName)
                    if (existing != null) existing.delete()
                    val target = outputDir.createFile(mime, uniqueName) ?: throw IllegalStateException("Output document gagal dibuat")
                    contentResolver.openOutputStream(target.uri)?.use { output -> outFile.inputStream().use { it.copyTo(output) } }
                        ?: throw IllegalStateException("Output stream tidak tersedia")
                    updateProgress(index + 1, files.size, "Berhasil: $originalName")
                } catch (e: Exception) {
                    updateProgress(index + 1, files.size, "Gagal menyimpan $originalName: ${e.message}")
                }
            } else {
                val log = session.allLogsAsString.takeLast(700)
                updateProgress(index + 1, files.size, "Gagal convert $originalName. ${log}")
            }
            inFile.delete(); outFile.delete()
            processAt(files, index + 1, outputDir)
        }
    }

    private fun buildCommand(input: String, output: String, choice: String): String {
        val qIn = quote(input); val qOut = quote(output)
        val crf = crfSpinner.selectedItem.toString().removePrefix("CRF ")
        val bitrate = bitrateSpinner.selectedItem.toString()
        val resolution = resolutionSpinner.selectedItem.toString()
        val scale = when (resolution) {
            "1080p" -> "-vf scale=-2:1080"
            "720p" -> "-vf scale=-2:720"
            "480p" -> "-vf scale=-2:480"
            "360p" -> "-vf scale=-2:360"
            else -> ""
        }
        return when {
            choice.contains("stream copy") -> "-y -i $qIn -c copy $qOut"
            choice.startsWith("MP3") -> "-y -i $qIn -vn -b:a $bitrate $qOut"
            choice.startsWith("WAV") -> "-y -i $qIn -vn -c:a pcm_s16le $qOut"
            choice.startsWith("AAC") -> "-y -i $qIn -vn -c:a aac -b:a $bitrate $qOut"
            choice.startsWith("GIF") -> "-y -i $qIn -vf fps=10,scale=320:-1 $qOut"
            choice.startsWith("MKV") -> "-y -i $qIn $scale -c:v libx264 -crf $crf -preset fast -c:a aac -b:a $bitrate $qOut"
            else -> "-y -i $qIn $scale -c:v libx264 -crf $crf -preset fast -c:a aac -b:a $bitrate $qOut"
        }
    }

    private fun updateProgress(done: Int, total: Int, message: String) {
        runOnUiThread { progress.progress = done; status.text = "$done/$total • $message" }
    }

    private fun mimeFor(ext: String) = when(ext) {
        "mp3" -> "audio/mpeg"; "wav" -> "audio/wav"; "aac" -> "audio/aac"; "gif" -> "image/gif"; "mkv" -> "video/x-matroska"; else -> "video/mp4"
    }
    private fun quote(path: String) = "'" + path.replace("'", "'\\''") + "'"
    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()
    private fun section(text: String) = TextView(this).apply {
        this.text = text; textSize = 14f; setTextColor(Color.BLACK); gravity = Gravity.CENTER
        setPadding(0, dp(18), 0, dp(10))
    }
    private fun label(text: String) = TextView(this).apply {
        this.text = text; textSize = 13f; setTextColor(Color.DKGRAY); setPadding(dp(4), dp(8), dp(4), dp(8))
    }
    private fun button(text: String) = Button(this).apply {
        this.text = text; isAllCaps = false; textSize = 14f
    }
    private fun spinner(items: List<String>) = Spinner(this).apply {
        adapter = ArrayAdapter(this@MainActivity, android.R.layout.simple_spinner_dropdown_item, items)
    }
    private fun simpleListener(onSelect: (String) -> Unit) = object : AdapterView.OnItemSelectedListener {
        override fun onNothingSelected(parent: AdapterView<*>?) {}
        override fun onItemSelected(parent: AdapterView<*>?, view: View?, position: Int, id: Long) {
            onSelect(parent?.getItemAtPosition(position)?.toString() ?: "")
        }
    }
}
