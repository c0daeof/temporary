#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_TEST_SUPPORT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_TEST_SUPPORT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "neuralworld/environment_tuning.h"
#include "neuralworld/flora_tuning.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/snapshot.h"
#include "simulation_test_access.h"
#include "snapshot_v3_items_layout.h"
#include "snapshot_v3_plants_layout.h"
#include "snapshot_v3_simulation_layout.h"
#include "snapshot_v3_world_layout.h"
#include "world_test_access.h"

namespace nw::test::snapshot_v3_support {

struct CaptureSink {
    std::vector<std::uint8_t> bytes;
    std::size_t calls = 0;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<CaptureSink*>(context);
        ++sink->calls;
        const auto* source = static_cast<const std::uint8_t*>(data);
        sink->bytes.insert(sink->bytes.end(), source, source + size);
        return true;
    }
};

struct FailingSink {
    std::vector<std::uint8_t> bytes;
    std::size_t calls = 0;
    std::size_t fail_on_call = 0;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<FailingSink*>(context);
        ++sink->calls;
        if (sink->fail_on_call != 0 && sink->calls == sink->fail_on_call) {
            return false;
        }
        const auto* source = static_cast<const std::uint8_t*>(data);
        sink->bytes.insert(sink->bytes.end(), source, source + size);
        return true;
    }
};

struct VectorSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (source->pos > source->bytes.size() ||
            size > source->bytes.size() - source->pos) {
            return nw::SnapshotReadResult::EndOfStream;
        }
        for (std::size_t i = 0; i < size; ++i) {
            static_cast<std::uint8_t*>(data)[i] =
                source->bytes[source->pos + i];
        }
        source->pos += size;
        return nw::SnapshotReadResult::Ok;
    }
    static bool rewind(void* context) noexcept {
        static_cast<VectorSource*>(context)->pos = 0;
        return true;
    }
    static bool size(void* context, std::uint64_t& out) noexcept {
        out = static_cast<std::uint64_t>(
            static_cast<VectorSource*>(context)->bytes.size());
        return true;
    }
};

struct FaultSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;
    std::size_t fault_at = std::numeric_limits<std::size_t>::max();
    nw::SnapshotReadResult fault_result = nw::SnapshotReadResult::Ok;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<FaultSource*>(context);
        if (source->fault_result != nw::SnapshotReadResult::Ok &&
            source->pos >= source->fault_at) {
            return source->fault_result;
        }
        if (source->pos > source->bytes.size() ||
            size > source->bytes.size() - source->pos) {
            return nw::SnapshotReadResult::EndOfStream;
        }
        for (std::size_t i = 0; i < size; ++i) {
            static_cast<std::uint8_t*>(data)[i] =
                source->bytes[source->pos + i];
        }
        source->pos += size;
        return nw::SnapshotReadResult::Ok;
    }
    static bool rewind(void* context) noexcept {
        static_cast<FaultSource*>(context)->pos = 0;
        return true;
    }
    static bool size(void* context, std::uint64_t& out) noexcept {
        out = static_cast<std::uint64_t>(
            static_cast<FaultSource*>(context)->bytes.size());
        return true;
    }
};

inline nw::Config make_config(std::uint32_t width, std::uint32_t height,
                              std::uint64_t seed = 7) {
    nw::Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = seed;
    return config;
}

inline bool create_cleared(nw::Simulation& sim, std::uint32_t width,
                           std::uint32_t height, std::uint64_t seed = 7) {
    if (!nw::Simulation::create(make_config(width, height, seed), sim).ok()) {
        return false;
    }
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            if (!nw::WorldTestAccess::set_cell(
                    world, static_cast<int>(x), static_cast<int>(y),
                    nw::CellType::Empty)) {
                return false;
            }
        }
    }
    return true;
}

inline nw::Physiology make_physiology(nw::Milli energy = 80000,
                                      nw::Milli health = 100000) {
    nw::Physiology p;
    p.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    p.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    p.energy = energy;
    p.health = health;
    p.fatigue = 0;
    p.max_fatigue = nw::kDefaultPhysiologyTuning.max_fatigue;
    p.age_ticks = 0;
    p.alive = true;
    return p;
}

inline nw::ItemValue make_food() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 1;
    value.unit_mass = 1;
    value.unit_nutrition = 1;
    value.freshness = 1;
    value.decay_per_tick = 0;
    return value;
}

inline bool install_organism(nw::Simulation& sim, std::uint32_t slot, int x,
                             int y, const nw::Physiology& phys,
                             std::uint32_t generation = 1) {
    return nw::SimulationTestAccess::install_organism(
        sim, slot, x, y, phys, nw::MoveDir::None, generation);
}

inline bool spawn_plant(nw::Simulation& sim, std::uint8_t species,
                        nw::PlantId& out) {
    const nw::World& world = sim.world();
    for (std::int32_t y = 0; y + 1 < static_cast<std::int32_t>(world.height());
         ++y) {
        for (std::int32_t x = 0;
             x + 1 < static_cast<std::int32_t>(world.width()); ++x) {
            if (world.cell(x, y) != nw::CellType::Empty ||
                world.body_at(x, y, nullptr) ||
                world.item_at(x, y, nullptr) ||
                world.flora_ref(x, y) != 0xFFFFU) {
                continue;
            }
            return sim
                .spawn_plant(species,
                             static_cast<std::uint32_t>(world.index_of(x, y)),
                             out)
                .ok();
        }
    }
    return false;
}

inline std::uint8_t read_u8(const std::vector<std::uint8_t>& bytes,
                            std::size_t offset) {
    return bytes[offset];
}

inline std::uint16_t read_u16(const std::vector<std::uint8_t>& bytes,
                              std::size_t offset) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[offset]) |
        (static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
}

inline std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes,
                              std::size_t offset) {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        value |= static_cast<std::uint32_t>(
                     bytes[offset + static_cast<std::size_t>(shift / 8)])
                 << shift;
    }
    return value;
}

inline std::uint64_t read_u64(const std::vector<std::uint8_t>& bytes,
                              std::size_t offset) {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 64; shift += 8) {
        value |= static_cast<std::uint64_t>(
                     bytes[offset + static_cast<std::size_t>(shift / 8)])
                 << shift;
    }
    return value;
}

inline std::int32_t read_i32(const std::vector<std::uint8_t>& bytes,
                             std::size_t offset) {
    return static_cast<std::int32_t>(read_u32(bytes, offset));
}

inline void put_u8(std::vector<std::uint8_t>& bytes, std::size_t offset,
                   std::uint8_t value) {
    if (offset < bytes.size()) {
        bytes[offset] = value;
    }
}

inline void put_u16(std::vector<std::uint8_t>& bytes, std::size_t offset,
                    std::uint16_t value) {
    if (offset + 1 < bytes.size()) {
        bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
        bytes[offset + 1] =
            static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    }
}

inline void put_u32(std::vector<std::uint8_t>& bytes, std::size_t offset,
                    std::uint32_t value) {
    if (offset > bytes.size() || bytes.size() - offset < 4) {
        return;
    }
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

inline void put_i32(std::vector<std::uint8_t>& bytes, std::size_t offset,
                    std::int32_t value) {
    put_u32(bytes, offset, static_cast<std::uint32_t>(value));
}

inline nw::SnapshotError write_simulation_to(const nw::Simulation& sim,
                                             CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_v3_internal::write_simulation_section_v3(sim, out);
}

inline std::vector<std::uint8_t> write_simulation(
    const nw::Simulation& sim, nw::SnapshotError& error) {
    CaptureSink sink;
    error = write_simulation_to(sim, sink);
    return sink.bytes;
}

inline nw::SnapshotError parse_simulation(
    const std::vector<std::uint8_t>& bytes, std::uint64_t section_size,
    nw::Simulation& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::parse_simulation_section_v3(
        input, section_size, out);
}

inline nw::SnapshotError write_joint(const nw::Simulation& sim,
                                     std::vector<std::uint8_t>& out) {
    CaptureSink sink;
    nw::SnapshotSink sink_api{};
    sink_api.context = &sink;
    sink_api.write = &CaptureSink::write;
    nw::SnapshotError error =
        nw::snapshot_v3_internal::write_world_section_v3(sim.world(),
                                                         sink_api);
    if (error == nw::SnapshotError::None) {
        error = nw::snapshot_v3_internal::write_items_section_v3(
            sim.world(), sink_api);
    }
    if (error == nw::SnapshotError::None) {
        error = nw::snapshot_v3_internal::write_plants_section_v3(
            sim, sink_api);
    }
    if (error == nw::SnapshotError::None) {
        error = nw::snapshot_v3_internal::write_simulation_section_v3(
            sim, sink_api);
    }
    if (error == nw::SnapshotError::None) {
        out = sink.bytes;
    }
    return error;
}

inline nw::SnapshotError parse_joint(
    const std::vector<std::uint8_t>& bytes, std::uint32_t width,
    std::uint32_t height, std::uint32_t cell_count, nw::Simulation& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::
        parse_world_items_plants_simulation_sections_v3(
            input,
            nw::test::snapshot_v3_world::section_size(cell_count),
            nw::test::snapshot_v3_items::kSectionSize,
            nw::test::snapshot_v3_plants::kSectionSize,
            nw::test::snapshot_v3_simulation::kSectionSize, width, height,
            cell_count, out);
}

inline nw::SnapshotError parse_joint_source(
    nw::SnapshotSource& input, std::uint32_t width, std::uint32_t height,
    std::uint32_t cell_count, nw::Simulation& out) {
    return nw::snapshot_v3_internal::
        parse_world_items_plants_simulation_sections_v3(
            input,
            nw::test::snapshot_v3_world::section_size(cell_count),
            nw::test::snapshot_v3_items::kSectionSize,
            nw::test::snapshot_v3_plants::kSectionSize,
            nw::test::snapshot_v3_simulation::kSectionSize, width, height,
            cell_count, out);
}

inline bool physiology_tuning_equal(const nw::PhysiologyTuning& a,
                                    const nw::PhysiologyTuning& b) {
    return a.default_max_energy == b.default_max_energy &&
           a.default_max_health == b.default_max_health &&
           a.initial_energy == b.initial_energy &&
           a.initial_health == b.initial_health &&
           a.basal_cost_per_tick == b.basal_cost_per_tick &&
           a.starvation_damage_per_tick ==
               b.starvation_damage_per_tick &&
           a.regeneration_per_tick == b.regeneration_per_tick &&
           a.move_cost_per_tick == b.move_cost_per_tick &&
           a.max_fatigue == b.max_fatigue &&
           a.initial_fatigue == b.initial_fatigue &&
           a.fatigue_per_move == b.fatigue_per_move &&
           a.fatigue_per_carried_mass == b.fatigue_per_carried_mass &&
           a.fatigue_recovery_per_tick == b.fatigue_recovery_per_tick &&
           a.carry_cost_per_mass == b.carry_cost_per_mass &&
           a.eat_action_cost == b.eat_action_cost &&
           a.base_carry_mass == b.base_carry_mass &&
           a.pickup_action_cost == b.pickup_action_cost &&
           a.drop_action_cost == b.drop_action_cost &&
           a.fatigue_cost_at_max == b.fatigue_cost_at_max &&
           a.rest_energy_cost_per_tick == b.rest_energy_cost_per_tick &&
           a.rest_recovery_per_tick == b.rest_recovery_per_tick;
}

inline bool flora_species_equal(const nw::FloraSpeciesTuning& a,
                                const nw::FloraSpeciesTuning& b) {
    return a.max_biomass_milli == b.max_biomass_milli &&
           a.max_segment_tissue_milli == b.max_segment_tissue_milli &&
           a.growth_rate_milli == b.growth_rate_milli &&
           a.regen_rate_milli == b.regen_rate_milli &&
           a.nutrition_per_1000_biomass_milli ==
               b.nutrition_per_1000_biomass_milli &&
           a.flags == b.flags;
}

inline bool flora_tuning_equal(const nw::FloraTuning& a,
                               const nw::FloraTuning& b) {
    if (a.bite_biomass_milli != b.bite_biomass_milli ||
        a.seed_viability_loss_per_tick_milli !=
            b.seed_viability_loss_per_tick_milli ||
        a.seed_germination_rate_q8 != b.seed_germination_rate_q8 ||
        a.species_count != b.species_count || a.reserved != b.reserved) {
        return false;
    }
    for (std::size_t i = 0; i < a.species.size(); ++i) {
        if (!flora_species_equal(a.species[i], b.species[i])) {
            return false;
        }
    }
    return true;
}

inline bool environment_tuning_equal(const nw::EnvironmentTuning& a,
                                     const nw::EnvironmentTuning& b) {
    return a.day_cycle_ticks == b.day_cycle_ticks &&
           a.temperature_base_milli == b.temperature_base_milli &&
           a.temperature_amplitude_milli ==
               b.temperature_amplitude_milli &&
           a.humidity_base_milli == b.humidity_base_milli &&
           a.humidity_amplitude_milli == b.humidity_amplitude_milli &&
           a.precipitation_period_ticks == b.precipitation_period_ticks &&
           a.precipitation_intensity_milli ==
               b.precipitation_intensity_milli &&
           a.reserved == b.reserved;
}

inline bool organism_equal(const nw::Organism& a, const nw::Organism& b) {
    if (a.id.slot != b.id.slot || a.id.generation != b.id.generation ||
        a.body.slot != b.body.slot ||
        a.body.generation != b.body.generation ||
        a.phys.energy != b.phys.energy ||
        a.phys.max_energy != b.phys.max_energy ||
        a.phys.health != b.phys.health ||
        a.phys.max_health != b.phys.max_health ||
        a.phys.fatigue != b.phys.fatigue ||
        a.phys.max_fatigue != b.phys.max_fatigue ||
        a.phys.age_ticks != b.phys.age_ticks ||
        a.phys.alive != b.phys.alive || a.intent != b.intent ||
        a.uniform_attempt_counter != b.uniform_attempt_counter) {
        return false;
    }
    for (std::size_t i = 0; i < a.inventory.capacity(); ++i) {
        const nw::ItemId ia = a.inventory.at(i);
        const nw::ItemId ib = b.inventory.at(i);
        if (ia.slot != ib.slot || ia.generation != ib.generation) {
            return false;
        }
    }
    return true;
}

inline bool plant_equal(const nw::Plant& a, const nw::Plant& b) {
    if (a.state != b.state || a.generation != b.generation ||
        a.species != b.species || a.flags != b.flags ||
        a.age_ticks != b.age_ticks || a.biomass_milli != b.biomass_milli ||
        a.max_biomass_milli != b.max_biomass_milli ||
        a.segment_count != b.segment_count) {
        return false;
    }
    for (std::size_t i = 0; i < nw::kMaxPlantSegments; ++i) {
        const nw::PlantSegment& sa = a.segments[i];
        const nw::PlantSegment& sb = b.segments[i];
        if (sa.cell_index != sb.cell_index || sa.kind != sb.kind ||
            sa.flags != sb.flags ||
            sa.remaining_tissue_milli != sb.remaining_tissue_milli) {
            return false;
        }
    }
    return true;
}

inline bool plants_equal(const nw::Simulation& a,
                         const nw::Simulation& b) {
    if (nw::SimulationTestAccess::plant_count(a) !=
        nw::SimulationTestAccess::plant_count(b)) {
        return false;
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        if (!plant_equal(nw::SimulationTestAccess::plant_slot(a, slot),
                         nw::SimulationTestAccess::plant_slot(b, slot))) {
            return false;
        }
    }
    return true;
}

inline bool organisms_equal(const nw::Simulation& a,
                            const nw::Simulation& b) {
    if (a.organism_count() != b.organism_count()) {
        return false;
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
        if (nw::SimulationTestAccess::organism_state(a, slot) !=
                nw::SimulationTestAccess::organism_state(b, slot) ||
            nw::SimulationTestAccess::organism_generation(a, slot) !=
                nw::SimulationTestAccess::organism_generation(b, slot)) {
            return false;
        }
        if (!organism_equal(
                nw::SimulationTestAccess::organism_payload(a, slot),
                nw::SimulationTestAccess::organism_payload(b, slot))) {
            return false;
        }
    }
    return true;
}

inline bool simulations_equal(const nw::Simulation& a,
                              const nw::Simulation& b) {
    return a.tick_count() == b.tick_count() && a.seed() == b.seed() &&
           physiology_tuning_equal(a.physiology_tuning(),
                                   b.physiology_tuning()) &&
           flora_tuning_equal(a.flora_tuning(), b.flora_tuning()) &&
           environment_tuning_equal(a.environment_tuning(),
                                    b.environment_tuning()) &&
           organisms_equal(a, b) && plants_equal(a, b);
}

inline std::vector<std::uint16_t> capture_overlay(
    const nw::Simulation& sim) {
    const nw::World& world = sim.world();
    std::vector<std::uint16_t> refs;
    refs.reserve(world.cell_count());
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            refs.push_back(world.flora_ref(static_cast<int>(x),
                                            static_cast<int>(y)));
        }
    }
    return refs;
}

} // namespace nw::test::snapshot_v3_support

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_TEST_SUPPORT_H
