#include "PluginEditor.h"
#include "UiFonts.h"

#include <cmath>

using namespace juce;
using namespace pulsescope;

//==============================================================================
class PulseScopeAudioProcessorEditor::PillButton : public Button
{
public:
    enum class Kind { Primary, Record, Ghost, Neutral };
    enum class Icon { None, RecordDot, StopSquare };

    PillButton (const String& buttonText, Kind kindToUse)
        : Button (buttonText), kind (kindToUse)
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    Kind kind;
    Icon icon = Icon::None;
    bool active = false;

    void paintButton (Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        auto bounds = getLocalBounds().toFloat();
        const bool enabled = isEnabled();
        const bool hover = enabled && shouldDrawButtonAsHighlighted;
        const bool pressed = enabled && shouldDrawButtonAsDown;
        const float radius = 12.0f;

        if (pressed)
            bounds = bounds.reduced (0.5f).translated (0.0f, 1.0f);

        const auto fill = bounds.reduced (0.5f);

        Colour fillTop, fillBottom, borderColour, textColour, iconColour;
        bool useGradient = false;

        switch (kind)
        {
            case Kind::Primary:
                if (! enabled)
                {
                    fillTop = fillBottom = Colour::fromRGB (23, 28, 48);
                    borderColour = Colours::white.withAlpha (0.06f);
                    textColour = Colour::fromRGB (86, 96, 128);
                }
                else
                {
                    fillTop = Colour::fromRGB (42, 229, 255);
                    fillBottom = Colour::fromRGB (139, 92, 255);
                    if (hover)
                    {
                        fillTop = fillTop.brighter (0.10f);
                        fillBottom = fillBottom.brighter (0.10f);
                    }
                    if (pressed)
                    {
                        fillTop = fillTop.darker (0.08f);
                        fillBottom = fillBottom.darker (0.08f);
                    }
                    textColour = Colour::fromRGB (5, 10, 24);
                    borderColour = Colours::transparentBlack;
                    useGradient = true;

                    g.setColour (Colour::fromRGB (70, 90, 255).withAlpha (0.30f));
                    g.fillRoundedRectangle (fill.translated (0.0f, 4.0f).reduced (5.0f, 0.0f), radius);
                }
                break;

            case Kind::Record:
                if (active)
                {
                    fillTop = Colour::fromRGB (255, 61, 104);
                    fillBottom = Colour::fromRGB (255, 122, 69);
                    if (hover)
                    {
                        fillTop = fillTop.brighter (0.08f);
                        fillBottom = fillBottom.brighter (0.08f);
                    }
                    if (pressed)
                    {
                        fillTop = fillTop.darker (0.08f);
                        fillBottom = fillBottom.darker (0.08f);
                    }
                    textColour = Colours::white;
                    iconColour = Colours::white;
                    borderColour = Colours::transparentBlack;
                    useGradient = true;

                    g.setColour (Colour::fromRGB (255, 61, 104).withAlpha (0.28f));
                    g.fillRoundedRectangle (fill.translated (0.0f, 4.0f).reduced (5.0f, 0.0f), radius);
                }
                else if (! enabled)
                {
                    fillTop = fillBottom = Colour::fromRGB (21, 26, 44);
                    borderColour = Colours::white.withAlpha (0.06f);
                    textColour = Colour::fromRGB (86, 96, 128);
                    iconColour = textColour;
                }
                else
                {
                    fillTop = fillBottom = Colour::fromRGB (255, 77, 109).withAlpha (hover ? 0.20f : 0.11f);
                    borderColour = Colour::fromRGB (255, 77, 109).withAlpha (hover ? 0.75f : 0.50f);
                    textColour = Colour::fromRGB (255, 150, 168);
                    iconColour = Colour::fromRGB (255, 92, 122);
                }
                break;

            case Kind::Ghost:
                if (! enabled)
                {
                    fillTop = fillBottom = Colours::transparentBlack;
                    borderColour = Colours::white.withAlpha (0.05f);
                    textColour = Colour::fromRGB (86, 96, 128);
                }
                else
                {
                    fillTop = fillBottom = Colours::white.withAlpha (pressed ? 0.05f : (hover ? 0.075f : 0.035f));
                    borderColour = Colours::white.withAlpha (hover ? 0.15f : 0.09f);
                    textColour = Colour::fromRGB (199, 208, 234);
                }
                break;

            case Kind::Neutral:
            default:
                if (! enabled)
                {
                    fillTop = fillBottom = Colour::fromRGB (17, 21, 38);
                    borderColour = Colours::white.withAlpha (0.05f);
                    textColour = Colour::fromRGB (86, 96, 128);
                }
                else
                {
                    fillTop = fillBottom = Colour::fromRGB (21, 26, 45).brighter (pressed ? 0.0f : (hover ? 0.08f : 0.0f));
                    borderColour = Colours::white.withAlpha (hover ? 0.16f : 0.10f);
                    textColour = Colour::fromRGB (220, 228, 250);
                }
                break;
        }

        Path shape;
        shape.addRoundedRectangle (fill, radius);

        if (useGradient)
        {
            g.setGradientFill (ColourGradient (fillTop, fill.getX(), fill.getY(),
                                               fillBottom, fill.getRight(), fill.getBottom(), false));
            g.fillPath (shape);
        }
        else
        {
            g.setColour (fillTop);
            g.fillPath (shape);
        }

        if (! borderColour.isTransparent())
        {
            g.setColour (borderColour);
            g.drawRoundedRectangle (fill.reduced (0.5f), radius, 1.0f);
        }

        const auto text = getButtonText();
        const auto textFont = (kind == Kind::Primary)
                                  ? ui::font (15.5f, ui::Weight::Bold, 0.025f)
                                  : (kind == Kind::Record ? ui::font (14.5f, ui::Weight::Bold, 0.02f)
                                                          : ui::font (14.0f, ui::Weight::Medium, 0.015f));
        g.setFont (textFont);

        if (icon != Icon::None)
        {
            const float textWidth = GlyphArrangement::getStringWidth (textFont, text);
            const float totalWidth = 10.0f + 9.0f + textWidth;
            const float startX = fill.getCentreX() - totalWidth * 0.5f;
            const float centreY = fill.getCentreY();

            g.setColour (iconColour);

            if (icon == Icon::RecordDot)
                g.fillEllipse (startX, centreY - 5.0f, 10.0f, 10.0f);
            else
                g.fillRoundedRectangle (startX, centreY - 5.0f, 10.0f, 10.0f, 2.2f);

            g.setColour (textColour);
            g.drawText (text, Rectangle<float> (startX + 19.0f, fill.getY(), textWidth + 12.0f, fill.getHeight()),
                        Justification::centredLeft, false);
        }
        else
        {
            g.setColour (textColour);
            g.drawText (text, fill, Justification::centred, false);
        }
    }
};

//==============================================================================
class PulseScopeAudioProcessorEditor::PreviewComponent : public Component
{
public:
    PreviewComponent()
    {
        setInterceptsMouseClicks (false, false);
    }

    void setImage (const Image& newImage)
    {
        image = newImage;
    }

    void setRecording (bool shouldBeRecording)
    {
        if (recording != shouldBeRecording)
        {
            recording = shouldBeRecording;
            repaint();
        }
    }

    void paint (Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();

        Path clip;
        clip.addRoundedRectangle (bounds, 16.0f);

        g.saveState();
        g.reduceClipRegion (clip);

        g.setColour (Colours::black);
        g.fillRect (bounds);

        if (image.isValid())
        {
            g.drawImage (image, bounds, RectanglePlacement::stretchToFit, false);
        }
        else
        {
            ColourGradient placeholder (Colour::fromRGB (14, 16, 38), bounds.getCentreX(), bounds.getCentreY(),
                                        Colour::fromRGB (3, 4, 12), bounds.getCentreX(), bounds.getBottom(), true);
            g.setGradientFill (placeholder);
            g.fillRect (bounds);
            g.setColour (Colour::fromRGB (110, 122, 160));
            g.setFont (ui::font (14.0f, ui::Weight::Medium, 0.10f));
            g.drawText ("VORSCHAU WIRD GELADEN", bounds, Justification::centred, false);
        }

        // Darken the top edge a little so the chips stay readable on bright frames.
        ColourGradient topFade (Colours::black.withAlpha (0.42f), 0.0f, 0.0f,
                                Colours::transparentBlack, 0.0f, 74.0f, false);
        g.setGradientFill (topFade);
        g.fillRect (0.0f, 0.0f, bounds.getWidth(), 74.0f);

        const float chipHeight = 26.0f;
        const float chipY = 14.0f;
        const float chipX = 14.0f;
        const auto chipFont = ui::font (11.5f, ui::Weight::Bold, 0.12f);
        const String liveText = recording ? "REC" : "LIVE";
        const float liveTextWidth = GlyphArrangement::getStringWidth (chipFont, liveText);
        const float liveChipWidth = 12.0f + 7.0f + 8.0f + liveTextWidth + 12.0f;
        const Rectangle<float> liveChip (chipX, chipY, liveChipWidth, chipHeight);

        g.setColour (recording ? Colour::fromRGB (255, 61, 104).withAlpha (0.26f) : Colours::black.withAlpha (0.46f));
        g.fillRoundedRectangle (liveChip, chipHeight * 0.5f);
        g.setColour (recording ? Colour::fromRGB (255, 90, 120).withAlpha (0.55f) : Colours::white.withAlpha (0.13f));
        g.drawRoundedRectangle (liveChip.reduced (0.5f), chipHeight * 0.5f, 1.0f);

        const float pulse = 0.62f + 0.38f * std::sin (static_cast<float> (Time::getMillisecondCounterHiRes()) * 0.008f);
        g.setColour (recording ? Colour::fromRGB (255, 80, 110).withAlpha (pulse) : Colour::fromRGB (46, 231, 255));
        g.fillEllipse (chipX + 12.0f, chipY + chipHeight * 0.5f - 3.5f, 7.0f, 7.0f);

        g.setColour (recording ? Colour::fromRGB (255, 225, 231) : Colour::fromRGB (232, 240, 255));
        g.setFont (chipFont);
        g.drawText (liveText, Rectangle<float> (chipX + 27.0f, chipY, liveChipWidth - 27.0f, chipHeight),
                    Justification::centredLeft, false);

        const String previewText = "VORSCHAU";
        const float previewWidth = GlyphArrangement::getStringWidth (chipFont, previewText) + 24.0f;
        const Rectangle<float> previewChip (bounds.getWidth() - 14.0f - previewWidth, chipY, previewWidth, chipHeight);

        g.setColour (Colours::black.withAlpha (0.42f));
        g.fillRoundedRectangle (previewChip, chipHeight * 0.5f);
        g.setColour (Colours::white.withAlpha (0.11f));
        g.drawRoundedRectangle (previewChip.reduced (0.5f), chipHeight * 0.5f, 1.0f);
        g.setColour (Colour::fromRGB (190, 201, 228));
        g.setFont (ui::font (11.0f, ui::Weight::Medium, 0.12f));
        g.drawText (previewText, previewChip, Justification::centred, false);

        g.restoreState();

        g.setColour (Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 16.0f, 1.0f);
    }

private:
    Image image;
    bool recording = false;
};

//==============================================================================
PulseScopeAudioProcessorEditor::PulseScopeAudioProcessorEditor (PulseScopeAudioProcessor& processorToUse)
    : AudioProcessorEditor (&processorToUse),
      processor (processorToUse)
{
    setOpaque (true);
    setResizable (false, false);
    setSize (920, 720);

    ffmpegPath = VideoExport::findFfmpeg();

    preview = std::make_unique<PreviewComponent>();
    addAndMakeVisible (*preview);

    recordButton = std::make_unique<PillButton> ("Aufnahme", PillButton::Kind::Record);
    recordButton->icon = PillButton::Icon::RecordDot;
    recordButton->onClick = [this] { handleRecordClick(); };
    addAndMakeVisible (*recordButton);

    discardButton = std::make_unique<PillButton> ("Verwerfen", PillButton::Kind::Ghost);
    discardButton->onClick = [this] { handleDiscardClick(); };
    addAndMakeVisible (*discardButton);

    lengthButton = std::make_unique<PillButton> ("Länge: Gesamt", PillButton::Kind::Neutral);
    lengthButton->onClick = [this] { handleLengthClick(); };
    addAndMakeVisible (*lengthButton);

    exportButton = std::make_unique<PillButton> ("Video exportieren", PillButton::Kind::Primary);
    exportButton->onClick = [this] { handleExportClick(); };
    addAndMakeVisible (*exportButton);

    liveSampleRate = processor.getCurrentSampleRate();
    liveAnalyzer.prepare (liveSampleRate);
    liveEngine.reset();

    updateControls();
    startTimerHz (30);
}

PulseScopeAudioProcessorEditor::~PulseScopeAudioProcessorEditor()
{
    stopTimer();
    fileChooser.reset();
    exporter.cancel();
}

void PulseScopeAudioProcessorEditor::resized()
{
    preview->setBounds (28, 84, 864, 486);

    recordButton->setBounds (28, 586, 170, 44);
    discardButton->setBounds (208, 586, 108, 44);
    lengthButton->setBounds (326, 586, 184, 44);
    exportButton->setBounds (692, 586, 200, 44);
}

//==============================================================================
void PulseScopeAudioProcessorEditor::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (Colour::fromRGB (7, 8, 18));
    g.fillRect (bounds);

    // Soft ambient light in the top-left and bottom-right corners.
    const Colour violet = Colour::fromHSV (0.74f, 0.80f, 0.95f, 1.0f);
    ColourGradient glowA (violet.withAlpha (0.16f), 0.0f, 0.0f, violet.withAlpha (0.0f), 560.0f, 0.0f, true);
    g.setGradientFill (glowA);
    g.fillRect (0.0f, 0.0f, 560.0f, 380.0f);

    const Colour cyan = Colour::fromHSV (0.53f, 0.85f, 0.95f, 1.0f);
    ColourGradient glowB (cyan.withAlpha (0.09f), bounds.getWidth(), bounds.getHeight(),
                          cyan.withAlpha (0.0f), bounds.getWidth() - 520.0f, bounds.getHeight(), true);
    g.setGradientFill (glowB);
    g.fillRect (bounds.getWidth() - 520.0f, bounds.getHeight() - 380.0f, 520.0f, 380.0f);

    // Logo mark.
    const Rectangle<float> logo (28.0f, 23.0f, 38.0f, 38.0f);
    ColourGradient logoGradient (Colour::fromRGB (42, 229, 255), logo.getX(), logo.getY(),
                                 Colour::fromRGB (139, 92, 255), logo.getRight(), logo.getBottom(), false);
    g.setGradientFill (logoGradient);
    g.fillRoundedRectangle (logo, 11.0f);
    g.setColour (Colours::white.withAlpha (0.18f));
    g.drawRoundedRectangle (logo.reduced (0.5f), 11.0f, 1.0f);

    static constexpr float barHeights[] = { 10.0f, 22.0f, 30.0f, 16.0f };

    for (int i = 0; i < 4; ++i)
    {
        const float barWidth = 3.4f;
        const float barX = logo.getX() + 9.5f + static_cast<float> (i) * 5.3f;
        const float barHeight = barHeights[i];
        g.setColour (Colour::fromRGB (5, 9, 24));
        g.fillRoundedRectangle (barX, logo.getCentreY() - barHeight * 0.5f, barWidth, barHeight, barWidth * 0.5f);
    }

    // Title and subtitle.
    g.setColour (Colour::fromRGB (244, 247, 255));
    g.setFont (ui::font (26.0f, ui::Weight::Bold, 0.06f));
    g.drawText ("PULSESCOPE", 78, 18, 320, 32, Justification::centredLeft, false);

    g.setColour (Colour::fromRGB (126, 136, 171));
    g.setFont (ui::font (11.5f, ui::Weight::Medium, 0.14f));
    g.drawText ("AUDIO-REAKTIVER VISUALIZER", 79, 48, 340, 16, Justification::centredLeft, false);

    // FFmpeg status chip on the right.
    const bool ffmpegReady = ffmpegPath.isNotEmpty();
    const String chipText = ffmpegReady ? "FFMPEG BEREIT" : "FFMPEG FEHLT";
    const auto chipFont = ui::font (11.0f, ui::Weight::Bold, 0.10f);
    const float chipTextWidth = GlyphArrangement::getStringWidth (chipFont, chipText);
    const Rectangle<float> chip (892.0f - (chipTextWidth + 42.0f), 28.0f, chipTextWidth + 42.0f, 28.0f);

    g.setColour (Colours::white.withAlpha (0.04f));
    g.fillRoundedRectangle (chip, 14.0f);
    g.setColour (Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (chip.reduced (0.5f), 14.0f, 1.0f);

    g.setColour (ffmpegReady ? Colour::fromRGB (61, 245, 165) : Colour::fromRGB (255, 181, 71));
    g.fillEllipse (chip.getX() + 13.0f, chip.getCentreY() - 3.5f, 7.0f, 7.0f);

    g.setColour (ffmpegReady ? Colour::fromRGB (190, 220, 220) : Colour::fromRGB (255, 209, 150));
    g.setFont (chipFont);
    g.drawText (chipText, chip.withTrimmedLeft (27.0f), Justification::centredLeft, false);

    // Footer divider and footer.
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (637, 28.0f, 892.0f);

    paintFooter (g);
}

void PulseScopeAudioProcessorEditor::paintFooter (Graphics& g) const
{
    const float dotX = 33.0f;
    const float dotY = 659.0f;

    Colour dotColour = Colour::fromRGB (46, 231, 255);

    if (footerMode == 1)
        dotColour = Colour::fromRGB (255, 77, 109);
    else if (footerMode == 3)
        dotColour = Colour::fromRGB (139, 120, 255);
    else if (footerMode == 4)
        dotColour = Colour::fromRGB (61, 245, 165);

    g.setColour (dotColour.withAlpha (0.18f));
    g.fillEllipse (dotX - 8.0f, dotY - 8.0f, 16.0f, 16.0f);
    g.setColour (dotColour);
    g.fillEllipse (dotX - 4.0f, dotY - 4.0f, 8.0f, 8.0f);

    g.setColour (footerMode == 1 ? Colour::fromRGB (255, 214, 222) : Colour::fromRGB (197, 206, 232));
    g.setFont (ui::font (14.0f, ui::Weight::Medium, 0.01f));
    g.drawText (footerLeft, Rectangle<float> (46.0f, 642.0f, 588.0f, 34.0f), Justification::centredLeft, true);

    if (footerMode == 3)
    {
        const float trackX = 650.0f;
        const float trackY = 656.0f;
        const float trackWidth = 168.0f;
        const float trackHeight = 6.0f;

        g.setColour (Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (trackX, trackY, trackWidth, trackHeight, 3.0f);

        const float progress = jlimit (0.0f, 1.0f, footerProgress);
        const float fillWidth = jmax (6.0f, trackWidth * progress);

        ColourGradient barGradient (Colour::fromRGB (42, 229, 255), trackX, trackY,
                                    Colour::fromRGB (139, 92, 255), trackX + trackWidth, trackY, false);
        g.setGradientFill (barGradient);
        g.fillRoundedRectangle (trackX, trackY, fillWidth, trackHeight, 3.0f);

        g.setColour (Colour::fromRGB (232, 238, 255));
        g.setFont (ui::font (13.0f, ui::Weight::Bold, 0.02f));
        g.drawText (footerRight, Rectangle<float> (828.0f, 642.0f, 64.0f, 34.0f), Justification::centredRight, false);
    }
    else
    {
        Colour rightColour = Colour::fromRGB (126, 136, 171);

        if (footerMode == 1)
            rightColour = Colour::fromRGB (255, 170, 185);
        else if (footerMode == 2)
            rightColour = Colour::fromRGB (120, 225, 245);
        else if (footerMode == 4)
            rightColour = Colour::fromRGB (61, 245, 165);

        g.setColour (rightColour);

        if (footerMode == 0)
            g.setFont (ui::font (12.5f, ui::Weight::Medium, 0.04f));
        else if (footerMode == 1)
            g.setFont (ui::font (13.5f, ui::Weight::Medium, 0.02f));
        else
            g.setFont (ui::font (11.5f, ui::Weight::Bold, 0.11f));

        g.drawText (footerRight, Rectangle<float> (640.0f, 642.0f, 252.0f, 34.0f), Justification::centredRight, false);
    }
}

//==============================================================================
void PulseScopeAudioProcessorEditor::timerCallback()
{
    if (exportActive)
    {
        VideoExportResult result;

        if (exporter.takeFinished (result))
        {
            exportActive = false;

            if (result.ok)
            {
                exportSucceeded = true;
                lastExportFileName = File (result.message).getFileName();
            }
            else if (! result.cancelled)
            {
                exportSucceeded = false;
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon,
                                                  "Export fehlgeschlagen",
                                                  result.message,
                                                  "OK",
                                                  this);
            }

            updateControls();
        }
    }

    const bool recordingNow = processor.isRecording();
    const bool hasRecordingNow = processor.getRecordedFrames() > 0;
    const bool limitNow = processor.isLimitReached();

    if (recordingNow != lastRecordingState || hasRecordingNow != lastHasRecording || limitNow != lastLimitReached)
        updateControls();

    // Also render when the editor has no desktop peer yet (used by the offline snapshot tool).
    if (isShowing() || ! isOnDesktop())
    {
        renderPreview();
        preview->repaint();
    }

    refreshFooter();
}

void PulseScopeAudioProcessorEditor::renderPreview()
{
    const double sampleRate = processor.getCurrentSampleRate();

    if (std::abs (sampleRate - liveSampleRate) > 0.5)
    {
        liveSampleRate = sampleRate;
        liveAnalyzer.prepare (sampleRate);
        liveEngine.reset();
        lastPreviewTimeMs = 0.0;
    }

    const int width = preview->getWidth();
    const int height = preview->getHeight();

    if (width <= 0 || height <= 0)
        return;

    if (previewImage.getWidth() != width || previewImage.getHeight() != height)
        previewImage = Image (Image::ARGB, width, height, true);

    const double nowMs = Time::getMillisecondCounterHiRes();
    const double dt = lastPreviewTimeMs > 0.0 ? jlimit (0.001, 0.08, (nowMs - lastPreviewTimeMs) / 1000.0) : (1.0 / 30.0);
    lastPreviewTimeMs = nowMs;

    processor.readLiveWindow (liveWindow, kAnalysisWindow);

    AudioFeatures features;
    liveAnalyzer.analyze (liveWindow.data(), static_cast<int> (liveWindow.size()), dt, features);
    liveEngine.update (features, dt);

    {
        Graphics g (previewImage);
        liveEngine.render (g, width, height);
    }

    preview->setImage (previewImage);
}

void PulseScopeAudioProcessorEditor::updateControls()
{
    const bool recordingNow = processor.isRecording();
    const bool hasRecordingNow = processor.getRecordedFrames() > 0;
    const bool working = exportActive || exporter.isWorking();

    recordButton->active = recordingNow;
    recordButton->icon = recordingNow ? PillButton::Icon::StopSquare : PillButton::Icon::RecordDot;
    recordButton->setButtonText (recordingNow ? "Stopp" : "Aufnahme");
    recordButton->setEnabled (! working);

    discardButton->setEnabled (hasRecordingNow && ! recordingNow && ! working);

    lengthButton->setEnabled (hasRecordingNow && ! recordingNow && ! working);
    static const char* const lengthLabels[] = { "Länge: Gesamt", "Länge: 15 s", "Länge: 30 s", "Länge: 60 s" };
    lengthButton->setButtonText (lengthLabels[jlimit (0, 3, lengthIndex)]);

    exportButton->setEnabled (hasRecordingNow && ! recordingNow && ! working);
    exportButton->setButtonText (exportActive ? "Export läuft …" : "Video exportieren");

    preview->setRecording (recordingNow);

    lastRecordingState = recordingNow;
    lastHasRecording = hasRecordingNow;
    lastLimitReached = processor.isLimitReached();

    recordButton->repaint();
    discardButton->repaint();
    lengthButton->repaint();
    exportButton->repaint();

    refreshFooter (true);
}

void PulseScopeAudioProcessorEditor::refreshFooter (bool force)
{
    String left;
    String right;
    int mode = 0;
    float progress = -1.0f;

    if (exportActive)
    {
        mode = 3;
        progress = jlimit (0.0f, 1.0f, exporter.getProgress());
        left = "Video wird gerendert …";
        right = String (roundToInt (progress * 100.0f)) + " %";
    }
    else if (processor.isRecording())
    {
        mode = 1;
        left = "Aufnahme läuft – spiele dein Audio in FL Studio ab.";
        right = formatTime (processor.getRecordedSeconds()) + " / " + formatTime (processor.getMaxRecordSeconds());
    }
    else if (exportSucceeded)
    {
        mode = 4;
        left = "Export gespeichert: " + lastExportFileName;
        right = "GESPEICHERT";
        progress = 1.0f;
    }
    else if (processor.getRecordedFrames() > 0)
    {
        mode = 2;
        left = "Aufnahme bereit: " + formatTime (processor.getRecordedSeconds()) + " – wähle eine Länge und exportiere.";
        right = "BEREIT FÜR EXPORT";
    }
    else
    {
        mode = 0;
        left = "So geht's: Aufnahme starten, FL Studio abspielen, Video exportieren.";
        right = "1080p · 30 FPS";
    }

    const bool changed = force || mode != footerMode || left != footerLeft || right != footerRight
                         || (mode == 3 && std::abs (progress - footerProgress) > 0.002f);

    if (! changed)
        return;

    footerMode = mode;
    footerLeft = left;
    footerRight = right;
    footerProgress = progress;

    repaint (0, 636, getWidth(), getHeight() - 636);
}

//==============================================================================
void PulseScopeAudioProcessorEditor::handleRecordClick()
{
    if (exportActive || exporter.isWorking())
        return;

    if (processor.isRecording())
    {
        processor.stopRecording();
    }
    else
    {
        exportSucceeded = false;
        lastExportFileName.clear();
        processor.startRecording();
    }

    updateControls();
}

void PulseScopeAudioProcessorEditor::handleDiscardClick()
{
    if (exportActive || exporter.isWorking() || processor.isRecording())
        return;

    processor.discardRecording();
    exportSucceeded = false;
    lastExportFileName.clear();
    updateControls();
}

void PulseScopeAudioProcessorEditor::handleLengthClick()
{
    if (exportActive || exporter.isWorking() || processor.isRecording())
        return;

    lengthIndex = (lengthIndex + 1) % 4;
    updateControls();
}

void PulseScopeAudioProcessorEditor::handleExportClick()
{
    if (exportActive || exporter.isWorking() || processor.isRecording())
        return;

    if (processor.getRecordedFrames() <= 0)
        return;

    if (ffmpegPath.isEmpty())
        ffmpegPath = VideoExport::findFfmpeg();

    if (ffmpegPath.isEmpty())
    {
        AlertWindow::showMessageBoxAsync (
            MessageBoxIconType::WarningIcon,
            "FFmpeg fehlt",
            "PulseScope braucht FFmpeg für den Video-Export.\n\n"
            "Windows: Öffne die Eingabeaufforderung und führe aus:\n"
            "winget install Gyan.FFmpeg\n\n"
            "Starte danach FL Studio neu. Alternativ kannst du ffmpeg.exe in den FL-Studio-Ordner legen "
            "oder die Umgebungsvariable PULSESCOPE_FFMPEG auf die ffmpeg.exe setzen.",
            "OK",
            this);
        return;
    }

    File directory = File::getSpecialLocation (File::userMusicDirectory);

    if (! directory.isDirectory())
        directory = File::getSpecialLocation (File::userHomeDirectory);

    const String defaultName = "PulseScope_" + Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".mp4";
    fileChooser = std::make_unique<FileChooser> ("Video speichern", directory.getChildFile (defaultName), "*.mp4");

    Component::SafePointer<PulseScopeAudioProcessorEditor> safeThis (this);
    auto* chooser = fileChooser.get();

    chooser->launchAsync (FileBrowserComponent::saveMode
                              | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [safeThis] (const FileChooser& fc)
                          {
                              if (safeThis == nullptr)
                                  return;

                              const auto chosenFile = fc.getResult();

                              if (chosenFile != File {})
                                  safeThis->startExport (chosenFile);
                          });
}

void PulseScopeAudioProcessorEditor::startExport (const File& targetFile)
{
    if (exportActive || exporter.isWorking())
        return;

    double sampleRate = 0.0;
    int numFrames = 0;
    auto audio = processor.createExportAudio (selectedTailSeconds(), sampleRate, numFrames);

    if (numFrames <= 0 || audio.empty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon,
                                          "Export nicht möglich",
                                          "Es sind keine Audiodaten für den Export vorhanden.",
                                          "OK",
                                          this);
        updateControls();
        return;
    }

    File target = targetFile;

    if (! target.getFileName().endsWithIgnoreCase (".mp4"))
        target = target.withFileExtension (".mp4");

    VideoExportRequest request;
    request.audio = std::move (audio);
    request.sampleRate = sampleRate;
    request.outputFile = target;
    request.ffmpegPath = ffmpegPath;

    exportSucceeded = false;
    lastExportFileName.clear();

    if (! exporter.start (std::move (request)))
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon,
                                          "Export nicht möglich",
                                          "Der vorherige Export läuft noch. Bitte warte einen Moment.",
                                          "OK",
                                          this);
        return;
    }

    exportActive = true;
    updateControls();
}

double PulseScopeAudioProcessorEditor::selectedTailSeconds() const noexcept
{
    switch (lengthIndex)
    {
        case 1: return 15.0;
        case 2: return 30.0;
        case 3: return 60.0;
        case 0:
        default: return 0.0; // whole take
    }
}

String PulseScopeAudioProcessorEditor::formatTime (double seconds)
{
    const int totalTenths = jmax (0, static_cast<int> (std::floor (seconds * 10.0 + 0.0001)));
    const int minutes = totalTenths / 600;
    const int wholeSeconds = (totalTenths / 10) % 60;
    const int tenths = totalTenths % 10;

    return String (minutes) + ":" + String (wholeSeconds).paddedLeft ('0', 2) + "." + String (tenths);
}
