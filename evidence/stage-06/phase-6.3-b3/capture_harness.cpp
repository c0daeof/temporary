#define main neuralworld_desktop_original_main
#include "/workspaces/neural_world_ant/desktop/src/desktop_main.cpp"
#undef main

#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace nw::desktop {
struct SimulationRunnerTestAccess {
    static nw::SimulationSession& session(SimulationRunner& runner) {
        return runner.session_;
    }
    static std::vector<nw::OrganismId>& organism_ids(SimulationRunner& runner) {
        return runner.organism_ids_;
    }
};
} // namespace nw::desktop

namespace {

int g_failures = 0;

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "[B3_FAIL] %s\n", message);
        ++g_failures;
    }
}

nw::Physiology make_physiology() {
    nw::Physiology physiology{};
    physiology.energy = nw::kDefaultPhysiologyTuning.initial_energy;
    physiology.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    physiology.health = nw::kDefaultPhysiologyTuning.initial_health;
    physiology.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    physiology.max_fatigue = nw::kDefaultPhysiologyTuning.max_fatigue;
    physiology.age_ticks = 0;
    physiology.alive = true;
    return physiology;
}

nw::ItemValue make_food(std::uint16_t quantity = 1) {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = quantity;
    value.unit_mass = 1;
    value.unit_nutrition = 1000;
    value.freshness = 1000;
    value.decay_per_tick = 0;
    return value;
}

nw::ItemValue make_material() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Material;
    value.kind = nw::ItemKind::TestMaterial;
    value.quantity = 1;
    value.unit_mass = 1;
    value.unit_nutrition = 0;
    value.freshness = 1000;
    value.decay_per_tick = 0;
    return value;
}

void prepare_scene(nw::desktop::SimulationRunner& runner, bool floor) {
    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    require(session.reset().ok(), "scene reset failed");
    nw::desktop::SimulationRunnerTestAccess::organism_ids(runner).clear();
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (int y = 0; y <= 25; ++y) {
        for (int x = 0; x <= 25; ++x) {
            require(nw::WorldTestAccess::set_cell(world, x, y,
                                                  nw::CellType::Empty),
                    "scene clear failed");
        }
    }
    if (floor) {
        for (int y = 11; y < static_cast<int>(world.height()); ++y) {
            for (int x = 0; x <= 25; ++x) {
                require(nw::WorldTestAccess::set_cell(world, x, y,
                                                      nw::CellType::Soil),
                        "scene floor failed");
            }
        }
    }
}

void set_soil(nw::desktop::SimulationRunner& runner, int x, int y) {
    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    require(nw::WorldTestAccess::set_cell(world, x, y, nw::CellType::Soil),
            "set soil failed");
}

nw::OrganismId spawn_organism(nw::desktop::SimulationRunner& runner, int x,
                             int y) {
    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::OrganismId id{};
    require(session.spawn_organism_at(make_physiology(), x, y, id).ok(),
            "spawn organism failed");
    nw::desktop::SimulationRunnerTestAccess::organism_ids(runner).push_back(id);
    return id;
}

nw::ItemId spawn_item(nw::desktop::SimulationRunner& runner,
                      const nw::ItemValue& value, int x, int y) {
    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::ItemId id{};
    require(session.spawn_item(value, x, y, id).ok(), "spawn item failed");
    return id;
}

nw::PlantId spawn_plant_fixture(nw::desktop::SimulationRunner& runner,
                                int root_x, int root_y, int stem_x, int stem_y,
                                int leaf_x, int leaf_y,
                                std::uint16_t stem_tissue = 6000,
                                std::uint16_t leaf_tissue = 6000) {
    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    auto cell_free = [&world](int x, int y) {
        return world.in_bounds(x, y) &&
               world.cell(x, y) == nw::CellType::Empty &&
               !world.body_at(x, y, nullptr) &&
               !world.item_at(x, y, nullptr) &&
               world.flora_ref(x, y) == 0xFFFFU;
    };
    require(cell_free(root_x, root_y) && cell_free(stem_x, stem_y) &&
                cell_free(leaf_x, leaf_y),
            "plant fixture cells must be free");
    const std::uint32_t root_cell = static_cast<std::uint32_t>(
        world.index_of(root_x, root_y));
    nw::PlantId plant_id{};
    require(session.spawn_plant(0, root_cell, plant_id).ok(),
            "spawn plant failed");
    nw::Plant& plant =
        nw::SimulationTestAccess::plant_slot(simulation, plant_id.slot);
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        nw::WorldTestAccess::set_overlay_ref(
            world, plant.segments[i].cell_index, 0xFFFFU);
    }
    plant.segment_count = 3;
    plant.segments[0] = nw::PlantSegment{
        root_cell, nw::PlantSegmentKind::Root, 0, 0};
    plant.segments[1] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(stem_x, stem_y)),
        nw::PlantSegmentKind::Stem, 0, stem_tissue};
    plant.segments[2] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(leaf_x, leaf_y)),
        nw::PlantSegmentKind::Leaf, 0, leaf_tissue};
    plant.biomass_milli = static_cast<nw::Milli>(stem_tissue) +
                          static_cast<nw::Milli>(leaf_tissue);
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        nw::WorldTestAccess::set_overlay_ref(
            world, plant.segments[i].cell_index,
            static_cast<std::uint16_t>(
                plant_id.slot * nw::kMaxPlantSegments + i));
    }
    return plant_id;
}

void log_state(const char* label, const nw::desktop::SimulationRunner& runner,
               nw::OrganismId id, int start_x, int start_y) {
    const nw::Organism* organism = runner.simulation().organism(id);
    const nw::Body* body =
        organism == nullptr
            ? nullptr
            : runner.simulation().world().body(organism->body);
    const nw::desktop::SimulationRunner::NeuralIntentDiagnostics intent =
        runner.neural_intent(id);
    const nw::ActionExecutionDiagnostics action =
        runner.action_diagnostics(id);
    const nw::GravityExecutionDiagnostics gravity =
        runner.gravity_diagnostics(id);
    nw::Sensors sensors{};
    bool sensors_ok = false;
    if (organism != nullptr) {
        sensors_ok = nw::gather_sensors(runner.simulation(), *organism, sensors,
                                        runner.simulation().physiology_tuning());
    }
    const bool viewer_position_changed =
        action.valid &&
        (action.moved || (gravity.valid && gravity.fell));
    const nw::Network* network = runner.network(id);
    std::printf(
        "B3_LOG scenario=%s tick=%llu demo=%d network=%s schema=%u/%u "
        "neurons=%u synapses=%u start=(%d,%d) end=(%d,%d) "
        "intent_available=%d intent_action=%s intent_move=%s outputs=[",
        label,
        static_cast<unsigned long long>(runner.simulation().tick_count()),
        runner.demo_movement_enabled() ? 1 : 0,
        network != nullptr ? "bound" : "none",
        network != nullptr ? network->input_schema_version() : 0U,
        network != nullptr ? network->output_schema_version() : 0U,
        network != nullptr ? network->active_neuron_count() : 0U,
        network != nullptr ? network->active_synapse_count() : 0U,
        start_x, start_y, body != nullptr ? body->x : -1,
        body != nullptr ? body->y : -1,
        intent.available ? 1 : 0,
        action_kind_name(intent.action), move_dir_name(intent.move));
    for (std::size_t i = 0; i < intent.outputs.values.size(); ++i) {
        std::printf("%s%d", i == 0 ? "" : ",", intent.outputs.values[i]);
    }
    std::printf(
        "] command_action=%s command_move=%s moved=%d ate=%d picked=%d "
        "dropped=%d rested=%d action_result=\"%s\" gravity_valid=%d "
        "fell=%d viewer_position_changed=%d energy=%d fatigue=%d "
        "health=%d age=%llu counter=%u supported=%u sensors_ok=%d "
        "food_units=%llu ground_food=%zu plants=%u ground_items=%zu\n",
        action_kind_name(action.command.action),
        move_dir_name(action.command.move),
        action.moved ? 1 : 0, action.ate ? 1 : 0,
        action.picked ? 1 : 0, action.dropped ? 1 : 0,
        action.rested ? 1 : 0,
        action.valid ? action_result_name(action) : "N/A",
        gravity.valid ? 1 : 0, gravity.fell ? 1 : 0,
        viewer_position_changed ? 1 : 0,
        organism != nullptr ? organism->phys.energy : -1,
        organism != nullptr ? organism->phys.fatigue : -1,
        organism != nullptr ? organism->phys.health : -1,
        organism != nullptr
            ? static_cast<unsigned long long>(organism->phys.age_ticks)
            : 0ULL,
        organism != nullptr ? organism->uniform_attempt_counter : 0U,
        sensors_ok ? static_cast<unsigned int>(sensors.supported) : 0U,
        sensors_ok ? 1 : 0,
        static_cast<unsigned long long>(
            runner.ground_food_total_quantity()),
        runner.ground_food_count(), runner.simulation().plant_count(),
        runner.ground_item_count());
}

void log_plant(const char* label, const nw::desktop::SimulationRunner& runner,
               nw::PlantId plant_id, int root_x, int root_y, int stem_x,
               int stem_y, int leaf_x, int leaf_y) {
    const nw::Plant* plant = runner.simulation().plant(plant_id);
    const nw::World& world = runner.simulation().world();
    std::printf(
        "B3_PLANT scenario=%s exists=%d biomass=%d stem_tissue=%u "
        "leaf_tissue=%u overlay_root=%u overlay_stem=%u overlay_leaf=%u\n",
        label, plant != nullptr ? 1 : 0,
        plant != nullptr ? plant->biomass_milli : -1,
        plant != nullptr && plant->segment_count > 1
            ? plant->segments[1].remaining_tissue_milli
            : 0U,
        plant != nullptr && plant->segment_count > 2
            ? plant->segments[2].remaining_tissue_milli
            : 0U,
        static_cast<unsigned int>(world.flora_ref(root_x, root_y)),
        static_cast<unsigned int>(world.flora_ref(stem_x, stem_y)),
        static_cast<unsigned int>(world.flora_ref(leaf_x, leaf_y)));
}

void require_network(const nw::desktop::SimulationRunner& runner,
                     nw::OrganismId id) {
    const nw::Network* network = runner.network(id);
    require(network != nullptr, "production network must be bound");
    if (network != nullptr) {
        require(network->input_schema_version() == 3U &&
                    network->output_schema_version() == 3U,
                "production network schema must be 3/3");
        require(network->active_neuron_count() == 94U &&
                    network->active_synapse_count() == 50U,
                "production network must be 94 neurons / 50 synapses");
    }
}

void require_supported(const nw::desktop::SimulationRunner& runner,
                       nw::OrganismId id, unsigned int expected) {
    const nw::Organism* organism = runner.simulation().organism(id);
    require(organism != nullptr, "organism exists");
    if (organism == nullptr) {
        return;
    }
    nw::Sensors sensors{};
    require(nw::gather_sensors(runner.simulation(), *organism, sensors,
                               runner.simulation().physiology_tuning()),
            "gather_sensors");
    require(sensors.supported == expected, "supported sensor value mismatch");
}

} // namespace

int main() {
    const std::string output_dir =
        "/workspaces/neural_world_ant/evidence/stage-06/phase-6.3-b3";
    std::filesystem::create_directories(output_dir);

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    bool imgui_context_ready = false;
    bool imgui_platform_ready = false;
    bool imgui_renderer_ready = false;
    auto shutdown = [&]() {
        if (imgui_renderer_ready) {
            ImGui_ImplSDLRenderer3_Shutdown();
            imgui_renderer_ready = false;
        }
        if (imgui_platform_ready) {
            ImGui_ImplSDL3_Shutdown();
            imgui_platform_ready = false;
        }
        if (imgui_context_ready) {
            ImGui::DestroyContext();
            imgui_context_ready = false;
        }
        if (renderer != nullptr) {
            SDL_DestroyRenderer(renderer);
            renderer = nullptr;
        }
        if (window != nullptr) {
            SDL_DestroyWindow(window);
            window = nullptr;
        }
        SDL_Quit();
    };
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        shutdown();
        return 1;
    }
    window = SDL_CreateWindow("NeuralWorld - Stage 06.3-B3 Baseline",
                              kWindowWidth, kWindowHeight,
                              SDL_WINDOW_RESIZABLE);
    if (window == nullptr) {
        std::fprintf(stderr, "Window creation failed: %s\n", SDL_GetError());
        shutdown();
        return 1;
    }
    renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr) {
        std::fprintf(stderr, "Renderer creation failed: %s\n", SDL_GetError());
        shutdown();
        return 1;
    }
    (void)SDL_SetRenderVSync(renderer, 1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    imgui_context_ready = true;
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    apply_engineering_style();
    if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer)) {
        std::fprintf(stderr, "ImGui SDL3 backend init failed: %s\n",
                     SDL_GetError());
        shutdown();
        return 1;
    }
    imgui_platform_ready = true;
    if (!ImGui_ImplSDLRenderer3_Init(renderer)) {
        std::fprintf(stderr, "ImGui SDL renderer3 init failed: %s\n",
                     SDL_GetError());
        shutdown();
        return 1;
    }
    imgui_renderer_ready = true;

    nw::desktop::SimulationRunner runner;
    std::string runner_error;
    if (!runner.initialize(runner_error)) {
        std::fprintf(stderr, "Simulation initialization failed: %s\n",
                     runner_error.c_str());
        shutdown();
        return 1;
    }
    std::printf("B3_STARTUP demo=%d organisms=%zu seed=%llu\n",
                runner.demo_movement_enabled() ? 1 : 0,
                runner.organism_ids().size(),
                static_cast<unsigned long long>(runner.seed()));
    require(!runner.demo_movement_enabled(),
            "Desktop startup must use production NeuralController");
    require(runner.organism_ids().size() == 8U,
            "D2 startup must contain 8 organisms");
    unsigned int startup_supported = 0;
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        nw::Sensors sensors{};
        if (organism != nullptr &&
            nw::gather_sensors(runner.simulation(), *organism, sensors,
                               runner.simulation().physiology_tuning()) &&
            sensors.supported != 0) {
            ++startup_supported;
        }
    }
    std::printf("B3_STARTUP_SUPPORTED count=%u\n", startup_supported);

    int exit_code = 0;
    {
        nw::desktop::WorldView world_view(renderer);
        std::string render_error;
        std::string action_error;
        bool world_ready = false;
        std::uint64_t rendered_tick = ~static_cast<std::uint64_t>(0);
        nw::OrganismId selected{};
        bool has_selection = false;
        nw::PlantId selected_plant{};
        bool has_plant_selection = false;
        bool has_selected_cell = false;
        int selected_cell_x = 0;
        int selected_cell_y = 0;
        int manual_action = 0;
        int manual_direction = 2;

        auto select_id = [&](nw::OrganismId id) {
            selected = id;
            has_selection = true;
            has_plant_selection = false;
            has_selected_cell = false;
            const nw::Organism* organism = runner.simulation().organism(id);
            const nw::Body* body =
                organism == nullptr
                    ? nullptr
                    : runner.simulation().world().body(organism->body);
            if (body != nullptr) {
                world_view.focus_on_cell(body->x + 1, body->y + 1, 16.0);
            }
        };

        auto reset_view = [&]() {
            world_ready = false;
            rendered_tick = ~static_cast<std::uint64_t>(0);
            has_selection = false;
            has_plant_selection = false;
            has_selected_cell = false;
            selected = nw::OrganismId{};
            selected_plant = nw::PlantId{};
        };

        auto render_frame = [&]() {
            if (!world_ready || runner.last_tick_count() != rendered_tick) {
                if (world_view.update(runner.simulation(), render_error)) {
                    world_ready = true;
                    rendered_tick = runner.last_tick_count();
                } else {
                    world_ready = false;
                }
            }
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
            ImGui::SetNextWindowSize(io.DisplaySize);
            const ImGuiWindowFlags root_flags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBringToFrontOnFocus;
            ImGui::Begin("##NeuralWorldRoot", nullptr, root_flags);
            ImGui::BeginChild("##controls", ImVec2(kControlPanelWidth, 0.0F),
                              ImGuiChildFlags_Borders);
            draw_control_panel(runner, world_view, world_ready, selected,
                               has_selection, selected_plant,
                               has_plant_selection, has_selected_cell,
                               selected_cell_x, selected_cell_y,
                               manual_action, manual_direction,
                               action_error, render_error);
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("##world", ImVec2(0.0F, 0.0F),
                              ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar |
                                  ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::TextDisabled("WORLD VIEW");
            ImGui::Separator();
            if (!render_error.empty()) {
                ImGui::TextColored(ImVec4(0.95F, 0.42F, 0.36F, 1.0F), "%s",
                                   render_error.c_str());
            }
            (void)world_view.draw(
                runner.simulation(), runner.organism_ids(),
                has_selection ? &selected : nullptr,
                has_plant_selection ? &selected_plant : nullptr);
            ImGui::EndChild();
            ImGui::End();
            ImGui::Render();
            SDL_SetRenderDrawColor(renderer, 12, 14, 17, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),
                                                  renderer);
            SDL_RenderPresent(renderer);
        };

        auto capture = [&](const std::string& name) -> bool {
            render_frame();
            render_frame();
            std::string error;
            if (!save_screenshot(renderer, output_dir + "/" + name, error)) {
                std::fprintf(stderr, "screenshot %s failed: %s\n",
                             name.c_str(), error.c_str());
                ++g_failures;
                return false;
            }
            std::printf("B3_SCREENSHOT file=%s\n", name.c_str());
            return true;
        };

        auto step_logged = [&](const char* label, nw::OrganismId id) -> bool {
            const nw::Organism* organism_before = runner.simulation().organism(id);
            const nw::Body* body_before =
                organism_before == nullptr
                    ? nullptr
                    : runner.simulation().world().body(organism_before->body);
            const int sx = body_before != nullptr ? body_before->x : -1;
            const int sy = body_before != nullptr ? body_before->y : -1;
            std::string error;
            if (!runner.step(error)) {
                std::fprintf(stderr, "step failed (%s): %s\n", label,
                             error.c_str());
                ++g_failures;
                return false;
            }
            log_state(label, runner, id, sx, sy);
            return true;
        };

        // B3.1 default production exploration (2 ticks on isolated floor).
        prepare_scene(runner, true);
        reset_view();
        nw::OrganismId id = spawn_organism(runner, 8, 8);
        select_id(id);
        step_logged("b3_1_default_exploration_tick1", id);
        require_network(runner, id);
        require_supported(runner, id, 1U);
        require(runner.action_diagnostics(id).moved &&
                    !runner.action_diagnostics(id).ate &&
                    runner.action_diagnostics(id).command.action ==
                        nw::ActionKind::Move &&
                    runner.action_diagnostics(id).command.move == nw::MoveDir::E,
                "B3.1 tick1 must select Move E");
        step_logged("b3_1_default_exploration_tick2", id);
        require_supported(runner, id, 1U);
        const nw::Body* b31 =
            runner.simulation().world().body(
                runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 10 && b31->y == 8,
                "B3.1 body must be at (10,8) after 2 ticks");
        capture("01_default_neural_exploration.bmp");

        // B3.2 exploration fallback cases.
        // E blocked -> W (writes fallback screenshot).
        prepare_scene(runner, true);
        reset_view();
        set_soil(runner, 11, 9);
        set_soil(runner, 11, 10);
        id = spawn_organism(runner, 8, 8);
        select_id(id);
        step_logged("b3_2_e_blocked", id);
        require(runner.action_diagnostics(id).command.move == nw::MoveDir::W &&
                    runner.action_diagnostics(id).moved &&
                    !runner.gravity_diagnostics(id).fell,
                "B3.2 E blocked must fallback to W");
        capture("02_exploration_fallback.bmp");

        // E/W blocked -> N; Gravity cancels net position.
        prepare_scene(runner, true);
        reset_view();
        set_soil(runner, 11, 9);
        set_soil(runner, 11, 10);
        set_soil(runner, 7, 9);
        set_soil(runner, 7, 10);
        id = spawn_organism(runner, 8, 8);
        select_id(id);
        step_logged("b3_2_e_w_blocked_north", id);
        require(runner.action_diagnostics(id).command.move == nw::MoveDir::N &&
                    runner.action_diagnostics(id).moved &&
                    runner.gravity_diagnostics(id).fell,
                "B3.2 E/W blocked must select N with moved/fall");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 8 && b31->y == 8,
                "B3.2 N+Gravity must leave final position (8,8)");

        // E/W/N all blocked -> Move None.
        prepare_scene(runner, true);
        reset_view();
        set_soil(runner, 11, 9);
        set_soil(runner, 11, 10);
        set_soil(runner, 7, 9);
        set_soil(runner, 7, 10);
        set_soil(runner, 9, 7);
        id = spawn_organism(runner, 8, 8);
        select_id(id);
        step_logged("b3_2_all_blocked", id);
        require(runner.action_diagnostics(id).command.move == nw::MoveDir::None &&
                    runner.action_diagnostics(id).command.action ==
                        nw::ActionKind::Move &&
                    !runner.action_diagnostics(id).moved &&
                    !runner.action_diagnostics(id).ate &&
                    !runner.gravity_diagnostics(id).fell,
                "B3.2 all blocked must be Move/None");

        // B3.3 Food Eat and post-Eat exploration.
        prepare_scene(runner, true);
        reset_view();
        id = spawn_organism(runner, 8, 8);
        nw::ItemId food = spawn_item(runner, make_food(1), 9, 7);
        select_id(id);
        step_logged("b3_3_food_eat", id);
        require(runner.action_diagnostics(id).command.action ==
                    nw::ActionKind::Eat &&
                    runner.action_diagnostics(id).command.move == nw::MoveDir::N &&
                    runner.action_diagnostics(id).ate &&
                    !runner.action_diagnostics(id).moved &&
                    !runner.gravity_diagnostics(id).fell,
                "B3.3 Food must be eaten north with no body move");
        require(runner.simulation().item(food) == nullptr,
                "B3.3 Food must be removed");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 8 && b31->y == 8,
                "B3.3 Eat must leave body at (8,8)");
        require(runner.simulation().organism(id)->phys.energy == 80990 &&
                    runner.simulation().organism(id)->uniform_attempt_counter ==
                        1U,
                "B3.3 energy/counter mismatch");
        capture("03_food_eat.bmp");
        step_logged("b3_3_after_food_exploration", id);
        require(runner.action_diagnostics(id).command.action ==
                        nw::ActionKind::Move &&
                    runner.action_diagnostics(id).command.move == nw::MoveDir::E &&
                    runner.action_diagnostics(id).moved &&
                    !runner.action_diagnostics(id).ate &&
                    runner.simulation().organism(id)->uniform_attempt_counter ==
                        1U,
                "B3.3 post-Eat must resume Move/E");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 9 && b31->y == 8,
                "B3.3 post-Eat body must be at (9,8)");

        // B3.4 Plant Eat and depletion.
        prepare_scene(runner, true);
        reset_view();
        id = spawn_organism(runner, 8, 8);
        nw::PlantId plant = spawn_plant_fixture(runner, 12, 8, 11, 7, 10, 6);
        select_id(id);
        step_logged("b3_4_plant_eat_tick1", id);
        require(runner.action_diagnostics(id).command.action ==
                    nw::ActionKind::Eat &&
                    runner.action_diagnostics(id).command.move ==
                        nw::MoveDir::NE &&
                    runner.action_diagnostics(id).ate &&
                    !runner.action_diagnostics(id).moved &&
                    !runner.gravity_diagnostics(id).fell,
                "B3.4 Plant Eat must select Eat/NE");
        require(runner.simulation().organism(id)->phys.energy == 80615 &&
                    runner.simulation().organism(id)->uniform_attempt_counter ==
                        1U,
                "B3.4 energy/counter mismatch");
        log_plant("b3_4_plant_eat_tick1", runner, plant, 12, 8, 11, 7, 10, 6);
        const nw::Plant* plant_state = runner.simulation().plant(plant);
        require(plant_state != nullptr && plant_state->biomass_milli == 11750 &&
                    plant_state->segments[1].remaining_tissue_milli == 5750 &&
                    plant_state->segments[2].remaining_tissue_milli == 6000,
                "B3.4 Plant tissue mismatch after first bite");
        capture("04_plant_eat.bmp");
        for (int tick = 2; tick <= 47; ++tick) {
            std::string error;
            require(runner.step(error), "plant depletion step failed");
        }
        require(runner.simulation().plant(plant) == nullptr,
                "B3.4 Plant must be removed at tick 47");
        require(runner.simulation().organism(id)->uniform_attempt_counter ==
                    47U &&
                    runner.simulation().organism(id)->phys.energy == 99990,
                "B3.4 depletion counter/energy mismatch");
        select_id(id);
        log_state("b3_4_plant_depletion_tick47", runner, id, 8, 8);
        log_plant("b3_4_plant_depletion_tick47", runner, plant, 12, 8, 11, 7,
                  10, 6);
        capture("05_plant_depletion.bmp");

        // B3.5 Plant tie loop.
        prepare_scene(runner, true);
        reset_view();
        id = spawn_organism(runner, 8, 8);
        nw::PlantId plant_e =
            spawn_plant_fixture(runner, 12, 8, 11, 9, 12, 9);
        nw::PlantId plant_w =
            spawn_plant_fixture(runner, 6, 8, 7, 9, 6, 9);
        select_id(id);
        step_logged("b3_5_plant_tie_tick1", id);
        step_logged("b3_5_plant_tie_tick2", id);
        require(runner.action_diagnostics(id).command.action ==
                    nw::ActionKind::Eat &&
                    runner.action_diagnostics(id).command.move ==
                        nw::MoveDir::None &&
                    !runner.action_diagnostics(id).ate &&
                    !runner.action_diagnostics(id).moved &&
                    !runner.gravity_diagnostics(id).fell &&
                    runner.simulation().organism(id)->uniform_attempt_counter ==
                        2U,
                "B3.5 Plant tie must be Eat/None no-op counter2");
        require(runner.simulation().plant(plant_e) != nullptr &&
                    runner.simulation().plant(plant_w) != nullptr &&
                    runner.simulation().plant(plant_e)->biomass_milli == 12000 &&
                    runner.simulation().plant(plant_w)->biomass_milli == 12000,
                "B3.5 tie must leave both Plants unchanged");
        select_id(id);
        capture("06_plant_tie_loop.bmp");

        // B3.6 Food / Plant competition.
        prepare_scene(runner, true);
        reset_view();
        id = spawn_organism(runner, 8, 8);
        food = spawn_item(runner, make_food(1), 11, 9);
        plant = spawn_plant_fixture(runner, 6, 8, 7, 9, 6, 9);
        select_id(id);
        step_logged("b3_6_food_full_plant_competition", id);
        require(runner.action_diagnostics(id).command.action ==
                    nw::ActionKind::Eat &&
                    runner.action_diagnostics(id).command.move ==
                        nw::MoveDir::W &&
                    runner.action_diagnostics(id).ate &&
                    !runner.action_diagnostics(id).moved &&
                    !runner.gravity_diagnostics(id).fell,
                "B3.6 full Plant W must win over Food E");
        require(runner.simulation().item(food) != nullptr,
                "B3.6 Food E must remain");
        log_plant("b3_6_food_full_plant_competition", runner, plant, 6, 8, 7,
                  9, 6, 9);
        plant_state = runner.simulation().plant(plant);
        require(plant_state != nullptr && plant_state->biomass_milli == 11750,
                "B3.6 Plant W must lose one bite");
        capture("07_food_plant_competition.bmp");

        // B3.7 Gravity landing and supported transition.
        prepare_scene(runner, true);
        reset_view();
        id = spawn_organism(runner, 8, 4);
        require_supported(runner, id, 0U);
        select_id(id);
        for (int tick = 1; tick <= 4; ++tick) {
            const char* label = tick == 1 ? "b3_7_fall_tick1"
                               : tick == 2 ? "b3_7_fall_tick2"
                               : tick == 3 ? "b3_7_fall_tick3"
                                           : "b3_7_fall_tick4";
            step_logged(label, id);
            require(runner.action_diagnostics(id).command.move ==
                        nw::MoveDir::None &&
                        !runner.action_diagnostics(id).moved &&
                        !runner.action_diagnostics(id).ate &&
                        runner.gravity_diagnostics(id).fell,
                    "B3.7 free fall must be Move/None with Gravity fell");
            b31 = runner.simulation().world().body(
                runner.simulation().organism(id)->body);
            require(b31 != nullptr && b31->x == 8 && b31->y == 4 + tick,
                    "B3.7 free fall coordinate mismatch");
        }
        require_supported(runner, id, 1U);
        select_id(id);
        step_logged("b3_7_landed_exploration_tick5", id);
        require(runner.action_diagnostics(id).command.action ==
                        nw::ActionKind::Move &&
                    runner.action_diagnostics(id).command.move == nw::MoveDir::E &&
                    runner.action_diagnostics(id).moved &&
                    !runner.gravity_diagnostics(id).fell,
                "B3.7 after landing must resume Move/E");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 9 && b31->y == 8,
                "B3.7 landed body must be at (9,8)");
        require_supported(runner, id, 1U);
        select_id(id);
        capture("08_gravity_landing.bmp");

        // B3.7 supported=0 but Gravity blocked by an off-probe obstacle.
        prepare_scene(runner, false);
        reset_view();
        id = spawn_organism(runner, 8, 4);
        nw::ItemId blocker = spawn_item(runner, make_material(), 8, 7);
        select_id(id);
        step_logged("b3_7_supported0_gravity_blocked", id);
        require_supported(runner, id, 0U);
        require(runner.action_diagnostics(id).command.move ==
                    nw::MoveDir::None &&
                    !runner.action_diagnostics(id).moved &&
                    !runner.action_diagnostics(id).ate &&
                    !runner.gravity_diagnostics(id).fell &&
                    runner.simulation().item(blocker) != nullptr,
                "B3.7 blocked Gravity case mismatch");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 8 && b31->y == 4,
                "B3.7 blocked Gravity must keep body at (8,4)");

        // B3.8 Move/N + Gravity: moved=true, fell=true, net coordinate unchanged.
        prepare_scene(runner, true);
        reset_view();
        set_soil(runner, 11, 9);
        set_soil(runner, 11, 10);
        set_soil(runner, 7, 9);
        set_soil(runner, 7, 10);
        id = spawn_organism(runner, 8, 8);
        select_id(id);
        step_logged("b3_8_move_north_gravity_same_position", id);
        require(runner.action_diagnostics(id).moved &&
                    runner.gravity_diagnostics(id).fell &&
                    !runner.action_diagnostics(id).ate &&
                    runner.action_diagnostics(id).command.move ==
                        nw::MoveDir::N,
                "B3.8 Move/N + Gravity diagnostics mismatch");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 8 && b31->y == 8,
                "B3.8 Move/N + Gravity must end at (8,8)");
        select_id(id);
        capture("09_action_gravity_position_diagnostic.bmp");

        // B3.8 Eat + Gravity: ate=true, moved=false, fell=true, coordinates differ.
        prepare_scene(runner, false);
        reset_view();
        id = spawn_organism(runner, 8, 4);
        food = spawn_item(runner, make_food(1), 9, 7);
        select_id(id);
        step_logged("b3_8_eat_gravity_position_changes", id);
        require(runner.action_diagnostics(id).command.action ==
                        nw::ActionKind::Eat &&
                    runner.action_diagnostics(id).command.move == nw::MoveDir::S &&
                    runner.action_diagnostics(id).ate &&
                    !runner.action_diagnostics(id).moved &&
                    runner.gravity_diagnostics(id).fell,
                "B3.8 Eat + Gravity diagnostics mismatch");
        require(runner.simulation().item(food) == nullptr,
                "B3.8 Food must be removed");
        b31 = runner.simulation().world().body(
            runner.simulation().organism(id)->body);
        require(b31 != nullptr && b31->x == 8 && b31->y == 5,
                "B3.8 Eat + Gravity must end at (8,5)");

        exit_code = g_failures == 0 ? 0 : 1;
    }
    shutdown();
    std::printf("B3_CAPTURE_FAILURES=%d\n", g_failures);
    return exit_code;
}
