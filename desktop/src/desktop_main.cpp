#include <cinttypes>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include "neuralworld/neural_io.h"
#include "neuralworld/sensors.h"

#include "sim_runner.h"
#include "world_view.h"

namespace {

constexpr int kWindowWidth = 1440;
constexpr int kWindowHeight = 900;
constexpr float kControlPanelWidth = 320.0F;

void apply_engineering_style() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0F;
    style.ChildRounding = 0.0F;
    style.FrameRounding = 0.0F;
    style.PopupRounding = 0.0F;
    style.ScrollbarRounding = 0.0F;
    style.GrabRounding = 0.0F;
    style.TabRounding = 0.0F;
    style.WindowBorderSize = 1.0F;
    style.ChildBorderSize = 1.0F;
    style.FrameBorderSize = 0.0F;
    style.WindowPadding = ImVec2(12.0F, 10.0F);
    style.FramePadding = ImVec2(8.0F, 5.0F);
    style.ItemSpacing = ImVec2(8.0F, 7.0F);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.055F, 0.062F, 0.072F, 1.0F);
    colors[ImGuiCol_ChildBg] = ImVec4(0.072F, 0.081F, 0.094F, 1.0F);
    colors[ImGuiCol_Border] = ImVec4(0.22F, 0.25F, 0.29F, 1.0F);
    colors[ImGuiCol_Text] = ImVec4(0.86F, 0.89F, 0.92F, 1.0F);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.48F, 0.52F, 0.57F, 1.0F);
    colors[ImGuiCol_Button] = ImVec4(0.14F, 0.17F, 0.21F, 1.0F);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.20F, 0.25F, 0.31F, 1.0F);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.26F, 0.33F, 0.40F, 1.0F);
    colors[ImGuiCol_Header] = ImVec4(0.16F, 0.21F, 0.26F, 1.0F);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.22F, 0.29F, 0.35F, 1.0F);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.72F, 0.49F, 0.24F, 1.0F);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.90F, 0.63F, 0.30F, 1.0F);
    colors[ImGuiCol_Separator] = ImVec4(0.22F, 0.25F, 0.29F, 1.0F);
    colors[ImGuiCol_FrameBg] = ImVec4(0.10F, 0.12F, 0.15F, 1.0F);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.15F, 0.18F, 0.22F, 1.0F);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.20F, 0.24F, 0.29F, 1.0F);
}

void draw_status_row(const char* label, const std::string& value) {
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(150.0F);
    ImGui::TextUnformatted(value.c_str());
}

std::string format_milli_celsius(std::int32_t milli) {
    const bool negative = milli < 0;
    const std::uint32_t magnitude = static_cast<std::uint32_t>(
        negative ? -static_cast<std::int64_t>(milli) : milli);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%s%u.%03u °C",
                  negative ? "-" : "", magnitude / 1000U,
                  magnitude % 1000U);
    return std::string(buffer);
}

std::uint64_t plant_tissue_sum(const nw::Plant& plant) {
    std::uint64_t sum = 0;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        sum += plant.segments[i].remaining_tissue_milli;
    }
    return sum;
}

std::uint64_t plant_damage_milli(const nw::Plant& plant,
                                 const nw::FloraSpeciesTuning& species) {
    const std::uint32_t capacity =
        static_cast<std::uint32_t>(species.max_segment_tissue_milli);
    std::uint64_t damage = 0;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        const nw::PlantSegment& segment = plant.segments[i];
        if (segment.kind != nw::PlantSegmentKind::Root &&
            segment.remaining_tissue_milli < capacity) {
            damage += capacity - segment.remaining_tissue_milli;
        }
    }
    return damage;
}

void draw_swatch(const char* id, const ImVec4& color, const char* label) {
    ImGui::ColorButton(id, color, ImGuiColorEditFlags_NoTooltip,
                       ImVec2(12.0F, 12.0F));
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
}

const char* move_dir_name(nw::MoveDir direction) {
    switch (direction) {
    case nw::MoveDir::None: return "None";
    case nw::MoveDir::N: return "N";
    case nw::MoveDir::NE: return "NE";
    case nw::MoveDir::E: return "E";
    case nw::MoveDir::SE: return "SE";
    case nw::MoveDir::S: return "S";
    case nw::MoveDir::SW: return "SW";
    case nw::MoveDir::W: return "W";
    case nw::MoveDir::NW: return "NW";
    }
    return "?";
}

const char* action_kind_name(nw::ActionKind action) {
    switch (action) {
    case nw::ActionKind::Move: return "Move";
    case nw::ActionKind::Eat: return "Eat";
    case nw::ActionKind::Pickup: return "Pickup";
    case nw::ActionKind::Drop: return "Drop";
    case nw::ActionKind::Rest: return "Rest";
    }
    return "?";
}

const char* action_result_name(
    const nw::ActionExecutionDiagnostics& diagnostics) {
    switch (diagnostics.command.action) {
    case nw::ActionKind::Move:
        if (diagnostics.command.move == nw::MoveDir::None) {
            return "no-op (no direction)";
        }
        return diagnostics.moved ? "Move succeeded"
                                 : "Move blocked / not moved";
    case nw::ActionKind::Eat:
        return diagnostics.ate ? "Eat succeeded"
                               : "Eat no-op (no target or consumed)";
    case nw::ActionKind::Pickup:
        return diagnostics.picked ? "Pickup succeeded" : "Pickup no-op";
    case nw::ActionKind::Drop:
        return diagnostics.dropped ? "Drop succeeded" : "Drop no-op";
    case nw::ActionKind::Rest:
        return diagnostics.rested ? "Rest succeeded"
                                  : "Rest no-op (fatigue 0)";
    }
    return "?";
}

const char* item_category_name(nw::ItemCategory category) {
    switch (category) {
    case nw::ItemCategory::Food: return "Food";
    case nw::ItemCategory::Material: return "Material";
    }
    return "?";
}

const char* item_kind_name(nw::ItemKind kind) {
    switch (kind) {
    case nw::ItemKind::TestFood: return "TestFood";
    case nw::ItemKind::TestMaterial: return "TestMaterial";
    }
    return "?";
}
const char* snapshot_error_name(nw::SnapshotError error) {
    switch (error) {
    case nw::SnapshotError::None: return "ok";
    case nw::SnapshotError::InvalidArgument: return "invalid argument";
    case nw::SnapshotError::InvalidSession: return "invalid session";
    case nw::SnapshotError::IoError: return "I/O error";
    case nw::SnapshotError::InvalidMagic: return "invalid magic";
    case nw::SnapshotError::UnsupportedVersion: return "unsupported version";
    case nw::SnapshotError::UnsupportedFactory: return "unsupported factory";
    case nw::SnapshotError::Truncated: return "truncated";
    case nw::SnapshotError::BadChecksum: return "bad checksum";
    case nw::SnapshotError::SchemaMismatch: return "schema mismatch";
    case nw::SnapshotError::InvalidWorld: return "invalid world";
    case nw::SnapshotError::InvalidOrganism: return "invalid organism";
    case nw::SnapshotError::InvalidFlora: return "invalid flora";
    case nw::SnapshotError::InvalidNetwork: return "invalid network";
    case nw::SnapshotError::InvalidBinding: return "invalid binding";
    case nw::SnapshotError::TargetMismatch: return "target mismatch";
    case nw::SnapshotError::SourceChanged: return "source changed";
    case nw::SnapshotError::HashMismatch: return "hash mismatch";
    case nw::SnapshotError::InvalidSource: return "invalid source";
    case nw::SnapshotError::SourceSizeMismatch: return "source size mismatch";
    case nw::SnapshotError::SourceNotSeekable: return "source not seekable";
    }
    return "?";
}

constexpr std::array<nw::MoveDir, 8> kManualDirections{
    nw::MoveDir::N, nw::MoveDir::NE, nw::MoveDir::E, nw::MoveDir::SE,
    nw::MoveDir::S, nw::MoveDir::SW, nw::MoveDir::W, nw::MoveDir::NW};
constexpr std::array<const char*, 8> kManualDirectionNames{
    "N", "NE", "E", "SE", "S", "SW", "W", "NW"};
constexpr std::array<const char*, 3> kManualActionNames{"Pickup", "Drop",
                                                         "Rest"};
constexpr std::array<std::pair<int, int>, 8> kManualVectors{
    std::pair<int, int>{0, -1},  std::pair<int, int>{1, -1},
    std::pair<int, int>{1, 0},   std::pair<int, int>{1, 1},
    std::pair<int, int>{0, 1},   std::pair<int, int>{-1, 1},
    std::pair<int, int>{-1, 0},  std::pair<int, int>{-1, -1}};

bool find_adjacent_ground_item(const nw::desktop::SimulationRunner& runner,
                               nw::OrganismId& out_id, nw::MoveDir& out_dir,
                               nw::ItemId& out_item, int& out_x, int& out_y) {
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const nw::Body* body =
            runner.simulation().world().body(organism->body);
        if (body == nullptr) {
            continue;
        }
        const int cx = body->x + 1;
        const int cy = body->y + 1;
        for (std::size_t i = 0; i < kManualVectors.size(); ++i) {
            const int px = cx + 2 * kManualVectors[i].first;
            const int py = cy + 2 * kManualVectors[i].second;
            nw::ItemId item{};
            if (runner.simulation().world().item_at(px, py, &item)) {
                out_id = id;
                out_dir = kManualDirections[i];
                out_item = item;
                out_x = px;
                out_y = py;
                return true;
            }
        }
    }
    return false;
}

bool find_drop_direction(const nw::Simulation& simulation,
                         const nw::Body& body, bool placeable,
                         nw::MoveDir& out_dir, int& out_x, int& out_y) {
    const int cx = body.x + 1;
    const int cy = body.y + 1;
    for (std::size_t i = 0; i < kManualVectors.size(); ++i) {
        const int px = cx + 2 * kManualVectors[i].first;
        const int py = cy + 2 * kManualVectors[i].second;
        if (simulation.world().can_place_item(px, py) == placeable) {
            out_dir = kManualDirections[i];
            out_x = px;
            out_y = py;
            return true;
        }
    }
    return false;
}

bool find_move_direction(const nw::Simulation& simulation,
                         const nw::Body& body, nw::BodyId body_id,
                         nw::MoveDir& out_dir) {
    for (std::size_t i = 0; i < kManualVectors.size(); ++i) {
        const nw::Body candidate{
            body.x + kManualVectors[i].first,
            body.y + kManualVectors[i].second, 3, 3};
        if (simulation.world().can_place_body(candidate, body_id)) {
            out_dir = kManualDirections[i];
            return true;
        }
    }
    return false;
}

void draw_network_section(const nw::Network* network, bool demo_movement) {
    ImGui::TextDisabled("NEURAL NETWORK (READ-ONLY)");
    if (network == nullptr) {
        ImGui::TextDisabled(
            demo_movement
                ? "Not bound: Demo Wander (test mode) is active."
                : "Not bound yet: run one NeuralController tick.");
        return;
    }

    std::uint16_t inputs = 0;
    std::uint16_t hidden = 0;
    std::uint16_t outputs = 0;
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        const nw::Neuron* neuron = network->neuron_at_slot(slot);
        if (neuron == nullptr) {
            continue;
        }
        switch (neuron->kind) {
        case nw::NeuronKind::Input: ++inputs; break;
        case nw::NeuronKind::Hidden: ++hidden; break;
        case nw::NeuronKind::Output: ++outputs; break;
        }
    }

    ImGui::Text("Schema: %u / %u", network->input_schema_version(),
                network->output_schema_version());
    ImGui::Text("Channels: %u in / %u out", network->input_channel_count(),
                network->output_channel_count());
    ImGui::Text("Neurons: %u (in %u, hidden %u, out %u)",
                network->active_neuron_count(), inputs, hidden, outputs);
    ImGui::Text("Synapses: %u", network->active_synapse_count());
    if (network->active_synapse_count() == 0) {
        ImGui::TextDisabled("No synapses: network emits no actions.");
    }

    const ImVec2 canvas_pos = ImGui::GetCursorScreenPos();
    const float canvas_w = ImGui::GetContentRegionAvail().x;
    const float canvas_h = 200.0F;
    if (canvas_w <= 1.0F) {
        return;
    }
    ImGui::InvisibleButton("##network_graph", ImVec2(canvas_w, canvas_h));
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    const ImVec2 canvas_max(canvas_pos.x + canvas_w, canvas_pos.y + canvas_h);
    draw_list->AddRectFilled(canvas_pos, canvas_max,
                             IM_COL32(10, 12, 15, 255));
    draw_list->AddRect(canvas_pos, canvas_max, IM_COL32(70, 80, 92, 255));

    const float pad = 8.0F;
    const float usable = canvas_h - 2.0F * pad;
    const auto column_y = [&](int index, std::uint16_t count) {
        const float denom = count > 0 ? static_cast<float>(count) : 1.0F;
        return canvas_pos.y + pad + usable *
                                    (static_cast<float>(index) + 0.5F) / denom;
    };
    const float input_x = canvas_pos.x + pad + 3.0F;
    const float output_x = canvas_pos.x + canvas_w - pad - 3.0F;
    const float hidden_x = canvas_pos.x + canvas_w * 0.5F;

    std::array<ImVec2, nw::kMaxNeuronsPerNetwork> positions{};
    std::array<bool, nw::kMaxNeuronsPerNetwork> present{};
    int input_index = 0;
    int hidden_index = 0;
    int output_index = 0;
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        const nw::Neuron* neuron = network->neuron_at_slot(slot);
        if (neuron == nullptr) {
            continue;
        }
        ImVec2 position;
        ImU32 color = IM_COL32(160, 170, 184, 255);
        float radius = 2.0F;
        switch (neuron->kind) {
        case nw::NeuronKind::Input:
            position = ImVec2(input_x, column_y(input_index++, inputs));
            color = IM_COL32(120, 200, 140, 255);
            radius = 1.7F;
            break;
        case nw::NeuronKind::Hidden:
            position = ImVec2(hidden_x, column_y(hidden_index++, hidden));
            color = IM_COL32(220, 180, 110, 255);
            radius = 2.4F;
            break;
        case nw::NeuronKind::Output:
            position = ImVec2(output_x, column_y(output_index++, outputs));
            color = IM_COL32(120, 165, 225, 255);
            radius = 2.4F;
            break;
        }
        positions[slot] = position;
        present[slot] = true;
        draw_list->AddCircleFilled(position, radius, color);
    }

    for (std::uint16_t slot = 0; slot < nw::kMaxSynapsesPerNetwork; ++slot) {
        const nw::Synapse* synapse = network->synapse_at_slot(slot);
        if (synapse == nullptr) {
            continue;
        }
        if (synapse->from.slot >= nw::kMaxNeuronsPerNetwork ||
            synapse->to.slot >= nw::kMaxNeuronsPerNetwork ||
            !present[synapse->from.slot] || !present[synapse->to.slot]) {
            continue;
        }
        const bool enabled =
            (synapse->flags & nw::kSynapseFlagEnabled) != 0;
        draw_list->AddLine(positions[synapse->from.slot],
                           positions[synapse->to.slot],
                           enabled ? IM_COL32(120, 220, 140, 180)
                                   : IM_COL32(120, 120, 120, 120),
                           1.0F);
    }

    if (network->active_synapse_count() == 0) {
        draw_list->AddText(ImVec2(canvas_pos.x + pad, canvas_pos.y + 4.0F),
                           IM_COL32(150, 158, 168, 255), "no synapses");
    }
    draw_list->AddText(ImVec2(canvas_pos.x + pad, canvas_max.y - 16.0F),
                       IM_COL32(120, 200, 140, 255), "IN");
    draw_list->AddText(ImVec2(canvas_max.x - pad - 24.0F,
                              canvas_max.y - 16.0F),
                       IM_COL32(120, 165, 225, 255), "OUT");
}

void draw_action_diagnostics_section(
    const nw::desktop::SimulationRunner& runner, nw::OrganismId selected) {
    ImGui::TextDisabled("NEURAL / CORE ACTION DIAGNOSTICS");
    ImGui::Text("Controller: %s",
                runner.demo_movement_enabled()
                    ? "Demo Wander (test mode)"
                    : "NeuralController (production)");
    const nw::desktop::SimulationRunner::NeuralIntentDiagnostics intent =
        runner.neural_intent(selected);
    if (!intent.available) {
        ImGui::TextDisabled(
            runner.demo_movement_enabled()
                ? "Neural Intent: N/A (Demo Wander active)"
                : "Neural Intent: N/A (no neural tick yet)");
    } else {
        ImGui::Text("Neural Intent: action=%s dir=%s",
                    action_kind_name(intent.action),
                    move_dir_name(intent.move));
        ImGui::TextWrapped(
            "Outputs: N=%d NE=%d E=%d SE=%d S=%d SW=%d W=%d NW=%d "
            "None=%d Move=%d Eat=%d Pickup=%d Drop=%d Rest=%d",
            static_cast<int>(intent.outputs.values[0]),
            static_cast<int>(intent.outputs.values[1]),
            static_cast<int>(intent.outputs.values[2]),
            static_cast<int>(intent.outputs.values[3]),
            static_cast<int>(intent.outputs.values[4]),
            static_cast<int>(intent.outputs.values[5]),
            static_cast<int>(intent.outputs.values[6]),
            static_cast<int>(intent.outputs.values[7]),
            static_cast<int>(intent.outputs.values[8]),
            static_cast<int>(intent.outputs.values[9]),
            static_cast<int>(intent.outputs.values[10]),
            static_cast<int>(intent.outputs.values[11]),
            static_cast<int>(intent.outputs.values[12]),
            static_cast<int>(intent.outputs.values[13]));
    }
    const nw::ActionExecutionDiagnostics execution =
        runner.action_diagnostics(selected);
    const nw::GravityExecutionDiagnostics gravity =
        runner.gravity_diagnostics(selected);
    if (!execution.valid) {
        ImGui::TextDisabled("Core Command: N/A (no tick result)");
        ImGui::TextDisabled("Core Result: N/A");
        ImGui::TextDisabled("Gravity: N/A (no tick result)");
        ImGui::TextDisabled("Position changed: N/A");
        return;
    }
    ImGui::Text("Core Command: action=%s dir=%s",
                action_kind_name(execution.command.action),
                move_dir_name(execution.command.move));
    ImGui::Text("Core Result: %s", action_result_name(execution));
    ImGui::Text("Command moved: %s", execution.moved ? "yes" : "no");
    if (gravity.valid) {
        ImGui::Text("Gravity: %s", gravity.fell ? "fell 1 cell" : "no fall");
    } else {
        ImGui::TextDisabled("Gravity: N/A");
    }
    const bool position_changed =
        execution.moved || (gravity.valid && gravity.fell);
    ImGui::Text("Position changed: %s", position_changed ? "yes" : "no");
}

void draw_control_panel(nw::desktop::SimulationRunner& runner,
                        nw::desktop::WorldView& world_view,
                        bool& world_ready,
                        nw::OrganismId& selected,
                        bool& has_selection,
                        nw::PlantId& selected_plant,
                        bool& has_plant_selection,
                        bool& has_selected_cell,
                        int selected_cell_x, int selected_cell_y,
                        int& manual_action,
                        int& manual_direction,
                        std::string& action_error,
                        std::string& render_error) {
    const nw::Simulation& simulation = runner.simulation();
    ImGui::TextColored(ImVec4(0.86F, 0.90F, 0.96F, 1.0F), "NeuralWorld");
    ImGui::SameLine();
    ImGui::TextDisabled("Stage 05-B");
    ImGui::TextDisabled("Plant lifecycle / Environment");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("SIMULATION");
    draw_status_row("State", runner.running() ? "Running" : "Paused");
    draw_status_row("Tick", std::to_string(simulation.tick_count()));
    draw_status_row("Seed", std::to_string(runner.seed()));
    draw_status_row("Organisms",
                    std::to_string(runner.alive_organism_count()) + " / " +
                        std::to_string(runner.organism_ids().size()));
    draw_status_row("Ground items", std::to_string(runner.ground_item_count()));
    draw_status_row("Ground food", std::to_string(runner.ground_food_count()));
    draw_status_row("Ground food units",
                    std::to_string(runner.ground_food_total_quantity()));
    const nw::desktop::SimulationRunner::FoodStats food_stats =
        runner.food_stats();
    draw_status_row("Food items", std::to_string(food_stats.count));
    if (food_stats.count == 0) {
        draw_status_row("Food freshness", "none");
    } else {
        draw_status_row("Food freshness",
                        std::to_string(food_stats.freshness_min) + " min / " +
                            std::to_string(food_stats.freshness_avg) + " avg");
    }
    draw_status_row("Spoiled food", std::to_string(food_stats.spoiled));
    draw_status_row("Carried items",
                    std::to_string(runner.inventory_item_count()));
    draw_status_row("Carried mass",
                    std::to_string(runner.total_carried_mass()));
    draw_status_row("Ticks/frame",
                    std::to_string(runner.executed_ticks_last_update()));
    char hash_text[32];
    std::snprintf(hash_text, sizeof(hash_text), "%016" PRIX64,
                  simulation.state_hash());
    draw_status_row("State hash", hash_text);

    ImGui::Spacing();
    ImGui::TextDisabled("ENVIRONMENT");
    const nw::Environment environment = simulation.environment();
    draw_status_row("Day phase",
                    std::to_string(environment.day_phase) + " / 1000");
    draw_status_row("Temperature",
                    format_milli_celsius(environment.temperature_milli));
    draw_status_row("Humidity",
                    std::to_string(environment.humidity_milli) + " / 1000");
    draw_status_row("Precipitation",
                    std::to_string(environment.precipitation_milli) +
                        " / 1000");

    if (has_selection) {
        const nw::Organism* sensor_organism = simulation.organism(selected);
        if (sensor_organism != nullptr && sensor_organism->phys.alive) {
            ImGui::Spacing();
            ImGui::TextDisabled("PLANT SENSORS (selected organism)");
            const nw::Network* sensor_network = runner.network(selected);
            if (sensor_network == nullptr) {
                ImGui::TextDisabled(
                    "No bound network: schema3 plant channels are inactive.");
            } else if (sensor_network->input_schema_version() != 3) {
                ImGui::TextDisabled(
                    "Plant channels 64-79 are inactive for schema %u.",
                    sensor_network->input_schema_version());
            } else {
                nw::Sensors sensors{};
                if (!nw::gather_sensors(simulation, *sensor_organism, sensors,
                                        simulation.physiology_tuning())) {
                    ImGui::TextDisabled("Sensors unavailable.");
                } else {
                    nw::NeuralInputs encoded{};
                    nw::encode_sensors(sensors, encoded);
                    if (ImGui::BeginTable("##plant_sensors", 5,
                                          ImGuiTableFlags_Borders |
                                              ImGuiTableFlags_RowBg |
                                              ImGuiTableFlags_SizingFixedFit)) {
                        ImGui::TableSetupColumn("Dir");
                        ImGui::TableSetupColumn("Present");
                        ImGui::TableSetupColumn("Edible");
                        ImGui::TableSetupColumn("NPres");
                        ImGui::TableSetupColumn("NEdible");
                        ImGui::TableHeadersRow();
                        for (std::size_t i = 0;
                             i < nw::kSensorDirections.size(); ++i) {
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            ImGui::TextUnformatted(
                                move_dir_name(nw::kSensorDirections[i]));
                            ImGui::TableNextColumn();
                            ImGui::Text("%u", sensors.plant_present[i]);
                            ImGui::TableNextColumn();
                            ImGui::Text("%u", sensors.plant_edible[i]);
                            ImGui::TableNextColumn();
                            ImGui::Text("%d", encoded.values[64 + i]);
                            ImGui::TableNextColumn();
                            ImGui::Text("%d", encoded.values[72 + i]);
                        }
                        ImGui::EndTable();
                    }
                }
            }
        }
    }

    ImGui::TextDisabled("SNAPSHOT");
    const nw::desktop::SimulationRunner::SnapshotDiagnostics snapshot =
        runner.snapshot_diagnostics();
    draw_status_row("Format",
                    "v" + std::to_string(snapshot.format_version));
    if (snapshot.measure_ok) {
        draw_status_row("Measure", std::to_string(snapshot.size) + " bytes");
    } else {
        draw_status_row("Measure", std::string("unavailable: ") +
                                       snapshot_error_name(snapshot.error));
    }
    ImGui::TextDisabled("Save/Load UI is not part of Stage 04.6.");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("PLANT INFRASTRUCTURE");
    draw_status_row("Plants", std::to_string(simulation.plant_count()) + " / " +
                                std::to_string(nw::kMaxPlants));
    if (has_selected_cell) {
        draw_status_row("Selected cell",
                        std::to_string(selected_cell_x) + ", " +
                            std::to_string(selected_cell_y));
        ImGui::BeginDisabled(runner.running());
        if (ImGui::Button("Spawn Species A here")) {
            nw::PlantId spawned{};
            const std::uint32_t cell = static_cast<std::uint32_t>(
                simulation.world().index_of(selected_cell_x, selected_cell_y));
            const nw::Status status = runner.spawn_plant(0, cell, spawned);
            if (!status.ok()) {
                action_error = status.message;
            } else {
                selected_plant = spawned;
                has_plant_selection = true;
                has_selection = false;
                action_error.clear();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Spawn Species B here")) {
            nw::PlantId spawned{};
            const std::uint32_t cell = static_cast<std::uint32_t>(
                simulation.world().index_of(selected_cell_x, selected_cell_y));
            const nw::Status status = runner.spawn_plant(1, cell, spawned);
            if (!status.ok()) {
                action_error = status.message;
            } else {
                selected_plant = spawned;
                has_plant_selection = true;
                has_selection = false;
                action_error.clear();
            }
        }
        ImGui::EndDisabled();
        if (runner.running()) {
            ImGui::TextDisabled("Pause the simulation to spawn plants.");
        }
    } else {
        ImGui::TextDisabled("Click an empty world cell to choose a spawn anchor.");
    }
    if (has_plant_selection) {
        const nw::Plant* plant = simulation.plant(selected_plant);
        if (plant == nullptr) {
            ImGui::TextDisabled("Selected plant is no longer active.");
            has_plant_selection = false;
        } else {
            ImGui::Separator();
            ImGui::Text("Plant: %u / %u", selected_plant.slot,
                        selected_plant.generation);
            ImGui::Text("Species: %s",
                        plant->species == 0 ? "A" : "B");
            ImGui::Text("Age: %u ticks", plant->age_ticks);
            ImGui::Text("Biomass: %d / %d", plant->biomass_milli,
                        plant->max_biomass_milli);
            const std::uint64_t tissue = plant_tissue_sum(*plant);
            ImGui::Text("Tissue: %llu", static_cast<unsigned long long>(tissue));
            const std::int64_t reserve =
                static_cast<std::int64_t>(plant->biomass_milli) -
                static_cast<std::int64_t>(tissue);
            ImGui::Text("Reserve: %lld", static_cast<long long>(reserve));
            const nw::FloraSpeciesTuning& species =
                simulation.flora_tuning().species[plant->species];
            ImGui::Text("Damage: %llu milli",
                        static_cast<unsigned long long>(
                            plant_damage_milli(*plant, species)));
            ImGui::Text("Segments: %u", plant->segment_count);
            std::uint8_t stem_count = 0;
            std::uint8_t leaf_count = 0;
            for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
                if (plant->segments[i].kind == nw::PlantSegmentKind::Stem) {
                    ++stem_count;
                } else if (plant->segments[i].kind ==
                           nw::PlantSegmentKind::Leaf) {
                    ++leaf_count;
                }
            }
            ImGui::Text("Composition: R1 S%u L%u", stem_count, leaf_count);
            for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
                const nw::PlantSegment& segment = plant->segments[i];
                const char* kind = segment.kind == nw::PlantSegmentKind::Root
                                       ? "Root"
                                       : (segment.kind == nw::PlantSegmentKind::Stem
                                              ? "Stem"
                                              : "Leaf");
                ImGui::BulletText("%u: %s cell=%u tissue=%u", i, kind,
                                  segment.cell_index,
                                  segment.remaining_tissue_milli);
            }
            ImGui::BeginDisabled(runner.running());
            if (ImGui::Button("Remove selected plant")) {
                const nw::Status status = runner.remove_plant(selected_plant);
                if (!status.ok()) {
                    action_error = status.message;
                } else {
                    has_plant_selection = false;
                    action_error.clear();
                }
            }
            ImGui::EndDisabled();
        }
    }
    ImGui::TextDisabled("Growth/Regeneration and Plant Eat active; sensors/Snapshot v3 not implemented.");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("SELECTED ORGANISM");
    if (!has_selection) {
        ImGui::TextDisabled("Click an organism in the world.");
    } else {
        const nw::Organism* organism = simulation.organism(selected);
        if (organism == nullptr || !organism->phys.alive) {
            ImGui::TextDisabled("Selected organism is no longer alive.");
            has_selection = false;
        } else {
            const nw::Body* body = simulation.world().body(organism->body);
            if (body == nullptr) {
                ImGui::TextDisabled("Selected organism body is missing.");
                has_selection = false;
            } else {
                ImGui::Text("ID: %u / %u", selected.slot, selected.generation);
                ImGui::Text("Position: %d, %d", body->x, body->y);
                const nw::desktop::SimulationRunner::SupportDiagnostics support =
                    runner.support_diagnostics(selected);
                if (support.available) {
                    ImGui::Text("Supported: %u",
                                static_cast<unsigned>(support.supported));
                } else {
                    ImGui::TextDisabled("Supported: N/A");
                }
                ImGui::Text("Energy: %d / %d", organism->phys.energy,
                            organism->phys.max_energy);
                ImGui::Text("Health: %d / %d", organism->phys.health,
                            organism->phys.max_health);
                ImGui::Text("Fatigue: %d / %d", organism->phys.fatigue,
                            organism->phys.max_fatigue);
                ImGui::Text("Age: %llu ticks",
                            static_cast<unsigned long long>(
                                organism->phys.age_ticks));
                ImGui::Text("Uniform attempts: %u",
                            organism->uniform_attempt_counter);
                ImGui::Text("Last intent: %s",
                            move_dir_name(organism->intent));
                ImGui::Spacing();
                draw_action_diagnostics_section(runner, selected);
                ImGui::Spacing();
                ImGui::Text("Inventory: %zu / %d",
                            organism->inventory.size(),
                            static_cast<int>(nw::kInventoryCapacity));
                const std::int64_t carried_mass =
                    simulation.inventory_mass(selected);
                const std::int64_t capacity =
                    simulation.physiology_tuning().base_carry_mass;
                const std::int64_t remaining =
                    carried_mass >= capacity ? 0 : capacity - carried_mass;
                ImGui::Text("Carried mass: %lld",
                            static_cast<long long>(carried_mass));
                ImGui::Text("Carry capacity: %lld",
                            static_cast<long long>(capacity));
                ImGui::Text("Remaining: %lld",
                            static_cast<long long>(remaining));

                ImGui::Spacing();
                ImGui::TextDisabled("MANUAL TEST CONTROL");
                if (!runner.demo_movement_enabled()) {
                    ImGui::TextDisabled(
                        "Enable Demo Wander (test mode) to use test actions.");
                } else {
                    const bool manual_locked = runner.running();
                    if (manual_locked) {
                        ImGui::TextDisabled(
                            "Pause the simulation to use manual test actions.");
                    }
                    ImGui::BeginDisabled(manual_locked);
                    ImGui::SetNextItemWidth(136.0F);
                    ImGui::Combo("##manual_action", &manual_action,
                                 kManualActionNames.data(),
                                 static_cast<int>(kManualActionNames.size()));
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(136.0F);
                    ImGui::Combo(
                        "##manual_direction", &manual_direction,
                        kManualDirectionNames.data(),
                        static_cast<int>(kManualDirectionNames.size()));
                    if (ImGui::Button("Execute test action (1 tick)",
                                      ImVec2(284.0F, 0.0F))) {
                        const int action_index =
                            std::clamp(manual_action, 0, 2);
                        const int direction_index =
                            std::clamp(manual_direction, 0, 7);
                        nw::ActionCommand command{};
                        if (action_index == 2) {
                            command.move = nw::MoveDir::None;
                            command.action = nw::ActionKind::Rest;
                        } else {
                            command.move = kManualDirections[
                                static_cast<std::size_t>(direction_index)];
                            command.action =
                                action_index == 1 ? nw::ActionKind::Drop
                                                  : nw::ActionKind::Pickup;
                        }
                        if (!runner.queue_manual_command(selected, command)) {
                            action_error =
                                "Manual command was not queued.";
                        } else {
                            std::string error;
                            if (!runner.step(error)) {
                                action_error = error;
                            } else {
                                action_error.clear();
                            }
                        }
                    }
                    ImGui::EndDisabled();
                    ImGui::TextWrapped(
                        "Test control only: the command goes through Controller "
                        "-> Simulation. Other organisms continue with "
                        "WanderController; invalid targets are no-ops. Rest "
                        "ignores the direction and is a no-op at zero fatigue.");
                }
                for (std::size_t i = 0; i < organism->inventory.capacity();
                     ++i) {
                    const nw::ItemId item_id = organism->inventory.at(i);
                    if (!item_id.is_valid()) {
                        continue;
                    }
                    const nw::Item* item = simulation.item(item_id);
                    if (item == nullptr) {
                        ImGui::BulletText("%zu: missing item", i);
                        continue;
                    }
                    std::int64_t item_mass = 0;
                    (void)nw::item_total_mass(item->value, item_mass);
                    const std::int64_t nutrition =
                        static_cast<std::int64_t>(
                            item->value.unit_nutrition) *
                        static_cast<std::int64_t>(
                            item->value.freshness) /
                        1000;
                    ImGui::BulletText(
                        "%zu: id=%u/%u %s/%s qty=%u mass=%lld fresh=%u/%u "
                        "nutrition=%lld",
                        i, item_id.slot, item_id.generation,
                        item_category_name(item->value.category),
                        item_kind_name(item->value.kind),
                        item->value.quantity,
                        static_cast<long long>(item_mass),
                        item->value.freshness, item->value.decay_per_tick,
                        static_cast<long long>(nutrition));
                }
                ImGui::Spacing();
                ImGui::TextDisabled("FATIGUE / MOVE COST");
                const nw::PhysiologyTuning& tuning =
                    simulation.physiology_tuning();
                const nw::Milli carried_milli =
                    static_cast<nw::Milli>(std::min<std::int64_t>(
                        carried_mass,
                        static_cast<std::int64_t>(
                            nw::kMaxPhysiologyMilli)));
                const std::int64_t move_base = tuning.move_cost_per_tick;
                const std::int64_t move_carry =
                    nw::carry_energy_cost(tuning, carried_milli);
                const std::int64_t move_fatigue =
                    nw::fatigue_energy_cost(organism->phys, tuning);
                const std::int64_t move_total =
                    nw::movement_energy_cost(organism->phys, tuning,
                                             carried_milli);
                ImGui::Text("Fatigue: %d / %d", organism->phys.fatigue,
                            organism->phys.max_fatigue);
                ImGui::Text("Move base: %lld",
                            static_cast<long long>(move_base));
                ImGui::Text("Move carry: %lld",
                            static_cast<long long>(move_carry));
                ImGui::Text("Move fatigue: %lld",
                            static_cast<long long>(move_fatigue));
                ImGui::Text("Move total: %lld",
                            static_cast<long long>(move_total));
                ImGui::Spacing();
                ImGui::TextDisabled("REST");
                ImGui::Text("Rest recovery: %d / tick",
                            tuning.rest_recovery_per_tick);
                ImGui::Text("Rest energy: %d / tick",
                            tuning.rest_energy_cost_per_tick);
                ImGui::Text("Passive recovery: %d / tick",
                            tuning.fatigue_recovery_per_tick);
                std::int64_t rest_ticks = 0;
                if (tuning.rest_recovery_per_tick > 0 &&
                    organism->phys.fatigue > 0) {
                    rest_ticks =
                        (static_cast<std::int64_t>(organism->phys.fatigue) +
                         tuning.rest_recovery_per_tick - 1) /
                        tuning.rest_recovery_per_tick;
                }
                ImGui::Text("Rest ticks to 0: %lld",
                            static_cast<long long>(rest_ticks));
                ImGui::Spacing();
                draw_network_section(
                    runner.demo_movement_enabled()
                        ? nullptr
                        : runner.network(selected),
                    runner.demo_movement_enabled());
                ImGui::Spacing();
                if (ImGui::Button("Focus Selection", ImVec2(136.0F, 0.0F))) {
                    world_view.focus_on_cell(body->x + 1, body->y + 1, 16.0);
                }
                ImGui::SameLine();
                if (ImGui::Button("Clear", ImVec2(136.0F, 0.0F))) {
                    has_selection = false;
                }

            }
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginDisabled(runner.running() || !runner.initialized());
    if (ImGui::Button("Start", ImVec2(92.0F, 0.0F))) {
        runner.start();
        action_error.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!runner.running());
    if (ImGui::Button("Pause", ImVec2(92.0F, 0.0F))) {
        runner.pause();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(runner.running() || !runner.initialized());
    if (ImGui::Button("Step", ImVec2(92.0F, 0.0F))) {
        std::string error;
        runner.step(error);
        if (!error.empty()) {
            action_error = error;
        } else {
            action_error.clear();
        }
    }
    ImGui::EndDisabled();

    if (ImGui::Button("Reset", ImVec2(284.0F, 0.0F))) {
        std::string error;
        if (!runner.reset(error)) {
            action_error = error;
        } else {
            action_error.clear();
            world_view.reset_camera();
            world_ready = false;
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("MOVEMENT SOURCE");
    bool demo_movement = runner.demo_movement_enabled();
    if (ImGui::Checkbox("Demo Wander (test-only movement source)",
                        &demo_movement)) {
        runner.set_demo_movement_enabled(demo_movement);
    }
    ImGui::TextWrapped(
        "Disabled by default. Production ticks use the Core NeuralController "
        "(schema 3, 50 synapses); there is no automatic fallback to Wander on "
        "neural errors.");
    ImGui::TextWrapped(
        "When enabled, WanderController drives ordinary movement and manual "
        "test actions are available. Not biological behavior; disable to "
        "return to NeuralController.");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("SPEED");
    float speed = static_cast<float>(runner.speed());
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::SliderFloat("##speed", &speed,
                           static_cast<float>(nw::desktop::SimulationRunner::kMinSpeed),
                           static_cast<float>(nw::desktop::SimulationRunner::kMaxSpeed),
                           "%.2fx")) {
        runner.set_speed(static_cast<double>(speed));
    }
    int frame_cap = static_cast<int>(runner.max_ticks_per_frame());
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::SliderInt("##frame_cap", &frame_cap, 1,
                         static_cast<int>(
                             nw::desktop::SimulationRunner::kMaxTicksPerFrame))) {
        runner.set_max_ticks_per_frame(
            static_cast<std::uint32_t>(frame_cap));
    }
    ImGui::TextDisabled("Max ticks/frame: %u",
                        runner.max_ticks_per_frame());
    ImGui::TextWrapped(
        "Core runs one fixed biological tick at a time. Speed only changes how "
        "many ticks are executed per rendered frame.");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("CAMERA");
    ImGui::Text("Zoom: %.2f px/cell", world_view.zoom_pixels_per_cell());
    if (ImGui::Button("Reset Camera", ImVec2(284.0F, 0.0F))) {
        world_view.reset_camera();
    }
    ImGui::TextDisabled("Wheel: zoom | Drag: pan");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("LEGEND");
    draw_swatch("##empty", ImVec4(0.067F, 0.078F, 0.094F, 1.0F), "Empty");
    ImGui::SameLine();
    draw_swatch("##soil", ImVec4(0.298F, 0.255F, 0.204F, 1.0F), "Soil");
    draw_swatch("##organism", ImVec4(0.906F, 0.573F, 0.243F, 1.0F), "Organism");
    ImGui::SameLine();
    draw_swatch("##food", ImVec4(0.337F, 0.745F, 0.361F, 1.0F), "Food");
    ImGui::SameLine();
    draw_swatch("##material", ImVec4(0.471F, 0.588F, 0.804F, 1.0F), "Material");

    if (runner.has_error()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95F, 0.42F, 0.36F, 1.0F), "%s",
                           runner.error().c_str());
    }
    if (!action_error.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95F, 0.42F, 0.36F, 1.0F), "%s",
                           action_error.c_str());
    }
    if (!render_error.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95F, 0.42F, 0.36F, 1.0F), "Render: %s",
                           render_error.c_str());
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextDisabled("WORLD");
    ImGui::Text("%u x %u cells", simulation.world().width(),
                simulation.world().height());
    ImGui::TextDisabled("Cave: %d, %d / %d x %d",
                        simulation.world().start_cave().x,
                        simulation.world().start_cave().y,
                        simulation.world().start_cave().width,
                        simulation.world().start_cave().height);
}

struct CaptureOptions {
    bool enabled = false;
    bool carry_scenario = false;
    bool physiology_scenario = false;
    bool plant_scenario = false;
    bool environment_scenario = false;
    bool flora_scenario = false;
    bool eat_scenario = false;
    bool sensors_scenario = false;
    std::string directory;
};

struct CommandLine {
    std::uint64_t max_frames = 0;
    bool show_help = false;
    CaptureOptions capture{};
};

bool parse_arguments(int argc, char** argv, CommandLine& out) {
    out = CommandLine{};
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            out.show_help = true;
            continue;
        }
        if (argument == "--frames" && i + 1 < argc) {
            char* end = nullptr;
            const unsigned long long value =
                std::strtoull(argv[++i], &end, 10);
            if (end == nullptr || *end != '\0') {
                return false;
            }
            out.max_frames = static_cast<std::uint64_t>(value);
            continue;
        }
        if (argument == "--capture" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-carry" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = true;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-physiology" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = true;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-plants" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = true;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-environment" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = true;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-flora" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = true;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-eat" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = true;
            out.capture.sensors_scenario = false;
            out.capture.directory = argv[++i];
            continue;
        }
        if (argument == "--capture-sensors" && i + 1 < argc) {
            out.capture.enabled = true;
            out.capture.carry_scenario = false;
            out.capture.physiology_scenario = false;
            out.capture.plant_scenario = false;
            out.capture.environment_scenario = false;
            out.capture.flora_scenario = false;
            out.capture.eat_scenario = false;
            out.capture.sensors_scenario = true;
            out.capture.directory = argv[++i];
            continue;
        }
        return false;
    }
    return true;
}

bool save_screenshot(SDL_Renderer* renderer, const std::string& path,
                     std::string& error) {
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    if (surface == nullptr) {
        error = std::string("SDL_RenderReadPixels failed: ") + SDL_GetError();
        return false;
    }
    const bool saved = SDL_SaveBMP(surface, path.c_str());
    SDL_DestroySurface(surface);
    if (!saved) {
        error = std::string("SDL_SaveBMP failed: ") + SDL_GetError();
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    CommandLine command_line;
    if (!parse_arguments(argc, argv, command_line)) {
        std::fprintf(stderr,
                     "usage: neuralworld_desktop [--frames N] "
                     "[--capture DIR] [--capture-carry DIR] "
                     "[--capture-physiology DIR] [--capture-plants DIR] "
                     "[--capture-environment DIR] [--capture-flora DIR] "
                     "[--capture-eat DIR] [--capture-sensors DIR] "
                     "[--help]\n");
        return 2;
    }
    if (command_line.show_help) {
        std::printf("NeuralWorld Desktop World Viewer\n"
                    "Options:\n"
                    "  --frames N        exit after N rendered frames\n"
                    "  --capture D       Stage 04.3-W.1 capture sequence into D\n"
                    "  --capture-carry D Stage 04.4 pickup/drop capture into D\n"
                    "  --capture-physiology D Stage 04.5 decay/fatigue/rest "
                    "capture into D\n"
                    "  --capture-plants D     Phase 1.2.1 static Plant "
                    "capture into D\n"
                    "  --capture-environment D Phase 1.2.2 Environment "
                    "capture into D\n"
                    "  --capture-flora D      Phase 1.2.3.1 Growth capture "
                    "into D\n"
                    "  --capture-eat D        Phase 1.2.3.2 Eat capture into D\n"
                    "  --capture-sensors D    Phase 1.2.3.3 Plant Sensors capture "
                    "into D\n"
                    "  --help            show this help\n");
        return 0;
    }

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
    window = SDL_CreateWindow("NeuralWorld - Stage 04.5", kWindowWidth,
                              kWindowHeight, SDL_WINDOW_RESIZABLE);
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
        std::fprintf(stderr, "ImGui SDLRenderer3 backend init failed: %s\n",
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

    // WorldView owns an SDL_Texture. Run the application inside an inner scope
    // (a lambda) so the WorldView is destroyed before shutdown() destroys the
    // renderer on every exit path, including capture mode and error returns.
    auto run_application = [&]() -> int {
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
        int manual_action = 0;    // 0 Pickup, 1 Drop
        int manual_direction = 2; // E

        auto select_at_cell = [&](int cell_x, int cell_y) {
            selected_cell_x = cell_x;
            selected_cell_y = cell_y;
            has_selected_cell = true;
            nw::OrganismId found{};
            if (runner.organism_at_cell(cell_x, cell_y, found)) {
                selected = found;
                has_selection = true;
                has_plant_selection = false;
                return;
            }
            has_selection = false;
            const nw::World& world = runner.simulation().world();
            if (!world.in_bounds(cell_x, cell_y)) {
                has_plant_selection = false;
                return;
            }
            const std::uint32_t cell = static_cast<std::uint32_t>(
                world.index_of(cell_x, cell_y));
            const nw::Plant* plant = runner.simulation().plant_at_cell(cell);
            if (plant != nullptr) {
                const std::uint16_t ref = world.flora_ref(cell_x, cell_y);
                selected_plant = nw::PlantId{ref / 8U, plant->generation};
                has_plant_selection = true;
            } else {
                has_plant_selection = false;
            }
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
            const nw::desktop::WorldViewPick pick = world_view.draw(
                runner.simulation(), runner.organism_ids(),
                has_selection ? &selected : nullptr,
                has_plant_selection ? &selected_plant : nullptr);
            if (pick.clicked) {
                select_at_cell(pick.cell_x, pick.cell_y);
            }
            ImGui::EndChild();
            ImGui::End();

            ImGui::Render();
            SDL_SetRenderDrawColor(renderer, 12, 14, 17, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),
                                                  renderer);
            SDL_RenderPresent(renderer);
        };

        auto log_scene = [&](const char* label) {
            std::printf("%s tick=%" PRIu64 " hash=%016" PRIX64
                        " alive=%zu food=%zu units=%" PRIu64
                        " inv=%zu demo_move=%d\n",
                        label, runner.simulation().tick_count(),
                        runner.simulation().state_hash(),
                        runner.alive_organism_count(),
                        runner.ground_food_count(),
                        runner.ground_food_total_quantity(),
                        runner.inventory_item_count(),
                        runner.demo_movement_enabled() ? 1 : 0);
        };

        auto select_first_alive = [&]() -> bool {
            for (const nw::OrganismId id : runner.organism_ids()) {
                const nw::Organism* organism =
                    runner.simulation().organism(id);
                if (organism == nullptr || !organism->phys.alive) {
                    continue;
                }
                const nw::Body* body =
                    runner.simulation().world().body(organism->body);
                if (body == nullptr) {
                    continue;
                }
                select_at_cell(body->x + 1, body->y + 1);
                world_view.focus_on_cell(body->x + 1, body->y + 1, 16.0);
                return true;
            }
            return false;
        };

        auto body_snapshot = [&]() {
            std::vector<std::pair<int, int>> positions;
            for (const nw::OrganismId id : runner.organism_ids()) {
                const nw::Organism* organism =
                    runner.simulation().organism(id);
                const nw::Body* body =
                    organism == nullptr
                        ? nullptr
                        : runner.simulation().world().body(organism->body);
                positions.emplace_back(
                    body == nullptr ? std::pair<int, int>{-1, -1}
                                    : std::pair<int, int>{body->x, body->y});
            }
            return positions;
        };

        auto execute_action = [&](nw::ActionKind action,
                                  nw::MoveDir direction) -> bool {
            nw::ActionCommand command{};
            command.move = direction;
            command.action = action;
            if (!runner.queue_manual_command(selected, command)) {
                action_error = "Manual command was not queued.";
                return false;
            }
            std::string error;
            if (!runner.step(error)) {
                action_error = error;
                return false;
            }
            action_error.clear();
            return true;
        };

        auto advance_until_adjacent = [&](nw::OrganismId& id,
                                          nw::MoveDir& direction,
                                          nw::ItemId& item, int& x,
                                          int& y) -> bool {
            for (int i = 0; i < 8000; ++i) {
                if (find_adjacent_ground_item(runner, id, direction, item, x,
                                              y)) {
                    return true;
                }
                std::string error;
                if (!runner.step(error)) {
                    return false;
                }
            }
            return false;
        };

        auto direction_index = [](nw::MoveDir direction) -> int {
            for (std::size_t i = 0; i < kManualDirections.size(); ++i) {
                if (kManualDirections[i] == direction) {
                    return static_cast<int>(i);
                }
            }
            return 0;
        };

        if (command_line.capture.enabled &&
            command_line.capture.physiology_scenario) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";
            runner.set_demo_movement_enabled(true);
            const nw::World::CellRect cave =
                runner.simulation().world().start_cave();
            world_view.focus_on_cell(cave.x + cave.width / 2,
                                     cave.y + cave.height / 2, 16.0);

            render_frame();
            render_frame();
            log_scene("initial");
            {
                const nw::desktop::SimulationRunner::FoodStats stats =
                    runner.food_stats();
                std::printf("freshness_initial count=%zu min=%u avg=%u "
                            "spoiled=%zu\n",
                            stats.count, stats.freshness_min,
                            stats.freshness_avg, stats.spoiled);
            }
            if (!save_screenshot(renderer, prefix + "01_initial_world.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Decay after several biological ticks (paused Step).
            for (int i = 0; i < 40; ++i) {
                std::string error;
                if (!runner.step(error)) {
                    std::fprintf(stderr, "decay step failed: %s\n",
                                 error.c_str());
                    return 1;
                }
            }
            render_frame();
            render_frame();
            log_scene("food_decayed");
            {
                const nw::desktop::SimulationRunner::FoodStats stats =
                    runner.food_stats();
                std::printf("freshness_decayed tick=%" PRIu64
                            " count=%zu min=%u avg=%u spoiled=%zu\n",
                            runner.simulation().tick_count(), stats.count,
                            stats.freshness_min, stats.freshness_avg,
                            stats.spoiled);
            }
            if (!save_screenshot(renderer, prefix + "02_food_decay.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Continue until some ground Food reaches freshness == 0.
            for (int i = 0; i < 220 && runner.food_stats().spoiled == 0; ++i) {
                std::string error;
                if (!runner.step(error)) {
                    std::fprintf(stderr, "spoilage step failed: %s\n",
                                 error.c_str());
                    return 1;
                }
            }
            if (runner.food_stats().spoiled == 0) {
                std::fprintf(stderr, "no Food reached freshness 0\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("food_spoiled");
            {
                const nw::desktop::SimulationRunner::FoodStats stats =
                    runner.food_stats();
                std::printf("freshness_spoiled tick=%" PRIu64
                            " count=%zu min=%u avg=%u spoiled=%zu\n",
                            runner.simulation().tick_count(), stats.count,
                            stats.freshness_min, stats.freshness_avg,
                            stats.spoiled);
            }
            if (!save_screenshot(renderer, prefix + "03_food_spoiled.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Select the most-fatigued living organism to expose fatigue cost.
            nw::OrganismId fatigued{};
            nw::Milli best_fatigue = -1;
            for (const nw::OrganismId id : runner.organism_ids()) {
                const nw::Organism* organism =
                    runner.simulation().organism(id);
                if (organism == nullptr || !organism->phys.alive) {
                    continue;
                }
                if (organism->phys.fatigue > best_fatigue) {
                    best_fatigue = organism->phys.fatigue;
                    fatigued = id;
                }
            }
            if (fatigued.generation == 0) {
                std::fprintf(stderr, "no living organism to select\n");
                return 1;
            }
            const nw::Organism* selected_organism =
                runner.simulation().organism(fatigued);
            const nw::Body* selected_body =
                selected_organism == nullptr
                    ? nullptr
                    : runner.simulation().world().body(
                          selected_organism->body);
            if (selected_body == nullptr) {
                std::fprintf(stderr, "selected organism body missing\n");
                return 1;
            }
            select_at_cell(selected_body->x + 1, selected_body->y + 1);
            world_view.focus_on_cell(selected_body->x + 1,
                                     selected_body->y + 1, 16.0);
            manual_action = 0; // Pickup, to keep the Rest button unselected
            render_frame();
            render_frame();
            log_scene("fatigue_move_cost");
            std::printf("selected fatigue=%d predicted_move=%lld\n",
                        selected_organism->phys.fatigue,
                        static_cast<long long>(
                            runner.predicted_move_energy_cost(fatigued)));
            if (!save_screenshot(
                    renderer, prefix + "04_fatigue_and_move_cost.bmp",
                    render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Manual Rest pending, before the Step.
            manual_action = 2;
            render_frame();
            render_frame();
            log_scene("rest_pending");
            std::printf("rest_before fatigue=%d energy=%d\n",
                        selected_organism->phys.fatigue,
                        selected_organism->phys.energy);
            if (!save_screenshot(renderer, prefix + "05_rest_before_step.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            if (!execute_action(nw::ActionKind::Rest, nw::MoveDir::None)) {
                std::fprintf(stderr, "manual rest failed: %s\n",
                             action_error.c_str());
                return 1;
            }
            const nw::Organism* rested =
                runner.simulation().organism(selected);
            render_frame();
            render_frame();
            log_scene("rest_result");
            if (rested != nullptr) {
                std::printf("rest_after fatigue=%d energy=%d\n",
                            rested->phys.fatigue, rested->phys.energy);
            }
            if (!save_screenshot(renderer, prefix + "06_rest_after_step.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Optional: carry a ground Food to expose its freshness in the
            // inventory panel. Reset first so the picked Food is still fresh.
            std::string reset_error;
            if (!runner.reset(reset_error)) {
                std::fprintf(stderr, "reset before inventory capture failed: %s\n",
                             reset_error.c_str());
                return 1;
            }
            has_selection = false;
            world_view.reset_camera();
            world_ready = false;
            rendered_tick = ~static_cast<std::uint64_t>(0);
            nw::OrganismId carrier{};
            nw::MoveDir pickup_dir = nw::MoveDir::None;
            nw::ItemId item{};
            int item_x = 0;
            int item_y = 0;
            if (advance_until_adjacent(carrier, pickup_dir, item,
                                       item_x, item_y)) {
                const nw::Organism* carrier_organism =
                    runner.simulation().organism(carrier);
                const nw::Body* carrier_body =
                    carrier_organism == nullptr
                        ? nullptr
                        : runner.simulation().world().body(
                              carrier_organism->body);
                if (carrier_body != nullptr) {
                    select_at_cell(carrier_body->x + 1,
                                   carrier_body->y + 1);
                    world_view.focus_on_cell(carrier_body->x + 1,
                                             carrier_body->y + 1, 16.0);
                    manual_action = 0;
                    manual_direction = direction_index(pickup_dir);
                    if (execute_action(nw::ActionKind::Pickup, pickup_dir)) {
                        render_frame();
                        render_frame();
                        log_scene("food_in_inventory");
                        const nw::Item* carried =
                            runner.simulation().item(item);
                        if (carried != nullptr) {
                            std::printf(
                                "inventory_food item=%u/%u fresh=%u\n",
                                item.slot, item.generation,
                                carried->value.freshness);
                        }
                        if (!save_screenshot(
                                renderer,
                                prefix + "07_food_in_inventory.bmp",
                                render_error)) {
                            std::fprintf(stderr, "%s\n",
                                         render_error.c_str());
                            return 1;
                        }
                    }
                }
            }
            return 0;
        }

        if (command_line.capture.enabled &&
            command_line.capture.carry_scenario) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";
            const std::uint64_t initial_hash =
                runner.simulation().state_hash();
            runner.set_demo_movement_enabled(true);

            render_frame();
            render_frame();
            log_scene("initial");
            if (!save_screenshot(renderer, prefix + "01_initial_world.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            nw::OrganismId target{};
            nw::MoveDir pickup_dir = nw::MoveDir::None;
            nw::ItemId item{};
            int item_x = 0;
            int item_y = 0;
            if (!advance_until_adjacent(target, pickup_dir, item, item_x,
                                        item_y)) {
                std::fprintf(stderr,
                             "no organism became adjacent to a ground item\n");
                return 1;
            }
            runner.pause();
            const nw::Organism* organism =
                runner.simulation().organism(target);
            const nw::Body* body =
                organism == nullptr
                    ? nullptr
                    : runner.simulation().world().body(organism->body);
            if (body == nullptr) {
                std::fprintf(stderr, "selected organism body missing\n");
                return 1;
            }
            select_at_cell(body->x + 1, body->y + 1);
            world_view.focus_on_cell(body->x + 1, body->y + 1, 16.0);
            manual_action = 0;
            manual_direction = direction_index(pickup_dir);
            render_frame();
            render_frame();
            log_scene("before_pickup");
            std::printf("before_pickup mass=%lld energy=%d fatigue=%d inv=%zu\n",
                        static_cast<long long>(
                            runner.simulation().inventory_mass(selected)),
                        organism->phys.energy, organism->phys.fatigue,
                        organism->inventory.size());
            if (!save_screenshot(renderer,
                                 prefix + "02_selected_before_pickup.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            if (!execute_action(nw::ActionKind::Pickup, pickup_dir)) {
                std::fprintf(stderr, "manual pickup failed: %s\n",
                             action_error.c_str());
                return 1;
            }
            organism = runner.simulation().organism(selected);
            if (organism == nullptr || !organism->inventory.contains(item) ||
                !runner.simulation().world().item_is_carried(item)) {
                std::fprintf(stderr, "pickup did not carry the target item\n");
                return 1;
            }
            manual_action = 0;
            manual_direction = direction_index(pickup_dir);
            render_frame();
            render_frame();
            log_scene("pickup_success");
            std::printf("pickup_success mass=%lld energy=%d fatigue=%d inv=%zu\n",
                        static_cast<long long>(
                            runner.simulation().inventory_mass(selected)),
                        organism->phys.energy, organism->phys.fatigue,
                        organism->inventory.size());
            if (!save_screenshot(renderer, prefix + "03_pickup_success.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Blocked Drop (occupied/soil/out-of-bounds). The item must remain
            // carried and the inventory unchanged.
            nw::MoveDir blocked_dir = nw::MoveDir::None;
            int blocked_x = 0;
            int blocked_y = 0;
            for (int attempt = 0; attempt < 4000; ++attempt) {
                organism = runner.simulation().organism(selected);
                if (organism == nullptr) {
                    break;
                }
                body = runner.simulation().world().body(organism->body);
                if (body == nullptr) {
                    break;
                }
                if (find_drop_direction(runner.simulation(), *body, false,
                                        blocked_dir, blocked_x, blocked_y)) {
                    break;
                }
                std::string error;
                if (!runner.step(error)) {
                    break;
                }
            }
            if (blocked_dir == nw::MoveDir::None) {
                std::fprintf(stderr, "no blocked drop target found\n");
                return 1;
            }
            const std::size_t inventory_before_blocked =
                organism->inventory.size();
            if (!execute_action(nw::ActionKind::Drop, blocked_dir)) {
                std::fprintf(stderr, "blocked drop tick failed: %s\n",
                             action_error.c_str());
                return 1;
            }
            organism = runner.simulation().organism(selected);
            if (organism == nullptr ||
                organism->inventory.size() != inventory_before_blocked ||
                !runner.simulation().world().item_is_carried(item)) {
                std::fprintf(stderr,
                             "blocked drop unexpectedly changed inventory\n");
                return 1;
            }
            manual_action = 1;
            manual_direction = direction_index(blocked_dir);
            render_frame();
            render_frame();
            log_scene("drop_blocked");
            std::printf("drop_blocked dir=%s cell=%d,%d inv=%zu carried=1\n",
                        move_dir_name(blocked_dir), blocked_x, blocked_y,
                        organism->inventory.size());
            if (!save_screenshot(renderer, prefix + "05_drop_blocked.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Successful Drop into a placeable probe cell.
            organism = runner.simulation().organism(selected);
            body = organism == nullptr
                       ? nullptr
                       : runner.simulation().world().body(organism->body);
            if (body == nullptr) {
                std::fprintf(stderr, "organism body missing before drop\n");
                return 1;
            }
            nw::MoveDir drop_dir = nw::MoveDir::None;
            int drop_x = 0;
            int drop_y = 0;
            if (!find_drop_direction(runner.simulation(), *body, true,
                                     drop_dir, drop_x, drop_y)) {
                std::fprintf(stderr, "no placeable drop target found\n");
                return 1;
            }
            if (!execute_action(nw::ActionKind::Drop, drop_dir)) {
                std::fprintf(stderr, "successful drop failed: %s\n",
                             action_error.c_str());
                return 1;
            }
            nw::ItemId landed{};
            if (!runner.simulation().world().item_at(drop_x, drop_y,
                                                     &landed) ||
                landed.slot != item.slot ||
                landed.generation != item.generation ||
                runner.simulation().world().item_is_carried(item)) {
                std::fprintf(stderr, "drop did not place the same ItemId\n");
                return 1;
            }
            manual_action = 1;
            manual_direction = direction_index(drop_dir);
            render_frame();
            render_frame();
            log_scene("drop_success");
            std::printf("drop_success dir=%s cell=%d,%d inv=%zu\n",
                        move_dir_name(drop_dir), drop_x, drop_y,
                        runner.simulation().organism(selected)
                            ->inventory.size());
            if (!save_screenshot(renderer, prefix + "04_drop_success.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Pick the same item back up, then make a loaded Move to expose
            // load energy/fatigue costs.
            if (!execute_action(nw::ActionKind::Pickup, drop_dir)) {
                std::fprintf(stderr, "re-pickup failed: %s\n",
                             action_error.c_str());
                return 1;
            }
            organism = runner.simulation().organism(selected);
            body = organism == nullptr
                       ? nullptr
                       : runner.simulation().world().body(organism->body);
            if (body == nullptr) {
                std::fprintf(stderr, "organism body missing before move\n");
                return 1;
            }
            nw::MoveDir move_dir = nw::MoveDir::None;
            if (!find_move_direction(runner.simulation(), *body,
                                     organism->body, move_dir)) {
                std::fprintf(stderr, "no placeable move direction found\n");
                return 1;
            }
            const std::int64_t mass = runner.simulation().inventory_mass(
                selected);
            const nw::Milli energy_before = organism->phys.energy;
            const nw::Milli fatigue_before = organism->phys.fatigue;
            if (!execute_action(nw::ActionKind::Move, move_dir)) {
                std::fprintf(stderr, "loaded move failed: %s\n",
                             action_error.c_str());
                return 1;
            }
            organism = runner.simulation().organism(selected);
            render_frame();
            render_frame();
            log_scene("mass_and_costs");
            std::printf(
                "mass_and_costs dir=%s mass=%lld energy=%d->%d "
                "fatigue=%d->%d\n",
                move_dir_name(move_dir), static_cast<long long>(mass),
                energy_before, organism->phys.energy, fatigue_before,
                organism->phys.fatigue);
            if (!save_screenshot(renderer, prefix + "06_mass_and_costs.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            (void)initial_hash;
            return 0;
        }

        if (command_line.capture.enabled &&
            command_line.capture.sensors_scenario) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";

            struct ProbeDirection {
                nw::MoveDir dir;
                int dx;
                int dy;
            };
            constexpr ProbeDirection kProbeDirections[] = {
                {nw::MoveDir::E, 1, 0}, {nw::MoveDir::W, -1, 0},
                {nw::MoveDir::S, 0, 1}, {nw::MoveDir::N, 0, -1},
                {nw::MoveDir::NE, 1, -1}, {nw::MoveDir::SE, 1, 1},
                {nw::MoveDir::SW, -1, 1}, {nw::MoveDir::NW, -1, -1},
            };
            runner.set_demo_movement_enabled(false);
            std::string binding_error;
            if (!runner.step(binding_error)) {
                std::fprintf(stderr, "sensor binding step failed: %s\n",
                             binding_error.c_str());
                return 1;
            }

            auto cell_is_empty = [](const nw::World& world, int x,
                                    int y) -> bool {
                return world.in_bounds(x, y) &&
                       world.cell(x, y) == nw::CellType::Empty &&
                       !world.body_at(x, y, nullptr) &&
                       !world.item_at(x, y, nullptr) &&
                       world.flora_ref(x, y) == 0xFFFFU;
            };
            auto probe_works = [&](int px, int py) -> bool {
                const nw::World& world = runner.simulation().world();
                const std::uint32_t probe_cell =
                    static_cast<std::uint32_t>(world.index_of(px, py));
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) {
                            continue;
                        }
                        const int ax = px + dx;
                        const int ay = py + dy;
                        if (!cell_is_empty(world, ax, ay)) {
                            continue;
                        }
                        const std::uint32_t anchor =
                            static_cast<std::uint32_t>(world.index_of(ax, ay));
                        nw::PlantId candidate{};
                        if (!runner.spawn_plant(0, anchor, candidate).ok()) {
                            continue;
                        }
                        const nw::Plant* plant =
                            runner.simulation().plant(candidate);
                        bool has_edible = false;
                        if (plant != nullptr) {
                            for (std::uint8_t i = 0;
                                 i < plant->segment_count; ++i) {
                                if (plant->segments[i].cell_index ==
                                        probe_cell &&
                                    plant->segments[i].kind !=
                                        nw::PlantSegmentKind::Root) {
                                    has_edible = true;
                                    break;
                                }
                            }
                        }
                        (void)runner.remove_plant(candidate);
                        if (has_edible) {
                            return true;
                        }
                    }
                }
                return false;
            };

            nw::OrganismId actor{};
            const nw::Body* actor_body = nullptr;
            int probe_x = 0;
            int probe_y = 0;
            for (const nw::OrganismId id : runner.organism_ids()) {
                const nw::Organism* organism = runner.simulation().organism(id);
                if (organism == nullptr || !organism->phys.alive) {
                    continue;
                }
                const nw::World& world = runner.simulation().world();
                const nw::Body* body = world.body(organism->body);
                if (body == nullptr) {
                    continue;
                }
                for (const ProbeDirection& direction : kProbeDirections) {
                    const int x = body->x + 1 + 2 * direction.dx;
                    const int y = body->y + 1 + 2 * direction.dy;
                    if (!cell_is_empty(world, x, y) ||
                        !probe_works(x, y)) {
                        continue;
                    }
                    actor = id;
                    actor_body = body;
                    probe_x = x;
                    probe_y = y;
                    break;
                }
                if (actor_body != nullptr) {
                    break;
                }
            }
            if (actor_body == nullptr) {
                std::fprintf(stderr,
                             "sensor capture has no actor/probe/edible plant "
                             "anchor\n");
                return 1;
            }

            selected = actor;
            has_selection = true;
            has_plant_selection = false;
            world_view.focus_on_cell(actor_body->x + 1, actor_body->y + 1,
                                     16.0);
            const nw::Network* network = runner.network(actor);
            if (network == nullptr || network->input_schema_version() != 3) {
                std::fprintf(stderr, "sensor capture has no schema3 network\n");
                return 1;
            }

            auto log_sensors = [&](const char* label) {
                const nw::Organism* organism =
                    runner.simulation().organism(actor);
                if (organism == nullptr) {
                    std::printf("%s actor=missing\n", label);
                    return;
                }
                nw::Sensors sensors{};
                nw::NeuralInputs encoded{};
                if (!nw::gather_sensors(runner.simulation(), *organism, sensors,
                                        runner.simulation().physiology_tuning())) {
                    std::printf("%s sensors=unavailable\n", label);
                    return;
                }
                nw::encode_sensors(sensors, encoded);
                for (std::size_t i = 0; i < nw::kSensorDirections.size(); ++i) {
                    std::printf(
                        "%s dir=%s present=%u edible=%u encoded_present=%d "
                        "encoded_edible=%d\n",
                        label, move_dir_name(nw::kSensorDirections[i]),
                        sensors.plant_present[i], sensors.plant_edible[i],
                        encoded.values[64 + i], encoded.values[72 + i]);
                }
            };

            render_frame();
            render_frame();
            log_scene("sensors_no_plant");
            log_sensors("sensors_no_plant");
            if (!save_screenshot(renderer, prefix + "01_sensors_no_plant.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            nw::PlantId root_id{};
            const std::uint32_t probe_cell = static_cast<std::uint32_t>(
                runner.simulation().world().index_of(probe_x, probe_y));
            if (!runner.spawn_plant(0, probe_cell, root_id).ok()) {
                std::fprintf(stderr, "sensor root plant spawn failed\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("sensors_root");
            log_sensors("sensors_root");
            if (!save_screenshot(renderer, prefix + "02_sensors_root.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }
            if (!runner.remove_plant(root_id).ok()) {
                std::fprintf(stderr, "sensor root plant remove failed\n");
                return 1;
            }

            nw::PlantId edible_id{};
            const nw::World& world = runner.simulation().world();
            bool edible_found = false;
            for (int dy = -1; dy <= 1 && !edible_found; ++dy) {
                for (int dx = -1; dx <= 1 && !edible_found; ++dx) {
                    if (dx == 0 && dy == 0) {
                        continue;
                    }
                    const int ax = probe_x + dx;
                    const int ay = probe_y + dy;
                    if (!world.in_bounds(ax, ay) ||
                        world.cell(ax, ay) != nw::CellType::Empty ||
                        world.body_at(ax, ay, nullptr) ||
                        world.item_at(ax, ay, nullptr) ||
                        world.flora_ref(ax, ay) != 0xFFFFU) {
                        continue;
                    }
                    nw::PlantId candidate{};
                    const std::uint32_t anchor = static_cast<std::uint32_t>(
                        world.index_of(ax, ay));
                    if (!runner.spawn_plant(0, anchor, candidate).ok()) {
                        continue;
                    }
                    const nw::Plant* candidate_plant =
                        runner.simulation().plant(candidate);
                    bool has_edible = false;
                    if (candidate_plant != nullptr) {
                        for (std::uint8_t i = 0;
                             i < candidate_plant->segment_count; ++i) {
                            if (candidate_plant->segments[i].cell_index ==
                                    probe_cell &&
                                candidate_plant->segments[i].kind !=
                                    nw::PlantSegmentKind::Root) {
                                has_edible = true;
                                break;
                            }
                        }
                    }
                    if (has_edible) {
                        edible_id = candidate;
                        edible_found = true;
                        break;
                    }
                    (void)runner.remove_plant(candidate);
                }
            }
            if (!edible_found) {
                std::fprintf(stderr, "sensor edible plant setup failed\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("sensors_edible");
            log_sensors("sensors_edible");
            if (!save_screenshot(renderer, prefix + "03_sensors_edible.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }
            (void)edible_id;
            return 0;
        }

        if (command_line.capture.enabled &&
            command_line.capture.eat_scenario) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";
            runner.set_demo_movement_enabled(true);

            struct ProbeDirection {
                nw::MoveDir dir;
                int dx;
                int dy;
            };
            constexpr ProbeDirection kProbeDirections[] = {
                {nw::MoveDir::E, 1, 0}, {nw::MoveDir::W, -1, 0},
                {nw::MoveDir::S, 0, 1}, {nw::MoveDir::N, 0, -1},
                {nw::MoveDir::NE, 1, -1}, {nw::MoveDir::SE, 1, 1},
                {nw::MoveDir::SW, -1, 1}, {nw::MoveDir::NW, -1, -1},
            };
            nw::OrganismId actor{};
            const nw::Body* actor_body = nullptr;
            nw::MoveDir eat_dir = nw::MoveDir::None;
            int probe_x = 0;
            int probe_y = 0;
            const nw::World& capture_world = runner.simulation().world();
            for (const nw::OrganismId id : runner.organism_ids()) {
                const nw::Organism* organism = runner.simulation().organism(id);
                if (organism == nullptr || !organism->phys.alive) {
                    continue;
                }
                const nw::Body* body = capture_world.body(organism->body);
                if (body == nullptr) {
                    continue;
                }
                for (const ProbeDirection& candidate : kProbeDirections) {
                    const int x = body->x + 1 + 2 * candidate.dx;
                    const int y = body->y + 1 + 2 * candidate.dy;
                    if (!capture_world.in_bounds(x, y) ||
                        capture_world.cell(x, y) != nw::CellType::Empty ||
                        capture_world.body_at(x, y, nullptr) ||
                        capture_world.item_at(x, y, nullptr) ||
                        capture_world.flora_ref(x, y) != 0xFFFFU) {
                        continue;
                    }
                    actor = id;
                    actor_body = body;
                    eat_dir = candidate.dir;
                    probe_x = x;
                    probe_y = y;
                    break;
                }
                if (actor_body != nullptr) {
                    break;
                }
            }
            if (actor_body == nullptr) {
                std::fprintf(stderr, "eat capture has no organism/probe cell\n");
                return 1;
            }

            auto step_with_eat = [&]() -> bool {
                const nw::ActionCommand command{eat_dir, nw::ActionKind::Eat};
                if (!runner.queue_manual_command(actor, command)) {
                    return false;
                }
                std::string error;
                if (!runner.step(error)) {
                    std::fprintf(stderr, "eat step failed: %s\n", error.c_str());
                    return false;
                }
                return true;
            };

            selected = actor;
            has_selection = true;
            has_plant_selection = false;
            world_view.focus_on_cell(actor_body->x + 1, actor_body->y + 1, 16.0);

            // Put the actor's counter at the parity that selects the Leaf
            // (Root/Stem/Leaf order; edible list is Stem, Leaf). A no-plant Eat
            // before spawning the plant increments exactly once if needed.
            const nw::Organism* actor_state = runner.simulation().organism(actor);
            if (actor_state == nullptr) {
                return 1;
            }
            if ((static_cast<std::uint64_t>(
                     actor_state->uniform_attempt_counter) +
                 static_cast<std::uint64_t>(actor.slot)) %
                    2U !=
                1U) {
                if (!step_with_eat()) {
                    return 1;
                }
            }

            nw::PlantId plant_id{};
            const std::uint32_t probe_cell = static_cast<std::uint32_t>(
                runner.simulation().world().index_of(probe_x, probe_y));
            if (!runner.spawn_plant(0, probe_cell, plant_id).ok()) {
                std::fprintf(stderr, "eat capture plant spawn failed\n");
                return 1;
            }
            selected_plant = plant_id;
            has_plant_selection = true;
            has_selection = false;
            world_view.focus_on_cell(probe_x, probe_y, 16.0);

            auto log_eat_state = [&](const char* label) {
                const nw::Plant* plant = runner.simulation().plant(plant_id);
                const nw::Organism* organism =
                    runner.simulation().organism(actor);
                const nw::Environment environment =
                    runner.simulation().environment();
                if (plant == nullptr || organism == nullptr) {
                    std::printf("%s tick=%" PRIu64 " plant=%d actor=%d\n",
                                label, runner.simulation().tick_count(),
                                plant != nullptr ? 1 : 0,
                                organism != nullptr ? 1 : 0);
                    return;
                }
                std::uint64_t tissue = 0;
                for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
                    tissue += plant->segments[i].remaining_tissue_milli;
                }
                std::printf(
                    "%s tick=%" PRIu64
                    " biomass=%d tissue=%llu segments=%u age=%u "
                    "actor_energy=%d counter=%u environment=(%d,%d)\n",
                    label, runner.simulation().tick_count(),
                    plant->biomass_milli,
                    static_cast<unsigned long long>(tissue),
                    plant->segment_count, plant->age_ticks,
                    organism->phys.energy,
                    organism->uniform_attempt_counter,
                    environment.temperature_milli,
                    environment.humidity_milli);
            };

            render_frame();
            render_frame();
            log_scene("eat_initial");
            log_eat_state("eat_initial");
            if (!save_screenshot(renderer, prefix + "01_eat_initial.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            for (int i = 0; i < 60; ++i) {
                const nw::Plant* plant = runner.simulation().plant(plant_id);
                if (plant == nullptr || plant->segment_count < 3 ||
                    plant->segments[2].remaining_tissue_milli == 0) {
                    break;
                }
                if (!step_with_eat()) {
                    return 1;
                }
            }
            render_frame();
            render_frame();
            log_scene("eat_depleted");
            log_eat_state("eat_depleted");
            if (!save_screenshot(renderer, prefix + "02_eat_depleted.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // Show the actor's persistent Uniform counter and energy in the
            // existing Selected Organism panel. This is the same actor that
            // performed the real Eat commands through Core.
            has_selection = true;
            has_plant_selection = false;
            selected = actor;
            world_view.focus_on_cell(actor_body->x + 1, actor_body->y + 1,
                                     16.0);
            render_frame();
            render_frame();
            log_scene("eat_actor_counter");
            log_eat_state("eat_actor_counter");
            if (!save_screenshot(renderer, prefix + "03_eat_actor_counter.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            has_selection = false;
            has_plant_selection = true;
            selected_plant = plant_id;
            world_view.focus_on_cell(probe_x, probe_y, 16.0);
            while (runner.simulation().tick_count() < 2000) {
                std::string error;
                if (!runner.step(error)) {
                    std::fprintf(stderr, "eat regrowth step failed: %s\n",
                                 error.c_str());
                    return 1;
                }
            }
            const nw::Plant* regrown = runner.simulation().plant(plant_id);
            if (regrown == nullptr || regrown->segment_count < 3) {
                std::fprintf(stderr, "eat capture did not observe regrowth\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("eat_regrown");
            log_eat_state("eat_regrown");
            if (!save_screenshot(renderer, prefix + "04_eat_regrown.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }
            return 0;
        }

        if (command_line.capture.enabled &&
            command_line.capture.flora_scenario) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";
            auto find_anchor = [&](std::uint32_t& cell) -> bool {
                const nw::World& world = runner.simulation().world();
                const nw::World::CellRect cave = world.start_cave();
                for (int y = cave.y; y < cave.y + cave.height; ++y) {
                    for (int x = cave.x; x < cave.x + cave.width; ++x) {
                        if (x < 0 || y < 0 ||
                            x >= static_cast<int>(world.width()) ||
                            y >= static_cast<int>(world.height())) {
                            continue;
                        }
                        if (world.cell(x, y) != nw::CellType::Empty ||
                            world.body_at(x, y, nullptr) ||
                            world.item_at(x, y, nullptr) ||
                            world.flora_ref(x, y) != 0xFFFFU) {
                            continue;
                        }
                        cell = static_cast<std::uint32_t>(
                            world.index_of(x, y));
                        return true;
                    }
                }
                return false;
            };

            std::uint32_t anchor = 0;
            nw::PlantId plant_id{};
            if (!find_anchor(anchor) ||
                !runner.spawn_plant(0, anchor, plant_id).ok()) {
                std::fprintf(stderr, "flora capture spawn failed\n");
                return 1;
            }
            selected_plant = plant_id;
            has_plant_selection = true;
            has_selection = false;
            const nw::Plant* plant_view =
                runner.simulation().plant(plant_id);
            if (plant_view != nullptr) {
                int px = 0;
                int py = 0;
                runner.simulation().world().coords_of(
                    plant_view->segments[0].cell_index, px, py);
                world_view.focus_on_cell(px, py, 16.0);
            }

            auto log_plant = [&](const char* label) {
                const nw::Plant* plant = runner.simulation().plant(plant_id);
                const nw::Environment environment =
                    runner.simulation().environment();
                if (plant == nullptr) {
                    std::printf("%s tick=%" PRIu64
                                " plant=missing environment=(%d,%d)\n",
                                label, runner.simulation().tick_count(),
                                environment.temperature_milli,
                                environment.humidity_milli);
                    return;
                }
                std::uint64_t tissue = 0;
                for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
                    tissue += plant->segments[i].remaining_tissue_milli;
                }
                std::printf(
                    "%s tick=%" PRIu64
                    " age=%u biomass=%d tissue=%llu segments=%u "
                    "environment=(%d,%d)\n",
                    label, runner.simulation().tick_count(),
                    plant->age_ticks, plant->biomass_milli,
                    static_cast<unsigned long long>(tissue),
                    plant->segment_count, environment.temperature_milli,
                    environment.humidity_milli);
            };

            render_frame();
            render_frame();
            log_scene("flora_initial");
            log_plant("flora_initial");
            if (!save_screenshot(renderer, prefix + "01_flora_tick0.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            constexpr int kFloraCaptureTicks = 1300;
            for (int i = 0; i < kFloraCaptureTicks; ++i) {
                std::string error;
                if (!runner.step(error)) {
                    std::fprintf(stderr, "flora step failed: %s\n",
                                 error.c_str());
                    return 1;
                }
            }
            if (runner.simulation().tick_count() !=
                static_cast<std::uint64_t>(kFloraCaptureTicks)) {
                std::fprintf(stderr, "flora capture tick mismatch\n");
                return 1;
            }
            const nw::Plant* grown = runner.simulation().plant(plant_id);
            if (grown == nullptr || grown->segment_count <= 3) {
                std::fprintf(stderr, "flora capture did not observe growth\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("flora_tick1300");
            log_plant("flora_tick1300");
            if (!save_screenshot(renderer, prefix + "02_flora_tick1300.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }
            return 0;
        }

        if (command_line.capture.enabled &&
            command_line.capture.environment_scenario) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";
            const nw::World::CellRect cave =
                runner.simulation().world().start_cave();
            world_view.focus_on_cell(cave.x + cave.width / 2,
                                     cave.y + cave.height / 2, 16.0);

            auto log_environment = [&](const char* label) {
                const nw::Environment environment =
                    runner.simulation().environment();
                std::printf(
                    "%s tick=%" PRIu64 " day_phase=%u temperature_milli=%d "
                    "humidity_milli=%d precipitation_milli=%u\n",
                    label, runner.simulation().tick_count(),
                    environment.day_phase, environment.temperature_milli,
                    environment.humidity_milli,
                    environment.precipitation_milli);
            };

            render_frame();
            render_frame();
            log_scene("environment_initial");
            log_environment("environment_initial");
            if (!save_screenshot(renderer,
                                 prefix + "01_environment_tick0.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            constexpr int kEnvironmentCaptureTicks = 3000;
            for (int i = 0; i < kEnvironmentCaptureTicks; ++i) {
                std::string error;
                if (!runner.step(error)) {
                    std::fprintf(stderr, "environment step failed: %s\n",
                                 error.c_str());
                    return 1;
                }
            }
            if (runner.simulation().tick_count() !=
                static_cast<std::uint64_t>(kEnvironmentCaptureTicks)) {
                std::fprintf(stderr, "environment capture tick mismatch: %" PRIu64
                                     "\n",
                             runner.simulation().tick_count());
                return 1;
            }

            render_frame();
            render_frame();
            log_scene("environment_tick3000");
            log_environment("environment_tick3000");
            if (!save_screenshot(renderer,
                                 prefix + "02_environment_tick3000.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }
            return 0;
        }

        if (command_line.capture.enabled) {
            std::error_code directory_error;
            std::filesystem::create_directories(
                command_line.capture.directory, directory_error);
            if (directory_error) {
                std::fprintf(stderr, "cannot create capture directory: %s\n",
                             directory_error.message().c_str());
                return 1;
            }
            const std::string prefix = command_line.capture.directory + "/";
            const std::uint64_t initial_hash =
                runner.simulation().state_hash();
            runner.set_demo_movement_enabled(true);

            if (command_line.capture.plant_scenario) {
                auto find_anchor = [&](std::uint32_t& cell) -> bool {
                    const nw::World& world = runner.simulation().world();
                    const nw::World::CellRect cave = world.start_cave();
                    for (int y = cave.y; y < cave.y + cave.height; ++y) {
                        for (int x = cave.x; x < cave.x + cave.width; ++x) {
                            if (x < 0 || y < 0 ||
                                x >= static_cast<int>(world.width()) ||
                                y >= static_cast<int>(world.height())) {
                                continue;
                            }
                            if (world.cell(x, y) != nw::CellType::Empty ||
                                world.body_at(x, y, nullptr) ||
                                world.item_at(x, y, nullptr) ||
                                world.flora_ref(x, y) != 0xFFFFU) {
                                continue;
                            }
                            cell = static_cast<std::uint32_t>(
                                world.index_of(x, y));
                            return true;
                        }
                    }
                    return false;
                };
                std::uint32_t anchor_a = 0;
                std::uint32_t anchor_b = 0;
                nw::PlantId plant_a{};
                nw::PlantId plant_b{};
                if (!find_anchor(anchor_a) ||
                    !runner.spawn_plant(0, anchor_a, plant_a).ok()) {
                    std::fprintf(stderr, "plant capture spawn A failed\n");
                    return 1;
                }
                if (!find_anchor(anchor_b) ||
                    !runner.spawn_plant(1, anchor_b, plant_b).ok()) {
                    std::fprintf(stderr, "plant capture spawn B failed\n");
                    return 1;
                }
                selected_plant = plant_a;
                has_plant_selection = true;
                has_selection = false;
                const nw::Plant* shown = runner.simulation().plant(plant_a);
                if (shown != nullptr) {
                    int px = 0;
                    int py = 0;
                    runner.simulation().world().coords_of(
                        shown->segments[0].cell_index, px, py);
                    world_view.focus_on_cell(px, py, 16.0);
                }
            }

            render_frame();
            render_frame();
            log_scene("initial");
            if (!save_screenshot(renderer, prefix + "01_initial_world.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            const nw::World::CellRect cave =
                runner.simulation().world().start_cave();
            world_view.focus_on_cell(cave.x + cave.width / 2,
                                     cave.y + cave.height / 2, 16.0);
            runner.start();
            for (int i = 0; i < 3; ++i) {
                runner.update(0.25);
            }
            render_frame();
            render_frame();
            log_scene("moving");
            if (!save_screenshot(renderer, prefix + "02_organisms_moving.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            if (!select_first_alive()) {
                std::fprintf(stderr, "no living organism to select\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("selected");
            if (!save_screenshot(renderer,
                                 prefix + "03_selected_organism.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            for (int i = 0; i < 3; ++i) {
                runner.update(0.25);
            }
            runner.pause();
            render_frame();
            log_scene("changed");
            if (!save_screenshot(renderer, prefix + "04_world_changed.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            runner.set_demo_movement_enabled(false);
            const std::vector<std::pair<int, int>> before_off =
                body_snapshot();
            runner.start();
            for (int i = 0; i < 3; ++i) {
                runner.update(0.25);
            }
            runner.pause();
            const std::vector<std::pair<int, int>> after_off =
                body_snapshot();
            std::size_t changed_off = 0;
            const std::size_t off_count =
                std::min(before_off.size(), after_off.size());
            for (std::size_t i = 0; i < off_count; ++i) {
                if (before_off[i] != after_off[i]) {
                    ++changed_off;
                }
            }
            std::size_t bound_networks = 0;
            for (const nw::OrganismId id : runner.organism_ids()) {
                const nw::Organism* organism =
                    runner.simulation().organism(id);
                if (organism != nullptr && organism->phys.alive &&
                    runner.network(id) != nullptr) {
                    ++bound_networks;
                }
            }
            std::printf(
                "neural_after_demo changed_bodies=%zu bound_networks=%zu "
                "tick=%" PRIu64 "\n",
                changed_off, bound_networks,
                runner.simulation().tick_count());
            if (bound_networks == 0) {
                std::fprintf(stderr,
                             "no NeuralController network bound after demo "
                             "mode was disabled\n");
                return 1;
            }
            has_selection = false;
            render_frame();
            log_scene("neural_controller");
            if (!save_screenshot(renderer, prefix + "05_movement_off.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            // The off-phase above already ticked through NeuralController, so
            // this organism's real network is bound. Re-select it and show the
            // read-only structure (no binding or mutation happens here).
            if (!select_first_alive()) {
                std::fprintf(stderr, "no living organism to inspect\n");
                return 1;
            }
            if (runner.network(selected) == nullptr) {
                std::fprintf(stderr, "expected a bound NeuralController network\n");
                return 1;
            }
            render_frame();
            render_frame();
            log_scene("neural_network");
            if (!save_screenshot(renderer, prefix + "06_neural_network.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            runner.set_demo_movement_enabled(true);
            std::string reset_error;
            if (!runner.reset(reset_error)) {
                std::fprintf(stderr, "reset failed: %s\n",
                             reset_error.c_str());
                return 1;
            }
            if (runner.simulation().state_hash() != initial_hash) {
                std::fprintf(stderr,
                             "reset did not restore the initial state hash\n");
                return 1;
            }
            world_view.reset_camera();
            world_ready = false;
            rendered_tick = ~static_cast<std::uint64_t>(0);
            has_selection = false;
            render_frame();
            render_frame();
            log_scene("reset");
            if (!save_screenshot(renderer, prefix + "07_reset_same_seed.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }
            return 0;
        }

        bool quit = false;
        std::uint64_t frames = 0;
        std::uint64_t last_ticks = SDL_GetTicks();
        while (!quit) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT) {
                    quit = true;
                } else if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                           event.window.windowID == SDL_GetWindowID(window)) {
                    quit = true;
                } else if (event.type == SDL_EVENT_KEY_DOWN &&
                           event.key.key == SDLK_ESCAPE) {
                    quit = true;
                }
            }

            const std::uint64_t now = SDL_GetTicks();
            const double wall_dt =
                static_cast<double>(now - last_ticks) / 1000.0;
            last_ticks = now;
            runner.update(wall_dt);

            render_frame();

            ++frames;
            if (command_line.max_frames != 0 &&
                frames >= command_line.max_frames) {
                quit = true;
            }
        }
        return 0;
    };

    const int exit_code = run_application();
    shutdown();
    return exit_code;
}
