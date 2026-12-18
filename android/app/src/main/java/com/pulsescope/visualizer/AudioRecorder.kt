package com.pulsescope.visualizer

/**
 * Records mono float samples while the user is capturing audio (microphone or
 * file playback). Up to [maxSeconds] seconds are kept in memory for the video
 * export, like the 2-minute recording limit in the VST3 plugin.
 */
class AudioRecorder(private val maxSeconds: Int = 120) {
    private val lock = Any()
    private var buffer = FloatArray(0)
    private var count = 0

    @Volatile
    var sampleRate = 48000
        private set

    @Volatile
    var isRecording = false
        private set

    @Volatile
    var limitReached = false
        private set

    val hasRecording: Boolean
        get() = synchronized(lock) { count > 0 }

    fun start(rate: Int) {
        synchronized(lock) {
            buffer = FloatArray(0)
            count = 0
            sampleRate = if (rate > 0) rate else 48000
            limitReached = false
            isRecording = true
        }
    }

    fun append(samples: FloatArray, numSamples: Int) {
        if (!isRecording) return
        synchronized(lock) {
            if (!isRecording) return
            val maxFrames = sampleRate * maxSeconds
            val n = minOf(numSamples, samples.size, maxFrames - count)
            if (n > 0) {
                val required = count + n
                if (required > buffer.size) {
                    var newSize = if (buffer.isEmpty()) 48000 * 8 else buffer.size * 2
                    while (newSize < required) newSize *= 2
                    buffer = buffer.copyOf(minOf(newSize, maxFrames))
                }
                System.arraycopy(samples, 0, buffer, count, n)
                count += n
            }
            if (count >= maxFrames) {
                isRecording = false
                limitReached = true
            }
        }
    }

    fun stop() {
        isRecording = false
    }

    fun durationMs(): Long = synchronized(lock) { count * 1000L / sampleRate }

    fun copyAudio(): FloatArray = synchronized(lock) { buffer.copyOf(count) }

    fun discard() {
        synchronized(lock) {
            isRecording = false
            count = 0
            buffer = FloatArray(0)
            limitReached = false
        }
    }
}
