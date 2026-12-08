#include <cinttypes>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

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

void draw_swatch(const char* id, const ImVec4& color, const char* label) {
    ImGui::ColorButton(id, color, ImGuiColorEditFlags_NoTooltip,
                       ImVec2(12.0F, 12.0F));
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
}

void draw_control_panel(nw::desktop::SimulationRunner& runner,
                        nw::desktop::WorldView& world_view,
                        bool& world_ready,
                        std::string& action_error,
                        std::string& render_error) {
    const nw::Simulation& simulation = runner.simulation();
    ImGui::TextColored(ImVec4(0.86F, 0.90F, 0.96F, 1.0F), "NeuralWorld");
    ImGui::SameLine();
    ImGui::TextDisabled("Stage 04.3-W");
    ImGui::TextDisabled("Desktop World Viewer");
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
    draw_status_row("Ticks/frame",
                    std::to_string(runner.executed_ticks_last_update()));
    char hash_text[32];
    std::snprintf(hash_text, sizeof(hash_text), "%016" PRIX64,
                  simulation.state_hash());
    draw_status_row("State hash", hash_text);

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

    ImGui::Spacing();
    ImGui::TextWrapped(
        "Static demo: the standard neural network currently has no synapses, "
        "so organisms do not yet move or eat. Food and organism state come "
        "from the real Core; nothing is scripted.");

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
                     "[--capture DIR] [--help]\n");
        return 2;
    }
    if (command_line.show_help) {
        std::printf("NeuralWorld Desktop World Viewer\n"
                    "Options:\n"
                    "  --frames N   exit after N rendered frames\n"
                    "  --capture D  run a deterministic capture sequence into D\n"
                    "  --help       show this help\n");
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
    window = SDL_CreateWindow("NeuralWorld - Stage 04.3-W", kWindowWidth,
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
            draw_control_panel(runner, world_view, world_ready, action_error,
                               render_error);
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
            world_view.draw(runner.simulation(), runner.organism_ids());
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
                        " alive=%zu food=%zu units=%" PRIu64 "\n",
                        label, runner.simulation().tick_count(),
                        runner.simulation().state_hash(),
                        runner.alive_organism_count(),
                        runner.ground_food_count(),
                        runner.ground_food_total_quantity());
        };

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

            render_frame();
            render_frame();
            log_scene("initial");
            if (!save_screenshot(renderer, prefix + "01_initial_world.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            runner.start();
            runner.update(0.25);
            render_frame();
            log_scene("running");
            if (!save_screenshot(renderer, prefix + "02_running.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            runner.pause();
            for (int i = 0; i < 5; ++i) {
                std::string step_error;
                if (!runner.step(step_error)) {
                    render_error = step_error;
                    break;
                }
            }
            render_frame();
            log_scene("after_steps");
            if (!save_screenshot(renderer, prefix + "03_after_steps.bmp",
                                 render_error)) {
                std::fprintf(stderr, "%s\n", render_error.c_str());
                return 1;
            }

            std::string reset_error;
            if (!runner.reset(reset_error)) {
                std::fprintf(stderr, "reset failed: %s\n",
                             reset_error.c_str());
                return 1;
            }
            world_view.reset_camera();
            world_ready = false;
            rendered_tick = ~static_cast<std::uint64_t>(0);
            render_frame();
            log_scene("reset");
            if (!save_screenshot(renderer, prefix + "04_reset_same_seed.bmp",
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
