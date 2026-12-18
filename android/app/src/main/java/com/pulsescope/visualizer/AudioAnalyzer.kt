package com.pulsescope.visualizer

import kotlin.math.ceil
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.floor
import kotlin.math.log10
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.sqrt

const val NUM_BANDS = 96
const val WAVEFORM_POINTS = 128
const val ANALYSIS_WINDOW = 4096
const val FFT_SIZE = 2048

/** One frame of audio information, computed from the newest audio window. */
class AudioFeatures {
    var rms = 0f
    var bass = 0f
    var mid = 0f
    var treble = 0f
    var energy = 0f
    var centroid = 0.5f
    var beat = false
    var beatStrength = 0f
    val spectrum = FloatArray(NUM_BANDS)
    val waveform = FloatArray(WAVEFORM_POINTS)

    fun clear() {
        rms = 0f
        bass = 0f
        mid = 0f
        treble = 0f
        energy = 0f
        centroid = 0.5f
        beat = false
        beatStrength = 0f
        spectrum.fill(0f)
        waveform.fill(0f)
    }
}

/**
 * Kotlin port of src/AudioAnalyzer.cpp: FFT, 96 log bands, bass/mid/treble,
 * spectral centroid, RMS, oscilloscope waveform and a simple kick detector.
 * The formulas match the desktop plugin so both versions react the same way.
 */
class AudioAnalyzer {
    private var sampleRate = 48000.0
    private val fftRe = FloatArray(FFT_SIZE)
    private val fftIm = FloatArray(FFT_SIZE)
    private val magnitudes = FloatArray(FFT_SIZE / 2 + 1)
    private var hann = FloatArray(FFT_SIZE)
    private var hannSum = 1f

    private val binStart = IntArray(NUM_BANDS)
    private val binCount = IntArray(NUM_BANDS)
    private val bandHz = FloatArray(NUM_BANDS)

    private var bassAverage = 0.22f
    private var timeSinceBeat = 1.0f

    init {
        prepare(48000.0)
    }

    fun prepare(newSampleRate: Double) {
        sampleRate = if (newSampleRate > 0.0) newSampleRate else 48000.0

        val window = FloatArray(FFT_SIZE)
        var sum = 0.0
        for (i in 0 until FFT_SIZE) {
            val w = 0.5 - 0.5 * cos(2.0 * Math.PI * i / (FFT_SIZE - 1))
            window[i] = w.toFloat()
            sum += w
        }
        hann = window
        hannSum = (if (sum > 0.0) sum else 1.0).toFloat()

        val minBandHz = 32.0
        val high = max(minBandHz * 2.0, min(18000.0, sampleRate * 0.46))
        val nyquistBin = FFT_SIZE / 2

        for (i in 0 until NUM_BANDS) {
            val f0 = minBandHz * (high / minBandHz).pow(i.toDouble() / NUM_BANDS)
            val f1 = minBandHz * (high / minBandHz).pow((i + 1).toDouble() / NUM_BANDS)

            var b0 = floor(f0 * FFT_SIZE / sampleRate).toInt()
            var b1 = ceil(f1 * FFT_SIZE / sampleRate).toInt()

            b0 = b0.coerceIn(1, nyquistBin)
            b1 = b1.coerceIn(b0 + 1, nyquistBin + 1)

            binStart[i] = b0
            binCount[i] = b1 - b0
            bandHz[i] = frequencyForBand(minBandHz, high, i)
        }

        reset()
    }

    fun reset() {
        bassAverage = 0.22f
        timeSinceBeat = 1.0f
    }

    fun analyze(samples: FloatArray, numSamples: Int, dtSeconds: Double, out: AudioFeatures) {
        out.clear()

        if (numSamples <= 0) return

        val dt = dtSeconds.toFloat().coerceIn(0.001f, 0.1f)
        val fftSamples = min(numSamples, FFT_SIZE)

        for (i in 0 until FFT_SIZE) fftRe[i] = 0f
        fftIm.fill(0f)

        val fftOffset = numSamples - fftSamples
        val windowOffset = FFT_SIZE - fftSamples

        for (i in 0 until fftSamples) {
            fftRe[i] = samples[fftOffset + i] * hann[windowOffset + i]
        }

        fft(fftRe, fftIm)

        for (i in 0..FFT_SIZE / 2) {
            val re = fftRe[i]
            val im = fftIm[i]
            magnitudes[i] = sqrt(re * re + im * im)
        }

        // The FFT above is unscaled. For a sine with amplitude A, |X[k]| is A/2 * sum(window).
        val magnitudeScale = 2.0f / hannSum

        val minBandHz = 32.0
        val high = max(minBandHz * 2.0, min(18000.0, sampleRate * 0.46))

        var weightedFrequency = 0.0
        var weightSum = 0.0

        for (i in 0 until NUM_BANDS) {
            var power = 0.0f
            val firstBin = binStart[i]
            val count = binCount[i]

            for (b in firstBin until firstBin + count) {
                val scaled = magnitudes[b] * magnitudeScale
                power += scaled * scaled
            }

            val magnitude = sqrt(power / count.toFloat())
            val db = gainToDecibels(magnitude, -100.0f)

            // Gentle high-frequency tilt so treble detail stays visible in the ring.
            val tiltDb = 4.0f * i / (NUM_BANDS - 1)
            val normalised = ((db + tiltDb + 62.0f) / 56.0f).coerceIn(0.0f, 1.0f)

            out.spectrum[i] = normalised.pow(1.35f)

            weightedFrequency += frequencyForBand(minBandHz, high, i).toDouble() * magnitude.toDouble()
            weightSum += magnitude.toDouble()
        }

        var bassSum = 0.0f
        var midSum = 0.0f
        var trebleSum = 0.0f
        var bassCount = 0
        var midCount = 0
        var trebleCount = 0

        for (i in 0 until NUM_BANDS) {
            val hz = bandHz[i]
            val level = out.spectrum[i]

            if (hz < 150.0f) {
                bassSum += level
                bassCount++
            } else if (hz < 2500.0f) {
                midSum += level
                midCount++
            } else {
                trebleSum += level
                trebleCount++
            }
        }

        out.bass = if (bassCount > 0) bassSum / bassCount else 0.0f
        out.mid = if (midCount > 0) midSum / midCount else 0.0f
        out.treble = if (trebleCount > 0) trebleSum / trebleCount else 0.0f
        out.energy = (0.52f * out.bass + 0.30f * out.mid + 0.18f * out.treble).coerceIn(0.0f, 1.0f)

        // Loudness.
        var sumSquares = 0.0
        val rmsSamples = min(numSamples, ANALYSIS_WINDOW)
        val rmsOffset = numSamples - rmsSamples

        for (i in 0 until rmsSamples) {
            val s = samples[rmsOffset + i].toDouble()
            sumSquares += s * s
        }

        val rms = sqrt(sumSquares / max(1, rmsSamples)).toFloat()
        out.rms = ((gainToDecibels(rms, -80.0f) + 60.0f) / 60.0f).coerceIn(0.0f, 1.0f)

        // Spectral centroid.
        if (weightSum > 0.0001) {
            val centroidHz = weightedFrequency / weightSum
            val minHz = 40.0
            val maxHz = 16000.0
            out.centroid = (Math.log(max(centroidHz, minHz) / minHz) / Math.log(maxHz / minHz)).toFloat().coerceIn(0.0f, 1.0f)
        }

        // Oscilloscope trace from the newest 2048 samples.
        val waveSamples = min(numSamples, FFT_SIZE)
        val waveOffset = numSamples - waveSamples

        for (i in 0 until WAVEFORM_POINTS) {
            val idx = if (waveSamples > 1) (i * (waveSamples - 1)) / (WAVEFORM_POINTS - 1) else 0
            val v = samples[waveOffset + idx] * 1.35f
            out.waveform[i] = v.coerceIn(-1.0f, 1.0f)
        }

        // Simple low-band onset detector.
        val level = out.bass
        val averageCoefficient = 1.0f - exp(-dt * 5.5f)
        bassAverage += (level - bassAverage) * averageCoefficient
        timeSinceBeat += dt

        val delta = level - bassAverage

        if (timeSinceBeat > 0.18f && level > 0.24f && delta > 0.05f && level > bassAverage * 1.22f) {
            out.beat = true
            out.beatStrength = (delta / 0.35f).coerceIn(0.0f, 1.0f)
            timeSinceBeat = 0.0f
        }
    }

    /** In-place iterative radix-2 forward FFT (unnormalised), used with real input. */
    private fun fft(re: FloatArray, im: FloatArray) {
        val n = re.size

        var j = 0
        for (i in 1 until n) {
            var bit = n shr 1
            while (j and bit != 0) {
                j = j xor bit
                bit = bit shr 1
            }
            j = j xor bit
            if (i < j) {
                val tr = re[i]; re[i] = re[j]; re[j] = tr
                val ti = im[i]; im[i] = im[j]; im[j] = ti
            }
        }

        var len = 2
        while (len <= n) {
            val angle = -2.0 * Math.PI / len
            val wRe = cos(angle).toFloat()
            val wIm = sin(angle).toFloat()

            var start = 0
            while (start < n) {
                var curRe = 1.0f
                var curIm = 0.0f
                val half = len shr 1

                for (k in 0 until half) {
                    val a = start + k
                    val b = a + half

                    val uRe = re[a]
                    val uIm = im[a]
                    val vRe = re[b] * curRe - im[b] * curIm
                    val vIm = re[b] * curIm + im[b] * curRe

                    re[a] = uRe + vRe
                    im[a] = uIm + vIm
                    re[b] = uRe - vRe
                    im[b] = uIm - vIm

                    val nextRe = curRe * wRe - curIm * wIm
                    curIm = curRe * wIm + curIm * wRe
                    curRe = nextRe
                }
                start += len
            }
            len = len shl 1
        }
    }

    private fun frequencyForBand(low: Double, high: Double, index: Int): Float {
        val t = (index + 0.5) / NUM_BANDS.toDouble()
        return (low * (high / low).pow(t)).toFloat()
    }

    private fun gainToDecibels(gain: Float, minusInfinityDb: Float): Float {
        val db = if (gain > 0.0f) 20.0f * log10(gain) else -Float.MAX_VALUE
        return max(minusInfinityDb, db)
    }
}
