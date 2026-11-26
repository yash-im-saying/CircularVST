#include "RoutingGraph.h"

#include <algorithm>
#include <queue>

namespace circular::engine
{

namespace
{

bool getDefaultSourceForInput(AudioInputPort dst, AudioOutputPort& outSrc) noexcept
{
    switch (dst)
    {
        case AudioInputPort::Filter1AIn: outSrc = AudioOutputPort::Osc1Out; return true;
        case AudioInputPort::Filter1BIn: outSrc = AudioOutputPort::Filter1AOut; return true;
        case AudioInputPort::Filter2AIn: outSrc = AudioOutputPort::Osc2Out; return true;
        case AudioInputPort::Filter2BIn: outSrc = AudioOutputPort::Filter2AOut; return true;
        case AudioInputPort::Filter3AIn: outSrc = AudioOutputPort::Osc3Out; return true;
        case AudioInputPort::Filter3BIn: outSrc = AudioOutputPort::Filter3AOut; return true;
        case AudioInputPort::AmpVca1In: outSrc = AudioOutputPort::Filter1BOut; return true;
        case AudioInputPort::AmpVca2In: outSrc = AudioOutputPort::Filter2BOut; return true;
        case AudioInputPort::AmpVca3In: outSrc = AudioOutputPort::Filter3BOut; return true;
        case AudioInputPort::MixerIn1: outSrc = AudioOutputPort::AmpVca1Out; return true;
        case AudioInputPort::MixerIn2: outSrc = AudioOutputPort::AmpVca2Out; return true;
        case AudioInputPort::MixerIn3: outSrc = AudioOutputPort::AmpVca3Out; return true;
        case AudioInputPort::FeedbackDelayIn: return false;
        case AudioInputPort::VoiceOutIn: outSrc = AudioOutputPort::VoiceMixerL; return true;
        default: return false;
    }
}

bool checkReachable(const std::array<std::array<bool, kNumAudioNodes>, kNumAudioNodes>& adj,
                    AudioNodeId from,
                    AudioNodeId target) noexcept
{
    std::array<bool, kNumAudioNodes> visited{};
    std::queue<int> q;
    q.push(static_cast<int>(from));
    visited[static_cast<size_t>(from)] = true;

    while (!q.empty())
    {
        const int cur = q.front();
        q.pop();
        for (int nxt = 0; nxt < kNumAudioNodes; ++nxt)
        {
            if (adj[static_cast<size_t>(cur)][static_cast<size_t>(nxt)])
            {
                if (nxt == static_cast<int>(target))
                    return true;
                if (!visited[static_cast<size_t>(nxt)])
                {
                    visited[static_cast<size_t>(nxt)] = true;
                    q.push(nxt);
                }
            }
        }
    }
    return false;
}

} // namespace

AudioNodeId RoutingGraph::ownerNodeOfOutput(AudioOutputPort port) noexcept
{
    switch (port)
    {
        case AudioOutputPort::Osc1Out: return AudioNodeId::Osc1;
        case AudioOutputPort::Osc2Out: return AudioNodeId::Osc2;
        case AudioOutputPort::Osc3Out: return AudioNodeId::Osc3;
        case AudioOutputPort::Filter1AOut: return AudioNodeId::Filter1A;
        case AudioOutputPort::Filter1BOut: return AudioNodeId::Filter1B;
        case AudioOutputPort::Filter2AOut: return AudioNodeId::Filter2A;
        case AudioOutputPort::Filter2BOut: return AudioNodeId::Filter2B;
        case AudioOutputPort::Filter3AOut: return AudioNodeId::Filter3A;
        case AudioOutputPort::Filter3BOut: return AudioNodeId::Filter3B;
        case AudioOutputPort::AmpVca1Out: return AudioNodeId::AmpVca1;
        case AudioOutputPort::AmpVca2Out: return AudioNodeId::AmpVca2;
        case AudioOutputPort::AmpVca3Out: return AudioNodeId::AmpVca3;
        case AudioOutputPort::VoiceMixerL:
        case AudioOutputPort::VoiceMixerR: return AudioNodeId::VoiceMixer;
        case AudioOutputPort::FeedbackDelayOut: return AudioNodeId::FeedbackDelayRead;
        default: return AudioNodeId::Osc1;
    }
}

AudioNodeId RoutingGraph::ownerNodeOfInput(AudioInputPort port) noexcept
{
    switch (port)
    {
        case AudioInputPort::Filter1AIn: return AudioNodeId::Filter1A;
        case AudioInputPort::Filter1BIn: return AudioNodeId::Filter1B;
        case AudioInputPort::Filter2AIn: return AudioNodeId::Filter2A;
        case AudioInputPort::Filter2BIn: return AudioNodeId::Filter2B;
        case AudioInputPort::Filter3AIn: return AudioNodeId::Filter3A;
        case AudioInputPort::Filter3BIn: return AudioNodeId::Filter3B;
        case AudioInputPort::AmpVca1In: return AudioNodeId::AmpVca1;
        case AudioInputPort::AmpVca2In: return AudioNodeId::AmpVca2;
        case AudioInputPort::AmpVca3In: return AudioNodeId::AmpVca3;
        case AudioInputPort::MixerIn1:
        case AudioInputPort::MixerIn2:
        case AudioInputPort::MixerIn3: return AudioNodeId::VoiceMixer;
        case AudioInputPort::FeedbackDelayIn: return AudioNodeId::FeedbackDelayWrite;
        case AudioInputPort::VoiceOutIn: return AudioNodeId::VoiceOut;
        default: return AudioNodeId::VoiceOut;
    }
}

RoutingGraph::RoutingGraph()
{
    audioInputStates_.fill(InputInheritanceState::InheritDefault);
    cvDestStates_.fill(InputInheritanceState::InheritDefault);

    juce::String err;
    buildPlan(audioInputStates_, audioWires_, defaultPlan_, err);
    defaultPlan_.version = 1;
    activePlan_.store(&defaultPlan_, std::memory_order_release);
}

RoutingGraph::~RoutingGraph()
{
    const auto* active = activePlan_.load(std::memory_order_relaxed);
    for (auto* p : retiredPlans_)
        delete p;
    retiredPlans_.clear();
    if (active != nullptr && active != &defaultPlan_)
        delete active;
}

void RoutingGraph::bindModulationEngine(dsp::ModulationEngine* modEngine)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    boundModEngine_ = modEngine;
    if (boundModEngine_ != nullptr)
        boundModEngine_->setRouteTable(modRoutes_, cvDestStates_);
}

bool RoutingGraph::buildPlan(const std::array<InputInheritanceState, kNumAudioInputs>& inputStates,
                             const std::vector<AudioWire>& wires,
                             CompiledGraphPlan& outPlan,
                             juce::String& outError)
{
    outPlan = CompiledGraphPlan{};
    std::array<std::array<bool, kNumAudioNodes>, kNumAudioNodes> adj{};
    std::array<int, kNumAudioNodes> inDegree{};

    bool allInheritDefault = true;
    for (int i = 0; i < kNumAudioInputs; ++i)
    {
        const auto dstPort = static_cast<AudioInputPort>(i);
        const auto st = inputStates[static_cast<size_t>(i)];
        outPlan.inputs[static_cast<size_t>(i)].state = st;

        if (st != InputInheritanceState::InheritDefault)
            allInheritDefault = false;

        if (st == InputInheritanceState::Disconnected)
            continue;

        if (st == InputInheritanceState::InheritDefault)
        {
            AudioOutputPort defSrc{};
            if (getDefaultSourceForInput(dstPort, defSrc))
            {
                auto& inp = outPlan.inputs[static_cast<size_t>(i)];
                inp.edges[0] = {defSrc, 1.0f};
                inp.edgeCount = 1;
            }
        }
        else // Custom
        {
            auto& inp = outPlan.inputs[static_cast<size_t>(i)];
            for (const auto& w : wires)
            {
                if (!w.enabled || w.dest != dstPort)
                    continue;
                if (inp.edgeCount >= kMaxEdgesPerInput)
                {
                    outError = "Exceeded maximum fan-in wires on destination input.";
                    return false;
                }
                inp.edges[static_cast<size_t>(inp.edgeCount++)] = {w.source, w.gain};
            }
        }
    }

    if (!wires.empty())
        allInheritDefault = false;

    for (int i = 0; i < kNumAudioInputs; ++i)
    {
        const auto dstNode = ownerNodeOfInput(static_cast<AudioInputPort>(i));
        const auto& inp = outPlan.inputs[static_cast<size_t>(i)];
        for (int e = 0; e < inp.edgeCount; ++e)
        {
            const auto srcNode = ownerNodeOfOutput(inp.edges[static_cast<size_t>(e)].source);
            if (!adj[static_cast<size_t>(srcNode)][static_cast<size_t>(dstNode)])
            {
                adj[static_cast<size_t>(srcNode)][static_cast<size_t>(dstNode)] = true;
                ++inDegree[static_cast<size_t>(dstNode)];
            }
        }
    }

    // Kahn's topological sort across instantaneous edges
    std::queue<int> ready;
    for (int n = 0; n < kNumAudioNodes; ++n)
    {
        if (inDegree[static_cast<size_t>(n)] == 0)
            ready.push(n);
    }

    int step = 0;
    while (!ready.empty())
    {
        const int u = ready.front();
        ready.pop();
        outPlan.executionOrder[static_cast<size_t>(step++)] = static_cast<AudioNodeId>(u);

        for (int v = 0; v < kNumAudioNodes; ++v)
        {
            if (adj[static_cast<size_t>(u)][static_cast<size_t>(v)])
            {
                if (--inDegree[static_cast<size_t>(v)] == 0)
                    ready.push(v);
            }
        }
    }

    if (step < kNumAudioNodes)
    {
        outError = "Rejected zero-delay cycle: route feedback through Feedback Delay (z^-1) node.";
        return false;
    }

    outPlan.executionStepCount = step;
    outPlan.isPureDefaultTopology = allInheritDefault;
    outPlan.hasFeedbackLoop = checkReachable(adj, AudioNodeId::FeedbackDelayRead, AudioNodeId::FeedbackDelayWrite);
    outPlan.valid = true;
    return true;
}

bool RoutingGraph::compileCandidateAndSwap(const std::array<InputInheritanceState, kNumAudioInputs>& candInputStates,
                                           const std::vector<AudioWire>& candWires,
                                           const std::array<InputInheritanceState, kNumModDests>& candCvStates,
                                           const std::vector<dsp::ModRoute>& candModRoutes,
                                           juce::String* outError)
{
    auto* nextPlan = new CompiledGraphPlan();
    juce::String err;
    if (!buildPlan(candInputStates, candWires, *nextPlan, err))
    {
        delete nextPlan;
        lastError_ = err;
        if (outError != nullptr)
            *outError = err;
        return false;
    }

    audioInputStates_ = candInputStates;
    audioWires_ = candWires;
    cvDestStates_ = candCvStates;
    modRoutes_ = candModRoutes;
    lastError_.clear();

    nextPlan->version = ++nextVersion_;
    const auto* prev = activePlan_.exchange(nextPlan, std::memory_order_acq_rel);
    if (prev != nullptr && prev != &defaultPlan_)
        retiredPlans_.push_back(const_cast<CompiledGraphPlan*>(prev));

    if (audioReaders_.load(std::memory_order_acquire) == 0u)
    {
        for (auto* p : retiredPlans_)
            delete p;
        retiredPlans_.clear();
    }

    if (boundModEngine_ != nullptr)
        boundModEngine_->setRouteTable(modRoutes_, cvDestStates_);

    return true;
}

InputInheritanceState RoutingGraph::getAudioInputState(AudioInputPort port) const
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    const int idx = std::clamp(static_cast<int>(port), 0, kNumAudioInputs - 1);
    return audioInputStates_[static_cast<size_t>(idx)];
}

bool RoutingGraph::setAudioInputState(AudioInputPort port, InputInheritanceState state, juce::String* outError)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    auto candStates = audioInputStates_;
    auto candWires = audioWires_;

    candStates[static_cast<size_t>(port)] = state;
    if (state != InputInheritanceState::Custom)
    {
        std::erase_if(candWires, [port](const AudioWire& w) { return w.dest == port; });
    }
    return compileCandidateAndSwap(candStates, candWires, cvDestStates_, modRoutes_, outError);
}

bool RoutingGraph::resetAudioInputToDefault(AudioInputPort port)
{
    return setAudioInputState(port, InputInheritanceState::InheritDefault, nullptr);
}

uint32_t RoutingGraph::addAudioWire(AudioOutputPort src, AudioInputPort dst, float gain, juce::String* outError)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    if (audioWires_.size() >= static_cast<size_t>(kMaxCustomCables))
    {
        lastError_ = "Maximum custom audio wire limit reached.";
        if (outError != nullptr)
            *outError = lastError_;
        return 0u;
    }

    auto candStates = audioInputStates_;
    auto candWires = audioWires_;

    const uint32_t newId = nextWireId_++;
    candStates[static_cast<size_t>(dst)] = InputInheritanceState::Custom;
    candWires.push_back({newId, src, dst, gain, true});

    if (!compileCandidateAndSwap(candStates, candWires, cvDestStates_, modRoutes_, outError))
        return 0u;
    return newId;
}

bool RoutingGraph::removeAudioWire(uint32_t wireId)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    auto candStates = audioInputStates_;
    auto candWires = audioWires_;

    AudioInputPort affectedDst = AudioInputPort::Count;
    for (const auto& w : candWires)
    {
        if (w.id == wireId)
        {
            affectedDst = w.dest;
            break;
        }
    }
    if (affectedDst == AudioInputPort::Count)
        return false;

    std::erase_if(candWires, [wireId](const AudioWire& w) { return w.id == wireId; });

    const bool hasRemaining = std::any_of(candWires.begin(), candWires.end(),
                                          [affectedDst](const AudioWire& w) { return w.dest == affectedDst; });
    if (!hasRemaining && candStates[static_cast<size_t>(affectedDst)] == InputInheritanceState::Custom)
        candStates[static_cast<size_t>(affectedDst)] = InputInheritanceState::InheritDefault;

    return compileCandidateAndSwap(candStates, candWires, cvDestStates_, modRoutes_, nullptr);
}

std::vector<AudioWire> RoutingGraph::getAudioWires() const
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    return audioWires_;
}

InputInheritanceState RoutingGraph::getCvDestState(ModDest dest) const
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    const int idx = std::clamp(static_cast<int>(dest), 0, kNumModDests - 1);
    return cvDestStates_[static_cast<size_t>(idx)];
}

bool RoutingGraph::setCvDestState(ModDest dest, InputInheritanceState state)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    auto candCvStates = cvDestStates_;
    auto candRoutes = modRoutes_;
    candCvStates[static_cast<size_t>(dest)] = state;
    if (state != InputInheritanceState::Custom)
        std::erase_if(candRoutes, [dest](const dsp::ModRoute& r) { return r.dest == dest; });

    return compileCandidateAndSwap(audioInputStates_, audioWires_, candCvStates, candRoutes, nullptr);
}

bool RoutingGraph::resetCvDestToDefault(ModDest dest)
{
    return setCvDestState(dest, InputInheritanceState::InheritDefault);
}

uint32_t RoutingGraph::addOrUpdateModRoute(const dsp::ModRoute& route)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    auto candCvStates = cvDestStates_;
    auto candRoutes = modRoutes_;

    uint32_t assignedId = route.id;
    bool updated = false;
    if (assignedId != 0u)
    {
        for (auto& existing : candRoutes)
        {
            if (existing.id == assignedId)
            {
                existing = route;
                updated = true;
                break;
            }
        }
    }

    if (!updated)
    {
        if (candRoutes.size() >= static_cast<size_t>(kMaxMatrixRoutes))
            return 0u;
        assignedId = nextRouteId_++;
        dsp::ModRoute r = route;
        r.id = assignedId;
        candRoutes.push_back(r);
    }

    if (route.dest != ModDest::None)
        candCvStates[static_cast<size_t>(route.dest)] = InputInheritanceState::Custom;

    if (!compileCandidateAndSwap(audioInputStates_, audioWires_, candCvStates, candRoutes, nullptr))
        return 0u;
    return assignedId;
}

bool RoutingGraph::removeModRoute(uint32_t routeId)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    auto candCvStates = cvDestStates_;
    auto candRoutes = modRoutes_;

    ModDest affectedDest = ModDest::None;
    bool found = false;
    for (const auto& r : candRoutes)
    {
        if (r.id == routeId)
        {
            affectedDest = r.dest;
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    std::erase_if(candRoutes, [routeId](const dsp::ModRoute& r) { return r.id == routeId; });

    if (affectedDest != ModDest::None)
    {
        const bool hasRemaining = std::any_of(candRoutes.begin(), candRoutes.end(),
                                              [affectedDest](const dsp::ModRoute& r) { return r.dest == affectedDest; });
        if (!hasRemaining && candCvStates[static_cast<size_t>(affectedDest)] == InputInheritanceState::Custom)
            candCvStates[static_cast<size_t>(affectedDest)] = InputInheritanceState::InheritDefault;
    }

    return compileCandidateAndSwap(audioInputStates_, audioWires_, candCvStates, candRoutes, nullptr);
}

std::vector<dsp::ModRoute> RoutingGraph::getModRoutes() const
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    return modRoutes_;
}

void RoutingGraph::resetPatchToDefault()
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    std::array<InputInheritanceState, kNumAudioInputs> defAudio{};
    defAudio.fill(InputInheritanceState::InheritDefault);
    std::array<InputInheritanceState, kNumModDests> defCv{};
    defCv.fill(InputInheritanceState::InheritDefault);

    compileCandidateAndSwap(defAudio, {}, defCv, {}, nullptr);
}

bool RoutingGraph::compileAndSwapDefault()
{
    resetPatchToDefault();
    return true;
}

juce::String RoutingGraph::getLastError() const
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    return lastError_;
}

nlohmann::json RoutingGraph::toJson() const
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    nlohmann::json j;
    j["version"] = 1;

    nlohmann::json audioStatesArr = nlohmann::json::array();
    for (auto s : audioInputStates_)
        audioStatesArr.push_back(static_cast<int>(s));
    j["audioInputStates"] = audioStatesArr;

    nlohmann::json wiresArr = nlohmann::json::array();
    for (const auto& w : audioWires_)
    {
        wiresArr.push_back({
            {"id", w.id},
            {"source", static_cast<int>(w.source)},
            {"dest", static_cast<int>(w.dest)},
            {"gain", w.gain},
            {"enabled", w.enabled}
        });
    }
    j["audioWires"] = wiresArr;

    nlohmann::json cvStatesArr = nlohmann::json::array();
    for (auto s : cvDestStates_)
        cvStatesArr.push_back(static_cast<int>(s));
    j["cvDestStates"] = cvStatesArr;

    nlohmann::json routesArr = nlohmann::json::array();
    for (const auto& r : modRoutes_)
    {
        routesArr.push_back({
            {"id", r.id},
            {"source", static_cast<int>(r.source)},
            {"dest", static_cast<int>(r.dest)},
            {"depth", r.depth},
            {"bipolar", r.bipolar},
            {"enabled", r.enabled}
        });
    }
    j["modRoutes"] = routesArr;
    return j;
}

bool RoutingGraph::fromJson(const nlohmann::json& j, juce::String* outError)
{
    std::lock_guard<std::mutex> lock(graphMutex_);
    std::array<InputInheritanceState, kNumAudioInputs> candAudio{};
    candAudio.fill(InputInheritanceState::InheritDefault);
    std::array<InputInheritanceState, kNumModDests> candCv{};
    candCv.fill(InputInheritanceState::InheritDefault);
    std::vector<AudioWire> candWires;
    std::vector<dsp::ModRoute> candRoutes;

    uint32_t maxW = 0;
    uint32_t maxR = 0;

    if (j.contains("audioInputStates") && j["audioInputStates"].is_array())
    {
        const auto& arr = j["audioInputStates"];
        for (size_t i = 0; i < std::min(arr.size(), candAudio.size()); ++i)
            candAudio[i] = static_cast<InputInheritanceState>(std::clamp(arr[i].get<int>(), 0, 2));
    }

    if (j.contains("audioWires") && j["audioWires"].is_array())
    {
        for (const auto& item : j["audioWires"])
        {
            AudioWire w;
            w.id = item.value("id", nextWireId_++);
            w.source = static_cast<AudioOutputPort>(std::clamp(item.value("source", 0), 0, kNumAudioOutputs - 1));
            w.dest = static_cast<AudioInputPort>(std::clamp(item.value("dest", 0), 0, kNumAudioInputs - 1));
            w.gain = item.value("gain", 1.0f);
            w.enabled = item.value("enabled", true);
            maxW = std::max(maxW, w.id);
            candWires.push_back(w);
        }
    }

    if (j.contains("cvDestStates") && j["cvDestStates"].is_array())
    {
        const auto& arr = j["cvDestStates"];
        for (size_t i = 0; i < std::min(arr.size(), candCv.size()); ++i)
            candCv[i] = static_cast<InputInheritanceState>(std::clamp(arr[i].get<int>(), 0, 2));
    }

    if (j.contains("modRoutes") && j["modRoutes"].is_array())
    {
        for (const auto& item : j["modRoutes"])
        {
            dsp::ModRoute r;
            r.id = item.value("id", nextRouteId_++);
            r.source = static_cast<ModSource>(std::clamp(item.value("source", 0), 0, kNumModSources - 1));
            r.dest = static_cast<ModDest>(std::clamp(item.value("dest", 0), 0, kNumModDests - 1));
            r.depth = item.value("depth", 0.0f);
            r.bipolar = item.value("bipolar", true);
            r.enabled = item.value("enabled", true);
            maxR = std::max(maxR, r.id);
            candRoutes.push_back(r);
        }
    }

    nextWireId_ = std::max(nextWireId_, maxW + 1);
    nextRouteId_ = std::max(nextRouteId_, maxR + 1);

    return compileCandidateAndSwap(candAudio, candWires, candCv, candRoutes, outError);
}

} // namespace circular::engine
