#include "world_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "neuralworld/world.h"

namespace nw::desktop {
namespace {

constexpr std::array<std::uint8_t, 4> kEmptyColor{17, 20, 24, 255};
constexpr std::array<std::uint8_t, 4> kSoilColor{76, 65, 52, 255};

std::array<std::uint8_t, 4> cell_color(CellType cell) {
    return cell == CellType::Soil ? kSoilColor : kEmptyColor;
}

} // namespace

WorldView::WorldView(SDL_Renderer* renderer) : renderer_(renderer) {}

WorldView::~WorldView() {
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
}

bool WorldView::update(const Simulation& simulation, std::string& error) {
    const World& world = simulation.world();
    if (world.width() == 0 || world.height() == 0) {
        error = "cannot render an uninitialized world";
        return false;
    }
    const int width = static_cast<int>(world.width());
    const int height = static_cast<int>(world.height());
    if (width != texture_width_ || height != texture_height_ ||
        texture_ == nullptr) {
        if (texture_ != nullptr) {
            SDL_DestroyTexture(texture_);
            texture_ = nullptr;
        }
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                     SDL_TEXTUREACCESS_STREAMING, width, height);
        if (texture_ == nullptr) {
            error = std::string("failed to create world texture: ") +
                    SDL_GetError();
            return false;
        }
        SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_NEAREST);
        texture_width_ = width;
        texture_height_ = height;
    }

    pixels_.resize(static_cast<std::size_t>(width) *
                   static_cast<std::size_t>(height) * 4U);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const auto color = cell_color(world.cell(x, y));
            const std::size_t index =
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) *
                4U;
            pixels_[index] = color[0];
            pixels_[index + 1] = color[1];
            pixels_[index + 2] = color[2];
            pixels_[index + 3] = color[3];
        }
    }
    if (!SDL_UpdateTexture(texture_, nullptr, pixels_.data(), width * 4)) {
        error = std::string("failed to upload world texture: ") + SDL_GetError();
        return false;
    }
    return true;
}

void WorldView::draw(const Simulation& simulation,
                     const std::vector<OrganismId>& organism_ids) const {
    if (texture_ == nullptr || texture_width_ <= 0 || texture_height_ <= 0) {
        ImGui::TextDisabled("World texture is not available.");
        return;
    }

    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (available.x <= 0.0F || available.y <= 0.0F) {
        return;
    }
    const float width = static_cast<float>(texture_width_);
    const float height = static_cast<float>(texture_height_);
    const float scale = std::min(available.x / width, available.y / height);
    if (!(scale > 0.0F) || !std::isfinite(scale)) {
        return;
    }
    const ImVec2 draw_size(width * scale, height * scale);
    ImVec2 cursor = ImGui::GetCursorScreenPos();
    cursor.x += (available.x - draw_size.x) * 0.5F;
    cursor.y += (available.y - draw_size.y) * 0.5F;
    ImGui::SetCursorScreenPos(cursor);

    const ImTextureID texture_id =
        static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture_));
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    ImGuiPlatformIO& platform_io = ImGui::GetPlatformIO();
    if (platform_io.DrawCallback_SetSamplerNearest != nullptr) {
        draw_list->AddCallback(platform_io.DrawCallback_SetSamplerNearest,
                               nullptr);
    }
    ImGui::Image(ImTextureRef(texture_id), draw_size);
    if (platform_io.DrawCallback_SetSamplerFromTex != nullptr) {
        draw_list->AddCallback(platform_io.DrawCallback_SetSamplerFromTex,
                               nullptr);
    }

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    draw_list->AddRect(min, max, IM_COL32(105, 116, 128, 255));

    const float cell_width = draw_size.x / width;
    const float cell_height = draw_size.y / height;
    for (const OrganismId id : organism_ids) {
        const Organism* organism = simulation.organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const Body* body = simulation.world().body(organism->body);
        if (body == nullptr) {
            continue;
        }
        const ImVec2 body_min(
            min.x + static_cast<float>(body->x) * cell_width,
            min.y + static_cast<float>(body->y) * cell_height);
        const ImVec2 body_max(
            min.x + static_cast<float>(body->x + body->width) * cell_width,
            min.y + static_cast<float>(body->y + body->height) * cell_height);
        draw_list->AddRectFilled(body_min, body_max, IM_COL32(231, 146, 62, 255));
        draw_list->AddRect(body_min, body_max, IM_COL32(255, 214, 140, 255));
    }
}

} // namespace nw::desktop
