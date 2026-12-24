package com.music.player

import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.media.audiofx.BassBoost
import android.media.audiofx.Equalizer
import android.media.audiofx.LoudnessEnhancer
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.compose.runtime.*
import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.media3.common.Player
import androidx.media3.exoplayer.DefaultRenderersFactory
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.exoplayer.audio.AudioSink
import androidx.media3.exoplayer.audio.DefaultAudioSink
import androidx.media3.exoplayer.audio.TeeAudioProcessor
import androidx.media3.exoplayer.source.ShuffleOrder
import androidx.media3.session.MediaSession
import androidx.media3.session.MediaSessionService

object Audio {
    lateinit var player: ExoPlayer
    var eq: Equalizer? = null
    var bass: BassBoost? = null
    private var loud: LoudnessEnhancer? = null
    var bassLevel by mutableFloatStateOf(0f)
    var boost by mutableFloatStateOf(0f)
    var preset by mutableStateOf("Custom")
    var mode by mutableStateOf("Urut")
    var original by mutableStateOf(true)
    var stopAt by mutableLongStateOf(0L)
    var afterSong by mutableStateOf(false)
    private val handler = Handler(Looper.getMainLooper())
    private val tick = object : Runnable {
        override fun run() {
            val left = stopAt - SystemClock.elapsedRealtime()
            if (left <= 0) {
                player.pause()
                player.volume = 1f
                stopAt = 0L
            } else {
                player.volume = (left / 10000f).coerceAtMost(1f)
                handler.postDelayed(this, 500)
            }
        }
    }

    fun init(context: Context) {
        if (::player.isInitialized) return
        val app = context.applicationContext
        val renderers = object : DefaultRenderersFactory(app) {
            override fun buildAudioSink(context: Context, enableFloatOutput: Boolean,
                                        enableAudioTrackPlaybackParams: Boolean): AudioSink =
                DefaultAudioSink.Builder(context)
                    .setAudioProcessors(arrayOf(TeeAudioProcessor(Meter)))
                    .build()
        }
        player = ExoPlayer.Builder(app, renderers)
            .setAudioAttributes(AudioAttributes.Builder().setUsage(C.USAGE_MEDIA)
                .setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(), true)
            .setHandleAudioBecomingNoisy(true)
            .setWakeMode(C.WAKE_MODE_LOCAL)
            .build()
        val id = app.getSystemService(AudioManager::class.java).generateAudioSessionId()
        player.setAudioSessionId(id)
        eq = runCatching { Equalizer(0, id) }.getOrNull()
        bass = runCatching { BassBoost(0, id) }.getOrNull()
        loud = runCatching { LoudnessEnhancer(id) }.getOrNull()
        load(app)
        useOriginal(true)
        player.addListener(object : Player.Listener {
            override fun onIsPlayingChanged(isPlaying: Boolean) {
                Meter.setRunning(isPlaying)
            }

            override fun onPlayWhenReadyChanged(playWhenReady: Boolean, reason: Int) {
                if (reason == Player.PLAY_WHEN_READY_CHANGE_REASON_END_OF_MEDIA_ITEM && afterSong) {
                    afterSong = false
                    player.setPauseAtEndOfMediaItems(false)
                }
            }
        })
    }

    fun useOriginal(on: Boolean) {
        original = on
        runCatching { eq?.enabled = !on }
        runCatching { bass?.enabled = !on }
        runCatching { loud?.enabled = !on }
    }

    fun changeBass(value: Float) {
        bassLevel = value
        runCatching { bass?.setStrength((value * 1000).toInt().toShort()) }
        useOriginal(false)
    }

    // Volume Boost maksimal +10 dB (1000 mB).
    fun changeBoost(value: Float) {
        boost = value
        runCatching { loud?.setTargetGain((value * 1000).toInt()) }
        useOriginal(false)
    }

    fun save(context: Context) {
        val e = eq ?: return
        val levels = (0 until e.numberOfBands.toInt()).joinToString(",") { e.getBandLevel(it.toShort()).toString() }
        context.getSharedPreferences("app", 0).edit().putString("eq", levels)
            .putFloat("bass", bassLevel).putFloat("boost", boost).apply()
        preset = "Custom"
    }

    fun load(context: Context) {
        val prefs = context.getSharedPreferences("app", 0)
        val levels = prefs.getString("eq", null) ?: return
        levels.split(",").forEachIndexed { i, level ->
            runCatching { eq?.setBandLevel(i.toShort(), level.toShort()) }
        }
        bassLevel = prefs.getFloat("bass", 0f)
        boost = prefs.getFloat("boost", 0f)
        runCatching { bass?.setStrength((bassLevel * 1000).toInt().toShort()) }
        runCatching { loud?.setTargetGain((boost * 1000).toInt()) }
    }

    fun nextMode() {
        mode = when (mode) {
            "Urut" -> "Acak"
            "Acak" -> "Ulang"
            else -> "Urut"
        }
        player.repeatMode = if (mode == "Ulang") Player.REPEAT_MODE_ONE else Player.REPEAT_MODE_OFF
        player.shuffleModeEnabled = mode == "Acak"
        if (mode == "Acak") reshuffle()
    }

    /** Urutan acak baru yang dimulai dari lagu sekarang, supaya tiap lagu diputar sekali. */
    fun reshuffle() {
        val count = player.mediaItemCount
        if (count == 0) return
        val current = player.currentMediaItemIndex
        val order = intArrayOf(current) + (0 until count).filter { it != current }.shuffled().toIntArray()
        player.setShuffleOrder(ShuffleOrder.DefaultShuffleOrder(order, System.nanoTime()))
    }

    fun timer(minutes: Int) {
        handler.removeCallbacks(tick)
        player.volume = 1f
        stopAt = 0L
        afterSong = false
        player.setPauseAtEndOfMediaItems(false)
        if (minutes > 0) {
            stopAt = SystemClock.elapsedRealtime() + minutes * 60_000L
            handler.post(tick)
        }
    }

    fun stopAfterSong() {
        timer(0)
        afterSong = true
        player.setPauseAtEndOfMediaItems(true)
    }
}

class PlayerService : MediaSessionService() {
    private var session: MediaSession? = null

    override fun onCreate() {
        super.onCreate()
        Audio.init(this)
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        session = MediaSession.Builder(this, Audio.player).setSessionActivity(open).build().also { addSession(it) }
    }

    override fun onGetSession(controllerInfo: MediaSession.ControllerInfo): MediaSession? = session

    private fun closeSession() {
        session?.let {
            removeSession(it)
            it.release()
        }
        session = null
    }

    // App dihapus dari recent: hentikan lagu dan hilangkan notifikasi.
    override fun onTaskRemoved(rootIntent: Intent?) {
        Audio.timer(0)
        closeSession()
        Audio.player.stop()
        Audio.player.clearMediaItems()
        stopForeground(STOP_FOREGROUND_REMOVE)
        getSystemService(NotificationManager::class.java).cancelAll()
        stopSelf()
    }

    override fun onDestroy() {
        closeSession()
        super.onDestroy()
    }
}
