package com.finance.manager

import android.os.Bundle
import android.app.DatePickerDialog
import android.app.TimePickerDialog
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import androidx.core.view.WindowCompat
import kotlinx.coroutines.launch
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts.CreateDocument
import androidx.activity.result.contract.ActivityResultContracts.OpenDocument
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.clickable
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import java.text.NumberFormat
import java.time.DayOfWeek
import java.time.LocalDate
import java.time.temporal.TemporalAdjusters
import java.util.Locale

private const val MIME = "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
private val GREEN = Color(0xFF16866B)
private val RED = Color(0xFFD84B52)
private val ORANGE = Color(0xFFE69A27)
private val NAVY = Color(0xFF111C2D)
private val periods = listOf("Harian", "Mingguan", "Bulanan")

fun rp(n: Long): String = "Rp" + NumberFormat.getIntegerInstance(Locale("id", "ID")).format(n)

fun start(period: Int, d: LocalDate = LocalDate.now()): LocalDate = when (period) {
    0 -> d
    1 -> d.with(TemporalAdjusters.previousOrSame(DayOfWeek.MONDAY))
    else -> d.withDayOfMonth(1)
}

private class Page(val icon: String, val menu: String, val title: String, val subtitle: String, val kicker: String, val heading: String)

private val pages = listOf(
    Page("▦", "Dash", "Dashboard", "Ringkasan kondisi keuangan", "FINANCIAL OVERVIEW", "Atur uang dengan lebih terarah."),
    Page("＋", "Catat", "Catat", "Input transaksi manual", "MANUAL ENTRY", "Catat transaksi"),
    Page("▤", "Tabel", "Tabel", "Daftar transaksi", "TRANSACTION LEDGER", "Tabel transaksi"),
    Page("◫", "Budget", "Budget", "Batas pengeluaran", "SPENDING CONTROL", "Budget & batas pengeluaran"),
    Page("⌁", "Analitik", "Analitik", "Tren keuangan", "FINANCIAL ANALYTICS", "Analitik keuangan"),
    Page("◷", "Log", "Log", "Riwayat aktivitas", "ACTIVITY HISTORY", "Log aktivitas")
)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        val prefs = getSharedPreferences("ui", MODE_PRIVATE)
        setContent {
            var dark by remember { mutableStateOf(prefs.getBoolean("dark", false)) }
            val view = LocalView.current
            SideEffect { WindowCompat.getInsetsController(window, view).isAppearanceLightStatusBars = !dark }
            val colors = if (dark) darkColorScheme(primary = Color(0xFF35B58B), background = Color(0xFF101820),
                surface = Color(0xFF18232E), onSurface = Color(0xFFE6EDF3), onBackground = Color(0xFFE6EDF3))
            else lightColorScheme(primary = GREEN, background = Color(0xFFF5F7FA), surface = Color.White,
                onSurface = Color(0xFF202C3C), onBackground = Color(0xFF202C3C))
            MaterialTheme(colorScheme = colors) {
                App { dark = !dark; prefs.edit().putBoolean("dark", dark).apply() }
            }
        }
    }
}

@Composable
fun App(toggleTheme: () -> Unit) {
    val context = LocalContext.current
    val store = remember { Store(context.applicationContext) }
    var book by remember { mutableStateOf(store.load()) }
    var page by remember { mutableIntStateOf(0) }
    var editing by remember { mutableStateOf<Tx?>(null) }
    var deleting by remember { mutableStateOf<Tx?>(null) }
    var pending by remember { mutableStateOf<Book?>(null) }
    var query by remember { mutableStateOf("") }
    var filter by remember { mutableIntStateOf(0) }
    var period by remember { mutableIntStateOf(1) }
    var form by remember { mutableIntStateOf(0) }
    val drawer = rememberDrawerState(DrawerValue.Closed)
    val scope = rememberCoroutineScope()
    val tableScroll = rememberScrollState()

    fun toast(s: String) = Toast.makeText(context, s, Toast.LENGTH_SHORT).show()
    fun update(b: Book, message: String) {
        runCatching { store.save(b) }.onSuccess { book = b; toast(message) }.onFailure { toast("Gagal menyimpan") }
    }
    val export = rememberLauncherForActivityResult(CreateDocument(MIME)) { uri ->
        if (uri != null) runCatching {
            context.contentResolver.openOutputStream(uri, "wt")!!.use { Xlsx.write(book, it) }
        }.onSuccess { toast("Ekspor berhasil") }.onFailure { toast("Gagal ekspor: ${it.message}") }
    }
    val import = rememberLauncherForActivityResult(OpenDocument()) { uri ->
        if (uri != null) runCatching {
            context.contentResolver.openInputStream(uri)!!.use { Xlsx.read(it) }
        }.onSuccess { pending = it }.onFailure { toast("Gagal impor: ${it.message}") }
    }
    val types = listOf("Semua transaksi") + Type.entries.map { it.label }

    ModalNavigationDrawer(drawerState = drawer, drawerContent = {
        ModalDrawerSheet(Modifier.width(235.dp), drawerContainerColor = NAVY, drawerContentColor = Color.White) {
            Column(Modifier.padding(18.dp).verticalScroll(rememberScrollState())) {
                Text("◈ FINANCE", fontWeight = FontWeight.Bold, fontSize = 20.sp)
                Text("PERSONAL FINANCE MANAGER", fontSize = 10.sp)
                Text("MENU UTAMA", Modifier.padding(top = 30.dp, bottom = 8.dp), fontSize = 10.sp)
                pages.forEachIndexed { i, p ->
                    Text("${p.icon}   ${p.menu}", Modifier.fillMaxWidth()
                        .background(if (page == i) Color(0xFF26394F) else Color.Transparent, RoundedCornerShape(9.dp))
                        .clickable { page = i; scope.launch { drawer.close() } }.padding(13.dp))
                }
                Text("DATA LOKAL · PRIVATE", Modifier.padding(top = 30.dp), fontSize = 10.sp)
            }
        }
    }) {
        Scaffold { inner ->
            val p = pages[page]
            key(page) {
                LazyColumn(Modifier.padding(inner).fillMaxSize(), contentPadding = PaddingValues(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    item {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            TextButton({ scope.launch { drawer.open() } }) { Text("☰", fontSize = 22.sp) }
                            Column(Modifier.weight(1f)) {
                                Text(p.title, fontWeight = FontWeight.Bold, fontSize = 20.sp)
                                Text(p.subtitle, fontSize = 11.sp)
                            }
                            TextButton(toggleTheme) { Text("◐", fontSize = 22.sp) }
                        }
                        HorizontalDivider()
                        Text(p.kicker, Modifier.padding(top = 20.dp), color = GREEN, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                        Text(p.heading, fontSize = 20.sp, fontWeight = FontWeight.Bold)
                    }
                    when (page) {
                        0 -> {
                            item { Stat("Saldo berjalan", book.balance, Color.White, Modifier.fillMaxWidth(), NAVY) }
                            item {
                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Stat("Total pemasukan", book.sum(Type.income), GREEN, Modifier.weight(1f))
                                    Stat("Total pengeluaran", book.sum(Type.expense), RED, Modifier.weight(1f))
                                }
                            }
                            item {
                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Stat("Utang / pinjaman", book.debts, MaterialTheme.colorScheme.onSurface, Modifier.weight(1f))
                                    Stat("Total tabungan", book.savings, GREEN, Modifier.weight(1f))
                                }
                            }
                        }
                        1 -> item {
                            key(form) {
                                Panel("Input transaksi manual") {
                                    Entry(Tx(0, Type.income, 0, "", now())) { t ->
                                        update(book.withTx(book.tx + t).log("Tambah", "${t.note} · ${rp(t.amount)}"), "Transaksi tersimpan")
                                        form++
                                    }
                                }
                            }
                        }
                        2 -> {
                            val rows = book.tx.filter {
                                (filter == 0 || it.type.ordinal == filter - 1) && "${it.note} ${it.category}".contains(query, true)
                            }
                            item {
                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    OutlinedButton({ import.launch(arrayOf(MIME)) }) { Text("↑ Impor Excel") }
                                    Button({ export.launch("finance.xlsx") }) { Text("↓ Ekspor Excel") }
                                }
                                OutlinedTextField(query, { query = it }, label = { Text("Cari keterangan atau kategori...") }, modifier = Modifier.fillMaxWidth())
                                Select("Filter", types, filter) { filter = it }
                            }
                            item { TableRow(tableScroll, listOf("ID", "JENIS", "ARAH", "TANGGAL", "NOMINAL", "KETERANGAN")) { Text("AKSI") } }
                            items(rows, key = { it.id }) { t ->
                                TableRow(tableScroll, listOf("${t.id}", t.type.account.replaceFirstChar { it.uppercase() },
                                    t.type.sign, t.date.take(16), rp(t.amount), t.note)) {
                                    TextButton({ editing = t }) { Text("Edit") }
                                    TextButton({ deleting = t }) { Text("Hapus", color = RED) }
                                }
                            }
                            item { Text("${rows.size} transaksi", fontSize = 12.sp) }
                        }
                        3 -> {
                            item { Budgets(book) { update(book.copy(budgets = it).log("Budget", "Anggaran diperbarui"), "Anggaran tersimpan") } }
                        }
                        4 -> {
                            item { Select("Periode", periods, period) { period = it } }
                            item { Chart(book, period, "Tren pemasukan & pengeluaran", Type.income, Type.expense) }
                            item { Chart(book, period, "Tren tabungan", Type.saving_deposit, Type.saving_withdrawal) }
                            item { Chart(book, period, "Tren utang / pinjaman", Type.debt, Type.debt_payment) }
                        }
                        else -> {
                            if (book.logs.isEmpty()) item { Text("Belum ada aktivitas") }
                            items(book.logs) { line ->
                                val part = line.split("|", limit = 3)
                                Panel(part[0]) { Text(part[2]); Text(part[1], fontSize = 11.sp) }
                            }
                        }
                    }
                    item { Text("Finance Manager · Data tersimpan lokal pada perangkat Anda.", fontSize = 10.sp) }
                }
            }
        }
    }

    editing?.let { old ->
        AlertDialog(onDismissRequest = { editing = null }, title = { Text("Edit transaksi") },
            text = {
                Column(Modifier.verticalScroll(rememberScrollState())) {
                    Entry(old) { t ->
                        update(book.withTx(book.tx.filter { it.id != old.id } + t).log("Edit", t.note), "Perubahan tersimpan")
                        editing = null
                    }
                }
            },
            confirmButton = { TextButton({ editing = null }) { Text("Batal") } })
    }
    deleting?.let { old ->
        Confirm("Hapus transaksi?", old.note, { deleting = null }) {
            update(book.withTx(book.tx.filter { it.id != old.id }).log("Hapus", old.note), "Transaksi dihapus")
        }
    }
    pending?.let { b ->
        Confirm("Impor ${b.tx.size} transaksi?", "Data transaksi dan budget saat ini akan diganti.", { pending = null }) {
            update(b.copy(logs = book.logs).log("Impor Excel", "${b.tx.size} transaksi"), "Impor berhasil")
        }
    }
}

@Composable
fun Confirm(title: String, text: String, close: () -> Unit, yes: () -> Unit) = AlertDialog(
    onDismissRequest = close, title = { Text(title) }, text = { Text(text) },
    confirmButton = { TextButton({ yes(); close() }) { Text("Ya") } },
    dismissButton = { TextButton(close) { Text("Batal") } })

@Composable
fun Stat(label: String, value: Long, color: Color, modifier: Modifier, background: Color = MaterialTheme.colorScheme.surface) =
    Card(modifier.heightIn(min = 100.dp), colors = CardDefaults.cardColors(containerColor = background)) {
        Column(Modifier.padding(14.dp)) {
            Text(label, fontSize = 12.sp, color = if (background == NAVY) Color.White else MaterialTheme.colorScheme.onSurface)
            Text(rp(value), Modifier.padding(top = 15.dp), color = color, fontSize = 18.sp, fontWeight = FontWeight.Bold)
        }
    }

@Composable
fun Panel(title: String, content: @Composable ColumnScope.() -> Unit) =
    Card(Modifier.fillMaxWidth(), colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
        border = BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant)) {
        Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(title, fontWeight = FontWeight.Bold)
            content()
        }
    }

@Composable
fun Select(label: String, options: List<String>, selected: Int, pick: (Int) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        OutlinedButton({ open = true }, Modifier.fillMaxWidth()) { Text("$label: ${options[selected]}  ▾") }
        DropdownMenu(open, { open = false }) {
            options.forEachIndexed { i, o -> DropdownMenuItem({ Text(o) }, { pick(i); open = false }) }
        }
    }
}

@Composable
fun Entry(old: Tx, save: (Tx) -> Unit) {
    val context = LocalContext.current
    val accounts = listOf("cash", "vault", "debt")
    var date by remember { mutableStateOf(old.date) }
    var sign by remember { mutableIntStateOf(if (old.type.sign == "+") 0 else 1) }
    var account by remember { mutableIntStateOf(accounts.indexOf(old.type.account)) }
    var amount by remember { mutableStateOf(if (old.amount > 0) old.amount.toString() else "") }
    var note by remember { mutableStateOf(old.note) }
    OutlinedButton({
        val d = parseDate(date)
        DatePickerDialog(context, { _, y, m, day ->
            TimePickerDialog(context, { _, h, min ->
                date = d.withDayOfMonth(1).withYear(y).withMonth(m + 1).withDayOfMonth(day).withHour(h).withMinute(min).format(DATE)
            }, d.hour, d.minute, true).show()
        }, d.year, d.monthValue - 1, d.dayOfMonth).show()
    }, Modifier.fillMaxWidth()) { Text("Tanggal: ${date.take(16)}") }
    Select("Arah", listOf("＋ Penambahan", "− Pengurangan"), sign) { sign = it }
    Select("Jenis", listOf("Cash", "Vault / Tabungan", "Dept / Utang"), account) { account = it }
    NumberField(amount) { amount = it }
    OutlinedTextField(note, { note = it.take(160) }, label = { Text("Keterangan") }, modifier = Modifier.fillMaxWidth())
    Button({
        val type = Type.entries.first { it.account == accounts[account] && it.sign == if (sign == 0) "+" else "-" }
        save(Tx(old.id, type, amount.toLong(), note.trim(), date))
    }, Modifier.fillMaxWidth(), enabled = (amount.toLongOrNull() ?: 0) > 0 && note.isNotBlank()) { Text("Simpan transaksi") }
}

@Composable
fun NumberField(value: String, label: String = "Nominal (Rp)", onChange: (String) -> Unit) = OutlinedTextField(
    value, { s -> onChange(s.filter { it in '0'..'9' }.take(12)) },
    label = { Text(label) }, keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
    modifier = Modifier.fillMaxWidth())

@Composable
fun TableRow(scroll: androidx.compose.foundation.ScrollState, cells: List<String>, action: @Composable RowScope.() -> Unit) {
    Column(Modifier.horizontalScroll(scroll)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            cells.zip(listOf(40, 70, 50, 130, 120, 160)).forEach { (text, w) -> Text(text, Modifier.width(w.dp).padding(4.dp), fontSize = 12.sp) }
            action()
        }
        HorizontalDivider(Modifier.width(720.dp))
    }
}

@Composable
fun Budgets(book: Book, save: (List<Long>) -> Unit) {
    val input = remember { mutableStateListOf(*book.budgets.map { it.toString() }.toTypedArray()) }
    Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Panel("Anggaran utama") {
            Text("Isi 0 jika batas tidak digunakan.", fontSize = 12.sp)
            periods.forEachIndexed { i, n -> NumberField(input[i], "Budget ${n.lowercase()} (Rp)") { input[i] = it } }
            Button({ save(input.map { it.toLongOrNull() ?: 0 }) }, Modifier.fillMaxWidth()) { Text("Simpan anggaran utama") }
        }
        Panel("Ringkasan pemakaian") {
            periods.forEachIndexed { i, n ->
                val spent = book.tx.filter { it.type == Type.expense && !parseDate(it.date).toLocalDate().isBefore(start(i)) }.sumOf { it.amount }
                val limit = book.budgets[i]
                val used = if (limit > 0) spent.toFloat() / limit else 0f
                Text("$n: ${rp(spent)} / ${if (limit > 0) rp(limit) else "tanpa batas"}")
                LinearProgressIndicator(progress = { used.coerceAtMost(1f) }, modifier = Modifier.fillMaxWidth(),
                    color = if (used >= 0.8f) RED else if (used >= 0.65f) ORANGE else GREEN)
            }
        }
    }
}

@Composable
fun Chart(book: Book, period: Int, title: String, plus: Type, minus: Type) {
    val first = start(period)
    val keys = ((if (period == 0) 13 else 11) downTo 0).map {
        when (period) { 0 -> first.minusDays(it.toLong()); 1 -> first.minusWeeks(it.toLong()); else -> first.minusMonths(it.toLong()) }
    }
    fun series(type: Type) = keys.map { k ->
        book.tx.filter { it.type == type && start(period, parseDate(it.date).toLocalDate()) == k }.sumOf { it.amount }
    }
    val a = series(plus)
    val b = series(minus)
    val top = maxOf(1L, a.max(), b.max())
    val data = listOf(a to GREEN, b to RED)
    Panel(title) {
        Text("Tertinggi ${rp(top.takeIf { a.sum() + b.sum() > 0 } ?: 0)}", fontSize = 11.sp)
            Canvas(Modifier.fillMaxWidth().height(200.dp).padding(16.dp)) {
                data.forEach { (values, color) ->
                    val step = size.width / (values.size - 1)
                    fun y(v: Long) = size.height * (1 - v.toFloat() / top)
                    val line = Path().apply {
                        moveTo(0f, y(values[0]))
                        for (i in 1 until values.size) {
                            val mid = step * (i - 0.5f)
                            cubicTo(mid, y(values[i - 1]), mid, y(values[i]), step * i, y(values[i]))
                        }
                    }
                    val area = Path().apply { addPath(line); lineTo(size.width, size.height); lineTo(0f, size.height); close() }
                    drawPath(area, color.copy(alpha = 0.12f))
                    drawPath(line, color, style = Stroke(3.dp.toPx()))
                }
            }
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text("${keys.first()}", fontSize = 10.sp)
            Text("${keys.last()}", fontSize = 10.sp)
        }
        Text("● ${plus.label} ${rp(a.sum())}", color = GREEN, fontSize = 12.sp)
        Text("● ${minus.label} ${rp(b.sum())}", color = RED, fontSize = 12.sp)
    }
}
