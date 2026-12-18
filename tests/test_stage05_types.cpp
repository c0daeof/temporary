#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/environment_tuning.h"
#include "neuralworld/flora_tuning.h"
#include "neuralworld/limits.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"

namespace {

using nw::Activation;
using nw::Network;
using nw::NetworkBuildContext;
using nw::NeuronId;
using nw::NeuronKind;
using nw::Plant;
using nw::PlantId;
using nw::PlantSegment;
using nw::PlantSegmentKind;
using nw::PlantState;

Plant make_species_a() {
    Plant plant{};
    plant.state = PlantState::Active;
    plant.generation = 1;
    plant.species = 0;
    plant.biomass_milli = 12000;
    plant.max_biomass_milli = 24000;
    plant.segment_count = 3;
    plant.segments[0] = PlantSegment{10, PlantSegmentKind::Root, 0, 0};
    plant.segments[1] = PlantSegment{11, PlantSegmentKind::Stem, 0, 6000};
    plant.segments[2] = PlantSegment{12, PlantSegmentKind::Leaf, 0, 6000};
    return plant;
}

} // namespace

TEST(stage05_limits_are_consistent) {
    CHECK_EQ(nw::kNeuralInputChannels, 80);
    CHECK_EQ(nw::kNeuralOutputChannels, 14);
    CHECK_EQ(nw::kMaxNeuronsPerNetwork, 128);
    CHECK_EQ(nw::kMaxSynapsesPerNetwork, 192);
    CHECK_EQ(nw::kMaxPlants, 32);
    CHECK_EQ(nw::kMaxPlantSegments, 8);
    CHECK_EQ(nw::kMaxItems, 256);
}

TEST(neural_schema_channel_counts_are_schema_specific) {
    Network network;
    network.set_schema_versions(1, 1);
    CHECK_EQ(network.input_channel_count(), 40);
    CHECK_EQ(network.output_channel_count(), 9);

    network.set_schema_versions(2, 2);
    CHECK_EQ(network.input_channel_count(), 64);
    CHECK_EQ(network.output_channel_count(), 14);

    network.set_schema_versions(3, 3);
    CHECK_EQ(network.input_channel_count(), 80);
    CHECK_EQ(network.output_channel_count(), 14);

    network.set_schema_versions(4, 4);
    CHECK_EQ(network.input_channel_count(), 0);
    CHECK_EQ(network.output_channel_count(), 0);
}

TEST(neural_schema3_validation_and_channel_boundaries) {
    Network network;
    network.set_schema_versions(3, 3);
    NeuronId id{};
    for (std::uint8_t channel = 0; channel < 80; ++channel) {
        CHECK(network.add_neuron(NeuronKind::Input, Activation::Identity,
                                 channel, 0, id)
                  .ok());
    }
    CHECK(network.add_neuron(NeuronKind::Input, Activation::Identity, 80, 0,
                             id)
              .error == nw::NetworkError::InvalidChannel);
    for (std::uint8_t channel = 0; channel < 14; ++channel) {
        CHECK(network.add_neuron(NeuronKind::Output, Activation::Identity,
                                 channel, 0, id)
                  .ok());
    }
    CHECK(network.add_neuron(NeuronKind::Output, Activation::Identity, 14, 0,
                             id)
              .error == nw::NetworkError::InvalidChannel);
    CHECK(network.validate().ok());
}

TEST(neural_default_network_is_schema3) {
    Network network;
    const NetworkBuildContext context{0, nw::OrganismId{0, 1}};
    CHECK(nw::build_default_network(network, context).ok());
    CHECK_EQ(network.input_schema_version(), 3U);
    CHECK_EQ(network.output_schema_version(), 3U);
    CHECK_EQ(network.input_channel_count(), 80);
    CHECK_EQ(network.output_channel_count(), 14);
    CHECK_EQ(network.active_neuron_count(), 94U);
    CHECK_EQ(network.active_synapse_count(), 80U);
    CHECK_EQ(network.neuron_capacity(), 128);
    CHECK(network.validate().ok());
}

TEST(plant_id_and_segment_kinds) {
    PlantId id;
    CHECK(!id.is_valid());
    id.slot = 3;
    id.generation = 1;
    CHECK(id.is_valid());

    const nw::FloraSpeciesTuning& species = nw::kFloraSpeciesA;
    CHECK(nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Root, 0, 0}, species));
    CHECK(!nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Root, 0, 1}, species));
    CHECK(nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Stem, 0, 1}, species));
    CHECK(nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Leaf, 0, 6000}, species));
    CHECK(!nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Stem, 0, 0}, species));
    CHECK(!nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Leaf, 0, 6001}, species));
    CHECK(!nw::plant_segment_is_valid(
        PlantSegment{0, PlantSegmentKind::Leaf, 1, 100}, species));
}

TEST(plant_basic_invariants) {
    const Plant valid = make_species_a();
    CHECK(nw::plant_is_valid(valid, nw::kDefaultFloraTuning, 100));

    Plant no_root = valid;
    no_root.segments[0].kind = PlantSegmentKind::Leaf;
    no_root.segments[0].remaining_tissue_milli = 100;
    CHECK(!nw::plant_is_valid(no_root, nw::kDefaultFloraTuning, 100));

    Plant no_stem = valid;
    no_stem.segments[1].kind = PlantSegmentKind::Leaf;
    CHECK(!nw::plant_is_valid(no_stem, nw::kDefaultFloraTuning, 100));

    Plant duplicate = valid;
    duplicate.segments[2].cell_index = duplicate.segments[1].cell_index;
    CHECK(!nw::plant_is_valid(duplicate, nw::kDefaultFloraTuning, 100));

    Plant over_biomass = valid;
    over_biomass.biomass_milli = 100;
    CHECK(!nw::plant_is_valid(over_biomass, nw::kDefaultFloraTuning, 100));

    Plant wrong_cap = valid;
    wrong_cap.max_biomass_milli = 1;
    CHECK(!nw::plant_is_valid(wrong_cap, nw::kDefaultFloraTuning, 100));

    Plant oob = valid;
    CHECK(!nw::plant_is_valid(oob, nw::kDefaultFloraTuning, 8));

    Plant free{};
    CHECK(nw::plant_is_valid(free, nw::kDefaultFloraTuning));
}

TEST(flora_tuning_defaults_and_validation) {
    const nw::FloraTuning& tuning = nw::kDefaultFloraTuning;
    CHECK(nw::flora_tuning_is_valid(tuning));
    CHECK_EQ(tuning.bite_biomass_milli, 250);
    CHECK_EQ(tuning.species_count, 2);
    CHECK_EQ(tuning.species[0].max_biomass_milli, 24000);
    CHECK_EQ(tuning.species[0].max_segment_tissue_milli, 6000);
    CHECK_EQ(tuning.species[0].growth_rate_milli, 8);
    CHECK_EQ(tuning.species[0].regen_rate_milli, 40);
    CHECK_EQ(tuning.species[0].nutrition_per_1000_biomass_milli, 2500);
    CHECK_EQ(tuning.species[1].max_biomass_milli, 63000);
    CHECK_EQ(tuning.species[1].max_segment_tissue_milli, 9000);
    CHECK_EQ(tuning.species[1].growth_rate_milli, 4);
    CHECK_EQ(tuning.species[1].regen_rate_milli, 20);
    CHECK_EQ(tuning.species[1].nutrition_per_1000_biomass_milli, 2000);

    nw::FloraTuning bad = tuning;
    bad.bite_biomass_milli = 0;
    CHECK(!nw::flora_tuning_is_valid(bad));
    bad = tuning;
    bad.species_count = 1;
    CHECK(!nw::flora_tuning_is_valid(bad));
    bad = tuning;
    bad.reserved = 1;
    CHECK(!nw::flora_tuning_is_valid(bad));
    bad = tuning;
    bad.species[0].max_segment_tissue_milli = 65536;
    CHECK(!nw::flora_tuning_is_valid(bad));
    bad = tuning;
    bad.species[1].flags = 1;
    CHECK(!nw::flora_tuning_is_valid(bad));
    bad = tuning;
    bad.seed_germination_rate_q8 = 257;
    CHECK(!nw::flora_tuning_is_valid(bad));
}

TEST(environment_tuning_defaults_and_validation) {
    const nw::EnvironmentTuning& tuning = nw::kDefaultEnvironmentTuning;
    CHECK(nw::environment_tuning_is_valid(tuning));
    CHECK_EQ(tuning.day_cycle_ticks, 6000U);
    CHECK_EQ(tuning.temperature_base_milli, 18000);
    CHECK_EQ(tuning.temperature_amplitude_milli, 5000);
    CHECK_EQ(tuning.humidity_base_milli, 550);
    CHECK_EQ(tuning.humidity_amplitude_milli, 150);
    CHECK_EQ(tuning.precipitation_period_ticks, 9000U);
    CHECK_EQ(tuning.precipitation_intensity_milli, 300);

    nw::EnvironmentTuning bad = tuning;
    bad.day_cycle_ticks = 0;
    CHECK(!nw::environment_tuning_is_valid(bad));
    bad = tuning;
    bad.temperature_amplitude_milli = 1000001;
    CHECK(!nw::environment_tuning_is_valid(bad));
    bad = tuning;
    bad.humidity_base_milli = 1001;
    CHECK(!nw::environment_tuning_is_valid(bad));
    bad = tuning;
    bad.precipitation_period_ticks = 0;
    CHECK(!nw::environment_tuning_is_valid(bad));
    bad = tuning;
    bad.precipitation_intensity_milli = 1001;
    CHECK(!nw::environment_tuning_is_valid(bad));
    bad = tuning;
    bad.reserved = 1;
    CHECK(!nw::environment_tuning_is_valid(bad));
}

TEST(environment_suitability_thresholds) {
    CHECK_EQ(nw::kSuitabilityTemperatureMinMilli, 14000);
    CHECK_EQ(nw::kSuitabilityTemperatureMaxMilli, 22000);
    CHECK_EQ(nw::kSuitabilityHumidityMinMilli, 450);
    CHECK(!nw::environment_is_suitable(13999, 450));
    CHECK(nw::environment_is_suitable(14000, 450));
    CHECK(nw::environment_is_suitable(22000, 450));
    CHECK(!nw::environment_is_suitable(22001, 450));
    CHECK(!nw::environment_is_suitable(18000, 449));
    CHECK(nw::environment_is_suitable(18000, 450));
}

TEST(simulation_seed_is_preserved) {
    nw::Config config{};
    config.seed = 0x123456789ABCDEF0ULL;
    config.world_width = 32;
    config.world_height = 32;
    nw::Simulation simulation;
    CHECK(nw::Simulation::create(config, simulation).ok());
    CHECK_EQ(simulation.seed(), config.seed);

    nw::Simulation same;
    CHECK(nw::Simulation::create(config, same).ok());
    CHECK_EQ(simulation.seed(), same.seed());
    CHECK_EQ(simulation.state_hash(), same.state_hash());
}

TEST(plant_state_unknown_values_are_rejected) {
    Plant free{};
    CHECK(nw::plant_is_valid(free, nw::kDefaultFloraTuning));

    Plant retired{};
    retired.state = PlantState::Retired;
    retired.generation = 0xFFFFFFFFU;
    CHECK(nw::plant_is_valid(retired, nw::kDefaultFloraTuning));

    Plant unknown = free;
    unknown.state = static_cast<PlantState>(99);
    CHECK(!nw::plant_is_valid(unknown, nw::kDefaultFloraTuning));

    Plant unknown_bad_payload = make_species_a();
    unknown_bad_payload.state = static_cast<PlantState>(99);
    CHECK(!nw::plant_is_valid(unknown_bad_payload,
                              nw::kDefaultFloraTuning, 100));
}

TEST(flora_tuning_invalid_species_count_is_safe) {
    nw::FloraTuning tuning = nw::kDefaultFloraTuning;
    tuning.species_count = 0;
    CHECK(!nw::flora_tuning_is_valid(tuning));
    Plant plant = make_species_a();
    CHECK(!nw::plant_is_valid(plant, tuning, 100));

    tuning.species_count =
        static_cast<std::uint8_t>(tuning.species.size() + 1);
    CHECK(!nw::flora_tuning_is_valid(tuning));
    CHECK(!nw::plant_is_valid(plant, tuning, 100));
}

TEST(plant_species_index_bounds) {
    const Plant a = make_species_a();
    CHECK(nw::plant_is_valid(a, nw::kDefaultFloraTuning, 100));

    Plant b = a;
    b.species = 1;
    b.biomass_milli = 27000;
    b.max_biomass_milli = 63000;
    b.segments[1].remaining_tissue_milli = 9000;
    b.segments[2].remaining_tissue_milli = 9000;
    CHECK(nw::plant_is_valid(b, nw::kDefaultFloraTuning, 100));

    Plant invalid = a;
    invalid.species = 2;
    CHECK(!nw::plant_is_valid(invalid, nw::kDefaultFloraTuning, 100));
}
