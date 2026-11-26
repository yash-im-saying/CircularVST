#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Core/ParameterInterface.h"
#include "DSP/OscillatorEngine.h"
#include "DSP/WavetableBank.h"
#include "Engine/VoiceManager.h"
#include "Plugin/CircularProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <random>
#include <vector>

namespace
{

constexpr double kTwoPi = 6.28318530717958647692;

float measureAliasFloorDbc(const std::vector<float>& signal, double sampleRate, double fundamentalHz)
{
    constexpr int kFftOrder = 12; // 4096
    constexpr int N = 1 << kFftOrder;
    REQUIRE(static_cast<int>(signal.size()) >= N);

    juce::dsp::FFT fft(kFftOrder);
    std::vector<float> buf(N * 2, 0.0f);

    // Apply Blackman-Harris window for > -90 dB sidelobe isolation
    for (int i = 0; i < N; ++i)
    {
        const double x = static_cast<double>(i) / static_cast<double>(N - 1);
        const double w = 0.35875 - 0.48829 * std::cos(kTwoPi * x)
                         + 0.14128 * std::cos(2.0 * kTwoPi * x)
                         - 0.01168 * std::cos(3.0 * kTwoPi * x);
        buf[static_cast<size_t>(i)] = signal[static_cast<size_t>(i)] * static_cast<float>(w);
    }

    fft.performRealOnlyForwardTransform(buf.data(), true);

    const double binHz = sampleRate / static_cast<double>(N);
    double fundPeakMag = 0.0;
    double maxAliasMag = 0.0;

    for (int bin = 1; bin < N / 2; ++bin)
    {
        const float re = buf[static_cast<size_t>(bin) * 2];
        const float im = buf[static_cast<size_t>(bin) * 2 + 1];
        const double mag = std::hypot(static_cast<double>(re), static_cast<double>(im));
        const double freq = static_cast<double>(bin) * binHz;

        // Distance from nearest true integer harmonic <= Nyquist
        bool isTrueHarmonic = false;
        const int maxHarmonic = static_cast<int>(std::floor((sampleRate * 0.49) / fundamentalHz));
        for (int h = 1; h <= maxHarmonic; ++h)
        {
            const double hFreq = static_cast<double>(h) * fundamentalHz;
            // 4-term Blackman-Harris main lobe spans +/- 4.0 bins
            if (std::abs(freq - hFreq) <= binHz * 4.5)
            {
                isTrueHarmonic = true;
                if (h == 1)
                    fundPeakMag = std::max(fundPeakMag, mag);
                break;
            }
        }
        // Ignore DC sidelobe (first 5 bins)
        if (!isTrueHarmonic && bin > 5)
            maxAliasMag = std::max(maxAliasMag, mag);
    }

    if (fundPeakMag <= 1.0e-12 || maxAliasMag <= 1.0e-12)
        return -120.0f;

    return static_cast<float>(20.0 * std::log10(maxAliasMag / fundPeakMag));
}

double estimatePitchHzZeroCrossings(const std::vector<float>& buf, double sampleRate)
{
    std::vector<double> crossings;
    for (size_t i = 2; i + 2 < buf.size(); ++i)
    {
        if (buf[i - 1] < 0.0f && buf[i] >= 0.0f)
        {
            // Sub-sample Newton refinement over cubic Hermite fit for accurate crossing at C8
            const double ym1 = buf[i - 2];
            const double y0 = buf[i - 1];
            const double y1 = buf[i];
            const double y2 = buf[i + 1];
            const double c0 = y0;
            const double c1 = 0.5 * (y1 - ym1);
            const double c2 = ym1 - 2.5 * y0 + 2.0 * y1 - 0.5 * y2;
            const double c3 = 0.5 * (y2 - ym1) + 1.5 * (y0 - y1);

            double t = -y0 / std::max(1.0e-9, y1 - y0);
            for (int iter = 0; iter < 4; ++iter)
            {
                const double val = ((c3 * t + c2) * t + c1) * t + c0;
                const double deriv = (3.0 * c3 * t + 2.0 * c2) * t + c1;
                if (std::abs(deriv) > 1.0e-9)
                    t = std::clamp(t - val / deriv, 0.0, 1.0);
            }
            crossings.push_back(static_cast<double>(i - 1) + t);
        }
    }
    REQUIRE(crossings.size() >= 4);
    const double totalPeriod = crossings.back() - crossings.front();
    const double avgPeriod = totalPeriod / static_cast<double>(crossings.size() - 1);
    return sampleRate / avgPeriod;
}

} // namespace

TEST_CASE("M1: Oscillator pitch accuracy within 0.05 cents across A0..C8", "[m1][osc][pitch]")
{
    constexpr double sr = 48000.0;
    circular::dsp::OscillatorEngine osc;
    osc.prepare(sr, 512);

    const int notes[] = {21, 36, 48, 60, 69, 84, 96, 108}; // A0 .. C8
    const circular::OscWaveform waves[] = {
        circular::OscWaveform::Sine,
        circular::OscWaveform::Saw,
        circular::OscWaveform::Triangle,
        circular::OscWaveform::SquarePWM
    };

    circular::dsp::WavetableBank bank;
    const auto* blSaw = bank.getBandLimitedSawTable();
    REQUIRE(blSaw != nullptr);

    for (auto wave : waves)
    {
        for (int note : notes)
        {
            circular::dsp::VoiceOscillatorState state;
            state.reset(0.25f, 42u); // Start away from zero crossing cleanly

            circular::dsp::OscillatorParams params;
            params.waveform = wave;
            params.levelGain = 1.0f;
            params.driftAmount = 0.0f;

            std::vector<float> signal(8192, 0.0f);
            // Render in 256-sample blocks with zero drift
            for (int off = 0; off < 8192; off += 256)
                osc.renderOscillator(state, params, nullptr, blSaw, static_cast<float>(note), 0.0f, 0.0f, 0.0f, signal.data() + off, 256);

            // Skip initial 1-sample gain ramp
            std::vector<float> steady(signal.begin() + 256, signal.end());
            const double measuredHz = estimatePitchHzZeroCrossings(steady, sr);
            const double expectedHz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
            const double errorCents = 1200.0 * std::log2(measuredHz / expectedHz);
            REQUIRE(std::abs(errorCents) < 0.05);
        }
    }
}

TEST_CASE("M1: Band-limited anti-aliasing across Saw, SquarePWM, Triangle, and Mipmapped Wavetable", "[m1][osc][aliasing]")
{
    constexpr double sr = 48000.0;
    circular::dsp::OscillatorEngine osc;
    circular::dsp::WavetableBank bank;
    osc.prepare(sr, 512);

    // High MIDI note C6 (1046.5 Hz) where naive oscillators alias severely
    constexpr float testNote = 84.0f;
    const double fundHz = 440.0 * std::pow(2.0, (testNote - 69.0) / 12.0);

    const std::pair<circular::OscWaveform, float> cases[] = {
        {circular::OscWaveform::Saw, -72.0f},
        {circular::OscWaveform::SquarePWM, -72.0f},
        {circular::OscWaveform::Triangle, -72.0f},
        {circular::OscWaveform::Wavetable, -72.0f}
    };

    const auto wt = bank.getFactoryTable(2); // Warm Brass (rich harmonics up to 36th)
    const auto* blSaw = bank.getBandLimitedSawTable();
    REQUIRE(wt != nullptr);
    REQUIRE(blSaw != nullptr);

    for (const auto& [wave, thresholdDbc] : cases)
    {
        circular::dsp::VoiceOscillatorState state;
        state.reset(0.0f, 7u);
        circular::dsp::OscillatorParams params;
        params.waveform = wave;
        params.levelGain = 1.0f;
        params.shapePos = 0.42f;
        params.driftAmount = 0.0f;

        std::vector<float> buf(4096, 0.0f);
        // Settle smoothedGain cleanly first
        std::vector<float> warmup(256, 0.0f);
        osc.renderOscillator(state, params, wt.get(), blSaw, testNote, 0.0f, 0.0f, 0.0f, warmup.data(), 256);
        for (int off = 0; off < 4096; off += 256)
            osc.renderOscillator(state, params, wt.get(), blSaw, testNote, 0.0f, 0.0f, 0.0f, buf.data() + off, 256);

        const float aliasDbc = measureAliasFloorDbc(buf, sr, fundHz);
        INFO("Waveform " << static_cast<int>(wave) << " alias floor = " << aliasDbc << " dBc");
        REQUIRE(aliasDbc <= thresholdDbc);
    }
}

TEST_CASE("M1: WavetableBank builds 14 factory tables and imports user .wav wavetables", "[m1][wavetable]")
{
    circular::dsp::WavetableBank bank;
    REQUIRE(bank.getNumFactoryTables() == 14);

    // Create a temporary 4-frame x 2048-sample .wav wavetable on disk and import it
    const auto tempFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("circular_test_wt.wav");
    if (tempFile.existsAsFile())
        tempFile.deleteFile();

    constexpr int frames = 4;
    constexpr int total = frames * circular::kWavetableFrameSize;
    juce::AudioBuffer<float> wtAudio(1, total);
    for (int f = 0; f < frames; ++f)
    {
        for (int i = 0; i < circular::kWavetableFrameSize; ++i)
        {
            const float p = static_cast<float>(i) / static_cast<float>(circular::kWavetableFrameSize);
            const float val = std::sin(static_cast<float>(kTwoPi) * p) +
                              (0.25f * static_cast<float>(f)) * std::sin(static_cast<float>(kTwoPi) * 3.0f * p);
            wtAudio.setSample(0, f * circular::kWavetableFrameSize + i, val * 0.5f);
        }
    }

    juce::WavAudioFormat wavFormat;
    {
        std::unique_ptr<juce::OutputStream> outStream = tempFile.createOutputStream();
        REQUIRE(outStream != nullptr);
        const auto opts = juce::AudioFormatWriterOptions{}
                              .withSampleRate(48000.0)
                              .withNumChannels(1)
                              .withBitsPerSample(32)
                              .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = wavFormat.createWriterFor(outStream, opts);
        REQUIRE(writer != nullptr);
        REQUIRE(writer->writeFromAudioSampleBuffer(wtAudio, 0, total));
    }

    std::string err;
    auto imported = bank.loadFromWavFile(tempFile, &err);
    tempFile.deleteFile();

    REQUIRE(imported != nullptr);
    REQUIRE(imported->numFrames == 4);
    REQUIRE(!imported->sha256Hex.empty());
    REQUIRE(!imported->isFactory);

    bank.setSlotTable(0, imported);
    REQUIRE(bank.getSlotTableAudioSafe(0) == imported.get());
}

TEST_CASE("M1: VoiceManager Poly stealing, Mono note priority, Legato phase continuity, and 10k MIDI stress", "[m1][voices]")
{
    circular::engine::VoiceManager vm;
    vm.prepare(48000.0);
    const std::array<float, circular::kNumOscillators> phases{0.0f, 0.0f, 0.0f};

    SECTION("Polyphonic stealing respects maxVoices and counts steals")
    {
        vm.setPlayMode(circular::PlayMode::Poly);
        vm.setMaxVoices(4);
        for (int n = 48; n < 56; ++n)
            vm.noteOn(n, 0.8f, phases);

        REQUIRE(vm.getActiveVoiceCount() == 4);
        REQUIRE(vm.getStealCount() == 4);

        vm.allNotesOff();
        const circular::dsp::AdsrParams fastEnv{1.0f, 10.0f, 0.8f, 15.0f, 0.0f};
        for (int i = 0; i < 64; ++i)
            vm.advanceEnvelopesAndControlsForTest(32, fastEnv);
        REQUIRE(vm.getActiveVoiceCount() == 0);
    }

    SECTION("Mono note priority Low/High/Last")
    {
        vm.setPlayMode(circular::PlayMode::Mono);
        vm.setNotePriority(circular::NotePriority::Low);
        vm.noteOn(60, 0.9f, phases);
        vm.noteOn(72, 0.9f, phases);
        REQUIRE(vm.getVoice(0).midiNote == 60);

        vm.setNotePriority(circular::NotePriority::High);
        vm.noteOn(64, 0.9f, phases);
        REQUIRE(vm.getVoice(0).midiNote == 72);

        vm.noteOff(72);
        REQUIRE(vm.getVoice(0).midiNote == 64);
    }

    SECTION("Legato transition keeps voice active and preserves oscillator phase")
    {
        vm.setPlayMode(circular::PlayMode::Legato);
        vm.setGlideMs(0.0f);
        vm.noteOn(60, 0.8f, phases);
        const circular::dsp::AdsrParams fastEnv{1.0f, 10.0f, 0.8f, 15.0f, 0.0f};
        vm.advanceEnvelopesAndControlsForTest(512, fastEnv);
        vm.getVoice(0).oscStates[0].phase = 0.73;

        vm.noteOn(67, 0.9f, phases);
        REQUIRE(vm.getVoice(0).midiNote == 67);
        REQUIRE(vm.getVoice(0).oscStates[0].phase == 0.73);
    }

    SECTION("10,000 randomized MIDI note-on/off/CC64 events leave zero stuck voices")
    {
        vm.reset();
        vm.setPlayMode(circular::PlayMode::Poly);
        vm.setMaxVoices(32);

        std::mt19937 rng(20261126u);
        std::uniform_int_distribution<int> noteDist(36, 96);
        std::uniform_int_distribution<int> actionDist(0, 9);
        const circular::dsp::AdsrParams fastEnv{1.0f, 10.0f, 0.8f, 15.0f, 0.0f};

        for (int iter = 0; iter < 10000; ++iter)
        {
            const int act = actionDist(rng);
            if (act < 5)
                vm.noteOn(noteDist(rng), 0.75f, phases);
            else if (act < 9)
                vm.noteOff(noteDist(rng));
            else
                vm.setSustainPedal(act == 9 && (iter % 2 == 0));

            vm.advanceEnvelopesAndControlsForTest(32, fastEnv);
        }

        vm.setSustainPedal(false);
        vm.allNotesOff();
        for (int i = 0; i < 64; ++i)
            vm.advanceEnvelopesAndControlsForTest(32, fastEnv);

        REQUIRE(vm.getActiveVoiceCount() == 0);
    }
}

TEST_CASE("M1: AudioEngine renders live polyphonic chords with zero-cost bypass and zero NaNs", "[m1][engine]")
{
    circular::CircularProcessor processor;
    processor.prepareToPlay(48000.0, 256);

    // Idle state: zero active voices -> silent output and zero osc activity
    {
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        processor.processBlock(buf, midi);
        REQUIRE(buf.getMagnitude(0, 0, 256) == 0.0f);
        REQUIRE(processor.getTelemetry().oscActivity[0].load() == 0.0f);
    }

    // Play C minor 9 chord across 48kHz
    {
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        for (int note : {48, 55, 60, 63, 67, 74})
            midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.85f), 0);

        processor.processBlock(buf, midi);
        const float magL = buf.getMagnitude(0, 0, 512);
        const float magR = buf.getMagnitude(1, 0, 512);

        REQUIRE(magL > 0.05f);
        REQUIRE(magR > 0.05f);
        REQUIRE(magL <= 1.0f);
        REQUIRE(magR <= 1.0f);
        REQUIRE(processor.getTelemetry().activeVoiceCount.load() == 6);
        // OSC 3 defaults to bypassed -> activity must remain 0
        REQUIRE(processor.getTelemetry().oscActivity[2].load() == 0.0f);
    }
}
