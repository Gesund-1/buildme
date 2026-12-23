package com.music.player

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.SystemClock
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.Player
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext

private val Blue = Color(0xFF5B8CFF)
private val Purple = Color(0xFFB07CFF)
private val Night = Color(0xFF12102A)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Audio.init(this)
        startService(Intent(this, PlayerService::class.java))
        setContent {
            MaterialTheme(darkColorScheme(primary = Blue, secondary = Purple, background = Night,
                surface = Night, onPrimary = Night)) {
                Surface(Modifier.fillMaxSize()) { App() }
            }
        }
    }
}

@Composable
fun App() {
    val context = LocalContext.current
    val prefs = remember { context.getSharedPreferences("app", 0) }
    var tree by remember { mutableStateOf(prefs.getString("tree", null)) }
    var reload by remember { mutableIntStateOf(0) }
    var tracks by remember { mutableStateOf(emptyList<Track>()) }
    var loading by remember { mutableStateOf(false) }
    var tab by remember { mutableIntStateOf(0) }
    val clock = remember { mutableIntStateOf(0) }
    LaunchedEffect(Unit) { while (true) { delay(500); clock.intValue++ } }
    LaunchedEffect(tree, reload) {
        val saved = tree ?: return@LaunchedEffect
        loading = true
        tracks = withContext(Dispatchers.IO) {
            runCatching { scan(context, Uri.parse(saved)) }.getOrDefault(emptyList())
        }
        loading = false
    }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
        if (uri != null) {
            context.contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
            prefs.edit().putString("tree", uri.toString()).apply()
            tree = uri.toString()
            reload++
        }
    }
    Column(Modifier.safeDrawingPadding()) {
        TabRow(selectedTabIndex = tab) {
            listOf("Playlist", "Pemutar", "EQ", "Timer").forEachIndexed { i, title ->
                Tab(tab == i, { tab = i }, text = { Text(title, maxLines = 1) })
            }
        }
        Box(Modifier.weight(1f).padding(16.dp)) {
            when (tab) {
                0 -> Playlists(tracks, loading, { picker.launch(null) }, { reload++ }) { list, i ->
                    playList(list, i)
                    tab = 1
                }
                1 -> NowPlaying(clock)
                2 -> EqualizerTab()
                else -> TimerTab(clock)
            }
        }
    }
}

fun playList(list: List<Track>, index: Int) {
    val items = list.map {
        MediaItem.Builder().setUri(it.uri)
            .setMediaMetadata(MediaMetadata.Builder().setTitle(it.name).setArtist(it.folder).build())
            .build()
    }
    Audio.player.setMediaItems(items, index, 0L)
    Audio.player.prepare()
    Audio.player.play()
}

@Composable
fun Playlists(tracks: List<Track>, loading: Boolean, pick: () -> Unit, rescan: () -> Unit,
              play: (List<Track>, Int) -> Unit) {
    var open by remember { mutableStateOf<String?>(null) }
    BackHandler(open != null) { open = null }
    val groups = remember(tracks) {
        val map = linkedMapOf<String, List<Track>>()
        if (tracks.isNotEmpty()) {
            map["Semua Lagu"] = tracks
            tracks.groupBy { it.folder }.toSortedMap().forEach { (key, value) -> map[key] = value }
        }
        map
    }
    val list = open?.let { groups[it] }
    Column {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(pick) { Text("Pilih folder") }
            if (list == null) OutlinedButton(rescan) { Text("Pindai ulang") }
            else OutlinedButton({ open = null }) { Text("Kembali") }
        }
        if (loading) LinearProgressIndicator(Modifier.fillMaxWidth())
        else if (tracks.isEmpty()) Text("Belum ada lagu. Pilih folder berisi musik.")
        LazyColumn(Modifier.weight(1f)) {
            if (list == null) items(groups.keys.toList()) { name ->
                Entry(name, "${groups[name]?.size ?: 0} lagu") { open = name }
            } else itemsIndexed(list) { i, track ->
                Entry(track.name, track.folder) { play(list, i) }
            }
        }
    }
}

@Composable
fun Entry(title: String, sub: String, onClick: () -> Unit) {
    Column(Modifier.fillMaxWidth().clickable(onClick = onClick).padding(vertical = 12.dp)) {
        Text(title, maxLines = 1)
        Text(sub, color = Purple, fontSize = 13.sp)
    }
}

@Composable
fun Pick(text: String, on: Boolean, onClick: () -> Unit) {
    if (on) Button(onClick) { Text(text) } else OutlinedButton(onClick) { Text(text) }
}

fun time(ms: Long) = "%d:%02d".format(ms / 60000, ms / 1000 % 60)

@Composable
fun NowPlaying(clock: IntState) {
    clock.intValue
    val p = Audio.player
    val duration = p.duration.coerceAtLeast(0)
    val position = p.currentPosition.coerceIn(0, duration)
    val playing = p.isPlaying
    val title = p.mediaMetadata.title?.toString() ?: "Belum ada lagu"
    val folder = p.mediaMetadata.artist?.toString() ?: ""
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Box(Modifier.size(220.dp).background(Brush.linearGradient(listOf(Blue, Purple)), CircleShape))
        Text(title, style = MaterialTheme.typography.titleLarge, maxLines = 2)
        Text(folder, color = Purple)
        Slider(if (duration > 0) position.toFloat() / duration else 0f, { p.seekTo((it * duration).toLong()) })
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) {
            Text(time(position))
            Text(time(duration))
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton({ p.seekToPrevious() }) { Text("Sebelum") }
            Button({
                if (p.isPlaying) p.pause() else {
                    if (p.playbackState == Player.STATE_ENDED) p.seekTo(0, 0L)
                    p.prepare()
                    p.play()
                }
            }) { Text(if (playing) "Jeda" else "Putar") }
            OutlinedButton({ p.seekToNext() }) { Text("Lanjut") }
        }
        Row(Modifier.horizontalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) {
            listOf("Urut", "Sekali", "Loop 1", "Loop semua").forEach { m ->
                Pick(m, Audio.mode == m) { Audio.applyMode(m) }
            }
        }
        Pick("Acak", Audio.shuffle) {
            Audio.shuffle = !Audio.shuffle
            p.shuffleModeEnabled = Audio.shuffle
        }
    }
}

@Composable
fun EqualizerTab() {
    val eq = Audio.eq
    if (eq == null) {
        Text("HP ini tidak mendukung equalizer.")
        return
    }
    var version by remember { mutableIntStateOf(0) }
    var boost by remember { mutableFloatStateOf(Audio.bass?.roundedStrength?.toFloat() ?: 0f) }
    val range = eq.bandLevelRange
    Column(Modifier.verticalScroll(rememberScrollState())) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Switch(Audio.original, { Audio.useOriginal(it) })
            Text("  Suara asli (efek mati)")
        }
        Row(Modifier.horizontalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) {
            repeat(eq.numberOfPresets.toInt()) { i ->
                OutlinedButton({
                    eq.usePreset(i.toShort())
                    Audio.useOriginal(false)
                    version++
                }) { Text(eq.getPresetName(i.toShort())) }
            }
        }
        repeat(eq.numberOfBands.toInt()) { i ->
            val band = i.toShort()
            var level by remember(version) { mutableFloatStateOf(eq.getBandLevel(band).toFloat()) }
            Text("${eq.getCenterFreq(band) / 1000} Hz: ${(level / 100).toInt()} dB")
            Slider(level, {
                level = it
                eq.setBandLevel(band, it.toInt().toShort())
                Audio.useOriginal(false)
            }, valueRange = range[0].toFloat()..range[1].toFloat())
        }
        Text("Bass Boost ${(boost / 10).toInt()}%")
        Slider(boost, {
            boost = it
            runCatching { Audio.bass?.setStrength(it.toInt().toShort()) }
            Audio.useOriginal(false)
        }, valueRange = 0f..1000f)
    }
}

@Composable
fun TimerTab(clock: IntState) {
    clock.intValue
    var custom by remember { mutableFloatStateOf(45f) }
    val left = (Audio.stopAt - SystemClock.elapsedRealtime()).coerceAtLeast(0)
    Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        val status = when {
            Audio.afterSong -> "Berhenti setelah lagu ini"
            Audio.stopAt > 0 -> time(left)
            else -> "Timer mati"
        }
        Text(status, style = MaterialTheme.typography.headlineMedium, color = Blue)
        listOf(15, 30, 60).forEach { m ->
            OutlinedButton({ Audio.timer(m) }, Modifier.fillMaxWidth()) { Text("$m menit") }
        }
        OutlinedButton({ Audio.stopAfterSong() }, Modifier.fillMaxWidth()) { Text("Setelah lagu ini selesai") }
        Slider(custom, { custom = it }, valueRange = 1f..180f)
        Button({ Audio.timer(custom.toInt()) }, Modifier.fillMaxWidth()) { Text("Mulai ${custom.toInt()} menit") }
        TextButton({ Audio.timer(0) }) { Text("Matikan timer") }
    }
}
