#include "VoiceManager.h"

#include <algorithm>
#include <cmath>

namespace circular::engine
{

VoiceManager::VoiceManager()
{
    initDeterministicVoiceTolerances();
}

void VoiceManager::initDeterministicVoiceTolerances() noexcept
{
    for (int i = 0; i < kMaxVoices; ++i)
    {
        uint32_t h = static_cast<uint32_t>(i + 1) * 747796405u + 2891336453u;
        h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        h = (h >> 22u) ^ h;
        const float n1 = (static_cast<float>(h & 0xFFFFu) / 32767.5f) - 1.0f;
        const float n2 = (static_cast<float>((h >> 16u) & 0xFFFFu) / 32767.5f) - 1.0f;

        auto& v = voices_[static_cast<size_t>(i)];
        v.tolerancePitchCents = n1 * 7.5f;
        v.tolerancePan = n2 * 0.35f;
        v.toleranceFilterRatio = n1 * 0.04f;
    }
}

void VoiceManager::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
}

void VoiceManager::reset() noexcept
{
    for (auto& v : voices_)
    {
        v.active = false;
        v.releasing = false;
        v.sustained = false;
        v.justRetriggered = false;
        v.lastPeakEnv = 0.0f;
        v.lastSampleL = 0.0f;
        v.lastSampleR = 0.0f;
        v.feedbackDelayZ1 = 0.0f;
        v.envelopes.reset();
        for (auto& fs : v.filterStates)
            fs.reset();
        for (int l = 0; l < kNumMasterLfos; ++l)
            v.voiceLfoStates[static_cast<size_t>(l)].reset(0.0f, 0.0f, static_cast<uint32_t>(l * 7919 + 17));
    }
    for (auto& gt : ghostTails_)
        gt.active = false;
    heldCount_ = 0;
    sustainPedalDown_ = false;
    activeCount_ = 0;
    activeMask_ = 0;
}

void VoiceManager::setMaxVoices(int voices) noexcept
{
    const int nextMax = std::clamp(voices, 1, kMaxVoices);
    if (nextMax < maxVoices_)
    {
        for (int i = nextMax; i < kMaxVoices; ++i)
        {
            auto& v = voices_[static_cast<size_t>(i)];
            if (v.active)
            {
                pushGhostTail(v.lastSampleL, v.lastSampleR);
                v.active = false;
                v.releasing = false;
                v.sustained = false;
                v.lastPeakEnv = 0.0f;
                v.envelopes.reset();
            }
        }
        rebuildActiveList();
    }
    maxVoices_ = nextMax;
}

void VoiceManager::setPlayMode(PlayMode mode) noexcept
{
    if (playMode_ == mode)
        return;
    playMode_ = mode;
    allNotesOff();
}

void VoiceManager::setNotePriority(NotePriority priority) noexcept
{
    notePriority_ = priority;
}

void VoiceManager::setGlideMs(float glideMs) noexcept
{
    glideMs_ = std::max(0.0f, glideMs);
}

void VoiceManager::pushGhostTail(float sampleL, float sampleR) noexcept
{
    if (std::abs(sampleL) < 1.0e-5f && std::abs(sampleR) < 1.0e-5f)
        return;
    auto& slot = ghostTails_[static_cast<size_t>(nextGhostTailSlot_)];
    slot.active = true;
    slot.sampleL = sampleL;
    slot.sampleR = sampleR;
    nextGhostTailSlot_ = (nextGhostTailSlot_ + 1) % kMaxGhostTails;
}

void VoiceManager::renderGhostTails(float* leftOut, float* rightOut, int numSamples) noexcept
{
    bool anyActive = false;
    for (const auto& gt : ghostTails_)
    {
        if (gt.active)
        {
            anyActive = true;
            break;
        }
    }
    if (!anyActive)
        return;

    const float decay = std::exp(-1.0f / static_cast<float>(0.0025 * sampleRate_));
    for (auto& gt : ghostTails_)
    {
        if (!gt.active)
            continue;
        float sL = gt.sampleL;
        float sR = gt.sampleR;
        for (int i = 0; i < numSamples; ++i)
        {
            sL *= decay;
            sR *= decay;
            leftOut[i] += sL;
            rightOut[i] += sR;
        }
        gt.sampleL = sL;
        gt.sampleR = sR;
        if (std::abs(sL) < 1.0e-6f && std::abs(sR) < 1.0e-6f)
            gt.active = false;
    }
}

int VoiceManager::selectMonoPriorityIndex() const noexcept
{
    if (heldCount_ <= 0)
        return -1;
    if (notePriority_ == NotePriority::Last)
        return heldCount_ - 1;

    int bestIdx = 0;
    for (int i = 1; i < heldCount_; ++i)
    {
        if (notePriority_ == NotePriority::Low && heldNotes_[static_cast<size_t>(i)].midiNote < heldNotes_[static_cast<size_t>(bestIdx)].midiNote)
            bestIdx = i;
        else if (notePriority_ == NotePriority::High && heldNotes_[static_cast<size_t>(i)].midiNote > heldNotes_[static_cast<size_t>(bestIdx)].midiNote)
            bestIdx = i;
    }
    return bestIdx;
}

int VoiceManager::findStealCandidate() const noexcept
{
    int bestReleaseIdx = -1;
    float lowestReleaseGain = 10.0f;
    uint64_t oldestReleaseAge = UINT64_MAX;

    int bestActiveIdx = 0;
    float lowestActiveGain = 10.0f;
    uint64_t oldestActiveAge = UINT64_MAX;

    for (int i = 0; i < maxVoices_; ++i)
    {
        const auto& v = voices_[static_cast<size_t>(i)];
        if (!v.active)
            return i;

        if (v.releasing)
        {
            if (v.lastPeakEnv < lowestReleaseGain - 0.01f ||
                (std::abs(v.lastPeakEnv - lowestReleaseGain) <= 0.01f && v.triggerAge < oldestReleaseAge))
            {
                bestReleaseIdx = i;
                lowestReleaseGain = v.lastPeakEnv;
                oldestReleaseAge = v.triggerAge;
            }
        }
        else
        {
            if (v.lastPeakEnv < lowestActiveGain - 0.05f ||
                (std::abs(v.lastPeakEnv - lowestActiveGain) <= 0.05f && v.triggerAge < oldestActiveAge))
            {
                bestActiveIdx = i;
                lowestActiveGain = v.lastPeakEnv;
                oldestActiveAge = v.triggerAge;
            }
        }
    }

    return bestReleaseIdx >= 0 ? bestReleaseIdx : bestActiveIdx;
}

void VoiceManager::noteOn(int midiNote, float velocity, const std::array<float, kNumOscillators>& startPhases) noexcept
{
    const float clampedVel = std::clamp(velocity, 0.001f, 1.0f);

    if (playMode_ != PlayMode::Poly)
    {
        int existingIdx = -1;
        for (int i = 0; i < heldCount_; ++i)
        {
            if (heldNotes_[static_cast<size_t>(i)].midiNote == midiNote)
            {
                existingIdx = i;
                break;
            }
        }
        if (existingIdx >= 0)
        {
            for (int i = existingIdx; i < heldCount_ - 1; ++i)
                heldNotes_[static_cast<size_t>(i)] = heldNotes_[static_cast<size_t>(i + 1)];
            --heldCount_;
        }
        if (heldCount_ < static_cast<int>(heldNotes_.size()))
            heldNotes_[static_cast<size_t>(heldCount_++)] = {midiNote, clampedVel};

        const int winIdx = selectMonoPriorityIndex();
        if (winIdx < 0)
            return;

        const auto& winner = heldNotes_[static_cast<size_t>(winIdx)];
        auto& v = voices_[0];
        const bool wasActive = v.active;
        const bool legatoGlideOnly = (playMode_ == PlayMode::Legato && wasActive && !v.releasing && heldCount_ > 1);

        v.midiNote = winner.midiNote;
        v.velocity = winner.velocity;
        v.targetPitchMidi = static_cast<float>(winner.midiNote);
        v.releasing = false;
        v.sustained = false;

        if (!wasActive)
        {
            v.active = true;
            v.justRetriggered = true;
            v.currentPitchMidi = v.targetPitchMidi;
            v.lastPeakEnv = 0.0f;
            v.feedbackDelayZ1 = 0.0f;
            v.triggerAge = ++monotonicAge_;
            v.envelopes.noteOn(false);
            for (auto& fs : v.filterStates)
                fs.reset();
            for (int o = 0; o < kNumOscillators; ++o)
                v.oscStates[static_cast<size_t>(o)].reset(startPhases[static_cast<size_t>(o)],
                                                          static_cast<uint32_t>((o + 1) * 1315423911u));
        }
        else if (!legatoGlideOnly)
        {
            if (playMode_ == PlayMode::Mono)
            {
                pushGhostTail(v.lastSampleL, v.lastSampleR);
                v.justRetriggered = true;
                v.envelopes.noteOn(true);
                v.triggerAge = ++monotonicAge_;
                for (int o = 0; o < kNumOscillators; ++o)
                    v.oscStates[static_cast<size_t>(o)].reset(startPhases[static_cast<size_t>(o)],
                                                              static_cast<uint32_t>((o + 1) * 1315423911u + monotonicAge_));
            }
            if (glideMs_ <= 0.5f)
                v.currentPitchMidi = v.targetPitchMidi;
        }
        else
        {
            if (glideMs_ <= 0.5f)
                v.currentPitchMidi = v.targetPitchMidi;
        }

        rebuildActiveList();
        return;
    }

    int targetIdx = -1;
    for (int i = 0; i < maxVoices_; ++i)
    {
        if (voices_[static_cast<size_t>(i)].active && voices_[static_cast<size_t>(i)].midiNote == midiNote)
        {
            targetIdx = i;
            break;
        }
    }

    if (targetIdx < 0)
    {
        for (int i = 0; i < maxVoices_; ++i)
        {
            if (!voices_[static_cast<size_t>(i)].active)
            {
                targetIdx = i;
                break;
            }
        }
    }

    bool stolen = false;
    if (targetIdx < 0)
    {
        targetIdx = findStealCandidate();
        stolen = true;
    }

    auto& v = voices_[static_cast<size_t>(targetIdx)];
    const bool wasActive = v.active;
    if (wasActive)
    {
        pushGhostTail(v.lastSampleL, v.lastSampleR);
        if (stolen)
            ++stealCount_;
    }

    const float prevPitch = (glideMs_ > 0.5f && activeCount_ > 0)
                                ? voices_[static_cast<size_t>(activeIndices_[static_cast<size_t>(activeCount_ - 1)])].currentPitchMidi
                                : static_cast<float>(midiNote);

    v.active = true;
    v.releasing = false;
    v.sustained = false;
    v.midiNote = midiNote;
    v.velocity = clampedVel;
    v.targetPitchMidi = static_cast<float>(midiNote);
    v.currentPitchMidi = prevPitch;
    v.lastSampleL = 0.0f;
    v.lastSampleR = 0.0f;
    v.justRetriggered = true;
    v.triggerAge = ++monotonicAge_;

    if (!wasActive || stolen)
    {
        v.feedbackDelayZ1 = 0.0f;
        v.envelopes.noteOn(false);
        for (auto& fs : v.filterStates)
            fs.reset();
    }
    else
    {
        v.envelopes.noteOn(true);
    }

    for (int o = 0; o < kNumOscillators; ++o)
    {
        v.oscStates[static_cast<size_t>(o)].reset(
            startPhases[static_cast<size_t>(o)],
            static_cast<uint32_t>((targetIdx + 1) * 2654435761u + static_cast<uint32_t>(o) * 40503u + static_cast<uint32_t>(monotonicAge_)));
    }

    rebuildActiveList();
}

void VoiceManager::noteOff(int midiNote) noexcept
{
    if (playMode_ != PlayMode::Poly)
    {
        for (int i = 0; i < heldCount_; ++i)
        {
            if (heldNotes_[static_cast<size_t>(i)].midiNote == midiNote)
            {
                for (int j = i; j < heldCount_ - 1; ++j)
                    heldNotes_[static_cast<size_t>(j)] = heldNotes_[static_cast<size_t>(j + 1)];
                --heldCount_;
                break;
            }
        }

        auto& v = voices_[0];
        if (!v.active)
            return;

        if (heldCount_ > 0)
        {
            const int winIdx = selectMonoPriorityIndex();
            const auto& winner = heldNotes_[static_cast<size_t>(winIdx)];
            v.midiNote = winner.midiNote;
            v.velocity = winner.velocity;
            v.targetPitchMidi = static_cast<float>(winner.midiNote);
            if (glideMs_ <= 0.5f)
                v.currentPitchMidi = v.targetPitchMidi;
            v.releasing = false;
            v.sustained = false;
            if (playMode_ == PlayMode::Mono)
            {
                pushGhostTail(v.lastSampleL, v.lastSampleR);
                v.envelopes.noteOn(true);
            }
        }
        else
        {
            if (sustainPedalDown_)
            {
                v.sustained = true;
            }
            else
            {
                v.releasing = true;
                v.envelopes.noteOff();
            }
        }
        return;
    }

    for (int i = 0; i < maxVoices_; ++i)
    {
        auto& v = voices_[static_cast<size_t>(i)];
        if (v.active && !v.releasing && v.midiNote == midiNote)
        {
            if (sustainPedalDown_)
            {
                v.sustained = true;
            }
            else
            {
                v.releasing = true;
                v.envelopes.noteOff();
            }
        }
    }
}

void VoiceManager::setSustainPedal(bool down) noexcept
{
    sustainPedalDown_ = down;
    if (!down)
    {
        for (int i = 0; i < maxVoices_; ++i)
        {
            auto& v = voices_[static_cast<size_t>(i)];
            if (v.active && v.sustained)
            {
                v.sustained = false;
                v.releasing = true;
                v.envelopes.noteOff();
            }
        }
    }
}

void VoiceManager::allNotesOff() noexcept
{
    heldCount_ = 0;
    sustainPedalDown_ = false;
    for (int i = 0; i < maxVoices_; ++i)
    {
        auto& v = voices_[static_cast<size_t>(i)];
        if (v.active)
        {
            v.sustained = false;
            v.releasing = true;
            v.envelopes.noteOff();
        }
    }
}

void VoiceManager::advanceVoiceControls(int numSamples,
                                        AmpEnvMode envMode,
                                        const std::array<bool, kNumOscillators>& oscBypassed) noexcept
{
    const float glideCoeff = (glideMs_ > 0.5f)
                                 ? std::exp(-static_cast<float>(numSamples) / static_cast<float>(glideMs_ * 0.001 * sampleRate_))
                                 : 0.0f;

    bool deactivatedAny = false;
    for (int idx = 0; idx < activeCount_; ++idx)
    {
        auto& v = voices_[static_cast<size_t>(activeIndices_[static_cast<size_t>(idx)])];
        v.currentPitchMidi = v.targetPitchMidi + glideCoeff * (v.currentPitchMidi - v.targetPitchMidi);

        if (v.envelopes.isVoiceFinished(envMode, oscBypassed))
        {
            v.active = false;
            v.releasing = false;
            v.lastPeakEnv = 0.0f;
            v.lastSampleL = 0.0f;
            v.lastSampleR = 0.0f;
            deactivatedAny = true;
        }
    }

    if (deactivatedAny)
        rebuildActiveList();
}

void VoiceManager::advanceEnvelopesAndControlsForTest(int numSamples, const dsp::AdsrParams& params) noexcept
{
    float dummy = 0.0f;
    for (int idx = 0; idx < activeCount_; ++idx)
    {
        auto& v = voices_[static_cast<size_t>(activeIndices_[static_cast<size_t>(idx)])];
        v.lastPeakEnv = v.envelopes.ampMasterEnv.processBlock(params, sampleRate_, numSamples, dummy);
    }
    advanceVoiceControls(numSamples, AmpEnvMode::Master, {false, false, false});
}

void VoiceManager::rebuildActiveList() noexcept
{
    activeCount_ = 0;
    activeMask_ = 0;
    for (int i = 0; i < maxVoices_; ++i)
    {
        if (voices_[static_cast<size_t>(i)].active)
        {
            activeIndices_[static_cast<size_t>(activeCount_++)] = i;
            activeMask_ |= (uint64_t{1} << i);
        }
    }
}

} // namespace circular::engine
