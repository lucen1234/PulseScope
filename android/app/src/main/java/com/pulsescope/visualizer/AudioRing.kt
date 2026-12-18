package com.pulsescope.visualizer

/**
 * Lock-free single-writer / single-reader ring buffer that always keeps the
 * newest mono samples for the analyzer. Mirrors the live ring in PluginProcessor.
 */
class AudioRing(val capacity: Int = 1 shl 16) {
    private val mask = capacity - 1
    private val data = FloatArray(capacity)
    private var writePos: Long = 0L

    /** Only call when no writer is active. */
    fun reset() {
        data.fill(0f)
        writePos = 0L
    }

    fun write(samples: FloatArray, count: Int) {
        var pos = writePos
        val n = count.coerceAtMost(samples.size)
        for (i in 0 until n) {
            data[(pos + i).toInt() and mask] = samples[i]
        }
        pos += n
        writePos = pos
    }

    fun readLatest(dest: FloatArray, count: Int) {
        val end = writePos
        val start = end - count
        for (i in 0 until count) {
            val p = start + i
            dest[i] = if (p >= 0) data[p.toInt() and mask] else 0f
        }
    }
}
