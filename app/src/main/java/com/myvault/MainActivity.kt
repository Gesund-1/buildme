package com.myvault

import android.app.Activity
import android.app.AlertDialog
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

    private fun c(light: String, night: String) = android.graphics.Color.parseColor(if (dark) night else light)
    private val bgColor get() = c("#F1EBDD", "#10171C")
    private val cardColor get() = c("#FFFAF0", "#1C272F")
    private val accent get() = c("#2F6F6A", "#5FC3B8")
    private val textColor get() = c("#1F2A2A", "#E8EEF0")
    private val Int.dp get() = (this * resources.displayMetrics.density).toInt()

    override fun onCreate(state: Bundle?) {
        dark = prefs.getBoolean("dark", false)
        setTheme(if (dark) android.R.style.Theme_Material_NoActionBar else android.R.style.Theme_Material_Light_NoActionBar)
        super.onCreate(state)
        if (db == null) db = JSONObject(prefs.getString("db", null)
            ?: """{"cats":["To Do","Ide"],"notes":[],"bm":[],"rl":[]}""")
        tab = prefs.getInt("tab", 0)
        window.statusBarColor = c("#2F6F6A", "#0B1013")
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
        val root = box().apply { setBackgroundColor(bgColor) }
        val head = box(false).apply { gravity = Gravity.CENTER_VERTICAL; setPadding(10.dp, 8.dp, 10.dp, 8.dp) }
        head.add(label("☑ MyVault", 20f, accent), -2)
        if (page != null) head.add(chip(if (tab == 1) "Bookmarks" else "Read Later") { page = null; render() }, -2)
        head.add(View(this), 0, 1, 1f)
        head.add(chip(if (dark) "☀ Tema" else "🌙 Tema") {
            prefs.edit().putBoolean("dark", !dark).apply(); recreate()
        }, -2)
        root.add(head)
        if (page != null) preview(root) else {
            val tabs = box(false)
            listOf("Notes", "Bookmarks", "Read Later").forEachIndexed { i, s ->
                tabs.add(chip(s, tab == i) { tab = i; prefs.edit().putInt("tab", i).apply(); render() }, 0, -2, 1f)
            }
            root.add(tabs)
            val body = box().apply { setPadding(10.dp, 4.dp, 10.dp, 24.dp) }
            body.add(label(listOf("Catatan", "Bookmarks", "Read Later")[tab], 24f).apply { gravity = Gravity.CENTER })
            if (tab == 0) notes(body) else links(body, if (tab == 1) "bm" else "rl")
            root.add(ScrollView(this).apply { addView(body) }, -1, 0, 1f)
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
        ids.reversed().chunked(2).forEach { pair ->
            val row = box(false)
            pair.forEach { row.add(make(it), 0, -1, 1f) }
            if (pair.size == 1) row.add(View(this), 0, 1, 1f)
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
        else super.onBackPressed()
    }
}
