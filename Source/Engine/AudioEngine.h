#pragma once

#include "../Core/TelemetryBridge.h"
#include "../Core/Types.h"
#include "../DSP/EffectsChain.h"
#include "../DSP/EnvelopeEngine.h"
#include "../DSP/FilterEngine.h"
#include "../DSP/ModulationEngine.h"
#include "../DSP/OscillatorEngine.h"
#include "../DSP/WavetableBank.h"
#include "RoutingGraph.h"
#include "VoiceManager.h"

#include <array>
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace circular::engine
{

struct CachedParamPtrs
{
    const std::atomic<float>* voiceCount{nullptr};
    const std::atomic<float>* playMode{nullptr};
    const std::atomic<float>* notePriority{nullptr};
    const std::atomic<float>* glideMs{nullptr};
    const std::atomic<float>* ampEnvMode{nullptr};
    const std::atomic<float>* masterGainDb{nullptr};

    const std::atomic<float>* calPitchDrift{nullptr};
    const std::atomic<float>* calFilterTol{nullptr};
    const std::atomic<float>* calPanSpread{nullptr};
    const std::atomic<float>* calComponentAge{nullptr};
    const std::atomic<float>* calNoiseFloor{nullptr};
    const std::atomic<float>* calRailBias{nullptr};

    struct OscPtrs
    {
        const std::atomic<float>* waveform{nullptr};
        const std::atomic<float>* octave{nullptr};
        const std::atomic<float>* semi{nullptr};
        const std::atomic<float>* fineCt{nullptr};
        const std::atomic<float>* levelDb{nullptr};
        const std::atomic<float>* pan{nullptr};
        const std::atomic<float>* phase{nullptr};
        const std::atomic<float>* shapePos{nullptr};
        const std::atomic<float>* drift{nullptr};
        const std::atomic<float>* bypass{nullptr};
    };
    std::array<OscPtrs, kNumOscillators> osc{};

    struct FltPtrs
    {
        const std::atomic<float>* bypass{nullptr};
        const std::atomic<float>* topology{nullptr};
        const std::atomic<float>* cutoffHz{nullptr};
        const std::atomic<float>* resonance{nullptr};
        const std::atomic<float>* drive{nullptr};
        const std::atomic<float>* keyTrack{nullptr};
        const std::atomic<float>* envAmt{nullptr};
        const std::atomic<float>* mix{nullptr};
    };
    std::array<std::array<FltPtrs, kFiltersPerOsc>, kNumOscillators> flt{};

    struct EnvPtrs
    {
        const std::atomic<float>* attackMs{nullptr};
        const std::atomic<float>* decayMs{nullptr};
        const std::atomic<float>* sustain{nullptr};
        const std::atomic<float>* releaseMs{nullptr};
        const std::atomic<float>* curve{nullptr};
    };
    std::array<EnvPtrs, 6> env{}; // osc1, osc2, osc3, master, mod1, mod2

    struct LfoPtrs
    {
        const std::atomic<float>* shape{nullptr};
        const std::atomic<float>* rateHz{nullptr};
        const std::atomic<float>* syncDiv{nullptr};
        const std::atomic<float>* syncOn{nullptr};
        const std::atomic<float>* phase{nullptr};
        const std::atomic<float>* fadeMs{nullptr};
        const std::atomic<float>* bipolar{nullptr};
        const std::atomic<float>* retrigger{nullptr};
        const std::atomic<float>* polyMode{nullptr};
    };
    std::array<LfoPtrs, kNumMasterLfos> lfo{};

    struct FxPtrs
    {
        const std::atomic<float>* eqBypass{nullptr};
        const std::atomic<float>* eqMix{nullptr};
        const std::atomic<float>* eqHpHz{nullptr};
        const std::atomic<float>* eqLpHz{nullptr};
        const std::atomic<float>* eqLowDb{nullptr};
        const std::atomic<float>* eqMidHz{nullptr};
        const std::atomic<float>* eqMidDb{nullptr};
        const std::atomic<float>* eqHighDb{nullptr};

        const std::atomic<float>* crunchBypass{nullptr};
        const std::atomic<float>* crunchMix{nullptr};
        const std::atomic<float>* crunchGrit{nullptr};
        const std::atomic<float>* crunchBias{nullptr};
        const std::atomic<float>* crunchTone{nullptr};

        const std::atomic<float>* delayBypass{nullptr};
        const std::atomic<float>* delayMix{nullptr};
        const std::atomic<float>* delayTimeMs{nullptr};
        const std::atomic<float>* delaySyncDiv{nullptr};
        const std::atomic<float>* delaySyncOn{nullptr};
        const std::atomic<float>* delayFeedback{nullptr};
        const std::atomic<float>* delayDarkHz{nullptr};
        const std::atomic<float>* delayMod{nullptr};
        const std::atomic<float>* delayWidth{nullptr};

        const std::atomic<float>* reverbBypass{nullptr};
        const std::atomic<float>* reverbMix{nullptr};
        const std::atomic<float>* reverbSpace{nullptr};
        const std::atomic<float>* reverbPredelayMs{nullptr};
        const std::atomic<float>* reverbDecay{nullptr};
        const std::atomic<float>* reverbDampHz{nullptr};
        const std::atomic<float>* reverbWidth{nullptr};

        const std::atomic<float>* distBypass{nullptr};
        const std::atomic<float>* distMix{nullptr};
        const std::atomic<float>* distMode{nullptr};
        const std::atomic<float>* distDrive{nullptr};
        const std::atomic<float>* distPreTilt{nullptr};
        const std::atomic<float>* distPostTone{nullptr};

        const std::atomic<float>* vhsBypass{nullptr};
        const std::atomic<float>* vhsMix{nullptr};
        const std::atomic<float>* vhsWow{nullptr};
        const std::atomic<float>* vhsFlutter{nullptr};
        const std::atomic<float>* vhsSat{nullptr};
        const std::atomic<float>* vhsNoise{nullptr};
        const std::atomic<float>* vhsDropout{nullptr};
        const std::atomic<float>* vhsSoftness{nullptr};

        const std::atomic<float>* chorusBypass{nullptr};
        const std::atomic<float>* chorusMix{nullptr};
        const std::atomic<float>* chorusRateHz{nullptr};
        const std::atomic<float>* chorusDepth{nullptr};
        const std::atomic<float>* chorusFeedback{nullptr};
        const std::atomic<float>* chorusVoices{nullptr};
        const std::atomic<float>* chorusWidth{nullptr};

        const std::atomic<float>* bitBypass{nullptr};
        const std::atomic<float>* bitMix{nullptr};
        const std::atomic<float>* bitBits{nullptr};
        const std::atomic<float>* bitSrHz{nullptr};
        const std::atomic<float>* bitPreHz{nullptr};
        const std::atomic<float>* bitPostHz{nullptr};
        const std::atomic<float>* bitDither{nullptr};
    } fx{};
};

/**
 * Top-level real-time-safe audio orchestrator.
 * Owns preallocated voice/routing buffers and all DSP subsystems; zero allocations in processBlock().
 */
class AudioEngine
{
public:
    AudioEngine(juce::AudioProcessorValueTreeState& apvts, TelemetrySnapshot& telemetry);

    void prepare(double sampleRate, int maxBlockSize);
    void releaseResources() noexcept;
    void reset() noexcept;

    void processBlock(juce::AudioBuffer<float>& buffer,
                      juce::MidiBuffer& midiMessages,
                      double hostBpm = 120.0) noexcept;

    // Diagnostic/test toggle to run generic topological executor even on InheritDefault patches
    void setForceGenericGraphForTest(bool force) noexcept { forceGenericGraphForTest_ = force; }

    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] int getMaxBlockSize() const noexcept { return maxBlockSize_; }
    [[nodiscard]] VoiceManager& getVoiceManager() noexcept { return voiceManager_; }
    [[nodiscard]] RoutingGraph& getRoutingGraph() noexcept { return routingGraph_; }
    [[nodiscard]] const RoutingGraph& getRoutingGraph() const noexcept { return routingGraph_; }
    [[nodiscard]] dsp::WavetableBank& getWavetableBank() noexcept { return wavetableBank_; }
    [[nodiscard]] const dsp::WavetableBank& getWavetableBank() const noexcept { return wavetableBank_; }
    [[nodiscard]] dsp::OscillatorEngine& getOscillatorEngine() noexcept { return oscillatorEngine_; }
    [[nodiscard]] dsp::FilterEngine& getFilterEngine() noexcept { return filterEngine_; }
    [[nodiscard]] dsp::ModulationEngine& getModulationEngine() noexcept { return modulationEngine_; }
    [[nodiscard]] const dsp::ModulationEngine& getModulationEngine() const noexcept { return modulationEngine_; }
    [[nodiscard]] dsp::EffectsChain& getEffectsChain() noexcept { return effectsChain_; }
    [[nodiscard]] const dsp::EffectsChain& getEffectsChain() const noexcept { return effectsChain_; }

private:
    void initParamCache() noexcept;
    void renderSubBlock(int startSample,
                        int numSamples,
                        float* outL,
                        float* outR,
                        const std::array<dsp::LfoParams, kNumMasterLfos>& lfoParams) noexcept;
    void handleMidiMessage(const juce::MidiMessage& msg,
                           const std::array<float, kNumOscillators>& startPhases,
                           const std::array<dsp::LfoParams, kNumMasterLfos>& lfoParams) noexcept;

    juce::AudioProcessorValueTreeState& apvts_;
    TelemetrySnapshot& telemetry_;
    CachedParamPtrs params_{};

    VoiceManager voiceManager_;
    dsp::ModulationEngine modulationEngine_;
    RoutingGraph routingGraph_;
    dsp::WavetableBank wavetableBank_;
    dsp::OscillatorEngine oscillatorEngine_;
    dsp::EnvelopeEngine envelopeEngine_;
    dsp::FilterEngine filterEngine_;
    dsp::EffectsChain effectsChain_;

    // Preallocated scratch buffers (allocated strictly in prepare())
    std::vector<float> voiceOscScratch_; // [kMaxVoices * kNumOscillators * kControlBlockSize]
    std::array<std::array<float, kNumModDests>, kMaxVoices> voiceModDeltasScratch_{};
    std::array<float, kControlBlockSize> voiceLeftScratch_{};
    std::array<float, kControlBlockSize> voiceRightScratch_{};

    double sampleRate_{48000.0};
    double hostBpm_{120.0};
    int maxBlockSize_{512};
    bool forceGenericGraphForTest_{false};
};

} // namespace circular::engine
