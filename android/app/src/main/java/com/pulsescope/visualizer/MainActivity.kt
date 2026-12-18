package com.pulsescope.visualizer

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.ColorStateList
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Shader
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.provider.OpenableColumns
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import kotlin.math.roundToInt

/**
 * PulseScope for Android: live audio-reactive visualizer with recording and
 * MP4 video export. Use the microphone or pick a song from the phone. Same
 * analyzer and visual engine as the PulseScope VST3 plugin for FL Studio.
 */
class MainActivity : Activity() {

    private enum class Mode { NONE, MIC, FILE }

    private lateinit var visualizerView: VisualizerView
    private lateinit var bottomPanel: LinearLayout
    private lateinit var statusChip: TextView
    private lateinit var statusDot: View
    private lateinit var statusText: TextView
    private lateinit var micButton: TextView
    private lateinit var openButton: TextView
    private lateinit var recordButton: TextView
    private lateinit var exportButton: TextView
    private lateinit var trackRow: LinearLayout
    private lateinit var trackNameView: TextView
    private lateinit var trackTimeView: TextView
    private lateinit var pauseButton: TextView
    private lateinit var closeButton: TextView

    private val ring = AudioRing()
    private val micSource = MicSource(ring)
    private val audioRecorder = AudioRecorder()
    private lateinit var filePlayer: AudioFilePlayer

    private var mode = Mode.NONE
    private var currentUri: Uri? = null
    private var currentName: String = ""
    private var trackDurationMs = 0L
    private var fileFinished = false
    private var fileReady = false
    private var activeSampleRate = 48000
    private var pendingMicStart = false
    private var customStatus: String? = null

    private var recordingUiActive = false
    private var lastRecUiAt = 0L
    private var exporting = false
    private var exportProgress = 0f

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        window.statusBarColor = Color.TRANSPARENT
        window.navigationBarColor = Color.TRANSPARENT
        setupFullscreen()

        ring.recorder = audioRecorder

        filePlayer = AudioFilePlayer(applicationContext, ring) { event ->
            runOnUiThread { handlePlayerEvent(event) }
        }

        val root = FrameLayout(this)
        visualizerView = VisualizerView(this, ring)
        root.addView(visualizerView, FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))

        val topBar = buildTopBar()
        root.addView(topBar, FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply {
            gravity = Gravity.TOP
            setMargins(dp(18), dp(18), dp(18), 0)
        })

        bottomPanel = buildBottomPanel()
        root.addView(bottomPanel, FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply {
            gravity = Gravity.BOTTOM
            setMargins(dp(14), 0, dp(14), dp(16))
        })

        bottomPanel.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
            visualizerView.bottomInsetPx = (bottomPanel.height + dp(22)).toFloat()
        }

        visualizerView.onFrame = { onVisualFrame() }

        setContentView(root)
        updateUi()
    }

    override fun onStart() {
        super.onStart()
        visualizerView.start()
    }

    override fun onStop() {
        visualizerView.stop()
        stopRecordingInternal()
        if (mode == Mode.MIC) {
            stopMicInternal()
            mode = Mode.NONE
            updateUi()
        } else if (mode == Mode.FILE && !fileFinished && !filePlayer.isPaused) {
            filePlayer.pause()
            ring.reset()
            updateUi()
        }
        super.onStop()
    }

    override fun onDestroy() {
        stopRecordingInternal()
        micSource.stop()
        filePlayer.stop()
        super.onDestroy()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) setupFullscreen()
    }

    private fun setupFullscreen() {
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let {
                it.hide(WindowInsets.Type.systemBars())
                it.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_FULLSCREEN
                or View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY)
        }
    }

    // -------------------------------------------------------------------------
    // User interface
    // -------------------------------------------------------------------------

    private fun buildTopBar(): LinearLayout {
        val bar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }

        bar.addView(LogoView(this), LinearLayout.LayoutParams(dp(38), dp(38)))

        val titles = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(10), 0, 0, 0)
        }

        val title = TextView(this).apply {
            text = "PULSESCOPE"
            setTextColor(0xFFF4F7FF.toInt())
            textSize = 20f
            letterSpacing = 0.08f
            typeface = Typeface.create("sans-serif", Typeface.BOLD)
            includeFontPadding = false
        }
        val subtitle = TextView(this).apply {
            text = "AUDIO-REAKTIVER VISUALIZER"
            setTextColor(0xFF7E88AB.toInt())
            textSize = 9f
            letterSpacing = 0.16f
            typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            includeFontPadding = false
            setPadding(0, dp(3), 0, 0)
        }
        titles.addView(title)
        titles.addView(subtitle)
        bar.addView(titles, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))

        statusChip = TextView(this).apply {
            text = "BEREIT"
            textSize = 10f
            letterSpacing = 0.1f
            typeface = Typeface.create("sans-serif", Typeface.BOLD)
            setTextColor(0xFFC7D0EA.toInt())
            includeFontPadding = false
            setPadding(dp(13), dp(7), dp(13), dp(7))
            gravity = Gravity.CENTER
        }
        bar.addView(statusChip, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        return bar
    }

    private fun buildBottomPanel(): LinearLayout {
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = dp(20).toFloat()
                setColor(0xE60B0E22.toInt())
                setStroke(dp(1), 0x1FFFFFFF)
            }
            setPadding(dp(14), dp(12), dp(14), dp(12))
        }

        // Track info row (visible when an audio file is loaded).
        trackRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            visibility = View.GONE
            setPadding(dp(2), 0, 0, dp(10))
        }

        trackNameView = TextView(this).apply {
            setTextColor(0xFFE8EEFF.toInt())
            textSize = 13f
            typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            maxLines = 1
            ellipsize = android.text.TextUtils.TruncateAt.END
        }
        trackTimeView = TextView(this).apply {
            setTextColor(0xFF7E88AB.toInt())
            textSize = 11f
            typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            setPadding(dp(8), 0, dp(10), 0)
        }
        pauseButton = TextView(this).apply {
            text = "Pause"
            isClickable = true
            setOnClickListener { onPauseClicked() }
        }
        closeButton = TextView(this).apply {
            text = "Schließen"
            isClickable = true
            setOnClickListener { stopFile() }
        }
        trackRow.addView(trackNameView, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        trackRow.addView(trackTimeView, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        trackRow.addView(pauseButton, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply {
            marginStart = dp(2)
        })
        trackRow.addView(closeButton, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply {
            marginStart = dp(6)
        })
        panel.addView(trackRow)

        // Source buttons: microphone and music file.
        val sourceButtons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }

        micButton = TextView(this).apply {
            isClickable = true
            isFocusable = true
            gravity = Gravity.CENTER
            includeFontPadding = false
            setOnClickListener { onMicClicked() }
        }
        openButton = TextView(this).apply {
            text = "Musik öffnen"
            isClickable = true
            isFocusable = true
            gravity = Gravity.CENTER
            includeFontPadding = false
            setOnClickListener { onOpenClicked() }
        }
        sourceButtons.addView(micButton, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        sourceButtons.addView(openButton, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f).apply {
            marginStart = dp(10)
        })
        panel.addView(sourceButtons)

        // Recording and video export row.
        val actionButtons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }

        recordButton = TextView(this).apply {
            isClickable = true
            isFocusable = true
            gravity = Gravity.CENTER
            includeFontPadding = false
            setOnClickListener { onRecordClicked() }
        }
        exportButton = TextView(this).apply {
            isClickable = true
            isFocusable = true
            gravity = Gravity.CENTER
            includeFontPadding = false
            setOnClickListener { onExportClicked() }
        }
        actionButtons.addView(recordButton, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        actionButtons.addView(exportButton, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f).apply {
            marginStart = dp(10)
        })
        panel.addView(actionButtons, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT).apply {
            topMargin = dp(8)
        })

        // Footer status row.
        val footer = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(4), dp(11), dp(4), dp(2))
        }
        statusDot = View(this)
        footer.addView(statusDot, LinearLayout.LayoutParams(dp(8), dp(8)))
        statusText = TextView(this).apply {
            setTextColor(0xFFC5CEE8.toInt())
            textSize = 12f
            typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            maxLines = 2
            setPadding(dp(8), 0, dp(8), 0)
        }
        footer.addView(statusText, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        val brand = TextView(this).apply {
            text = "LIVE"
            setTextColor(0xFF7E88AB.toInt())
            textSize = 10f
            letterSpacing = 0.12f
            typeface = Typeface.create("sans-serif", Typeface.BOLD)
        }
        footer.addView(brand, LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        panel.addView(footer)

        return panel
    }

    private fun applyPrimary(tv: TextView, label: String, small: Boolean = false) {
        tv.text = label
        tv.setTextColor(0xFF050A18.toInt())
        tv.textSize = if (small) 12.5f else 14.5f
        tv.letterSpacing = 0.02f
        tv.typeface = Typeface.create("sans-serif", Typeface.BOLD)
        tv.setPadding(dp(if (small) 14 else 12), dp(if (small) 8 else 13), dp(if (small) 14 else 12), dp(if (small) 8 else 13))
        val bg = GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, intArrayOf(0xFF2AE5FF.toInt(), 0xFF8B5CFF.toInt())).apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(13).toFloat()
        }
        tv.background = ripple(bg)
    }

    private fun applyPrimaryDisabled(tv: TextView, label: String) {
        tv.text = label
        tv.setTextColor(0xFF566080.toInt())
        tv.textSize = 14.5f
        tv.letterSpacing = 0.02f
        tv.typeface = Typeface.create("sans-serif", Typeface.BOLD)
        tv.setPadding(dp(12), dp(13), dp(12), dp(13))
        val bg = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(13).toFloat()
            setColor(0xFF171C30.toInt())
            setStroke(dp(1), 0x0FFFFFFF)
        }
        tv.background = bg
    }

    private fun applyRecord(tv: TextView, active: Boolean, enabled: Boolean = true) {
        tv.text = if (active) "■ Aufnahme stoppen" else "● Aufnahme"
        tv.textSize = 14.5f
        tv.letterSpacing = 0.02f
        tv.typeface = Typeface.create("sans-serif", Typeface.BOLD)
        tv.setPadding(dp(12), dp(13), dp(12), dp(13))
        val bg: GradientDrawable
        if (!enabled) {
            bg = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = dp(13).toFloat()
                setColor(0xFF151A2C.toInt())
                setStroke(dp(1), 0x0FFFFFFF)
            }
            tv.setTextColor(0xFF566080.toInt())
            tv.background = bg
            return
        }
        if (active) {
            bg = GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, intArrayOf(0xFFFF3D68.toInt(), 0xFFFF7A45.toInt())).apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = dp(13).toFloat()
            }
            tv.setTextColor(Color.WHITE)
        } else {
            bg = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = dp(13).toFloat()
                setColor(0x2EFF4D6D)
                setStroke(dp(1), 0x8CFF4D6D.toInt())
            }
            tv.setTextColor(0xFFFF96A8.toInt())
        }
        tv.background = ripple(bg)
    }

    private fun applyNeutral(tv: TextView, label: String, small: Boolean = false) {
        tv.text = label
        tv.setTextColor(0xFFDCE4FA.toInt())
        tv.textSize = if (small) 12f else 14f
        tv.letterSpacing = 0.01f
        tv.typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
        tv.setPadding(dp(if (small) 12 else 14), dp(if (small) 7 else 13), dp(if (small) 12 else 14), dp(if (small) 7 else 13))
        val bg = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(13).toFloat()
            setColor(0xFF151A2D.toInt())
            setStroke(dp(1), 0x1AFFFFFF)
        }
        tv.background = ripple(bg)
    }

    private fun applyGhost(tv: TextView, label: String, small: Boolean = false) {
        tv.text = label
        tv.setTextColor(0xFFC7D0EA.toInt())
        tv.textSize = if (small) 12f else 14f
        tv.letterSpacing = 0.01f
        tv.typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
        tv.setPadding(dp(if (small) 12 else 14), dp(if (small) 7 else 13), dp(if (small) 12 else 14), dp(if (small) 7 else 13))
        val bg = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(13).toFloat()
            setColor(0x0AFFFFFF)
            setStroke(dp(1), 0x20FFFFFF)
        }
        tv.background = ripple(bg)
    }

    private fun ripple(bg: GradientDrawable): RippleDrawable =
        RippleDrawable(ColorStateList.valueOf(Color.argb(70, 255, 255, 255)), bg, null)

    private fun setChip(text: String, textColor: Int, dotColor: Int, fillColor: Int, strokeColor: Int) {
        statusChip.text = text
        statusChip.setTextColor(textColor)
        statusChip.background = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(14).toFloat()
            setColor(fillColor)
            setStroke(dp(1), strokeColor)
        }
        val dot = GradientDrawable().apply {
            shape = GradientDrawable.OVAL
            setColor(dotColor)
        }
        statusDot.background = dot
    }

    // -------------------------------------------------------------------------
    // State
    // -------------------------------------------------------------------------

    private fun recordingStatusText(): String =
        "Aufnahme läuft – ${formatTime(audioRecorder.durationMs())} / 2:00"

    private fun updateUi() {
        if (recordingUiActive && !audioRecorder.isRecording) {
            recordingUiActive = false
            if (audioRecorder.limitReached) customStatus = "Aufnahme-Limit erreicht (2:00)."
        }

        val recording = audioRecorder.isRecording
        val hasRecording = audioRecorder.hasRecording
        val showTrack = mode == Mode.FILE && currentUri != null
        trackRow.visibility = if (showTrack) View.VISIBLE else View.GONE

        if (exporting) {
            setChip("EXPORT LÄUFT", 0xFFBEECDD.toInt(), 0xFF2EE7FF.toInt(), 0x14FFFFFF, 0x26FFFFFF)
            statusText.text = "Video wird gerendert … ${(exportProgress * 100f).roundToInt().coerceIn(0, 100)} %"
        } else if (recording) {
            setChip("AUFNAHME", 0xFFFFB8C4.toInt(), 0xFFFF4D6D.toInt(), 0x30FF3D68, 0x8CFF4D6D.toInt())
            statusText.text = recordingStatusText()
        } else {
            when (mode) {
                Mode.MIC -> {
                    setChip("MIKROFON AKTIV", 0xFFFFB8C4.toInt(), 0xFFFF4D6D.toInt(), 0x30FF3D68, 0x8CFF4D6D.toInt())
                    statusText.text = customStatus ?: "Mikrofon aktiv – spiele Musik ab."
                }
                Mode.FILE -> {
                    if (fileFinished) {
                        setChip("WIEDERGABE ENDE", 0xFFC7D0EA.toInt(), 0xFF8B78FF.toInt(), 0x14FFFFFF, 0x26FFFFFF)
                        statusText.text = customStatus ?: recordingHint(hasRecording) ?: "Wiedergabe beendet."
                    } else if (filePlayer.isPaused) {
                        setChip("PAUSE", 0xFFD6CCFF.toInt(), 0xFF8B78FF.toInt(), 0x258B5CFF, 0x668B5CFF)
                        statusText.text = customStatus ?: recordingHint(hasRecording) ?: "Pausiert – tippe auf Weiter."
                    } else {
                        setChip("MUSIK LÄUFT", 0xFFBEECDD.toInt(), 0xFF3DF5A5.toInt(), 0x14FFFFFF, 0x26FFFFFF)
                        statusText.text = customStatus ?: "Musik läuft – das Visual reagiert auf den Song."
                    }
                }
                Mode.NONE -> {
                    if (hasRecording) {
                        setChip("AUFNAHME BEREIT", 0xFFBEECDD.toInt(), 0xFF3DF5A5.toInt(), 0x14FFFFFF, 0x26FFFFFF)
                        statusText.text = customStatus ?: recordingHint(hasRecording) ?: "Aufnahme bereit."
                    } else {
                        setChip("BEREIT", 0xFFC7D0EA.toInt(), 0xFF2EE7FF.toInt(), 0x14FFFFFF, 0x26FFFFFF)
                        statusText.text = customStatus ?: "So geht's: Mikrofon starten oder Musik öffnen."
                    }
                }
            }
        }

        applyRecord(recordButton, recording, enabled = !exporting)
        if (exporting) {
            applyPrimary(exportButton, "Export läuft …")
        } else if (hasRecording && !recording) {
            applyPrimary(exportButton, "Video exportieren")
        } else {
            applyPrimaryDisabled(exportButton, "Video exportieren")
        }

        if (showTrack) {
            applyNeutral(pauseButton, if (fileFinished) "Nochmal" else if (filePlayer.isPaused) "Weiter" else "Pause", small = true)
            applyGhost(closeButton, "Schließen", small = true)
            trackNameView.text = "♪  $currentName"
        }
    }

    private fun recordingHint(hasRecording: Boolean): String? =
        if (hasRecording && !exporting) "Aufnahme bereit: ${formatTime(audioRecorder.durationMs())} – tippe auf Video exportieren." else null

    private fun setErrorStatus(message: String) {
        customStatus = message
        updateUi()
    }

    /** Called on the UI thread after every visualizer frame. */
    private fun onVisualFrame() {
        if (audioRecorder.isRecording) {
            val now = SystemClock.elapsedRealtime()
            if (now - lastRecUiAt >= 100L) {
                lastRecUiAt = now
                if (!exporting) statusText.text = recordingStatusText()
            }
        } else if (recordingUiActive) {
            recordingUiActive = false
            if (audioRecorder.limitReached) customStatus = "Aufnahme-Limit erreicht (2:00)."
            updateUi()
        }
    }

    // -------------------------------------------------------------------------
    // Microphone
    // -------------------------------------------------------------------------

    private fun onMicClicked() {
        if (exporting) return
        customStatus = null
        if (mode == Mode.MIC) {
            stopRecordingInternal()
            stopMicInternal()
            mode = Mode.NONE
            updateUi()
            return
        }

        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
            startMic()
        } else {
            pendingMicStart = true
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), REQUEST_MIC)
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == REQUEST_MIC && pendingMicStart) {
            pendingMicStart = false
            if (grantResults.isNotEmpty() && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
                customStatus = null
                startMic()
            } else {
                setErrorStatus("Ohne Mikrofon-Berechtigung ist die Aufnahme nicht möglich.")
            }
        }
    }

    private fun startMic() {
        stopRecordingInternal()
        if (mode == Mode.FILE) stopFileInternal()
        ring.reset()
        if (!micSource.start()) {
            setErrorStatus("Mikrofon konnte nicht gestartet werden.")
            return
        }
        mode = Mode.MIC
        activeSampleRate = micSource.sampleRate
        visualizerView.prepareAudio(micSource.sampleRate)
        updateUi()
    }

    private fun stopMicInternal() {
        micSource.stop()
        ring.reset()
    }

    // -------------------------------------------------------------------------
    // Audio files
    // -------------------------------------------------------------------------

    private fun onOpenClicked() {
        if (exporting) return
        customStatus = null
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "audio/*"
        }
        try {
            startActivityForResult(intent, REQUEST_PICK_AUDIO)
        } catch (t: Throwable) {
            try {
                startActivityForResult(Intent(Intent.ACTION_GET_CONTENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "audio/*"
                }, REQUEST_PICK_AUDIO)
            } catch (t2: Throwable) {
                setErrorStatus("Keine Dateiauswahl auf diesem Gerät verfügbar.")
            }
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQUEST_PICK_AUDIO && resultCode == RESULT_OK) {
            val uri = data?.data ?: return
            startFile(uri)
        }
    }

    private fun startFile(uri: Uri) {
        if (exporting) return
        stopRecordingInternal()
        if (mode == Mode.MIC) stopMicInternal()
        filePlayer.stop()
        ring.reset()
        currentUri = uri
        currentName = displayName(uri)
        trackDurationMs = 0L
        fileFinished = false
        fileReady = false
        customStatus = null
        mode = Mode.FILE
        trackTimeView.text = "LÄDT …"
        filePlayer.start(uri)
        updateUi()
    }

    private fun handlePlayerEvent(event: AudioFilePlayer.Event) {
        when (event) {
            is AudioFilePlayer.Event.Ready -> {
                trackDurationMs = event.durationMs
                activeSampleRate = event.sampleRate
                fileReady = true
                visualizerView.prepareAudio(event.sampleRate)
                updateTrackTime(0L)
                updateUi()
            }
            is AudioFilePlayer.Event.Progress -> {
                if (mode == Mode.FILE && !fileFinished) updateTrackTime(event.positionMs)
            }
            is AudioFilePlayer.Event.Finished -> {
                stopRecordingInternal()
                if (event.durationMs > 0L) trackDurationMs = event.durationMs
                fileFinished = true
                fileReady = false
                ring.reset()
                updateTrackTime(trackDurationMs)
                updateUi()
            }
            is AudioFilePlayer.Event.Failed -> {
                stopRecordingInternal()
                val message = event.message
                stopFileInternal()
                mode = Mode.NONE
                setErrorStatus(message)
            }
        }
    }

    private fun updateTrackTime(positionMs: Long) {
        val durationPart = if (trackDurationMs > 0L) " / " + formatTime(trackDurationMs) else ""
        trackTimeView.text = formatTime(positionMs) + durationPart
    }

    private fun onPauseClicked() {
        if (exporting) return
        if (mode != Mode.FILE || currentUri == null) return

        if (fileFinished) {
            currentUri?.let { startFile(it) }
            return
        }

        customStatus = null
        if (filePlayer.isPaused) {
            filePlayer.resume()
        } else {
            stopRecordingInternal()
            filePlayer.pause()
            ring.reset()
        }
        updateUi()
    }

    private fun stopFile() {
        if (exporting) return
        stopRecordingInternal()
        stopFileInternal()
        mode = Mode.NONE
        updateUi()
    }

    private fun stopFileInternal() {
        filePlayer.stop()
        ring.reset()
        currentUri = null
        fileFinished = false
        fileReady = false
        trackDurationMs = 0L
    }

    private fun displayName(uri: Uri): String {
        var name = uri.lastPathSegment ?: "Audio"
        runCatching {
            contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) {
                    val index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (index >= 0) {
                        val value = cursor.getString(index)
                        if (!value.isNullOrEmpty()) name = value
                    }
                }
            }
        }
        return name
    }

    // -------------------------------------------------------------------------
    // Recording and video export
    // -------------------------------------------------------------------------

    private fun canRecordNow(): Boolean = when (mode) {
        Mode.MIC -> true
        Mode.FILE -> fileReady && !filePlayer.isPaused && !fileFinished
        else -> false
    }

    private fun onRecordClicked() {
        if (exporting) return

        if (audioRecorder.isRecording) {
            stopRecordingInternal()
            updateUi()
            return
        }

        if (!canRecordNow()) {
            setErrorStatus("Starte zuerst das Mikrofon oder öffne Musik, dann tippe auf Aufnahme.")
            return
        }

        customStatus = null
        audioRecorder.start(activeSampleRate)
        recordingUiActive = true
        lastRecUiAt = 0L
        updateUi()
    }

    private fun stopRecordingInternal() {
        if (audioRecorder.isRecording) audioRecorder.stop()
        recordingUiActive = false
    }

    private fun onExportClicked() {
        if (exporting || audioRecorder.isRecording || !audioRecorder.hasRecording) return

        val audio = audioRecorder.copyAudio()
        val sampleRate = audioRecorder.sampleRate
        if (audio.isEmpty() || sampleRate <= 0) return

        customStatus = null
        exporting = true
        exportProgress = 0f
        updateUi()

        Thread({
            val result = VideoExport.export(applicationContext, audio, sampleRate) { progress ->
                runOnUiThread { onExportProgress(progress) }
            }
            runOnUiThread { onExportFinished(result) }
        }, "PulseScopeExport").start()
    }

    private fun onExportProgress(progress: Float) {
        if (!exporting) return
        val clamped = progress.coerceIn(0f, 1f)
        if (clamped - exportProgress < 0.005f && clamped < 1f) return
        exportProgress = clamped
        val percent = (clamped * 100f).roundToInt().coerceIn(0, 100)
        statusText.text = "Video wird gerendert … $percent %"
        exportButton.text = "Export läuft … $percent %"
    }

    private fun onExportFinished(result: VideoExport.Result) {
        exporting = false
        exportProgress = 1f
        customStatus = result.message
        if (result.ok) {
            Toast.makeText(this, "Video gespeichert: ${result.fileName}", Toast.LENGTH_LONG).show()
        }
        updateUi()
    }

    private fun formatTime(milliseconds: Long): String {
        val totalTenths = (milliseconds.coerceAtLeast(0L) / 100L)
        val minutes = totalTenths / 600L
        val seconds = (totalTenths / 10L) % 60L
        val tenths = totalTenths % 10L
        return "$minutes:${seconds.toString().padStart(2, '0')}.$tenths"
    }

    private fun dp(value: Int): Int =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, value.toFloat(), resources.displayMetrics).roundToInt()

    // -------------------------------------------------------------------------
    // Logo mark (same four bars as the desktop plugin)
    // -------------------------------------------------------------------------

    private class LogoView(context: android.content.Context) : View(context) {
        private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG)
        private val barPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF05091A.toInt() }
        private val barHeights = floatArrayOf(10f, 22f, 30f, 16f)
        private val borderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            color = 0x2EFFFFFF
            strokeWidth = 1f
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)
            val w = width.toFloat()
            val h = height.toFloat()
            if (w <= 0f || h <= 0f) return

            val radius = w * 0.29f
            fillPaint.shader = LinearGradient(0f, 0f, w, h, 0xFF2AE5FF.toInt(), 0xFF8B5CFF.toInt(), Shader.TileMode.CLAMP)
            canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint)

            val unit = w / 38f
            val barWidth = 3.4f * unit
            val startX = 9.5f * unit
            val centreY = h * 0.5f
            for (i in 0 until 4) {
                val barHeight = barHeights[i] * unit
                val x = startX + i * 5.3f * unit
                canvas.drawRoundRect(x, centreY - barHeight * 0.5f, x + barWidth, centreY + barHeight * 0.5f,
                    barWidth * 0.5f, barWidth * 0.5f, barPaint)
            }
            canvas.drawRoundRect(0.5f, 0.5f, w - 0.5f, h - 0.5f, radius, radius, borderPaint)
            fillPaint.shader = null
        }
    }

    companion object {
        private const val REQUEST_MIC = 41
        private const val REQUEST_PICK_AUDIO = 42
    }
}
