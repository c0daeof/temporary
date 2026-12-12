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

constexpr ImU32 kOrganismFill = IM_COL32(231, 146, 62, 255);
constexpr ImU32 kOrganismBorder = IM_COL32(255, 214, 140, 255);

constexpr ImU32 kFoodFill = IM_COL32(86, 190, 92, 255);
constexpr ImU32 kFoodBorder = IM_COL32(176, 235, 152, 255);
constexpr ImU32 kFoodSpoiledFill = IM_COL32(120, 92, 46, 255);
constexpr ImU32 kFoodSpoiledBorder = IM_COL32(170, 140, 96, 255);

constexpr ImU32 kMaterialFill = IM_COL32(120, 150, 205, 255);
constexpr ImU32 kMaterialBorder = IM_COL32(186, 208, 244, 255);

constexpr ImU32 kPlantAFill = IM_COL32(68, 168, 104, 255);
constexpr ImU32 kPlantABorder = IM_COL32(150, 238, 166, 255);
constexpr ImU32 kPlantBFill = IM_COL32(126, 112, 196, 255);
constexpr ImU32 kPlantBBorder = IM_COL32(198, 186, 255, 255);

constexpr ImU32 kCaveBorder = IM_COL32(96, 120, 140, 200);

ImU32 mix_color(ImU32 fresh, ImU32 spoiled, std::uint32_t freshness) {
    const std::uint32_t t = std::min<std::uint32_t>(freshness, 1000U);
    const std::uint32_t inv = 1000U - t;
    const std::uint32_t fr = (fresh >> 0) & 0xFFU;
    const std::uint32_t fg = (fresh >> 8) & 0xFFU;
    const std::uint32_t fb = (fresh >> 16) & 0xFFU;
    const std::uint32_t fa = (fresh >> 24) & 0xFFU;
    const std::uint32_t sr = (spoiled >> 0) & 0xFFU;
    const std::uint32_t sg = (spoiled >> 8) & 0xFFU;
    const std::uint32_t sb = (spoiled >> 16) & 0xFFU;
    const std::uint32_t sa = (spoiled >> 24) & 0xFFU;
    const std::uint32_t r = (fr * t + sr * inv) / 1000U;
    const std::uint32_t g = (fg * t + sg * inv) / 1000U;
    const std::uint32_t b = (fb * t + sb * inv) / 1000U;
    const std::uint32_t a = (fa * t + sa * inv) / 1000U;
    return IM_COL32(static_cast<int>(r), static_cast<int>(g),
                    static_cast<int>(b), static_cast<int>(a));
}

std::array<std::uint8_t, 4> cell_color(CellType cell) {
    return cell == CellType::Soil ? kSoilColor : kEmptyColor;
}

ImVec2 add(const ImVec2& a, const ImVec2& b) {
    return ImVec2(a.x + b.x, a.y + b.y);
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

void WorldView::reset_camera() {
    camera_initialized_ = false;
    focus_pending_ = false;
}

void WorldView::focus_on_cell(int cell_x, int cell_y,
                              double zoom_pixels_per_cell) {
    focus_pending_ = true;
    focus_cell_x_ = cell_x;
    focus_cell_y_ = cell_y;
    focus_zoom_ = zoom_pixels_per_cell;
}

void WorldView::reset_camera_to(const Simulation& simulation, float fit_scale,
                                const ImVec2& available) {
    const World& world = simulation.world();
    zoom_ = static_cast<double>(fit_scale);
    center_x_ = static_cast<double>(world.width()) * 0.5;
    center_y_ = static_cast<double>(world.height()) * 0.5;
    camera_world_width_ = static_cast<int>(world.width());
    camera_world_height_ = static_cast<int>(world.height());
    camera_initialized_ = true;
    last_available_ = available;
}

void WorldView::clamp_camera(float fit_scale, const ImVec2& available) {
    if (!(zoom_ > 0.0) || !std::isfinite(zoom_)) {
        zoom_ = static_cast<double>(fit_scale);
    }
    if (zoom_ < static_cast<double>(fit_scale)) {
        zoom_ = static_cast<double>(fit_scale);
    }
    if (zoom_ > kMaxZoomPixelsPerCell) {
        zoom_ = kMaxZoomPixelsPerCell;
    }
    const double world_width = static_cast<double>(texture_width_);
    const double world_height = static_cast<double>(texture_height_);
    const double half_width = static_cast<double>(available.x) * 0.5 / zoom_;
    const double half_height = static_cast<double>(available.y) * 0.5 / zoom_;

    if (world_width <= half_width * 2.0) {
        center_x_ = world_width * 0.5;
    } else {
        center_x_ = std::clamp(center_x_, half_width, world_width - half_width);
    }
    if (world_height <= half_height * 2.0) {
        center_y_ = world_height * 0.5;
    } else {
        center_y_ =
            std::clamp(center_y_, half_height, world_height - half_height);
    }
}

WorldViewPick WorldView::draw(const Simulation& simulation,
                              const std::vector<OrganismId>& organism_ids,
                              const OrganismId* selected,
                              const PlantId* selected_plant) {
    if (texture_ == nullptr || texture_width_ <= 0 || texture_height_ <= 0) {
        ImGui::TextDisabled("World texture is not available.");
        return WorldViewPick{};
    }

    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (available.x <= 1.0F || available.y <= 1.0F) {
        return WorldViewPick{};
    }
    const ImVec2 region_min = ImGui::GetCursorScreenPos();
    const ImVec2 region_max = add(region_min, available);

    ImGui::InvisibleButton("##world_canvas", available,
                           ImGuiButtonFlags_MouseButtonLeft |
                               ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();

    const float width = static_cast<float>(texture_width_);
    const float height = static_cast<float>(texture_height_);
    const float fit_scale = std::min(available.x / width, available.y / height);
    if (!(fit_scale > 0.0F) || !std::isfinite(fit_scale)) {
        return WorldViewPick{};
    }

    if (focus_pending_) {
        focus_pending_ = false;
        zoom_ = std::clamp(focus_zoom_, static_cast<double>(fit_scale),
                           kMaxZoomPixelsPerCell);
        center_x_ = static_cast<double>(focus_cell_x_) + 0.5;
        center_y_ = static_cast<double>(focus_cell_y_) + 0.5;
        camera_world_width_ = texture_width_;
        camera_world_height_ = texture_height_;
        camera_initialized_ = true;
        last_available_ = available;
    }

    if (!camera_initialized_ ||
        camera_world_width_ != texture_width_ ||
        camera_world_height_ != texture_height_) {
        reset_camera_to(simulation, fit_scale, available);
    } else if (last_available_.x != available.x ||
               last_available_.y != available.y) {
        last_available_ = available;
    }

    ImGuiIO& io = ImGui::GetIO();
    if (hovered && io.MouseWheel != 0.0F) {
        const double factor = std::pow(1.2, static_cast<double>(io.MouseWheel));
        const double new_zoom = std::clamp(
            zoom_ * factor, static_cast<double>(fit_scale),
            kMaxZoomPixelsPerCell);
        const ImVec2 local(io.MousePos.x - (region_min.x + available.x * 0.5F),
                           io.MousePos.y - (region_min.y + available.y * 0.5F));
        const double anchor_x = center_x_ + static_cast<double>(local.x) / zoom_;
        const double anchor_y = center_y_ + static_cast<double>(local.y) / zoom_;
        zoom_ = new_zoom;
        center_x_ = anchor_x - static_cast<double>(local.x) / zoom_;
        center_y_ = anchor_y - static_cast<double>(local.y) / zoom_;
    }

    const bool dragging =
        ImGui::IsItemActive() &&
        (ImGui::IsMouseDragging(ImGuiMouseButton_Left) ||
         ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
         ImGui::IsMouseDragging(ImGuiMouseButton_Right));
    if (dragging && zoom_ > 0.0) {
        center_x_ -= static_cast<double>(io.MouseDelta.x) / zoom_;
        center_y_ -= static_cast<double>(io.MouseDelta.y) / zoom_;
    }

    clamp_camera(fit_scale, available);

    const ImVec2 origin(
        region_min.x + available.x * 0.5F -
            static_cast<float>(center_x_) * static_cast<float>(zoom_),
        region_min.y + available.y * 0.5F -
            static_cast<float>(center_y_) * static_cast<float>(zoom_));
    const ImVec2 image_max(
        origin.x + static_cast<float>(texture_width_) * static_cast<float>(zoom_),
        origin.y + static_cast<float>(texture_height_) * static_cast<float>(zoom_));

    WorldViewPick pick{};
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && zoom_ > 0.0) {
        const double world_x =
            (static_cast<double>(io.MousePos.x) - static_cast<double>(origin.x)) /
            zoom_;
        const double world_y =
            (static_cast<double>(io.MousePos.y) - static_cast<double>(origin.y)) /
            zoom_;
        pick.clicked = true;
        pick.cell_x = static_cast<int>(std::floor(world_x));
        pick.cell_y = static_cast<int>(std::floor(world_y));
    }

    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(region_min, region_max, true);

    const ImTextureID texture_id =
        static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture_));
    ImGuiPlatformIO& platform_io = ImGui::GetPlatformIO();
    if (platform_io.DrawCallback_SetSamplerNearest != nullptr) {
        draw_list->AddCallback(platform_io.DrawCallback_SetSamplerNearest,
                               nullptr);
    }
    draw_list->AddImage(ImTextureRef(texture_id), origin, image_max);
    if (platform_io.DrawCallback_SetSamplerFromTex != nullptr) {
        draw_list->AddCallback(platform_io.DrawCallback_SetSamplerFromTex,
                               nullptr);
    }

    const auto to_screen = [&](double world_x, double world_y) {
        return ImVec2(
            origin.x + static_cast<float>(world_x) * static_cast<float>(zoom_),
            origin.y + static_cast<float>(world_y) * static_cast<float>(zoom_));
    };

    const World::CellRect cave = simulation.world().start_cave();
    if (cave.width > 0 && cave.height > 0) {
        draw_list->AddRect(to_screen(cave.x, cave.y),
                           to_screen(cave.x + cave.width, cave.y + cave.height),
                           kCaveBorder);
    }

    const World& world = simulation.world();
    const float inset =
        std::max(0.0F, static_cast<float>(zoom_) * 0.12F);
    for (std::uint32_t slot = 0; slot < world.item_capacity(); ++slot) {
        ItemId id{};
        if (!world.item_id_at_slot(slot, id) || world.item_is_carried(id)) {
            continue;
        }
        const Item* item = world.item(id);
        if (item == nullptr) {
            continue;
        }
        ImVec2 item_min = to_screen(item->x, item->y);
        ImVec2 item_max = to_screen(item->x + 1, item->y + 1);
        item_min.x += inset;
        item_min.y += inset;
        item_max.x -= inset;
        item_max.y -= inset;
        if (item_max.x - item_min.x < 1.0F) {
            item_max.x = item_min.x + 1.0F;
        }
        if (item_max.y - item_min.y < 1.0F) {
            item_max.y = item_min.y + 1.0F;
        }
        const bool food = item->value.category == ItemCategory::Food;
        const ImU32 fill =
            food ? mix_color(kFoodFill, kFoodSpoiledFill,
                             item->value.freshness)
                 : kMaterialFill;
        const ImU32 border =
            food ? mix_color(kFoodBorder, kFoodSpoiledBorder,
                             item->value.freshness)
                 : kMaterialBorder;
        draw_list->AddRectFilled(item_min, item_max, fill);
        draw_list->AddRect(item_min, item_max, border);
    }

    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            const std::uint16_t ref = world.flora_ref(
                static_cast<int>(x), static_cast<int>(y));
            if (ref == 0xFFFFU || ref > 0x00FFU) {
                continue;
            }
            const std::uint32_t cell = static_cast<std::uint32_t>(
                world.index_of(static_cast<int>(x), static_cast<int>(y)));
            const Plant* plant = simulation.plant_at_cell(cell);
            if (plant == nullptr) {
                continue;
            }
            const ImVec2 cell_min = to_screen(static_cast<int>(x),
                                               static_cast<int>(y));
            const ImVec2 cell_max = to_screen(static_cast<int>(x) + 1,
                                               static_cast<int>(y) + 1);
            const bool species_b = plant->species == 1;
            const ImU32 fill = species_b ? kPlantBFill : kPlantAFill;
            const ImU32 border = species_b ? kPlantBBorder : kPlantABorder;
            draw_list->AddRectFilled(cell_min, cell_max, fill);
            draw_list->AddRect(cell_min, cell_max, border);
            if (selected_plant != nullptr &&
                selected_plant->slot == ref / 8U &&
                selected_plant->generation == plant->generation) {
                draw_list->AddRect(cell_min, cell_max,
                                   IM_COL32(245, 248, 255, 255), 0.0F, 0, 2.0F);
            }
        }
    }

    for (const OrganismId id : organism_ids) {
        const Organism* organism = simulation.organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const Body* body = world.body(organism->body);
        if (body == nullptr) {
            continue;
        }
        const ImVec2 body_min = to_screen(body->x, body->y);
        const ImVec2 body_max =
            to_screen(body->x + body->width, body->y + body->height);
        draw_list->AddRectFilled(body_min, body_max, kOrganismFill);
        draw_list->AddRect(body_min, body_max, kOrganismBorder);
        if (selected != nullptr && selected->slot == id.slot &&
            selected->generation == id.generation) {
            draw_list->AddRect(body_min, body_max,
                               IM_COL32(245, 248, 255, 255), 0.0F, 0, 2.5F);
            const ImVec2 center((body_min.x + body_max.x) * 0.5F,
                                (body_min.y + body_max.y) * 0.5F);
            draw_list->AddCircleFilled(center, 3.0F,
                                       IM_COL32(245, 248, 255, 255));
        }
    }

    draw_list->PopClipRect();
    draw_list->AddRect(region_min, region_max, IM_COL32(105, 116, 128, 255));
    return pick;
}

} // namespace nw::desktop
