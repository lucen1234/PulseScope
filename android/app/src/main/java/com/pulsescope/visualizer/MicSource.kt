package com.pulsescope.visualizer

import android.annotation.SuppressLint
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import kotlin.math.max

/** Captures the phone microphone (mono, 16-bit) and writes float samples into the ring buffer. */
class MicSource(private val ring: AudioRing) {
    @Volatile private var running = false
    private var thread: Thread? = null
    private var record: AudioRecord? = null

    var sampleRate = 48000
        private set

    @SuppressLint("MissingPermission")
    fun start(): Boolean {
        stop()

        val sources = intArrayOf(MediaRecorder.AudioSource.VOICE_RECOGNITION, MediaRecorder.AudioSource.MIC)

        for (source in sources) {
            for (rate in intArrayOf(48000, 44100)) {
                val minBuffer = AudioRecord.getMinBufferSize(rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)
                if (minBuffer <= 0) continue

                val rec = try {
                    AudioRecord(source, rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, max(minBuffer, 4096 * 2))
                } catch (t: Throwable) {
                    null
                } ?: continue

                if (rec.state != AudioRecord.STATE_INITIALIZED) {
                    runCatching { rec.release() }
                    continue
                }

                val started = try {
                    rec.startRecording()
                    rec.recordingState == AudioRecord.RECORDSTATE_RECORDING
                } catch (t: Throwable) {
                    false
                }

                if (!started) {
                    runCatching { rec.stop() }
                    runCatching { rec.release() }
                    continue
                }

                record = rec
                sampleRate = rate
                running = true
                thread = Thread({ readLoop(rec) }, "PulseScopeMic").also { it.start() }
                return true
            }
        }
        return false
    }

    private fun readLoop(rec: AudioRecord) {
        val buffer = ShortArray(1024)
        val floats = FloatArray(1024)
        try {
            while (running) {
                val n = rec.read(buffer, 0, buffer.size)
                if (n > 0) {
                    for (i in 0 until n) floats[i] = buffer[i] / 32768f
                    ring.write(floats, n)
                } else if (n < 0) {
                    break
                }
            }
        } catch (_: Throwable) {
            // Stopping the recorder ends read() with an exception on some devices.
        }
    }

    fun stop() {
        running = false
        val rec = record
        record = null
        if (rec != null) {
            runCatching { rec.stop() }
        }
        val t = thread
        thread = null
        if (t != null) {
            runCatching { t.join(500) }
        }
        if (rec != null) {
            runCatching { rec.release() }
        }
    }
}
