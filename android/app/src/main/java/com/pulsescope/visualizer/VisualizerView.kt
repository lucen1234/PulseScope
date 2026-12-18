package com.pulsescope.visualizer

import android.content.Context
import android.graphics.Canvas
import android.view.View

/**
 * Full-screen view that runs the analyzer and the visual engine at display
 * refresh rate using the shared AudioRing.
 */
class VisualizerView(context: Context, private val ring: AudioRing) : View(context) {
    private val analyzer = AudioAnalyzer()
    private val engine = VisualEngine()
    private val features = AudioFeatures()
    private val window = FloatArray(ANALYSIS_WINDOW)

    private var lastFrameNs = 0L
    private var running = false

    /** Height of the control panel so the reactor stays centred in the free area. */
    var bottomInsetPx = 0f
    var topInsetPx = 0f

    /** Called after every drawn frame on the UI thread (used for live recording status). */
    var onFrame: (() -> Unit)? = null

    fun start() {
        if (!running) {
            running = true
            lastFrameNs = 0L
            postInvalidateOnAnimation()
        }
    }

    fun stop() {
        running = false
    }

    fun prepareAudio(sampleRate: Int) {
        analyzer.prepare(sampleRate.toDouble())
        engine.reset()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)

        val now = System.nanoTime()
        val dt = if (lastFrameNs == 0L) 1.0 / 60.0 else ((now - lastFrameNs) / 1_000_000_000.0).coerceIn(0.001, 0.08)
        lastFrameNs = now

        ring.readLatest(window, ANALYSIS_WINDOW)
        analyzer.analyze(window, ANALYSIS_WINDOW, dt, features)
        engine.update(features, dt)

        val usableHeight = (height - topInsetPx - bottomInsetPx).coerceAtLeast(1f)
        val centerY = topInsetPx + usableHeight * 0.5f
        engine.render(canvas, width, height, centerY)

        onFrame?.invoke()

        if (running) postInvalidateOnAnimation()
    }

    override fun onDetachedFromWindow() {
        running = false
        super.onDetachedFromWindow()
    }
}
