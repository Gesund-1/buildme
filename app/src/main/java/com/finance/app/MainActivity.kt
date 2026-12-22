@file:OptIn(ExperimentalMaterial3Api::class)
package com.finance.app

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Calendar
import java.util.UUID
import kotlin.math.roundToInt

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val store = Store(applicationContext)
        setContent {
            MaterialTheme(colorScheme = darkColorScheme(primary = Color(0xFF4ADE80), background = Color(0xFF0F1F17), surface = Color(0xFF0F1F17))) { App(store) }
        }
    }
}

@Composable
fun App(s: Store) {
    var tab by rememberSaveable { mutableIntStateOf(0) }
    var edit by remember { mutableStateOf<Tx?>(null) }
    var form by remember { mutableStateOf(false) }
    val titles = listOf("Dashboard", "Tabel", "Budget", "Analitik", "Log")
    val icons = listOf("🏠", "📋", "🎯", "📈", "🕘")
    Scaffold(
        topBar = { TopAppBar(title = { Text(titles[tab]) }) },
        bottomBar = {
            NavigationBar {
                titles.forEachIndexed { i, t -> NavigationBarItem(selected = tab == i, onClick = { tab = i }, icon = { Text(icons[i]) }, label = { Text(t, fontSize = 11.sp) }) }
            }
        },
        floatingActionButton = { FloatingActionButton(onClick = { edit = null; form = true }) { Text("+", fontSize = 26.sp) } }
    ) { pad ->
        Column(Modifier.padding(pad).fillMaxSize().padding(horizontal = 16.dp), Arrangement.spacedBy(8.dp)) {
            when (tab) {
                0 -> Dashboard(s)
                1 -> Table(s) { edit = it; form = true }
                2 -> Budget(s)
                3 -> Analytics(s)
                else -> LazyColumn { items(s.log) { Text(it, Modifier.padding(vertical = 8.dp), fontSize = 13.sp); HorizontalDivider() } }
            }
        }
    }
    if (form) TxDialog(edit, s) { form = false }
}

@Composable
fun <T> Chips(items: List<T>, selected: T, label: (T) -> String, on: (T) -> Unit) =
    Row(Modifier.horizontalScroll(rememberScrollState()), Arrangement.spacedBy(6.dp)) {
        items.forEach { FilterChip(it == selected, { on(it) }, { Text(label(it)) }) }
    }

@Composable
fun Field(value: String, label: String, number: Boolean = false, on: (String) -> Unit) =
    OutlinedTextField(value, on, Modifier.fillMaxWidth(), label = { Text(label) }, singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = if (number) KeyboardType.Number else KeyboardType.Text))

@Composable
fun Dashboard(s: Store) = Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(10.dp)) {
    Text("Kekayaan bersih")
    Text(rp(balance(s.tx, Pos.CASH) + balance(s.tx, Pos.VAULT) - balance(s.tx, Pos.DEBT)), style = MaterialTheme.typography.displaySmall)
    Pos.entries.forEach { p ->
        Card(Modifier.fillMaxWidth()) {
            Row(Modifier.fillMaxWidth().padding(16.dp), Arrangement.SpaceBetween) { Text(p.name); Text(rp(balance(s.tx, p))) }
        }
    }
    val month = s.tx.filter { it.pos == Pos.CASH && it.date.startsWith(today().take(7)) }
    Text("Masuk bulan ini: " + rp(month.filter { it.jenis == Jenis.TAMBAH }.sumOf { it.amount }))
    Text("Keluar bulan ini: " + rp(month.filter { it.jenis == Jenis.KURANG }.sumOf { it.amount }))
    s.budget.forEach { (cat, limit) ->
        val used = s.spent(cat)
        if (used * 100 >= limit * 80) Text("⚠ Budget $cat terpakai ${used * 100 / limit}%", color = Color.Yellow)
    }
    Text("Transaksi terakhir", style = MaterialTheme.typography.titleMedium)
    if (s.tx.isEmpty()) Text("Belum ada transaksi. Tekan + untuk menambah.")
    s.tx.take(5).forEach { Text(it.info(), fontSize = 13.sp) }
}

@Composable
fun TableRow(cells: List<String>, modifier: Modifier = Modifier) = Row(modifier.padding(vertical = 10.dp)) {
    cells.forEachIndexed { i, t -> Text(t, Modifier.width(if (i == 0 || i == 3) 120.dp else 90.dp), maxLines = 1, fontSize = 13.sp) }
}

@Composable
fun Table(s: Store, onEdit: (Tx) -> Unit) {
    val context = LocalContext.current
    var query by rememberSaveable { mutableStateOf("") }
    var byAmount by rememberSaveable { mutableStateOf(false) }
    var pending by remember { mutableStateOf<Pair<List<Tx>, Int>?>(null) }
    fun toast(m: String) = Toast.makeText(context, m, Toast.LENGTH_LONG).show()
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
        Button(onClick = { importer.launch(arrayOf("*/*")) }) { Text("Import XLS") }
        Button(onClick = { exporter.launch("finance-${today()}.xls") }) { Text("Export XLS") }
    }
    Field(query, "Cari") { query = it }
    Chips(listOf(false, true), byAmount, { if (it) "Urut nominal" else "Urut tanggal" }) { byAmount = it }
    val found = s.tx.filter { it.info().contains(query, true) || it.note.contains(query, true) }
    val rows = if (byAmount) found.sortedByDescending { it.amount } else found
    Column(Modifier.horizontalScroll(rememberScrollState())) {
        TableRow(listOf("Tanggal", "Pos", "Jenis", "Nominal", "Kategori", "Catatan"))
        HorizontalDivider(Modifier.width(600.dp))
        LazyColumn(Modifier.width(600.dp)) {
            items(rows) { t ->
                TableRow(listOf(t.date, t.pos.name + (t.to?.let { ">$it" } ?: ""), t.jenis.name, rp(t.amount), t.cat, t.note), Modifier.clickable { onEdit(t) })
            }
        }
    }
    pending?.let { (list, bad) ->
        AlertDialog(onDismissRequest = { pending = null }, title = { Text("Impor XLS") },
            text = { Text("${list.size} baris valid, $bad tidak valid. ID yang sudah ada dilewati.") },
            confirmButton = { TextButton({ s.add(list); pending = null }) { Text("Impor") } },
            dismissButton = { TextButton({ pending = null }) { Text("Batal") } })
    }
}

@Composable
fun Budget(s: Store) {
    var cat by remember { mutableStateOf("") }
    var limit by remember { mutableStateOf("") }
    Field(cat, "Kategori") { cat = it }
    Field(limit, "Batas per bulan (0 = hapus)", true) { limit = it }
    Button(onClick = { limit.toLongOrNull()?.let { s.setBudget(cat.trim(), it); cat = ""; limit = "" } },
        enabled = cat.isNotBlank() && limit.toLongOrNull() != null) { Text("Simpan") }
    LazyColumn(verticalArrangement = Arrangement.spacedBy(12.dp)) {
        items(s.budget.toList()) { (name, max) ->
            val used = s.spent(name)
            val f = used.toFloat() / max
            Column(Modifier.clickable { cat = name; limit = max.toString() }) {
                Text("$name: ${rp(used)} / ${rp(max)}")
                LinearProgressIndicator(progress = { f.coerceAtMost(1f) }, modifier = Modifier.fillMaxWidth(),
                    color = if (f >= 1f) Color.Red else if (f >= 0.8f) Color.Yellow else MaterialTheme.colorScheme.primary)
            }
        }
    }
}

private fun daysAgo(n: Int): String = dateFmt().format(Calendar.getInstance().apply { add(Calendar.DAY_OF_YEAR, -n) }.time)

@Composable
fun Analytics(s: Store) = Column(Modifier.verticalScroll(rememberScrollState()).padding(bottom = 80.dp), Arrangement.spacedBy(12.dp)) {
    var period by rememberSaveable { mutableIntStateOf(1) }
    var pick by remember(period) { mutableStateOf("Ketuk grafik untuk detail") }
    Chips(listOf(0, 1, 2), period, { listOf("7 hari", "Bulan", "Tahun")[it] }) { period = it }
    val now = today()
    val keys = when (period) {
        0 -> (6 downTo 0).map { daysAgo(it) }
        1 -> (1..now.substring(8).toInt()).map { now.take(8) + it.toString().padStart(2, '0') }
        else -> (1..now.substring(5, 7).toInt()).map { now.take(5) + it.toString().padStart(2, '0') }
    }
    val all = s.tx.filter { it.pos == Pos.CASH && it.jenis == Jenis.KURANG }
    val spending = all.filter { t -> keys.any { t.date.startsWith(it) } }
    val values = keys.map { k -> spending.filter { it.date.startsWith(k) }.sumOf { it.amount } }
    val anim = remember(period) { Animatable(0f) }
    LaunchedEffect(period) { anim.animateTo(1f, tween(900)) }
    val color = MaterialTheme.colorScheme.primary

    Text("Tren pengeluaran", style = MaterialTheme.typography.titleMedium)
    Canvas(Modifier.fillMaxWidth().height(180.dp).pointerInput(keys, values) {
        detectTapGestures { o ->
            val i = (o.x / size.width * (keys.size - 1)).roundToInt().coerceIn(0, keys.lastIndex)
            pick = "${keys[i]}: ${rp(values[i])}"
        }
    }) {
        val max = maxOf(1L, values.maxOrNull() ?: 0L)
        val step = size.width / maxOf(1, keys.size - 1)
        val points = values.mapIndexed { i, v -> Offset(i * step, size.height - 8f - (size.height - 16f) * v / max * anim.value) }
        val path = Path()
        points.forEachIndexed { i, p ->
            if (i == 0) path.moveTo(p.x, p.y) else {
                val q = points[i - 1]
                val mid = (q.x + p.x) / 2
                path.cubicTo(mid, q.y, mid, p.y, p.x, p.y)
            }
        }
        drawPath(path, color, style = Stroke(6f))
        points.forEach { drawCircle(color, 6f, it) }
    }
    Text(pick)

    Text("Per kategori", style = MaterialTheme.typography.titleMedium)
    val cats = spending.groupBy { it.cat.ifBlank { "Lainnya" } }.map { e -> e.key to e.value.sumOf { it.amount } }.sortedByDescending { it.second }
    val total = maxOf(1L, cats.sumOf { it.second })
    val palette = listOf(color, Color(0xFF38BDF8), Color(0xFFFBBF24), Color(0xFFF472B6), Color(0xFFA78BFA), Color(0xFFFB7185))
    Canvas(Modifier.size(180.dp).padding(16.dp).align(Alignment.CenterHorizontally)) {
        var start = -90f
        cats.forEachIndexed { i, c ->
            val sweep = 360f * c.second / total
            drawArc(palette[i % palette.size], start, sweep * anim.value, false, style = Stroke(44f))
            start += sweep
        }
    }
    cats.forEachIndexed { i, c -> Text("● ${c.first}  ${rp(c.second)} (${c.second * 100 / total}%)", color = palette[i % palette.size]) }

    Text("6 bulan terakhir", style = MaterialTheme.typography.titleMedium)
    val months = all.groupBy { it.date.take(7) }.map { e -> e.key to e.value.sumOf { it.amount } }.sortedBy { it.first }.takeLast(6)
    val top = maxOf(1L, months.maxOfOrNull { it.second } ?: 0L)
    months.forEach { (m, v) ->
        Text("$m  ${rp(v)}")
        LinearProgressIndicator(progress = { v.toFloat() / top * anim.value }, modifier = Modifier.fillMaxWidth())
    }
}

@Composable
fun TxDialog(old: Tx?, s: Store, close: () -> Unit) {
    var pos by remember { mutableStateOf(old?.pos ?: Pos.CASH) }
    var jenis by remember { mutableStateOf(old?.jenis ?: Jenis.KURANG) }
    var to by remember { mutableStateOf(old?.to ?: Pos.VAULT) }
    var amount by remember { mutableStateOf(old?.amount?.toString() ?: "") }
    var cat by remember { mutableStateOf(old?.cat ?: "") }
    var date by remember { mutableStateOf(old?.date ?: today()) }
    var note by remember { mutableStateOf(old?.note ?: "") }
    var sure by remember { mutableStateOf(false) }
    val value = amount.toLongOrNull() ?: 0L
    AlertDialog(
        onDismissRequest = close,
        title = { Text(if (old == null) "Transaksi baru" else "Ubah transaksi") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(6.dp)) {
                Chips(Pos.entries, pos, { it.name }) { pos = it }
                Chips(Jenis.entries, jenis, { it.name }) { jenis = it }
                if (jenis == Jenis.TRANSFER) {
                    Text("Ke:")
                    Chips(Pos.entries, to, { it.name }) { to = it }
                }
                Field(amount, "Nominal", true) { amount = it }
                Field(cat, "Kategori") { cat = it }
                Field(date, "Tanggal (yyyy-mm-dd)") { date = it }
                Field(note, "Catatan") { note = it }
            }
        },
        confirmButton = {
            TextButton({
                s.put(Tx(old?.id ?: UUID.randomUUID().toString(), date, pos, jenis, to.takeIf { jenis == Jenis.TRANSFER }, value, cat.trim(), note))
                close()
            }, enabled = value > 0 && validDate(date) && (jenis != Jenis.TRANSFER || to != pos)) { Text("Simpan") }
        },
        dismissButton = {
            Row {
                if (old != null) TextButton({ if (sure) { s.delete(old); close() } else sure = true }) { Text(if (sure) "Yakin?" else "Hapus", color = Color.Red) }
                TextButton(close) { Text("Batal") }
            }
        }
    )
}
