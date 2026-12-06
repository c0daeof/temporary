#include "neuralworld/neural_io.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace nw {
namespace {

constexpr NeuralValue kQ8One = 256;

NeuralValue ratio_q8_8(Milli value, Milli max) noexcept {
  if (max <= 0 || value <= 0) {
    return 0;
  }
  if (value >= max) {
    return kQ8One;
  }
  const std::int64_t scaled = static_cast<std::int64_t>(value) * kQ8One;
  const std::int64_t rounded =
      (scaled + static_cast<std::int64_t>(max) / 2) / max;
  if (rounded > kQ8One) {
    return kQ8One;
  }
  return static_cast<NeuralValue>(rounded);
}

constexpr std::array<MoveDir, kNeuralOutputChannels> kActionChannels{{
    MoveDir::N,
    MoveDir::NE,
    MoveDir::E,
    MoveDir::SE,
    MoveDir::S,
    MoveDir::SW,
    MoveDir::W,
    MoveDir::NW,
    MoveDir::None,
}};

} // namespace

void encode_sensors(const Sensors& sensors, NeuralInputs& out) noexcept {
  out = NeuralInputs{};

  for (std::size_t direction = 0; direction < kSensorDirections.size();
       ++direction) {
    const std::int8_t terrain = sensors.terrain[direction];
    if (terrain == -1) {
      out.values[direction] = kQ8One;
    } else if (terrain == 1) {
      out.values[8 + direction] = kQ8One;
    }
    if (sensors.neighbour_body[direction] != 0) {
      out.values[16 + direction] = kQ8One;
    }
  }

  if (sensors.supported != 0) {
    out.values[24] = kQ8One;
  }

  switch (sensors.last_intent) {
  case MoveDir::None:
    out.values[25] = kQ8One;
    break;
  case MoveDir::N:
    out.values[26] = kQ8One;
    break;
  case MoveDir::NE:
    out.values[27] = kQ8One;
    break;
  case MoveDir::E:
    out.values[28] = kQ8One;
    break;
  case MoveDir::SE:
    out.values[29] = kQ8One;
    break;
  case MoveDir::S:
    out.values[30] = kQ8One;
    break;
  case MoveDir::SW:
    out.values[31] = kQ8One;
    break;
  case MoveDir::W:
    out.values[32] = kQ8One;
    break;
  case MoveDir::NW:
    out.values[33] = kQ8One;
    break;
  default:
    out.values[25] = kQ8One;
    break;
  }

  out.values[34] = ratio_q8_8(sensors.energy, sensors.max_energy);
  out.values[35] = ratio_q8_8(sensors.health, sensors.max_health);
}

ActionCommand decode_action(const NeuralOutputs& outputs) noexcept {
  NeuralValue best = outputs.values[0];
  std::uint8_t best_channel = 0;
  std::uint8_t best_count = 1;

  for (std::uint8_t channel = 1; channel < kNeuralOutputChannels; ++channel) {
    if (outputs.values[channel] > best) {
      best = outputs.values[channel];
      best_channel = channel;
      best_count = 1;
    } else if (outputs.values[channel] == best) {
      ++best_count;
    }
  }

  ActionCommand command{};
  if (best <= 0 || best_count != 1 || best_channel == 8) {
    return command;
  }
  command.move = kActionChannels[best_channel];
  return command;
}

} // namespace nw
