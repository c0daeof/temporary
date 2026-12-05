#include "test_framework.h"

#include <array>
#include <cstdint>
#include <type_traits>

#include "neuralworld/controller.h"
#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "scripted_controller.h"

namespace {

using nw::ActionCommand;
using nw::Controller;
using nw::MoveDir;
using nw::Organism;
using nw::Sensors;

using DecideSignature = ActionCommand (Controller::*)(const Sensors&,
                                                      const Organism&) const
    noexcept;

static_assert(std::is_abstract<Controller>::value,
              "Controller must be abstract");
static_assert(std::is_same<decltype(&Controller::decide), DecideSignature>::value,
              "Controller::decide must have the approved const signature");
static_assert(
    std::is_base_of<Controller, nw::test::ScriptedController<4>>::value,
    "ScriptedController must implement Controller");
static_assert(!std::is_abstract<nw::test::ScriptedController<4>>::value,
              "ScriptedController must be concrete");

class FixedController final : public Controller {
public:
    explicit FixedController(MoveDir direction) : direction_(direction) {}

    ActionCommand decide(const Sensors&, const Organism&) const
        noexcept override {
        return ActionCommand{direction_};
    }

private:
    MoveDir direction_;
};

Organism make_organism(std::uint64_t age, MoveDir intent = MoveDir::None) {
    Organism o;
    o.id = nw::OrganismId{3, 4};
    o.body = nw::BodyId{5, 9};
    o.phys.energy = 1234;
    o.phys.max_energy = 5000;
    o.phys.health = 2345;
    o.phys.max_health = 6000;
    o.phys.age_ticks = age;
    o.phys.alive = true;
    o.intent = intent;
    return o;
}

Sensors make_sensors() {
    Sensors s;
    for (std::size_t i = 0; i < 8; ++i) {
        s.terrain[i] = static_cast<std::int8_t>(i % 3) - 1;
        s.neighbour_body[i] = static_cast<std::uint8_t>(i % 2);
    }
    s.body_x = 5;
    s.body_y = 6;
    s.supported = 1;
    s.last_intent = MoveDir::SE;
    s.energy = 1234;
    s.max_energy = 5000;
    s.health = 2345;
    s.max_health = 6000;
    s.age_ticks = 77;
    s.alive = 1;
    return s;
}

bool organism_equal(const Organism& a, const Organism& b) {
    return a.id.slot == b.id.slot && a.id.generation == b.id.generation &&
           a.body.slot == b.body.slot &&
           a.body.generation == b.body.generation &&
           a.phys.energy == b.phys.energy &&
           a.phys.max_energy == b.phys.max_energy &&
           a.phys.health == b.phys.health &&
           a.phys.max_health == b.phys.max_health &&
           a.phys.age_ticks == b.phys.age_ticks &&
           a.phys.alive == b.phys.alive && a.intent == b.intent;
}

bool sensors_equal(const Sensors& a, const Sensors& b) {
    for (std::size_t i = 0; i < 8; ++i) {
        if (a.terrain[i] != b.terrain[i]) return false;
        if (a.neighbour_body[i] != b.neighbour_body[i]) return false;
    }
    return a.body_x == b.body_x && a.body_y == b.body_y &&
           a.supported == b.supported && a.last_intent == b.last_intent &&
           a.energy == b.energy && a.max_energy == b.max_energy &&
           a.health == b.health && a.max_health == b.max_health &&
           a.age_ticks == b.age_ticks && a.alive == b.alive;
}

} // namespace

TEST(controller_action_command_defaults_to_none) {
    const ActionCommand command{};
    CHECK(command.move == MoveDir::None);
}

TEST(controller_action_command_stores_each_direction) {
    const MoveDir directions[9] = {
        MoveDir::None, MoveDir::N,  MoveDir::NE, MoveDir::E, MoveDir::SE,
        MoveDir::S,    MoveDir::SW, MoveDir::W,  MoveDir::NW,
    };
    for (MoveDir direction : directions) {
        ActionCommand command{};
        command.move = direction;
        CHECK(command.move == direction);
    }
}

TEST(controller_is_abstract) {
    CHECK(std::is_abstract<Controller>::value);
}

TEST(controller_decide_signature) {
    CHECK((std::is_same<decltype(&Controller::decide),
                        DecideSignature>::value));
}

TEST(controller_can_be_called_through_base_reference) {
    FixedController fixed(MoveDir::E);
    Controller& base = fixed;
    const Sensors sensors{};
    const Organism organism = make_organism(0);
    const ActionCommand command = base.decide(sensors, organism);
    CHECK(command.move == MoveDir::E);
}

TEST(scripted_controller_replays_fixed_sequence) {
    const std::array<MoveDir, 4> sequence{
        MoveDir::N, MoveDir::E, MoveDir::S, MoveDir::W};
    nw::test::ScriptedController<4> controller(sequence);
    const Sensors sensors{};

    const MoveDir expected[6] = {
        MoveDir::N, MoveDir::E, MoveDir::S,
        MoveDir::W, MoveDir::N, MoveDir::E,
    };
    for (std::uint64_t age = 0; age < 6; ++age) {
        const Organism organism = make_organism(age);
        CHECK(controller.decide(sensors, organism).move == expected[age]);
    }
}

TEST(scripted_controller_repeated_inputs_are_identical) {
    const std::array<MoveDir, 3> sequence{
        MoveDir::SW, MoveDir::NW, MoveDir::None};
    nw::test::ScriptedController<3> controller(sequence);
    const Sensors sensors = make_sensors();
    const Organism organism = make_organism(4); // 4 % 3 == 1 -> NW

    const ActionCommand first = controller.decide(sensors, organism);
    const ActionCommand second = controller.decide(sensors, organism);
    CHECK(first.move == MoveDir::NW);
    CHECK(second.move == first.move);
}

TEST(controller_does_not_modify_inputs) {
    FixedController fixed(MoveDir::SE);
    const std::array<MoveDir, 2> sequence{MoveDir::N, MoveDir::S};
    nw::test::ScriptedController<2> scripted(sequence);

    const Sensors sensors = make_sensors();
    const Organism organism = make_organism(3, MoveDir::SW);
    const Sensors sensors_before = sensors;
    const Organism organism_before = organism;

    (void)fixed.decide(sensors, organism);
    (void)scripted.decide(sensors, organism);

    CHECK(sensors_equal(sensors, sensors_before));
    CHECK(organism_equal(organism, organism_before));
}

TEST(controller_with_simulation_data_preserves_hashes) {
    nw::Config config;
    config.world_width = 256;
    config.world_height = 128;
    config.seed = 1;
    nw::Simulation simulation;
    CHECK(nw::Simulation::create(config, simulation).ok());

    nw::Organism proto;
    CHECK(nw::initialize_organism(proto, nw::OrganismId{}, nw::BodyId{},
                                  nw::kDefaultPhysiologyTuning).ok());
    std::array<nw::OrganismId, 2> ids{};
    CHECK(simulation.spawn_initial_group(proto.phys, 2, ids.data(), ids.size())
              .ok());

    const nw::Organism* organism = simulation.organism(ids[0]);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }

    Sensors sensors;
    CHECK(nw::gather_sensors(simulation.world(), *organism, sensors));
    const Sensors sensors_before = sensors;
    const Organism organism_before = *organism;
    const std::uint64_t simulation_hash = simulation.state_hash();
    const std::uint64_t world_hash = simulation.world().state_hash();

    FixedController fixed(MoveDir::N);
    Controller& controller = fixed;
    const ActionCommand command = controller.decide(sensors, *organism);

    CHECK(command.move == MoveDir::N);
    CHECK(sensors_equal(sensors, sensors_before));
    CHECK(organism_equal(*organism, organism_before));
    CHECK_EQ(simulation.state_hash(), simulation_hash);
    CHECK_EQ(simulation.world().state_hash(), world_hash);
}
