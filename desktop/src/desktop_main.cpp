#include <cinttypes>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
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
constexpr float kControlPanelWidth = 312.0F;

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
    ImGui::SameLine(112.0F);
    ImGui::TextUnformatted(value.c_str());
}

void draw_control_panel(nw::desktop::SimulationRunner& runner,
                        bool& world_ready,
                        std::string& render_error) {
    const nw::Simulation& simulation = runner.simulation();
    ImGui::TextColored(ImVec4(0.86F, 0.90F, 0.96F, 1.0F), "NeuralWorld");
    ImGui::SameLine();
    ImGui::TextDisabled("Stage 02.7.3");
    ImGui::TextDisabled("Desktop Shell / fixed biological ticks");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextDisabled("SIMULATION");
    draw_status_row("State", runner.running() ? "Running" : "Paused");
    draw_status_row("Tick", std::to_string(simulation.tick_count()));
    draw_status_row("Organisms", std::to_string(simulation.organism_count()));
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
    if (ImGui::Button("Start", ImVec2(88.0F, 0.0F))) {
        runner.start();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!runner.running());
    if (ImGui::Button("Pause", ImVec2(88.0F, 0.0F))) {
        runner.pause();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Reset", ImVec2(88.0F, 0.0F))) {
        std::string error;
        if (!runner.reset(error)) {
            render_error = error;
        }
        world_ready = false;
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
    ImGui::TextDisabled("Core rate: %.0f fixed ticks/s",
                        nw::desktop::SimulationRunner::kBaseTicksPerSecond);
    ImGui::TextDisabled("Max: %u ticks/frame",
                        nw::desktop::SimulationRunner::kMaxTicksPerFrame);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextDisabled("LEGEND");
    ImGui::ColorButton("##empty", ImVec4(0.067F, 0.078F, 0.094F, 1.0F),
                       ImGuiColorEditFlags_NoTooltip, ImVec2(12.0F, 12.0F));
    ImGui::SameLine();
    ImGui::TextUnformatted("Empty");
    ImGui::SameLine();
    ImGui::ColorButton("##soil", ImVec4(0.298F, 0.255F, 0.204F, 1.0F),
                       ImGuiColorEditFlags_NoTooltip, ImVec2(12.0F, 12.0F));
    ImGui::SameLine();
    ImGui::TextUnformatted("Soil");
    ImGui::SameLine();
    ImGui::ColorButton("##organism", ImVec4(0.906F, 0.573F, 0.243F, 1.0F),
                       ImGuiColorEditFlags_NoTooltip, ImVec2(12.0F, 12.0F));
    ImGui::SameLine();
    ImGui::TextUnformatted("Organism");

    if (runner.has_error()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95F, 0.42F, 0.36F, 1.0F), "%s",
                           runner.error().c_str());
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

bool parse_frames(int argc, char** argv, std::uint64_t& frames,
                  bool& show_help) {
    frames = 0;
    show_help = false;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            show_help = true;
            continue;
        }
        if (argument == "--frames" && i + 1 < argc) {
            char* end = nullptr;
            const unsigned long long value =
                std::strtoull(argv[++i], &end, 10);
            if (end == nullptr || *end != '\0') {
                return false;
            }
            frames = static_cast<std::uint64_t>(value);
            continue;
        }
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    std::uint64_t max_frames = 0;
    bool show_help = false;
    if (!parse_frames(argc, argv, max_frames, show_help)) {
        std::fprintf(stderr,
                     "usage: neuralworld_desktop [--frames N] [--help]\n");
        return 2;
    }
    if (show_help) {
        std::printf("NeuralWorld Desktop Shell\n"
                    "Options:\n"
                    "  --frames N  exit after N rendered frames\n"
                    "  --help      show this help\n");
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
    window = SDL_CreateWindow("NeuralWorld — Stage 02.7.3", kWindowWidth,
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
    // WorldView owns an SDL_Texture, which must be released before the
    // renderer is destroyed by shutdown().
    {
        nw::desktop::WorldView world_view(renderer);
        std::string render_error;
        bool world_ready = false;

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

        if (!world_ready) {
            if (world_view.update(runner.simulation(), render_error)) {
                world_ready = true;
            }
        } else if (runner.executed_ticks_last_update() != 0) {
            if (!world_view.update(runner.simulation(), render_error)) {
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
        draw_control_panel(runner, world_ready, render_error);
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##world", ImVec2(0.0F, 0.0F),
                          ImGuiChildFlags_Borders);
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
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        ++frames;
        if (max_frames != 0 && frames >= max_frames) {
            quit = true;
        }
        }
    }

    shutdown();
    return 0;
}
