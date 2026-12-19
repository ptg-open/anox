#pragma once

#include <SDL3/SDL_rect.h>

#include <algorithm>
#include <array>
#include <optional>

namespace noxsdl::android {

enum TouchCluster : std::size_t { MoveStick, CombatButtons, ShortcutButtons, TouchClusterCount };

using TouchBoxes = std::array<SDL_FRect, TouchClusterCount>;
using TouchPositions = std::array<std::optional<SDL_FPoint>, TouchClusterCount>;

inline SDL_FRect moveTouchBox(SDL_FRect box, SDL_FPoint offset)
{
    box.x += offset.x;
    box.y += offset.y;
    return box;
}

inline bool touchBoxInside(SDL_FRect box, SDL_FRect area)
{
    return box.x >= area.x && box.y >= area.y && box.x + box.w <= area.x + area.w &&
           box.y + box.h <= area.y + area.h;
}

inline bool touchBoxesOverlap(SDL_FRect a, SDL_FRect b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

inline SDL_FRect touchBoxUnion(SDL_FRect a, SDL_FRect b)
{
    const float left = std::min(a.x, b.x);
    const float top = std::min(a.y, b.y);
    return {left, top, std::max(a.x + a.w, b.x + b.w) - left, std::max(a.y + a.h, b.y + b.h) - top};
}

inline SDL_FPoint touchPosition(SDL_FRect box, SDL_FRect area, SDL_FPoint origin)
{
    const float width = area.w - box.w;
    const float height = area.h - box.h;
    return {width > 0 ? std::clamp((origin.x - area.x) / width, 0.0f, 1.0f) : 0.0f,
            height > 0 ? std::clamp((origin.y - area.y) / height, 0.0f, 1.0f) : 0.0f};
}

inline std::optional<TouchBoxes> placeTouchClusters(TouchBoxes boxes, SDL_FRect safe, const TouchPositions& positions)
{
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        auto& box = boxes[i];
        if (const auto& position = positions[i]) {
            if (box.w > safe.w || box.h > safe.h) return std::nullopt;
            box.x = safe.x + position->x * (safe.w - box.w);
            box.y = safe.y + position->y * (safe.h - box.h);
        }
        for (std::size_t j = 0; j < i; ++j) {
            if ((positions[i] || positions[j]) && touchBoxesOverlap(box, boxes[j])) return std::nullopt;
        }
    }
    return boxes;
}

} // namespace noxsdl::android
