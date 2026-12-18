package com.pulsescope.visualizer

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.os.SystemClock
import java.nio.ByteOrder
import kotlin.math.max
import kotlin.math.min

/**
 * Streams an audio file (picked with the Android document picker) through
 * MediaExtractor + MediaCodec, plays it with AudioTrack and feeds the newest
 * mono samples into the shared ring buffer for the analyzer.
 */
class AudioFilePlayer(
    private val context: Context,
    private val ring: AudioRing,
    private val onEvent: (Event) -> Unit
) {
    sealed class Event {
        data class Ready(val sampleRate: Int, val durationMs: Long) : Event()
        data class Progress(val positionMs: Long) : Event()
        data class Finished(val durationMs: Long) : Event()
        data class Failed(val message: String) : Event()
    }

    @Volatile private var stopRequested = false
    @Volatile private var paused = false
    @Volatile private var thread: Thread? = null
    @Volatile private var audioTrack: AudioTrack? = null
    @Volatile private var trackSampleRate = 48000

    val isPaused: Boolean get() = paused

    fun start(uri: Uri) {
        stop()
        stopRequested = false
        paused = false
        thread = Thread({ decode(uri) }, "PulseScopeDecoder").also { it.start() }
    }

    fun pause() {
        paused = true
        audioTrack?.let { runCatching { it.pause() } }
    }

    fun resume() {
        paused = false
        audioTrack?.let { runCatching { it.play() } }
    }

    fun stop() {
        stopRequested = true
        paused = false
        val t = thread
        thread = null
        audioTrack?.let { at -> runCatching { at.pause() }; runCatching { at.flush() } }
        t?.interrupt()
        if (t != null && t !== Thread.currentThread()) {
            runCatching { t.join(1000) }
        }
        audioTrack = null
    }

    fun positionMs(): Long {
        val at = audioTrack ?: return 0L
        return runCatching { at.playbackHeadPosition.toLong() * 1000L / trackSampleRate }.getOrDefault(0L)
    }

    private fun decode(uri: Uri) {
        var pfd: ParcelFileDescriptor? = null
        var extractor: MediaExtractor? = null
        var codec: MediaCodec? = null
        var track: AudioTrack? = null
        var emittedError = false

        try {
            pfd = context.contentResolver.openFileDescriptor(uri, "r")
                ?: throw IllegalStateException("Datei kann nicht geöffnet werden.")
            extractor = MediaExtractor()
            extractor.setDataSource(pfd.fileDescriptor)

            var audioTrackIndex = -1
            var inputFormat: MediaFormat? = null
            for (i in 0 until extractor.trackCount) {
                val f = extractor.getTrackFormat(i)
                val mime = f.getString(MediaFormat.KEY_MIME) ?: continue
                if (mime.startsWith("audio/")) {
                    audioTrackIndex = i
                    inputFormat = f
                    break
                }
            }
            val format = inputFormat
            if (audioTrackIndex < 0 || format == null) {
                throw IllegalStateException("Keine Audiospur gefunden.")
            }
            extractor.selectTrack(audioTrackIndex)

            val durationMs = if (format.containsKey(MediaFormat.KEY_DURATION))
                format.getLong(MediaFormat.KEY_DURATION) / 1000L else 0L

            val mime = format.getString(MediaFormat.KEY_MIME) ?: throw IllegalStateException("Unbekanntes Audioformat.")
            codec = MediaCodec.createDecoderByType(mime)
            runCatching { format.setInteger(MediaFormat.KEY_PCM_ENCODING, AudioFormat.ENCODING_PCM_16BIT) }
            codec.configure(format, null, null, 0)
            codec.start()

            val info = MediaCodec.BufferInfo()
            var inputDone = false
            var outputDone = false
            var sampleRate = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            var channels = max(1, format.getInteger(MediaFormat.KEY_CHANNEL_COUNT))
            var pcmEncoding = AudioFormat.ENCODING_PCM_16BIT
            var framesWritten = 0L
            var lastProgressAt = 0L
            var readySent = false
            var shortPcm = ShortArray(0)
            var monoPcm = FloatArray(0)

            while (!stopRequested && !outputDone) {
                if (paused) {
                    SystemClock.sleep(15)
                    continue
                }

                if (!inputDone) {
                    val inIndex = codec.dequeueInputBuffer(10_000)
                    if (inIndex >= 0) {
                        val buffer = codec.getInputBuffer(inIndex)
                        if (buffer == null) {
                            codec.queueInputBuffer(inIndex, 0, 0, 0L, 0)
                        } else {
                            val size = extractor.readSampleData(buffer, 0)
                            if (size < 0) {
                                codec.queueInputBuffer(inIndex, 0, 0, 0L, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                                inputDone = true
                            } else {
                                codec.queueInputBuffer(inIndex, 0, size, extractor.sampleTime, 0)
                                extractor.advance()
                            }
                        }
                    }
                }

                val outIndex = codec.dequeueOutputBuffer(info, 10_000)
                when {
                    outIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                        val outFormat = codec.outputFormat
                        sampleRate = outFormat.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                        channels = max(1, outFormat.getInteger(MediaFormat.KEY_CHANNEL_COUNT))
                        pcmEncoding = if (outFormat.containsKey(MediaFormat.KEY_PCM_ENCODING))
                            outFormat.getInteger(MediaFormat.KEY_PCM_ENCODING) else AudioFormat.ENCODING_PCM_16BIT
                        if (pcmEncoding != AudioFormat.ENCODING_PCM_FLOAT) pcmEncoding = AudioFormat.ENCODING_PCM_16BIT

                        if (track == null) {
                            track = createAudioTrack(sampleRate, channels)
                            audioTrack = track
                            trackSampleRate = sampleRate
                            track?.play()
                        }
                    }

                    outIndex >= 0 -> {
                        val eos = (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0
                        val outBuffer = codec.getOutputBuffer(outIndex)
                        val size = info.size

                        if (outBuffer != null && size > 0) {
                            if (track == null) {
                                track = createAudioTrack(sampleRate, channels)
                                audioTrack = track
                                trackSampleRate = sampleRate
                                track?.play()
                            }
                            if (!readySent) {
                                readySent = true
                                onEvent(Event.Ready(sampleRate, durationMs))
                            }

                            outBuffer.position(info.offset)
                            outBuffer.limit(info.offset + size)
                            outBuffer.order(ByteOrder.LITTLE_ENDIAN)

                            val bytesPerSample = if (pcmEncoding == AudioFormat.ENCODING_PCM_FLOAT) 4 else 2
                            val totalSamples = size / bytesPerSample
                            val frames = totalSamples / channels
                            val outChannels = min(channels, 2)
                            val needShorts = frames * outChannels

                            if (shortPcm.size < needShorts) shortPcm = ShortArray(needShorts)
                            if (monoPcm.size < frames) monoPcm = FloatArray(frames)

                            var framesAvail = 0
                            if (pcmEncoding == AudioFormat.ENCODING_PCM_FLOAT) {
                                val fb = outBuffer.asFloatBuffer()
                                val count = min(fb.remaining(), totalSamples)
                                framesAvail = count / channels
                                for (f in 0 until framesAvail) {
                                    var sum = 0f
                                    for (c in 0 until outChannels) {
                                        val v = fb.get(f * channels + c).coerceIn(-1f, 1f)
                                        shortPcm[f * outChannels + c] = (v * 32767f).toInt().toShort()
                                        sum += v
                                    }
                                    monoPcm[f] = sum / outChannels
                                }
                            } else {
                                val sb = outBuffer.asShortBuffer()
                                val count = min(sb.remaining(), totalSamples)
                                framesAvail = count / channels
                                for (f in 0 until framesAvail) {
                                    var sum = 0f
                                    for (c in 0 until outChannels) {
                                        val s = sb.get(f * channels + c)
                                        shortPcm[f * outChannels + c] = s
                                        sum += s / 32768f
                                    }
                                    monoPcm[f] = sum / outChannels
                                }
                            }

                            val totalShorts = framesAvail * outChannels
                            val shortsWritten = writeAll(track!!, shortPcm, totalShorts, outChannels)
                            val framesNow = shortsWritten / outChannels
                            if (framesNow > 0) {
                                ring.write(monoPcm, framesNow)
                                framesWritten += framesNow
                            }
                        }

                        codec.releaseOutputBuffer(outIndex, false)
                        if (eos) outputDone = true

                        val now = SystemClock.elapsedRealtime()
                        if (now - lastProgressAt >= 500L) {
                            lastProgressAt = now
                            if (track != null) {
                                val pos = track.playbackHeadPosition.toLong() * 1000L / trackSampleRate
                                onEvent(Event.Progress(pos))
                            }
                        }
                    }
                }
            }

            if (!stopRequested && outputDone) {
                if (!readySent) {
                    readySent = true
                    if (track == null) {
                        track = createAudioTrack(sampleRate, channels)
                        audioTrack = track
                        trackSampleRate = sampleRate
                        track?.play()
                    }
                    onEvent(Event.Ready(sampleRate, durationMs))
                }

                // Wait until the AudioTrack has played everything that was written.
                val at = track
                if (at != null) {
                    var lastHead = -1L
                    var stalledChecks = 0
                    while (!stopRequested) {
                        val head = at.playbackHeadPosition.toLong()
                        if (head >= framesWritten) break
                        if (head == lastHead) {
                            stalledChecks++
                            if (stalledChecks > 100) break // ~5 s without progress
                        } else {
                            stalledChecks = 0
                            lastHead = head
                        }
                        SystemClock.sleep(50)
                    }
                }

                if (!stopRequested) {
                    onEvent(Event.Finished(durationMs))
                }
            }
        } catch (t: Throwable) {
            if (!stopRequested) {
                emittedError = true
                onEvent(Event.Failed("Diese Datei kann nicht abgespielt werden."))
            }
        } finally {
            runCatching { codec?.stop() }
            runCatching { codec?.release() }
            runCatching { extractor?.release() }
            runCatching { pfd?.close() }
            if (track != null) {
                if (audioTrack === track) audioTrack = null
                runCatching { track.pause() }
                runCatching { track.flush() }
                runCatching { track.release() }
            }
            if (emittedError) {
                ring.reset()
            }
        }
    }

    /** Writes whole frames to the AudioTrack, pausing/waiting as needed. Returns the number of shorts written. */
    private fun writeAll(track: AudioTrack, data: ShortArray, count: Int, channels: Int): Int {
        var offset = 0
        while (offset < count && !stopRequested) {
            if (paused) {
                SystemClock.sleep(15)
                continue
            }
            val remainingFrames = (count - offset) / channels
            if (remainingFrames <= 0) break
            val chunk = remainingFrames * channels
            val written = track.write(data, offset, chunk, AudioTrack.WRITE_NON_BLOCKING)
            if (written > 0) {
                offset += written
            } else if (written < 0) {
                break
            } else {
                SystemClock.sleep(5)
            }
        }
        return offset
    }

    private fun createAudioTrack(sampleRate: Int, channels: Int): AudioTrack {
        val outChannels = min(max(channels, 1), 2)
        val channelMask = if (outChannels == 1) AudioFormat.CHANNEL_OUT_MONO else AudioFormat.CHANNEL_OUT_STEREO
        val format = AudioFormat.Builder()
            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
            .setSampleRate(sampleRate)
            .setChannelMask(channelMask)
            .build()
        val minBuffer = AudioTrack.getMinBufferSize(sampleRate, channelMask, AudioFormat.ENCODING_PCM_16BIT)
        val bufferSize = max(minBuffer * 2, sampleRate * outChannels)
        return AudioTrack.Builder()
            .setAudioAttributes(
                AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                    .build()
            )
            .setAudioFormat(format)
            .setBufferSizeInBytes(bufferSize)
            .setTransferMode(AudioTrack.MODE_STREAM)
            .build()
    }
}
