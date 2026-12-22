package com.finance.manager

import android.os.Bundle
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
private val GREEN = Color(0xFF14A38B)
private val RED = Color(0xFFE5606B)
private val periods = listOf("Harian", "Mingguan", "Bulanan")

fun rp(n: Long): String = "Rp" + NumberFormat.getIntegerInstance(Locale("id", "ID")).format(n)

fun start(period: Int, d: LocalDate = LocalDate.now()): LocalDate = when (period) {
    0 -> d
    1 -> d.with(TemporalAdjusters.previousOrSame(DayOfWeek.MONDAY))
    else -> d.withDayOfMonth(1)
}

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            val colors = if (isSystemInDarkTheme()) darkColorScheme(primary = GREEN) else lightColorScheme(primary = Color(0xFF0F766E))
            MaterialTheme(colorScheme = colors) { App() }
        }
    }
}

@Composable
fun App() {
    val context = LocalContext.current
    val store = remember { Store(context.applicationContext) }
    var book by remember { mutableStateOf(store.load()) }
    var tab by remember { mutableIntStateOf(0) }
    var editing by remember { mutableStateOf<Tx?>(null) }
    var pending by remember { mutableStateOf<Book?>(null) }

    fun toast(s: String) = Toast.makeText(context, s, Toast.LENGTH_LONG).show()
    fun update(b: Book) = runCatching { store.save(b); book = b }.onFailure { toast(it.message ?: "Gagal") }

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

    Scaffold(
        bottomBar = {
            NavigationBar {
                listOf("Beranda" to "⌂", "Transaksi" to "≡", "Analitik" to "∿").forEachIndexed { i, (name, icon) ->
                    NavigationBarItem(tab == i, { tab = i }, { Text(icon) }, label = { Text(name) })
                }
            }
        },
        floatingActionButton = {
            FloatingActionButton({ editing = Tx(0, Type.expense, 0, "", now()) }) { Text("+") }
        }
    ) { inner ->
        Box(Modifier.padding(inner).padding(horizontal = 16.dp).fillMaxSize()) {
            when (tab) {
                0 -> Home(book, ::update, { export.launch("finance.xlsx") }, { import.launch(arrayOf(MIME)) })
                1 -> History(book) { editing = it }
                else -> Analytics(book)
            }
        }
    }

    editing?.let { old ->
        Editor(old, { editing = null }, { new ->
            val rest = book.tx.filter { it.id != old.id }
            val saved = if (old.id == 0L) new.copy(id = (book.tx.maxOfOrNull { it.id } ?: 0) + 1) else new
            update(book.copy(tx = (rest + saved).sortedByDescending { it.date }))
            editing = null
        }, { update(book.copy(tx = book.tx.filter { it.id != old.id })); editing = null })
    }
    pending?.let { b ->
        AlertDialog(
            onDismissRequest = { pending = null },
            title = { Text("Impor ${b.tx.size} transaksi?") },
            text = { Text("Data transaksi dan budget saat ini akan diganti.") },
            confirmButton = { TextButton({ update(b); pending = null }) { Text("Ganti") } },
            dismissButton = { TextButton({ pending = null }) { Text("Batal") } }
        )
    }
}

@Composable
fun Home(book: Book, update: (Book) -> Unit, export: () -> Unit, import: () -> Unit) {
    var budget by remember { mutableStateOf<Int?>(null) }
    Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Card(Modifier.fillMaxWidth().padding(top = 16.dp)) {
            Column(Modifier.padding(20.dp)) {
                Text("Saldo")
                Text(rp(book.balance), style = MaterialTheme.typography.headlineLarge)
                Text("Tabungan ${rp(book.savings)}  •  Utang ${rp(book.debts)}")
            }
        }
        periods.forEachIndexed { i, name ->
            val spent = book.tx.filter { it.type == Type.expense && !parseDate(it.date).toLocalDate().isBefore(start(i)) }.sumOf { it.amount }
            val limit = book.budgets[i]
            Column(Modifier.fillMaxWidth().clickable { budget = i }.padding(vertical = 4.dp)) {
                Text("Budget $name: ${rp(spent)} / ${if (limit > 0) rp(limit) else "ketuk untuk atur"}")
                LinearProgressIndicator(
                    progress = { if (limit > 0) (spent.toFloat() / limit).coerceAtMost(1f) else 0f },
                    modifier = Modifier.fillMaxWidth(), color = if (limit in 1..<spent) RED else GREEN
                )
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(export) { Text("Ekspor Excel") }
            OutlinedButton(import) { Text("Impor Excel") }
        }
        Spacer(Modifier.height(80.dp))
    }
    budget?.let { i ->
        var value by remember { mutableStateOf(book.budgets[i].toString()) }
        AlertDialog(
            onDismissRequest = { budget = null },
            title = { Text("Budget ${periods[i]}") },
            text = { NumberField(value) { value = it } },
            confirmButton = {
                TextButton({
                    update(book.copy(budgets = book.budgets.toMutableList().also { it[i] = value.toLongOrNull() ?: 0 }))
                    budget = null
                }) { Text("Simpan") }
            }
        )
    }
}

@Composable
fun NumberField(value: String, onChange: (String) -> Unit) = OutlinedTextField(
    value, { s -> onChange(s.filter { it in '0'..'9' }.take(12)) },
    label = { Text("Nominal") }, keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
    modifier = Modifier.fillMaxWidth()
)

@Composable
fun History(book: Book, edit: (Tx) -> Unit) {
    var query by remember { mutableStateOf("") }
    val rows = book.tx.filter { "${it.note} ${it.category} ${it.type.label}".contains(query, true) }
    Column {
        OutlinedTextField(query, { query = it }, label = { Text("Cari") }, modifier = Modifier.fillMaxWidth())
        LazyColumn(contentPadding = PaddingValues(bottom = 80.dp)) {
            items(rows, key = { it.id }) { t ->
                ListItem(
                    headlineContent = { Text(t.note) },
                    supportingContent = { Text("${t.type.label} • ${t.date.take(16)}") },
                    trailingContent = { Text(t.type.sign + rp(t.amount)) },
                    modifier = Modifier.clickable { edit(t) }
                )
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun Editor(old: Tx, close: () -> Unit, save: (Tx) -> Unit, delete: () -> Unit) {
    var type by remember { mutableStateOf(old.type) }
    var amount by remember { mutableStateOf(if (old.amount > 0) old.amount.toString() else "") }
    var note by remember { mutableStateOf(old.note) }
    var date by remember { mutableStateOf(old.date) }
    val valid = (amount.toLongOrNull() ?: 0) > 0 && note.isNotBlank() && parseDate(date).year > 1900
    AlertDialog(
        onDismissRequest = close,
        title = { Text(if (old.id == 0L) "Catat" else "Ubah transaksi") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Type.entries.forEach { FilterChip(type == it, { type = it }, { Text(it.label) }) }
                }
                NumberField(amount) { amount = it }
                OutlinedTextField(note, { note = it }, label = { Text("Keterangan") })
                OutlinedTextField(date, { date = it }, label = { Text("Tanggal (yyyy-MM-dd HH:mm:ss)") })
                if (old.id != 0L) TextButton(delete) { Text("Hapus", color = RED) }
            }
        },
        confirmButton = { TextButton({ save(Tx(old.id, type, amount.toLong(), note.trim(), date)) }, enabled = valid) { Text("Simpan") } },
        dismissButton = { TextButton(close) { Text("Batal") } }
    )
}

@Composable
fun Analytics(book: Book) {
    var period by remember { mutableIntStateOf(0) }
    val count = if (period == 0) 14 else 12
    val first = start(period)
    val keys = (count - 1 downTo 0).map {
        when (period) { 0 -> first.minusDays(it.toLong()); 1 -> first.minusWeeks(it.toLong()); else -> first.minusMonths(it.toLong()) }
    }
    val inRange = book.tx.filter { start(period, parseDate(it.date).toLocalDate()) in keys }
    fun series(type: Type) = keys.map { k ->
        inRange.filter { it.type == type && start(period, parseDate(it.date).toLocalDate()) == k }.sumOf { it.amount }
    }
    val income = series(Type.income)
    val expense = series(Type.expense)
    val top = maxOf(1L, income.max(), expense.max())

    Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Row(Modifier.padding(top = 16.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            periods.forEachIndexed { i, n -> FilterChip(period == i, { period = i }, { Text(n) }) }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(16.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("● Masuk ${rp(income.sum())}", color = GREEN)
            Text("● Keluar ${rp(expense.sum())}", color = RED)
        }
        Card {
            Canvas(Modifier.fillMaxWidth().height(200.dp).padding(16.dp)) {
                listOf(income to GREEN, expense to RED).forEach { (values, color) ->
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
        }
        Text("Pengeluaran per kategori", style = MaterialTheme.typography.titleMedium)
        val spent = inRange.filter { it.type == Type.expense }
        val total = spent.sumOf { it.amount }
        if (total == 0L) Text("Belum ada pengeluaran")
        spent.groupBy { it.category }.mapValues { e -> e.value.sumOf { it.amount } }
            .entries.sortedByDescending { it.value }.forEach { (name, value) ->
                Text("$name • ${rp(value)} (${value * 100 / total}%)")
                LinearProgressIndicator(progress = { value.toFloat() / total }, modifier = Modifier.fillMaxWidth())
            }
        Spacer(Modifier.height(80.dp))
    }
}
