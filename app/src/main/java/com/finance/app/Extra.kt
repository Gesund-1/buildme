package com.finance.app

import android.content.Context
import android.content.SharedPreferences
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import org.json.JSONObject
import java.io.*
import java.util.zip.*

val SWATCH = listOf(0xFF3B82F6, 0xFF8B5CF6, 0xFFEC4899, 0xFFEF4444, 0xFFEA580C, 0xFF0D9488).map { Color(it) }

object Ui {
    lateinit var prefs: SharedPreferences
    var theme by mutableIntStateOf(0)
    var lang by mutableIntStateOf(0)
    var accent by mutableIntStateOf(0)
    var rev by mutableIntStateOf(0)
    var sys by mutableStateOf(true)
    fun init(c: Context) { prefs = c.getSharedPreferences("settings", 0); reload() }
    fun reload() {
        theme = prefs.getInt("theme", 0)
        lang = prefs.getInt("lang", 0)
        accent = prefs.getInt("accent", 0).coerceIn(0, SWATCH.lastIndex)
        rev++
    }
    fun set(key: String, v: Int) { prefs.edit().putInt(key, v).apply(); reload() }
    // 0 default, 1 gelap, 2 terang, 3 sistem, 4 custom
    val dark get() = theme != 2 && (theme < 3 || sys)
    val green get() = if (theme == 4) SWATCH[accent] else if (dark) Color(0xFF4ADE80) else Color(0xFF15803D)
    val bg get() = if (theme == 0) Color(0xFF0F1F17) else if (dark) Color(0xFF121212) else Color(0xFFFAFAFA)
    val surface get() = if (theme == 0) Color(0xFF172B21) else if (dark) Color(0xFF212121) else Color(0xFFE8ECEA)
    val grid get() = if (theme == 0) Color(0xFF3A5446) else if (dark) Color(0xFF484848) else Color(0xFFB8C2BD)
    val head get() = if (theme == 4) green.copy(alpha = 0.3f) else if (dark) Color(0xFF166534) else Color(0xFFBBF7D0)
}

@Composable
fun AppTheme(content: @Composable () -> Unit) {
    val base = if (Ui.dark) darkColorScheme() else lightColorScheme()
    MaterialTheme(colorScheme = base.copy(primary = Ui.green, onPrimary = if (Ui.dark) Color.Black else Color.White,
        background = Ui.bg, surface = Ui.bg, surfaceVariant = Ui.surface, surfaceContainer = Ui.surface,
        surfaceContainerHigh = Ui.surface, surfaceContainerHighest = Ui.surface,
        primaryContainer = Ui.head, secondaryContainer = Ui.head), content = content)
}

private const val ABOUT = "MyFinance mencatat Cash, Debt, dan Vault secara offline agar Anda tahu ke mana uang pergi dan bisa menjaga budget."

private val DICT by lazy { """
Dashboard|Dashboard|Übersicht|ホーム
Tabel|Table|Tabelle|表
Budget|Budget|Budget|予算
Analitik|Analytics|Analyse|分析
Log|Log|Protokoll|履歴
Pengaturan|Settings|Einstellungen|設定
Kekayaan bersih|Net worth|Nettovermögen|純資産
Masuk bulan ini|Income this month|Einnahmen im Monat|今月の収入
Keluar bulan ini|Spending this month|Ausgaben im Monat|今月の支出
Transaksi terakhir|Recent transactions|Letzte Buchungen|最近の取引
Belum ada transaksi. Tekan tombol tambah.|No transactions yet. Tap add.|Noch keine Buchungen.|取引はまだありません。
Cari|Search|Suchen|検索
Urut tanggal|By date|Nach Datum|日付順
Urut nominal|By amount|Nach Betrag|金額順
Tanggal|Date|Datum|日付
Pos|Account|Konto|口座
Jenis|Type|Art|種類
Nominal|Amount|Betrag|金額
Kategori|Category|Kategorie|分類
Catatan|Note|Notiz|メモ
Impor XLS|Import XLS|XLS importieren|XLS読込
Impor|Import|Importieren|読込
Batal|Cancel|Abbrechen|キャンセル
baris|rows|Zeilen|行
Valid|Valid|Gültig|有効
Ditolak|Rejected|Abgelehnt|無効
Tersimpan|Saved|Gespeichert|保存しました
Harian|Daily|Täglich|日次
Mingguan|Weekly|Wöchentlich|週次
Bulanan|Monthly|Monatlich|月次
Tahunan|Yearly|Jährlich|年次
Belum diatur. Ketuk untuk mengisi.|Not set. Tap to fill.|Nicht gesetzt. Antippen.|未設定。タップして入力
Custom per jenis (dihitung per bulan)|Custom by type (monthly)|Nach Art (monatlich)|種類別（月ごと）
Tambah jenis budget|Add budget type|Budgetart hinzufügen|予算の種類を追加
Budget custom|Custom budget|Eigenes Budget|カスタム予算
Batas (Rp)|Limit (Rp)|Limit (Rp)|上限 (Rp)
Simpan|Save|Speichern|保存
Hapus|Delete|Löschen|削除
Yakin?|Sure?|Sicher?|本当に？
Tren pengeluaran|Spending trend|Ausgabentrend|支出の推移
Rata-rata|Average|Durchschnitt|平均
Tertinggi|Highest|Höchstwert|最高
Per kategori|By category|Nach Kategorie|分類別
Belum ada pengeluaran pada periode ini.|No spending in this period.|Keine Ausgaben im Zeitraum.|この期間の支出はありません。
6 bulan terakhir|Last 6 months|Letzte 6 Monate|直近6か月
Lainnya|Other|Sonstiges|その他
Transaksi baru|New transaction|Neue Buchung|新規取引
Ubah transaksi|Edit transaction|Buchung ändern|取引を編集
Ke:|To:|Nach:|振替先：
TAMBAH|ADD|PLUS|追加
KURANG|SUBTRACT|MINUS|減額
TRANSFER|TRANSFER|UMBUCHUNG|振替
Tanggal (yyyy-mm-dd)|Date (yyyy-mm-dd)|Datum (yyyy-mm-dd)|日付 (yyyy-mm-dd)
Hiburan|Entertainment|Unterhaltung|娯楽
Makan|Food|Essen|食費
Transport|Transport|Verkehr|交通
Belanja|Shopping|Einkauf|買い物
Tagihan|Bills|Rechnungen|請求
Profil|Profile|Profil|プロフィール
Nama|Name|Name|名前
Telepon|Phone|Telefon|電話
Alamat|Address|Adresse|住所
Pekerjaan|Job|Beruf|職業
Tema|Theme|Design|テーマ
Gelap|Dark|Dunkel|ダーク
Terang|Light|Hell|ライト
Ikuti sistem|Follow system|System|システム
Bahasa|Language|Sprache|言語
Cadangan|Backup|Sicherung|バックアップ
Restore mengganti semua data saat ini.|Restore replaces all current data.|Wiederherstellen ersetzt alle Daten.|現在のデータはすべて置き換わります。
Tentang|About|Über|このアプリ
$ABOUT|MyFinance tracks Cash, Debt and Vault offline so you know where money goes and keep your budget.|MyFinance erfasst Cash, Schulden und Vault offline, damit du dein Budget im Blick behältst.|MyFinanceは現金・借金・貯蓄をオフラインで記録し、予算管理を助けます。
""".trim().lines().associate { line -> line.split("|").let { it[0] to it.drop(1) } } }

fun tr(key: String): String = if (Ui.lang == 0) key else DICT[key]?.getOrNull(Ui.lang - 1) ?: key

@Composable
fun Tr(text: String, modifier: Modifier = Modifier, color: Color = Color.Unspecified, fontSize: TextUnit = TextUnit.Unspecified,
       fontWeight: FontWeight? = null, textAlign: TextAlign? = null, overflow: TextOverflow = TextOverflow.Clip,
       maxLines: Int = Int.MAX_VALUE, style: TextStyle = LocalTextStyle.current) =
    Text(tr(text), modifier, color = color, fontSize = fontSize, fontWeight = fontWeight, textAlign = textAlign,
        overflow = overflow, maxLines = maxLines, style = style)

private fun backup(out: OutputStream, s: Store) = ZipOutputStream(out).use { zip ->
    fun add(name: String, bytes: ByteArray) { zip.putNextEntry(ZipEntry(name)); zip.write(bytes); zip.closeEntry() }
    add("data.json", s.snapshot().toString().toByteArray())
    add("settings.json", JSONObject(Ui.prefs.all).toString().toByteArray())
    add("transaksi.xls", ByteArrayOutputStream().also { Xls.write(it, s.tx, s.budget) }.toByteArray())
}

private fun restore(input: InputStream, s: Store) {
    val files = HashMap<String, ByteArray>()
    ZipInputStream(input).use { zip -> generateSequence { zip.nextEntry }.forEach { files[it.name] = zip.readBytes() } }
    val data = JSONObject(String(files["data.json"] ?: error("data.json tidak ada")))
    val settings = files["settings.json"]?.let { JSONObject(String(it)) }
    val before = s.snapshot()
    try { s.load(data) } catch (e: Exception) { s.load(before); throw e }
    if (settings != null) {
        val edit = Ui.prefs.edit().clear()
        settings.keys().forEach { k -> val v = settings.get(k); if (v is Int) edit.putInt(k, v) else edit.putString(k, v.toString()) }
        edit.apply()
        Ui.reload()
    }
    s.note("Restore cadangan")
}

@Composable
fun Settings(s: Store) {
    val context = LocalContext.current
    var confirm by remember { mutableStateOf(false) }
    fun done(r: Result<Any?>) = Toast.makeText(context, r.fold({ tr("Tersimpan") }, { "Error: ${it.message}" }), Toast.LENGTH_LONG).show()
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { uri ->
        if (uri != null) done(runCatching { context.contentResolver.openOutputStream(uri)!!.use { backup(it, s) } })
    }
    val open = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) done(runCatching { context.contentResolver.openInputStream(uri)!!.use { restore(it, s) } })
    }
    Column(Modifier.verticalScroll(rememberScrollState()).padding(bottom = 24.dp), Arrangement.spacedBy(12.dp)) {
        Panel("Profil") {
            listOf("name" to "Nama", "email" to "Email", "phone" to "Telepon", "address" to "Alamat", "job" to "Pekerjaan").forEach { (key, label) ->
                var v by remember(Ui.rev) { mutableStateOf(Ui.prefs.getString(key, "") ?: "") }
                Field(v, label) { v = it; Ui.prefs.edit().putString(key, it).apply() }
            }
        }
        Panel("Tema") {
            Chips(listOf(0, 1, 2, 3, 4), Ui.theme, { listOf("Default", "Gelap", "Terang", "Ikuti sistem", "Custom")[it] }) { Ui.set("theme", it) }
            if (Ui.theme == 4) Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                SWATCH.forEachIndexed { i, c ->
                    Box(Modifier.size(36.dp).background(c, CircleShape)
                        .border(3.dp, if (i == Ui.accent) MaterialTheme.colorScheme.onSurface else Color.Transparent, CircleShape)
                        .clickable { Ui.set("accent", i) })
                }
            }
        }
        Panel("Bahasa") { Chips(listOf(0, 1, 2, 3), Ui.lang, { listOf("Indonesia", "English", "Deutsch", "日本語")[it] }) { Ui.set("lang", it) } }
        Panel("Cadangan") {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = { save.launch("MyFinance-backup-${today()}.zip") }) { Tr("Backup ZIP") }
                Button(onClick = { confirm = true }) { Tr("Restore ZIP") }
            }
        }
        Panel("Tentang") { Tr("MyFinance 2.0"); Tr(ABOUT) }
    }
    if (confirm) AlertDialog(onDismissRequest = { confirm = false }, title = { Tr("Restore ZIP") },
        text = { Tr("Restore mengganti semua data saat ini.") },
        confirmButton = { TextButton({ confirm = false; open.launch(arrayOf("*/*")) }) { Tr("Restore ZIP") } },
        dismissButton = { TextButton({ confirm = false }) { Tr("Batal") } })
}
