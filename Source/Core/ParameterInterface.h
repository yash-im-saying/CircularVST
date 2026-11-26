#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <string>
#include <vector>

namespace circular
{

/**
 * Defines the canonical, version-stable APVTS ParameterLayout for Circular.
 * All parameter IDs are immutable across versions to protect DAW project recall.
 */
class ParameterInterface
{
public:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static std::vector<juce::String> getAllParameterIds();
};

namespace param_ids
{
// Global & Voice Management
inline constexpr const char* kVoiceCount = "global.voice_count";
inline constexpr const char* kPlayMode = "global.play_mode";
inline constexpr const char* kNotePriority = "global.note_priority";
inline constexpr const char* kGlideMs = "global.glide_ms";
inline constexpr const char* kAmpEnvMode = "global.amp_env_mode";
inline constexpr const char* kMasterGainDb = "global.master_gain_db";

// Naked View Hardware Calibration Trimpots (VR1-VR6)
inline constexpr const char* kCalPitchDrift = "cal.pitch_drift";
inline constexpr const char* kCalFilterTol = "cal.filter_tolerance";
inline constexpr const char* kCalPanSpread = "cal.pan_spread";
inline constexpr const char* kCalComponentAge = "cal.component_age";
inline constexpr const char* kCalNoiseFloor = "cal.noise_floor";
inline constexpr const char* kCalRailBias = "cal.rail_bias";

// Helpers for indexed module parameters
inline juce::String oscParam(int oscIndex1Based, const char* suffix)
{
    return "osc" + juce::String(oscIndex1Based) + "." + suffix;
}

inline juce::String filterParam(int oscIndex1Based, char slotChar, const char* suffix)
{
    return "flt" + juce::String(oscIndex1Based) + juce::String::charToString(slotChar) + "." + suffix;
}

inline juce::String envParam(const char* envName, const char* suffix)
{
    return juce::String("env.") + envName + "." + suffix;
}

inline juce::String lfoParam(int lfoIndex1Based, const char* suffix)
{
    return "lfo" + juce::String(lfoIndex1Based) + "." + suffix;
}

inline juce::String fxParam(const char* fxName, const char* suffix)
{
    return juce::String("fx.") + fxName + "." + suffix;
}

} // namespace param_ids

} // namespace circular
