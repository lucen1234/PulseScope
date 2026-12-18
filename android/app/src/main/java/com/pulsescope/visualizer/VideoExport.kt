package com.pulsescope.visualizer

import android.content.ContentValues
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.media.Image
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.MediaMuxer
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import java.io.File
import java.nio.ByteBuffer
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.ceil
import kotlin.math.min
import kotlin.math.roundToLong

/**
 * Renders the recording with the same engine as the live view and encodes it
 * to an MP4 (H.264 + AAC) using the encoders built into Android (MediaCodec and
 * MediaMuxer). No FFmpeg and no extra libraries are needed.
 */
object VideoExport {
    const val WIDTH = 1280
    const val HEIGHT = 720
    const val FPS = 30
    private const val VIDEO_BITRATE = 6_000_000
    private const val AUDIO_BITRATE = 128_000
    private const val MIME_VIDEO = MediaFormat.MIMETYPE_VIDEO_AVC
    private const val MIME_AUDIO = MediaFormat.MIMETYPE_AUDIO_AAC
    private const val TIMEOUT_US = 20_000L

    data class Result(
        val ok: Boolean,
        val message: String,
        val fileName: String = "",
        val location: String = ""
    )

    fun export(context: Context, audio: FloatArray, sampleRate: Int, onProgress: (Float) -> Unit): Result {
        if (audio.isEmpty() || sampleRate <= 0) {
            return Result(false, "Keine gültigen Audiodaten für den Export vorhanden.")
        }

        val timestamp = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
        val fileName = "PulseScope_$timestamp.mp4"
        val tempFile = File(context.cacheDir, "pulsescope_export_$timestamp.mp4")

        return try {
            writeMp4(tempFile, audio, sampleRate, onProgress)
            if (!tempFile.isFile || tempFile.length() < 1024) {
                Result(false, "Der Video-Export hat keine gültige Datei erzeugt.")
            } else {
                saveVideo(context, tempFile, fileName)
            }
        } catch (t: Throwable) {
            Result(false, "Export fehlgeschlagen: " + (t.message ?: "Unbekannter Fehler."))
        } finally {
            runCatching { tempFile.delete() }
        }
    }

    // -------------------------------------------------------------------------
    // Encoding
    // -------------------------------------------------------------------------

    private class Encoded(val data: ByteArray, val ptsUs: Long, val flags: Int)

    private class AudioResult(val format: MediaFormat, val samples: List<Encoded>)

    private fun writeMp4(file: File, audio: FloatArray, sampleRate: Int, onProgress: (Float) -> Unit) {
        runCatching { file.delete() }

        val duration = audio.size.toDouble() / sampleRate.toDouble()
        val totalFrames = maxOf(1, ceil(duration * FPS - 1.0e-9).toInt())

        // 1. Audio first: the AAC encoder is fast and the encoded packets are small.
        val audioResult = encodeAudio(audio, sampleRate)

        // 2. Video encoder (H.264, flexible YUV420 ByteBuffer input).
        val videoFormat = MediaFormat.createVideoFormat(MIME_VIDEO, WIDTH, HEIGHT).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
            setInteger(MediaFormat.KEY_BIT_RATE, VIDEO_BITRATE)
            setInteger(MediaFormat.KEY_FRAME_RATE, FPS)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
        }

        val videoCodec = MediaCodec.createEncoderByType(MIME_VIDEO)
        videoCodec.configure(videoFormat, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        videoCodec.start()

        var muxer: MediaMuxer? = null
        var muxerStarted = false
        var videoTrack = -1
        val pendingVideo = ArrayList<Encoded>()
        val info = MediaCodec.BufferInfo()

        val bitmap = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val pixels = IntArray(WIDTH * HEIGHT)

        val analyzer = AudioAnalyzer()
        analyzer.prepare(sampleRate.toDouble())
        val engine = VisualEngine()
        val features = AudioFeatures()
        val window = FloatArray(ANALYSIS_WINDOW)
        val samplesPerFrame = sampleRate.toDouble() / FPS

        var frame = 0
        var inputDone = false
        var outputDone = false

        try {
            while (!outputDone) {
                if (!inputDone) {
                    val inIndex = videoCodec.dequeueInputBuffer(TIMEOUT_US)
                    if (inIndex >= 0) {
                        if (frame < totalFrames) {
                            renderFrame(frame, samplesPerFrame, audio, analyzer, features, window, engine, canvas)
                            bitmap.getPixels(pixels, 0, WIDTH, 0, 0, WIDTH, HEIGHT)

                            val image = videoCodec.getInputImage(inIndex)
                                ?: throw IllegalStateException("Der Video-Encoder stellt kein Eingabebild bereit.")
                            fillYuv(image, pixels, WIDTH, HEIGHT)

                            val imageWidth = if (image.width in 1..WIDTH) image.width else WIDTH
                            val imageHeight = if (image.height in 1..HEIGHT) image.height else HEIGHT
                            val ptsUs = frame * 1_000_000L / FPS
                            videoCodec.queueInputBuffer(inIndex, 0, imageWidth * imageHeight * 3 / 2, ptsUs, 0)

                            frame++
                            onProgress(0.02f + 0.96f * frame / totalFrames)
                        } else {
                            videoCodec.queueInputBuffer(inIndex, 0, 0,
                                totalFrames * 1_000_000L / FPS, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                            inputDone = true
                        }
                    }
                }

                val outIndex = videoCodec.dequeueOutputBuffer(info, TIMEOUT_US)
                when {
                    outIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                        if (muxer == null) {
                            val muxerLocal = MediaMuxer(file.absolutePath, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4)
                            muxer = muxerLocal
                            val audioTrack = muxerLocal.addTrack(audioResult.format)
                            videoTrack = muxerLocal.addTrack(videoCodec.outputFormat)
                            muxerLocal.start()
                            muxerStarted = true

                            for (sample in pendingVideo) writeSample(muxerLocal, videoTrack, sample)
                            pendingVideo.clear()
                            for (sample in audioResult.samples) writeSample(muxerLocal, audioTrack, sample)
                        }
                    }

                    outIndex >= 0 -> {
                        val eos = (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0
                        val config = (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (info.size > 0 && !config) {
                            val outBuffer = videoCodec.getOutputBuffer(outIndex)
                            if (outBuffer != null) {
                                outBuffer.position(info.offset)
                                outBuffer.limit(info.offset + info.size)
                                val data = ByteArray(info.size)
                                outBuffer.get(data)
                                val sample = Encoded(data, info.presentationTimeUs,
                                    info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME)

                                val muxerLocal = muxer
                                if (muxerStarted && muxerLocal != null) {
                                    writeSample(muxerLocal, videoTrack, sample)
                                } else {
                                    pendingVideo.add(sample)
                                }
                            }
                        }
                        videoCodec.releaseOutputBuffer(outIndex, false)
                        if (eos) outputDone = true
                    }
                }
            }

            if (muxerStarted) {
                muxer?.stop()
            }
            onProgress(1.0f)
        } finally {
            bitmap.recycle()
            runCatching { videoCodec.stop() }
            runCatching { videoCodec.release() }
            muxer?.let { m ->
                runCatching { m.release() }
            }
        }
    }

    private fun renderFrame(frame: Int, samplesPerFrame: Double, audio: FloatArray,
                            analyzer: AudioAnalyzer, features: AudioFeatures, window: FloatArray,
                            engine: VisualEngine, canvas: Canvas) {
        // Centre the analysis window on the current video frame (same as the desktop export).
        val frameStart = (frame * samplesPerFrame).roundToLong()
        val endExclusive = (frameStart + FFT_SIZE / 2).coerceIn(0L, audio.size.toLong())
        val begin = endExclusive - ANALYSIS_WINDOW
        val total = audio.size

        for (k in 0 until ANALYSIS_WINDOW) {
            val index = begin + k
            window[k] = if (index >= 0 && index < total) audio[index.toInt()] else 0f
        }

        analyzer.analyze(window, ANALYSIS_WINDOW, 1.0 / FPS, features)
        engine.update(features, 1.0 / FPS)
        engine.render(canvas, WIDTH, HEIGHT, HEIGHT * 0.5f)
    }

    private fun encodeAudio(audio: FloatArray, sampleRate: Int): AudioResult {
        val format = MediaFormat.createAudioFormat(MIME_AUDIO, sampleRate, 1).apply {
            setInteger(MediaFormat.KEY_AAC_PROFILE, MediaCodecInfo.CodecProfileLevel.AACObjectLC)
            setInteger(MediaFormat.KEY_BIT_RATE, AUDIO_BITRATE)
            setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 16384)
        }

        val codec = MediaCodec.createEncoderByType(MIME_AUDIO)
        codec.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        codec.start()

        val info = MediaCodec.BufferInfo()
        val samples = ArrayList<Encoded>()
        var outputFormat: MediaFormat? = null
        var samplePos = 0
        var inputDone = false
        var outputDone = false
        val total = audio.size

        try {
            while (!outputDone) {
                if (!inputDone) {
                    val inIndex = codec.dequeueInputBuffer(TIMEOUT_US)
                    if (inIndex >= 0) {
                        val buffer = codec.getInputBuffer(inIndex)
                            ?: throw IllegalStateException("Der Audio-Encoder stellt keinen Eingabepuffer bereit.")
                        buffer.clear()
                        if (samplePos >= total) {
                            codec.queueInputBuffer(inIndex, 0, 0,
                                total * 1_000_000L / sampleRate, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                            inputDone = true
                        } else {
                            val frames = min(total - samplePos, buffer.capacity() / 2)
                            if (frames <= 0) throw IllegalStateException("Der Audio-Encoder-Puffer ist zu klein.")
                            for (i in 0 until frames) {
                                val v = (audio[samplePos + i].coerceIn(-1f, 1f) * 32767f).toInt()
                                buffer.put((v and 0xFF).toByte())
                                buffer.put(((v shr 8) and 0xFF).toByte())
                            }
                            codec.queueInputBuffer(inIndex, 0, frames * 2,
                                samplePos * 1_000_000L / sampleRate, 0)
                            samplePos += frames
                        }
                    }
                }

                val outIndex = codec.dequeueOutputBuffer(info, TIMEOUT_US)
                when {
                    outIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> outputFormat = codec.outputFormat
                    outIndex >= 0 -> {
                        val config = (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0
                        val buffer = codec.getOutputBuffer(outIndex)
                        if (!config && info.size > 0 && buffer != null) {
                            buffer.position(info.offset)
                            buffer.limit(info.offset + info.size)
                            val data = ByteArray(info.size)
                            buffer.get(data)
                            samples.add(Encoded(data, info.presentationTimeUs,
                                info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME))
                        }
                        codec.releaseOutputBuffer(outIndex, false)
                        if ((info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) outputDone = true
                    }
                }
            }
        } finally {
            runCatching { codec.stop() }
            runCatching { codec.release() }
        }

        val fmt = outputFormat ?: throw IllegalStateException("Der Audio-Encoder lieferte kein Ausgabeformat.")
        return AudioResult(fmt, samples)
    }

    private fun writeSample(muxer: MediaMuxer, track: Int, sample: Encoded) {
        val bufferInfo = MediaCodec.BufferInfo()
        bufferInfo.set(0, sample.data.size, sample.ptsUs, sample.flags)
        muxer.writeSampleData(track, ByteBuffer.wrap(sample.data), bufferInfo)
    }

    /**
     * Writes ARGB pixels as BT.601 limited-range YUV420 through the encoder's
     * Image planes, so planar and semi-planar layouts both work.
     */
    private fun fillYuv(image: Image, pixels: IntArray, width: Int, height: Int) {
        val planes = image.planes
        val yPlane = planes[0]
        val uPlane = planes[1]
        val vPlane = planes[2]
        val yBuf = yPlane.buffer
        val uBuf = uPlane.buffer
        val vBuf = vPlane.buffer

        val imgW = if (image.width in 1..width) image.width else width
        val imgH = if (image.height in 1..height) image.height else height
        val yRowStride = yPlane.rowStride
        val yPixelStride = yPlane.pixelStride
        val uRowStride = uPlane.rowStride
        val uPixelStride = uPlane.pixelStride
        val vRowStride = vPlane.rowStride
        val vPixelStride = vPlane.pixelStride

        for (y in 0 until imgH) {
            val rowBase = y * width
            val yRow = y * yRowStride
            val chromaRow = (y shr 1)
            val evenRow = (y and 1) == 0

            for (x in 0 until imgW) {
                val p = pixels[rowBase + x]
                val r = (p shr 16) and 0xFF
                val g = (p shr 8) and 0xFF
                val b = p and 0xFF

                val luma = (((66 * r + 129 * g + 25 * b + 128) shr 8) + 16).coerceIn(0, 255)
                yBuf.put(yRow + x * yPixelStride, luma.toByte())

                if (evenRow && (x and 1) == 0) {
                    val u = (((-38 * r - 74 * g + 112 * b + 128) shr 8) + 128).coerceIn(0, 255)
                    val v = (((112 * r - 94 * g - 18 * b + 128) shr 8) + 128).coerceIn(0, 255)
                    val cx = (x shr 1)
                    uBuf.put(chromaRow * uRowStride + cx * uPixelStride, u.toByte())
                    vBuf.put(chromaRow * vRowStride + cx * vPixelStride, v.toByte())
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Saving the finished MP4
    // -------------------------------------------------------------------------

    private fun saveVideo(context: Context, tempFile: File, fileName: String): Result {
        if (Build.VERSION.SDK_INT >= 29) {
            val resolver = context.contentResolver
            val collection = MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
            val values = ContentValues().apply {
                put(MediaStore.Video.Media.DISPLAY_NAME, fileName)
                put(MediaStore.Video.Media.MIME_TYPE, "video/mp4")
                put(MediaStore.Video.Media.RELATIVE_PATH, Environment.DIRECTORY_MOVIES + "/PulseScope")
                put(MediaStore.Video.Media.IS_PENDING, 1)
            }

            val uri: Uri = resolver.insert(collection, values)
                ?: throw IllegalStateException("Kein Speicherort für das Video gefunden.")

            try {
                val output = resolver.openOutputStream(uri)
                    ?: throw IllegalStateException("Die Video-Datei konnte nicht geschrieben werden.")
                output.use { out -> tempFile.inputStream().use { input -> input.copyTo(out) } }

                val done = ContentValues().apply { put(MediaStore.Video.Media.IS_PENDING, 0) }
                resolver.update(uri, done, null, null)
            } catch (t: Throwable) {
                runCatching { resolver.delete(uri, null, null) }
                throw t
            }

            return Result(
                ok = true,
                message = "Video gespeichert: $fileName (Galerie → Filme/PulseScope)",
                fileName = fileName,
                location = "Filme/PulseScope"
            )
        }

        val dir = context.getExternalFilesDir(Environment.DIRECTORY_MOVIES) ?: File(context.filesDir, "Movies")
        if (!dir.exists()) dir.mkdirs()
        val target = File(dir, fileName)
        tempFile.inputStream().use { input -> target.outputStream().use { out -> input.copyTo(out) } }

        return Result(
            ok = true,
            message = "Video gespeichert: $fileName (Android/data/com.pulsescope.visualizer/files/Movies)",
            fileName = fileName,
            location = target.absolutePath
        )
    }
}
