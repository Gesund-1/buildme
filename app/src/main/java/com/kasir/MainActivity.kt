package com.kasir

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.bluetooth.BluetoothManager
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Build
import android.os.Bundle
import android.text.Editable
import android.text.InputType
import android.text.TextWatcher
import android.util.AtomicFile
import android.view.Gravity
import android.widget.*
import com.google.mlkit.vision.codescanner.GmsBarcodeScanning
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.text.NumberFormat
import java.text.SimpleDateFormat
import java.util.*
import kotlin.concurrent.thread

class MainActivity : Activity() {
    private lateinit var db: JSONObject
    private val file by lazy { AtomicFile(File(filesDir, "data.json")) }
    private val cart = LinkedHashMap<JSONObject, Int>()
    private var tab = 0
    private var period = 0
    private val green = Color.parseColor("#1F7A55")
    private val cream = Color.parseColor("#F1EEE3")
    private val card = Color.parseColor("#FFFCF4")
    private val ink = Color.parseColor("#1E2B25")
    private val red = Color.parseColor("#C0392B")
    private val Int.dp get() = (this * resources.displayMetrics.density).toInt()

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        db = runCatching { JSONObject(String(file.readFully())) }.getOrNull()
            ?: JSONObject("""{"barang":[],"jual":[],"toko":"Toko Saya","alamat":"","printer":""}""")
        window.statusBarColor = green
        render()
    }

    private fun save() {
        val out = file.startWrite()
        out.write(db.toString().toByteArray())
        file.finishWrite(out)
    }
    private fun JSONArray.list() = List(length()) { getJSONObject(it) }
    private fun items() = db.getJSONArray("barang").list()
    private fun rp(n: Long) = "Rp " + NumberFormat.getIntegerInstance(Locale("in", "ID")).format(n)
    private fun now(pattern: String = "yyyy-MM-dd HH:mm", daysAgo: Int = 0): String =
        SimpleDateFormat(pattern, Locale.US).format(Date(System.currentTimeMillis() - daysAgo * 86_400_000L))
    private fun toast(s: String) = Toast.makeText(this, s, Toast.LENGTH_SHORT).show()
    private fun total() = cart.entries.sumOf { it.key.getLong("jual") * it.value }

    private fun col() = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
    private fun row() = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
    private fun LinearLayout.add(v: android.view.View, w: Int = -1, weight: Float = 0f) =
        addView(v, LinearLayout.LayoutParams(w, -2, weight).apply { setMargins(4.dp, 4.dp, 4.dp, 4.dp) })
    private fun label(s: String, size: Float = 14f, color: Int = ink) = TextView(this).apply {
        text = s; textSize = size; setTextColor(color)
    }
    private fun shape(fill: Int) = GradientDrawable().apply { setColor(fill); cornerRadius = 14.dp.toFloat() }
    private fun button(s: String, filled: Boolean = true, click: () -> Unit) =
        label(s, 14f, if (filled) Color.WHITE else green).apply {
            gravity = Gravity.CENTER; typeface = Typeface.DEFAULT_BOLD
            background = shape(if (filled) green else card); elevation = 2.dp.toFloat()
            setPadding(12.dp, 11.dp, 12.dp, 11.dp)
            setOnClickListener {
                alpha = .5f; animate().alpha(1f)
                click()
            }
        }
    private fun input(h: String, value: String = "", number: Boolean = false) = EditText(this).apply {
        hint = h; setSingleLine(); setText(value)
        if (number) inputType = InputType.TYPE_CLASS_NUMBER
    }
    private fun watch(e: EditText, change: (String) -> Unit) = e.addTextChangedListener(object : TextWatcher {
        override fun beforeTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
        override fun onTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
        override fun afterTextChanged(s: Editable) = change(s.toString())
    })
    private fun entry(title: String, sub: String, color: Int = ink) = row().apply {
        background = shape(card); setPadding(10.dp, 6.dp, 6.dp, 6.dp); elevation = 2.dp.toFloat()
        val info = col()
        info.addView(label(title, 16f))
        info.addView(label(sub, 13f, color))
        add(info, 0, 1f)
    }
    private fun confirm(msg: String, yes: () -> Unit) {
        AlertDialog.Builder(this).setMessage(msg).setNegativeButton("Tidak", null).setPositiveButton("Ya") { _, _ -> yes() }.show()
    }

    private fun render() {
        val root = col().apply { setBackgroundColor(cream) }
        val head = row().apply { setBackgroundColor(green); setPadding(12.dp, 8.dp, 8.dp, 8.dp) }
        head.add(label(db.getString("toko"), 20f, Color.WHITE), 0, 1f)
        head.add(button("Setelan", false) { tab = 4; render() }, -2)
        root.addView(head)
        val body = col().apply { setPadding(8.dp, 6.dp, 8.dp, 16.dp) }
        when (tab) { 0 -> kasir(body); 1 -> barang(body); 2 -> stok(body); 3 -> rekap(body); else -> setelan(body) }
        root.addView(ScrollView(this).apply { addView(body) }, LinearLayout.LayoutParams(-1, 0, 1f))
        if (tab == 0) {
            val bar = row().apply { setPadding(8.dp, 0, 8.dp, 0) }
            bar.add(label("Total ${rp(total())}", 22f, green), 0, 1f)
            bar.add(button("BAYAR") { bayar() }, 120.dp)
            root.addView(bar)
        }
        val nav = row()
        listOf("Kasir", "Barang", "Stok", "Rekap").forEachIndexed { i, s -> nav.add(button(s, tab == i) { tab = i; render() }, 0, 1f) }
        root.addView(nav)
        setContentView(root)
    }

    private fun find(code: String) = items().find { it.getString("kode") == code }
    private fun addCart(p: JSONObject) {
        val n = (cart[p] ?: 0) + 1
        if (n > p.getInt("stok")) toast("Stok ${p.getString("nama")} tidak cukup") else cart[p] = n
        render()
    }
    private fun scan(done: (String) -> Unit) {
        GmsBarcodeScanning.getClient(this).startScan()
            .addOnSuccessListener { code -> code.rawValue?.let(done) }
            .addOnFailureListener { toast("Scanner belum siap. Aktifkan internet lalu coba lagi") }
    }

    private fun kasir(body: LinearLayout) {
        val q = input("Cari nama / kode barang")
        val results = col()
        fun matches() = items().filter { it.getString("nama").contains(q.text, true) || it.getString("kode") == q.text.toString() }
        body.add(q)
        val tools = row()
        tools.add(button("Scan barang") { scan { c -> find(c)?.let { addCart(it) } ?: form(null, c) } }, 0, 1f)
        tools.add(button("Cek harga", false) {
            scan { c ->
                val p = find(c)
                if (p == null) toast("Barang belum terdaftar")
                else AlertDialog.Builder(this).setTitle(p.getString("nama"))
                    .setMessage("${rp(p.getLong("jual"))}\nStok: ${p.getInt("stok")}")
                    .setPositiveButton("Tambah") { _, _ -> addCart(p) }.setNegativeButton("Tutup", null).show()
            }
        }, 0, 1f)
        body.add(tools)
        body.add(results)
        watch(q) { text ->
            results.removeAllViews()
            if (text.isNotBlank()) matches().take(8).forEach { p ->
                results.add(button("${p.getString("nama")}  -  ${rp(p.getLong("jual"))}", false) { addCart(p) })
            }
        }
        // Enter: juga dipakai alat scanner barcode USB/Bluetooth
        q.setOnEditorActionListener { _, _, _ ->
            if (q.text.isNotBlank()) (find(q.text.toString()) ?: matches().singleOrNull())?.let { addCart(it) } ?: toast("Pilih dari daftar")
            true
        }
        if (cart.isEmpty()) body.add(label("Belanjaan masih kosong."))
        cart.forEach { (p, n) ->
            val e = entry(p.getString("nama"), "$n x ${rp(p.getLong("jual"))} = ${rp(n * p.getLong("jual"))}")
            e.add(button("-", false) { if (n == 1) cart.remove(p) else cart[p] = n - 1; render() }, 44.dp)
            e.add(button("+", false) { addCart(p) }, 44.dp)
            body.add(e)
        }
    }

    private fun barang(body: LinearLayout) {
        body.add(button("Tambah barang") { form(null) })
        items().sortedBy { it.getString("nama").lowercase() }.forEach { p ->
            val e = entry(p.getString("nama"), "${rp(p.getLong("jual"))}  |  stok ${p.getInt("stok")}  |  ${p.getString("kode")}")
            e.setOnClickListener { form(p) }
            body.add(e)
        }
    }

    private fun form(p: JSONObject?, code: String = "") {
        fun old(k: String) = p?.getString(k) ?: ""
        val name = input("Nama barang", old("nama"))
        val kode = input("Kode / barcode (boleh kosong)", p?.getString("kode") ?: code)
        val buy = input("Harga beli", old("beli"), true)
        val sell = input("Harga jual", old("jual"), true)
        val stock = input("Stok", old("stok"), true)
        val min = input("Stok minimum", p?.getString("min") ?: "5", true)
        val v = col().apply { setPadding(16.dp, 8.dp, 16.dp, 0) }
        listOf(name, kode).forEach { v.add(it) }
        v.add(button("Scan barcode", false) { scan { kode.setText(it) } })
        listOf(buy, sell, stock, min).forEach { v.add(it) }
        val b = AlertDialog.Builder(this).setTitle(if (p == null) "Tambah barang" else "Edit barang")
            .setView(ScrollView(this).apply { addView(v) }).setNegativeButton("Batal", null).setPositiveButton("Simpan", null)
        if (p != null) b.setNeutralButton("Hapus") { _, _ ->
            confirm("Hapus ${p.getString("nama")}?") {
                val a = db.getJSONArray("barang")
                for (i in a.length() - 1 downTo 0) if (a.getJSONObject(i) === p) a.remove(i)
                cart.remove(p); save(); render()
            }
        }
        val d = b.show()
        d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
            val c = kode.text.toString().trim()
            val price = sell.text.toString().toLongOrNull() ?: 0L
            if (name.text.isBlank() || price <= 0) toast("Isi nama dan harga jual")
            else if (c.isNotEmpty() && find(c).let { it != null && it !== p }) toast("Kode sudah dipakai")
            else {
                val o = p ?: JSONObject().put("id", "${System.currentTimeMillis()}").also { db.getJSONArray("barang").put(it) }
                o.put("nama", name.text.toString().trim()).put("kode", c).put("jual", price)
                    .put("beli", buy.text.toString().toLongOrNull() ?: 0L)
                    .put("stok", stock.text.toString().toIntOrNull() ?: 0)
                    .put("min", min.text.toString().toIntOrNull() ?: 0)
                save(); d.dismiss(); render()
            }
        }
    }

    private fun stok(body: LinearLayout) {
        val all = items().sortedBy { it.getInt("stok") - it.getInt("min") }
        body.add(label("Nilai stok (modal): ${rp(all.sumOf { it.getLong("beli") * it.getInt("stok") })}", 17f, green))
        body.add(label("Perlu restok: ${all.count { it.getInt("stok") <= it.getInt("min") }} barang", 15f, red))
        all.forEach { p ->
            val low = p.getInt("stok") <= p.getInt("min")
            val e = entry(p.getString("nama"), "Stok ${p.getInt("stok")} (min ${p.getInt("min")})", if (low) red else ink)
            e.add(button("Stok masuk", false) {
                val n = input("Jumlah masuk", "", true)
                AlertDialog.Builder(this).setTitle(p.getString("nama")).setView(n).setNegativeButton("Batal", null)
                    .setPositiveButton("Tambah") { _, _ ->
                        p.put("stok", p.getInt("stok") + (n.text.toString().toIntOrNull() ?: 0)); save(); render()
                    }.show()
            }, -2)
            body.add(e)
        }
    }

    private fun bayar() {
        if (cart.isEmpty()) return toast("Belanjaan kosong")
        if (cart.any { it.value > it.key.getInt("stok") }) return toast("Ada barang melebihi stok")
        val total = total()
        val pay = input("Uang dibayar", "", true)
        val change = label("Kembalian: -", 20f, green)
        watch(pay) { val n = (it.toLongOrNull() ?: 0L) - total; change.text = if (n < 0) "Kurang ${rp(-n)}" else "Kembalian: ${rp(n)}" }
        val v = col().apply { setPadding(16.dp, 8.dp, 16.dp, 0) }
        v.add(pay); v.add(button("Uang pas", false) { pay.setText("$total") }); v.add(change)
        val d = AlertDialog.Builder(this).setTitle("Total ${rp(total)}").setView(v)
            .setNegativeButton("Batal", null).setPositiveButton("Selesai", null).show()
        d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
            val paid = pay.text.toString().toLongOrNull() ?: 0L
            if (paid < total) toast("Uang kurang") else {
                val lines = JSONArray()
                cart.forEach { (p, n) ->
                    lines.put(JSONObject().put("id", p.getString("id")).put("nama", p.getString("nama")).put("qty", n)
                        .put("jual", p.getLong("jual")).put("beli", p.getLong("beli")))
                    p.put("stok", p.getInt("stok") - n)
                }
                val sale = JSONObject().put("no", "TRX${System.currentTimeMillis() / 1000}").put("waktu", now())
                    .put("total", total).put("bayar", paid).put("items", lines)
                db.getJSONArray("jual").put(sale)
                cart.clear(); save(); d.dismiss(); render(); struk(sale)
            }
        }
    }

    // lebar 32 karakter = printer thermal 58 mm
    private fun receipt(s: JSONObject): String {
        fun mid(t: String) = " ".repeat(maxOf(0, (32 - t.length) / 2)) + t
        fun sides(l: String, r: String) = l + " ".repeat(maxOf(1, 32 - l.length - r.length)) + r
        val line = "-".repeat(32)
        val out = mutableListOf(mid(db.getString("toko")), mid(db.getString("alamat")), line, s.getString("waktu"), s.getString("no"), line)
        s.getJSONArray("items").list().forEach {
            out.add(it.getString("nama"))
            out.add(sides("  ${it.getInt("qty")} x ${rp(it.getLong("jual"))}", rp(it.getInt("qty") * it.getLong("jual"))))
        }
        val total = s.getLong("total")
        val paid = s.getLong("bayar")
        out.addAll(listOf(line, sides("TOTAL", rp(total)), sides("BAYAR", rp(paid)), sides("KEMBALI", rp(paid - total)), line, mid("Terima kasih")))
        return out.joinToString("\n")
    }

    private fun struk(s: JSONObject, old: Boolean = false) {
        val text = receipt(s)
        val view = label(text, 12f).apply { typeface = Typeface.MONOSPACE; setPadding(16.dp, 16.dp, 16.dp, 0) }
        AlertDialog.Builder(this).setView(ScrollView(this).apply { addView(view) })
            .setPositiveButton("Cetak") { _, _ -> cetak(text) }
            .setNeutralButton("Bagikan") { _, _ ->
                startActivity(Intent.createChooser(Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text), "Bagikan struk"))
            }
            .setNegativeButton(if (old) "Batalkan transaksi" else "Tutup") { _, _ ->
                if (old) confirm("Batalkan transaksi ini? Stok dikembalikan.") {
                    s.getJSONArray("items").list().forEach { line ->
                        items().find { it.getString("id") == line.getString("id") }?.let { it.put("stok", it.getInt("stok") + line.getInt("qty")) }
                    }
                    val a = db.getJSONArray("jual")
                    for (i in a.length() - 1 downTo 0) if (a.getJSONObject(i) === s) a.remove(i)
                    save(); render()
                }
            }.show()
    }

    private fun rekap(body: LinearLayout) {
        val tabs = row()
        listOf("Hari ini", "7 hari", "Bulan ini", "Semua").forEachIndexed { i, s ->
            tabs.add(button(s, period == i) { period = i; render() }, 0, 1f)
        }
        body.add(tabs)
        val from = when (period) { 0 -> now("yyyy-MM-dd"); 1 -> now("yyyy-MM-dd", 6); 2 -> now("yyyy-MM"); else -> "" }
        val sales = db.getJSONArray("jual").list().filter { it.getString("waktu") >= from }
        val lines = sales.flatMap { it.getJSONArray("items").list() }
        val profit = lines.sumOf { (it.getLong("jual") - it.getLong("beli")) * it.getInt("qty") }
        body.add(label("Omzet: ${rp(sales.sumOf { it.getLong("total") })}", 22f, green))
        body.add(label("Laba: ${rp(profit)}   |   Transaksi: ${sales.size}", 16f))
        body.add(label("Terlaris", 17f, green))
        lines.groupBy { it.getString("nama") }.mapValues { g -> g.value.sumOf { it.getInt("qty") } }
            .entries.sortedByDescending { it.value }.take(5).forEach { body.add(label("${it.key}  (${it.value} terjual)")) }
        body.add(label("Riwayat (ketuk untuk struk)", 17f, green))
        sales.asReversed().take(100).forEach { s ->
            val e = entry(rp(s.getLong("total")), "${s.getString("waktu")}  |  ${s.getString("no")}")
            e.setOnClickListener { struk(s, true) }
            body.add(e)
        }
    }

    private fun setelan(body: LinearLayout) {
        val name = input("Nama toko", db.getString("toko"))
        val address = input("Alamat / no. HP", db.getString("alamat"))
        body.add(name); body.add(address)
        body.add(button("Simpan info toko") {
            db.put("toko", name.text.toString()).put("alamat", address.text.toString()); save(); render(); toast("Tersimpan")
        })
        body.add(button("Pilih printer Bluetooth", false) { pickPrinter() })
        body.add(button("Tes cetak", false) { cetak("Tes cetak KasirKu") })
        body.add(button("Backup data", false) {
            startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("application/json").putExtra(Intent.EXTRA_TITLE, "kasirku-${now("yyyyMMdd")}.json"), 2)
        })
        body.add(button("Restore data", false) {
            startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), 3)
        })
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(request: Int, result: Int, data: Intent?) {
        super.onActivityResult(request, result, data)
        val uri = data?.data ?: return
        if (result != RESULT_OK) return
        runCatching {
            if (request == 2) {
                contentResolver.openOutputStream(uri, "wt")!!.use { it.write(db.toString().toByteArray()) }
                toast("Backup tersimpan")
            } else {
                val new = JSONObject(contentResolver.openInputStream(uri)!!.use { String(it.readBytes()) })
                new.getJSONArray("barang"); new.getJSONArray("jual"); new.getString("toko"); new.getString("alamat")
                confirm("Ganti semua data dengan backup ini?") { db = new; cart.clear(); save(); render() }
            }
        }.onFailure { toast("Gagal: file tidak valid") }
    }

    private fun bluetooth() = getSystemService(BluetoothManager::class.java).adapter
    private fun allowed(): Boolean {
        if (Build.VERSION.SDK_INT >= 31 && checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.BLUETOOTH_CONNECT), 1)
            toast("Izinkan, lalu tekan lagi")
            return false
        }
        return true
    }
    private fun pickPrinter() {
        if (!allowed()) return
        val list = bluetooth()?.bondedDevices?.toList().orEmpty()
        if (list.isEmpty()) return toast("Nyalakan Bluetooth dan pasangkan printer di Setelan HP")
        AlertDialog.Builder(this).setTitle("Pilih printer")
            .setItems(list.map { it.name ?: it.address }.toTypedArray()) { _, i -> db.put("printer", list[i].address); save() }.show()
    }
    private fun cetak(text: String) {
        if (!allowed()) return
        val mac = db.optString("printer")
        if (mac.isEmpty()) return pickPrinter()
        thread {
            val ok = runCatching {
                bluetooth()!!.getRemoteDevice(mac)
                    .createRfcommSocketToServiceRecord(UUID.fromString("00001101-0000-1000-8000-00805F9B34FB")).use { s ->
                        s.connect()
                        s.outputStream.write(byteArrayOf(27, 64) + "$text\n\n\n".toByteArray())
                        s.outputStream.flush()
                        Thread.sleep(800)
                    }
            }.isSuccess
            runOnUiThread { toast(if (ok) "Struk dikirim ke printer" else "Gagal cetak, cek printer") }
        }
    }
}
