#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace noxsdl::android {

inline constexpr float minZoom = 0.8f;
inline constexpr float maxZoom = 1.5f;

inline SDL_FPoint midpoint(SDL_FPoint first, SDL_FPoint second)
{
    return {(first.x + second.x) * 0.5f, (first.y + second.y) * 0.5f};
}

inline float distance(SDL_FPoint first, SDL_FPoint second)
{
    return std::hypot(first.x - second.x, first.y - second.y);
}

struct CameraTouch {
    struct Finger {
        SDL_FingerID id;
        SDL_FPoint start;
        SDL_FPoint point;
        bool dragged = false;
    };

    struct Pinch {
        SDL_FPoint worldAnchor;
        SDL_FPoint startMidpoint;
        float startDistance;
        float startZoom;
        bool moving = false;
    };

    float zoom = 1.0f;
    SDL_FPoint follow{};
    SDL_FPoint offset{};
    std::array<std::optional<Finger>, 2> fingers{};
    std::optional<Pinch> pinch;
    bool consumed = false;

    void clearFingers()
    {
        fingers = {};
        pinch.reset();
        consumed = false;
    }

    bool panned() const { return distance(offset, {}) > 0.5f; }
    void recenter() { offset = {}; }

    void update(float baseZoom, float width, float height, float slop)
    {
        if (!pinch || !fingers[0] || !fingers[1]) return;
        const SDL_FPoint first = fingers[0]->point;
        const SDL_FPoint second = fingers[1]->point;
        const SDL_FPoint middle = midpoint(first, second);
        const float spread = distance(first, second);
        pinch->moving |= distance(middle, pinch->startMidpoint) >= slop ||
                         std::abs(spread - pinch->startDistance) >= slop;
        if (!pinch->moving) return;

        zoom = std::clamp(pinch->startZoom * spread / pinch->startDistance, minZoom, maxZoom);
        const float scale = baseZoom * zoom;
        offset = {
            pinch->worldAnchor.x - (middle.x - width * 0.5f) / scale - follow.x,
            pinch->worldAnchor.y - (middle.y - height * 0.5f) / scale - follow.y,
        };
        constrain(scale, width, height);
    }

    void constrain(float scale, float width, float height)
    {
        // Keep the player clear of the combat column and the lower HUD.
        const float limitX = width / (12.0f * scale);
        const float limitY = height / (5.0f * scale);
        offset.x = std::clamp(offset.x, -limitX, limitX);
        offset.y = std::clamp(offset.y, -limitY, limitY);
    }
};

} // namespace noxsdl::android
