package com.myvault

import android.app.Activity
import android.app.AlertDialog
import android.content.ContentValues
import android.content.Context
import android.content.res.Configuration
import android.content.Intent
import android.database.sqlite.SQLiteDatabase
import android.graphics.Paint
import android.view.inputmethod.EditorInfo
import java.io.File
import android.graphics.drawable.GradientDrawable
import android.os.*
import android.view.*
import android.webkit.*
import android.widget.*
import org.json.*

class MainActivity : Activity() {
    companion object { var db: JSONObject? = null }
    private val prefs by lazy { getSharedPreferences("vault", MODE_PRIVATE) }
    private val handler = Handler(Looper.getMainLooper())
    private var dark = false
    private var tab = 0
    private var filter = ""
    private var page: JSONObject? = null   // item yang sedang di-preview
    private var web: WebView? = null
    private var editing: JSONObject? = null
    private var scroll: ScrollView? = null
    private var shownTab = -1
    private var inSettings = false

    override fun attachBaseContext(base: Context) {
        val cfg = Configuration(base.resources.configuration)
        cfg.fontScale *= base.getSharedPreferences("vault", MODE_PRIVATE).getInt("font", 100) / 100f
        super.attachBaseContext(base.createConfigurationContext(cfg))
    }

    override fun onSaveInstanceState(out: Bundle) {
        out.putBoolean("settings", inSettings)
        super.onSaveInstanceState(out)
    }

    private fun c(light: String, night: String) = android.graphics.Color.parseColor(if (dark) night else light)
    private val bgColor get() = c("#F1EBDD", "#10171C")
    private val cardColor get() = c("#FFFAF0", "#1C272F")
    private val accent get() = when (prefs.getInt("accent", 0)) {
        1 -> c("#2459A8", "#7FB2FF")
        2 -> c("#6A3FA0", "#C3A1F0")
        else -> c("#2F6F6A", "#5FC3B8")
    }
    private val textColor get() = c("#1F2A2A", "#E8EEF0")
    private val Int.dp get() = (this * resources.displayMetrics.density).toInt()

    override fun onCreate(state: Bundle?) {
        dark = prefs.getBoolean("dark", false)
        setTheme(if (dark) android.R.style.Theme_Material_NoActionBar else android.R.style.Theme_Material_Light_NoActionBar)
        super.onCreate(state)
        if (db == null) db = JSONObject(prefs.getString("db", null)
            ?: """{"cats":["To Do","Ide"],"notes":[],"bm":[],"rl":[]}""")
        if (!db!!.has("ck")) db!!.put("ck", JSONArray())
        tab = prefs.getInt("tab", 0)
        inSettings = state?.getBoolean("settings") ?: false
        window.statusBarColor = if (dark) bgColor else accent
        window.navigationBarColor = bgColor
        render()
    }

    private fun arr(k: String) = db!!.getJSONArray(k)
    private fun cats() = List(arr("cats").length()) { arr("cats").getString(it) }
    private fun save() = prefs.edit().putString("db", db.toString()).apply()
    private fun toast(s: String) = Toast.makeText(this, s, Toast.LENGTH_SHORT).show()

    private fun shape(fill: Int, radius: Int) = GradientDrawable().apply {
        setColor(fill); cornerRadius = radius.dp.toFloat(); setStroke(1.dp, accent)
    }
    private fun box(vertical: Boolean = true) = LinearLayout(this).apply {
        orientation = if (vertical) LinearLayout.VERTICAL else LinearLayout.HORIZONTAL
    }
    private fun LinearLayout.add(v: View, w: Int = -1, h: Int = -2, weight: Float = 0f) =
        addView(v, LinearLayout.LayoutParams(w, h, weight).apply { setMargins(4.dp, 4.dp, 4.dp, 4.dp) })
    private fun label(s: String, size: Float = 14f, color: Int = textColor) = TextView(this).apply {
        text = s; textSize = size; setTextColor(color)
    }
    private fun chip(s: String, on: Boolean = false, click: () -> Unit) =
        label(s, 14f, if (on) bgColor else accent).apply {
            gravity = Gravity.CENTER
            background = shape(if (on) accent else cardColor, 22)
            setPadding(14.dp, 9.dp, 14.dp, 9.dp)
            setOnClickListener { click() }
        }
    private fun input(h: String, lines: Int = 1) = EditText(this).apply {
        hint = h; textSize = 15f
        if (lines == 1) setSingleLine() else { minLines = lines; gravity = Gravity.TOP }
        background = shape(cardColor, 10)
        setPadding(12.dp, 10.dp, 12.dp, 10.dp)
    }
    private fun spinner(items: List<String>) = Spinner(this).apply {
        adapter = ArrayAdapter(context, android.R.layout.simple_spinner_dropdown_item, items)
        background = shape(cardColor, 10)
    }
    private fun confirm(msg: String, yes: () -> Unit) {
        AlertDialog.Builder(this).setMessage(msg).setNegativeButton("Batal", null)
            .setPositiveButton("Hapus") { _, _ -> yes() }.show()
    }

    private fun render() {
        web?.destroy(); web = null
        val lastY = if (shownTab == tab) scroll?.scrollY ?: 0 else 0
        scroll = null
        val root = box().apply { setBackgroundColor(bgColor) }
        val head = box(false).apply { gravity = Gravity.CENTER_VERTICAL; setPadding(10.dp, 8.dp, 10.dp, 8.dp) }
        head.add(label("☑ MyVault", 20f, accent), -2)
        if (page != null) head.add(chip(if (tab == 1) "Bookmarks" else "Read Later") { page = null; render() }, -2)
        else if (inSettings) head.add(chip("Kembali") { inSettings = false; render() }, -2)
        head.add(View(this), 0, 1, 1f)
        head.add(chip(if (dark) "☀ Tema" else "🌙 Tema") {
            prefs.edit().putBoolean("dark", !dark).apply(); recreate()
        }, -2)
        if (page == null) head.add(chip("⚙", inSettings) { inSettings = true; render() }, -2)
        root.add(head)
        if (page != null) preview(root) else if (inSettings) settings(root) else {
            val tabs = box(false)
            listOf("Notes", "Bookmarks", "Read Later", "Checklist").forEachIndexed { i, s ->
                tabs.add(chip(s, tab == i) { tab = i; editing = null; prefs.edit().putInt("tab", i).apply(); render() }
                    .apply { textSize = 12f; maxLines = 1; setPadding(2.dp, 10.dp, 2.dp, 10.dp) }, 0, -2, 1f)
            }
            root.add(tabs)
            val body = box().apply { setPadding(10.dp, 4.dp, 10.dp, 24.dp) }
            body.add(label(listOf("Catatan", "Bookmarks", "Read Later", "Workspace Checklist")[tab], 24f).apply { gravity = Gravity.CENTER })
            when (tab) { 0 -> notes(body); 3 -> checklist(body); else -> links(body, if (tab == 1) "bm" else "rl") }
            val sv = ScrollView(this).apply { addView(body) }
            scroll = sv; shownTab = tab
            root.add(sv, -1, 0, 1f)
            sv.post { sv.scrollTo(0, lastY) }
        }
        setContentView(root)
    }

    private fun formCard() = box().apply { background = shape(cardColor, 14); setPadding(10.dp, 10.dp, 10.dp, 10.dp) }

    private fun notes(body: LinearLayout) {
        val form = formCard()
        val title = input("Judul Catatan ...")
        val content = input("Isi Catatan ...", 4)
        val pick = spinner(cats())
        val row = box(false)
        row.add(pick, 0, 44.dp, 1f)
        row.add(chip("Tambah") {
            if (title.text.isBlank() && content.text.isBlank()) toast("Catatan masih kosong") else {
                arr("notes").put(JSONObject().put("t", title.text.toString()).put("b", content.text.toString())
                    .put("c", pick.selectedItem?.toString() ?: ""))
                save(); render()
            }
        }, -2)
        form.add(title); form.add(content); form.add(row)
        body.add(form)
        val bar = box(false)
        bar.add(chip("Edit Kategori") { categoryDialog() }, -2)
        (listOf("") + cats()).forEach { k -> bar.add(chip(k.ifEmpty { "Semua" }, filter == k) { filter = k; render() }, -2) }
        body.add(HorizontalScrollView(this).apply { addView(bar) })
        val all = arr("notes")
        grid(body, (0 until all.length()).filter { filter == "" || all.getJSONObject(it).getString("c") == filter }) { i ->
            val n = all.getJSONObject(i)
            card("notes", i, n.getString("t"), n.getString("b"), n.getString("c"), null)
        }
    }

    private fun links(body: LinearLayout, key: String) {
        val name = if (key == "bm") "Bookmarks" else "Read Later"
        val form = formCard()
        val title = input("Judul $name ...")
        val url = input("https://example.com")
        form.add(title); form.add(url)
        form.add(chip("Tambah") {
            var u = url.text.toString().trim()
            if (u.isEmpty()) toast("Isi link dulu") else {
                if (!u.startsWith("http://") && !u.startsWith("https://")) u = "https://$u"
                val item = JSONObject().put("t", title.text.toString().ifBlank { u }).put("u", u)
                arr(key).put(item); save()
                if (key == "rl") scrape(item)
                render()
            }
        })
        body.add(form)
        val all = arr(key)
        grid(body, (0 until all.length()).toList()) { i ->
            val item = all.getJSONObject(i)
            card(key, i, item.getString("t"), item.getString("u"), "") {
                if (key == "rl" && !item.has("x")) { toast("Teks belum ada, mencoba mengambil lagi..."); scrape(item) }
                else { page = item; render() }
            }
        }
    }

    private fun grid(body: LinearLayout, ids: List<Int>, make: (Int) -> View) {
        val cols = prefs.getInt("cols", 2)
        ids.reversed().chunked(cols).forEach { pair ->
            val row = box(false)
            pair.forEach { row.add(make(it), 0, -1, 1f) }
            if (pair.size < cols) row.add(View(this), 0, 1, 1f)
            body.add(row)
        }
    }

    private fun card(key: String, i: Int, title: String, sub: String, cat: String, open: (() -> Unit)?) = formCard().apply {
        add(label(title, 16f).apply { maxLines = 2 })
        add(label(sub).apply { maxLines = 4; ellipsize = android.text.TextUtils.TruncateAt.END })
        add(View(context), -1, 0, 1f)
        val row = box(false).apply { gravity = Gravity.CENTER_VERTICAL }
        if (open != null) row.add(chip("open", false, open), -2)
        else if (cat.isNotEmpty()) row.add(chip(cat) {}, -2)
        row.add(View(context), 0, 1, 1f)
        row.add(label("🗑", 20f).apply {
            setPadding(8.dp, 4.dp, 4.dp, 4.dp)
            setOnClickListener { confirm("Hapus \"$title\"?") { arr(key).remove(i); save(); render() } }
        }, -2)
        add(row)
    }

    private fun categoryDialog() {
        val v = box().apply { setPadding(20.dp, 8.dp, 20.dp, 16.dp) }
        val dialog = AlertDialog.Builder(this).setTitle("Kategori").setView(v).create()
        fun done() { save(); filter = ""; dialog.dismiss(); render() }
        fun form(mode: Int) {   // 0 edit, 1 hapus, 2 tambah
            v.removeAllViews()
            dialog.setTitle(listOf("Edit Kategori", "Hapus Kategori", "Tambah Kategori")[mode])
            val pick = spinner(cats())
            val name = input(if (mode == 0) "Ubah menjadi ..." else "Nama kategori")
            if (mode != 2) v.add(pick, -1, 48.dp)
            if (mode != 1) v.add(name)
            v.add(chip("Submit", true) {
                val old = pick.selectedItem?.toString()
                val new = name.text.toString().trim()
                fun move(to: String) {
                    for (i in 0 until arr("notes").length()) arr("notes").getJSONObject(i).let { if (it.getString("c") == old) it.put("c", to) }
                }
                if (mode != 2 && old == null) toast("Belum ada kategori")
                else if (mode != 1 && (new.isEmpty() || new in cats())) toast("Nama kosong atau sudah ada")
                else when (mode) {
                    0 -> { arr("cats").put(cats().indexOf(old), new); move(new); done() }
                    1 -> confirm("Hapus kategori \"$old\"? Catatannya tetap ada di Semua.") {
                        arr("cats").remove(cats().indexOf(old)); move(""); done()
                    }
                    else -> { arr("cats").put(new); done() }
                }
            })
        }
        listOf("Edit Kategori", "Hapus Kategori", "Tambah Kategori").forEachIndexed { i, s -> v.add(chip(s) { form(i) }) }
        dialog.show()
        // supaya keyboard bisa muncul di form yang ditambahkan belakangan
        dialog.window?.clearFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM)
    }

    private fun checklist(body: LinearLayout) {
        val line = c("#D1D5DB", "#34424D")
        val blue = c("#2563EB", "#3B82F6")
        val muted = c("#6B7280", "#9AA5B1")
        val surface = c("#FFFFFF", "#1C272F")
        val head = c("#F1F5F9", "#24313A")
        fun fill(color: Int, stroke: Int = line) = GradientDrawable().apply { setColor(color); setStroke(1.dp, stroke); cornerRadius = 4.dp.toFloat() }
        fun button(s: String, click: () -> Unit) = chip(s, false, click).apply {
            background = fill(blue, blue); setTextColor(android.graphics.Color.WHITE)
        }
        fun icon(s: String, color: Int, click: () -> Unit) = label(s, 18f, color).apply {
            gravity = Gravity.CENTER; setPadding(6.dp, 6.dp, 6.dp, 6.dp); setOnClickListener { click() }
        }
        fun cell(row: LinearLayout, v: View, w: Int, color: Int, weight: Float = 0f, vw: Int = -1) {
            val f = FrameLayout(this).apply { background = fill(color); minimumHeight = 46.dp }
            f.addView(v, FrameLayout.LayoutParams(vw, -2, Gravity.CENTER))
            row.addView(f, LinearLayout.LayoutParams(w.dp, -1, weight))
        }
        fun text(s: String, color: Int = textColor) = label(s, 14f, color).apply { setPadding(8.dp, 8.dp, 8.dp, 8.dp) }
        fun changed() { editing = null; save(); render() }

        val top = box(false)
        val catName = input("Buat kategori baru...")
        top.add(catName, 0, -2, 1f)
        top.add(button("+ Kategori") {
            val n = catName.text.toString().trim()
            if (n.isNotEmpty()) { arr("ck").put(JSONObject().put("n", n).put("items", JSONArray())); changed() }
        }, -2)
        body.add(top)
        val all = arr("ck")
        if (all.length() == 0) body.add(text("Belum ada kategori. Silakan tambah di atas.", muted).apply { gravity = Gravity.CENTER })
        for (k in 0 until all.length()) {
            val cat = all.getJSONObject(k)
            val items = cat.getJSONArray("items")
            val table = box().apply { background = fill(surface) }
            val bar = box(false).apply { gravity = Gravity.CENTER_VERTICAL }
            bar.add(label("📁 " + cat.getString("n"), 16f), 0, -2, 1f)
            bar.add(icon("🗑", muted) { confirm("Hapus kategori ini beserta semua tugasnya?") { all.remove(k); changed() } }, -2)
            table.addView(bar)
            val header = box(false)
            listOf("NO" to 34, "STATUS" to 56, "TUGAS" to 0, "AKSI" to 74).forEach { (s, w) ->
                cell(header, label(s, 11f, muted).apply { gravity = Gravity.CENTER }, w, head, if (w == 0) 1f else 0f)
            }
            table.addView(header)
            if (items.length() == 0) table.add(text("Belum ada tugas.", muted))
            for (i in 0 until items.length()) {
                val item = items.getJSONObject(i)
                val done = item.getBoolean("d")
                val bg = if (done) head else surface
                val row = box(false)
                if (editing === item) {
                    val edit = input("Tugas").apply { setText(item.getString("t")) }
                    row.add(edit, 0, -2, 1f)
                    row.add(button("Simpan") {
                        val t = edit.text.toString().trim()
                        if (t.isEmpty()) toast("Tugas tidak boleh kosong") else { item.put("t", t); changed() }
                    }, -2)
                    row.add(chip("Batal") { editing = null; render() }, -2)
                } else {
                    cell(row, text("${i + 1}", muted).apply { gravity = Gravity.CENTER }, 34, head)
                    val check = label(if (done) "✓" else "", 13f, android.graphics.Color.WHITE).apply {
                        gravity = Gravity.CENTER; minHeight = 24.dp
                        background = fill(if (done) blue else surface, if (done) blue else muted)
                        setOnClickListener { item.put("d", !done); changed() }
                    }
                    cell(row, check, 56, bg, 0f, 24.dp)
                    val t = text(item.getString("t"), if (done) muted else textColor)
                    if (done) t.paintFlags = t.paintFlags or Paint.STRIKE_THRU_TEXT_FLAG
                    cell(row, t, 0, bg, 1f)
                    val actions = box(false).apply { gravity = Gravity.CENTER }
                    actions.addView(icon("✎", muted) { editing = item; render() })
                    actions.addView(icon("🗑", muted) { confirm("Hapus tugas ini?") { items.remove(i); changed() } })
                    cell(row, actions, 74, bg)
                }
                table.addView(row)
            }
            val add = box(false).apply { gravity = Gravity.CENTER_VERTICAL }
            val task = input("Ketik tugas baru lalu Enter...").apply { imeOptions = EditorInfo.IME_ACTION_DONE }
            fun addTask() {
                val t = task.text.toString().trim()
                if (t.isNotEmpty()) { items.put(JSONObject().put("t", t).put("d", false)); changed() }
            }
            task.setOnEditorActionListener { _, _, _ -> addTask(); true }
            add.add(task, 0, -2, 1f)
            add.add(button("+") { addTask() }, 44.dp)
            table.addView(add)
            body.add(table)
        }
    }

    private fun settings(root: LinearLayout) {
        val body = box().apply { setPadding(10.dp, 4.dp, 10.dp, 24.dp) }
        body.add(label("Settings", 24f).apply { gravity = Gravity.CENTER })
        fun section(s: String) = formCard().also { body.add(it); it.add(label(s, 17f, accent)) }
        fun options(card: LinearLayout, title: String, key: String, def: Int, choices: List<Pair<String, Int>>) {
            card.add(label(title))
            val row = box(false)
            choices.forEach { (name, value) ->
                row.add(chip(name, prefs.getInt(key, def) == value) { prefs.edit().putInt(key, value).apply(); recreate() }, 0, -2, 1f)
            }
            card.add(row)
        }
        val look = section("Tampilan")
        options(look, "Warna aksen", "accent", 0, listOf("Teal" to 0, "Biru" to 1, "Ungu" to 2))
        options(look, "Ukuran teks", "font", 100, listOf("Kecil" to 85, "Normal" to 100, "Besar" to 115))
        options(look, "Kartu per baris", "cols", 2, listOf("1" to 1, "2" to 2))
        val data = section("Backup & Restore (SQLite)")
        data.add(label("Catatan, kategori, bookmarks, read later, dan checklist."))
        data.add(chip("Backup semua data", true) {
            startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, "myvault-backup.sqlite"), 2)
        })
        data.add(chip("Restore dari file") {
            startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), 1)
        })
        val other = section("Lainnya")
        other.add(chip("Bersihkan cache & cookie preview") {
            CookieManager.getInstance().removeAllCookies(null)
            WebStorage.getInstance().deleteAllData()
            WebView(this).apply { clearCache(true); destroy() }
            toast("Sudah dibersihkan")
        })
        other.add(chip("Hapus semua data") {
            confirm("Hapus semua catatan, bookmarks, read later, dan checklist? Tidak bisa dibatalkan.") {
                listOf("notes", "bm", "rl", "ck").forEach { db!!.put(it, JSONArray()) }
                db!!.put("cats", JSONArray(listOf("To Do", "Ide")))
                filter = ""; save(); toast("Semua data dihapus")
            }
        })
        other.add(label("MyVault versi 1.2", 12f))
        root.add(ScrollView(this).apply { addView(body) }, -1, 0, 1f)
    }

    // nama tabel SQLite, kunci data, kolom
    private val flat = listOf(
        Triple("notes", "notes", listOf("t", "b", "c")),
        Triple("bookmarks", "bm", listOf("t", "u")),
        Triple("read_later", "rl", listOf("t", "u", "x")))

    private fun rows(s: SQLiteDatabase, sql: String, args: Array<String>? = null): List<JSONObject> =
        s.rawQuery(sql, args).use { q ->
            val out = mutableListOf<JSONObject>()
            while (q.moveToNext()) out.add(JSONObject().also { o ->
                for (i in 0 until q.columnCount) if (!q.isNull(i)) o.put(q.getColumnName(i), q.getString(i))
            })
            out
        }

    private fun readSqlite(file: File): JSONObject =
        SQLiteDatabase.openDatabase(file.path, null, SQLiteDatabase.OPEN_READONLY).use { s ->
            val tables = rows(s, "SELECT name FROM sqlite_master WHERE type='table'").map { it.getString("name") }
            val out = JSONObject()
            val ck = JSONArray()
            rows(s, "SELECT id, name FROM categories ORDER BY id").forEach { cat ->
                val items = JSONArray()
                rows(s, "SELECT content, checked FROM items WHERE category_id=? ORDER BY id", arrayOf(cat.getString("id"))).forEach {
                    items.put(JSONObject().put("t", it.getString("content")).put("d", it.optString("checked") == "1"))
                }
                ck.put(JSONObject().put("n", cat.getString("name")).put("items", items))
            }
            out.put("ck", ck)
            // file checklist lama hanya punya categories dan items
            if ("notes" in tables) {
                flat.forEach { (table, key, _) -> out.put(key, JSONArray(rows(s, "SELECT * FROM $table"))) }
                out.put("cats", JSONArray(rows(s, "SELECT name FROM note_categories").map { it.getString("name") }))
            }
            out
        }

    private fun writeSqlite(file: File) {
        file.delete()
        SQLiteDatabase.openOrCreateDatabase(file, null).use { s ->
            fun insert(table: String, vararg values: Pair<String, String?>) {
                s.insertOrThrow(table, null, ContentValues().apply { values.forEach { put(it.first, it.second) } })
            }
            s.execSQL("CREATE TABLE categories (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL)")
            s.execSQL("CREATE TABLE items (id INTEGER PRIMARY KEY AUTOINCREMENT, category_id INTEGER, content TEXT NOT NULL, checked INTEGER DEFAULT 0, FOREIGN KEY(category_id) REFERENCES categories(id))")
            s.execSQL("CREATE TABLE note_categories (name TEXT)")
            cats().forEach { insert("note_categories", "name" to it) }
            flat.forEach { (table, key, cols) ->
                s.execSQL("CREATE TABLE $table (${cols.joinToString { "$it TEXT" }})")
                for (i in 0 until arr(key).length()) {
                    val o = arr(key).getJSONObject(i)
                    insert(table, *cols.map { it to (if (o.has(it)) o.getString(it) else null) }.toTypedArray())
                }
            }
            for (k in 0 until arr("ck").length()) {
                val cat = arr("ck").getJSONObject(k)
                insert("categories", "id" to "${k + 1}", "name" to cat.getString("n"))
                val items = cat.getJSONArray("items")
                for (i in 0 until items.length()) items.getJSONObject(i).let {
                    insert("items", "category_id" to "${k + 1}", "content" to it.getString("t"), "checked" to if (it.getBoolean("d")) "1" else "0")
                }
            }
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(request: Int, result: Int, data: Intent?) {
        super.onActivityResult(request, result, data)
        val uri = data?.data ?: return
        if (result != RESULT_OK) return
        val tmp = File(cacheDir, "backup.sqlite")
        try {
            if (request == 1) {
                contentResolver.openInputStream(uri)!!.use { input -> tmp.outputStream().use { input.copyTo(it) } }
                val imported = readSqlite(tmp)
                AlertDialog.Builder(this).setMessage(if (imported.has("notes")) "Ganti SEMUA data dengan isi backup ini?" else "File ini hanya berisi checklist. Ganti data checklist?")
                    .setNegativeButton("Batal", null)
                    .setPositiveButton("Ganti") { _, _ -> imported.keys().forEach { db!!.put(it, imported.get(it)) }; editing = null; filter = ""; save(); render() }.show()
            } else {
                writeSqlite(tmp)
                contentResolver.openOutputStream(uri, "wt")!!.use { out -> tmp.inputStream().use { it.copyTo(out) } }
                toast("Backup tersimpan")
            }
        } catch (e: Exception) {
            toast("Gagal: file tidak valid atau tidak bisa diakses")
        }
    }

    private fun newWeb() = WebView(this).apply {
        settings.javaScriptEnabled = true
        settings.domStorageEnabled = true
    }

    private fun preview(root: LinearLayout) {
        val item = page!!
        val address = label(item.getString("u"), 13f).apply {
            background = shape(cardColor, 22); setPadding(16.dp, 10.dp, 16.dp, 10.dp)
            isSingleLine = true; ellipsize = android.text.TextUtils.TruncateAt.MIDDLE
        }
        root.add(address)
        if (tab == 2) {
            val text = label(item.optString("x"), 15f).apply { setTextIsSelectable(true); setPadding(16.dp, 8.dp, 16.dp, 24.dp) }
            root.add(ScrollView(this).apply { addView(text) }, -1, 0, 1f)
            return
        }
        web = newWeb().apply {
            webViewClient = object : WebViewClient() {
                override fun doUpdateVisitedHistory(view: WebView, url: String, reload: Boolean) { address.text = url }
                override fun shouldOverrideUrlLoading(view: WebView, r: WebResourceRequest) = r.url.scheme !in listOf("http", "https")
            }
            loadUrl(item.getString("u"))
        }
        root.add(web!!, -1, 0, 1f)
    }

    private fun scrape(item: JSONObject) {
        val w = newWeb().apply { visibility = View.INVISIBLE }
        var done = false
        var failed = false
        fun finish(result: String?) {
            if (done) return
            done = true
            if (!failed && !result.isNullOrBlank()) { item.put("x", result); save(); toast("Teks berhasil diambil") }
            else toast("Gagal mengambil teks")
            (w.parent as? ViewGroup)?.removeView(w); w.destroy()
            if (!isDestroyed && page == null && tab == 2) render()
        }
        fun extract() {
            if (!done) w.evaluateJavascript("document.body.innerText") { r -> finish(JSONTokener(r).nextValue() as? String) }
        }
        w.webViewClient = object : WebViewClient() {
            override fun onPageFinished(view: WebView, url: String) { handler.postDelayed({ extract() }, 2000) }
            override fun onReceivedError(view: WebView, r: WebResourceRequest, e: WebResourceError) { if (r.isForMainFrame) failed = true }
        }
        // ditempel di window (bukan di layout halaman) agar tidak hilang saat render ulang
        (window.decorView as ViewGroup).addView(w, 0, ViewGroup.LayoutParams(-1, -1))
        w.loadUrl(item.getString("u"))
        handler.postDelayed({ extract() }, 30000)
        toast("Mengambil teks...")
    }

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (web?.canGoBack() == true) web?.goBack()
        else if (page != null) { page = null; render() }
        else if (inSettings) { inSettings = false; render() }
        else super.onBackPressed()
    }
}
