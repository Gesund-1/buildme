package com.music.player

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.SystemClock
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.drag
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.Player
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import kotlin.math.cos
import kotlin.math.sin

private val Ink = Color(0xFFF5F2FF)
private val Purple = Color(0xFFC77DFF)
private val Blue = Color(0xFF4CC9F0)
private val Pink = Color(0xFFFF5D9E)
private val Pale = Color(0x33FFFFFF)
private val Card = Color(0xFF2A2064)
private val Night = Color(0xFF12102E)
private val Backdrop = Brush.verticalGradient(listOf(Color(0xFF1B1464), Color(0xFF45207A), Night))
private val Accent = Brush.linearGradient(listOf(Blue, Purple, Pink))
private const val ALL = "Semua Music"

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val bars = SystemBarStyle.dark(android.graphics.Color.TRANSPARENT)
        enableEdgeToEdge(bars, bars)
        Audio.init(this)
        setContent {
            MaterialTheme(darkColorScheme(primary = Purple, secondary = Blue, background = Night,
                surface = Card, onPrimary = Night, onSurface = Ink, onBackground = Ink,
                surfaceContainer = Card, surfaceContainerHigh = Card)) {
                Surface(Modifier.fillMaxSize(), color = Night, contentColor = Ink) {
                    Box(Modifier.fillMaxSize().background(Backdrop)) { App() }
                }
            }
        }
    }

    override fun onStart() {
        super.onStart()
        startService(Intent(this, PlayerService::class.java))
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
    var equalizer by rememberSaveable { mutableStateOf(false) }
    var selected by rememberSaveable { mutableStateOf(ALL) }
    BackHandler(equalizer) { equalizer = false }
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
            selected = ALL
            reload++
        }
    }
    Column(Modifier.safeDrawingPadding()) {
        TopBar(equalizer) { equalizer = !equalizer }
        HorizontalDivider(thickness = 1.dp, color = Pale)
        if (equalizer) EqualizerPage()
        else Home(tracks, loading, selected, { selected = it }, { picker.launch(null) })
    }
}

@Composable
fun TopBar(equalizer: Boolean, toggle: () -> Unit) {
    Row(Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically) {
        Image(painterResource(R.drawable.ic_launcher), null, Modifier.size(40.dp).clip(RoundedCornerShape(4.dp)))
        Text("MyMusic", Modifier.weight(1f).padding(start = 14.dp), fontSize = 24.sp)
        val shape = RoundedCornerShape(8.dp)
        Canvas(Modifier.size(42.dp).clip(shape).background(Accent).clickable(onClick = toggle)) {
            val w = size.width
            val line = 2.dp.toPx()
            if (equalizer) {
                val roof = Path().apply {
                    moveTo(w * .2f, w * .5f)
                    lineTo(w * .5f, w * .22f)
                    lineTo(w * .8f, w * .5f)
                }
                drawPath(roof, Ink, style = Stroke(line))
                drawRect(Ink, Offset(w * .3f, w * .48f), Size(w * .4f, w * .3f), style = Stroke(line))
            } else {
                listOf(.62f, .4f, .55f).forEachIndexed { i, x ->
                    val y = w * (i + 1) / 4
                    drawLine(Ink, Offset(w * .2f, y), Offset(w * .8f, y), line)
                    drawLine(Ink, Offset(w * x, y - line * 2), Offset(w * x, y + line * 2), line * 1.5f)
                }
            }
        }
    }
}

fun time(ms: Long) = "%02d.%02d".format(ms / 60000, ms / 1000 % 60)

fun playList(list: List<Track>, index: Int) {
    val items = list.map {
        MediaItem.Builder().setMediaId(it.uri.toString()).setUri(it.uri)
            .setMediaMetadata(MediaMetadata.Builder().setTitle(it.name)
                .setArtist(it.folder.ifEmpty { "MyMusic" }).build())
            .build()
    }
    Audio.player.setMediaItems(items, index, 0L)
    if (Audio.mode == "Acak") Audio.reshuffle()
    Audio.player.prepare()
    Audio.player.play()
}

fun togglePlay(list: List<Track>) {
    val p = Audio.player
    if (p.mediaItemCount == 0) {
        if (list.isNotEmpty()) playList(list, if (Audio.mode == "Acak") list.indices.random() else 0)
    } else if (p.isPlaying) {
        p.pause()
    } else {
        if (p.playbackState == Player.STATE_ENDED) {
            p.seekToDefaultPosition(p.currentTimeline.getFirstWindowIndex(p.shuffleModeEnabled))
        }
        p.prepare()
        p.play()
    }
}

@Composable
fun Home(tracks: List<Track>, loading: Boolean, selected: String, select: (String) -> Unit, pick: () -> Unit) {
    val p = Audio.player
    var tick by remember { mutableIntStateOf(0) }
    var timerOpen by remember { mutableStateOf(false) }
    var menu by remember { mutableStateOf(false) }
    DisposableEffect(Unit) {
        val listener = object : Player.Listener {
            override fun onEvents(player: Player, events: Player.Events) {
                tick++
            }
        }
        p.addListener(listener)
        onDispose { p.removeListener(listener) }
    }
    LaunchedEffect(Unit) {
        while (true) {
            delay(500)
            tick++
        }
    }
    tick // baca state agar layar diperbarui
    val folders = remember(tracks) { tracks.map { it.folder }.filter { it.isNotEmpty() }.distinct().sorted() }
    val shown = remember(tracks, selected) {
        if (tracks.any { it.folder == selected }) tracks.filter { it.folder == selected } else tracks
    }
    val duration = p.duration.coerceAtLeast(0L)
    val position = p.currentPosition.coerceIn(0L, duration)
    val title = p.mediaMetadata.title?.toString() ?: "Pilih lagu"
    val current = p.currentMediaItem?.mediaId
    val playing = p.isPlaying
    val timerText = when {
        Audio.afterSong -> "1 lagu"
        Audio.stopAt > 0 -> time((Audio.stopAt - SystemClock.elapsedRealtime()).coerceAtLeast(0L))
        else -> "Timer"
    }
    Column(Modifier.fillMaxSize()) {
        Disc(title, Modifier.fillMaxWidth().weight(1.15f))
        Column(Modifier.padding(horizontal = 28.dp)) {
            Bar(if (duration > 0) position.toFloat() / duration else 0f, false,
                Modifier.fillMaxWidth().height(28.dp)) { p.seekTo((it * duration).toLong()) }
            Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) {
                Text(time(position), fontSize = 12.sp)
                Text(time(duration), fontSize = 12.sp)
            }
        }
        Row(Modifier.fillMaxWidth().padding(horizontal = 8.dp), Arrangement.SpaceEvenly, Alignment.CenterVertically) {
            val shape = RoundedCornerShape(8.dp)
            Column(Modifier.width(68.dp).clip(shape).background(Card).border(1.dp, Purple, shape)
                .clickable { timerOpen = true }.padding(vertical = 4.dp),
                horizontalAlignment = Alignment.CenterHorizontally) {
                Canvas(Modifier.size(16.dp)) {
                    val line = 1.5.dp.toPx()
                    drawCircle(Ink, style = Stroke(line))
                    drawLine(Ink, center, Offset(center.x, size.height * .2f), line)
                    drawLine(Ink, center, Offset(size.width * .75f, center.y), line)
                }
                Text(timerText, fontSize = 11.sp)
            }
            Round(44.dp, { p.seekToPrevious() }) { scale(-1f, 1f) { skipIcon() } }
            Round(68.dp, { togglePlay(shown) }, Accent) { if (playing) pauseIcon() else triangle(.4f, .72f) }
            Round(44.dp, { p.seekToNext() }) { skipIcon() }
            Chip(Audio.mode, Modifier.width(68.dp)) { Audio.nextMode() }
        }
        val box = RoundedCornerShape(10.dp)
        Column(Modifier.weight(.85f).fillMaxWidth().padding(12.dp).clip(box).background(Card).border(1.dp, Pale, box).padding(10.dp)) {
            Text("Daftar putar", fontSize = 12.sp)
            Row(Modifier.padding(vertical = 6.dp), Arrangement.spacedBy(8.dp), Alignment.CenterVertically) {
                Text("Playlist", fontSize = 13.sp)
                Box(Modifier.weight(1f)) {
                    Chip("$selected  ▾", Modifier.fillMaxWidth()) { menu = true }
                    DropdownMenu(menu, { menu = false }) {
                        (listOf(ALL) + folders).forEach { name ->
                            DropdownMenuItem(text = { Text(name) }, onClick = {
                                select(name)
                                menu = false
                            })
                        }
                    }
                }
                Chip("+ Folder Audio", onClick = pick)
            }
            if (loading) LinearProgressIndicator(Modifier.fillMaxWidth())
            else if (tracks.isEmpty()) Text("Belum ada lagu. Tekan + Folder Audio.", fontSize = 13.sp)
            LazyColumn(Modifier.weight(1f)) {
                itemsIndexed(shown) { i, track ->
                    Text("•  ${track.name}",
                        Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp))
                            .background(if (track.uri.toString() == current) Pale else Color.Transparent)
                            .clickable { playList(shown, i) }.padding(8.dp),
                        color = if (track.uri.toString() == current) Blue else Ink,
                        fontSize = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
        }
    }
    if (timerOpen) TimerDialog { timerOpen = false }
}

@Composable
fun Chip(text: String, modifier: Modifier = Modifier, onClick: () -> Unit) {
    val shape = RoundedCornerShape(8.dp)
    Text(text, modifier.clip(shape).background(Card).border(1.dp, Purple, shape).clickable(onClick = onClick)
        .padding(horizontal = 8.dp, vertical = 10.dp),
        fontSize = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center)
}

@Composable
fun Round(diameter: Dp, onClick: () -> Unit, fill: Brush = SolidColor(Card), icon: DrawScope.() -> Unit) {
    Canvas(Modifier.size(diameter).clip(CircleShape).background(fill).border(1.dp, Pale, CircleShape)
        .clickable(onClick = onClick), icon)
}

private fun DrawScope.triangle(left: Float, right: Float) {
    val path = Path().apply {
        moveTo(size.width * left, size.height * .3f)
        lineTo(size.width * right, size.height * .5f)
        lineTo(size.width * left, size.height * .7f)
        close()
    }
    drawPath(path, Ink)
}

private fun DrawScope.skipIcon() {
    triangle(.32f, .66f)
    drawLine(Ink, Offset(size.width * .72f, size.height * .3f), Offset(size.width * .72f, size.height * .7f), 2.dp.toPx())
}

private fun DrawScope.pauseIcon() {
    listOf(.4f, .6f).forEach {
        drawLine(Ink, Offset(size.width * it, size.height * .32f), Offset(size.width * it, size.height * .68f), 6.dp.toPx())
    }
}

/** Judul melengkung, sound bar kiri-kanan, dan CD berputar. */
@Composable
fun Disc(title: String, modifier: Modifier) {
    var angle by remember { mutableFloatStateOf(0f) }
    var scroll by remember { mutableFloatStateOf(0f) }
    var low by remember { mutableFloatStateOf(0f) }
    var high by remember { mutableFloatStateOf(0f) }
    val paint = remember { android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG) }
    LaunchedEffect(title) { scroll = 0f }
    LaunchedEffect(Unit) {
        var last = 0L
        while (true) {
            withFrameMillis { now ->
                if (now - last >= 33L) {
                    val step = (now - last).coerceAtMost(50L)
                    last = now
                    if (Audio.player.isPlaying) angle = (angle + step * 0.12f) % 360f
                    scroll += step * 0.04f
                    val (l, h) = Meter.levels()
                    low = maxOf(l, low * 0.82f)
                    high = maxOf(h, high * 0.82f)
                }
            }
        }
    }
    Canvas(modifier) {
        val textSize = 20.dp.toPx()
        val gap = 14.dp.toPx()
        val r = minOf(size.width * 0.35f, (size.height - gap - textSize * 2) / 2).coerceAtLeast(1f)
        val c = Offset(center.x, (size.height + gap + textSize) / 2)

        val barWidth = size.width * 0.055f
        val barHeight = r * 1.5f
        val margin = size.width * 0.04f
        val segments = 16
        listOf(margin to low, size.width - margin - barWidth to high).forEach { (x, level) ->
            val h = barHeight / segments
            repeat(segments) { i ->
                val color = when {
                    i >= level * segments -> Pale
                    i < 8 -> lerp(Blue, Purple, i / 8f)
                    else -> lerp(Purple, Pink, (i - 8) / 8f)
                }
                drawRect(color, Offset(x, c.y + barHeight / 2 - (i + 1) * h), Size(barWidth, h * 0.7f))
            }
        }

        drawCircle(Pale, r, c)
        drawCircle(Accent, r, c, style = Stroke(5.dp.toPx()))
        val d = r * 0.56f
        rotate(angle, c) {
            drawCircle(Color.Black, d, c)
            listOf(.8f, .63f, .47f).forEach {
                drawCircle(Color.White, d * it, c, style = Stroke(1.dp.toPx()))
            }
            listOf(-70f, 110f).forEach {
                drawArc(Color.White.copy(alpha = 0.3f), it, 35f, false,
                    c - Offset(d * .65f, d * .65f), Size(d * 1.3f, d * 1.3f), style = Stroke(d * .55f))
            }
            drawCircle(Color(0xFFFFF200), d * .33f, c)
            drawCircle(Color(0xFFFFA500), d * .13f, c)
            drawCircle(Color.Black, d * .04f, Offset(c.x, c.y - d * .23f))
        }

        paint.textSize = textSize
        paint.color = Ink.toArgb()
        paint.isFakeBoldText = true
        paint.textAlign = android.graphics.Paint.Align.CENTER
        val radius = r + gap
        val sweep = 1.92f // sekitar 110 derajat
        val length = radius * sweep
        val letters = mutableListOf<String>()
        var index = 0
        while (index < title.length) {
            val n = Character.charCount(title.codePointAt(index))
            letters.add(title.substring(index, index + n))
            index += n
        }
        val widths = letters.map { paint.measureText(it) }
        val total = widths.sum()
        val long = total > length
        val cycle = total + textSize * 3
        val begin = if (long) -(scroll.dp.toPx() % cycle) else (length - total) / 2
        drawIntoCanvas { canvas ->
            val native = canvas.nativeCanvas
            repeat(if (long) 2 else 1) { copy ->
                var along = begin + copy * cycle
                letters.forEachIndexed { i, letter ->
                    val middle = along + widths[i] / 2
                    if (middle >= 0f && middle <= length) {
                        val a = -Math.PI / 2 - sweep / 2 + middle / radius
                        val x = c.x + radius * cos(a).toFloat()
                        val y = c.y + radius * sin(a).toFloat()
                        native.save()
                        native.rotate(Math.toDegrees(a).toFloat() + 90f, x, y)
                        native.drawText(letter, x, y, paint)
                        native.restore()
                    }
                    along += widths[i]
                }
            }
        }
    }
}

@Composable
fun Bar(value: Float, vertical: Boolean, modifier: Modifier, onChange: (Float) -> Unit) {
    val change by rememberUpdatedState(onChange)
    Canvas(modifier.pointerInput(vertical) {
        awaitEachGesture {
            fun at(p: Offset) =
                (if (vertical) 1f - p.y / size.height else p.x / size.width).coerceIn(0f, 1f)
            val down = awaitFirstDown()
            down.consume()
            change(at(down.position))
            drag(down.id) {
                it.consume()
                change(at(it.position))
            }
        }
    }) {
        val start = if (vertical) Offset(center.x, size.height) else Offset(0f, center.y)
        val end = if (vertical) Offset(center.x, 0f) else Offset(size.width, center.y)
        val dot = start + (end - start) * value.coerceIn(0f, 1f)
        drawLine(Pale, start, end, 4.dp.toPx(), StrokeCap.Round)
        drawLine(Purple, start, dot, 4.dp.toPx(), StrokeCap.Round)
        drawCircle(Purple, 8.dp.toPx(), dot)
    }
}

@Composable
fun TimerDialog(close: () -> Unit) {
    var custom by remember { mutableFloatStateOf(0.25f) }
    val minutes = 1 + (custom * 179).toInt()
    AlertDialog(
        onDismissRequest = close,
        title = { Text("Timer stop") },
        text = {
            Column {
                listOf(15, 30, 60).forEach { m ->
                    TextButton({ Audio.timer(m); close() }) { Text("$m menit") }
                }
                TextButton({ Audio.stopAfterSong(); close() }) { Text("Setelah lagu ini selesai") }
                Bar(custom, false, Modifier.fillMaxWidth().height(36.dp)) { custom = it }
            }
        },
        confirmButton = { TextButton({ Audio.timer(minutes); close() }) { Text("Mulai $minutes menit") } },
        dismissButton = { TextButton({ Audio.timer(0); close() }) { Text("Matikan timer") } }
    )
}

@Composable
fun EqualizerPage() {
    val eq = Audio.eq
    if (eq == null) {
        Text("HP ini tidak mendukung equalizer.", Modifier.padding(16.dp))
        return
    }
    var version by remember { mutableIntStateOf(0) }
    var boost by remember { mutableFloatStateOf((Audio.bass?.roundedStrength?.toFloat() ?: 0f) / 1000f) }
    val min = eq.bandLevelRange[0].toFloat()
    val max = eq.bandLevelRange[1].toFloat()
    Column(Modifier.fillMaxSize().padding(16.dp)) {
        Row(Modifier.fillMaxWidth(), Arrangement.End, Alignment.CenterVertically) {
            Text(if (Audio.original) "Equalizer OFF  " else "Equalizer ON  ", fontSize = 13.sp)
            Switch(!Audio.original, { Audio.useOriginal(!it) })
        }
        Row(Modifier.horizontalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) {
            repeat(eq.numberOfPresets.toInt()) { i ->
                Chip(eq.getPresetName(i.toShort())) {
                    eq.usePreset(i.toShort())
                    Audio.useOriginal(false)
                    version++
                }
            }
        }
        Row(Modifier.fillMaxWidth().weight(1f).padding(vertical = 16.dp), Arrangement.SpaceEvenly) {
            repeat(eq.numberOfBands.toInt()) { i ->
                val band = i.toShort()
                var level by remember(version) { mutableFloatStateOf(eq.getBandLevel(band).toFloat()) }
                val hz = eq.getCenterFreq(band) / 1000
                Column(Modifier.fillMaxHeight(), horizontalAlignment = Alignment.CenterHorizontally) {
                    Text("${(level / 100).toInt()} dB", fontSize = 12.sp)
                    Bar((level - min) / (max - min), true, Modifier.width(44.dp).weight(1f).padding(vertical = 10.dp)) {
                        level = min + it * (max - min)
                        eq.setBandLevel(band, level.toInt().toShort())
                        Audio.useOriginal(false)
                    }
                    Text(if (hz >= 1000) "${hz / 1000}k" else "$hz", fontSize = 12.sp)
                }
            }
        }
        Text("Bass Boost ${(boost * 100).toInt()}%", fontSize = 13.sp)
        Bar(boost, false, Modifier.fillMaxWidth().height(40.dp)) {
            boost = it
            runCatching { Audio.bass?.setStrength((it * 1000).toInt().toShort()) }
            Audio.useOriginal(false)
        }
    }
}
