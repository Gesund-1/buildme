package com.music.player

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.media.audiofx.BassBoost
import android.media.audiofx.Equalizer
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.compose.runtime.*
import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.media3.common.Player
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.session.MediaSession
import androidx.media3.session.MediaSessionService

object Audio {
    lateinit var player: ExoPlayer
    var eq: Equalizer? = null
    var bass: BassBoost? = null
    var mode by mutableStateOf("Urut")
    var shuffle by mutableStateOf(false)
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
        player = ExoPlayer.Builder(app)
            .setAudioAttributes(AudioAttributes.Builder().setUsage(C.USAGE_MEDIA)
                .setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(), true)
            .setHandleAudioBecomingNoisy(true)
            .setWakeMode(C.WAKE_MODE_LOCAL)
            .build()
        val id = app.getSystemService(AudioManager::class.java).generateAudioSessionId()
        player.setAudioSessionId(id)
        eq = runCatching { Equalizer(0, id) }.getOrNull()
        bass = runCatching { BassBoost(0, id) }.getOrNull()
        useOriginal(true)
        player.addListener(object : Player.Listener {
            override fun onPlayWhenReadyChanged(playWhenReady: Boolean, reason: Int) {
                if (reason == Player.PLAY_WHEN_READY_CHANGE_REASON_END_OF_MEDIA_ITEM && afterSong) {
                    afterSong = false
                    applyMode(mode)
                }
            }
        })
    }

    fun useOriginal(on: Boolean) {
        original = on
        runCatching { eq?.enabled = !on }
        runCatching { bass?.enabled = !on }
    }

    fun applyMode(value: String) {
        mode = value
        player.repeatMode = when (value) {
            "Loop 1" -> Player.REPEAT_MODE_ONE
            "Loop semua" -> Player.REPEAT_MODE_ALL
            else -> Player.REPEAT_MODE_OFF
        }
        player.setPauseAtEndOfMediaItems(value == "Sekali" || afterSong)
    }

    fun timer(minutes: Int) {
        handler.removeCallbacks(tick)
        player.volume = 1f
        stopAt = 0L
        afterSong = false
        applyMode(mode)
        if (minutes > 0) {
            stopAt = SystemClock.elapsedRealtime() + minutes * 60_000L
            handler.post(tick)
        }
    }

    fun stopAfterSong() {
        timer(0)
        afterSong = true
        applyMode(mode)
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

    override fun onTaskRemoved(rootIntent: Intent?) {
        if (!Audio.player.playWhenReady) stopSelf()
    }

    override fun onDestroy() {
        session?.release()
        session = null
        super.onDestroy()
    }
}
