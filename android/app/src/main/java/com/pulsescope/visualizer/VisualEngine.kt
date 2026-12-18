package com.pulsescope.visualizer

import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.RectF
import android.graphics.Shader
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.sqrt
import kotlin.random.Random

/**
 * Android port of src/VisualEngine.cpp ("neon reactor").
 * Same scene, colours, motion and beat effects as the VST3 plugin, drawn with
 * the hardware accelerated Android canvas. Virtual scene size is 1600 x 900.
 */
class VisualEngine {
    private class Star {
        var x = 0f; var y = 0f; var size = 1f; var depth = 0.5f
        var phase = 0f; var twinkleSpeed = 1f; var hue = 0.55f
    }

    private class Ring {
        var radius = 0f; var velocity = 0f; var age = 0f; var life = 1f
        var strength = 0.5f; var hue = 0.55f
    }

    private class Spark {
        var angle = 0f; var radius = 0f; var velocity = 0f; var age = 0f
        var life = 1f; var spin = 0f; var size = 2f; var hue = 0.55f
    }

    private class Smoothed {
        val spectrum = FloatArray(NUM_BANDS)
        val peaks = FloatArray(NUM_BANDS)
        val waveform = FloatArray(WAVEFORM_POINTS)
        var bass = 0f; var mid = 0f; var treble = 0f
        var energy = 0f; var rms = 0f; var centroid = 0.5f; var kick = 0f
    }

    private var random = Random(0x51a7c0de)
    private val smoothed = Smoothed()
    private val stars = Array(STAR_COUNT) { Star() }
    private val rings = ArrayList<Ring>()
    private val sparks = ArrayList<Spark>()
    private var timeSeconds = 0.0
    private var burstCounter = 0

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val gradientPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val wavePath = Path()
    private val arcRect = RectF()

    init {
        reset()
    }

    fun reset() {
        random = Random(0x51a7c0de)
        for (i in 0 until NUM_BANDS) { smoothed.spectrum[i] = 0f; smoothed.peaks[i] = 0f }
        for (i in 0 until WAVEFORM_POINTS) smoothed.waveform[i] = 0f
        smoothed.bass = 0f; smoothed.mid = 0f; smoothed.treble = 0f
        smoothed.energy = 0f; smoothed.rms = 0f; smoothed.centroid = 0f; smoothed.kick = 0f
        timeSeconds = 0.0
        burstCounter = 0
        rings.clear()
        sparks.clear()
        for (star in stars) respawnStar(star)
        for (star in stars) star.phase = random.nextFloat() * TWO_PI
    }

    private fun respawnStar(star: Star) {
        star.x = random.nextFloat() * VIRTUAL_WIDTH
        star.y = random.nextFloat() * VIRTUAL_HEIGHT
        val r = random.nextFloat()
        star.size = 0.7f + r * r * 2.4f
        star.depth = 0.25f + random.nextFloat() * 0.75f
        star.twinkleSpeed = 0.6f + random.nextFloat() * 2.4f
        star.phase = random.nextFloat() * TWO_PI
        star.hue = if (random.nextBoolean()) 0.53f else (if (random.nextBoolean()) 0.76f else 0.89f)
    }

    private fun spawnBurst(features: AudioFeatures) {
        val strength = features.beatStrength.coerceIn(0.25f, 1.0f)

        val ring = Ring()
        ring.radius = 198f + smoothed.bass * 30f
        ring.velocity = 420f + 580f * strength
        ring.life = 0.95f + 0.38f * strength
        ring.strength = strength
        ring.hue = if (burstCounter++ % 2 == 0) 0.53f else 0.88f
        rings.add(ring)

        val count = 12 + (18f * strength).toInt() + (8f * smoothed.bass).toInt()

        var i = 0
        while (i < count && sparks.size < MAX_SPARKS) {
            val spark = Spark()
            spark.angle = random.nextFloat() * TWO_PI
            spark.radius = 186f + random.nextFloat() * 55f
            spark.velocity = 140f + random.nextFloat() * 430f * (0.45f + 0.75f * strength)
            spark.life = 0.50f + random.nextFloat() * 0.65f
            spark.spin = (random.nextFloat() - 0.5f) * 1.6f
            spark.size = 1.3f + random.nextFloat() * 2.6f
            spark.hue = 0.52f + random.nextFloat() * 0.37f
            sparks.add(spark)
            i++
        }
    }

    fun update(features: AudioFeatures, dtSeconds: Double) {
        val dt = dtSeconds.coerceIn(1.0 / 240.0, 0.1)
        val dtF = dt.toFloat()
        timeSeconds += dt

        for (i in 0 until NUM_BANDS) {
            val target = features.spectrum[i]
            approach(target, 0.018f, 0.14f, dt, i, smoothed.spectrum)

            if (target > smoothed.peaks[i]) {
                smoothed.peaks[i] = target
            } else {
                smoothed.peaks[i] = max(smoothed.spectrum[i], smoothed.peaks[i] - dtF * 0.55f)
            }
        }

        for (i in 0 until WAVEFORM_POINTS) {
            approach(features.waveform[i], 0.028f, 0.028f, dt, i, smoothed.waveform)
        }

        smoothed.bass = approachValue(features.bass, 0.012f, 0.19f, dt, smoothed.bass)
        smoothed.mid = approachValue(features.mid, 0.02f, 0.18f, dt, smoothed.mid)
        smoothed.treble = approachValue(features.treble, 0.02f, 0.18f, dt, smoothed.treble)
        smoothed.energy = approachValue(features.energy, 0.02f, 0.25f, dt, smoothed.energy)
        smoothed.rms = approachValue(features.rms, 0.03f, 0.3f, dt, smoothed.rms)
        smoothed.centroid = approachValue(features.centroid, 0.08f, 0.25f, dt, smoothed.centroid)

        if (features.beat) {
            smoothed.kick = min(1.25f, smoothed.kick + 0.55f + 0.45f * features.beatStrength)
            spawnBurst(features)
        }

        smoothed.kick *= exp(-dtF / 0.17f)
        if (smoothed.kick < 0.0005f) smoothed.kick = 0f

        val energy = smoothed.energy
        val kick = smoothed.kick

        for (star in stars) {
            star.phase += star.twinkleSpeed * dtF

            val dx = star.x - CENTER_X
            val dy = star.y - CENTER_Y
            val distance = sqrt(dx * dx + dy * dy) + 1f
            val speed = (2f + star.depth * 5f + energy * energy * 30f + kick * 38f) * (0.45f + star.depth)
            star.x += dx / distance * speed * dtF
            star.y += dy / distance * speed * dtF

            if (star.x < -24f || star.x > VIRTUAL_WIDTH + 24f || star.y < -24f || star.y > VIRTUAL_HEIGHT + 24f) {
                respawnStar(star)
            }
        }

        var i = 0
        while (i < rings.size) {
            val ring = rings[i]
            ring.age += dtF
            val remaining = 1f - (ring.age / ring.life).coerceIn(0f, 1f)
            ring.radius += ring.velocity * (0.35f + 0.65f * remaining) * dtF
            if (ring.age >= ring.life) rings.removeAt(i) else i++
        }

        i = 0
        while (i < sparks.size) {
            val spark = sparks[i]
            spark.age += dtF
            val remaining = 1f - (spark.age / spark.life).coerceIn(0f, 1f)
            spark.radius += spark.velocity * (0.3f + 0.7f * remaining) * dtF
            spark.angle += spark.spin * dtF
            if (spark.age >= spark.life) sparks.removeAt(i) else i++
        }
    }

    /**
     * Draws the scene into a full-screen view. The reactor is centred on
     * (width / 2, centerY) and scaled so that a 1000 x 1000 virtual square fits
     * the shorter screen side (the ring stays fully visible on phones).
     */
    fun render(canvas: Canvas, width: Int, height: Int, centerY: Float) {
        if (width <= 0 || height <= 0) return

        val t = timeSeconds.toFloat()
        val bass = smoothed.bass
        val kick = smoothed.kick
        val energy = (smoothed.energy * 0.72f + bass * 0.28f).coerceIn(0f, 1f)
        val centroidShift = (smoothed.centroid - 0.5f) * 0.05f

        val scale = min(width, height) / 1000f
        val screenCx = width * 0.5f

        // 1. Deep space background, drawn across the whole screen.
        val backgroundA = mixColor(rgb(8, 9, 27), rgb(26, 11, 48), energy * 0.62f)
        gradientPaint.shader = RadialGradient(screenCx, centerY, 900f * scale,
            intArrayOf(backgroundA, rgb(1, 2, 7)), floatArrayOf(0f, 1f), Shader.TileMode.CLAMP)
        canvas.drawRect(0f, 0f, width.toFloat(), height.toFloat(), gradientPaint)

        canvas.save()
        canvas.translate(screenCx, centerY)
        canvas.scale(scale, scale)
        canvas.translate(-CENTER_X, -CENTER_Y)

        // 2. Slowly drifting aurora clouds behind everything.
        drawBlob(canvas, 0.2f, 540f, 0.53f, 370f, 170f, 0.21f, t, energy, kick, centroidShift)
        drawBlob(canvas, 2.1f, 590f, 0.88f, 430f, 195f, 0.17f, t, energy, kick, centroidShift)
        drawBlob(canvas, 4.3f, 500f, 0.72f, 380f, 145f, 0.25f, t, energy, kick, centroidShift)

        // 3. Star dust, pushed outwards by loudness and kicks.
        fillPaint.shader = null
        strokePaint.shader = null
        strokePaint.strokeCap = Paint.Cap.BUTT
        for (star in stars) {
            val twinkle = 0.55f + 0.45f * sin(star.phase.toDouble()).toFloat()
            val alpha = ((0.20f + 0.42f * star.depth) * twinkle * (0.72f + 0.55f * energy + 0.35f * kick)).coerceIn(0.06f, 0.85f)
            val radius = star.size * (0.82f + 0.35f * energy)
            val colour = hsv(star.hue, 0.28f, 1.0f, alpha)

            fillPaint.color = colour
            canvas.drawCircle(star.x, star.y, radius, fillPaint)

            if (star.size > 2.25f) {
                strokePaint.color = withAlpha(colour, alpha * 0.35f)
                strokePaint.strokeWidth = 1f
                canvas.drawLine(star.x - radius * 3.2f, star.y, star.x + radius * 3.2f, star.y, strokePaint)
                canvas.drawLine(star.x, star.y - radius * 3.2f, star.x, star.y + radius * 3.2f, strokePaint)
            }
        }

        // 4. Beat shockwaves.
        strokePaint.strokeCap = Paint.Cap.BUTT
        for (ring in rings) {
            val progress = (ring.age / ring.life).coerceIn(0f, 1f)
            val alpha = (1f - progress).pow(1.8f) * (0.35f + 0.5f * ring.strength)
            val colour = hsv(ring.hue, 0.78f, 1.0f, 1.0f)

            strokePaint.color = withAlpha(colour, alpha * 0.22f)
            strokePaint.strokeWidth = 13f
            canvas.drawCircle(CENTER_X, CENTER_Y, ring.radius, strokePaint)
            strokePaint.color = withAlpha(colour, alpha * 0.55f)
            strokePaint.strokeWidth = 4.5f
            canvas.drawCircle(CENTER_X, CENTER_Y, ring.radius, strokePaint)
            strokePaint.color = withAlpha(colour, alpha)
            strokePaint.strokeWidth = 1.8f
            canvas.drawCircle(CENTER_X, CENTER_Y, ring.radius, strokePaint)
        }

        // 5. Reactor base rings.
        val baseRadius = 212f + bass * 36f + kick * 14f

        strokePaint.color = hsv(0.55f + centroidShift, 0.45f, 1.0f, 0.13f + 0.10f * energy)
        strokePaint.strokeWidth = 1.7f
        canvas.drawCircle(CENTER_X, CENTER_Y, baseRadius, strokePaint)

        val innerGuide = baseRadius - 20f
        strokePaint.color = hsv(0.74f + centroidShift, 0.5f, 1.0f, 0.08f + 0.07f * energy)
        strokePaint.strokeWidth = 1.2f
        canvas.drawCircle(CENTER_X, CENTER_Y, innerGuide, strokePaint)

        // 6. Circular spectrum bars.
        for (i in 0 until NUM_BANDS) {
            val u = (i + 0.5f) / NUM_BANDS
            val angle = -Math.PI * 0.5 + u * TWO_PI
            val nx = cos(angle).toFloat()
            val ny = sin(angle).toFloat()

            val value = smoothed.spectrum[i]
            val peak = smoothed.peaks[i]
            val inner = baseRadius + 5f
            val outer = inner + barLength(value)
            val peakRadius = inner + barLength(peak) + 8f

            val w = 0.5f - 0.5f * cos(u * TWO_PI).toFloat() // 0 at top, 1 at bottom
            val hue = (0.515f + 0.365f * w + centroidShift + 0.015f * sin(t * 0.35f)).coerceIn(0f, 1f)
            val bar = hsv(hue, 0.80f + 0.10f * value, 1.0f, 1.0f)

            val x1 = CENTER_X + nx * inner
            val y1 = CENTER_Y + ny * inner
            val x2 = CENTER_X + nx * outer
            val y2 = CENTER_Y + ny * outer

            strokePaint.strokeCap = Paint.Cap.BUTT

            strokePaint.color = withAlpha(bar, 0.08f + 0.10f * value)
            strokePaint.strokeWidth = 13f
            canvas.drawLine(x1, y1, x2, y2, strokePaint)

            strokePaint.color = withAlpha(bar, 0.24f + 0.16f * value)
            strokePaint.strokeWidth = 7f
            canvas.drawLine(x1, y1, x2, y2, strokePaint)

            strokePaint.color = bar
            strokePaint.strokeWidth = 4.3f
            canvas.drawLine(x1, y1, x2, y2, strokePaint)
            fillPaint.color = bar
            canvas.drawCircle(x2, y2, 2.15f, fillPaint)

            if (peak > 0.015f) {
                val px = CENTER_X + nx * peakRadius
                val py = CENTER_Y + ny * peakRadius
                val capAlpha = (0.30f + 0.65f * peak).coerceIn(0f, 0.95f)
                strokePaint.color = withAlpha(mixColor(Color.WHITE, bar, 0.30f), capAlpha)
                strokePaint.strokeWidth = 4.2f
                canvas.drawLine(px - nx * 4f, py - ny * 4f, px + nx * 4f, py + ny * 4f, strokePaint)
            }
        }

        // 7. Circular oscilloscope around the core.
        val waveBase = 111f + bass * 16f + kick * 10f
        wavePath.reset()

        for (i in 0 until WAVEFORM_POINTS) {
            val u = i / WAVEFORM_POINTS.toFloat()
            val angle = -Math.PI * 0.5 + u * TWO_PI + t * 0.10
            val radius = waveBase + smoothed.waveform[i] * 34f
            val x = CENTER_X + cos(angle).toFloat() * radius
            val y = CENTER_Y + sin(angle).toFloat() * radius

            if (i == 0) wavePath.moveTo(x, y) else wavePath.lineTo(x, y)
        }
        wavePath.close()

        strokePaint.strokeCap = Paint.Cap.ROUND
        strokePaint.strokeJoin = Paint.Join.ROUND

        strokePaint.color = hsv(0.55f + centroidShift, 0.85f, 1.0f, 0.12f + 0.06f * energy)
        strokePaint.strokeWidth = 11f
        canvas.drawPath(wavePath, strokePaint)

        strokePaint.color = hsv(0.55f + centroidShift, 0.8f, 1.0f, 0.38f + 0.10f * energy)
        strokePaint.strokeWidth = 5f
        canvas.drawPath(wavePath, strokePaint)

        strokePaint.color = withAlpha(rgb(218, 250, 255), 0.95f)
        strokePaint.strokeWidth = 2.1f
        canvas.drawPath(wavePath, strokePaint)

        // 8. Core glow, rotating arcs and hot centre.
        val coreRadius = 30f + bass * 11f + kick * 15f
        val haloRadius = coreRadius * 4.8f
        val coreColour = hsv(0.53f + centroidShift * 0.8f, 0.70f, 1.0f, 1.0f)

        gradientPaint.shader = RadialGradient(CENTER_X, CENTER_Y, haloRadius,
            intArrayOf(withAlpha(coreColour, 0.34f + 0.20f * kick), withAlpha(coreColour, 0f)),
            floatArrayOf(0f, 1f), Shader.TileMode.CLAMP)
        canvas.drawCircle(CENTER_X, CENTER_Y, haloRadius, gradientPaint)

        val arcRadiusA = coreRadius + 25f
        strokePaint.strokeCap = Paint.Cap.ROUND

        arcRect.set(CENTER_X - arcRadiusA, CENTER_Y - arcRadiusA, CENTER_X + arcRadiusA, CENTER_Y + arcRadiusA)
        strokePaint.color = hsv(0.53f + centroidShift, 0.48f, 1.0f, 0.88f)
        strokePaint.strokeWidth = 3.3f
        canvas.drawArc(arcRect, -90f + degrees(t * 1.75f), degrees(1.25f), false, strokePaint)

        val arcRadiusB = arcRadiusA + 8f
        arcRect.set(CENTER_X - arcRadiusB, CENTER_Y - arcRadiusB, CENTER_X + arcRadiusB, CENTER_Y + arcRadiusB)
        strokePaint.color = hsv(0.88f - centroidShift, 0.55f, 1.0f, 0.75f)
        strokePaint.strokeWidth = 2.4f
        canvas.drawArc(arcRect, -90f + degrees(t * -1.25f + 2.2f), degrees(1.4f), false, strokePaint)

        val edgeColour = hsv(0.53f + centroidShift, 0.72f, 1.0f, 1.0f)
        val gradCx = CENTER_X - coreRadius * 0.22f
        val gradCy = CENTER_Y - coreRadius * 0.22f
        val gradRadius = sqrt((coreRadius * 1.22f).pow(2) + (coreRadius * 0.22f).pow(2))
        gradientPaint.shader = RadialGradient(gradCx, gradCy, gradRadius,
            intArrayOf(Color.WHITE, edgeColour), floatArrayOf(0f, 1f), Shader.TileMode.CLAMP)
        canvas.drawCircle(CENTER_X, CENTER_Y, coreRadius, gradientPaint)

        fillPaint.color = withAlpha(Color.WHITE, 0.85f)
        canvas.drawCircle(CENTER_X, CENTER_Y, coreRadius * 0.34f, fillPaint)

        // 9. Sparks thrown out by beats.
        for (spark in sparks) {
            val progress = (spark.age / spark.life).coerceIn(0f, 1f)
            val alpha = (1f - progress).pow(1.35f)
            val x = CENTER_X + cos(spark.angle.toDouble()).toFloat() * spark.radius
            val y = CENTER_Y + sin(spark.angle.toDouble()).toFloat() * spark.radius
            val radius = spark.size * (0.7f + 0.3f * (1f - progress))
            val colour = hsv(spark.hue, 0.55f, 1.0f, 1.0f)

            fillPaint.color = withAlpha(colour, alpha * 0.16f)
            canvas.drawCircle(x, y, radius * 3.4f, fillPaint)

            fillPaint.color = withAlpha(colour, alpha)
            canvas.drawCircle(x, y, radius, fillPaint)
        }

        canvas.restore()

        // 10. Soft vignette for depth.
        gradientPaint.shader = RadialGradient(screenCx, centerY, 1120f * scale,
            intArrayOf(Color.TRANSPARENT, Color.argb(189, 0, 0, 0)),
            floatArrayOf(0f, 1f), Shader.TileMode.CLAMP)
        canvas.drawRect(0f, 0f, width.toFloat(), height.toFloat(), gradientPaint)
        gradientPaint.shader = null
    }

    private fun drawBlob(canvas: Canvas, phase: Float, radiusBase: Float, hue: Float,
                         amplitudeX: Float, amplitudeY: Float, speed: Float,
                         t: Float, energy: Float, kick: Float, centroidShift: Float) {
        val x = CENTER_X + sin((t * speed + phase).toDouble()).toFloat() * amplitudeX
        val y = CENTER_Y + cos((t * speed * 0.8f + phase * 1.3f).toDouble()).toFloat() * amplitudeY - 30f
        val radius = radiusBase * (0.78f + 0.30f * energy + 0.16f * kick)
        val alpha = (0.075f + 0.13f * energy) * (0.78f + 0.22f * sin((t * 0.7f + phase).toDouble()).toFloat())
        val colour = hsv(hue + centroidShift, 0.82f, 0.95f, 1.0f)

        gradientPaint.shader = RadialGradient(0f, 0f, radius,
            intArrayOf(withAlpha(colour, alpha), withAlpha(colour, 0f)),
            floatArrayOf(0f, 1f), Shader.TileMode.CLAMP)

        canvas.save()
        canvas.translate(x, y)
        canvas.scale(1f, 0.8f)
        canvas.drawCircle(0f, 0f, radius, gradientPaint)
        canvas.restore()
    }

    private fun approach(target: Float, tauAttack: Float, tauRelease: Float, dt: Double, index: Int, array: FloatArray) {
        val current = array[index]
        val tau = if (target > current) tauAttack else tauRelease
        array[index] = current + (target - current) * mixFactor(dt, tau)
    }

    private fun approachValue(target: Float, tauAttack: Float, tauRelease: Float, dt: Double, current: Float): Float {
        val tau = if (target > current) tauAttack else tauRelease
        return current + (target - current) * mixFactor(dt, tau)
    }

    private fun mixFactor(dt: Double, tau: Float): Float = 1f - exp(-dt.toFloat() / tau)

    private fun barLength(value: Float): Float = 10f + value * 174f + value * value * 26f

    private fun degrees(radians: Float): Float = (radians * 180.0 / Math.PI).toFloat()

    companion object {
        const val VIRTUAL_WIDTH = 1600f
        const val VIRTUAL_HEIGHT = 900f
        private const val CENTER_X = 800f
        private const val CENTER_Y = 432f
        private const val STAR_COUNT = 130
        private const val MAX_SPARKS = 420
        private const val TWO_PI = 6.28318530718f

        private fun rgb(r: Int, g: Int, b: Int): Int = Color.rgb(r, g, b)

        private fun withAlpha(colour: Int, alpha: Float): Int {
            val a = (alpha.coerceIn(0f, 1f) * 255f + 0.5f).toInt()
            return (colour and 0x00FFFFFF) or (a shl 24)
        }

        private fun mixColor(a: Int, b: Int, amount: Float): Int {
            val t = amount.coerceIn(0f, 1f)
            val aa = Color.alpha(a); val ar = Color.red(a); val ag = Color.green(a); val ab = Color.blue(a)
            val ba = Color.alpha(b); val br = Color.red(b); val bg = Color.green(b); val bb = Color.blue(b)
            val alpha = (aa + (ba - aa) * t + 0.5f).toInt()
            val red = (ar + (br - ar) * t + 0.5f).toInt()
            val green = (ag + (bg - ag) * t + 0.5f).toInt()
            val blue = (ab + (bb - ab) * t + 0.5f).toInt()
            return Color.argb(alpha.coerceIn(0, 255), red.coerceIn(0, 255), green.coerceIn(0, 255), blue.coerceIn(0, 255))
        }

        private fun hsv(hueIn: Float, saturationIn: Float, valueIn: Float, alphaIn: Float): Int {
            val h = ((hueIn % 1f) + 1f) % 1f * 6f
            val s = saturationIn.coerceIn(0f, 1f)
            val v = valueIn.coerceIn(0f, 1f)
            val i = h.toInt()
            val f = h - i
            val p = v * (1f - s)
            val q = v * (1f - s * f)
            val t = v * (1f - s * (1f - f))
            val r: Float
            val g: Float
            val b: Float
            when (i) {
                0 -> { r = v; g = t; b = p }
                1 -> { r = q; g = v; b = p }
                2 -> { r = p; g = v; b = t }
                3 -> { r = p; g = q; b = v }
                4 -> { r = t; g = p; b = v }
                else -> { r = v; g = p; b = q }
            }
            val a = (alphaIn.coerceIn(0f, 1f) * 255f + 0.5f).toInt()
            return Color.argb(a, (r * 255f + 0.5f).toInt().coerceIn(0, 255),
                (g * 255f + 0.5f).toInt().coerceIn(0, 255), (b * 255f + 0.5f).toInt().coerceIn(0, 255))
        }
    }
}
