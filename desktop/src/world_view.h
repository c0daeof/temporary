#ifndef NEURALWORLD_DESKTOP_WORLD_VIEW_H
#define NEURALWORLD_DESKTOP_WORLD_VIEW_H

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "neuralworld/simulation.h"

namespace nw::desktop {

class WorldView {
public:
    explicit WorldView(SDL_Renderer* renderer);
    ~WorldView();

    WorldView(const WorldView&) = delete;
    WorldView& operator=(const WorldView&) = delete;

    bool update(const Simulation& simulation, std::string& error);
    void draw(const Simulation& simulation,
              const std::vector<OrganismId>& organism_ids) const;

private:
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    int texture_width_ = 0;
    int texture_height_ = 0;
    std::vector<std::uint8_t> pixels_{};
};

} // namespace nw::desktop

#endif // NEURALWORLD_DESKTOP_WORLD_VIEW_H
