@file:OptIn(ExperimentalMaterial3Api::class)
package com.finance.app

import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt
import java.util.Calendar

private val Green get() = Ui.green
private val Blue = Color(0xFF38BDF8)
private val Amber = Color(0xFFFBBF24)
private val Red = Color(0xFFFB7185)
private val Surface1 get() = Ui.surface
private val Grid get() = Ui.grid

@Composable
fun Panel(title: String? = null, modifier: Modifier = Modifier.fillMaxWidth(), content: @Composable ColumnScope.() -> Unit) =
    Card(modifier, shape = RoundedCornerShape(16.dp), colors = CardDefaults.cardColors(containerColor = Surface1)) {
        Column(Modifier.padding(16.dp), Arrangement.spacedBy(8.dp)) {
            if (title != null) Tr(title, style = MaterialTheme.typography.titleMedium)
            content()
        }
    }

@Composable
fun Meter(name: String, used: Long, limit: Long) {
    val f = used.toFloat() / limit
    Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Tr(name); Tr("${used * 100 / limit}%") }
    LinearProgressIndicator(progress = { f.coerceAtMost(1f) }, modifier = Modifier.fillMaxWidth().height(8.dp),
        color = if (f >= 1f) Red else if (f >= 0.8f) Amber else Green)
    Tr("${rp(used)} / ${rp(limit)}", fontSize = 12.sp)
}

@Composable
fun Dashboard(s: Store) = Column(Modifier.verticalScroll(rememberScrollState()).padding(bottom = 88.dp), Arrangement.spacedBy(12.dp)) {
    val cash = balance(s.tx, Pos.CASH)
    val vault = balance(s.tx, Pos.VAULT)
    val debt = balance(s.tx, Pos.DEBT)
    Panel {
        Tr("Kekayaan bersih")
        Tr(rp(cash + vault - debt), style = MaterialTheme.typography.headlineLarge, fontWeight = FontWeight.Bold, color = Green)
    }
    listOf(Triple("Cash", cash, Green), Triple("Vault", vault, Blue), Triple("Debt", debt, Red)).forEach { (name, value, color) ->
        Panel {
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(12.dp).background(color, CircleShape))
                Tr(name, Modifier.padding(start = 10.dp).weight(1f))
                Tr(rp(value), fontWeight = FontWeight.Bold)
            }
        }
    }
    val month = s.tx.filter { it.pos == Pos.CASH && it.date.startsWith(today().take(7)) }
    Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        listOf(Triple("Masuk bulan ini", Jenis.TAMBAH, Green), Triple("Keluar bulan ini", Jenis.KURANG, Red)).forEach { (name, type, color) ->
            Panel(modifier = Modifier.weight(1f)) {
                Tr(name, fontSize = 12.sp)
                Tr(rp(month.filter { it.jenis == type }.sumOf { it.amount }), color = color, fontWeight = FontWeight.Bold)
            }
        }
    }
    if (s.budget.isNotEmpty()) Panel("Budget") { s.budget.forEach { (key, limit) -> Meter(key.removePrefix("@"), s.spent(key), limit) } }
    Panel("Transaksi terakhir") {
        if (s.tx.isEmpty()) Tr("Belum ada transaksi. Tekan tombol tambah.")
        s.tx.takeLast(5).reversed().forEach { t ->
            Row(Modifier.fillMaxWidth()) {
                Column(Modifier.weight(1f)) {
                    Tr(t.cat.ifBlank { t.jenis.name })
                    Tr("${t.date}, ${t.pos}", fontSize = 12.sp)
                }
                Tr(rp(t.amount), color = if (t.jenis == Jenis.TAMBAH) Green else if (t.jenis == Jenis.KURANG) Red else Blue)
            }
            HorizontalDivider(color = Grid)
        }
    }
}

private val widths = listOf(40, 96, 100, 84, 120, 100, 150)

@Composable
private fun SheetRow(cells: List<String>, bg: Color, header: Boolean = false, modifier: Modifier = Modifier) = Row(modifier.background(bg)) {
    cells.forEachIndexed { i, text ->
        Tr(text, Modifier.width(widths[i].dp).border(0.5.dp, Grid).padding(horizontal = 6.dp, vertical = 9.dp),
            maxLines = 1, overflow = TextOverflow.Ellipsis, fontSize = 12.sp,
            fontWeight = if (header) FontWeight.Bold else FontWeight.Normal,
            textAlign = if (header || i == 0) TextAlign.Center else if (i == 4) TextAlign.End else TextAlign.Start)
    }
}

@Composable
fun Table(s: Store, onEdit: (Tx) -> Unit) {
    val context = LocalContext.current
    var query by rememberSaveable { mutableStateOf("") }
    var byAmount by rememberSaveable { mutableStateOf(false) }
    var pending by remember { mutableStateOf<Pair<List<Tx>, Int>?>(null) }
    fun toast(m: String) = Toast.makeText(context, tr(m), Toast.LENGTH_LONG).show()
    val exporter = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/vnd.ms-excel")) { uri ->
        if (uri != null) runCatching {
            context.contentResolver.openOutputStream(uri)!!.use { Xls.write(it, s.tx, s.budget) }
            s.note("Ekspor ${s.tx.size} transaksi")
        }.onSuccess { toast("Tersimpan") }.onFailure { toast("Gagal: ${it.message}") }
    }
    val importer = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) runCatching { context.contentResolver.openInputStream(uri)!!.use { Xls.read(it) } }
            .onSuccess { pending = it }.onFailure { toast("Gagal: ${it.message}") }
    }
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(onClick = { importer.launch(arrayOf("*/*")) }) { Tr("Import XLS") }
        Button(onClick = { exporter.launch("finance-${today()}.xls") }) { Tr("Export XLS") }
    }
    Field(query, "Cari") { query = it }
    Chips(listOf(false, true), byAmount, { if (it) "Urut nominal" else "Urut tanggal" }) { byAmount = it }
    val found = s.tx.filter { it.info().contains(query, true) || it.note.contains(query, true) }
    val rows = if (byAmount) found.sortedByDescending { it.amount } else found
    val numbers = s.tx.withIndex().associate { it.value.id to it.index + 1 }
    Column(Modifier.horizontalScroll(rememberScrollState()).padding(bottom = 88.dp)) {
        SheetRow(listOf("", "A", "B", "C", "D", "E", "F"), Grid, true)
        SheetRow(listOf("No", "Tanggal", "Pos", "Jenis", "Nominal", "Kategori", "Catatan"), Ui.head, true)
        LazyColumn(Modifier.weight(1f, fill = false)) {
            itemsIndexed(rows) { i, t ->
                SheetRow(listOf("${numbers[t.id]}", t.date, t.pos.name + (t.to?.let { " > $it" } ?: ""), t.jenis.name, rp(t.amount), t.cat, t.note),
                    if (i % 2 == 0) Color.Transparent else Surface1, modifier = Modifier.clickable { onEdit(t) })
            }
        }
        Tr("${rows.size} ${tr("baris")}", Modifier.padding(8.dp), fontSize = 12.sp)
    }
    pending?.let { (list, bad) ->
        AlertDialog(onDismissRequest = { pending = null }, title = { Tr("Impor XLS") },
            text = { Tr("${tr("Valid")}: ${list.size}, ${tr("Ditolak")}: $bad") },
            confirmButton = { TextButton({ s.add(list); pending = null }) { Tr("Impor") } },
            dismissButton = { TextButton({ pending = null }) { Tr("Batal") } })
    }
}

@Composable
fun Budget(s: Store) {
    var edit by remember { mutableStateOf<String?>(null) }
    var name by remember { mutableStateOf("") }
    var limit by remember { mutableStateOf("") }
    fun open(key: String) { edit = key; name = key; limit = s.budget[key]?.toString() ?: "" }
    Column(Modifier.verticalScroll(rememberScrollState()).padding(bottom = 88.dp), Arrangement.spacedBy(12.dp)) {
        listOf("Harian", "Mingguan", "Bulanan").forEach { p ->
            val key = "@$p"
            Panel(modifier = Modifier.fillMaxWidth().clickable { open(key) }) {
                val max = s.budget[key]
                if (max != null) Meter(p, s.spent(key), max) else { Tr(p); Tr("Belum diatur. Ketuk untuk mengisi.", fontSize = 12.sp) }
            }
        }
        Tr("Custom per jenis (dihitung per bulan)", style = MaterialTheme.typography.titleMedium)
        s.budget.filterKeys { !it.startsWith("@") }.forEach { (key, max) ->
            Panel(modifier = Modifier.fillMaxWidth().clickable { open(key) }) { Meter(key, s.spent(key), max) }
        }
        Button(onClick = { open("") }, modifier = Modifier.fillMaxWidth()) { Tr("Tambah jenis budget") }
    }
    edit?.let { key ->
        AlertDialog(onDismissRequest = { edit = null },
            title = { Tr(if (key.isEmpty()) "Budget custom" else "Budget: ${tr(key.removePrefix("@"))}") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    if (key.isEmpty()) {
                        Chips(listOf("Hiburan", "Makan", "Transport", "Belanja", "Tagihan"), name, { it }) { name = it }
                        Field(name, "Jenis") { name = it }
                    }
                    Field(limit, "Batas (Rp)", true) { limit = it }
                }
            },
            confirmButton = {
                TextButton({ s.setBudget(if (key.isEmpty()) name.trim().removePrefix("@") else key, limit.toLong()); edit = null },
                    enabled = name.isNotBlank() && (limit.toLongOrNull() ?: 0L) > 0) { Tr("Simpan") }
            },
            dismissButton = {
                Row {
                    if (key in s.budget) TextButton({ s.setBudget(key, 0); edit = null }) { Tr("Hapus", color = Red) }
                    TextButton({ edit = null }) { Tr("Batal") }
                }
            })
    }
}

private fun short(v: Long) = if (v >= 1_000_000) "${v / 100_000 / 10.0} jt" else if (v >= 1_000) "${v / 1_000} rb" else "$v"

@Composable
fun Analytics(s: Store) = Column(Modifier.verticalScroll(rememberScrollState()).padding(bottom = 88.dp), Arrangement.spacedBy(12.dp)) {
    var period by rememberSaveable { mutableIntStateOf(1) }
    var back by rememberSaveable { mutableIntStateOf(0) }
    var picked by remember(period, back) { mutableStateOf<Int?>(null) }
    Chips(listOf(0, 1, 2), period, { listOf("Mingguan", "Bulanan", "Tahunan")[it] }) { period = it; back = 0 }
    val now = today()
    val cal = Calendar.getInstance()
    val keys = when (period) {
        0 -> {
            cal.add(Calendar.DAY_OF_YEAR, -((cal.get(Calendar.DAY_OF_WEEK) + 5) % 7) - 7 * back)
            (0..6).map { dateFmt().format(cal.time).also { cal.add(Calendar.DAY_OF_YEAR, 1) } }
        }
        1 -> {
            cal.set(Calendar.DAY_OF_MONTH, 1)
            cal.add(Calendar.MONTH, -back)
            val month = dateFmt().format(cal.time).take(8)
            (1..cal.getActualMaximum(Calendar.DAY_OF_MONTH)).map { month + it.toString().padStart(2, '0') }
        }
        else -> (1..12).map { "${cal.get(Calendar.YEAR) - back}-" + it.toString().padStart(2, '0') }
    }
    Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween, Alignment.CenterVertically) {
        OutlinedButton({ back++ }) { Tr("‹") }
        Tr(when (period) { 0 -> "${keys.first()} – ${keys.last()}"; 1 -> keys.first().take(7); else -> keys.first().take(4) })
        OutlinedButton({ back-- }, enabled = back > 0) { Tr("›") }
    }
    val all = s.tx.filter { it.pos == Pos.CASH && it.jenis == Jenis.KURANG }
    val spending = all.filter { t -> keys.any { t.date.startsWith(it) } }
    val values = keys.map { k -> spending.filter { it.date.startsWith(k) }.sumOf { it.amount } }
    val total = values.sum()
    val anim = remember(period, back) { Animatable(0f) }
    LaunchedEffect(period, back) { anim.animateTo(1f, tween(900)) }

    Panel("Tren pengeluaran") {
        val max = maxOf(1L, values.maxOrNull() ?: 0L)
        val i0 = picked?.coerceIn(0, keys.lastIndex)
        Tr(rp(if (i0 == null) total else values[i0]), style = MaterialTheme.typography.headlineMedium, color = Green)
        Tr(if (i0 == null) "${tr("Rata-rata")}: ${rp(total / maxOf(1, keys.count { it <= now.take(it.length) }))}" else keys[i0], fontSize = 12.sp)
        Tr("${tr("Tertinggi")} ${short(values.maxOrNull() ?: 0L)}", fontSize = 11.sp)
        Canvas(Modifier.fillMaxWidth().height(180.dp).pointerInput(keys, values) {
            detectTapGestures { o -> picked = (o.x / size.width * (keys.size - 1)).roundToInt().coerceIn(0, keys.lastIndex) }
        }) {
            for (g in 0..3) drawLine(Grid, Offset(0f, size.height * g / 3), Offset(size.width, size.height * g / 3), 1f)
            val step = size.width / maxOf(1, keys.size - 1)
            val points = values.mapIndexed { i, v -> Offset(i * step, size.height - (size.height - 16f) * v / max * anim.value) }
            fun curve() = Path().apply {
                moveTo(points[0].x, points[0].y)
                points.zipWithNext { a, b -> val m = (a.x + b.x) / 2; cubicTo(m, a.y, m, b.y, b.x, b.y) }
            }
            val area = curve().apply { lineTo(points.last().x, size.height); lineTo(0f, size.height); close() }
            drawPath(area, Brush.verticalGradient(listOf(Green.copy(alpha = 0.45f), Color.Transparent)))
            drawPath(curve(), Green, style = Stroke(6f))
            if (i0 != null) {
                drawLine(Color.Gray, Offset(points[i0].x, 0f), Offset(points[i0].x, size.height), 2f)
                drawCircle(Color.Gray, 11f, points[i0])
                drawCircle(Green, 7f, points[i0])
            }
        }
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) {
            Tr(keys.first().takeLast(5), fontSize = 11.sp)
            Tr(keys.last().takeLast(5), fontSize = 11.sp)
        }
    }

    val cats = spending.groupBy { it.cat.ifBlank { "Lainnya" } }.map { e -> e.key to e.value.sumOf { it.amount } }.sortedByDescending { it.second }
    val palette = listOf(Green, Blue, Amber, Red, Color(0xFFA78BFA), Color(0xFFF472B6))
    Panel("Per kategori") {
        if (cats.isEmpty()) Tr("Belum ada pengeluaran pada periode ini.")
        else {
            Box(Modifier.size(190.dp).align(Alignment.CenterHorizontally), contentAlignment = Alignment.Center) {
                Canvas(Modifier.fillMaxSize().padding(16.dp)) {
                    var start = -90f
                    cats.forEachIndexed { i, c ->
                        val sweep = 360f * c.second / total
                        drawArc(palette[i % palette.size], start, maxOf(0f, sweep - 2f) * anim.value, false, style = Stroke(48f))
                        start += sweep
                    }
                }
                Tr(short(total), style = MaterialTheme.typography.titleLarge)
            }
            cats.forEachIndexed { i, c ->
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(10.dp).background(palette[i % palette.size], CircleShape))
                    Tr(c.first, Modifier.padding(start = 8.dp).weight(1f))
                    Tr("${rp(c.second)} (${c.second * 100 / total}%)", fontSize = 13.sp)
                }
            }
        }
    }

    Panel("6 bulan terakhir") {
        val months = all.filter { it.date.take(7) <= keys.last().take(7) }.groupBy { it.date.take(7) }.map { e -> e.key to e.value.sumOf { it.amount } }.sortedBy { it.first }.takeLast(6)
        val top = maxOf(1L, months.maxOfOrNull { it.second } ?: 0L)
        Row(Modifier.fillMaxWidth().height(190.dp), Arrangement.spacedBy(8.dp)) {
            months.forEach { (m, v) ->
                Column(Modifier.weight(1f), horizontalAlignment = Alignment.CenterHorizontally) {
                    Tr(short(v), fontSize = 10.sp, maxLines = 1)
                    Canvas(Modifier.fillMaxWidth().weight(1f)) {
                        val h = size.height * v / top * anim.value
                        drawRoundRect(Brush.verticalGradient(listOf(Blue, Green)), Offset(0f, size.height - h), Size(size.width, h), CornerRadius(14f))
                    }
                    Tr(m.takeLast(2) + "/" + m.substring(2, 4), fontSize = 10.sp)
                }
            }
        }
    }
}
