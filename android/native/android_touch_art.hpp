#pragma once

#include "android_camera.hpp"

#include <initializer_list>

namespace noxsdl::android::art {

inline constexpr SDL_FColor brass{0.74f, 0.57f, 0.35f, 0.98f};
inline constexpr SDL_FColor gold{1.0f, 0.77f, 0.39f, 1.0f};
inline constexpr SDL_FColor parchment{0.99f, 0.89f, 0.70f, 1.0f};
inline constexpr SDL_FColor dim{0.57f, 0.52f, 0.45f, 0.90f};
enum class State { Ready, Pressed, Selected, Empty, Unavailable };

inline SDL_FRect inset(SDL_FRect box, float margin)
{
    return {box.x + margin, box.y + margin, box.w - 2 * margin, box.h - 2 * margin};
}

template <std::size_t N>
inline void plate(SDL_Renderer* renderer, SDL_FRect box, const std::array<SDL_FPoint, N>& shape,
                  State state, bool attack = false)
{
    const bool lit = state == State::Pressed || state == State::Selected;
    const bool subdued = state == State::Empty || state == State::Unavailable;
    std::array<SDL_Vertex, N * 3> vertices{};
    std::array<int, (N - 2) * 9> indices{};
    std::size_t index = 0;
    for (std::size_t layer = 0; layer < 3; ++layer) {
        const auto frame = inset(box, box.h * 0.032f * static_cast<float>(layer));
        for (std::size_t i = 0; i < N; ++i) {
            const auto at = shape[i];
            auto tone = lit ? gold : subdued ? dim : brass;
            if (layer == 1) tone = {0.074f, 0.053f, 0.035f, 0.97f};
            if (layer == 2) {
                tone = lit ? SDL_FColor{0.32f, 0.22f, 0.13f, 0.97f}
                     : attack ? SDL_FColor{0.28f, 0.14f, 0.11f, 0.96f}
                              : SDL_FColor{0.17f, 0.15f, 0.12f, subdued ? 0.76f : 0.91f};
            }
            const float shade = 1.0f - 0.40f * at.y;
            tone.r *= shade; tone.g *= shade; tone.b *= shade;
            vertices[layer * N + i] = {{frame.x + at.x * frame.w, frame.y + at.y * frame.h}, tone, {}};
        }
        const auto base = static_cast<int>(layer * N);
        for (int i = 1; i + 1 < static_cast<int>(N); ++i) {
            indices[index++] = base;
            indices[index++] = base + i;
            indices[index++] = base + i + 1;
        }
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

inline void tile(SDL_Renderer* renderer, SDL_FRect box, State state, bool attack = false)
{
    constexpr std::array<SDL_FPoint, 8> shape{{
        {0.14f, 0}, {0.86f, 0}, {1, 0.14f}, {1, 0.86f}, {0.86f, 1}, {0.14f, 1}, {0, 0.86f}, {0, 0.14f},
    }};
    plate(renderer, box, shape, state, attack);
}

struct Ink {
    SDL_FRect box;
    SDL_FColor color;
    std::array<SDL_Vertex, 120> vertices{};
    int count = 0;

    void line(std::initializer_list<SDL_FPoint> points)
    {
        if (points.size() < 2) return;
        for (auto p = points.begin() + 1; p != points.end(); ++p) {
            const SDL_FPoint a{box.x + p[-1].x * box.w, box.y + p[-1].y * box.h};
            const SDL_FPoint b{box.x + p->x * box.w, box.y + p->y * box.h};
            const float length = distance(a, b);
            if (length == 0.0f || count + 6 > static_cast<int>(vertices.size())) continue;
            const float thickness = std::max(0.7f, box.w * 0.026f);
            const SDL_FPoint n{(a.y - b.y) * thickness / length, (b.x - a.x) * thickness / length};
            const SDL_FPoint aa{a.x + n.x, a.y + n.y}, ab{a.x - n.x, a.y - n.y};
            const SDL_FPoint ba{b.x + n.x, b.y + n.y}, bb{b.x - n.x, b.y - n.y};
            for (auto v : {aa, ab, ba, ba, ab, bb}) vertices[count++] = {v, color, {}};
        }
    }

    void draw(SDL_Renderer* renderer) const
    {
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), count, nullptr, 0);
    }
};

inline void icon(SDL_Renderer* renderer, SDL_FRect box, int index, SDL_FColor color)
{
    Ink ink{box, color};
    switch (index) {
    case 5: // Sword
        ink.line({{.20f,.81f},{.73f,.28f},{.82f,.13f},{.65f,.19f},{.31f,.55f}});
        ink.line({{.21f,.51f},{.49f,.79f}});
        break;
    case 6: // Spell sets
        ink.line({{.17f,.36f},{.50f,.17f},{.83f,.36f},{.50f,.55f},{.17f,.36f}});
        ink.line({{.17f,.53f},{.50f,.73f},{.83f,.53f}});
        break;
    case 7:
    case 8: // Potion
        ink.line({{.33f,.17f},{.67f,.17f}});
        ink.line({{.40f,.18f},{.40f,.36f},{.22f,.58f},{.25f,.79f},{.75f,.79f},
                  {.78f,.58f},{.60f,.36f},{.60f,.18f}});
        ink.line({{.30f,.62f},{.70f,.62f}});
        break;
    case 16: // Bag
        ink.line({{.20f,.35f},{.80f,.35f},{.83f,.80f},{.17f,.80f},{.20f,.35f}});
        ink.line({{.34f,.35f},{.40f,.18f},{.60f,.18f},{.66f,.35f}});
        ink.line({{.21f,.47f},{.50f,.62f},{.79f,.47f}});
        break;
    case 17: // Book
        ink.line({{.50f,.32f},{.33f,.22f},{.14f,.23f},{.14f,.73f},{.33f,.71f},{.50f,.83f},
                  {.67f,.71f},{.86f,.73f},{.86f,.23f},{.67f,.22f},{.50f,.32f},{.50f,.83f}});
        break;
    case 9: // Inventory drawer
        ink.line({{.17f,.20f},{.83f,.20f},{.83f,.77f},{.17f,.77f},{.17f,.20f}});
        ink.line({{.17f,.45f},{.83f,.45f}});
        ink.line({{.42f,.60f},{.58f,.60f}});
        break;
    case 10: // Hand
        ink.line({{.38f,.83f},{.21f,.57f},{.23f,.49f},{.31f,.48f},{.41f,.60f},
                  {.41f,.20f},{.47f,.15f},{.54f,.20f},{.54f,.45f},{.62f,.40f},
                  {.69f,.46f},{.75f,.43f},{.81f,.50f},{.79f,.71f},{.70f,.83f},{.38f,.83f}});
        break;
    case 11:
        for (float y : {.30f,.50f,.70f}) ink.line({{.22f,y},{.78f,y}});
        break;
    case 12:
        ink.line({{.22f,.52f},{.50f,.23f},{.78f,.52f}});
        ink.line({{.50f,.24f},{.50f,.78f}});
        break;
    case 13:
        ink.line({{.50f,.17f},{.83f,.50f},{.50f,.83f},{.17f,.50f},{.50f,.17f}});
        ink.line({{.36f,.50f},{.64f,.50f}});
        break;
    case 14:
        ink.line({{.16f,.40f},{.16f,.16f},{.40f,.16f}});
        ink.line({{.60f,.16f},{.84f,.16f},{.84f,.40f}});
        ink.line({{.84f,.60f},{.84f,.84f},{.60f,.84f}});
        ink.line({{.40f,.84f},{.16f,.84f},{.16f,.60f}});
        ink.line({{.36f,.50f},{.64f,.50f}});
        ink.line({{.50f,.36f},{.50f,.64f}});
        break;
    case 15: // Folded map
        ink.line({{.14f,.31f},{.38f,.20f},{.62f,.31f},{.86f,.20f},{.86f,.70f},
                  {.62f,.81f},{.38f,.70f},{.14f,.81f},{.14f,.31f}});
        ink.line({{.38f,.20f},{.38f,.70f}});
        ink.line({{.62f,.31f},{.62f,.81f}});
        break;
    case 18: // Reset zoom
        ink.line({{.22f,.49f},{.22f,.30f},{.38f,.18f},{.63f,.18f},{.80f,.35f},
                  {.80f,.61f},{.64f,.78f},{.37f,.78f},{.24f,.66f}});
        ink.line({{.15f,.35f},{.22f,.49f},{.37f,.44f}});
        break;
    case 19: // Magnifier
        ink.line({{.43f,.15f},{.60f,.22f},{.67f,.39f},{.60f,.56f},{.43f,.63f},
                  {.26f,.56f},{.19f,.39f},{.26f,.22f},{.43f,.15f}});
        ink.line({{.60f,.56f},{.81f,.79f}});
        break;
    }
    ink.draw(renderer);
}

inline void stick(SDL_Renderer* renderer, SDL_FRect box, SDL_FPoint offset, bool pressed)
{
    static const auto ring = [] {
        std::array<SDL_FPoint, 24> points{};
        for (std::size_t i = 0; i < points.size(); ++i) {
            const auto theta = 6.2831853f * static_cast<float>(i) / static_cast<float>(points.size());
            points[i] = {0.5f + 0.5f * std::cos(theta), 0.5f + 0.5f * std::sin(theta)};
        }
        return points;
    }();
    plate(renderer, box, ring, pressed ? State::Ready : State::Empty);
    Ink dial{box, brass};
    dial.line({{.50f,.13f},{.50f,.24f}});
    dial.line({{.13f,.50f},{.24f,.50f}});
    dial.line({{.76f,.50f},{.87f,.50f}});
    dial.line({{.50f,.76f},{.50f,.87f}});
    dial.draw(renderer);
    const float travel = box.w * 0.22f;
    const float limit = pressed ? travel / std::max(travel, distance(offset, {})) : 0.0f;
    auto cap = inset(box, box.w * 0.31f);
    cap.x += offset.x * limit;
    cap.y += offset.y * limit;
    plate(renderer, cap, ring, pressed ? State::Pressed : State::Ready);
}

} // namespace noxsdl::android::art
