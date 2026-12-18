package com.pulsescope.visualizer

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.PI
import kotlin.math.sin

class AudioAnalyzerTest {
    private val sampleRate = 48000.0

    private fun sineSamples(freq: Double, amplitude: Double, count: Int = ANALYSIS_WINDOW): FloatArray =
        FloatArray(count) { i -> (amplitude * sin(2.0 * PI * freq * i / sampleRate)).toFloat() }

    @Test
    fun spectrumPeaksAtToneFrequency() {
        val analyzer = AudioAnalyzer()
        analyzer.prepare(sampleRate)
        val features = AudioFeatures()
        val samples = sineSamples(1000.0, 0.6)
        analyzer.analyze(samples, samples.size, 1.0 / 60.0, features)

        var maxIndex = 0
        for (i in 0 until NUM_BANDS) {
            if (features.spectrum[i] > features.spectrum[maxIndex]) maxIndex = i
        }
        assertTrue("Peak band was $maxIndex", maxIndex in 49..55)
        assertTrue("Spectrum peak too small: ${features.spectrum[maxIndex]}", features.spectrum[maxIndex] > 0.3f)
        assertTrue("Centroid should be near 1 kHz: ${features.centroid}", features.centroid in 0.25f..0.75f)
    }

    @Test
    fun bassToneTriggersBeatAndBassEnergy() {
        val analyzer = AudioAnalyzer()
        analyzer.prepare(sampleRate)
        val features = AudioFeatures()

        // Warm up with silence so the beat detector has a quiet baseline.
        val silence = FloatArray(ANALYSIS_WINDOW)
        repeat(30) { analyzer.analyze(silence, silence.size, 1.0 / 60.0, features) }
        assertFalse(features.beat)

        val bassTone = sineSamples(60.0, 0.9)
        var sawBeat = false
        for (frame in 0 until 10) {
            analyzer.analyze(bassTone, bassTone.size, 1.0 / 60.0, features)
            if (features.beat) sawBeat = true
        }
        assertTrue("60 Hz tone should trigger a beat", sawBeat)
        assertTrue("Bass should dominate: ${features.bass} vs ${features.treble}", features.bass > features.treble)
        assertTrue("Energy should be high: ${features.energy}", features.energy > 0.4f)
        assertEquals(1.0f, FloatArray(WAVEFORM_POINTS) { kotlin.math.abs(features.waveform[it]) }.max(), 0.0f)
    }

    @Test
    fun silenceProducesNoSignal() {
        val analyzer = AudioAnalyzer()
        analyzer.prepare(sampleRate)
        val features = AudioFeatures()
        val silence = FloatArray(ANALYSIS_WINDOW)
        analyzer.analyze(silence, silence.size, 1.0 / 60.0, features)

        assertEquals(0f, features.energy, 0.0001f)
        assertEquals(0f, features.bass, 0.0001f)
        assertFalse(features.beat)
        for (v in features.spectrum) assertEquals(0f, v, 0.0001f)
    }
}
