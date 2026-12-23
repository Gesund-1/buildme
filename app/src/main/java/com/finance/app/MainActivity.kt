@file:OptIn(ExperimentalMaterial3Api::class)
package com.finance.app

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.enableEdgeToEdge
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.isSystemInDarkTheme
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
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Calendar
import java.util.UUID
import kotlin.math.roundToInt

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Ui.init(applicationContext)
        val store = Store(applicationContext)
        setContent {
            Ui.sys = isSystemInDarkTheme()
            val dark = Ui.dark
            SideEffect { val style = SystemBarStyle.auto(0, 0) { dark }; enableEdgeToEdge(style, style) }
            AppTheme { App(store) }
        }
    }
}

@Composable
fun App(s: Store) {
    var tab by rememberSaveable { mutableIntStateOf(0) }
    var edit by remember { mutableStateOf<Tx?>(null) }
    var form by remember { mutableStateOf(false) }
    val titles = listOf("Dashboard", "Tabel", "Budget", "Analitik", "Log", "Pengaturan")
    val icons = listOf(R.drawable.ic_home, R.drawable.ic_table, R.drawable.ic_budget, R.drawable.ic_chart, R.drawable.ic_log)
    BackHandler(tab == 5) { tab = 0 }
    Scaffold(
        topBar = { TopAppBar(title = { Tr(titles[tab]) }, actions = { IconButton({ tab = 5 }) { Icon(painterResource(R.drawable.ic_settings), "Pengaturan") } }) },
        bottomBar = {
            NavigationBar {
                titles.take(5).forEachIndexed { i, t -> NavigationBarItem(selected = tab == i, onClick = { tab = i }, icon = { Icon(painterResource(icons[i]), t) }, label = { Tr(t, fontSize = 11.sp) }) }
            }
        },
        floatingActionButton = { if (tab < 5) FloatingActionButton(onClick = { edit = null; form = true }) { Icon(painterResource(R.drawable.ic_add), "Tambah") } }
    ) { pad ->
        Column(Modifier.padding(pad).fillMaxSize().padding(horizontal = 16.dp), Arrangement.spacedBy(8.dp)) {
            when (tab) {
                0 -> Dashboard(s)
                1 -> Table(s) { edit = it; form = true }
                2 -> Budget(s)
                3 -> Analytics(s)
                5 -> Settings(s)
                else -> LazyColumn { items(s.log) { Tr(it, Modifier.padding(vertical = 8.dp), fontSize = 13.sp); HorizontalDivider() } }
            }
        }
    }
    if (form) TxDialog(edit, s) { form = false }
}

@Composable
fun <T> Chips(items: List<T>, selected: T, label: (T) -> String, on: (T) -> Unit) =
    Row(Modifier.horizontalScroll(rememberScrollState()), Arrangement.spacedBy(6.dp)) {
        items.forEach { FilterChip(it == selected, { on(it) }, { Tr(label(it)) }) }
    }

@Composable
fun Field(value: String, label: String, number: Boolean = false, on: (String) -> Unit) =
    OutlinedTextField(value, on, Modifier.fillMaxWidth(), label = { Tr(label) }, singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = if (number) KeyboardType.Number else KeyboardType.Text))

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
        title = { Tr(if (old == null) "Transaksi baru" else "Ubah transaksi") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(6.dp)) {
                Chips(Pos.entries, pos, { it.name }) { pos = it }
                Chips(Jenis.entries, jenis, { it.name }) { jenis = it }
                if (jenis == Jenis.TRANSFER) {
                    Tr("Ke:")
                    Chips(Pos.entries, to, { it.name }) { to = it }
                }
                Field(amount, "Nominal", true) { amount = it }
                Chips((listOf("Makan", "Transport", "Hiburan", "Belanja", "Tagihan") + s.budget.keys.filterNot { it.startsWith("@") }).distinct(), cat, { it }) { cat = it }
                Field(cat, "Kategori") { cat = it }
                Field(date, "Tanggal (yyyy-mm-dd)") { date = it }
                Field(note, "Catatan") { note = it }
            }
        },
        confirmButton = {
            TextButton({
                s.put(Tx(old?.id ?: UUID.randomUUID().toString(), date, pos, jenis, to.takeIf { jenis == Jenis.TRANSFER }, value, cat.trim(), note))
                close()
            }, enabled = value > 0 && validDate(date) && (jenis != Jenis.TRANSFER || to != pos)) { Tr("Simpan") }
        },
        dismissButton = {
            Row {
                if (old != null) TextButton({ if (sure) { s.delete(old); close() } else sure = true }) { Tr(if (sure) "Yakin?" else "Hapus", color = Color.Red) }
                TextButton(close) { Tr("Batal") }
            }
        }
    )
}
