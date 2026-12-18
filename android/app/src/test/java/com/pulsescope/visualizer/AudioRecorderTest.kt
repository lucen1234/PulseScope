package com.pulsescope.visualizer

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AudioRecorderTest {
    @Test
    fun recordsSamplesUntilStopped() {
        val recorder = AudioRecorder()
        recorder.start(48000)
        assertTrue(recorder.isRecording)

        val chunk = FloatArray(1000) { it / 1000f }
        recorder.append(chunk, chunk.size)
        recorder.stop()

        // Samples after stop are ignored.
        recorder.append(chunk, chunk.size)

        assertFalse(recorder.isRecording)
        assertTrue(recorder.hasRecording)
        val audio = recorder.copyAudio()
        assertEquals(1000, audio.size)
        assertEquals(0.5f, audio[500], 0.0001f)
        assertEquals(20L, recorder.durationMs())
    }

    @Test
    fun stopsAtTheLimit() {
        val recorder = AudioRecorder(maxSeconds = 1)
        recorder.start(1000)
        val chunk = FloatArray(500) { 0.25f }

        recorder.append(chunk, chunk.size) // 500 frames
        assertTrue(recorder.isRecording)
        recorder.append(chunk, chunk.size) // 1000 frames -> limit
        assertFalse(recorder.isRecording)
        assertTrue(recorder.limitReached)

        recorder.append(chunk, chunk.size) // ignored after the limit
        assertEquals(1000, recorder.copyAudio().size)
        assertEquals(1000L, recorder.durationMs())
    }

    @Test
    fun newRecordingReplacesOldOne() {
        val recorder = AudioRecorder()
        recorder.start(48000)
        val chunk = FloatArray(100) { 1f }
        recorder.append(chunk, chunk.size)
        recorder.start(44100)
        assertEquals(0, recorder.copyAudio().size)
        assertFalse(recorder.hasRecording)

        recorder.append(chunk, chunk.size)
        recorder.stop()
        assertEquals(44100, recorder.sampleRate)
        assertEquals(100, recorder.copyAudio().size)
    }

    @Test
    fun ringFeedsAttachedRecorder() {
        val ring = AudioRing()
        val recorder = AudioRecorder()
        ring.recorder = recorder

        val input = floatArrayOf(0.1f, 0.2f, 0.3f)
        ring.write(input, input.size) // not recording -> ignored by recorder
        assertFalse(recorder.hasRecording)

        recorder.start(48000)
        ring.write(input, input.size)
        recorder.stop()
        assertEquals(3, recorder.copyAudio().size)
        assertEquals(0.3f, recorder.copyAudio()[2], 0.0001f)
    }
}
