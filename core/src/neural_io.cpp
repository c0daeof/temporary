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
  out.values[36] = ratio_q8_8(sensors.fatigue, sensors.max_fatigue);
  out.values[37] =
      ratio_q8_8(sensors.carried_mass, sensors.max_carry_mass);
  out.values[38] = ratio_q8_8(
      static_cast<Milli>(sensors.carried_items),
      static_cast<Milli>(kInventoryCapacity));
  out.values[39] = 0;

  for (std::size_t direction = 0; direction < kSensorDirections.size();
       ++direction) {
    out.values[40 + direction] =
        sensors.item_present[direction] != 0 ? kQ8One : 0;
    out.values[48 + direction] =
        sensors.item_is_food[direction] != 0 ? kQ8One : 0;
    const std::uint32_t freshness = sensors.item_freshness[direction];
    const std::uint32_t normalized = (freshness * 256U + 127U) / 255U;
    out.values[56 + direction] = static_cast<NeuralValue>(
        normalized > kQ8One ? kQ8One : normalized);
    out.values[64 + direction] =
        sensors.plant_present[direction] != 0 ? kQ8One : 0;
    const std::uint64_t edible =
        static_cast<std::uint64_t>(sensors.plant_edible[direction]) *
            256ULL +
        127ULL;
    const std::uint64_t encoded = edible / 255ULL;
    out.values[72 + direction] = static_cast<NeuralValue>(
        encoded > 256ULL ? 256ULL : encoded);
  }
}

ActionCommand decode_action(const NeuralOutputs& outputs) noexcept {
  NeuralValue best = outputs.values[0];
  std::uint8_t best_channel = 0;
  std::uint8_t best_count = 1;

  for (std::uint8_t channel = 1; channel <= 8; ++channel) {
    if (outputs.values[channel] > best) {
      best = outputs.values[channel];
      best_channel = channel;
      best_count = 1;
    } else if (outputs.values[channel] == best) {
      ++best_count;
    }
  }

  ActionCommand command{};
  if (best > 0 && best_count == 1 && best_channel != 8) {
    command.move = kActionChannels[best_channel];
  }

  NeuralValue best_action = outputs.values[9];
  std::uint8_t best_action_channel = 9;
  std::uint8_t best_action_count = 1;
  for (std::uint8_t channel = 10; channel <= 13; ++channel) {
    if (outputs.values[channel] > best_action) {
      best_action = outputs.values[channel];
      best_action_channel = channel;
      best_action_count = 1;
    } else if (outputs.values[channel] == best_action) {
      ++best_action_count;
    }
  }
  if (best_action > 0 && best_action_count == 1) {
    command.action =
        static_cast<ActionKind>(best_action_channel - 9);
  }
  return command;
}

} // namespace nw
