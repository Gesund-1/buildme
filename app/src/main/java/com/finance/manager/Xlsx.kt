package com.finance.manager

import android.util.Xml
import org.xmlpull.v1.XmlPullParser
import java.io.InputStream
import java.io.OutputStream
import java.math.BigDecimal
import java.time.LocalDateTime
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

object Xlsx {
    private val periods = listOf("daily", "weekly", "monthly")

    private fun esc(s: String) = s.filter { it >= ' ' || it in "\n\t" }
        .replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;")

    private fun sheet(rows: List<List<Any>>) =
        """<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>""" +
        rows.joinToString("") { row ->
            "<row>" + row.joinToString("") {
                if (it is Number) "<c><v>$it</v></c>"
                else """<c t="inlineStr"><is><t xml:space="preserve">${esc(it.toString())}</t></is></c>"""
            } + "</row>"
        } + "</sheetData></worksheet>"

    fun write(book: Book, out: OutputStream) {
        val rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
        val pkg = "http://schemas.openxmlformats.org/package/2006"
        val ml = "application/vnd.openxmlformats-officedocument.spreadsheetml"
        val tx = listOf(listOf<Any>("ID", "Jenis", "Arah", "Tanggal", "Nominal", "Keterangan", "Kategori")) +
            book.tx.map { listOf<Any>(it.id, it.type.account, it.type.sign, it.date, it.amount, it.note, it.category) }
        val budget = listOf(listOf<Any>("Periode", "Anggaran")) +
            periods.mapIndexed { i, p -> listOf<Any>(p, book.budgets[i]) }
        val files = mapOf(
            "[Content_Types].xml" to """<Types xmlns="$pkg/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="$ml.sheet.main+xml"/><Override PartName="/xl/worksheets/sheet1.xml" ContentType="$ml.worksheet+xml"/><Override PartName="/xl/worksheets/sheet2.xml" ContentType="$ml.worksheet+xml"/></Types>""",
            "_rels/.rels" to """<Relationships xmlns="$pkg/relationships"><Relationship Id="rId1" Type="$rel/officeDocument" Target="xl/workbook.xml"/></Relationships>""",
            "xl/workbook.xml" to """<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="$rel"><sheets><sheet name="Transaksi" sheetId="1" r:id="rId1"/><sheet name="Budget" sheetId="2" r:id="rId2"/></sheets></workbook>""",
            "xl/_rels/workbook.xml.rels" to """<Relationships xmlns="$pkg/relationships"><Relationship Id="rId1" Type="$rel/worksheet" Target="worksheets/sheet1.xml"/><Relationship Id="rId2" Type="$rel/worksheet" Target="worksheets/sheet2.xml"/></Relationships>""",
            "xl/worksheets/sheet1.xml" to sheet(tx),
            "xl/worksheets/sheet2.xml" to sheet(budget)
        )
        ZipOutputStream(out).use { z ->
            files.forEach { (name, xml) ->
                z.putNextEntry(ZipEntry(name)); z.write(xml.toByteArray()); z.closeEntry()
            }
        }
    }

    private fun parse(data: ByteArray, on: (XmlPullParser, Int) -> Unit) {
        val p = Xml.newPullParser()
        p.setInput(data.inputStream(), "UTF-8")
        var e = p.next()
        while (e != XmlPullParser.END_DOCUMENT) { on(p, e); e = p.next() }
    }

    fun read(input: InputStream): Book {
        val files = HashMap<String, ByteArray>()
        ZipInputStream(input).use { z ->
            var total = 0
            while (true) {
                val entry = z.nextEntry ?: break
                if (!entry.name.endsWith(".xml") && !entry.name.endsWith(".rels")) continue
                val bytes = z.readBytes()
                total += bytes.size
                require(total < 20_000_000) { "File terlalu besar" }
                files[entry.name] = bytes
            }
        }
        val shared = mutableListOf<String>()
        files["xl/sharedStrings.xml"]?.let { data ->
            val s = StringBuilder(); var inT = false
            parse(data) { p, e ->
                if (e == XmlPullParser.START_TAG && p.name == "si") s.clear()
                if (e == XmlPullParser.START_TAG && p.name == "t") inT = true
                if (e == XmlPullParser.TEXT && inT) s.append(p.text)
                if (e == XmlPullParser.END_TAG && p.name == "t") inT = false
                if (e == XmlPullParser.END_TAG && p.name == "si") shared.add(s.toString())
            }
        }
        val targets = HashMap<String, String>()
        parse(files["xl/_rels/workbook.xml.rels"] ?: error("Bukan file .xlsx")) { p, e ->
            if (e == XmlPullParser.START_TAG && p.name == "Relationship")
                targets[p.getAttributeValue(null, "Id")] = p.getAttributeValue(null, "Target")
        }
        val sheets = HashMap<String, List<Map<Int, String>>>()
        parse(files["xl/workbook.xml"] ?: error("Workbook tidak ditemukan")) { p, e ->
            if (e == XmlPullParser.START_TAG && p.name == "sheet") {
                val target = targets[p.getAttributeValue(null, "r:id")] ?: error("Sheet rusak")
                val path = if (target.startsWith("/")) target.drop(1) else "xl/$target"
                files[path]?.let { sheets[p.getAttributeValue(null, "name")] = rows(it, shared) }
            }
        }
        val txRows = sheets["Transaksi"] ?: error("Sheet Transaksi tidak ditemukan")
        val head = txRows.firstOrNull()?.entries?.associate { it.value.trim() to it.key } ?: error("Sheet kosong")
        val tx = txRows.drop(1).filter { r -> r.values.any { it.isNotBlank() } }.mapIndexed { i, r ->
            fun cell(n: String) = r[head[n] ?: error("Kolom $n tidak ada")].orEmpty().trim()
            val account = cell("Jenis").lowercase().replace("dept", "debt")
            val type = Type.entries.firstOrNull { it.account == account && it.sign == cell("Arah") }
            val amount = number(cell("Nominal"))
            val note = cell("Keterangan")
            require(type != null && amount in 1..1_000_000_000_000L && note.isNotEmpty()) { "Baris ${i + 2} tidak valid" }
            Tx(i + 1L, type, amount, note, date(cell("Tanggal")))
        }
        require(tx.isNotEmpty()) { "Data transaksi kosong" }
        val budgets = sheets["Budget"].orEmpty().associate { it[0].orEmpty() to number(it[1].orEmpty()) }
        return Book(tx.sortedByDescending { it.date }.mapIndexed { i, t -> t.copy(id = i + 1L) },
            periods.map { maxOf(0, budgets[it] ?: 0) })
    }

    private fun number(s: String) = runCatching { BigDecimal(s).longValueExact() }.getOrDefault(0)

    private fun date(s: String): String {
        s.toDoubleOrNull()?.let {
            return LocalDateTime.of(1899, 12, 30, 0, 0).plusSeconds(Math.round(it * 86400)).format(DATE)
        }
        val full = s.replace('T', ' ').let { if (it.length == 10) "$it 00:00:00" else if (it.length == 16) "$it:00" else it.take(19) }
        require(parseDate(full) != LocalDateTime.MIN) { "Tanggal tidak valid: $s" }
        return full
    }

    private fun rows(data: ByteArray, shared: List<String>): List<Map<Int, String>> {
        val out = mutableListOf<Map<Int, String>>()
        var row = mutableMapOf<Int, String>()
        var col = -1; var type: String? = null; var inText = false
        val value = StringBuilder()
        parse(data) { p, e ->
            when (e) {
                XmlPullParser.START_TAG -> when (p.name) {
                    "row" -> { row = mutableMapOf(); col = -1 }
                    "c" -> {
                        val ref = p.getAttributeValue(null, "r")
                        col = ref?.takeWhile { it.isLetter() }?.fold(0) { n, ch -> n * 26 + (ch - 'A' + 1) }?.minus(1) ?: (col + 1)
                        type = p.getAttributeValue(null, "t"); value.clear()
                    }
                    "v", "t" -> inText = true
                }
                XmlPullParser.TEXT -> if (inText) value.append(p.text)
                XmlPullParser.END_TAG -> when (p.name) {
                    "v", "t" -> inText = false
                    "c" -> row[col] = if (type == "s") shared[value.toString().toInt()] else value.toString()
                    "row" -> out.add(row)
                }
            }
        }
        return out
    }
}
