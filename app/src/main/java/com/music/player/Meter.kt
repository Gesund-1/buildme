package com.music.player

import android.os.SystemClock
import androidx.media3.common.C
import androidx.media3.exoplayer.audio.TeeAudioProcessor
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.log10
import kotlin.math.sqrt

/** Level suara untuk sound bar, dibaca langsung dari audio lagu (tanpa izin mikrofon). */
object Meter : TeeAudioProcessor.AudioBufferSink {
    private class Level(val due: Long, val low: Float, val high: Float)
    private val queue = ArrayDeque<Level>()
    private var channels = 2
    private var window = 2205
    private var pcm16 = true
    private var count = 0
    private var filter = 0f
    private var lowSum = 0f
    private var highSum = 0f
    private var lastDue = 0L
    private var played = 0L
    private var since = 0L
    private var running = false
    private var last: Level? = null

    private fun clock() = played + if (running) SystemClock.elapsedRealtime() - since else 0L

    @Synchronized fun setRunning(on: Boolean) {
        played = clock()
        since = SystemClock.elapsedRealtime()
        running = on
    }

    @Synchronized override fun flush(sampleRateHz: Int, channelCount: Int, encoding: Int) {
        channels = channelCount.coerceAtLeast(1)
        window = (sampleRateHz / 20).coerceAtLeast(1)
        pcm16 = encoding == C.ENCODING_PCM_16BIT
        queue.clear()
        last = null
        lastDue = 0L
        count = 0
        lowSum = 0f
        highSum = 0f
    }

    private fun scale(sum: Float): Float =
        ((20f * log10(sqrt(sum / window) + 0.000001f) + 42f) / 36f).coerceIn(0f, 1f)

    @Synchronized override fun handleBuffer(buffer: ByteBuffer) {
        if (!pcm16) return
        val data = buffer.order(ByteOrder.nativeOrder()).asShortBuffer()
        while (data.remaining() >= channels) {
            var sample = 0f
            repeat(channels) { sample += data.get().toFloat() }
            sample /= channels * 32768f
            filter += (sample - filter) * 0.03f
            lowSum += filter * filter
            highSum += (sample - filter) * (sample - filter)
            count++
            if (count >= window) {
                lastDue = maxOf(lastDue + 50L, clock())
                queue.addLast(Level(lastDue, scale(lowSum), scale(highSum)))
                if (queue.size > 100) queue.removeFirst()
                count = 0
                lowSum = 0f
                highSum = 0f
            }
        }
    }

    @Synchronized fun levels(): Pair<Float, Float> {
        val now = clock()
        while (queue.isNotEmpty() && queue.first().due <= now) last = queue.removeFirst()
        val level = last
        return if (running && level != null) level.low to level.high else 0f to 0f
    }
}
