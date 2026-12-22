package com.finance.manager

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter

val DATE: DateTimeFormatter = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss")
fun now(): String = LocalDateTime.now().format(DATE)
fun parseDate(s: String): LocalDateTime =
    runCatching { LocalDateTime.parse(s.replace('T', ' '), DATE) }.getOrDefault(LocalDateTime.MIN)

enum class Type(val label: String, val account: String, val sign: String) {
    income("Pemasukan", "cash", "+"), expense("Pengeluaran", "cash", "-"),
    saving_deposit("Nabung", "vault", "+"), saving_withdrawal("Tarik tabungan", "vault", "-"),
    debt("Utang", "debt", "+"), debt_payment("Bayar utang", "debt", "-")
}

data class Tx(val id: Long, val type: Type, val amount: Long, val note: String, val date: String) {
    val category: String get() = categories.entries
        .firstOrNull { e -> e.value.any { note.lowercase().contains(it) } }?.key ?: "Tanpa kategori"
}

private val categories = mapOf(
    "Makanan" to "makan nasi bakso mie ayam soto roti", "Minuman" to "kopi teh jus minum boba",
    "Transportasi" to "bensin parkir ojek bus kereta grab gojek",
    "Pendidikan" to "buku pulpen pensil sekolah kursus", "Hiburan" to "game film bioskop musik",
    "Belanja" to "baju sepatu celana tas", "Kesehatan" to "obat dokter klinik",
    "Tagihan" to "listrik air internet wifi pulsa", "Rumah" to "sewa kos kontrakan"
).mapValues { it.value.split(" ") }

data class Book(val tx: List<Tx> = emptyList(), val budgets: List<Long> = listOf(0, 0, 0), val logs: List<String> = emptyList()) {
    fun log(action: String, detail: String) = copy(logs = (listOf("$action|${now()}|$detail") + logs).take(500))
    fun withTx(rows: List<Tx>) = copy(tx = rows.sortedByDescending { it.date }.mapIndexed { i, t -> t.copy(id = i + 1L) })
    fun sum(t: Type) = tx.filter { it.type == t }.sumOf { it.amount }
    val balance get() = sum(Type.income) - sum(Type.expense) + sum(Type.debt) -
        sum(Type.debt_payment) - sum(Type.saving_deposit) + sum(Type.saving_withdrawal)
    val savings get() = maxOf(0, sum(Type.saving_deposit) - sum(Type.saving_withdrawal))
    val debts get() = maxOf(0, sum(Type.debt) - sum(Type.debt_payment))
}

class Store(context: Context) {
    private val file = File(context.filesDir, "finance.json")

    fun load(): Book {
        if (!file.exists()) return Book()
        val o = JSONObject(file.readText())
        val a = o.getJSONArray("tx")
        val b = o.getJSONArray("budgets")
        return Book(List(a.length()) {
            val r = a.getJSONObject(it)
            Tx(r.getLong("id"), Type.valueOf(r.getString("type")), r.getLong("amount"), r.getString("note"), r.getString("date"))
        }, List(3) { b.getLong(it) },
            o.optJSONArray("logs")?.let { l -> List(l.length()) { l.getString(it) } }.orEmpty())
    }

    fun save(book: Book) {
        val a = JSONArray()
        book.tx.forEach {
            a.put(JSONObject().put("id", it.id).put("type", it.type.name).put("amount", it.amount)
                .put("note", it.note).put("date", it.date))
        }
        val tmp = File(file.path + ".tmp")
        tmp.writeText(JSONObject().put("tx", a).put("budgets", JSONArray(book.budgets)).put("logs", JSONArray(book.logs)).toString())
        check(tmp.renameTo(file)) { "Gagal menyimpan data" }
    }
}
