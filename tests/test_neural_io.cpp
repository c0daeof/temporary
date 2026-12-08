#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>

#include "neuralworld/neural_io.h"
#include "neuralworld/sensors.h"

namespace {

using nw::ActionCommand;
using nw::ActionKind;
using nw::Milli;
using nw::MoveDir;
using nw::NeuralInputs;
using nw::NeuralOutputs;
using nw::NeuralValue;
using nw::Sensors;

void check_input_range(const NeuralInputs& inputs) {
  for (const NeuralValue value : inputs.values) {
    CHECK(value >= 0);
    CHECK(value <= 256);
  }
}

void set_terrain(Sensors& sensors, std::size_t direction,
                 std::int8_t value) {
  sensors.terrain[direction] = value;
}

void check_last_intent(MoveDir intent, std::uint8_t expected_channel) {
  Sensors sensors{};
  sensors.last_intent = intent;
  NeuralInputs inputs;
  nw::encode_sensors(sensors, inputs);
  for (std::size_t channel = 25; channel <= 33; ++channel) {
    CHECK_EQ(inputs.values[channel], channel == expected_channel ? 256 : 0);
  }
}

struct RatioCase {
  Milli value;
  Milli max;
  NeuralValue expected;
};

void check_ratio_channel(std::uint8_t channel, Milli max_energy,
                         Milli max_health) {
  const std::array<RatioCase, 11> cases{{
      {0, 1000, 0},
      {250, 1000, 64},
      {500, 1000, 128},
      {750, 1000, 192},
      {1000, 1000, 256},
      {2, 1000, 1},
      {1200, 1000, 256},
      {500, 0, 0},
      {0, 500, 0},
      {-100, 1000, 0},
      {500, -1000, 0},
  }};
  for (const RatioCase& item : cases) {
    Sensors sensors{};
    sensors.max_energy = max_energy;
    sensors.max_health = max_health;
    if (channel == 34) {
      sensors.energy = item.value;
      sensors.max_energy = item.max;
    } else {
      sensors.health = item.value;
      sensors.max_health = item.max;
    }
    NeuralInputs inputs;
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[channel], item.expected);
  }
}

TEST(neural_io_default_sensors_encode_none_intent) {
  Sensors sensors{};
  NeuralInputs inputs;
  nw::encode_sensors(sensors, inputs);
  for (std::size_t channel = 0; channel < nw::kNeuralInputChannels;
       ++channel) {
    CHECK_EQ(inputs.values[channel], channel == 25 ? 256 : 0);
  }
}

TEST(neural_io_terrain_directions) {
  for (std::size_t direction = 0; direction < 8; ++direction) {
    Sensors sensors{};
    set_terrain(sensors, direction, -1);
    NeuralInputs inputs;
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[direction], 256);
    CHECK_EQ(inputs.values[8 + direction], 0);

    sensors = Sensors{};
    set_terrain(sensors, direction, 1);
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[direction], 0);
    CHECK_EQ(inputs.values[8 + direction], 256);

    sensors = Sensors{};
    set_terrain(sensors, direction, 0);
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[direction], 0);
    CHECK_EQ(inputs.values[8 + direction], 0);
  }
}

TEST(neural_io_unknown_terrain_is_empty) {
  const std::array<std::int8_t, 2> cases{{-7, 2}};
  for (const std::int8_t terrain : cases) {
    Sensors sensors{};
    set_terrain(sensors, 0, terrain);
    NeuralInputs inputs;
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[0], 0);
    CHECK_EQ(inputs.values[8], 0);
  }
}

TEST(neural_io_neighbour_and_support_flags) {
  for (std::size_t direction = 0; direction < 8; ++direction) {
    Sensors sensors{};
    sensors.neighbour_body[direction] = 7;
    NeuralInputs inputs;
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[16 + direction], 256);
  }

  Sensors supported{};
  supported.supported = 1;
  NeuralInputs inputs;
  nw::encode_sensors(supported, inputs);
  CHECK_EQ(inputs.values[24], 256);

  supported.supported = 3;
  nw::encode_sensors(supported, inputs);
  CHECK_EQ(inputs.values[24], 256);

  supported.supported = 0;
  nw::encode_sensors(supported, inputs);
  CHECK_EQ(inputs.values[24], 0);
}

TEST(neural_io_last_intent_one_hot) {
  check_last_intent(MoveDir::None, 25);
  check_last_intent(MoveDir::N, 26);
  check_last_intent(MoveDir::NE, 27);
  check_last_intent(MoveDir::E, 28);
  check_last_intent(MoveDir::SE, 29);
  check_last_intent(MoveDir::S, 30);
  check_last_intent(MoveDir::SW, 31);
  check_last_intent(MoveDir::W, 32);
  check_last_intent(MoveDir::NW, 33);
  check_last_intent(static_cast<MoveDir>(99), 25);
}

TEST(neural_io_ratio_vectors_and_health) {
  check_ratio_channel(34, 1000, 1000);
  check_ratio_channel(35, 1000, 1000);
}

TEST(neural_io_all_channels_bounded_and_reserved_zero) {
  Sensors sensors{};
  sensors.terrain[0] = -1;
  sensors.neighbour_body[1] = 1;
  sensors.energy = 500;
  sensors.max_energy = 1000;
  sensors.health = 750;
  sensors.max_health = 1000;
  NeuralInputs inputs;
  inputs.values.fill(7);
  nw::encode_sensors(sensors, inputs);
  check_input_range(inputs);
  for (std::size_t channel = 36; channel < 40; ++channel) {
    CHECK_EQ(inputs.values[channel], 0);
  }
}

TEST(neural_io_deterministic_and_does_not_mutate_sensors) {
  Sensors sensors{};
  sensors.terrain[2] = 1;
  sensors.neighbour_body[3] = 1;
  sensors.supported = 1;
  sensors.last_intent = MoveDir::E;
  sensors.energy = 333;
  sensors.max_energy = 1000;
  sensors.health = 777;
  sensors.max_health = 1000;
  const Sensors before = sensors;
  NeuralInputs first;
  NeuralInputs second;
  nw::encode_sensors(sensors, first);
  nw::encode_sensors(sensors, second);
  for (std::size_t channel = 0; channel < nw::kNeuralInputChannels;
       ++channel) {
    CHECK_EQ(first.values[channel], second.values[channel]);
  }
  CHECK(sensors.terrain == before.terrain);
  CHECK(sensors.neighbour_body == before.neighbour_body);
  CHECK_EQ(sensors.supported, before.supported);
  CHECK_EQ(sensors.last_intent, before.last_intent);
  CHECK_EQ(sensors.energy, before.energy);
  CHECK_EQ(sensors.max_energy, before.max_energy);
  CHECK_EQ(sensors.health, before.health);
  CHECK_EQ(sensors.max_health, before.max_health);
  CHECK_EQ(sensors.body_x, before.body_x);
  CHECK_EQ(sensors.body_y, before.body_y);
  CHECK_EQ(sensors.age_ticks, before.age_ticks);
  CHECK_EQ(sensors.alive, before.alive);
}

TEST(neural_io_action_all_zero_and_negative) {
  NeuralOutputs outputs{};
  CHECK(nw::decode_action(outputs).move == MoveDir::None);
  outputs.values.fill(-1);
  CHECK(nw::decode_action(outputs).move == MoveDir::None);
}

TEST(neural_io_action_each_direction) {
  const std::array<MoveDir, 8> expected{{
      MoveDir::N, MoveDir::NE, MoveDir::E, MoveDir::SE,
      MoveDir::S, MoveDir::SW, MoveDir::W, MoveDir::NW,
  }};
  for (std::uint8_t channel = 0; channel < 8; ++channel) {
    NeuralOutputs outputs{};
    outputs.values[channel] = 256;
    CHECK(nw::decode_action(outputs).move == expected[channel]);
  }
}

TEST(neural_io_action_low_positive_and_none) {
  NeuralOutputs outputs{};
  outputs.values[0] = 1;
  CHECK(nw::decode_action(outputs).move == MoveDir::N);
  outputs.values[0] = 63;
  CHECK(nw::decode_action(outputs).move == MoveDir::N);
  outputs.values.fill(0);
  outputs.values[8] = 256;
  CHECK(nw::decode_action(outputs).move == MoveDir::None);
}

TEST(neural_io_action_ties_return_none) {
  NeuralOutputs outputs{};
  outputs.values[0] = 128;
  outputs.values[1] = 128;
  CHECK(nw::decode_action(outputs).move == MoveDir::None);

  outputs.values.fill(0);
  outputs.values[0] = 128;
  outputs.values[8] = 128;
  CHECK(nw::decode_action(outputs).move == MoveDir::None);

  outputs.values.fill(0);
  outputs.values[0] = 128;
  outputs.values[1] = 128;
  outputs.values[2] = 128;
  CHECK(nw::decode_action(outputs).move == MoveDir::None);
}

TEST(neural_io_action_unique_max_with_negative_others) {
  NeuralOutputs outputs{};
  outputs.values.fill(-10);
  outputs.values[3] = 9;
  CHECK(nw::decode_action(outputs).move == MoveDir::SE);
}

TEST(neural_io_action_repeatable_and_does_not_mutate) {
  NeuralOutputs outputs{};
  outputs.values[4] = 256;
  outputs.values[5] = -3;
  const NeuralOutputs before = outputs;
  const ActionCommand first = nw::decode_action(outputs);
  const ActionCommand second = nw::decode_action(outputs);
  CHECK_EQ(first.move, second.move);
  CHECK_EQ(outputs.values[0], before.values[0]);
  CHECK_EQ(outputs.values[1], before.values[1]);
  CHECK_EQ(outputs.values[2], before.values[2]);
  CHECK_EQ(outputs.values[3], before.values[3]);
  CHECK_EQ(outputs.values[4], before.values[4]);
  CHECK_EQ(outputs.values[5], before.values[5]);
  CHECK_EQ(outputs.values[6], before.values[6]);
  CHECK_EQ(outputs.values[7], before.values[7]);
  CHECK_EQ(outputs.values[8], before.values[8]);
}

} // namespace


TEST(neural_io_schema_v2_item_and_fatigue_channels) {
  Sensors sensors{};
  sensors.fatigue = 500;
  sensors.max_fatigue = 1000;
  sensors.carried_mass = 500;
  sensors.max_carry_mass = 1000;
  sensors.carried_items = 2;
  sensors.item_present[0] = 1;
  sensors.item_is_food[0] = 1;
  sensors.item_freshness[0] = 255;
  NeuralInputs inputs;
  nw::encode_sensors(sensors, inputs);
  CHECK_EQ(inputs.values[36], 128);
  CHECK_EQ(inputs.values[37], 128);
  CHECK_EQ(inputs.values[38], 128);
  CHECK_EQ(inputs.values[39], 0);
  CHECK_EQ(inputs.values[40], 256);
  CHECK_EQ(inputs.values[48], 256);
  CHECK_EQ(inputs.values[56], 256);
}

TEST(neural_io_freshness_and_zero_max_channels) {
  Sensors sensors{};
  sensors.max_fatigue = 0;
  sensors.max_carry_mass = 0;
  sensors.fatigue = 100;
  sensors.carried_mass = 100;
  NeuralInputs inputs;
  nw::encode_sensors(sensors, inputs);
  CHECK_EQ(inputs.values[36], 0);
  CHECK_EQ(inputs.values[37], 0);

  const std::array<std::uint8_t, 4> freshness{{0, 1, 128, 255}};
  const std::array<NeuralValue, 4> expected{{0, 1, 129, 256}};
  for (std::size_t i = 0; i < freshness.size(); ++i) {
    sensors = Sensors{};
    sensors.item_freshness[0] = freshness[i];
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[56], expected[i]);
  }
}

TEST(neural_io_action_kinds_and_independent_move) {
  for (std::uint8_t kind = 0; kind <= 4; ++kind) {
    NeuralOutputs outputs{};
    outputs.values[9 + kind] = 256;
    outputs.values[2] = 256;
    const ActionCommand command = nw::decode_action(outputs);
    CHECK(command.move == MoveDir::E);
    CHECK_EQ(static_cast<std::uint8_t>(command.action), kind);
  }
}

TEST(neural_io_action_ties_and_zero_default_to_move) {
  NeuralOutputs outputs{};
  outputs.values[9] = 128;
  outputs.values[10] = 128;
  CHECK(nw::decode_action(outputs).action == ActionKind::Move);

  outputs.values.fill(0);
  outputs.values[10] = -1;
  outputs.values[11] = -1;
  CHECK(nw::decode_action(outputs).action == ActionKind::Move);
}
