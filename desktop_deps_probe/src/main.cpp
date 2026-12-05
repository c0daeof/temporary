#include <cstdio>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

int main() {
    const int sdl_version = SDL_GetVersion();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(320.0F, 240.0F);
    const char* imgui_version = ImGui::GetVersion();

    using SdlInitFn = bool (*)(SDL_Window*, SDL_Renderer*);
    using SdlNewFrameFn = void (*)();
    using RendererInitFn = bool (*)(SDL_Renderer*);
    using RendererNewFrameFn = void (*)();

    volatile SdlInitFn sdl_init = &ImGui_ImplSDL3_InitForSDLRenderer;
    volatile SdlNewFrameFn sdl_new_frame = &ImGui_ImplSDL3_NewFrame;
    volatile RendererInitFn renderer_init = &ImGui_ImplSDLRenderer3_Init;
    volatile RendererNewFrameFn renderer_new_frame =
        &ImGui_ImplSDLRenderer3_NewFrame;

    if (sdl_init == nullptr || sdl_new_frame == nullptr ||
        renderer_init == nullptr || renderer_new_frame == nullptr) {
        ImGui::DestroyContext();
        return 1;
    }

    std::printf("SDL3 %d.%d.%d, Dear ImGui %s\n",
                SDL_VERSIONNUM_MAJOR(sdl_version),
                SDL_VERSIONNUM_MINOR(sdl_version),
                SDL_VERSIONNUM_MICRO(sdl_version), imgui_version);

    ImGui::DestroyContext();
    return 0;
}
