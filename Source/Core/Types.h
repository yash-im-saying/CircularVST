#pragma once

#include <array>
#include <cstdint>

namespace circular
{

inline constexpr int kMaxVoices = 64;
inline constexpr int kDefaultVoices = 16;
inline constexpr int kNumOscillators = 3;
inline constexpr int kFiltersPerOsc = 2;
inline constexpr int kTotalFilterSlotsPerVoice = kNumOscillators * kFiltersPerOsc;
inline constexpr int kNumMasterLfos = 4;
inline constexpr int kNumModEnvs = 2;
inline constexpr int kControlBlockSize = 32;
inline constexpr int kMaxBlockSize = 4096;
inline constexpr int kNumFxModules = 8;
inline constexpr int kMaxMatrixRoutes = 64;
inline constexpr int kMaxCustomCables = 64;
inline constexpr int kWavetableFrameSize = 2048;
inline constexpr int kMaxWavetableFrames = 256;

static_assert(kMaxVoices % 4 == 0, "kMaxVoices must be divisible by 4 for 4-lane SIMD grouping");
static_assert(kControlBlockSize >= 16 && (kControlBlockSize & (kControlBlockSize - 1)) == 0,
              "kControlBlockSize must be a power of 2");

enum class PlayMode : int
{
    Poly = 0,
    Mono = 1,
    Legato = 2
};

enum class NotePriority : int
{
    Last = 0,
    Low = 1,
    High = 2
};

enum class AmpEnvMode : int
{
    PerOsc = 0,
    Master = 1
};

enum class OscWaveform : int
{
    Sine = 0,
    Saw = 1,
    Triangle = 2,
    SquarePWM = 3,
    Wavetable = 4
};

enum class FilterTopology : int
{
    Lowpass12SVF = 0,
    Lowpass24Ladder = 1,
    Highpass12SVF = 2,
    Highpass24SVF = 3,
    Bandpass12SVF = 4,
    Notch = 5,
    Peak = 6,
    Allpass = 7,
    Comb = 8,
    FormantVowel = 9
};

enum class LfoShape : int
{
    Sine = 0,
    Triangle = 1,
    Saw = 2,
    ReverseSaw = 3,
    Square = 4,
    SampleAndHold = 5,
    SmoothedRandom = 6
};

enum class FxType : int
{
    EQ = 0,
    Crunch = 1,
    Delay = 2,
    Reverb = 3,
    Distortion = 4,
    VHS = 5,
    Chorus = 6,
    BitCrusher = 7
};

enum class DistortionMode : int
{
    Overdrive = 0,
    TubeTriode = 1,
    Fuzz = 2,
    Wavefolder = 3
};

enum class ReverbSpace : int
{
    Room = 0,
    Hall = 1,
    Plate = 2
};

enum class PortType : int
{
    Audio = 0,
    CV = 1
};

enum class InputInheritanceState : int
{
    InheritDefault = 0,
    Custom = 1,
    Disconnected = 2
};

enum class ModSource : int
{
    None = 0,
    Lfo1 = 1,
    Lfo2 = 2,
    Lfo3 = 3,
    Lfo4 = 4,
    ModEnv1 = 5,
    ModEnv2 = 6,
    AmpEnv1 = 7,
    AmpEnv2 = 8,
    AmpEnv3 = 9,
    AmpMasterEnv = 10,
    Velocity = 11,
    KeyTrack = 12,
    ModWheel = 13,
    Aftertouch = 14,
    PitchBend = 15,
    Count = 16
};
inline constexpr int kNumModSources = static_cast<int>(ModSource::Count);

enum class ModDest : int
{
    None = 0,
    Osc1Pitch = 1,
    Osc1Shape = 2,
    Osc1Level = 3,
    Osc1Pan = 4,
    Osc2Pitch = 5,
    Osc2Shape = 6,
    Osc2Level = 7,
    Osc2Pan = 8,
    Osc3Pitch = 9,
    Osc3Shape = 10,
    Osc3Level = 11,
    Osc3Pan = 12,
    AllOscPitch = 13,
    Flt1ACutoff = 14,
    Flt1ARes = 15,
    Flt1ADrive = 16,
    Flt1BCutoff = 17,
    Flt1BRes = 18,
    Flt1BDrive = 19,
    Flt2ACutoff = 20,
    Flt2ARes = 21,
    Flt2ADrive = 22,
    Flt2BCutoff = 23,
    Flt2BRes = 24,
    Flt2BDrive = 25,
    Flt3ACutoff = 26,
    Flt3ARes = 27,
    Flt3ADrive = 28,
    Flt3BCutoff = 29,
    Flt3BRes = 30,
    Flt3BDrive = 31,
    AllFltCutoff = 32,
    Lfo1Rate = 33,
    Lfo2Rate = 34,
    Lfo3Rate = 35,
    Lfo4Rate = 36,
    FxBitcrushBits = 37,
    FxBitcrushSampleRate = 38,
    FxVhsWow = 39,
    FxDelayMix = 40,
    FxReverbMix = 41,
    FxChorusDepth = 42,
    FxDistDrive = 43,
    MasterGain = 44,
    Count = 45
};
inline constexpr int kNumModDests = static_cast<int>(ModDest::Count);

enum class AudioOutputPort : int
{
    Osc1Out = 0,
    Osc2Out = 1,
    Osc3Out = 2,
    Filter1AOut = 3,
    Filter1BOut = 4,
    Filter2AOut = 5,
    Filter2BOut = 6,
    Filter3AOut = 7,
    Filter3BOut = 8,
    AmpVca1Out = 9,
    AmpVca2Out = 10,
    AmpVca3Out = 11,
    VoiceMixerL = 12,
    VoiceMixerR = 13,
    FeedbackDelayOut = 14,
    Count = 15
};
inline constexpr int kNumAudioOutputs = static_cast<int>(AudioOutputPort::Count);

enum class AudioInputPort : int
{
    Filter1AIn = 0,
    Filter1BIn = 1,
    Filter2AIn = 2,
    Filter2BIn = 3,
    Filter3AIn = 4,
    Filter3BIn = 5,
    AmpVca1In = 6,
    AmpVca2In = 7,
    AmpVca3In = 8,
    MixerIn1 = 9,
    MixerIn2 = 10,
    MixerIn3 = 11,
    FeedbackDelayIn = 12,
    VoiceOutIn = 13,
    Count = 14
};
inline constexpr int kNumAudioInputs = static_cast<int>(AudioInputPort::Count);

enum class AudioNodeId : int
{
    Osc1 = 0,
    Osc2 = 1,
    Osc3 = 2,
    FeedbackDelayRead = 3,
    Filter1A = 4,
    Filter1B = 5,
    Filter2A = 6,
    Filter2B = 7,
    Filter3A = 8,
    Filter3B = 9,
    AmpVca1 = 10,
    AmpVca2 = 11,
    AmpVca3 = 12,
    VoiceMixer = 13,
    VoiceOut = 14,
    FeedbackDelayWrite = 15,
    Count = 16
};
inline constexpr int kNumAudioNodes = static_cast<int>(AudioNodeId::Count);

struct FxModOffsets
{
    float bitcrushBits{0.0f};        // additive bits (-12..+12)
    float bitcrushSampleRateOct{0.0f}; // octaves (-4..+4)
    float vhsWow{0.0f};
    float delayMix{0.0f};
    float reverbMix{0.0f};
    float chorusDepth{0.0f};
    float distDrive{0.0f};
    float masterGainDb{0.0f};
};

} // namespace circular
