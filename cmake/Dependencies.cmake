include(FetchContent)

# Pinned upstream dependencies for the opt-in Desktop application and probe.
set(NW_SDL3_GIT_TAG "4efb4a0d95e8187a77f2574d197e6843e483c5bf"
    CACHE STRING "SDL3 commit SHA")
set(NW_IMGUI_GIT_TAG "1ddd7ee13d12cf2663ca175141e38398fab39711"
    CACHE STRING "Dear ImGui commit SHA")

set(SDL_SHARED ON CACHE BOOL "Build SDL3 shared" FORCE)
set(SDL_STATIC OFF CACHE BOOL "Build SDL3 static" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "Build SDL3_test" FORCE)
set(SDL_TESTS OFF CACHE BOOL "Build SDL3 tests" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "Build SDL3 examples" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "Enable SDL3 installation" FORCE)

FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG "${NW_SDL3_GIT_TAG}"
    GIT_PROGRESS TRUE
)
FetchContent_MakeAvailable(SDL3)

FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG "${NW_IMGUI_GIT_TAG}"
    GIT_PROGRESS TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(nw_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
)
target_include_directories(nw_imgui PUBLIC
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
)
target_compile_features(nw_imgui PUBLIC cxx_std_17)
target_link_libraries(nw_imgui PUBLIC SDL3::SDL3)
