#pragma once

#include "../Core/Types.h"
#include "../DSP/ModulationEngine.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_core/juce_core.h>
#include <mutex>
#include <nlohmann/json.hpp>
#include <vector>

namespace circular::engine
{

inline constexpr int kMaxEdgesPerInput = 16;

struct AudioWire
{
    uint32_t id{0};
    AudioOutputPort source{AudioOutputPort::Osc1Out};
    AudioInputPort dest{AudioInputPort::Filter1AIn};
    float gain{1.0f};
    bool enabled{true};
};

struct CompiledInputPlan
{
    InputInheritanceState state{InputInheritanceState::InheritDefault};
    int edgeCount{0};
    struct Edge
    {
        AudioOutputPort source{AudioOutputPort::Osc1Out};
        float gain{1.0f};
    };
    std::array<Edge, kMaxEdgesPerInput> edges{};
};

struct CompiledGraphPlan
{
    uint64_t version{1};
    bool valid{true};
    bool isPureDefaultTopology{true};
    bool hasFeedbackLoop{false};
    std::array<CompiledInputPlan, kNumAudioInputs> inputs{};
    std::array<AudioNodeId, kNumAudioNodes> executionOrder{};
    int executionStepCount{0};
};

/**
 * Unified, inheritance-based Modular Wire & Matrix Routing Graph.
 * Enforces 3-state Input Inheritance (InheritDefault, Custom, Disconnected),
 * runs Kahn's topological sort with zero-delay cycle rejection and explicit z^-1 feedback support,
 * syncs CV modulation routes into ModulationEngine as the Single Source of Truth,
 * and swaps CompiledGraphPlan into the audio thread lock-free via quiescent-state RCU.
 */
class RoutingGraph
{
public:
    struct AudioReaderGuard
    {
        explicit AudioReaderGuard(const RoutingGraph& g) noexcept : graph(g)
        {
            graph.audioReaders_.fetch_add(1, std::memory_order_acq_rel);
        }
        ~AudioReaderGuard() noexcept
        {
            graph.audioReaders_.fetch_sub(1, std::memory_order_release);
        }
        AudioReaderGuard(const AudioReaderGuard&) = delete;
        AudioReaderGuard& operator=(const AudioReaderGuard&) = delete;
        const RoutingGraph& graph;
    };

    RoutingGraph();
    ~RoutingGraph();

    RoutingGraph(const RoutingGraph&) = delete;
    RoutingGraph& operator=(const RoutingGraph&) = delete;

    // Binds the underlying ModulationEngine so CV wires & Matrix edits stay 100% unified
    void bindModulationEngine(dsp::ModulationEngine* modEngine);

    // Lock-free audio-thread accessor (guard lifetime spans plan consumption)
    [[nodiscard]] const CompiledGraphPlan* acquireActivePlan() const noexcept
    {
        return activePlan_.load(std::memory_order_acquire);
    }

    // Audio Patchbay Mutations (Off-thread)
    [[nodiscard]] InputInheritanceState getAudioInputState(AudioInputPort port) const;
    bool setAudioInputState(AudioInputPort port, InputInheritanceState state, juce::String* outError = nullptr);
    bool resetAudioInputToDefault(AudioInputPort port);

    // Returns assigned wire id (>0) on success, or 0 on cycle/capacity rejection (outError populated)
    uint32_t addAudioWire(AudioOutputPort src, AudioInputPort dst, float gain = 1.0f, juce::String* outError = nullptr);
    bool removeAudioWire(uint32_t wireId);
    [[nodiscard]] std::vector<AudioWire> getAudioWires() const;

    // Unified CV Modulation Matrix <-> Patchbay Mutations (Off-thread Single Source of Truth)
    [[nodiscard]] InputInheritanceState getCvDestState(ModDest dest) const;
    bool setCvDestState(ModDest dest, InputInheritanceState state);
    bool resetCvDestToDefault(ModDest dest);

    // Adds or updates a ModRoute (when route.id == 0, allocates new ID). Connecting transitions dest -> Custom.
    uint32_t addOrUpdateModRoute(const dsp::ModRoute& route);
    bool removeModRoute(uint32_t routeId);
    [[nodiscard]] std::vector<dsp::ModRoute> getModRoutes() const;

    // Full patch reset & preset serialization
    void resetPatchToDefault();
    bool compileAndSwapDefault();

    [[nodiscard]] juce::String getLastError() const;
    [[nodiscard]] uint64_t getActiveVersion() const noexcept
    {
        return activePlan_.load(std::memory_order_acquire)->version;
    }

    [[nodiscard]] nlohmann::json toJson() const;
    bool fromJson(const nlohmann::json& j, juce::String* outError = nullptr);

    [[nodiscard]] static AudioNodeId ownerNodeOfOutput(AudioOutputPort port) noexcept;
    [[nodiscard]] static AudioNodeId ownerNodeOfInput(AudioInputPort port) noexcept;

private:
    bool compileCandidateAndSwap(const std::array<InputInheritanceState, kNumAudioInputs>& candInputStates,
                                 const std::vector<AudioWire>& candWires,
                                 const std::array<InputInheritanceState, kNumModDests>& candCvStates,
                                 const std::vector<dsp::ModRoute>& candModRoutes,
                                 juce::String* outError);

    static bool buildPlan(const std::array<InputInheritanceState, kNumAudioInputs>& inputStates,
                          const std::vector<AudioWire>& wires,
                          CompiledGraphPlan& outPlan,
                          juce::String& outError);

    mutable std::mutex graphMutex_;
    dsp::ModulationEngine* boundModEngine_{nullptr};

    std::array<InputInheritanceState, kNumAudioInputs> audioInputStates_{};
    std::vector<AudioWire> audioWires_;
    std::array<InputInheritanceState, kNumModDests> cvDestStates_{};
    std::vector<dsp::ModRoute> modRoutes_;

    uint32_t nextWireId_{1};
    uint32_t nextRouteId_{1};
    juce::String lastError_;

    CompiledGraphPlan defaultPlan_;
    std::atomic<const CompiledGraphPlan*> activePlan_{&defaultPlan_};
    mutable std::atomic<uint32_t> audioReaders_{0};
    std::vector<CompiledGraphPlan*> retiredPlans_;
    uint64_t nextVersion_{1};
};

} // namespace circular::engine
