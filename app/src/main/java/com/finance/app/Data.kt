package com.finance.app

import android.content.Context
import android.util.AtomicFile
import androidx.compose.runtime.*
import jxl.DateCell
import jxl.NumberCell
import jxl.Workbook
import jxl.write.Label
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.InputStream
import java.io.OutputStream
import java.text.NumberFormat
import java.text.SimpleDateFormat
import java.util.*
import jxl.write.Number as Num

enum class Pos { CASH, DEBT, VAULT }
enum class Jenis { TAMBAH, KURANG, TRANSFER }

fun dateFmt() = SimpleDateFormat("yyyy-MM-dd", Locale.US).apply { isLenient = false }
fun today(): String = dateFmt().format(Date())
fun daysAgo(n: Int): String = dateFmt().format(Calendar.getInstance().apply { add(Calendar.DAY_OF_YEAR, -n) }.time)
fun validDate(d: String) = d.matches(Regex("\\d{4}-\\d{2}-\\d{2}")) && runCatching { dateFmt().parse(d) }.isSuccess
fun rp(v: Long): String = "Rp " + NumberFormat.getIntegerInstance(Locale("id", "ID")).format(v)

data class Tx(val id: String, val date: String, val pos: Pos, val jenis: Jenis, val to: Pos?, val amount: Long, val cat: String, val note: String) {
    fun info() = "$date $pos $jenis${to?.let { " > $it" }.orEmpty()} ${rp(amount)} $cat"
    fun json(): JSONObject = JSONObject().put("id", id).put("date", date).put("pos", pos.name).put("jenis", jenis.name)
        .put("to", to?.name ?: "").put("amount", amount).put("cat", cat).put("note", note)
}

// Debt: transfer KE debt = bayar utang, transfer DARI debt = utang baru
fun balance(list: List<Tx>, p: Pos): Long = list.sumOf { t ->
    val sign = if (p == Pos.DEBT) -1L else 1L
    when {
        t.jenis == Jenis.TRANSFER -> if (t.pos == p) -t.amount * sign else if (t.to == p) t.amount * sign else 0L
        t.pos != p -> 0L
        t.jenis == Jenis.TAMBAH -> t.amount
        else -> -t.amount
    }
}

class Store(context: Context) {
    private val file = AtomicFile(File(context.filesDir, "data.json"))
    var tx by mutableStateOf(listOf<Tx>()); private set
    var budget by mutableStateOf(mapOf<String, Long>()); private set
    var log by mutableStateOf(listOf<String>()); private set

    init {
        if (file.baseFile.exists()) runCatching { load(JSONObject(String(file.readFully()))) }
            .onFailure { file.baseFile.copyTo(File(context.filesDir, "data.bak"), true) }
    }

    fun load(o: JSONObject) {
            val a = o.getJSONArray("tx")
            tx = (0 until a.length()).map { i ->
                val t = a.getJSONObject(i)
                Tx(t.getString("id"), t.getString("date"), Pos.valueOf(t.getString("pos")), Jenis.valueOf(t.getString("jenis")),
                    t.getString("to").takeIf { it.isNotEmpty() }?.let { Pos.valueOf(it) }, t.getLong("amount"), t.getString("cat"), t.getString("note"))
            }
            val b = o.getJSONObject("budget")
            budget = b.keys().asSequence().associateWith { b.getLong(it) }
            val l = o.getJSONArray("log")
            log = (0 until l.length()).map { l.getString(it) }
        tx = tx.sortedBy { it.date }
    }

    fun snapshot(): JSONObject = JSONObject().put("tx", JSONArray(tx.map { it.json() })).put("budget", JSONObject(budget)).put("log", JSONArray(log))

    fun note(message: String) {
        log = listOf(SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US).format(Date()) + "  " + message) + log.take(499)
        val o = snapshot()
        val out = file.startWrite()
        try { out.write(o.toString().toByteArray()); file.finishWrite(out) } catch (e: Exception) { file.failWrite(out); throw e }
    }

    fun put(t: Tx) {
        val old = tx.find { it.id == t.id }
        tx = (tx.filter { it.id != t.id } + t).sortedBy { it.date }
        note(if (old == null) "Tambah: ${t.info()}" else "Ubah: ${old.info()} menjadi ${t.info()}")
    }
    fun delete(t: Tx) { tx = tx.filter { it.id != t.id }; note("Hapus: ${t.info()}") }
    fun add(list: List<Tx>) {
        val ids = tx.map { it.id }.toSet()
        val fresh = list.distinctBy { it.id }.filter { it.id !in ids }
        tx = (tx + fresh).sortedBy { it.date }
        note("Impor ${fresh.size} transaksi")
    }
    fun setBudget(cat: String, limit: Long) {
        val old = budget[cat] ?: 0L
        budget = if (limit <= 0) budget - cat else budget + (cat to limit)
        note("Budget ${cat.removePrefix("@")}: ${rp(old)} menjadi ${rp(limit)}")
    }
    // Kunci "@Harian", "@Mingguan", "@Bulanan" = semua pengeluaran; lainnya = per jenis per bulan
    fun spent(key: String): Long {
        val now = today()
        val from = when (key) {
            "@Harian" -> now
            "@Mingguan" -> daysAgo((Calendar.getInstance().get(Calendar.DAY_OF_WEEK) + 5) % 7)
            else -> now.take(7) + "-01"
        }
        return tx.filter {
            it.pos == Pos.CASH && it.jenis == Jenis.KURANG && it.date >= from && it.date <= now && (key.startsWith("@") || it.cat.equals(key, true))
        }.sumOf { it.amount }
    }
}

object Xls {
    fun write(out: OutputStream, tx: List<Tx>, budget: Map<String, Long>) {
        val book = Workbook.createWorkbook(out)
        val s = book.createSheet("Transaksi", 0)
        listOf("No", "Tanggal", "Pos", "Jenis", "Tujuan", "Nominal", "Kategori", "Catatan", "ID").forEachIndexed { c, v -> s.addCell(Label(c, 0, v)) }
        tx.forEachIndexed { i, t ->
            listOf(t.date, t.pos.name, t.jenis.name, t.to?.name.orEmpty()).forEachIndexed { c, v -> s.addCell(Label(c + 1, i + 1, v)) }
            s.addCell(Num(0, i + 1, i + 1.0))
            s.addCell(Label(8, i + 1, t.id))
            s.addCell(Num(5, i + 1, t.amount.toDouble()))
            s.addCell(Label(6, i + 1, t.cat))
            s.addCell(Label(7, i + 1, t.note))
        }
        val b = book.createSheet("Budget", 1)
        budget.entries.forEachIndexed { i, e -> b.addCell(Label(0, i, e.key.removePrefix("@"))); b.addCell(Num(1, i, e.value.toDouble())) }
        val r = book.createSheet("Ringkasan", 2)
        Pos.entries.forEachIndexed { i, p -> r.addCell(Label(0, i, p.name)); r.addCell(Num(1, i, balance(tx, p).toDouble())) }
        book.write()
        book.close()
    }

    /** Mengembalikan baris valid dan jumlah baris yang ditolak. */
    fun read(input: InputStream): Pair<List<Tx>, Int> {
        val book = Workbook.getWorkbook(input)
        try {
            val s = book.getSheet("Transaksi") ?: error("Sheet Transaksi tidak ada")
            var bad = 0
            val list = (1 until s.rows).mapNotNull { r ->
                runCatching {
                    fun v(c: Int) = s.getCell(c, r).contents.trim()
                    val date = (s.getCell(1, r) as? DateCell)?.let { dateFmt().apply { timeZone = TimeZone.getTimeZone("UTC") }.format(it.date) } ?: v(1)
                    val amount = (s.getCell(5, r) as? NumberCell)?.value?.toLong() ?: v(5).toLong()
                    val pos = Pos.valueOf(v(2).uppercase(Locale.US))
                    val jenis = Jenis.valueOf(v(3).uppercase(Locale.US))
                    val to = if (jenis == Jenis.TRANSFER) Pos.valueOf(v(4).uppercase(Locale.US)) else null
                    require(amount > 0 && validDate(date) && to != pos)
                    Tx((if (s.getCell(0, 0).contents == "No") v(8) else v(0)).ifEmpty { UUID.randomUUID().toString() }, date, pos, jenis, to, amount, v(6), v(7))
                }.getOrElse { bad++; null }
            }
            return list to bad
        } finally { book.close() }
    }
}
