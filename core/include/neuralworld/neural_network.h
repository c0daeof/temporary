#ifndef NEURALWORLD_NEURAL_NETWORK_H
#define NEURALWORLD_NEURAL_NETWORK_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace nw {

class NeuralController;

inline constexpr std::uint16_t kMaxNeuronsPerNetwork = 128;
inline constexpr std::uint16_t kMaxSynapsesPerNetwork = 192;
inline constexpr std::uint16_t kMaxGeneration = 0xFFFFu;
inline constexpr std::uint16_t kInvalidNetworkSlot = 0xFFFFu;

// Schema-specific channel counts. Schema 1 and 2 remain historical and must
// not inherit the larger Stage 05 capacity.
inline constexpr std::uint8_t kSchema1InputChannels = 40;
inline constexpr std::uint8_t kSchema1OutputChannels = 9;
inline constexpr std::uint8_t kSchema2InputChannels = 64;
inline constexpr std::uint8_t kSchema2OutputChannels = 14;
inline constexpr std::uint8_t kSchema3InputChannels = 80;
inline constexpr std::uint8_t kSchema3OutputChannels = 14;

inline constexpr std::uint8_t kNeuralInputChannels = kSchema3InputChannels;
inline constexpr std::uint8_t kNeuralOutputChannels = kSchema3OutputChannels;

static_assert(kSchema3InputChannels <= kNeuralInputChannels,
              "schema 3 must fit the current input capacity");
inline constexpr std::int16_t kMaxWeightQ8_8 = 1024;
inline constexpr std::int16_t kMaxBiasQ8_8 = 1024;
inline constexpr std::int16_t kActionThresholdQ8_8 = 64;

using NeuralWeight = std::int16_t; // Q8.8
using NeuralValue = std::int16_t;  // Q8.8

struct NeuronId {
    std::uint16_t slot = kInvalidNetworkSlot;
    std::uint16_t generation = 0;
};

struct SynapseId {
    std::uint16_t slot = kInvalidNetworkSlot;
    std::uint16_t generation = 0;
};

enum class NeuronKind : std::uint8_t {
    Input = 0,
    Hidden = 1,
    Output = 2,
};

enum class Activation : std::uint8_t {
    Identity = 0,
    Relu = 1,
    // Reserved for later stages; rejected by Stage 03 validation.
    TanhApprox = 2,
    SigmoidApprox = 3,
};

inline constexpr std::uint8_t kSynapseFlagEnabled = 1u << 0;

struct Neuron {
    NeuronId id{};
    NeuralWeight bias_q8_8 = 0;
    NeuralValue output_q8_8 = 0;
    NeuronKind kind = NeuronKind::Hidden;
    Activation activation = Activation::Identity;
    std::uint8_t channel = 0;
    std::uint8_t flags = 0;
};

struct Synapse {
    SynapseId id{};
    NeuronId from{};
    NeuronId to{};
    NeuralWeight weight_q8_8 = 0;
    std::uint8_t flags = 0;
    std::uint8_t reserved = 0;
};

enum class NetworkError : std::uint8_t {
    None = 0,
    CapacityExhausted,
    InvalidNeuronId,
    InvalidNeuronKind,
    InvalidActivation,
    InvalidChannel,
    DuplicateInputChannel,
    DuplicateOutputChannel,
    InvalidNeuronFlags,
    InvalidSynapseId,
    InvalidEndpoint,
    InputHasIncoming,
    InvalidWeight,
    DuplicateConnection,
    InvalidSynapseFlags,
    CounterMismatch,
    InvalidSchemaVersion,
    InvalidInputValue,
};

struct NetworkResult {
    NetworkError error = NetworkError::None;
    NeuronId neuron{};
    SynapseId synapse{};
    std::uint16_t slot = kInvalidNetworkSlot;
    std::uint8_t input_channel = 0xFF;

    bool ok() const noexcept { return error == NetworkError::None; }
};

struct NeuralInputs {
    std::array<NeuralValue, kNeuralInputChannels> values{};
};

struct NeuralOutputs {
    std::array<NeuralValue, kNeuralOutputChannels> values{};
};

class Network {
public:
    Network() = default;

    NetworkResult add_neuron(NeuronKind kind, Activation activation,
                             std::uint8_t channel, NeuralWeight bias_q8_8,
                             NeuronId& out) noexcept;
    NetworkResult remove_neuron(NeuronId id) noexcept;
    const Neuron* neuron(NeuronId id) const noexcept;

    NetworkResult add_synapse(NeuronId from, NeuronId to,
                              NeuralWeight weight_q8_8,
                              SynapseId& out) noexcept;
    NetworkResult remove_synapse(SynapseId id) noexcept;
    NetworkResult set_synapse_enabled(SynapseId id, bool enabled) noexcept;
    const Synapse* synapse(SynapseId id) const noexcept;

    std::uint16_t active_neuron_count() const noexcept {
        return active_neurons_;
    }
    std::uint16_t active_synapse_count() const noexcept {
        return active_synapses_;
    }

    // Read-only slot access for diagnostics/viewers. Free slots return nullptr.
    static constexpr std::uint16_t neuron_capacity() noexcept {
        return kMaxNeuronsPerNetwork;
    }
    static constexpr std::uint16_t synapse_capacity() noexcept {
        return kMaxSynapsesPerNetwork;
    }
    const Neuron* neuron_at_slot(std::uint16_t slot) const noexcept;
    const Synapse* synapse_at_slot(std::uint16_t slot) const noexcept;

    // Channel counts implied by the configured schema (0 for unknown schema).
    std::uint8_t input_channel_count() const noexcept {
        return input_channel_count(input_schema_version_);
    }
    std::uint8_t output_channel_count() const noexcept {
        return output_channel_count(output_schema_version_);
    }

    NetworkResult evaluate(const NeuralInputs& inputs,
                           NeuralOutputs& outputs) noexcept;
    void reset_state() noexcept;

    void clear() noexcept;
    NetworkResult validate() const noexcept;

    // Stage 04.3 schema version transition. Empty legacy networks created by
    // Network{} remain schema 1 until configured by the default factory.
    void set_schema_versions(std::uint32_t input, std::uint32_t output) noexcept {
        input_schema_version_ = input;
        output_schema_version_ = output;
    }
    std::uint32_t input_schema_version() const noexcept {
        return input_schema_version_;
    }
    std::uint32_t output_schema_version() const noexcept {
        return output_schema_version_;
    }

private:
    friend struct NetworkTestAccess;
    friend class NeuralController;
    friend struct SnapshotAccess;

    std::array<Neuron, kMaxNeuronsPerNetwork> neurons_{};
    std::array<Synapse, kMaxSynapsesPerNetwork> synapses_{};
    std::uint16_t active_neurons_ = 0;
    std::uint16_t active_synapses_ = 0;
    std::uint64_t topology_revision_ = 0;
    std::uint32_t input_schema_version_ = 1;
    std::uint32_t output_schema_version_ = 1;

    std::uint16_t find_neuron_slot(NeuronId id) const noexcept;
    std::uint16_t find_synapse_slot(SynapseId id) const noexcept;
    std::uint16_t find_free_neuron_slot() const noexcept;
    std::uint16_t find_free_synapse_slot() const noexcept;
    static bool valid_kind(NeuronKind kind) noexcept;
    static bool valid_activation(Activation activation) noexcept;
    static std::uint8_t input_channel_count(std::uint32_t schema) noexcept;
    static std::uint8_t output_channel_count(std::uint32_t schema) noexcept;
    static bool valid_channel(NeuronKind kind, std::uint8_t channel,
                              std::uint32_t input_schema,
                              std::uint32_t output_schema) noexcept;
    static std::int32_t q8_mul(std::int16_t a, std::int16_t b) noexcept;
    static std::int32_t q8_add_sat(std::int32_t accum,
                                   std::int32_t addend) noexcept;
    static std::int32_t clamp_accum(std::int32_t value) noexcept;
    static NeuralValue activate(Activation activation,
                                std::int32_t value) noexcept;
    void bump_revision() noexcept;
};

} // namespace nw

#endif // NEURALWORLD_NEURAL_NETWORK_H
