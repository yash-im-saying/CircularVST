#pragma once

#include "../Core/TelemetryBridge.h"
#include "../Engine/AudioEngine.h"
#include "../State/PresetManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace circular
{

/**
 * Thin JUCE AudioProcessor shell delegating DSP, state, and telemetry to modular Circular subsystems.
 */
class CircularProcessor final : public juce::AudioProcessor
{
public:
    CircularProcessor();
    ~CircularProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Circular"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    [[nodiscard]] juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    [[nodiscard]] const TelemetrySnapshot& getTelemetry() const noexcept { return telemetry_; }
    [[nodiscard]] engine::AudioEngine& getAudioEngine() noexcept { return audioEngine_; }
    [[nodiscard]] state::PresetManager& getPresetManager() noexcept { return presetManager_; }

private:
    juce::UndoManager undoManager_;
    juce::AudioProcessorValueTreeState apvts_;
    TelemetrySnapshot telemetry_;
    engine::AudioEngine audioEngine_;
    state::PresetManager presetManager_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CircularProcessor)
};

} // namespace circular
