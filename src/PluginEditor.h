#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>

#include "PluginProcessor.h"
#include "AudioAnalyzer.h"
#include "VisualEngine.h"
#include "VideoExporter.h"

class PulseScopeAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit PulseScopeAudioProcessorEditor (PulseScopeAudioProcessor& processorToUse);
    ~PulseScopeAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class PillButton;
    class PreviewComponent;

    void timerCallback() override;
    void updateControls();
    void renderPreview();
    void refreshFooter (bool force = false);
    void paintFooter (juce::Graphics& g) const;

    void handleRecordClick();
    void handleDiscardClick();
    void handleLengthClick();
    void handleExportClick();
    void startExport (const juce::File& targetFile);

    double selectedTailSeconds() const noexcept;
    static juce::String formatTime (double seconds);

    PulseScopeAudioProcessor& processor;
    pulsescope::VideoExporter exporter;
    juce::String ffmpegPath;
    std::unique_ptr<juce::FileChooser> fileChooser;

    std::unique_ptr<PillButton> recordButton;
    std::unique_ptr<PillButton> discardButton;
    std::unique_ptr<PillButton> lengthButton;
    std::unique_ptr<PillButton> exportButton;
    std::unique_ptr<PreviewComponent> preview;

    pulsescope::AudioAnalyzer liveAnalyzer;
    pulsescope::VisualEngine liveEngine;
    juce::Image previewImage;
    std::vector<float> liveWindow;
    double lastPreviewTimeMs = 0.0;
    double liveSampleRate = 0.0;

    int lengthIndex = 0; // 0 = whole take, 1 = 15 s, 2 = 30 s, 3 = 60 s
    bool exportActive = false;
    bool exportSucceeded = false;
    juce::String lastExportFileName;

    bool lastRecordingState = false;
    bool lastHasRecording = false;
    bool lastLimitReached = false;

    // Cached footer content so only the footer is repainted during progress updates.
    juce::String footerLeft;
    juce::String footerRight;
    int footerMode = -1;
    float footerProgress = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PulseScopeAudioProcessorEditor)
};
