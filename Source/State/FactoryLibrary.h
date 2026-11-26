#pragma once

#include "PresetManager.h"

#include <juce_core/juce_core.h>
#include <vector>

namespace circular::state
{

struct FactoryPatchSpec
{
    PresetMetadata meta;
    std::string folder;

    PlayMode playMode{PlayMode::Poly};
    int voiceCount{16};
    float glideMs{0.0f};
    AmpEnvMode ampEnvMode{AmpEnvMode::PerOsc};
    float masterGainDb{-3.0f};

    // Calibration trimpots
    float calDrift{0.22f};
    float calFilterTol{0.18f};
    float calPanSpread{0.25f};
    float calAge{0.20f};
    float calNoise{0.05f};
    float calRailBias{0.10f};

    // Osc 1..3
    struct OscSpec
    {
        bool bypass{false};
        OscWaveform waveform{OscWaveform::Saw};
        std::string wavetableName;
        int octave{0};
        int semi{0};
        float fineCt{0.0f};
        float levelDb{0.0f};
        float pan{0.0f};
        float shapePos{0.5f};
        float drift{0.25f};
    };
    std::array<OscSpec, kNumOscillators> oscs{};

    // Filters [osc][slot]
    struct FltSpec
    {
        bool bypass{true};
        FilterTopology topology{FilterTopology::Lowpass24Ladder};
        float cutoffHz{3200.0f};
        float res{0.22f};
        float drive{0.12f};
        float keyTrack{0.35f};
        float envAmt{0.35f};
        float mix{1.0f};
    };
    std::array<std::array<FltSpec, kFiltersPerOsc>, kNumOscillators> filters{};

    // Envs: osc1, osc2, osc3, master, mod1, mod2
    struct EnvSpec
    {
        float attackMs{12.0f};
        float decayMs{650.0f};
        float sustain{0.8f};
        float releaseMs{520.0f};
        float curve{0.25f};
    };
    std::array<EnvSpec, 6> envs{};

    // LFO 1..2 setup (LFO 3-4 kept musical defaults)
    struct LfoSpec
    {
        LfoShape shape{LfoShape::Sine};
        float rateHz{0.8f};
        bool syncOn{false};
        int syncDiv{6};
        float fadeMs{0.0f};
        bool bipolar{true};
        bool retrig{false};
        bool poly{true};
    };
    std::array<LfoSpec, kNumMasterLfos> lfos{};

    // Effects quick enables + core parameters
    bool eqOn{false};
    float eqHpHz{32.0f};
    float eqLowDb{0.0f};
    float eqMidHz{900.0f};
    float eqMidDb{0.0f};
    float eqHighDb{0.0f};

    bool crunchOn{false};
    float crunchGrit{0.35f};
    float crunchMix{0.35f};

    bool delayOn{false};
    float delayMix{0.26f};
    float delayTimeMs{380.0f};
    float delayFb{0.42f};
    float delayDarkHz{2800.0f};

    bool reverbOn{false};
    ReverbSpace revSpace{ReverbSpace::Hall};
    float revMix{0.32f};
    float revDecay{4.2f};
    float revDampHz{3200.0f};

    bool distOn{false};
    DistortionMode distMode{DistortionMode::TubeTriode};
    float distDrive{0.35f};
    float distMix{0.35f};

    bool vhsOn{false};
    float vhsWow{0.25f};
    float vhsFlutter{0.18f};
    float vhsSat{0.3f};
    float vhsNoise{0.06f};
    float vhsSoftness{0.42f};
    float vhsMix{0.55f};

    bool chorusOn{false};
    float chorusRate{0.45f};
    float chorusDepth{0.5f};
    float chorusMix{0.4f};

    bool bitOn{false};
    float bitBits{10.0f};
    float bitSrHz{11000.0f};
    float bitPreHz{5200.0f};
    float bitPostHz{2600.0f};
    float bitMix{0.45f};

    bool hasCustomFxOrder{false};
    std::array<FxType, kNumFxModules> fxOrder{};

    // Routing & Unified Mod Matrix routes
    struct WireSpec
    {
        AudioOutputPort src;
        AudioInputPort dst;
        float gain{1.0f};
    };
    std::vector<WireSpec> audioWires;
    std::vector<dsp::ModRoute> modRoutes;
};

/**
 * Generates Circular's curated 55-patch Factory Library across all 16 categories.
 */
class FactoryLibrary
{
public:
    [[nodiscard]] static std::vector<FactoryPatchSpec> getAllFactorySpecs();
    static bool installToDirectory(PresetManager& pm,
                                   engine::AudioEngine& engine,
                                   juce::AudioProcessorValueTreeState& apvts,
                                   const juce::File& targetFactoryDir);
};

} // namespace circular::state
