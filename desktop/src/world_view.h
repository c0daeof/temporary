#ifndef NEURALWORLD_DESKTOP_WORLD_VIEW_H
#define NEURALWORLD_DESKTOP_WORLD_VIEW_H

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "neuralworld/simulation.h"

namespace nw::desktop {

// Renders the deterministic world (terrain texture plus live overlays) with a
// pannable, zoomable camera. The camera never mutates simulation state.
class WorldView {
public:
    static constexpr double kMaxZoomPixelsPerCell = 32.0;

    explicit WorldView(SDL_Renderer* renderer);
    ~WorldView();

    WorldView(const WorldView&) = delete;
    WorldView& operator=(const WorldView&) = delete;

    // Rebuilds the terrain texture from the current world. Terrain is static
    // during Stage 04.3, but rebuilding on demand keeps reset handling simple.
    bool update(const Simulation& simulation, std::string& error);

    // Re-fits the camera to the current viewport on the next draw.
    void reset_camera();

    void draw(const Simulation& simulation,
              const std::vector<OrganismId>& organism_ids);

    double zoom_pixels_per_cell() const { return zoom_; }

private:
    void reset_camera_to(const Simulation& simulation, float fit_scale,
                         const ImVec2& available);
    void clamp_camera(float fit_scale, const ImVec2& available);

    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    int texture_width_ = 0;
    int texture_height_ = 0;
    std::vector<std::uint8_t> pixels_{};

    bool camera_initialized_ = false;
    int camera_world_width_ = 0;
    int camera_world_height_ = 0;
    double zoom_ = 0.0;
    double center_x_ = 0.0;
    double center_y_ = 0.0;
    ImVec2 last_available_{0.0F, 0.0F};
};

} // namespace nw::desktop

#endif // NEURALWORLD_DESKTOP_WORLD_VIEW_H
